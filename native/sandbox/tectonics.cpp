#include "tectonics.h"
#include "volcanoes.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>

namespace sandbox {
namespace {

constexpr double Pi = 3.14159265358979323846;

double clampFinite(double v, double lo, double hi, double fallback) {
  if (!std::isfinite(v)) return fallback;
  return std::clamp(v, lo, hi);
}

D3 crossVec(const D3& a, const D3& b) {
  return D3{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

D3 addVec(const D3& a, const D3& b) { return D3{ a.x + b.x, a.y + b.y, a.z + b.z }; }

D3 scaleVec(const D3& a, double s) { return D3{ a.x * s, a.y * s, a.z * s }; }

// Level unit frame at a surface direction: strike along the tangent and dip along the perpendicular tangent.
void tangentFrame(const D3& center, D3& strike, D3& dip) {
  const D3 ref = std::fabs(center.y) > 0.9 ? D3{ 1.0, 0.0, 0.0 } : D3{ 0.0, 1.0, 0.0 };
  strike = normalized(crossVec(ref, center));
  dip = normalized(crossVec(center, strike));
  if (dot3(strike, strike) < 0.5) strike = normalized(crossVec(center, D3{ 0.0, 0.0, 1.0 }));
  if (dot3(dip, dip) < 0.5) dip = normalized(crossVec(center, strike));
}

// Unit direction reached by moving along the tangent plane from center by (x along xAxis, y along yAxis) metres.
D3 movedDirection(const D3& center, const D3& xAxis, double xMeters, const D3& yAxis, double yMeters, double R) {
  const D3 offset = addVec(scaleVec(xAxis, xMeters), scaleVec(yAxis, yMeters));
  const double planar = std::sqrt(std::max(0.0, dot3(offset, offset)));
  if (!(planar > 1e-12) || !(R > 0.0)) return center;
  const D3 tangent = scaleVec(offset, 1.0 / planar);
  const double angle = std::clamp(planar / R, 0.0, Pi * 0.5);
  return normalized(addVec(scaleVec(center, std::cos(angle)), scaleVec(tangent, std::sin(angle))));
}

double finiteNonNegative(double v) { return std::isfinite(v) && v > 0.0 ? v : 0.0; }

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// 1. Faults and brittle failure
// ---------------------------------------------------------------------------------------------------------------

const char* faultStyleName(FaultStyle style) {
  switch (style) {
    case FaultStyle::Normal: return "normal";
    case FaultStyle::Thrust: return "thrust";
    default: return "strike-slip";
  }
}

const char* faultRheologyName(FaultRheology rheology) {
  return rheology == FaultRheology::StickSlip ? "stick-slip" : "rate-and-state";
}

double coulombCriticalShearPa(double cohesionPa, double staticFriction, double normalStressPa, double porePressurePa) {
  const double cohesion = finiteNonNegative(cohesionPa);
  const double mu = finiteNonNegative(staticFriction);
  const double sigmaN = std::isfinite(normalStressPa) ? normalStressPa : 0.0;
  const double pore = std::isfinite(porePressurePa) ? porePressurePa : 0.0;
  return cohesion + mu * std::max(0.0, sigmaN - pore);
}

FaultStyle andersonFaultStyle(double sigmaVerticalPa, double sigmaHorizontalMaxPa, double sigmaHorizontalMinPa) {
  const double hMax = std::max(sigmaHorizontalMaxPa, sigmaHorizontalMinPa);
  const double hMin = std::min(sigmaHorizontalMaxPa, sigmaHorizontalMinPa);
  if (sigmaVerticalPa >= hMax) return FaultStyle::Normal;    // sigma1 is vertical
  if (sigmaVerticalPa <= hMin) return FaultStyle::Thrust;    // sigma3 is vertical
  return FaultStyle::StrikeSlip;                             // sigma2 is vertical
}

double andersonThetaRadians(double staticFriction) {
  const double mu = clampFinite(staticFriction, 1e-4, 1e6, 0.6);
  return 0.5 * std::atan(1.0 / mu);
}

double andersonDipRadians(FaultStyle style, double staticFriction) {
  const double theta = andersonThetaRadians(staticFriction);
  switch (style) {
    case FaultStyle::Normal: return 0.5 * Pi - theta;  // steep plane, ~60 deg from horizontal
    case FaultStyle::Thrust: return theta;             // shallow plane, ~30 deg from horizontal
    default: return 0.5 * Pi;                          // vertical plane
  }
}

double ductileShearStrengthPa(double temperatureK, double strainRatePerS) {
  const double T = clampFinite(temperatureK, 1.0, 1.0e6, DuctileReferenceTemperatureK);
  double rate = std::isfinite(strainRatePerS) ? strainRatePerS : DuctileReferenceStrainRatePerS;
  rate = std::max(rate, 1.0e-30);
  const double exponent = (DuctileActivationEnergyJPerMol / (DuctileStressExponent * 8.314462618)) *
                          (1.0 / T - 1.0 / DuctileReferenceTemperatureK);
  const double logStrength = std::log(DuctileReferenceStrengthPa) +
                             std::log(rate / DuctileReferenceStrainRatePerS) / DuctileStressExponent + exponent;
  return std::exp(std::clamp(logStrength, -700.0, 700.0));
}

double brittleDuctileShearStrengthPa(double criticalShearPa, double temperatureK, double strainRatePerS) {
  return std::min(finiteNonNegative(criticalShearPa), ductileShearStrengthPa(temperatureK, strainRatePerS));
}

double effectiveNormalStressPa(double normalStressPa, double porePressureRatio) {
  const double ratio = clampFinite(porePressureRatio, 0.0, 1.0, 0.4);
  return std::max(0.0, (std::isfinite(normalStressPa) ? normalStressPa : 0.0) * (1.0 - ratio));
}

// ---------------------------------------------------------------------------------------------------------------
// 2. Subduction
// ---------------------------------------------------------------------------------------------------------------

double lithosphereThicknessM(double ageSeconds, double kappa) {
  return 2.32 * std::sqrt(finiteNonNegative(kappa) * finiteNonNegative(ageSeconds));
}

double slabPullForcePerM(double mantleDensityKgM3, double thermalExpansionPerK, double deltaTemperatureK,
                         double gravityMps2, double slabThicknessM, double slabLengthM, double dipRadians) {
  const double deltaRho = finiteNonNegative(mantleDensityKgM3) * finiteNonNegative(thermalExpansionPerK) *
                          finiteNonNegative(deltaTemperatureK);
  const double dip = clampFinite(dipRadians, 0.0, 0.5 * Pi, 0.0);
  return deltaRho * finiteNonNegative(gravityMps2) * finiteNonNegative(slabThicknessM) *
         finiteNonNegative(slabLengthM) * std::sin(dip);
}

double bendingResistancePerM(double youngsModulusPa, double slabThicknessM, double bendRadiusM, double coefficient) {
  const double h = finiteNonNegative(slabThicknessM);
  const double rb = std::max(finiteNonNegative(bendRadiusM), 1.0e-6);
  return finiteNonNegative(coefficient) * finiteNonNegative(youngsModulusPa) * (h * h * h) / (rb * rb * rb);
}

double sinkingSpeedMps(double slabPullPerM, double bendingPerM, double mantleViscosityPaS, double dragCoefficient) {
  const double pull = std::isfinite(slabPullPerM) ? slabPullPerM : 0.0;
  const double bend = std::isfinite(bendingPerM) ? bendingPerM : 0.0;
  const double drag = std::max(finiteNonNegative(dragCoefficient) * finiteNonNegative(mantleViscosityPaS), 1.0e-6);
  return std::max(0.0, pull - bend) / drag;
}

SubductingSlab::SubductingSlab(const PlanetaryInterior& interior, const D3& trenchDirection,
                               const SubductionParams& params)
    : SubductingSlab(interior, trenchDirection, params.dipRadians, params) {}

SubductingSlab::SubductingSlab(const PlanetaryInterior& interior, const D3& trenchDirection, double dipRadians,
                               const SubductionParams& params)
    : interior_(&interior), params_(params) {
  radius_ = std::max(interior.radiusM(), 1.0);
  dipRadians_ = clampFinite(dipRadians, 1.0e-3, 0.5 * Pi, 0.7853981633974483);
  params_.dipRadians = dipRadians_;
  params_.nodeSpacingFraction = clampFinite(params_.nodeSpacingFraction, 1.0e-4, 0.25, 0.0025);
  params_.maxLengthFraction = clampFinite(params_.maxLengthFraction, 2.0 * params_.nodeSpacingFraction, 10.0, 0.35);
  params_.initialLengthFraction = clampFinite(params_.initialLengthFraction, params_.nodeSpacingFraction,
                                               params_.maxLengthFraction, 0.15);
  trench_ = normalized(trenchDirection);
  if (dot3(trench_, trench_) < 0.5) trench_ = D3{ 1.0, 0.0, 0.0 };
  D3 strike;
  tangentFrame(trench_, strike, dipDirection_);

  const double age = finiteNonNegative(params_.thermalAgeSeconds);
  thicknessM_ = lithosphereThicknessM(age, MantleThermalDiffusivity);
  const double refDepth = clampFinite(params_.mantleReferenceDepthFraction * radius_, 0.0, radius_, 0.0);
  const double mantleRefK = interior_->sampleInterior(trench_, refDepth).temperatureK;
  const double surfaceK = interior_->sampleInterior(trench_, 0.0).temperatureK;
  const double agingScale = std::max(finiteNonNegative(params_.thermalAgingScaleSeconds), 1.0);
  const double coldness = 1.0 - std::exp(-age / agingScale);
  // Old lithosphere enters cold; young lithosphere is still warm and has little negative buoyancy.
  trenchCoreK_ = std::max(1.0, mantleRefK - (mantleRefK - surfaceK) * coldness);

  nodes_.clear();
  const double spacing = params_.nodeSpacingFraction * radius_;
  const int count = std::max(1, static_cast<int>(std::llround(params_.initialLengthFraction * radius_ / spacing)));
  const double maxLength = params_.maxLengthFraction * radius_;
  for (int k = 0; k < count; k++) {
    const double downDip = (k + 0.5) * spacing;
    if (downDip > maxLength + 0.5 * spacing) break;
    nodes_.push_back(makeNode(downDip, trenchCoreK_));
  }
  if (nodes_.empty()) nodes_.push_back(makeNode(0.5 * spacing, trenchCoreK_));
  refreshDerived();
}

D3 SubductingSlab::directionAt(double downDipM) const {
  const double horizontal = downDipM * std::cos(dipRadians_);
  return movedDirection(trench_, dipDirection_, horizontal, D3{}, 0.0, radius_);
}

SlabNode SubductingSlab::makeNode(double downDipM, double temperatureK) const {
  SlabNode n;
  n.downDipM = std::max(0.0, downDipM);
  n.depthM = std::min(n.downDipM * std::sin(dipRadians_), radius_);
  n.normalizedDepth = n.depthM / radius_;
  const InteriorSample s = interior_->sampleInterior(directionAt(n.downDipM), n.depthM);
  n.ambientTemperatureK = s.temperatureK;
  n.pressurePa = s.pressurePa;
  n.densityKgM3 = s.densityKgM3;
  n.gravityMps2 = s.gravityMps2;
  n.slabTemperatureK = clampFinite(temperatureK, 1.0, 1.0e6, n.ambientTemperatureK);

  const double pore = clampFinite(params_.brittle.porePressureRatio, 0.0, 1.0, 0.4);
  const double eps = clampFinite(params_.brittle.strainRatePerS, 1.0e-30, 1.0e3, DuctileReferenceStrainRatePerS);
  n.criticalShearPa = coulombCriticalShearPa(params_.brittle.cohesionPa, params_.brittle.staticFriction,
                                             n.pressurePa, pore * n.pressurePa);
  const double ductileSlab = ductileShearStrengthPa(n.slabTemperatureK, eps);
  n.shearStrengthPa = std::min(n.criticalShearPa, ductileSlab);
  const bool insideDeepLimit = n.depthM <= deepQuakeDepthLimitM();
  n.brittle = insideDeepLimit && ductileSlab >= n.criticalShearPa;
  const bool ambientBrittle = ductileShearStrengthPa(n.ambientTemperatureK, eps) >= n.criticalShearPa;
  n.surroundingBrittle = ambientBrittle;
  n.deepQuake = n.brittle && !ambientBrittle;
  return n;
}

void SubductingSlab::refreshDerived() {
  lengthM_ = nodes_.empty() ? 0.0 : nodes_.back().downDipM;
  if (nodes_.empty() || !(thicknessM_ > 0.0)) {
    pullPerM_ = bendPerM_ = sinkMps_ = 0.0;
    return;
  }
  double meanBuoyancy = 0.0;
  for (const SlabNode& n : nodes_) {
    const double deltaT = std::max(0.0, n.ambientTemperatureK - n.slabTemperatureK);
    meanBuoyancy += n.densityKgM3 * finiteNonNegative(params_.thermalExpansionPerK) * deltaT * n.gravityMps2;
  }
  meanBuoyancy /= static_cast<double>(nodes_.size());
  pullPerM_ = meanBuoyancy * thicknessM_ * lengthM_ * std::sin(dipRadians_);
  bendPerM_ = sandbox::bendingResistancePerM(params_.youngsModulusPa, thicknessM_,
                                             params_.bendRadiusFraction * radius_, params_.bendingCoefficient);
  sinkMps_ = sandbox::sinkingSpeedMps(pullPerM_, bendPerM_, params_.mantleViscosityPaS, params_.dragCoefficient);
}

void SubductingSlab::step(double dt) {
  if (!(dt > 0.0) || !std::isfinite(dt) || nodes_.empty()) return;
  refreshDerived();
  const double advance = sinkMps_ * dt;
  if (advance > 0.0) {
    const double spacing = params_.nodeSpacingFraction * radius_;
    const double maxLength = params_.maxLengthFraction * radius_;
    for (SlabNode& n : nodes_) {
      const double oldT = n.slabTemperatureK;
      const double newDownDip = n.downDipM + advance;
      n = makeNode(newDownDip, oldT);
    }
    // Warm towards the ambient mantle with the half-space thermal time constant tau = h^2 / (pi^2 kappa).
    const double tau = thicknessM_ * thicknessM_ / (Pi * Pi * MantleThermalDiffusivity);
    const double warm = tau > 0.0 ? 1.0 - std::exp(-std::min(dt / tau, 700.0)) : 1.0;
    for (SlabNode& n : nodes_) {
      const double warmed = n.slabTemperatureK + (n.ambientTemperatureK - n.slabTemperatureK) * warm;
      n = makeNode(n.downDipM, std::max(1.0, warmed));
    }
    // Drop nodes past the down-dip end, then let new cold material enter at the trench so the node spacing
    // stays uniform even after a single large step.
    while (!nodes_.empty() && nodes_.back().downDipM > maxLength + 0.5 * spacing) nodes_.pop_back();
    int guard = 0;
    while (guard++ < 200000 && (nodes_.empty() || nodes_.front().downDipM > 1.5 * spacing)) {
      if (nodes_.empty()) {
        nodes_.push_back(makeNode(std::min(0.5 * spacing, maxLength), trenchCoreK_));
        break;
      }
      const double newPosition = nodes_.front().downDipM - spacing;
      if (newPosition > maxLength) break;
      nodes_.insert(nodes_.begin(), makeNode(std::max(newPosition, 0.5 * spacing), trenchCoreK_));
      if (newPosition <= 0.5 * spacing) break;
    }
  }
  refreshDerived();
}

double SubductingSlab::maxBrittleDepthM() const {
  double deepest = 0.0;
  for (const SlabNode& n : nodes_) {
    if (n.brittle) deepest = std::max(deepest, n.depthM);
  }
  return deepest;
}

SlabNode SubductingSlab::stateAtDepth(double depthM) const {
  SlabNode empty;
  if (!(depthM >= 0.0) || !std::isfinite(depthM) || nodes_.empty()) return empty;
  const double downDip = depthM / std::max(std::sin(dipRadians_), 1.0e-9);
  const SlabNode* best = nullptr;
  double bestDistance = std::numeric_limits<double>::infinity();
  for (const SlabNode& n : nodes_) {
    const double distance = std::fabs(n.downDipM - downDip);
    if (distance < bestDistance) {
      bestDistance = distance;
      best = &n;
    }
  }
  if (best != nullptr && bestDistance <= 0.75 * params_.nodeSpacingFraction * radius_) return *best;
  return empty;
}

// ---------------------------------------------------------------------------------------------------------------
// 3. Earthquakes
// ---------------------------------------------------------------------------------------------------------------

namespace {

// Fills the 8-neighbour (Moore) patch indices of idx that lie inside the grid and returns how many there are.
int fillNeighbours(int idx, int nx, int nz, int out[8]) {
  const int i = idx % nx;
  const int j = idx / nx;
  int count = 0;
  for (int dj = -1; dj <= 1; dj++) {
    for (int di = -1; di <= 1; di++) {
      if (di == 0 && dj == 0) continue;
      const int ni = i + di;
      const int nj = j + dj;
      if (ni < 0 || ni >= nx || nj < 0 || nj >= nz) continue;
      out[count++] = nj * nx + ni;
    }
  }
  return count;
}

// Connected clusters (8-neighbour) of patches flagged active, in deterministic row-major order.
std::vector<std::vector<int>> connectedClusters(const std::vector<char>& active, int nx, int nz) {
  const int n = static_cast<int>(active.size());
  std::vector<char> visited(static_cast<std::size_t>(n), 0);
  std::vector<std::vector<int>> clusters;
  std::deque<int> queue;
  for (int seed = 0; seed < n; seed++) {
    if (!active[seed] || visited[seed]) continue;
    std::vector<int> cluster;
    visited[seed] = 1;
    queue.push_back(seed);
    while (!queue.empty()) {
      const int a = queue.front();
      queue.pop_front();
      cluster.push_back(a);
      int neighbours[8];
      const int count = fillNeighbours(a, nx, nz, neighbours);
      for (int k = 0; k < count; k++) {
        const int b = neighbours[k];
        if (active[b] && !visited[b]) {
          visited[b] = 1;
          queue.push_back(b);
        }
      }
    }
    clusters.push_back(cluster);
  }
  return clusters;
}

Earthquake buildClusterEvent(const std::vector<FaultPatch>& patches, const std::vector<int>& cluster,
                             const std::vector<double>& slip, double shearModulusPa, double radius,
                             double alongStrikeLengthM, double patchLengthM, int id, int step, double timeSeconds) {
  Earthquake e;
  e.id = id;
  e.step = step;
  e.timeSeconds = timeSeconds;
  e.patchCount = static_cast<int>(cluster.size());
  double area = 0.0, slipArea = 0.0, depthArea = 0.0, maxSlip = 0.0, alongArea = 0.0;
  double minDepth = std::numeric_limits<double>::infinity();
  double maxDepth = 0.0, minAlong = std::numeric_limits<double>::infinity(), maxAlong = -std::numeric_limits<double>::infinity();
  for (int idx : cluster) {
    const FaultPatch& p = patches[static_cast<std::size_t>(idx)];
    const double s = idx < static_cast<int>(slip.size()) ? slip[static_cast<std::size_t>(idx)] : 0.0;
    area += p.areaM2;
    slipArea += s * p.areaM2;
    depthArea += p.depthM * p.areaM2;
    alongArea += p.alongStrikeM * p.areaM2;
    maxSlip = std::max(maxSlip, s);
    minDepth = std::min(minDepth, p.depthM);
    maxDepth = std::max(maxDepth, p.depthM);
    minAlong = std::min(minAlong, p.alongStrikeM);
    maxAlong = std::max(maxAlong, p.alongStrikeM);
  }
  e.areaM2 = area;
  e.meanSlipM = area > 0.0 ? slipArea / area : 0.0;
  e.maxSlipM = maxSlip;
  e.momentNm = seismicMomentNm(shearModulusPa, area, e.meanSlipM);
  e.magnitude = momentMagnitude(e.momentNm);
  e.minDepthM = std::isfinite(minDepth) ? minDepth : 0.0;
  e.maxDepthM = maxDepth;
  e.centroidDepthFraction = area > 0.0 && radius > 0.0 ? depthArea / area / radius : 0.0;
  if (alongStrikeLengthM > 0.0 && area > 0.0) {
    e.alongStrikeFraction = std::clamp(alongArea / area / alongStrikeLengthM, -0.5, 0.5);
    e.alongStrikeExtentFraction =
        std::isfinite(minAlong) ? std::clamp((maxAlong - minAlong + patchLengthM) / alongStrikeLengthM, 0.0, 1.0) : 0.0;
  }
  return e;
}

}  // namespace

double seismicMomentNm(double shearModulusPa, double ruptureAreaM2, double meanSlipM) {
  return finiteNonNegative(shearModulusPa) * finiteNonNegative(ruptureAreaM2) * finiteNonNegative(meanSlipM);
}

double momentMagnitude(double momentNm) {
  const double m0 = std::isfinite(momentNm) ? std::max(momentNm, 1.0) : 1.0;
  return (2.0 / 3.0) * std::log10(m0) - 6.07;
}

FaultSystem::FaultSystem(const PlanetaryInterior& interior, const D3& centerDirection, const FaultGridParams& params)
    : interior_(&interior), params_(params) {
  radius_ = std::max(interior.radiusM(), 1.0);
  nx_ = std::clamp(params_.alongStrikePatches, 1, 256);
  nz_ = std::clamp(params_.downDipPatches, 1, 256);
  params_.alongStrikePatches = nx_;
  params_.downDipPatches = nz_;
  params_.patchLengthFraction = clampFinite(params_.patchLengthFraction, 1.0e-4, 2.0, 0.025);
  params_.downDipWidthFraction = clampFinite(params_.downDipWidthFraction, 1.0e-4, 2.0, 0.05);
  params_.brittle.cohesionPa = finiteNonNegative(params_.brittle.cohesionPa);
  params_.brittle.staticFriction = clampFinite(params_.brittle.staticFriction, 0.0, 2.0, 0.6);
  params_.brittle.porePressureRatio = clampFinite(params_.brittle.porePressureRatio, 0.0, 1.0, 0.4);
  params_.brittle.strainRatePerS =
      clampFinite(params_.brittle.strainRatePerS, 1.0e-30, 1.0e3, DuctileReferenceStrainRatePerS);
  params_.dynamicFriction = clampFinite(params_.dynamicFriction, 0.0, params_.brittle.staticFriction, 0.0);
  params_.transferFraction = clampFinite(params_.transferFraction, 0.0, 0.99, 0.25);
  params_.shearModulusPa = std::max(finiteNonNegative(params_.shearModulusPa), 1.0e6);
  params_.plateVelocityFractionPerSecond = finiteNonNegative(params_.plateVelocityFractionPerSecond);
  params_.initialSlipDeficitFraction = finiteNonNegative(params_.initialSlipDeficitFraction);
  params_.rateA = clampFinite(params_.rateA, 1.0e-6, 1.0, 0.010);
  params_.rateB = clampFinite(params_.rateB, 0.0, 1.0, 0.015);
  params_.rateStateDuctileStrengthBoost = clampFinite(params_.rateStateDuctileStrengthBoost, 0.0, 1.0, 0.008);
  params_.rateReferenceVelocityFractionPerSecond =
      clampFinite(params_.rateReferenceVelocityFractionPerSecond, 1.0e-30, 1.0, 1.0e-13);
  params_.criticalSlipDistanceFraction = clampFinite(params_.criticalSlipDistanceFraction, 1.0e-16, 1.0, 5.0e-7);
  params_.radiationDampingPaSPerM = finiteNonNegative(params_.radiationDampingPaSPerM);
  params_.seismicVelocityThresholdMps = std::max(finiteNonNegative(params_.seismicVelocityThresholdMps), 1.0e-15);
  params_.maxSubstepsPerStep = std::clamp(params_.maxSubstepsPerStep, 1, 100000);

  params_.strikeAzimuth = std::isfinite(params_.strikeAzimuth) ? params_.strikeAzimuth : 0.0;
  center_ = normalized(centerDirection);
  if (dot3(center_, center_) < 0.5) center_ = D3{ 1.0, 0.0, 0.0 };
  tangentFrame(center_, strikeAxis_, dipAxis_);
  if (params_.strikeAzimuth != 0.0) {
    const double ca = std::cos(params_.strikeAzimuth), sa = std::sin(params_.strikeAzimuth);
    const D3 s0 = strikeAxis_, d0 = dipAxis_;
    strikeAxis_ = normalized(addVec(scaleVec(s0, ca), scaleVec(d0, sa)));
    dipAxis_ = normalized(addVec(scaleVec(d0, ca), scaleVec(s0, -sa)));
  }
  dipRadians_ = andersonDipRadians(params_.style, params_.brittle.staticFriction);
  patchLengthM_ = params_.patchLengthFraction * radius_;
  patchWidthDownDipM_ = params_.downDipWidthFraction * radius_ / static_cast<double>(nz_);
  totalDownDipM_ = params_.downDipWidthFraction * radius_;
  stiffnessPaPerM_ = params_.shearModulusPa / std::max(patchLengthM_, 1.0e-12);
  plateVelocityMps_ = params_.plateVelocityFractionPerSecond * radius_;

  const double dc = params_.criticalSlipDistanceFraction * radius_;
  const double v0 = params_.rateReferenceVelocityFractionPerSecond * radius_;
  const double theta0 = dc / std::max(v0, 1.0e-30);
  patches_.assign(static_cast<std::size_t>(nx_) * static_cast<std::size_t>(nz_), FaultPatch{});
  for (int j = 0; j < nz_; j++) {
    for (int i = 0; i < nx_; i++) {
      const int index = indexOf(i, j);
      FaultPatch& p = patches_[static_cast<std::size_t>(index)];
      p.strikeIndex = i;
      p.dipIndex = j;
      p.alongStrikeM = (static_cast<double>(i) - 0.5 * static_cast<double>(nx_ - 1)) * patchLengthM_;
      p.downDipM = (static_cast<double>(j) + 0.5) * patchWidthDownDipM_;
      p.depthM = p.downDipM * std::sin(dipRadians_);
      p.normalizedDepth = p.depthM / radius_;
      p.areaM2 = patchLengthM_ * patchWidthDownDipM_;
      const double horizontalDip = p.downDipM * std::cos(dipRadians_);
      p.direction = movedDirection(center_, strikeAxis_, p.alongStrikeM, dipAxis_, horizontalDip, radius_);
      p.slipDeficitM = params_.initialSlipDeficitFraction * radius_;
      p.stateThetaS = theta0;
      refreshPatch(index);
    }
  }
}

void FaultSystem::refreshPatch(int index) {
  FaultPatch& p = patches_[static_cast<std::size_t>(index)];
  const InteriorSample s = interior_->sampleInterior(p.direction, p.depthM);
  p.normalStressPa = s.pressurePa;
  p.porePressurePa = params_.brittle.porePressureRatio * p.normalStressPa;
  p.effectiveNormalStressPa = effectiveNormalStressPa(p.normalStressPa, params_.brittle.porePressureRatio);
  p.temperatureK = s.temperatureK;
  p.gravityMps2 = s.gravityMps2;
  p.densityKgM3 = s.densityKgM3;
  p.coulombStrengthPa = coulombCriticalShearPa(params_.brittle.cohesionPa, params_.brittle.staticFriction,
                                               p.normalStressPa, p.porePressurePa);
  p.ductileStrengthPa = ductileShearStrengthPa(p.temperatureK, params_.brittle.strainRatePerS);
  p.criticalShearPa = std::min(p.coulombStrengthPa, p.ductileStrengthPa);
  p.seismogenic = p.coulombStrengthPa <= p.ductileStrengthPa;  // brittle strength controls above the BDT
  // Rate-and-state patches are velocity weakening (a - b < 0) only where the effective a stays below rateB:
  // brittle patches use rateA unchanged, ductile patches get the strengthening boost added.
  p.velocityWeakening = p.seismogenic && params_.rateA < params_.rateB;
  p.shearStressPa = stiffnessPaPerM_ * p.slipDeficitM;
}

void FaultSystem::setPatchSlipDeficit(int strikeIndex, int dipIndex, double slipDeficitM) {
  if (strikeIndex < 0 || strikeIndex >= nx_ || dipIndex < 0 || dipIndex >= nz_) return;
  FaultPatch& p = patches_[static_cast<std::size_t>(indexOf(strikeIndex, dipIndex))];
  p.slipDeficitM = finiteNonNegative(slipDeficitM);
  p.shearStressPa = stiffnessPaPerM_ * p.slipDeficitM;
}

void FaultSystem::setPatchSlipDeficitFraction(int strikeIndex, int dipIndex, double fractionOfRadius) {
  setPatchSlipDeficit(strikeIndex, dipIndex, finiteNonNegative(fractionOfRadius) * radius_);
}

void FaultSystem::addPatchShearStress(int strikeIndex, int dipIndex, double deltaPa) {
  if (strikeIndex < 0 || strikeIndex >= nx_ || dipIndex < 0 || dipIndex >= nz_) return;
  if (!std::isfinite(deltaPa) || deltaPa == 0.0 || !(stiffnessPaPerM_ > 0.0)) return;
  FaultPatch& p = patches_[static_cast<std::size_t>(indexOf(strikeIndex, dipIndex))];
  const double ceiling = std::max(0.0, p.criticalShearPa) * 1.20;
  const double tau = std::clamp(p.shearStressPa + deltaPa, 0.0, std::max(ceiling, p.shearStressPa));
  p.slipDeficitM = tau / stiffnessPaPerM_;
  p.shearStressPa = stiffnessPaPerM_ * p.slipDeficitM;
}

int FaultSystem::seismogenicCount() const {
  int count = 0;
  for (const FaultPatch& p : patches_) {
    if (p.seismogenic) count++;
  }
  return count;
}

double FaultSystem::alongStrikeLengthM() const { return patchLengthM_ * static_cast<double>(nx_); }

const FaultPatch& FaultSystem::patch(int strikeIndex, int dipIndex) const {
  const int i = std::clamp(strikeIndex, 0, nx_ - 1);
  const int j = std::clamp(dipIndex, 0, nz_ - 1);
  return patches_[static_cast<std::size_t>(indexOf(i, j))];
}

double FaultSystem::largestMagnitude() const {
  double best = 0.0;
  for (const Earthquake& e : earthquakes_) best = std::max(best, e.magnitude);
  return best;
}

void FaultSystem::step(double dt) {
  if (!(dt > 0.0) || !std::isfinite(dt) || patches_.empty()) return;
  timeSeconds_ += dt;
  stepCount_ += 1;
  if (params_.rheology == FaultRheology::StickSlip) {
    stepStickSlip(dt);
  } else {
    stepRateState(dt);
  }
}

void FaultSystem::stepStickSlip(double dt) {
  for (FaultPatch& p : patches_) p.slipVelocityMps = 0.0;

  // 1. Elastic loading du/dt = v_pl and continuous aseismic creep on ductile patches (below the BDT).
  for (FaultPatch& p : patches_) {
    p.slipDeficitM += plateVelocityMps_ * dt;
    double tau = stiffnessPaPerM_ * p.slipDeficitM;
    if (!p.seismogenic && tau > p.criticalShearPa) {
      const double creep = (tau - p.criticalShearPa) / stiffnessPaPerM_;
      p.slipDeficitM = std::max(0.0, p.slipDeficitM - creep);
      p.slipM += creep;
      p.slipVelocityMps += creep;  // slip accumulated in this step; divided by dt at the end
      tau = stiffnessPaPerM_ * p.slipDeficitM;
    }
    p.shearStressPa = tau;
  }

  // 2. Patches at or above their critical shear stress fail; run the cascade if any do.
  bool anyFailing = false;
  for (const FaultPatch& p : patches_) {
    if (p.seismogenic && p.shearStressPa >= p.criticalShearPa * (1.0 - 1.0e-12) - 1.0e-9) {
      anyFailing = true;
      break;
    }
  }
  if (anyFailing) runStickSlipCascade();
  for (FaultPatch& p : patches_) p.slipVelocityMps /= dt;
}

void FaultSystem::runStickSlipCascade() {
  const int n = patchCount();
  auto failing = [&](int idx) {
    const FaultPatch& p = patches_[static_cast<std::size_t>(idx)];
    return p.seismogenic && p.shearStressPa >= p.criticalShearPa * (1.0 - 1.0e-12) - 1.0e-9;
  };
  std::vector<double> eventSlip(static_cast<std::size_t>(n), 0.0);
  std::vector<char> queued(static_cast<std::size_t>(n), 0);
  std::deque<int> queue;
  for (int idx = 0; idx < n; idx++) {
    if (failing(idx)) {
      queued[static_cast<std::size_t>(idx)] = 1;
      queue.push_back(idx);
    }
  }
  const int maxFailures = std::max(16, 40 * n);
  int failures = 0;
  while (!queue.empty() && failures < maxFailures) {
    const int idx = queue.front();
    queue.pop_front();
    queued[static_cast<std::size_t>(idx)] = 0;
    if (!failing(idx)) continue;
    FaultPatch& p = patches_[static_cast<std::size_t>(idx)];
    const double tauBefore = p.shearStressPa;
    // Drop to dynamic friction: slip until stress reaches the arrest level mu_d * effective normal stress.
    const double arrest = params_.dynamicFriction * p.effectiveNormalStressPa;
    const double drop = std::max(0.0, tauBefore - arrest);
    const double slip = drop / stiffnessPaPerM_;
    p.slipDeficitM = std::max(0.0, p.slipDeficitM - slip);
    p.shearStressPa = stiffnessPaPerM_ * p.slipDeficitM;
    p.slipM += slip;
    p.slipVelocityMps += slip;
    eventSlip[static_cast<std::size_t>(idx)] += slip;
    failures++;
    if (!(drop > 0.0)) continue;

    int neighbours[8];
    const int count = fillNeighbours(idx, nx_, nz_, neighbours);
    if (count <= 0) continue;
    const double share = params_.transferFraction * drop / static_cast<double>(count);
    for (int k = 0; k < count; k++) {
      const int nb = neighbours[k];
      FaultPatch& q = patches_[static_cast<std::size_t>(nb)];
      q.slipDeficitM += share / stiffnessPaPerM_;
      q.shearStressPa = stiffnessPaPerM_ * q.slipDeficitM;
      if (!q.seismogenic) {
        // Ductile neighbours absorb the transfer by aseismic creep and never join the rupture.
        if (q.shearStressPa > q.criticalShearPa) {
          const double creep = (q.shearStressPa - q.criticalShearPa) / stiffnessPaPerM_;
          q.slipDeficitM = std::max(0.0, q.slipDeficitM - creep);
          q.shearStressPa = stiffnessPaPerM_ * q.slipDeficitM;
          q.slipM += creep;
          q.slipVelocityMps += creep;
        }
      } else if (failing(nb) && !queued[static_cast<std::size_t>(nb)]) {
        queued[static_cast<std::size_t>(nb)] = 1;
        queue.push_back(nb);
      }
    }
  }

  // Connected ruptured patches form one earthquake each.
  std::vector<char> ruptured(static_cast<std::size_t>(n), 0);
  for (int i = 0; i < n; i++) ruptured[static_cast<std::size_t>(i)] = eventSlip[static_cast<std::size_t>(i)] > 0.0;
  const std::vector<std::vector<int>> clusters = connectedClusters(ruptured, nx_, nz_);
  for (const std::vector<int>& cluster : clusters) {
    earthquakes_.push_back(buildClusterEvent(patches_, cluster, eventSlip, params_.shearModulusPa, radius_,
                                             alongStrikeLengthM(), patchLengthM_, nextEventId_++, stepCount_,
                                             timeSeconds_));
  }
}

double FaultSystem::solveRateStateVelocity(const FaultPatch& p, double a, double thetaS) const {
  // Quasi-dynamic force balance on one patch:
  //   k u = C + sigma_eff [mu_0 + a ln(V/V0) + b ln(V0 theta / Dc)] + eta_v V
  // The right side is strictly increasing in V (a > 0, eta_v >= 0), so a bisection in log V is robust.
  const double vMin = 1.0e-12;  // m/s floor that keeps log(V) finite
  const double v0 = std::max(params_.rateReferenceVelocityFractionPerSecond * radius_, 1.0e-18);
  const double dc = std::max(params_.criticalSlipDistanceFraction * radius_, 1.0e-12);
  const double aEff = std::clamp(a, 1.0e-6, 1.0);
  const double b = std::clamp(params_.rateB, 0.0, 1.0);
  const double mu0 = params_.brittle.staticFriction;
  const double sigmaEff = std::max(0.0, p.effectiveNormalStressPa);
  const double eta = params_.radiationDampingPaSPerM;
  const double target = stiffnessPaPerM_ * p.slipDeficitM;
  const double stateTerm = b * std::log(std::max(v0 * std::max(thetaS, 1.0e-12), 1.0e-18) / dc);
  const double cohesion = params_.brittle.cohesionPa;
  auto residual = [&](double v) {
    const double friction = cohesion + sigmaEff * (mu0 + aEff * std::log(v / v0) + stateTerm);
    return friction + eta * v - target;
  };
  if (residual(vMin) >= 0.0) return vMin;
  double hi = std::max(v0, 1.0e-9);
  if (eta > 0.0) hi = std::max(hi, target / eta);
  if (!std::isfinite(hi) || hi < vMin) hi = vMin * 10.0;
  int guard = 0;
  while (residual(hi) < 0.0 && guard++ < 400) {
    hi *= 2.0;
    if (!std::isfinite(hi) || hi > 1.0e100) {
      hi = 1.0e100;
      break;
    }
  }
  double loLog = std::log(vMin);
  double hiLog = std::log(std::max(hi, vMin * 1.001));
  for (int it = 0; it < 64; it++) {
    const double midLog = 0.5 * (loLog + hiLog);
    if (residual(std::exp(midLog)) < 0.0) {
      loLog = midLog;
    } else {
      hiLog = midLog;
    }
  }
  return std::exp(0.5 * (loLog + hiLog));
}

void FaultSystem::stepRateState(double dt) {
  const int n = patchCount();
  const double dc = std::max(params_.criticalSlipDistanceFraction * radius_, 1.0e-12);
  const double vMin = 1.0e-12;
  std::vector<double> velocity(static_cast<std::size_t>(n), vMin);
  std::vector<double> stepSlip(static_cast<std::size_t>(n), 0.0);
  std::vector<double> peakVelocity(static_cast<std::size_t>(n), 0.0);
  double remaining = dt;
  const int maxSubsteps = params_.maxSubstepsPerStep;
  for (int sub = 0; sub < maxSubsteps && remaining > 0.0; sub++) {
    // 1. Slip velocity from friction + radiation damping, and a stable substep for the aging law and slip.
    double h = remaining;
    for (int i = 0; i < n; i++) {
      const FaultPatch& p = patches_[static_cast<std::size_t>(i)];
      const double aEff = params_.rateA + (p.velocityWeakening ? 0.0 : params_.rateStateDuctileStrengthBoost);
      velocity[static_cast<std::size_t>(i)] =
          solveRateStateVelocity(p, aEff, p.stateThetaS);
      if (velocity[static_cast<std::size_t>(i)] > 0.0) {
        h = std::min(h, 0.25 * dc / velocity[static_cast<std::size_t>(i)]);
      }
    }
    if (!(h > 0.0) || !std::isfinite(h)) h = remaining;
    h = std::min(h, remaining);

    for (int i = 0; i < n; i++) {
      FaultPatch& p = patches_[static_cast<std::size_t>(i)];
      const double v = velocity[static_cast<std::size_t>(i)];
      // du/dt = v_pl - v_slip
      p.slipDeficitM = std::max(0.0, p.slipDeficitM + (plateVelocityMps_ - v) * h);
      const double incrementalSlip = v * h;
      p.slipM += incrementalSlip;
      stepSlip[static_cast<std::size_t>(i)] += incrementalSlip;
      peakVelocity[static_cast<std::size_t>(i)] = std::max(peakVelocity[static_cast<std::size_t>(i)], v);
      // Aging law d(theta)/dt = 1 - V theta / Dc integrated exactly for constant V over h.
      if (v > vMin) {
        const double steady = dc / v;
        const double decay = std::exp(-std::min(v * h / dc, 700.0));
        p.stateThetaS = steady + (p.stateThetaS - steady) * decay;
      } else {
        p.stateThetaS += h;
      }
      p.stateThetaS = std::max(p.stateThetaS, 1.0e-12);
      p.shearStressPa = stiffnessPaPerM_ * p.slipDeficitM;
    }
    remaining -= h;
  }
  for (int i = 0; i < n; i++) {
    FaultPatch& p = patches_[static_cast<std::size_t>(i)];
    p.slipVelocityMps = dt > 0.0 ? stepSlip[static_cast<std::size_t>(i)] / dt : 0.0;
  }
  recordRateStateEvents(stepSlip, peakVelocity);
}

void FaultSystem::recordRateStateEvents(const std::vector<double>& stepSlip,
                                        const std::vector<double>& peakVelocity) {
  const int n = patchCount();
  std::vector<char> seismic(static_cast<std::size_t>(n), 0);
  for (int i = 0; i < n; i++) {
    const double v = peakVelocity[static_cast<std::size_t>(i)];
    const double slip = stepSlip[static_cast<std::size_t>(i)];
    seismic[static_cast<std::size_t>(i)] = (v >= params_.seismicVelocityThresholdMps && slip > 0.0) ? 1 : 0;
  }
  const std::vector<std::vector<int>> clusters = connectedClusters(seismic, nx_, nz_);
  for (const std::vector<int>& cluster : clusters) {
    earthquakes_.push_back(buildClusterEvent(patches_, cluster, stepSlip, params_.shearModulusPa, radius_,
                                             alongStrikeLengthM(), patchLengthM_, nextEventId_++, stepCount_,
                                             timeSeconds_));
  }
}

// ---------------------------------------------------------------------------------------------------------------
// 4. A tectonic region
// ---------------------------------------------------------------------------------------------------------------

namespace {

D3 regionCenter(const D3& direction) {
  const D3 c = normalized(direction);
  return dot3(c, c) < 0.5 ? D3{ 1.0, 0.0, 0.0 } : c;
}

D3 offsetDirection(const D3& center, double alongStrike, double alongDip) {
  D3 strike, dip;
  tangentFrame(center, strike, dip);
  return normalized(addVec(center, addVec(scaleVec(strike, alongStrike), scaleVec(dip, alongDip))));
}

}  // namespace

TectonicRegionParams::TectonicRegionParams() {
  thrust.style = FaultStyle::Thrust;
  thrust.rheology = FaultRheology::StickSlip;
  normal.style = FaultStyle::Normal;
  normal.rheology = FaultRheology::StickSlip;
  strikeSlip.style = FaultStyle::StrikeSlip;
  strikeSlip.rheology = FaultRheology::RateState;
  strikeSlip.alongStrikePatches = 3;
  strikeSlip.downDipPatches = 4;
}

TectonicRegionParams smallWorldTectonicParams(double radiusM) {
  TectonicRegionParams p;
  const double radius = std::isfinite(radiusM) && radiusM > 0.0 ? radiusM : 3000.0;
  // Two and a half times the radius of cold lithosphere: thick enough that slab pull beats bending and the
  // slab's thermal time constant lasts a play session, while its thickness stays a fixed fraction of R.
  const double thickness = 2.4 * radius;
  const double alpha = 2.32;
  p.slab.thermalAgeSeconds = (thickness / alpha) * (thickness / alpha) / MantleThermalDiffusivity;
  p.slab.thermalAgingScaleSeconds = p.slab.thermalAgeSeconds / 3.0;
  p.slab.bendRadiusFraction = 1.0;
  p.slab.bendingCoefficient = 1.0e-4;
  p.slab.mantleViscosityPaS = 1.0e19;
  // Rate-and-state friction has a hard 1e-12 m/s slip floor; the survival plate rate must clear it.
  p.strikeSlip.plateVelocityFractionPerSecond = std::max(2.0e-15, 4.0e-12 / radius);
  // Bound the work of one rate-state step during a seismic event so a live frame does not stall.
  p.strikeSlip.maxSubstepsPerStep = 1024;
  p.initialStressFraction = 0.5;
  return p;
}

TectonicRegion::TectonicRegion(const PlanetaryInterior& interior, const D3& centerDirection,
                               const TectonicRegionParams& params)
    : interior_(&interior),
      params_(params),
      center_(regionCenter(centerDirection)),
      radius_(std::max(interior.radiusM(), 1.0)),
      slab_(interior, centerDirection, params.slab),
      thrust_(interior, center_, params.thrust),
      normal_(interior, offsetDirection(center_, 0.38, 0.12), params.normal),
      strikeSlip_(interior, offsetDirection(center_, -0.32, -0.24), params.strikeSlip) {
  const double fraction = clampFinite(params_.initialStressFraction, 0.0, 0.999, 0.0);
  if (fraction <= 0.0) return;
  auto preload = [&](FaultSystem& f) {
    const double stiffness = f.stiffnessPaPerM();
    if (!(stiffness > 0.0)) return;
    for (int j = 0; j < f.downDipPatches(); j++) {
      for (int i = 0; i < f.alongStrikePatches(); i++) {
        const FaultPatch& patch = f.patch(i, j);
        if (patch.seismogenic) f.setPatchSlipDeficit(i, j, fraction * patch.criticalShearPa / stiffness);
      }
    }
  };
  preload(thrust_);
  preload(normal_);
  preload(strikeSlip_);
}

void TectonicRegion::recordNewEvents(TectonicFeature feature, const FaultSystem& fault, std::size_t before) {
  const std::vector<Earthquake>& events = fault.earthquakes();
  for (std::size_t i = before; i < events.size(); i++) {
    TectonicEvent e;
    e.feature = feature;
    e.style = fault.params().style;
    e.rheology = fault.params().rheology;
    e.quake = events[i];
    pending_.push_back(e);
    totalEvents_++;
  }
}

const FaultSystem& TectonicRegion::fault(int index) const {
  switch (index) {
    case 0: return thrust_;
    case 1: return normal_;
    default: return strikeSlip_;
  }
}

D3 TectonicRegion::epicenterDirection(TectonicFeature feature) const {
  switch (feature) {
    case TectonicFeature::ThrustStickSlip: return center_;
    case TectonicFeature::NormalStickSlip: return offsetDirection(center_, 0.38, 0.12);
    case TectonicFeature::StrikeSlipRateState: return offsetDirection(center_, -0.32, -0.24);
  }
  return center_;
}

int TectonicRegion::deepQuakeNodeCount() const {
  int count = 0;
  for (const SlabNode& node : slab_.nodes()) {
    if (node.deepQuake) count++;
  }
  return count;
}

void TectonicRegion::step(double dt) {
  if (!(dt > 0.0) || !std::isfinite(dt)) return;
  time_ += dt;
  slab_.step(dt);

  std::size_t before = thrust_.earthquakes().size();
  thrust_.step(dt);
  recordNewEvents(TectonicFeature::ThrustStickSlip, thrust_, before);

  before = normal_.earthquakes().size();
  normal_.step(dt);
  recordNewEvents(TectonicFeature::NormalStickSlip, normal_, before);

  before = strikeSlip_.earthquakes().size();
  strikeSlip_.step(dt);
  recordNewEvents(TectonicFeature::StrikeSlipRateState, strikeSlip_, before);
}

// ---------------------------------------------------------------------------------------------------------------
// 5. Planet-scale plates
// ---------------------------------------------------------------------------------------------------------------

namespace {

uint64_t plateRngNext(uint64_t& s) {
  s += 0x9e3779b97f4a7c15ull;
  uint64_t z = s;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

double plateRng01(uint64_t& s) { return (plateRngNext(s) >> 11) * (1.0 / 9007199254740992.0); }

D3 plateRandomUnit(uint64_t& s) {
  const double z = 2.0 * plateRng01(s) - 1.0, a = 2.0 * Pi * plateRng01(s), r = std::sqrt(std::max(0.0, 1.0 - z * z));
  return D3{ r * std::cos(a), r * std::sin(a), z };
}

}  // namespace

PlateTectonics::PlateTectonics(const PlanetaryInterior& interior, const PlateWorldParams& params)
    : interior_(&interior), params_(params) {
  radius_ = std::max(interior.radiusM(), 1.0);
  params_.maxBoundaries = std::clamp(params_.maxBoundaries, 1, 32);
  params_.initialStressFraction =
      std::isfinite(params_.initialStressFraction) ? std::clamp(params_.initialStressFraction, 0.0, 0.999) : 0.0;
  params_.maxPlates = std::clamp(params_.maxPlates, params_.plateCount > 0 ? params_.plateCount : 3, 12);
  params_.scarpSlipGain = std::isfinite(params_.scarpSlipGain) ? std::max(params_.scarpSlipGain, 0.0) : 0.0;
  params_.scarpCapFraction = std::isfinite(params_.scarpCapFraction) ? std::clamp(params_.scarpCapFraction, 0.0, 0.05) : 0.0;
  rng_ = params_.seed ^ 0x51ed270b6c3a9f41ull;
  nextEpoch_ = params_.evolutionIntervalSeconds > 0.0 && std::isfinite(params_.evolutionIntervalSeconds)
                   ? params_.evolutionIntervalSeconds
                   : std::numeric_limits<double>::infinity();
  buildPlates(params_.seed);
  buildBoundaries();
  buildFaultsAndSlabs();
  volcanoes_ = std::make_unique<VolcanoWorld>(*interior_, params_.seed ^ 0x3c6ef372fe94f82bull);
  volcanoes_->placeVents(arcs_);
}

PlateTectonics::~PlateTectonics() = default;

void PlateTectonics::buildPlates(uint64_t rngSeed) {
  uint64_t s = rngSeed ^ 0x9e3779b97f4a7c15ull;
  int count = params_.plateCount;
  if (count <= 0) count = 5 + static_cast<int>(plateRngNext(s) % 3ull);
  count = std::clamp(count, 3, 10);
  params_.plateCount = count;
  plates_.reserve(static_cast<std::size_t>(count));
  const double golden = Pi * (3.0 - std::sqrt(5.0));
  for (int i = 0; i < count; i++) {
    Plate p;
    const double z = 1.0 - 2.0 * (i + 0.5) / count, rad = std::sqrt(std::max(0.0, 1.0 - z * z));
    const double theta = golden * i + 0.8 * (plateRng01(s) - 0.5);
    const D3 jitter{ plateRng01(s) - 0.5, plateRng01(s) - 0.5, plateRng01(s) - 0.5 };
    p.seed = normalized(D3{ rad * std::cos(theta) + 0.22 * jitter.x, z + 0.22 * jitter.y, rad * std::sin(theta) + 0.22 * jitter.z });
    p.eulerAxis = plateRandomUnit(s);
    p.angularSpeed = 2.0e-15 * (0.7 + 0.9 * plateRng01(s));
    p.oceanic = plateRng01(s) < 0.6;
    p.age = plateRng01(s);
    plates_.push_back(p);
  }
}

void PlateTectonics::buildBoundaries() {
  arcs_.clear();
  const int P = plateCount();
  if (P < 2) return;
  const int samples = 96;
  std::vector<int> own(static_cast<std::size_t>(samples));
  std::vector<D3> dirs(static_cast<std::size_t>(samples));
  auto owner = [&](const D3& n) {
    int best = 0;
    double bd = dot3(n, plates_[0].seed);
    for (int k = 1; k < P; k++) {
      const double d = dot3(n, plates_[static_cast<std::size_t>(k)].seed);
      if (d > bd) {
        bd = d;
        best = k;
      }
    }
    return best;
  };
  for (int a = 0; a < P; a++) {
    for (int b = a + 1; b < P; b++) {
      const D3 sa = plates_[static_cast<std::size_t>(a)].seed, sb = plates_[static_cast<std::size_t>(b)].seed;
      D3 d = addVec(sa, scaleVec(sb, -1.0));
      const double dl = std::sqrt(dot3(d, d));
      if (dl < 1.0e-6) continue;
      d = scaleVec(d, 1.0 / dl);
      const D3 ref = std::fabs(d.y) < 0.9 ? D3{ 0.0, 1.0, 0.0 } : D3{ 1.0, 0.0, 0.0 };
      const D3 e1 = normalized(crossVec(d, ref)), e2 = crossVec(d, e1);
      for (int j = 0; j < samples; j++) {
        const double phi = 2.0 * Pi * j / samples;
        dirs[static_cast<std::size_t>(j)] = normalized(addVec(scaleVec(e1, std::cos(phi)), scaleVec(e2, std::sin(phi))));
        own[static_cast<std::size_t>(j)] = owner(dirs[static_cast<std::size_t>(j)]);
      }
      // On the bisector of a and b those two seeds are equally near. A sample belongs to their shared edge
      // when no third plate is nearer, so the edge is a contiguous run of samples owned by a or b.
      int anchor = -1;
      for (int j = 0; j < samples; j++) {
        const int o = own[static_cast<std::size_t>(j)];
        if (o != a && o != b) {
          anchor = j;
          break;
        }
      }
      if (anchor < 0) continue;
      for (int k = 0; k < samples;) {
        const int j = (anchor + 1 + k) % samples;
        const int oj = own[static_cast<std::size_t>(j)];
        if (oj != a && oj != b) {
          k++;
          continue;
        }
        const int runStart = k;
        while (k < samples) {
          const int ok = own[static_cast<std::size_t>((anchor + 1 + k) % samples)];
          if (ok != a && ok != b) break;
          k++;
        }
        if (k - runStart < 2) continue;
        const int j0 = (anchor + 1 + runStart) % samples, j1 = (anchor + k) % samples;
        const int before = (j0 - 1 + samples) % samples, after = (j1 + 1) % samples;
        const D3 s0 = normalized(addVec(dirs[static_cast<std::size_t>(before)], dirs[static_cast<std::size_t>(j0)]));
        const D3 s1 = normalized(addVec(dirs[static_cast<std::size_t>(j1)], dirs[static_cast<std::size_t>(after)]));
        const double len = std::acos(std::clamp(dot3(s0, s1), -1.0, 1.0));
        if (!(len > 0.08)) continue;
        const D3 mid = normalized(addVec(s0, s1));
        const int mo = owner(mid);
        if (mo != a && mo != b) continue;
        const D3 nrm = crossVec(s0, s1);
      const double nl = std::sqrt(dot3(nrm, nrm));
      if (nl < 1.0e-9) continue;
        PlateBoundaryArc arc;
        arc.plateA = a;
        arc.plateB = b;
        arc.start = s0;
        arc.end = s1;
        arc.mid = mid;
        arc.normal = scaleVec(nrm, 1.0 / nl);
        arc.lengthRad = len;
        arc.lengthM = len * radius_;
        arc.carriedLoad = params_.initialStressFraction;
        // Motion of plate B relative to plate A at the middle of the boundary, split into convergence, lateral slip
        // (along the arc) and the total relative speed.
        const D3 along = normalized(crossVec(arc.normal, mid));
        D3 toward = addVec(sb, scaleVec(sa, -1.0));
        toward = addVec(toward, scaleVec(mid, -dot3(toward, mid)));
        const double tl = std::sqrt(dot3(toward, toward));
        const D3 nrmDir = tl > 1.0e-9 ? scaleVec(toward, 1.0 / tl) : normalized(crossVec(mid, along));
        const D3 vA = scaleVec(crossVec(plates_[static_cast<std::size_t>(a)].eulerAxis, mid), plates_[static_cast<std::size_t>(a)].angularSpeed * radius_);
        const D3 vB = scaleVec(crossVec(plates_[static_cast<std::size_t>(b)].eulerAxis, mid), plates_[static_cast<std::size_t>(b)].angularSpeed * radius_);
        const D3 vRel = addVec(vB, scaleVec(vA, -1.0));
        const double speed = std::sqrt(dot3(vRel, vRel));
        if (!(speed > 1.0e-16)) continue;
        arc.relativeSpeedMps = speed;
        const double conv = -dot3(vRel, nrmDir);
        const double lat = dot3(vRel, along);
        arc.convergenceMps = conv;
        arc.divergenceMps = std::max(0.0, -conv);
        arc.lateralMps = lat;
        if (conv > 0.30 * speed) arc.style = PlateBoundaryStyle::Convergent;
        else if (conv < -0.30 * speed) arc.style = PlateBoundaryStyle::Divergent;
        else arc.style = PlateBoundaryStyle::Transform;
        if (arc.style == PlateBoundaryStyle::Convergent) {
          arc.faultStyle = FaultStyle::Thrust;
          arc.rheology = FaultRheology::StickSlip;
          arc.amplitudeFrac = 0.012;
          arc.widthFrac = 0.050;
        } else if (arc.style == PlateBoundaryStyle::Divergent) {
          arc.faultStyle = FaultStyle::Normal;
          arc.rheology = FaultRheology::StickSlip;
          arc.amplitudeFrac = 0.008;
          arc.widthFrac = 0.045;
        } else {
          arc.faultStyle = FaultStyle::StrikeSlip;
          arc.rheology = FaultRheology::RateState;
          arc.amplitudeFrac = 0.005;
          arc.widthFrac = 0.035;
        }
        if (arc.style == PlateBoundaryStyle::Convergent) {
          const bool oa = plates_[static_cast<std::size_t>(a)].oceanic, ob = plates_[static_cast<std::size_t>(b)].oceanic;
          int sub, over;
          if (oa != ob) {
            sub = oa ? a : b;
            over = oa ? b : a;
          } else {
            sub = plates_[static_cast<std::size_t>(a)].age >= plates_[static_cast<std::size_t>(b)].age ? a : b;
            over = sub == a ? b : a;
          }
          arc.subductingPlate = sub;
          arc.overridingPlate = over;
          D3 op = addVec(plates_[static_cast<std::size_t>(over)].seed, scaleVec(mid, -dot3(plates_[static_cast<std::size_t>(over)].seed, mid)));
          const double ol = std::sqrt(dot3(op, op));
          arc.sideSign = ol > 1.0e-9 && dot3(op, arc.normal) < 0.0 ? -1.0 : 1.0;
        }
        double rate = 0.0;
        if (arc.style == PlateBoundaryStyle::Convergent) rate = std::max(conv, 0.40 * speed);
        else if (arc.style == PlateBoundaryStyle::Divergent) rate = std::max(-conv, 0.40 * speed);
        else rate = std::max(std::fabs(lat), 0.50 * speed);
        const double floor = arc.rheology == FaultRheology::RateState ? std::max(2.0e-15, 4.0e-12 / radius_) : 1.0e-15;
        arc.plateVelocityMps = std::max(rate / radius_, floor) * radius_;
        arcs_.push_back(arc);
      }
    }
  }
  std::sort(arcs_.begin(), arcs_.end(), [](const PlateBoundaryArc& x, const PlateBoundaryArc& y) {
    if (x.lengthM != y.lengthM) return x.lengthM > y.lengthM;
    if (x.plateA != y.plateA) return x.plateA < y.plateA;
    return x.plateB < y.plateB;
  });
  if (static_cast<int>(arcs_.size()) > params_.maxBoundaries) arcs_.resize(static_cast<std::size_t>(params_.maxBoundaries));
  // A world with no convergent edge would have no slab: turn the edge that is closest to convergence into one.
  bool anyConvergent = false;
  for (const PlateBoundaryArc& q : arcs_) anyConvergent = anyConvergent || q.style == PlateBoundaryStyle::Convergent;
  if (!anyConvergent && !arcs_.empty()) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < arcs_.size(); i++)
      if (arcs_[i].convergenceMps > arcs_[best].convergenceMps) best = i;
    PlateBoundaryArc& q = arcs_[best];
    q.style = PlateBoundaryStyle::Convergent;
    q.faultStyle = FaultStyle::Thrust;
    q.rheology = FaultRheology::StickSlip;
    q.amplitudeFrac = 0.012;
    q.widthFrac = 0.050;
    const bool oa = plates_[static_cast<std::size_t>(q.plateA)].oceanic, ob = plates_[static_cast<std::size_t>(q.plateB)].oceanic;
    int sub, over;
    if (oa != ob) {
      sub = oa ? q.plateA : q.plateB;
      over = oa ? q.plateB : q.plateA;
    } else {
      sub = plates_[static_cast<std::size_t>(q.plateA)].age >= plates_[static_cast<std::size_t>(q.plateB)].age ? q.plateA : q.plateB;
      over = sub == q.plateA ? q.plateB : q.plateA;
    }
    q.subductingPlate = sub;
    q.overridingPlate = over;
    D3 op = addVec(plates_[static_cast<std::size_t>(over)].seed, scaleVec(q.mid, -dot3(plates_[static_cast<std::size_t>(over)].seed, q.mid)));
    const double ol = std::sqrt(dot3(op, op));
    q.sideSign = ol > 1.0e-9 && dot3(op, q.normal) < 0.0 ? -1.0 : 1.0;
    q.plateVelocityMps = std::max(q.plateVelocityMps, 1.0e-15 * radius_);
  }
}

void PlateTectonics::buildFaultsAndSlabs(const std::vector<PlateBoundaryArc>* old) {
  std::vector<char> oldMatched(old ? old->size() : 0, 0);
  faults_.clear();
  slabs_.clear();
  slabArc_.clear();
  faults_.reserve(arcs_.size());
  slabs_.reserve(arcs_.size());
  for (std::size_t i = 0; i < arcs_.size(); i++) {
    PlateBoundaryArc& arc = arcs_[i];
    // A boundary that continues a previous boundary keeps its scarps and hands its load to the new fault; a boundary
    // with no old partner is a fault born at this epoch, and an old boundary with no new partner is retired.
    if (old) {
      int best = -1;
      double bestAngle = 0.30;
      for (std::size_t k = 0; k < old->size(); k++) {
        if (oldMatched[k]) continue;
        const double a = std::acos(std::clamp(dot3((*old)[k].mid, arc.mid), -1.0, 1.0));
        if (a < bestAngle) {
          bestAngle = a;
          best = static_cast<int>(k);
        }
      }
      if (best >= 0) {
        oldMatched[static_cast<std::size_t>(best)] = 1;
        arc.scarpOffsetM = (*old)[static_cast<std::size_t>(best)].scarpOffsetM;
        arc.scarpCentre = (*old)[static_cast<std::size_t>(best)].scarpCentre;
        arc.scarpSpan = (*old)[static_cast<std::size_t>(best)].scarpSpan;
        arc.carriedLoad = std::clamp((*old)[static_cast<std::size_t>(best)].carriedLoad, 0.10, 0.95);
      } else {
        born_++;
      }
    }
    D3 strike0, dip0;
    tangentFrame(arc.mid, strike0, dip0);
    const D3 along = normalized(crossVec(arc.normal, arc.mid));
    FaultGridParams gp;
    gp.style = arc.faultStyle;
    gp.rheology = arc.rheology;
    gp.alongStrikePatches = std::clamp(static_cast<int>(std::lround(arc.lengthRad / 0.07)), 3, 10);
    gp.patchLengthFraction = arc.lengthRad / gp.alongStrikePatches;
    gp.downDipPatches = 5;
    gp.downDipWidthFraction = 0.05;
    gp.strikeAzimuth = std::atan2(dot3(along, dip0), dot3(along, strike0));
    gp.plateVelocityFractionPerSecond = arc.plateVelocityMps / radius_;
    gp.maxSubstepsPerStep = 1024;
    arc.faultIndex = static_cast<int>(faults_.size());
    faults_.emplace_back(*interior_, arc.mid, gp);
    FaultSystem& f = faults_.back();
    const double k = f.stiffnessPaPerM();
    const double preload = std::clamp(arc.carriedLoad, 0.0, 0.95);
    if (k > 0.0 && preload > 0.0) {
      for (int j = 0; j < f.downDipPatches(); j++) {
        for (int ii = 0; ii < f.alongStrikePatches(); ii++) {
          const FaultPatch& p = f.patch(ii, j);
          if (p.seismogenic) f.setPatchSlipDeficit(ii, j, preload * p.criticalShearPa / k);
        }
      }
    }
    if (arc.style == PlateBoundaryStyle::Convergent) {
      const SubductionParams sp = smallWorldTectonicParams(radius_).slab;
      arc.slabIndex = static_cast<int>(slabs_.size());
      slabArc_.push_back(static_cast<int>(i));
      slabs_.emplace_back(*interior_, arc.mid, sp);
    }
  }
  if (old)
    for (std::size_t k = 0; k < oldMatched.size(); k++)
      if (!oldMatched[k]) retired_++;
}

int PlateTectonics::plateAt(const D3& dir) const {
  if (plates_.empty()) return -1;
  const D3 n = normalized(dir);
  int best = 0;
  double bd = dot3(n, plates_[0].seed);
  for (std::size_t k = 1; k < plates_.size(); k++) {
    const double d = dot3(n, plates_[k].seed);
    if (d > bd) {
      bd = d;
      best = static_cast<int>(k);
    }
  }
  return best;
}

D3 PlateTectonics::plateVelocityMps(int plate, const D3& at) const {
  if (plate < 0 || plate >= plateCount()) return D3{};
  const Plate& p = plates_[static_cast<std::size_t>(plate)];
  return scaleVec(crossVec(p.eulerAxis, normalized(at)), p.angularSpeed * radius_);
}

bool PlateTectonics::oceanic(int plate) const {
  return plate >= 0 && plate < plateCount() && plates_[static_cast<std::size_t>(plate)].oceanic;
}

int PlateTectonics::nearestFault(const D3& dir, double* angleRad) const {
  int best = -1;
  double ba = 0.0;
  const D3 n = normalized(dir);
  for (int i = 0; i < faultCount(); i++) {
    const double a = std::acos(std::clamp(dot3(n, arcs_[static_cast<std::size_t>(i)].mid), -1.0, 1.0));
    if (best < 0 || a < ba) {
      best = i;
      ba = a;
    }
  }
  if (angleRad) *angleRad = ba;
  return best;
}

int PlateTectonics::nearestSlab(const D3& dir, double* angleRad) const {
  int best = -1;
  double ba = 0.0;
  const D3 n = normalized(dir);
  for (int i = 0; i < slabCount(); i++) {
    const double a = std::acos(std::clamp(dot3(n, arcs_[static_cast<std::size_t>(slabArc_[static_cast<std::size_t>(i)])].mid), -1.0, 1.0));
    if (best < 0 || a < ba) {
      best = i;
      ba = a;
    }
  }
  if (angleRad) *angleRad = ba;
  return best;
}

void PlateTectonics::transferEventStress(const TectonicEvent& e) {
  if (e.faultIndex < 0 || e.faultIndex >= faultCount()) return;
  const FaultSystem& src = faults_[static_cast<std::size_t>(e.faultIndex)];
  const PlateBoundaryArc& srcArc = arcs_[static_cast<std::size_t>(e.faultIndex)];
  const double drop = std::clamp(src.stiffnessPaPerM() * e.quake.meanSlipM, 0.0, 2.0e9);
  const double area = std::max(e.quake.areaM2, 1.0);
  if (!(drop > 0.0)) return;
  const double reach = 1.25 * radius_;
  for (int j = 0; j < faultCount(); j++) {
    if (j == e.faultIndex) continue;
    FaultSystem& dst = faults_[static_cast<std::size_t>(j)];
    bool touched = false;
    for (int jj = 0; jj < dst.downDipPatches(); jj++) {
      for (int ii = 0; ii < dst.alongStrikePatches(); ii++) {
        const FaultPatch& p = dst.patch(ii, jj);
        if (!p.seismogenic) continue;
        const double angle = std::acos(std::clamp(dot3(srcArc.mid, p.direction), -1.0, 1.0));
        const double r = angle * radius_;
        if (r > reach) continue;
        // Elastic stress change falls off as area / r^2 from the ruptured patch; a small structural factor keeps
        // the hand-over modest so one quake nudges a neighbour's clock instead of breaking it instantly.
        const double dtau = 0.05 * drop * area / (Pi * r * r + area);
        if (!(dtau > 1.0e-6)) continue;
        dst.addPatchShearStress(ii, jj, dtau);
        touched = true;
      }
    }
    if (touched) transfers_++;
  }
}

void PlateTectonics::step(double dt) {
  if (!(dt > 0.0) || !std::isfinite(dt)) return;
  time_ += dt;
  for (SubductingSlab& s : slabs_) s.step(dt);
  std::vector<TectonicEvent> fresh;
  for (int i = 0; i < faultCount(); i++) {
    FaultSystem& f = faults_[static_cast<std::size_t>(i)];
    const PlateBoundaryArc& arc = arcs_[static_cast<std::size_t>(i)];
    const std::size_t before = f.earthquakes().size();
    f.step(dt);
    const std::vector<Earthquake>& eq = f.earthquakes();
    for (std::size_t k = before; k < eq.size(); k++) {
      TectonicEvent e;
      e.feature = arc.style == PlateBoundaryStyle::Convergent ? TectonicFeature::ThrustStickSlip
                  : arc.style == PlateBoundaryStyle::Divergent ? TectonicFeature::NormalStickSlip
                                                              : TectonicFeature::StrikeSlipRateState;
      e.style = arc.faultStyle;
      e.rheology = arc.rheology;
      e.quake = eq[k];
      e.faultIndex = i;
      e.epicenter = arc.mid;
      fresh.push_back(e);
    }
  }
  // Cross-fault stress transfer happens after every fault has stepped, so the result does not depend on fault order.
  // Large quakes raise a fresh scarp on their own boundary and feed the moment that drives the next plate epoch.
  for (const TectonicEvent& e : fresh) {
    pending_.push_back(e);
    totalEvents_++;
    if (e.faultIndex >= 0 && e.faultIndex < static_cast<int>(arcs_.size())) {
      PlateBoundaryArc& a = arcs_[static_cast<std::size_t>(e.faultIndex)];
      a.epochMoment += e.quake.momentNm;
      if (e.quake.magnitude >= params_.scarpMinMagnitude && e.quake.meanSlipM > 0.0) {
        const bool first = a.scarpOffsetM <= 0.0;
        const double cap = std::max(0.0, params_.scarpCapFraction * radius_);
        a.scarpOffsetM = std::min(cap, a.scarpOffsetM + params_.scarpSlipGain * e.quake.meanSlipM);
        const double extent = e.quake.alongStrikeExtentFraction > 0.0 ? e.quake.alongStrikeExtentFraction : 0.25;
        const double centre = std::clamp(0.5 + e.quake.alongStrikeFraction, 0.06, 0.94);
        const double wNew = std::clamp(0.5 * extent + 0.07, 0.08, 0.48);
        if (first) {
          a.scarpCentre = centre;
          a.scarpSpan = wNew;
        } else {
          // A later rupture moves the scarp centre a little towards its own centre and widens the affected span.
          a.scarpCentre = std::clamp(0.6 * a.scarpCentre + 0.4 * centre, 0.06, 0.94);
          a.scarpSpan = std::clamp(std::max(a.scarpSpan, wNew), 0.08, 0.48);
        }
      }
    }
    transferEventStress(e);
  }
  if (time_ >= nextEpoch_) {
    const double interval = params_.evolutionIntervalSeconds;
    if (interval > 0.0 && std::isfinite(interval)) {
      while (nextEpoch_ <= time_) nextEpoch_ += interval;
    } else {
      nextEpoch_ = std::numeric_limits<double>::infinity();
    }
    evolvePlates();
  }
  if (volcanoes_) volcanoes_->step(dt, arcs_);
}

// One plate epoch: plate rotation vectors and cell seeds move under the fault activity of the last epoch and the
// slab pull of convergent edges, the overriding plate grows at the expense of the subducting one, ridges push plates
// apart, a plate that released enough moment splits, plates that collide too closely merge, and the boundary fault and
// slab layout is rebuilt from the new mosaic. Boundaries that continue keep their scarps and load; new ones are born
// and vanished ones are retired.
void PlateTectonics::evolvePlates() {
  epoch_++;
  const int P = plateCount();
  if (P < 2) return;
  const double baseOmega = 2.0e-15;
  const double scale = std::max(params_.momentScaleJ, 1.0);
  std::vector<D3> tau(static_cast<std::size_t>(P));
  std::vector<D3> seedDelta(static_cast<std::size_t>(P));
  std::vector<double> activity(static_cast<std::size_t>(P), 0.0);
  for (std::size_t i = 0; i < arcs_.size(); i++) {
    const PlateBoundaryArc& a = arcs_[i];
    if (a.plateA < 0 || a.plateA >= P || a.plateB < 0 || a.plateB >= P || a.plateA == a.plateB) continue;
    const int ia = a.plateA, ib = a.plateB;
    const double w = 0.25 + 0.75 * std::tanh(std::max(a.epochMoment, 0.0) / scale);
    activity[static_cast<std::size_t>(ia)] += a.epochMoment;
    activity[static_cast<std::size_t>(ib)] += a.epochMoment;
    D3 toward = addVec(plates_[static_cast<std::size_t>(ib)].seed, scaleVec(plates_[static_cast<std::size_t>(ia)].seed, -1.0));
    toward = addVec(toward, scaleVec(a.mid, -dot3(toward, a.mid)));
    const double tl = std::sqrt(dot3(toward, toward));
    if (!(tl > 1.0e-9)) continue;
    toward = scaleVec(toward, 1.0 / tl);
    const D3 along = normalized(crossVec(a.normal, a.mid));
    D3 driveA, driveB, seedA, seedB;
    if (a.style == PlateBoundaryStyle::Convergent && a.slabIndex >= 0 && a.slabIndex < slabCount() && a.subductingPlate >= 0 &&
        a.overridingPlate >= 0) {
      const double pullNorm = std::tanh(std::max(slabs_[static_cast<std::size_t>(a.slabIndex)].slabPullForcePerM() / 1.0e9, 0.0));
      const double ws = w * (0.35 + 0.65 * pullNorm);
      if (a.subductingPlate == ia) {
        driveA = addVec(driveA, scaleVec(toward, ws));
        driveB = addVec(driveB, scaleVec(toward, -0.35 * ws));
      } else {
        driveB = addVec(driveB, scaleVec(toward, -ws));
        driveA = addVec(driveA, scaleVec(toward, 0.35 * ws));
      }
      // The overriding plate grows towards the trench (its seed moves away from the boundary) while the subducting
      // plate loses ground there (its seed moves towards the boundary).
      const double shift = 0.020 * ws;
      if (a.overridingPlate == ia) {
        seedA = addVec(seedA, scaleVec(a.mid, -shift));
        seedB = addVec(seedB, scaleVec(a.mid, 0.7 * shift));
      } else {
        seedB = addVec(seedB, scaleVec(a.mid, -shift));
        seedA = addVec(seedA, scaleVec(a.mid, 0.7 * shift));
      }
    } else if (a.style == PlateBoundaryStyle::Divergent) {
      driveA = addVec(driveA, scaleVec(toward, -w));
      driveB = addVec(driveB, scaleVec(toward, w));
      seedA = addVec(seedA, scaleVec(toward, -0.015 * w));
      seedB = addVec(seedB, scaleVec(toward, 0.015 * w));
    } else {
      const double dir = a.lateralMps >= 0.0 ? 1.0 : -1.0;
      driveB = addVec(driveB, scaleVec(along, -0.6 * dir * w));
      driveA = addVec(driveA, scaleVec(along, 0.6 * dir * w));
    }
    tau[static_cast<std::size_t>(ia)] = addVec(tau[static_cast<std::size_t>(ia)], crossVec(a.mid, driveA));
    tau[static_cast<std::size_t>(ib)] = addVec(tau[static_cast<std::size_t>(ib)], crossVec(a.mid, driveB));
    seedDelta[static_cast<std::size_t>(ia)] = addVec(seedDelta[static_cast<std::size_t>(ia)], seedA);
    seedDelta[static_cast<std::size_t>(ib)] = addVec(seedDelta[static_cast<std::size_t>(ib)], seedB);
  }
  for (int p = 0; p < P; p++) {
    Plate& q = plates_[static_cast<std::size_t>(p)];
    D3 w = addVec(scaleVec(q.eulerAxis, q.angularSpeed), scaleVec(tau[static_cast<std::size_t>(p)], baseOmega * 0.20));
    w = addVec(w, scaleVec(plateRandomUnit(rng_), baseOmega * 0.10));
    double mag = std::sqrt(dot3(w, w));
    if (!std::isfinite(mag) || !(mag > 0.0)) {
      w = q.eulerAxis;
      mag = q.angularSpeed;
    }
    mag = std::clamp(mag, 0.8 * baseOmega, 3.0 * baseOmega);
    const D3 axis = normalized(w);
    if (dot3(axis, axis) > 0.5) {
      q.eulerAxis = axis;
      q.angularSpeed = mag;
    }
    const D3 seed = addVec(q.seed, seedDelta[static_cast<std::size_t>(p)]);
    const double sl = std::sqrt(dot3(seed, seed));
    if (sl > 1.0e-9) q.seed = normalized(seed);
  }
  // A plate that released enough seismic moment in this epoch splits: a new plate seed appears between its most
  // active boundary and its own seed, so a new plate outline emerges inside the old cell.
  if (plateCount() < params_.maxPlates && !arcs_.empty() && params_.splitMomentJ > 0.0) {
    int hot = -1;
    double bestAct = 0.0;
    for (int p = 0; p < plateCount(); p++)
      if (activity[static_cast<std::size_t>(p)] > bestAct) {
        bestAct = activity[static_cast<std::size_t>(p)];
        hot = p;
      }
    if (hot >= 0 && bestAct > params_.splitMomentJ) {
      int bestArc = -1;
      double bestMom = -1.0;
      for (int i = 0; i < static_cast<int>(arcs_.size()); i++) {
        const PlateBoundaryArc& a = arcs_[static_cast<std::size_t>(i)];
        if ((a.plateA == hot || a.plateB == hot) && a.epochMoment > bestMom) {
          bestMom = a.epochMoment;
          bestArc = i;
        }
      }
      if (bestArc >= 0) {
        const D3 mid = arcs_[static_cast<std::size_t>(bestArc)].mid;
        D3 inward = addVec(plates_[static_cast<std::size_t>(hot)].seed,
                           scaleVec(mid, -dot3(plates_[static_cast<std::size_t>(hot)].seed, mid)));
        const double il = std::sqrt(dot3(inward, inward));
        if (il > 1.0e-6) {
          inward = scaleVec(inward, 1.0 / il);
          Plate np = plates_[static_cast<std::size_t>(hot)];
          np.seed = normalized(addVec(mid, scaleVec(inward, 0.22)));
          np.age = np.age * 0.6;
          const D3 w = addVec(scaleVec(plates_[static_cast<std::size_t>(hot)].eulerAxis,
                                       plates_[static_cast<std::size_t>(hot)].angularSpeed * 0.65),
                              scaleVec(plateRandomUnit(rng_), baseOmega * 0.35));
          double mag = std::sqrt(dot3(w, w));
          if (!std::isfinite(mag) || !(mag > 0.0)) mag = baseOmega;
          const D3 axis = normalized(w);
          np.eulerAxis = dot3(axis, axis) > 0.5 ? axis : np.eulerAxis;
          np.angularSpeed = std::clamp(mag, 0.8 * baseOmega, 3.0 * baseOmega);
          plates_.push_back(np);
          splits_++;
        }
      }
    }
  }
  // Cells that drifted too close merge into the faster-rotating plate, so no plate shrinks to nothing.
  for (bool again = true; again && plates_.size() > 3;) {
    again = false;
    for (std::size_t i = 0; i < plates_.size() && !again; i++) {
      for (std::size_t j = i + 1; j < plates_.size(); j++) {
        const double ang = std::acos(std::clamp(dot3(plates_[i].seed, plates_[j].seed), -1.0, 1.0));
        if (ang < 0.10) {
          const std::size_t drop = plates_[i].angularSpeed <= plates_[j].angularSpeed ? i : j;
          plates_.erase(plates_.begin() + static_cast<std::ptrdiff_t>(drop));
          merges_++;
          again = true;
          break;
        }
      }
    }
  }
  // Carry scarps and load over to the rebuilt boundaries; keep pending event epicentres valid.
  std::vector<PlateBoundaryArc> old = arcs_;
  for (std::size_t i = 0; i < old.size() && i < faults_.size(); i++) {
    double load = 0.0;
    for (const FaultPatch& p : faults_[i].patches())
      if (p.seismogenic && p.criticalShearPa > 0.0) load = std::max(load, p.shearStressPa / p.criticalShearPa);
    old[i].carriedLoad = std::isfinite(load) && load > 0.0 ? load : params_.initialStressFraction;
  }
  buildBoundaries();
  buildFaultsAndSlabs(&old);
  if (volcanoes_) volcanoes_->placeVents(arcs_);  // new boundaries can gain a nest of vents
  for (TectonicEvent& e : pending_) {
    if (e.faultIndex < 0 || e.faultIndex >= static_cast<int>(old.size())) {
      e.faultIndex = -1;
      continue;
    }
    const D3 epi = old[static_cast<std::size_t>(e.faultIndex)].mid;
    int best = -1;
    double bestAngle = 0.30;
    for (int i = 0; i < static_cast<int>(arcs_.size()); i++) {
      const double ang = std::acos(std::clamp(dot3(arcs_[static_cast<std::size_t>(i)].mid, epi), -1.0, 1.0));
      if (ang < bestAngle) {
        bestAngle = ang;
        best = i;
      }
    }
    e.faultIndex = best;
  }
}

}  // namespace sandbox
