#include "tectonics.h"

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
                             const std::vector<double>& slip, double shearModulusPa, double radius, int id,
                             int step, double timeSeconds) {
  Earthquake e;
  e.id = id;
  e.step = step;
  e.timeSeconds = timeSeconds;
  e.patchCount = static_cast<int>(cluster.size());
  double area = 0.0, slipArea = 0.0, depthArea = 0.0, maxSlip = 0.0;
  double minDepth = std::numeric_limits<double>::infinity();
  double maxDepth = 0.0;
  for (int idx : cluster) {
    const FaultPatch& p = patches[static_cast<std::size_t>(idx)];
    const double s = idx < static_cast<int>(slip.size()) ? slip[static_cast<std::size_t>(idx)] : 0.0;
    area += p.areaM2;
    slipArea += s * p.areaM2;
    depthArea += p.depthM * p.areaM2;
    maxSlip = std::max(maxSlip, s);
    minDepth = std::min(minDepth, p.depthM);
    maxDepth = std::max(maxDepth, p.depthM);
  }
  e.areaM2 = area;
  e.meanSlipM = area > 0.0 ? slipArea / area : 0.0;
  e.maxSlipM = maxSlip;
  e.momentNm = seismicMomentNm(shearModulusPa, area, e.meanSlipM);
  e.magnitude = momentMagnitude(e.momentNm);
  e.minDepthM = std::isfinite(minDepth) ? minDepth : 0.0;
  e.maxDepthM = maxDepth;
  e.centroidDepthFraction = area > 0.0 && radius > 0.0 ? depthArea / area / radius : 0.0;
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

  center_ = normalized(centerDirection);
  if (dot3(center_, center_) < 0.5) center_ = D3{ 1.0, 0.0, 0.0 };
  tangentFrame(center_, strikeAxis_, dipAxis_);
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
                                             nextEventId_++, stepCount_, timeSeconds_));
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
                                             nextEventId_++, stepCount_, timeSeconds_));
  }
}

}  // namespace sandbox
