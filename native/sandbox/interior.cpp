#include "interior.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <tuple>

namespace sandbox {
namespace {

class InteriorWorldAdapter final : public WorldAdapter {
 public:
  InteriorWorldAdapter(double radius, int body) : radius_(radius), body_(body) {
    if (!(radius_ > 0.0) || !std::isfinite(radius_)) radius_ = 1.0;
  }
  int body() const override { return body_; }
  double radius() const override { return radius_; }
  ChartFrame chartOf(const PlanetAnchor&) const override { return ChartFrame{}; }
  PlanetAnchor anchorAt(const ChartFrame&, double, double, double) const override { return PlanetAnchor{}; }
  LocalPoint toLocal(const PlanetAnchor&) const override { return LocalPoint{}; }
  void axesAt(const PlanetAnchor&, double cx[3], double cz[3]) const override {
    cx[0] = cx[1] = cx[2] = 0.0;
    cz[0] = cz[1] = cz[2] = 0.0;
  }
  double groundHeight(const PlanetAnchor&) const override { return 0.0; }
  void planetPoint(const PlanetAnchor& a, double& x, double& y, double& z) const override {
    const double r = radius_ + a.height;
    x = a.nx * r;
    y = a.ny * r;
    z = a.nz * r;
  }
  double distanceMeters(const PlanetAnchor& a, const PlanetAnchor& b) const override {
    const double d = std::clamp(a.nx * b.nx + a.ny * b.ny + a.nz * b.nz, -1.0, 1.0);
    return radius_ * std::acos(d);
  }

 private:
  double radius_;
  int body_;
};

struct CachedInterior {
  std::unique_ptr<InteriorWorldAdapter> world;
  PlanetaryInterior interior;
  CachedInterior(int body, double radius, InteriorMode mode)
      : world(std::make_unique<InteriorWorldAdapter>(radius, body)),
        interior(*world, bodyPresetForBody(body), mode) {}
};

constexpr double Pi = 3.14159265358979323846;
constexpr double GravitationalConstant = 6.67430e-11;
constexpr double EarthRadiusM = 6371000.0;
constexpr int RadialShells = 384;
constexpr int HydrostaticPasses = 5;

struct LayerMaterial {
  double boundaryX = 0;  // inner boundary of this layer; crust uses it as the crust base
  double referenceDensityKgM3 = 0;
  double bulkModulusPa = 0;
  double thermalExpansionPerK = 0;
  double heatCapacityJPerKgK = 0;
};

struct BodyConfig {
  BodyPreset preset = BodyPreset::MainPlanet;
  double crustBaseX = 0.985;
  double upperMantleBaseX = 0.90;
  double lowerMantleBaseX = 0.55;
  double outerCoreBaseX = 0.19;
  double surfaceTemperatureK = 288.0;
  double mohoTopTemperatureK = 900.0;
  double mohoTemperatureJumpK = 180.0;
  double cmbTemperatureJumpK = 1600.0;
  LayerMaterial crust;
  LayerMaterial upperMantle;
  LayerMaterial lowerMantle;
  LayerMaterial outerCore;
  LayerMaterial innerCore;
};

BodyConfig configFor(BodyPreset preset) {
  BodyConfig c;
  c.preset = preset;
  // Real rock and iron reference densities and bulk moduli. All temperatures are in kelvin.
  c.crust = { c.crustBaseX, 2750.0, 5.0e10, 2.2e-5, 900.0 };
  c.upperMantle = { c.upperMantleBaseX, 3300.0, 2.20e11, 3.0e-5, 1200.0 };
  c.lowerMantle = { c.lowerMantleBaseX, 4300.0, 4.50e11, 2.0e-5, 1200.0 };
  c.outerCore = { c.outerCoreBaseX, 7200.0, 7.00e11, 1.2e-5, 850.0 };
  c.innerCore = { 0.0, 8000.0, 1.10e12, 0.0, 750.0 };

  switch (preset) {
    case BodyPreset::MainPlanet:
      // Earth-like fractions: thin crust, thick mantle, large liquid outer core and solid inner core.
      c.crustBaseX = 0.985;
      c.upperMantleBaseX = 0.90;
      c.lowerMantleBaseX = 0.55;
      c.outerCoreBaseX = 0.19;
      c.surfaceTemperatureK = 288.0;
      c.mohoTopTemperatureK = 900.0;
      c.mohoTemperatureJumpK = 180.0;
      c.cmbTemperatureJumpK = 2300.0;
      break;
    case BodyPreset::Moon:
      // Thick crust, smaller mantle and core, cooler interior.
      c.crustBaseX = 0.965;
      c.upperMantleBaseX = 0.88;
      c.lowerMantleBaseX = 0.58;
      c.outerCoreBaseX = 0.14;
      c.surfaceTemperatureK = 250.0;
      c.mohoTopTemperatureK = 700.0;
      c.mohoTemperatureJumpK = 120.0;
      c.cmbTemperatureJumpK = 900.0;
      c.outerCore.referenceDensityKgM3 = 6500.0;
      c.innerCore.referenceDensityKgM3 = 7400.0;
      break;
    case BodyPreset::Rime:
      // Cold icy world: thick cool outer shell, smaller rocky mantle and small dense core.
      c.crustBaseX = 0.90;
      c.upperMantleBaseX = 0.72;
      c.lowerMantleBaseX = 0.38;
      c.outerCoreBaseX = 0.12;
      c.surfaceTemperatureK = 180.0;
      c.mohoTopTemperatureK = 420.0;
      c.mohoTemperatureJumpK = 100.0;
      c.cmbTemperatureJumpK = 700.0;
      c.crust.referenceDensityKgM3 = 1900.0;
      c.crust.bulkModulusPa = 2.0e10;
      c.upperMantle.referenceDensityKgM3 = 2600.0;
      c.lowerMantle.referenceDensityKgM3 = 3600.0;
      c.outerCore.referenceDensityKgM3 = 6200.0;
      c.innerCore.referenceDensityKgM3 = 7200.0;
      break;
    case BodyPreset::Ember:
      // Hot rocky world: very thin crust, large mantle and a hotter, larger core.
      c.crustBaseX = 0.992;
      c.upperMantleBaseX = 0.88;
      c.lowerMantleBaseX = 0.52;
      c.outerCoreBaseX = 0.22;
      c.surfaceTemperatureK = 620.0;
      c.mohoTopTemperatureK = 1250.0;
      c.mohoTemperatureJumpK = 260.0;
      c.cmbTemperatureJumpK = 1900.0;
      break;
  }

  c.crust.boundaryX = c.crustBaseX;
  c.upperMantle.boundaryX = c.upperMantleBaseX;
  c.lowerMantle.boundaryX = c.lowerMantleBaseX;
  c.outerCore.boundaryX = c.outerCoreBaseX;
  c.innerCore.boundaryX = 0.0;
  return c;
}

InteriorLayer layerAt(const BodyConfig& c, double x) {
  if (x >= c.crustBaseX) return InteriorLayer::Crust;
  if (x >= c.upperMantleBaseX) return InteriorLayer::UpperMantle;
  if (x >= c.lowerMantleBaseX) return InteriorLayer::LowerMantle;
  if (x >= c.outerCoreBaseX) return InteriorLayer::OuterCore;
  return InteriorLayer::InnerCore;
}

const LayerMaterial& materialFor(const BodyConfig& c, InteriorLayer layer) {
  switch (layer) {
    case InteriorLayer::Crust: return c.crust;
    case InteriorLayer::UpperMantle: return c.upperMantle;
    case InteriorLayer::LowerMantle: return c.lowerMantle;
    case InteriorLayer::OuterCore: return c.outerCore;
    default: return c.innerCore;
  }
}

double compositionWeight(const D3& n, const D3& axis, double power) {
  const double d = dot3(n, axis);
  if (d <= 0.0) return 0.0;
  double p = 1.0;
  for (int i = 0; i < 6; i++) p *= d;  // sharp, smooth hot plume centres
  return p / power;
}

// Deterministic angular plume anomaly in [-1, 1]. It uses only the unit direction, never a radius or metre point.
double plumeAnomaly(const D3& n) {
  static const D3 A0 = normalized(D3{ 0.97, 0.18, -0.16 });
  static const D3 A1 = normalized(D3{ -0.42, 0.86, 0.29 });
  static const D3 A2 = normalized(D3{ 0.21, -0.55, 0.81 });
  static const D3 A3 = normalized(D3{ -0.71, -0.35, 0.61 });
  const double hot = 0.38 * compositionWeight(n, A0, 1.0) + 0.27 * compositionWeight(n, A1, 1.0) +
                     0.21 * compositionWeight(n, A2, 1.0) + 0.14 * compositionWeight(n, A3, 1.0);
  // A mild cool background makes the anomaly vary in both directions while staying small.
  const double background = 0.10 + 0.06 * dot3(n, A0) - 0.05 * dot3(n, A1) + 0.04 * dot3(n, A2);
  return std::clamp((hot - background) * 1.8, -1.0, 1.0);
}

double plumeEnvelope(double x) {
  // Strongest in the mantle and near the core-mantle boundary; weak in the crust and core.
  const double d = (x - 0.65) / 0.26;
  return std::exp(-d * d);
}

double plumeTemperatureK(const D3& n, double x, const BodyConfig& c) {
  double amplitude = 42.0;
  if (c.preset == BodyPreset::Ember) amplitude = 70.0;
  if (c.preset == BodyPreset::Rime || c.preset == BodyPreset::Moon) amplitude = 28.0;
  return amplitude * plumeAnomaly(n) * plumeEnvelope(x);
}

double meltingTemperatureK(InteriorLayer layer, double pressurePa) {
  const double pGPa = std::max(0.0, pressurePa) * 1.0e-9;
  switch (layer) {
    case InteriorLayer::Crust: return 1250.0 + 10.0 * pGPa;
    case InteriorLayer::UpperMantle: return 1400.0 + 12.0 * pGPa;
    case InteriorLayer::LowerMantle: return 1550.0 + 11.0 * pGPa;
    case InteriorLayer::OuterCore: return 1811.0 + 9.5 * pGPa;
    default: return 1811.0 + 25.0 * pGPa;
  }
}

struct PhaseResult {
  double meltFraction = 0;
  InteriorPhase phase = InteriorPhase::Solid;
};

PhaseResult phaseAt(InteriorLayer layer, double pressurePa, double temperatureK) {
  const double meltK = meltingTemperatureK(layer, pressurePa);
  const double band = 0.045;
  const double solidus = meltK * (1.0 - band);
  const double liquidus = meltK * (1.0 + band);
  PhaseResult out;
  out.meltFraction = std::clamp((temperatureK - solidus) / (liquidus - solidus), 0.0, 1.0);
  if (out.meltFraction <= 0.0) out.phase = InteriorPhase::Solid;
  else if (out.meltFraction >= 1.0) out.phase = InteriorPhase::Liquid;
  else out.phase = InteriorPhase::PartialMelt;
  return out;
}

}  // namespace

const char* interiorLayerName(InteriorLayer layer) {
  switch (layer) {
    case InteriorLayer::Crust: return "crust";
    case InteriorLayer::UpperMantle: return "upper mantle";
    case InteriorLayer::LowerMantle: return "lower mantle";
    case InteriorLayer::OuterCore: return "outer core";
    default: return "inner core";
  }
}

const char* interiorPhaseName(InteriorPhase phase) {
  switch (phase) {
    case InteriorPhase::Solid: return "solid";
    case InteriorPhase::PartialMelt: return "partial melt";
    default: return "liquid";
  }
}

BodyPreset bodyPresetForBody(int body) {
  switch (body) {
    case 1: return BodyPreset::Moon;
    case 2: return BodyPreset::Rime;
    case 3: return BodyPreset::Ember;
    default: return BodyPreset::MainPlanet;
  }
}

PlanetaryInterior::PlanetaryInterior(const WorldAdapter& world, InteriorMode mode)
    : PlanetaryInterior(world, bodyPresetForBody(world.body()), mode) {}

PlanetaryInterior::PlanetaryInterior(const WorldAdapter& world, BodyPreset preset, InteriorMode mode)
    : world_(&world), preset_(preset), mode_(mode) {
  radius_ = world.radius();
  if (!(radius_ > 0.0) || !std::isfinite(radius_)) radius_ = 1.0;
  scale_ = mode_ == InteriorMode::EarthAnalogue ? EarthRadiusM / radius_ : 1.0;
  build();
}

const PlanetaryInterior& PlanetaryInterior::cached(int body, double radius, InteriorMode mode) {
  if (!(radius > 0.0) || !std::isfinite(radius)) radius = 1.0;
  static std::map<std::tuple<int, double, InteriorMode>, std::unique_ptr<CachedInterior>> cache;
  const auto key = std::make_tuple(body, radius, mode);
  auto it = cache.find(key);
  if (it == cache.end()) {
    auto entry = std::make_unique<CachedInterior>(body, radius, mode);
    const PlanetaryInterior* result = &entry->interior;
    cache.emplace(key, std::move(entry));
    return *result;
  }
  return it->second->interior;
}

const PlanetaryInterior& PlanetaryInterior::cached(const WorldAdapter& world, InteriorMode mode) {
  return cached(world.body(), world.radius(), mode);
}

void PlanetaryInterior::build() {
  const BodyConfig c = configFor(preset_);
  // EarthAnalogue solves the radial profile on an Earth-sized body with the same normalized fractions. This keeps
  // gravity Earth-like (the 6371000 / R gravity scale) and pressure Earth-like as well, at any world radius.
  const double solverRadius = mode_ == InteriorMode::EarthAnalogue ? EarthRadiusM : radius_;
  shells_.assign(RadialShells, Shell{});
  for (int i = 0; i < RadialShells; i++) {
    Shell& s = shells_[i];
    s.xLo = static_cast<double>(i) / RadialShells;
    s.xHi = static_cast<double>(i + 1) / RadialShells;
    s.xCenter = 0.5 * (s.xLo + s.xHi);
    s.radiusCenter = s.xCenter * radius_;
    const LayerMaterial& m = materialFor(c, layerAt(c, s.xCenter));
    s.densityKgM3 = m.referenceDensityKgM3;
  }

  std::vector<double> shellMass(RadialShells, 0.0);
  std::vector<double> temperature(RadialShells, c.surfaceTemperatureK);
  std::vector<double> gravity(RadialShells, 0.0);
  std::vector<double> pressure(RadialShells, 0.0);
  std::vector<double> density(RadialShells, 0.0);
  for (int i = 0; i < RadialShells; i++) density[i] = shells_[i].densityKgM3;

  double lastCenterPressure = 0.0;
  double lastCenterTemperature = c.surfaceTemperatureK;
  double lastSurfaceGravity = 0.0;

  for (int pass = 0; pass < HydrostaticPasses; pass++) {
    // 1. Shell masses and enclosed mass; gravity g(0) = 0 and g(r) = G M(r) / r^2.
    double cumulative = 0.0;
    double totalMass = 0.0;
    for (int i = 0; i < RadialShells; i++) {
      const double rLo = shells_[i].xLo * solverRadius;
      const double rHi = shells_[i].xHi * solverRadius;
      const double rMid = shells_[i].xCenter * solverRadius;
      shellMass[i] = density[i] * (4.0 * Pi / 3.0) * (rHi * rHi * rHi - rLo * rLo * rLo);
      const double massToMid = cumulative + density[i] * (4.0 * Pi / 3.0) * (rMid * rMid * rMid - rLo * rLo * rLo);
      gravity[i] = rMid > 0.0 ? GravitationalConstant * massToMid / (rMid * rMid) : 0.0;
      cumulative += shellMass[i];
      totalMass += shellMass[i];
    }
    lastSurfaceGravity = GravitationalConstant * totalMass / (solverRadius * solverRadius);

    // 2. Temperature: conductive crust, boundary jumps at Moho and CMB, adiabatic mantle and core.
    double topT = c.surfaceTemperatureK;
    double topX = 1.0;
    InteriorLayer topLayer = InteriorLayer::Crust;
    for (int i = RadialShells - 1; i >= 0; i--) {
      Shell& s = shells_[i];
      const InteriorLayer layer = layerAt(c, s.xCenter);
      if (layer != topLayer) {
        if (layer == InteriorLayer::UpperMantle && topLayer == InteriorLayer::Crust) topT += c.mohoTemperatureJumpK;
        if (layer == InteriorLayer::OuterCore && topLayer == InteriorLayer::LowerMantle) topT += c.cmbTemperatureJumpK;
      }
      const double stepX = std::max(0.0, topX - s.xCenter);
      double t = topT;
      if (layer == InteriorLayer::Crust) {
        const double slope = (c.mohoTopTemperatureK - c.surfaceTemperatureK) / std::max(1.0 - c.crustBaseX, 1e-6);
        t = topT + slope * stepX;
      } else {
        const LayerMaterial& m = materialFor(c, layer);
        const double k = m.thermalExpansionPerK * gravity[i] * solverRadius / std::max(m.heatCapacityJPerKgK, 1.0);
        t = topT * std::exp(std::clamp(k * stepX, -2.0, 4.0));
      }
      temperature[i] = std::max(t, 1.0);
      topT = temperature[i];
      topX = s.xCenter;
      topLayer = layer;
    }

    // 3. Pressure inward from P(R) = 0: dP/dr = -rho g.
    double pTop = 0.0;
    for (int i = RadialShells - 1; i >= 0; i--) {
      Shell& s = shells_[i];
      const double dr = (s.xHi - s.xLo) * solverRadius;
      const double dp = density[i] * gravity[i] * dr;
      pressure[i] = pTop + 0.5 * dp;
      pTop += dp;
    }
    lastCenterPressure = pTop;
    lastCenterTemperature = temperature[0];

    // 4. Compressible density: rho = rho0 (1 + P/K0 - alpha (T - T0)).
    const double referenceTemperatureK = 293.15;
    for (int i = 0; i < RadialShells; i++) {
      const LayerMaterial& m = materialFor(c, layerAt(c, shells_[i].xCenter));
      const double stretch = 1.0 + pressure[i] / m.bulkModulusPa - m.thermalExpansionPerK * (temperature[i] - referenceTemperatureK);
      density[i] = std::clamp(m.referenceDensityKgM3 * stretch, m.referenceDensityKgM3 * 0.25, m.referenceDensityKgM3 * 2.5);
    }
  }

  for (int i = 0; i < RadialShells; i++) {
    shells_[i].densityKgM3 = density[i];
    shells_[i].gravityMps2 = gravity[i];
    shells_[i].pressurePa = pressure[i];
    shells_[i].temperatureK = temperature[i];
  }
  centerPressure_ = lastCenterPressure;
  centerTemperature_ = lastCenterTemperature;
  surfaceGravity_ = lastSurfaceGravity;
}

InteriorSample PlanetaryInterior::sampleInterior(const D3& n, double depth) const {
  const BodyConfig c = configFor(preset_);
  const D3 nn = normalized(n);

  if (!(depth > 0.0) || !std::isfinite(depth)) depth = 0.0;
  if (depth > radius_) depth = radius_;

  const double x = std::clamp(1.0 - depth / radius_, 0.0, 1.0);
  const InteriorLayer layer = layerAt(c, x);

  InteriorSample out;
  out.layer = layer;
  out.normalizedRadius = x;
  out.radiusM = x * radius_;

  if (x <= 0.0) {
    // Exact centre: g(0) = 0; use the innermost shell values and the exact integrated central pressure.
    out.densityKgM3 = shells_.empty() ? 0.0 : shells_[0].densityKgM3;
    out.pressurePa = centerPressure_;
    out.gravityMps2 = 0.0;
    out.temperatureK = centerTemperature_;
  } else {
    // Interpolate between shell centres, clamped to the first and last shell.
    const double t = x * RadialShells - 0.5;
    int i0 = static_cast<int>(std::floor(t));
    double f = t - i0;
    if (i0 < 0) {
      i0 = 0;
      f = 0.0;
    }
    if (i0 >= RadialShells - 1) {
      i0 = RadialShells - 1;
      f = 0.0;
    }
    const Shell& a = shells_[i0];
    const Shell& b = shells_[std::min(i0 + 1, RadialShells - 1)];
    out.densityKgM3 = a.densityKgM3 + (b.densityKgM3 - a.densityKgM3) * f;
    out.pressurePa = a.pressurePa + (b.pressurePa - a.pressurePa) * f;
    out.gravityMps2 = a.gravityMps2 + (b.gravityMps2 - a.gravityMps2) * f;
    out.temperatureK = a.temperatureK + (b.temperatureK - a.temperatureK) * f;
  }

  // Surface is exactly at sea level with zero pressure and the preset surface temperature.
  if (x >= 1.0) {
    out.pressurePa = 0.0;
    out.gravityMps2 = surfaceGravity_;
    out.temperatureK = c.surfaceTemperatureK;
  }

  // Add the angular plume anomaly. It is a function of unit direction and normalized radius only.
  out.temperatureK = std::max(1.0, out.temperatureK + plumeTemperatureK(nn, x, c));

  const PhaseResult phase = phaseAt(layer, out.pressurePa, out.temperatureK);
  out.meltFraction = phase.meltFraction;
  out.phase = phase.phase;

  // Crust rock and ore come directly from geology.h at the same (direction, depth in metres).
  if (layer == InteriorLayer::Crust && world_ != nullptr) {
    const GeologySample g = sampleAt(*world_, nn, depth);
    out.rock = g.rock;
    out.ore = g.ore;
    out.oreRichness = g.richness;
  }
  return out;
}

}  // namespace sandbox
