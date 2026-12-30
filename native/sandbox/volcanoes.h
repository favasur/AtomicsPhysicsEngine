// Realistic volcanoes on top of the headless planetary interior and plate world. Everything is SI (m, s, Pa, K, kg)
// and headless; no renderer, files or world edits.
//
// Magma generation uses a pressure- and water-shifted solidus fed by PlanetaryInterior::sampleInterior at three
// tectonic settings: decompression melting under divergent ridges and hotspots (dry, basaltic) and flux melting of the
// mantle wedge above a subducting slab (wet, andesitic to rhyolitic). Melt drains into a shallow chamber whose
// overpressure dP obeys d(dP)/dt = (Q_in - Q_out) / (beta_c V), with a buoyancy-driven supply Q_in ~ drho g k / eta and
// an eruption when dP passes the roof tensile strength. Eruption style follows the Arrhenius melt viscosity and the
// Henry's-law gas volume fraction in the upper conduit: fluids ooze quietly and build broad shields, sticky gas-rich
// magmas fragment into explosive columns and steep cones, and a large drain can collapse a caldera. All lengths are
// fractions of the radius and pressures are Earth-analogue, so the same parameters give the same dimensionless state
// at any planet size.
#pragma once

#include <cstdint>
#include <vector>

#include "adapter.h"
#include "geology.h"
#include "interior.h"
#include "tectonics.h"

namespace sandbox {

enum class VolcanoKind : uint8_t { Shield = 0, Stratovolcano };
enum class EruptionStyle : uint8_t { Effusive = 0, Explosive };

const char* volcanoKindName(VolcanoKind kind);
const char* eruptionStyleName(EruptionStyle style);

// Solidus of mantle rock under pressure P and water mass fraction w:
// T_sol = T0 + alpha P - beta P^2 - gamma_w w^0.75, with P in GPa. The constants are calibrated to the upper-mantle
// temperatures of the interior model. T_liq is T_sol plus the melting interval.
double mantleSolidusK(double pressurePa, double waterMassFraction);
double mantleLiquidusK(double pressurePa, double waterMassFraction);
// phi = clamp((T - T_sol) / (T_liq - T_sol), 0, 1). Zero below the solidus, one above the liquidus.
double mantleMeltFraction(double temperatureK, double pressurePa, double waterMassFraction);

// Arrhenius melt viscosity eta = eta0 * exp(Ea / (R T)). Ea rises with silica fraction (0.48 basalt .. 0.72
// rhyolite) and falls a little with dissolved water. Returns Pa*s.
double magmaViscosityPaS(double temperatureK, double silicaFraction, double waterMassFraction);
// Henry's law: most dissolved water at pressure P, w_sat = s * sqrt(P), as a mass fraction.
double waterSolubilityFraction(double pressurePa);
// Gas volume fraction alpha_g in the upper conduit at pressure P. Excess water w - w_sat(P) exsolves; low-viscosity
// melt lets bubbles escape (smaller retained fraction) while sticky melt traps them.
double gasVolumeFraction(double pressurePa, double temperatureK, double waterMassFraction, double silicaFraction,
                         double viscosityPaS);
// Landform slope from viscosity: runny basalt gives 3-10 degree shields, sticky rhyolite 25-35 degree cones.
double reposeSlopeDegrees(double viscosityPaS);

// Magma density (kg/m3) from silica and dissolved water.
double magmaDensityKgM3(double silicaFraction, double waterMassFraction);

// One vent's magma source and melt properties at the current step.
struct MagmaState {
  double sourceTemperatureK = 0;  // temperature where melting happens
  double sourcePressurePa = 0;    // pressure where melting happens
  double sourceRockDensityKgM3 = 0;
  double sourceGravityMps2 = 0;
  double chamberDepthFraction = 0;
  double solidusK = 0, liquidusK = 0;
  double meltFraction = 0;        // phi
  double waterSourceFraction = 0; // water in the mantle source
  double waterFraction = 0;       // dissolved water in the melt
  double silicaFraction = 0.5;    // x_SiO2
  double magmaTemperatureK = 0;
  double viscosityPaS = 0;
  double gasFraction = 0;         // alpha_g in the upper conduit
  bool melting = false;           // phi above the percolation threshold
  bool flux = false;              // flux melting (subduction wedge) or decompression
  bool hotspot = false;           // plume-fed decompression melting
  bool explosive = false;         // alpha_g at or above the fragmentation threshold
};

struct VolcanoParams {
  int maxVents = 12;
  // Solidus and liquidus.
  double solidusT0K = 850.0;
  double solidusAlphaKPerGPa = 105.0;
  double solidusBetaKPerGPa2 = 1.2;
  double solidusWaterK = 70000.0;  // gamma_w: water lowers the solidus by gamma_w * w^0.75
  double liquidusIntervalK = 300.0;
  double liquidusIntervalKPerGPa = 60.0;
  double percolationThreshold = 0.025;  // melt drains upward above this phi
  // Viscosity and gas.
  double viscosityPreExponentPaS = 3.0e-4;
  double viscosityActivationBaseJPerMol = 150000.0;
  double viscosityActivationSilicaJPerMol = 600000.0;
  double viscosityWaterPlasticizer = 0.12;
  double waterSolubilityFractionPerSqrtPa = 1.7e-6;
  double upperConduitPressurePa = 4.0e6;
  double fragmentationGasFraction = 0.72;
  double gasRetentionLogViscosityLow = 2.5;
  double gasRetentionLogViscosityHigh = 7.5;
  // Melting settings.
  double decompressionSourceDepthFraction = 0.10;  // deep mantle that rises and keeps its heat
  double decompressionMeltDepthFraction = 0.025;   // shallow depth where the pressure has dropped
  double decompressionExcessK = 80.0;              // hot upwelling above the ambient profile
  double decompressionWaterFraction = 0.0001;      // 0.01 wt% water: nearly dry ridge basalt
  double hotspotExcessK = 160.0;                   // extra heat of a mantle plume above a ridge
  double hotspotWaterFraction = 0.00012;
  double wedgeDepthFraction = 0.06;                // mantle wedge above the slab
  double wedgeWaterFractionMin = 0.0027;           // slab-released water per arc vent
  double wedgeWaterFractionMax = 0.0035;
  double arcVentOffsetRad = 0.055;                 // arc vent offset from the trench into the overriding plate
  int hotspotCount = 2;
  // Chamber and eruption.
  double chamberDepthFraction = 0.010;
  double chamberRadiusFraction = 0.025;
  double chamberRoofStrengthPa = 5.0e6;  // mean crustal tensile strength; per vent 0.5-1.0 of this (2.5-5 MPa)
  double chamberClosurePressurePa = 0.5e6;
  double chamberWallCompressibilityPerPa = 8.0e-9;
  double rockPermeabilityM2 = 1.0e-13;
  double feedAreaFactor = 8.0;
  double arcFeedAreaFactor = 3.0;       // water-rich arcs gather melt from a broad wedge
  double conduitOutflowM3 = 0.05;       // dike conductance: Q_out = conduitOutflowM3 * dP / eta
  double foamDriveKPa = 14.0e6;         // extra pressure drop an explosive (fragmenting) eruption can draw
  double calderaPressurePa = 6.5e6;     // roof loses support when dP falls below -this
  double calderaHeightLossFraction = 0.35;
  double calderaCraterFraction = 0.42;
  // Initial landform shape.
  double shieldRadiusFraction = 0.060;
  double stratoconeRadiusFraction = 0.038;
  double shieldCraterFraction = 0.10;
  double stratoconeCraterFraction = 0.16;
  double craterDepthHeightFraction = 0.10;  // simple crater depth / cone height
  double initialOverpressureMin = 0.45;     // initial chamber overpressure as a fraction of the roof strength
  double initialOverpressureMax = 0.92;
};

// One volcanic vent: a mature cone on the ground with a magma chamber below it.
struct VolcanoVent {
  int id = 0;
  D3 center{};
  VolcanoKind kind = VolcanoKind::Shield;
  int boundaryIndex = -1;  // boundary arc at birth, -1 for a hotspot
  bool hotspot = false;
  // Landform (fractions of the radius): cone base radius, height, crater radius / cone radius, summit depression depth.
  double radiusFrac = 0, heightFrac = 0, craterFrac = 0.1, depressionFrac = 1e-4;
  double slopeDegrees = 6.0;
  // Magma source and melt state (from sampleInterior).
  MagmaState magma;
  // Chamber.
  double chamberRadiusFrac = 0.025;
  double roofDepthFrac = 0.010;
  double roofStrengthPa = 5.0e6;
  double overpressurePa = 0;
  double chamberRockDensityKgM3 = 2800.0;
  double chamberGravityMps2 = 9.0;
  // Eruption history.
  int eruptionCount = 0, calderaCount = 0;
  bool dikeOpen = false;
  double lastEruptionTime = -1.0;
  double lastEruptedVolumeM3 = 0;
  double totalEruptedVolumeM3 = 0;
  double waterSourceFraction = 0;
  double silicaBias = 0;
  double chamberSizeFactor = 1;
  double roofStrengthFactor = 1;
  double foamDriveFactor = 1;
  double randomPhase = 0;
};

// One eruption, queued in VolcanoWorld::pendingEruptions() for gameplay and terrain.
struct VolcanoEruption {
  int vent = -1;
  int step = 0;
  double timeSeconds = 0;
  VolcanoKind kind = VolcanoKind::Shield;
  EruptionStyle style = EruptionStyle::Effusive;
  D3 center{};
  double volumeM3 = 0;          // erupted volume (lava or tephra)
  double intensity = 0;         // 0..1
  double ashColumnHeightM = 0;  // 0 for an effusive eruption
  double overpressureBeforePa = 0, overpressureAfterPa = 0;
  bool caldera = false;
  double calderaDropM = 0;
  double silicaFraction = 0, viscosityPaS = 0, gasFraction = 0, meltFraction = 0;
  double sourceTemperatureK = 0, sourcePressurePa = 0, solidusK = 0;
};

class VolcanoWorld {
 public:
  VolcanoWorld(const PlanetaryInterior& interior, uint64_t seed, const VolcanoParams& params = {});

  // Seeds vents: one above each convergent boundary (in the overriding plate), one on each divergent boundary, and a
  // few intraplate hotspots. Safe to call again after a plate epoch: new boundaries can gain new vents, existing
  // vents stay.
  void placeVents(const std::vector<PlateBoundaryArc>& arcs);
  // Advances chambers by dt seconds: samples melt, fills chambers, triggers and runs eruptions, changes the cones.
  void step(double dt, const std::vector<PlateBoundaryArc>& arcs);

  int volcanoCount() const { return static_cast<int>(vents_.size()); }
  const VolcanoVent& volcano(int index) const { return vents_[static_cast<std::size_t>(index)]; }
  const std::vector<VolcanoVent>& vents() const { return vents_; }
  const std::vector<VolcanoEruption>& pendingEruptions() const { return pending_; }
  void clearPendingEruptions() { pending_.clear(); }
  int totalEruptions() const { return totalEruptions_; }
  int effusiveCount() const { return effusive_; }
  int explosiveCount() const { return explosive_; }
  int calderaCount() const { return calderas_; }
  int totalSteps() const { return step_; }
  double radiusM() const { return radius_; }
  double timeSeconds() const { return time_; }
  uint64_t seed() const { return seed_; }
  const VolcanoParams& params() const { return params_; }

  // The magma state a vent at dir would see in the given tectonic setting (uses sampleInterior).
  MagmaState sampleMagma(const D3& dir, VolcanoKind kind, bool hotspot, double waterSourceFraction, double silicaBias) const;

 private:
  void addArcVent(const PlateBoundaryArc& arc, int arcIndex);
  void addHotspots(const std::vector<PlateBoundaryArc>& arcs);
  bool arcSupportsVent(const VolcanoVent& v, const std::vector<PlateBoundaryArc>& arcs) const;
  void growCone(VolcanoVent& v, double volumeM3, EruptionStyle style);
  void calderaCollapse(VolcanoVent& v, VolcanoEruption& event);

  const PlanetaryInterior* interior_ = nullptr;
  VolcanoParams params_;
  uint64_t seed_ = 1;
  uint64_t rng_ = 1;
  double radius_ = 1.0;
  double time_ = 0.0;
  int step_ = 0;
  int hotspotsPlaced_ = 0;
  std::vector<VolcanoVent> vents_;
  std::vector<VolcanoEruption> pending_;
  int totalEruptions_ = 0, effusive_ = 0, explosive_ = 0, calderas_ = 0;
};

}  // namespace sandbox
