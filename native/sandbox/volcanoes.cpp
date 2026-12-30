#include "volcanoes.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace sandbox {
namespace {

constexpr double Pi = 3.14159265358979323846;
constexpr double GasConstant = 8.314462618;
constexpr double SteamGasConstant = 461.5;
constexpr double WaterInMeltMax = 0.08;

uint64_t volcanoRngNext(uint64_t& s) {
  s += 0x9e3779b97f4a7c15ull;
  uint64_t z = s;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

double volcanoRng01(uint64_t& s) { return (volcanoRngNext(s) >> 11) * (1.0 / 9007199254740992.0); }

D3 volcanoRandomUnit(uint64_t& s) {
  const double z = 2.0 * volcanoRng01(s) - 1.0, a = 2.0 * Pi * volcanoRng01(s),
               r = std::sqrt(std::max(0.0, 1.0 - z * z));
  return D3{ r * std::cos(a), r * std::sin(a), z };
}

D3 addVec(const D3& a, const D3& b) { return D3{ a.x + b.x, a.y + b.y, a.z + b.z }; }
D3 scaleVec(const D3& a, double s) { return D3{ a.x * s, a.y * s, a.z * s }; }
double angleBetween(const D3& a, const D3& b) { return std::acos(std::clamp(dot3(a, b), -1.0, 1.0)); }

double clampFinite(double v, double lo, double hi, double fallback) {
  if (!std::isfinite(v)) return fallback;
  return std::clamp(v, lo, hi);
}

}  // namespace

const char* volcanoKindName(VolcanoKind kind) {
  return kind == VolcanoKind::Stratovolcano ? "stratovolcano" : "shield volcano";
}

const char* eruptionStyleName(EruptionStyle style) {
  return style == EruptionStyle::Explosive ? "explosive" : "effusive";
}

double mantleSolidusK(double pressurePa, double waterMassFraction) {
  const double pGPa = std::clamp(std::isfinite(pressurePa) ? pressurePa * 1.0e-9 : 0.0, 0.0, 60.0);
  const double w = clampFinite(waterMassFraction, 0.0, 1.0, 0.0);
  const double t = 850.0 + 105.0 * pGPa - 1.2 * pGPa * pGPa - 70000.0 * std::pow(w, 0.75);
  return std::max(t, 300.0);
}

double mantleLiquidusK(double pressurePa, double waterMassFraction) {
  const double pGPa = std::clamp(std::isfinite(pressurePa) ? pressurePa * 1.0e-9 : 0.0, 0.0, 60.0);
  return mantleSolidusK(pressurePa, waterMassFraction) + 300.0 + 60.0 * pGPa;
}

double mantleMeltFraction(double temperatureK, double pressurePa, double waterMassFraction) {
  if (!std::isfinite(temperatureK)) return 0.0;
  const double solidus = mantleSolidusK(pressurePa, waterMassFraction);
  const double liquidus = mantleLiquidusK(pressurePa, waterMassFraction);
  if (!(liquidus > solidus)) return temperatureK >= solidus ? 1.0 : 0.0;
  return std::clamp((temperatureK - solidus) / (liquidus - solidus), 0.0, 1.0);
}

double waterSolubilityFraction(double pressurePa) {
  const double p = std::isfinite(pressurePa) ? std::max(pressurePa, 0.0) : 0.0;
  return 1.7e-6 * std::sqrt(p);
}

double magmaDensityKgM3(double silicaFraction, double waterMassFraction) {
  const double x = clampFinite(silicaFraction, 0.45, 0.75, 0.50);
  const double w = clampFinite(waterMassFraction, 0.0, 0.1, 0.0);
  const double felsic = std::clamp((x - 0.48) / 0.24, 0.0, 1.0);
  return 2680.0 - 500.0 * felsic - 120.0 * std::clamp(w / 0.03, 0.0, 1.0);
}

double magmaViscosityPaS(double temperatureK, double silicaFraction, double waterMassFraction) {
  if (!std::isfinite(temperatureK) || !(temperatureK > 0.0)) return 1.0e12;
  const double x = clampFinite(silicaFraction, 0.45, 0.78, 0.50);
  const double w = clampFinite(waterMassFraction, 0.0, 0.1, 0.0);
  double activation = 150000.0 + 600000.0 * std::max(0.0, x - 0.48);
  activation *= 1.0 - 0.12 * std::clamp(w / 0.03, 0.0, 1.0);
  const double exponent = std::clamp(activation / (GasConstant * temperatureK), -50.0, 60.0);
  const double eta = 3.0e-4 * std::exp(exponent);
  return std::clamp(eta, 1.0e-1, 1.0e12);
}

double gasVolumeFraction(double pressurePa, double temperatureK, double waterMassFraction, double silicaFraction,
                         double viscosityPaS) {
  const double p = std::max(std::isfinite(pressurePa) ? pressurePa : 1.0, 1.0);
  const double t = std::max(std::isfinite(temperatureK) ? temperatureK : 1000.0, 200.0);
  const double w = clampFinite(waterMassFraction, 0.0, 0.1, 0.0);
  const double wSat = 1.7e-6 * std::sqrt(p);
  const double excess = w - wSat;
  if (!(excess > 0.0)) return 0.0;
  const double eta = std::max(std::isfinite(viscosityPaS) ? viscosityPaS : 1.0, 1.0);
  const double retention = std::clamp((std::log10(eta) - 2.5) / (7.5 - 2.5), 0.05, 1.0);
  const double gasMass = excess * retention;  // kg of exsolved steam per kg of magma
  const double gasVolume = gasMass * SteamGasConstant * t / p;
  const double meltVolume = (1.0 - std::min(gasMass, 0.5)) / std::max(magmaDensityKgM3(silicaFraction, w), 1800.0);
  return std::clamp(gasVolume / (gasVolume + meltVolume), 0.0, 1.0);
}

double reposeSlopeDegrees(double viscosityPaS) {
  const double eta = std::max(std::isfinite(viscosityPaS) ? viscosityPaS : 1.0, 1.0);
  const double t = std::clamp((std::log10(eta) - 2.8) / 3.2, 0.0, 1.0);
  return 4.0 + 29.0 * t;
}

VolcanoWorld::VolcanoWorld(const PlanetaryInterior& interior, uint64_t seed, const VolcanoParams& params)
    : interior_(&interior), params_(params), seed_(seed), rng_(seed ^ 0x7d1c0a5e9b3f2461ull) {
  radius_ = std::max(interior.radiusM(), 1.0);
  params_.maxVents = std::clamp(params_.maxVents, 1, 24);
  params_.hotspotCount = std::clamp(params_.hotspotCount, 0, 8);
  params_.percolationThreshold = clampFinite(params_.percolationThreshold, 0.001, 0.5, 0.025);
  params_.fragmentationGasFraction = clampFinite(params_.fragmentationGasFraction, 0.3, 0.95, 0.72);
  params_.solidusWaterK = std::max(params_.solidusWaterK, 0.0);
  params_.rockPermeabilityM2 = std::max(params_.rockPermeabilityM2, 0.0);
}

MagmaState VolcanoWorld::sampleMagma(const D3& dir, VolcanoKind kind, bool hotspot, double waterSourceFraction,
                                     double silicaBias) const {
  MagmaState m;
  const double R = radius_;
  if (kind == VolcanoKind::Stratovolcano) {
    // Flux melting: the sinking slab releases water into the hot mantle wedge above it. The water lowers the
    // solidus until the wedge melts without any extra heat.
    m.flux = true;
    const double depth = params_.wedgeDepthFraction * R;
    const InteriorSample s = interior_->sampleInterior(dir, depth);
    const double w = clampFinite(waterSourceFraction, 0.0, 0.02, 0.003);
    m.waterSourceFraction = w;
    m.sourceTemperatureK = s.temperatureK;
    m.sourcePressurePa = s.pressurePa;
    m.sourceRockDensityKgM3 = s.densityKgM3;
    m.sourceGravityMps2 = s.gravityMps2;
    m.solidusK = mantleSolidusK(m.sourcePressurePa, w);
    m.liquidusK = mantleLiquidusK(m.sourcePressurePa, w);
    m.meltFraction = mantleMeltFraction(m.sourceTemperatureK, m.sourcePressurePa, w);
    m.waterFraction = clampFinite(w / std::max(m.meltFraction, 0.04), 0.0, WaterInMeltMax, w);
    const double felsic = std::clamp((m.waterFraction - 0.012) / 0.012, 0.0, 1.0);
    m.silicaFraction = std::clamp(0.58 + 0.14 * felsic + silicaBias, 0.56, 0.72);
  } else {
    // Decompression melting: hot mantle rises fast, keeps its heat, and crosses the dry solidus as the pressure
    // drops. Hotspot plumes start a little hotter than ridge upwelling.
    m.flux = false;
    m.hotspot = hotspot;
    const InteriorSample deep = interior_->sampleInterior(dir, params_.decompressionSourceDepthFraction * R);
    const InteriorSample shallow = interior_->sampleInterior(dir, params_.decompressionMeltDepthFraction * R);
    const double w = hotspot ? params_.hotspotWaterFraction : params_.decompressionWaterFraction;
    m.waterSourceFraction = w;
    m.sourceTemperatureK = deep.temperatureK + (hotspot ? params_.hotspotExcessK : params_.decompressionExcessK);
    m.sourcePressurePa = shallow.pressurePa;
    m.sourceRockDensityKgM3 = deep.densityKgM3;
    m.sourceGravityMps2 = deep.gravityMps2;
    m.solidusK = mantleSolidusK(m.sourcePressurePa, w);
    m.liquidusK = mantleLiquidusK(m.sourcePressurePa, w);
    m.meltFraction = mantleMeltFraction(m.sourceTemperatureK, m.sourcePressurePa, w);
    m.waterFraction = clampFinite(w * 1.5, 0.0, 0.01, w);
    m.silicaFraction = std::clamp((hotspot ? 0.495 : 0.49) + 0.02 * std::clamp((m.meltFraction - 0.05) / 0.15, 0.0, 1.0) +
                                      silicaBias,
                                  0.48, 0.55);
  }
  m.chamberDepthFraction = params_.chamberDepthFraction;
  m.magmaTemperatureK = m.sourceTemperatureK;
  m.melting = m.meltFraction > params_.percolationThreshold;
  m.viscosityPaS = magmaViscosityPaS(m.magmaTemperatureK, m.silicaFraction, m.waterFraction);
  m.gasFraction = gasVolumeFraction(params_.upperConduitPressurePa, m.magmaTemperatureK, m.waterFraction,
                                    m.silicaFraction, m.viscosityPaS);
  m.explosive = m.gasFraction >= params_.fragmentationGasFraction;
  return m;
}

void VolcanoWorld::addArcVent(const PlateBoundaryArc& arc, int arcIndex) {
  VolcanoVent v;
  v.id = static_cast<int>(vents_.size());
  v.boundaryIndex = arcIndex;
  v.hotspot = false;
  const bool convergent = arc.style == PlateBoundaryStyle::Convergent;
  v.kind = convergent ? VolcanoKind::Stratovolcano : VolcanoKind::Shield;
  // Convergent vents sit in the overriding plate, a little back from the trench; divergent vents sit on the ridge.
  if (convergent) {
    const D3 away = arc.sideSign >= 0.0 ? arc.normal : scaleVec(arc.normal, -1.0);
    const double off = params_.arcVentOffsetRad;
    v.center = normalized(addVec(scaleVec(arc.mid, std::cos(off)), scaleVec(away, std::sin(off))));
    v.waterSourceFraction = params_.wedgeWaterFractionMin +
                            (params_.wedgeWaterFractionMax - params_.wedgeWaterFractionMin) * volcanoRng01(rng_);
  } else {
    v.center = arc.mid;
    v.waterSourceFraction = 0.0;
  }
  v.silicaBias = (volcanoRng01(rng_) * 2.0 - 1.0) * 0.01;
  v.chamberSizeFactor = 0.85 + 0.30 * volcanoRng01(rng_);
  v.roofStrengthFactor = 0.5 + 0.5 * volcanoRng01(rng_);
  v.foamDriveFactor = 0.55 + 0.45 * volcanoRng01(rng_);
  v.randomPhase = volcanoRng01(rng_);
  v.magma = sampleMagma(v.center, v.kind, false, v.waterSourceFraction, v.silicaBias);
  // Shape from the magma viscosity: runny shields are broad and low, sticky cones steep, from the angle of repose.
  const double baseRadius = convergent ? params_.stratoconeRadiusFraction : params_.shieldRadiusFraction;
  v.radiusFrac = baseRadius * (0.80 + 0.40 * volcanoRng01(rng_));
  v.craterFrac = convergent ? params_.stratoconeCraterFraction : params_.shieldCraterFraction;
  v.slopeDegrees = reposeSlopeDegrees(v.magma.viscosityPaS);
  const double tanSlope = std::tan(v.slopeDegrees * Pi / 180.0);
  // Profile f(s) = (1 - s)^1.5: the steepest flank is 1.5 * H / (r (1 - c)), so set that to the repose slope.
  v.heightFrac = tanSlope * v.radiusFrac * (1.0 - v.craterFrac) / 1.5;
  v.depressionFrac = params_.craterDepthHeightFraction * v.heightFrac * (0.7 + 0.6 * volcanoRng01(rng_));
  v.chamberRadiusFrac = params_.chamberRadiusFraction * v.chamberSizeFactor;
  v.roofDepthFrac = params_.chamberDepthFraction;
  v.roofStrengthPa = params_.chamberRoofStrengthPa * v.roofStrengthFactor;
  v.overpressurePa = v.roofStrengthPa * (params_.initialOverpressureMin +
                                         (params_.initialOverpressureMax - params_.initialOverpressureMin) * volcanoRng01(rng_));
  vents_.push_back(v);
}

void VolcanoWorld::addHotspots(const std::vector<PlateBoundaryArc>& arcs) {
  for (int tries = 0; tries < 200 && hotspotsPlaced_ < params_.hotspotCount && static_cast<int>(vents_.size()) < params_.maxVents;
       tries++) {
    const D3 c = volcanoRandomUnit(rng_);
    bool clear = true;
    for (const PlateBoundaryArc& a : arcs)
      if (angleBetween(c, a.mid) < 0.32) {
        clear = false;
        break;
      }
    if (clear)
      for (const VolcanoVent& v : vents_)
        if (angleBetween(c, v.center) < 0.24) {
          clear = false;
          break;
        }
    if (!clear) continue;
    VolcanoVent v;
    v.id = static_cast<int>(vents_.size());
    v.boundaryIndex = -1;
    v.hotspot = true;
    v.kind = VolcanoKind::Shield;
    v.center = c;
    v.silicaBias = (volcanoRng01(rng_) * 2.0 - 1.0) * 0.01;
    v.chamberSizeFactor = 0.90 + 0.25 * volcanoRng01(rng_);
    v.roofStrengthFactor = 0.5 + 0.5 * volcanoRng01(rng_);
    v.foamDriveFactor = 0.55 + 0.45 * volcanoRng01(rng_);
    v.randomPhase = volcanoRng01(rng_);
    v.magma = sampleMagma(c, v.kind, true, 0.0, v.silicaBias);
    v.radiusFrac = params_.shieldRadiusFraction * (0.85 + 0.35 * volcanoRng01(rng_));
    v.craterFrac = params_.shieldCraterFraction;
    v.slopeDegrees = reposeSlopeDegrees(v.magma.viscosityPaS);
    const double tanSlope = std::tan(v.slopeDegrees * Pi / 180.0);
    v.heightFrac = tanSlope * v.radiusFrac * (1.0 - v.craterFrac) / 1.5;
    v.depressionFrac = params_.craterDepthHeightFraction * v.heightFrac * (0.7 + 0.6 * volcanoRng01(rng_));
    v.chamberRadiusFrac = params_.chamberRadiusFraction * v.chamberSizeFactor;
    v.roofDepthFrac = params_.chamberDepthFraction;
    v.roofStrengthPa = params_.chamberRoofStrengthPa * v.roofStrengthFactor;
    v.overpressurePa = v.roofStrengthPa * (params_.initialOverpressureMin +
                                           (params_.initialOverpressureMax - params_.initialOverpressureMin) * volcanoRng01(rng_));
    vents_.push_back(v);
    hotspotsPlaced_++;
  }
}

void VolcanoWorld::placeVents(const std::vector<PlateBoundaryArc>& arcs) {
  for (int i = 0; i < static_cast<int>(arcs.size()) && static_cast<int>(vents_.size()) < params_.maxVents; i++) {
    const PlateBoundaryArc& arc = arcs[static_cast<std::size_t>(i)];
    if (arc.style == PlateBoundaryStyle::Transform) continue;
    // Skip an arc that already has a vent near its vent position.
    D3 candidate = arc.mid;
    if (arc.style == PlateBoundaryStyle::Convergent) {
      const D3 away = arc.sideSign >= 0.0 ? arc.normal : scaleVec(arc.normal, -1.0);
      candidate = normalized(addVec(scaleVec(arc.mid, std::cos(params_.arcVentOffsetRad)),
                                    scaleVec(away, std::sin(params_.arcVentOffsetRad))));
    }
    bool exists = false;
    for (const VolcanoVent& v : vents_)
      if (!v.hotspot && angleBetween(candidate, v.center) < 0.06) {
        exists = true;
        break;
      }
    if (!exists) addArcVent(arc, i);
  }
  if (hotspotsPlaced_ < params_.hotspotCount) addHotspots(arcs);
}

bool VolcanoWorld::arcSupportsVent(const VolcanoVent& v, const std::vector<PlateBoundaryArc>& arcs) const {
  if (v.hotspot) return true;
  int best = -1;
  double bestAngle = 0.35;
  for (int i = 0; i < static_cast<int>(arcs.size()); i++) {
    const double a = angleBetween(v.center, arcs[static_cast<std::size_t>(i)].mid);
    if (a < bestAngle) {
      bestAngle = a;
      best = i;
    }
  }
  if (best < 0) return false;
  const PlateBoundaryStyle style = arcs[static_cast<std::size_t>(best)].style;
  return v.kind == VolcanoKind::Stratovolcano ? style == PlateBoundaryStyle::Convergent
                                              : style == PlateBoundaryStyle::Divergent;
}

void VolcanoWorld::growCone(VolcanoVent& v, double volumeM3, EruptionStyle style) {
  if (!(volumeM3 > 0.0) || !std::isfinite(volumeM3)) return;
  const double R3 = radius_ * radius_ * radius_;
  const double rF = std::max(v.radiusFrac, 0.01), hF = std::max(v.heightFrac, 1e-4);
  if (style == EruptionStyle::Explosive) {
    // Ash and pyroclastic layers stack the cone higher and keep the flanks steep.
    const double dhF = 1.5 * volumeM3 / (Pi * rF * rF * R3);
    const double drF = 0.25 * volumeM3 / (2.0 * Pi * rF * hF * R3);
    v.heightFrac = std::min(0.06, hF + dhF);
    v.radiusFrac = std::min(0.12, rF + drF);
    v.craterFrac = std::min(0.24, v.craterFrac + 0.01);
    v.depressionFrac = std::min(0.5 * v.heightFrac, v.depressionFrac + 0.15 * dhF);
  } else {
    // Lava flows spread far and low, so the shield grows broader more than taller.
    const double drF = 1.8 * volumeM3 / (2.0 * Pi * rF * hF * R3);
    const double dhF = 0.4 * volumeM3 / (Pi * rF * rF * R3);
    v.radiusFrac = std::min(0.12, rF + drF);
    v.heightFrac = std::min(0.06, hF + dhF);
  }
}

void VolcanoWorld::calderaCollapse(VolcanoVent& v, VolcanoEruption& event) {
  const double oldHeight = v.heightFrac;
  v.heightFrac = std::max(1e-4, oldHeight * (1.0 - params_.calderaHeightLossFraction));
  v.depressionFrac = std::max(v.depressionFrac, 0.45 * oldHeight);
  v.craterFrac = std::max(v.craterFrac, params_.calderaCraterFraction);
  // The roof has lost its support: the chamber ceiling sits deeper and the pressure resets.
  v.roofDepthFrac *= 1.25;
  v.overpressurePa = 0.0;
  v.calderaCount++;
  event.caldera = true;
  event.calderaDropM = (oldHeight - v.heightFrac) * radius_;
}

void VolcanoWorld::step(double dt, const std::vector<PlateBoundaryArc>& arcs) {
  if (!(dt > 0.0) || !std::isfinite(dt)) return;
  time_ += dt;
  step_++;
  for (VolcanoVent& v : vents_) {
    const bool supported = arcSupportsVent(v, arcs);
    MagmaState m = sampleMagma(v.center, v.kind, v.hotspot, v.waterSourceFraction, v.silicaBias);
    // A vent whose boundary changed style (a convergent margin retired, a ridge became a transform) stops
    // receiving melt; it keeps its cone and chamber as they are.
    if (!supported) m.melting = false;
    v.magma = m;
    v.chamberRockDensityKgM3 = m.sourceRockDensityKgM3;
    v.chamberGravityMps2 = m.sourceGravityMps2;
    if (!(v.chamberGravityMps2 > 0.0)) v.chamberGravityMps2 = 9.0;

    const double chamberRadius = std::max(v.chamberRadiusFrac, 1e-4) * radius_;
    const double volume = (4.0 / 3.0) * Pi * chamberRadius * chamberRadius * chamberRadius;
    const double betaV = std::max(params_.chamberWallCompressibilityPerPa * volume, 1.0e-12);

    // Buoyancy-driven supply Qin = A * k * drho * g / eta_transport. The melt that rises from the mantle is
    // basaltic, so the transport viscosity is the basalt viscosity at the source temperature; the chamber's own
    // (possibly rhyolitic) viscosity decides how the eruption behaves.
    double qIn = 0.0;
    if (m.melting) {
      const double etaTransport = magmaViscosityPaS(m.sourceTemperatureK, 0.49, 0.002);
      const double magmaDensity = magmaDensityKgM3(m.silicaFraction, m.waterFraction);
      const double drho = std::max(m.sourceRockDensityKgM3 - magmaDensity, 10.0);
      const double arcBoost = v.kind == VolcanoKind::Stratovolcano ? params_.arcFeedAreaFactor : 1.0;
      const double feedArea = Pi * chamberRadius * chamberRadius * params_.feedAreaFactor * arcBoost;
      const double supply = std::clamp((m.meltFraction - params_.percolationThreshold) / 0.06, 0.0, 2.0);
      qIn = supply * feedArea * params_.rockPermeabilityM2 * drho * v.chamberGravityMps2 / etaTransport;
      if (!(qIn > 0.0) || !std::isfinite(qIn)) qIn = 0.0;
    }
    v.overpressurePa += qIn * dt / betaV;

    if (!v.dikeOpen && v.overpressurePa > v.roofStrengthPa) {
      // The dike opens. Sticky, gas-rich magma fragments: expanding gas keeps driving the flow after the chamber
      // pressure has fallen below the closure pressure, which is how a big eruption can drain a caldera.
      const double before = v.overpressurePa;
      const bool explosive = m.gasFraction >= params_.fragmentationGasFraction;
      const double explosiveness =
          std::clamp((m.gasFraction - params_.fragmentationGasFraction) / (1.0 - params_.fragmentationGasFraction), 0.0, 1.0);
      const double foamDrive =
          explosive ? params_.foamDriveKPa * v.foamDriveFactor * (0.4 + 0.6 * explosiveness) : 0.0;
      const double stop = params_.chamberClosurePressurePa - foamDrive;
      double volumeErupted = (before - stop) * betaV;
      if (!(volumeErupted > 0.0) || !std::isfinite(volumeErupted)) volumeErupted = 0.0;
      v.overpressurePa = stop;
      v.dikeOpen = false;
      v.lastEruptionTime = time_;
      v.lastEruptedVolumeM3 = volumeErupted;
      v.totalEruptedVolumeM3 += volumeErupted;
      v.eruptionCount++;

      VolcanoEruption event;
      event.vent = v.id;
      event.step = step_;
      event.timeSeconds = time_;
      event.kind = v.kind;
      event.style = explosive ? EruptionStyle::Explosive : EruptionStyle::Effusive;
      event.center = v.center;
      event.volumeM3 = volumeErupted;
      event.intensity = std::clamp((before - stop) / 20.0e6, 0.0, 1.0);
      event.ashColumnHeightM = explosive ? radius_ * (0.15 + 0.60 * explosiveness) : 0.0;
      event.overpressureBeforePa = before;
      event.overpressureAfterPa = stop;
      event.silicaFraction = m.silicaFraction;
      event.viscosityPaS = m.viscosityPaS;
      event.gasFraction = m.gasFraction;
      event.meltFraction = m.meltFraction;
      event.sourceTemperatureK = m.sourceTemperatureK;
      event.sourcePressurePa = m.sourcePressurePa;
      event.solidusK = m.solidusK;
      growCone(v, volumeErupted, event.style);
      if (stop < -params_.calderaPressurePa) {
        calderaCollapse(v, event);
        calderas_++;
      }
      if (event.style == EruptionStyle::Explosive)
        explosive_++;
      else
        effusive_++;
      totalEruptions_++;
      pending_.push_back(event);
      // After the dike closes the chamber returns to its background pressure (closure state), ready to recharge.
      if (v.overpressurePa < 0.0 && !event.caldera) v.overpressurePa = 0.0;
    } else if (v.overpressurePa > 2.0 * v.roofStrengthPa) {
      // A stalled event cannot build without limit; keep the value finite.
      v.overpressurePa = 2.0 * v.roofStrengthPa;
    }
  }
}

}  // namespace sandbox
