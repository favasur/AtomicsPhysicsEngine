// Phase 7 of the interior physics plan: realistic faults, subduction and earthquakes on top of the headless
// planetary interior model. Everything is SI (m, s, Pa, K, kg) and headless; no renderer, files or world edits.
//
// Radius invariance: every geometric length is a fraction of PlanetaryInterior::radiusM(), and pressure, gravity and
// temperature come from PlanetaryInterior::sampleInterior at each point's normalized depth. Plate rates, spring
// stiffness and slip distances are normalized by the radius so the same parameters on s120 and s600 give the same
// dimensionless stress ratios, normalized slip and rupture pattern.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "adapter.h"
#include "interior.h"

namespace sandbox {

// ---------------------------------------------------------------------------------------------------------------
// 1. Faults and brittle failure: Mohr-Coulomb failure, Anderson fault styles and the brittle-ductile transition.
// ---------------------------------------------------------------------------------------------------------------

enum class FaultStyle : uint8_t { Normal = 0, Thrust, StrikeSlip };
enum class FaultRheology : uint8_t { StickSlip = 0, RateState };

const char* faultStyleName(FaultStyle style);
const char* faultRheologyName(FaultRheology rheology);

// tau_crit = C + mu_s * max(0, sigma_n - P_f), all in Pa. P_f is the pore-fluid pressure.
double coulombCriticalShearPa(double cohesionPa, double staticFriction, double normalStressPa, double porePressurePa);

// Anderson's classification from the principal compressive stresses (Pa). The vertical stress is compared with the
// larger and smaller horizontal stresses: sigma_v largest -> Normal, smallest -> Thrust, otherwise StrikeSlip.
FaultStyle andersonFaultStyle(double sigmaVerticalPa, double sigmaHorizontalMaxPa, double sigmaHorizontalMinPa);

// Angle between sigma1 and the fault plane: theta = 0.5 * atan(1 / max(mu_s, 1e-4)) radians (about 30 deg for
// mu_s = 0.6). Dip is measured from horizontal: Normal 90 - theta (steep, ~60 deg), Thrust theta (~30 deg),
// StrikeSlip 90 deg (vertical plane).
double andersonThetaRadians(double staticFriction);
double andersonDipRadians(FaultStyle style, double staticFriction);

// Ductile dislocation-creep shear strength: tau_d = tau_ref (eps_dot / eps_ref)^(1/n) exp(Q/nR (1/T - 1/T_ref)).
// At the reference temperature (723.15 K = 450 C) and strain rate (1e-15 /s) it equals 50 MPa. For a crustal
// critical shear of 200 MPa the brittle-ductile crossover falls near 685 K (412 C), inside the 300-450 C range.
inline constexpr double DuctileReferenceTemperatureK = 723.15;
inline constexpr double DuctileReferenceStrainRatePerS = 1.0e-15;
inline constexpr double DuctileReferenceStrengthPa = 50.0e6;
inline constexpr double DuctileStressExponent = 3.5;
inline constexpr double DuctileActivationEnergyJPerMol = 530.0e3;

double ductileShearStrengthPa(double temperatureK, double strainRatePerS = DuctileReferenceStrainRatePerS);
// tau_max = min(criticalShearPa, ductileShearStrengthPa(T, strainRate)).
double brittleDuctileShearStrengthPa(double criticalShearPa, double temperatureK,
                                     double strainRatePerS = DuctileReferenceStrainRatePerS);

// Shared brittle-rock constants for the slab core and the fault patches.
struct BrittleParams {
  double cohesionPa = 10.0e6;
  double staticFriction = 0.6;
  double porePressureRatio = 0.4;  // P_f = ratio * normal stress, clamped to [0, 1]
  double strainRatePerS = DuctileReferenceStrainRatePerS;
};

// Effective normal stress max(0, sigma_n - P_f) with P_f = ratio * sigma_n.
double effectiveNormalStressPa(double normalStressPa, double porePressureRatio);

// ---------------------------------------------------------------------------------------------------------------
// 2. Subduction: half-space cooling, slab pull against bending and drag, and a tracked cold slab core.
// ---------------------------------------------------------------------------------------------------------------

inline constexpr double MantleThermalDiffusivity = 1.0e-6;  // m^2/s
// 660 km of a 6371 km Earth as a fraction of the radius: the deep limit for Wadati-Benioff earthquakes.
inline constexpr double SlabDeepQuakeDepthFraction = 660000.0 / 6371000.0;

// Half-space cooling: h(t) = 2.32 * sqrt(kappa * t), clamped to t >= 0.
double lithosphereThicknessM(double ageSeconds, double kappa = MantleThermalDiffusivity);

// Slab pull per unit trench length (N/m): delta_rho * g * h * L * sin(dip), delta_rho = rho_m * alpha * delta_T.
double slabPullForcePerM(double mantleDensityKgM3, double thermalExpansionPerK, double deltaTemperatureK,
                         double gravityMps2, double slabThicknessM, double slabLengthM, double dipRadians);

// Bending resistance at the trench per unit trench length. Follows the plan's proportionality F_b ~ E h^3 / R_b^3
// (coefficient dimensionless, R_b in metres); it is a simplified resisting term, not a dimensionally derived one.
double bendingResistancePerM(double youngsModulusPa, double slabThicknessM, double bendRadiusM,
                             double coefficient = 1.0);

// F_sp = F_b + F_d with viscous drag F_d = c_d * eta * v_sink: v = max(0, (F_sp - F_b) / (c_d * eta)).
double sinkingSpeedMps(double slabPullPerM, double bendingPerM, double mantleViscosityPaS,
                       double dragCoefficient = 1.0);

struct SubductionParams {
  double thermalAgeSeconds = 8.0e7 * 365.25 * 86400.0;  // 80 Myr old oceanic lithosphere
  double dipRadians = 0.7853981633974483;                // 45 deg, clamped to (0, pi/2]
  double initialLengthFraction = 0.15;                   // subducted slab length at construction, L / R
  double nodeSpacingFraction = 0.0025;                   // spacing of tracked slab nodes / R
  double maxLengthFraction = 0.35;                       // growth stops at this down-dip length / R
  double thermalAgingScaleSeconds = 3.0e7 * 365.25 * 86400.0;  // cold-anomaly growth timescale (30 Myr)
  double thermalExpansionPerK = 3.0e-5;
  double youngsModulusPa = 70.0e9;
  // The plan only fixes the proportionality F_b ~ E h^3 / R_b^3. The small dimensionless coefficient and the
  // generous bend radius keep F_b below F_sp for an 80 Myr slab on a 600 km world while still letting a young,
  // thin, weak slab feel the resistance.
  double bendingCoefficient = 0.01;
  double bendRadiusFraction = 0.1;                       // trench bend radius / R
  double mantleViscosityPaS = 1.0e21;
  double dragCoefficient = 1.0;
  double mantleReferenceDepthFraction = 0.5 * SlabDeepQuakeDepthFraction;  // where the mantle reference T is read
  BrittleParams brittle;                                 // slab-core cohesion, friction, pore pressure, strain rate
};

// One tracked material point along the dipping slab, from the trench down to the slab tip.
struct SlabNode {
  double downDipM = 0;         // distance from the trench along the slab
  double depthM = 0;           // depth below the surface
  double normalizedDepth = 0;  // depthM / R
  double slabTemperatureK = 0; // cold core temperature
  double ambientTemperatureK = 0;
  double pressurePa = 0;       // ambient pressure at this depth, from sampleInterior
  double densityKgM3 = 0;      // ambient density, from sampleInterior
  double gravityMps2 = 0;      // ambient gravity, from sampleInterior
  double criticalShearPa = 0;  // brittle (Mohr-Coulomb) strength of the slab core at the local pressure
  double shearStrengthPa = 0;  // min(criticalShearPa, ductile strength at slabTemperatureK)
  bool brittle = false;        // cold core is brittle and inside the 660 km-equivalent depth limit
  bool surroundingBrittle = false;  // ambient rock at the same pressure and temperature would be brittle
  bool deepQuake = false;      // brittle slab core surrounded by ductile rock: a Wadati-Benioff event zone
};

// A subducting slab sampled at normalized depth. It reads density, gravity, pressure and temperature from the
// interior and advances its nodes by the sinking speed from the slab-pull/bending/drag balance.
class SubductingSlab {
 public:
  SubductingSlab(const PlanetaryInterior& interior, const D3& trenchDirection, const SubductionParams& params = {});
  SubductingSlab(const PlanetaryInterior& interior, const D3& trenchDirection, double dipRadians,
                 const SubductionParams& params = {});

  // Advances the slab by dt seconds: nodes descend by v_sink * dt and warm towards ambient mantle with the
  // half-space thermal time constant h^2 / (pi^2 kappa). New cold nodes enter at the trench; nodes past
  // maxLengthFraction * R are dropped. Non-finite or non-positive dt is ignored.
  void step(double dt);

  double radiusM() const { return radius_; }
  double dipRadians() const { return dipRadians_; }
  double slabThicknessM() const { return thicknessM_; }
  double slabLengthM() const { return lengthM_; }
  double sinkingSpeedMps() const { return sinkMps_; }
  double slabPullForcePerM() const { return pullPerM_; }
  double bendingResistancePerM() const { return bendPerM_; }
  double deepQuakeDepthLimitM() const { return SlabDeepQuakeDepthFraction * radius_; }
  double maxBrittleDepthM() const;
  double trenchCoreTemperatureK() const { return trenchCoreK_; }
  int nodeCount() const { return static_cast<int>(nodes_.size()); }
  const SlabNode& node(int index) const { return nodes_[static_cast<std::size_t>(index)]; }
  const std::vector<SlabNode>& nodes() const { return nodes_; }
  // Nearest tracked node to depthM when the slab reaches that depth; otherwise a default (non-brittle) node.
  SlabNode stateAtDepth(double depthM) const;

 private:
  SlabNode makeNode(double downDipM, double temperatureK) const;
  D3 directionAt(double downDipM) const;
  void refreshDerived();

  const PlanetaryInterior* interior_ = nullptr;
  SubductionParams params_;
  D3 trench_;
  D3 dipDirection_;
  double radius_ = 0.0;
  double dipRadians_ = 0.0;
  double thicknessM_ = 0.0;
  double lengthM_ = 0.0;
  double sinkMps_ = 0.0;
  double pullPerM_ = 0.0;
  double bendPerM_ = 0.0;
  double trenchCoreK_ = 0.0;
  std::vector<SlabNode> nodes_;
};

// ---------------------------------------------------------------------------------------------------------------
// 3. Earthquakes: slip deficit, stick-slip (Burridge-Knopoff) and rate-and-state friction on a fault patch grid.
// ---------------------------------------------------------------------------------------------------------------

struct FaultGridParams {
  FaultStyle style = FaultStyle::Thrust;
  FaultRheology rheology = FaultRheology::StickSlip;
  BrittleParams brittle;                     // cohesion, static friction, pore pressure, strain rate
  int alongStrikePatches = 7;
  int downDipPatches = 10;
  double patchLengthFraction = 0.025;        // patch size along strike / R
  double downDipWidthFraction = 0.05;        // whole fault width down dip / R
  // Rotation of the fault's strike axis about its centre direction (radians clockwise from tangentFrame's default
  // strike). Plate-boundary faults use it to lie along their boundary arc; 0 keeps the unrotated grid.
  double strikeAzimuth = 0.0;
  // brittle.staticFriction is the static friction (and rate-and-state mu_0) of the fault.
  double dynamicFriction = 0.2;              // dynamic friction after failure (stick-slip)
  double transferFraction = 0.25;            // fraction of a stress drop handed to neighbouring patches
  double shearModulusPa = 30.0e9;            // crustal shear modulus G
  double plateVelocityFractionPerSecond = 2.5e-16;  // v_pl / R (~5 cm/yr on an Earth-sized planet)
  double initialSlipDeficitFraction = 0.0;   // initial u / R on every patch
  // Rate-and-state friction (aging law). Brittle patches are velocity-weakening (rateA < rateB); ductile patches
  // use rateA + rateStateDuctileStrengthBoost > rateB so they creep aseismically.
  double rateA = 0.010;
  double rateB = 0.015;
  double rateStateDuctileStrengthBoost = 0.008;
  double rateReferenceVelocityFractionPerSecond = 1.0e-13;  // V0 / R
  double criticalSlipDistanceFraction = 5.0e-7;             // D_c / R
  double radiationDampingPaSPerM = 4.5e6;                   // eta_v, regularises coseismic slip
  double seismicVelocityThresholdMps = 1.0e-3;              // rate-state slip above this counts as seismic
  int maxSubstepsPerStep = 4000;
};

struct FaultPatch {
  int strikeIndex = 0;
  int dipIndex = 0;
  D3 direction;                // unit surface direction below the patch centre
  double alongStrikeM = 0;     // signed offset from the fault centre along strike
  double downDipM = 0;         // distance from the surface trace along the fault plane
  double depthM = 0;
  double normalizedDepth = 0;  // depthM / R
  double areaM2 = 0;
  double normalStressPa = 0;   // lithostatic pressure from sampleInterior (compressive)
  double porePressurePa = 0;
  double effectiveNormalStressPa = 0;
  double temperatureK = 0;
  double gravityMps2 = 0;
  double densityKgM3 = 0;
  double coulombStrengthPa = 0;    // full brittle strength before the ductile cap
  double ductileStrengthPa = 0;
  double criticalShearPa = 0;      // tau_max = min(coulomb, ductile)
  bool seismogenic = false;        // brittle strength controls; stick-slip patches can rupture here
  bool velocityWeakening = false;  // rate-and-state a - b < 0
  double slipDeficitM = 0;         // u
  double slipM = 0;                // cumulative slip
  double slipVelocityMps = 0;      // average slip velocity over the last step
  double shearStressPa = 0;        // k * u (elastic loading stress)
  double stateThetaS = 0;          // rate-and-state contact age theta
};

struct Earthquake {
  int id = 0;
  int step = 0;
  double timeSeconds = 0;
  int patchCount = 0;
  double areaM2 = 0;
  double meanSlipM = 0;
  double maxSlipM = 0;
  double momentNm = 0;
  double magnitude = 0;
  double minDepthM = 0;
  double maxDepthM = 0;
  double centroidDepthFraction = 0;  // area-weighted depth / R
  double alongStrikeFraction = 0;    // area-weighted centre along the fault, -0.5..0.5 of the fault length
  double alongStrikeExtentFraction = 0;  // ruptured along-strike span / fault length, 0..1
};

double seismicMomentNm(double shearModulusPa, double ruptureAreaM2, double meanSlipM);
double momentMagnitude(double momentNm);

// A rectangular grid of fault patches centred on a surface direction. Patch lengths, depth and slip deficit are
// normalized by the interior radius; stress, temperature and gravity come from sampleInterior at every patch.
class FaultSystem {
 public:
  FaultSystem(const PlanetaryInterior& interior, const D3& centerDirection, const FaultGridParams& params = {});

  // Advances the earthquake cycle by dt seconds. Stick-slip: load, fail, slip to arrest and transfer stress to
  // neighbours, then group the connected ruptured patches into earthquakes. Rate-state: quasi-dynamic substeps of
  // the aging law with radiation damping, then connected patches that slipped seismically form an earthquake.
  void step(double dt);
  void setPatchSlipDeficit(int strikeIndex, int dipIndex, double slipDeficitM);
  void setPatchSlipDeficitFraction(int strikeIndex, int dipIndex, double fractionOfRadius);
  // Adds an external shear-stress change (Pa, positive loads the patch, negative unloads it) from another fault's
  // earthquake. Stress stays in [0, 1.2 * critical shear] so one event cannot load a patch without bound.
  void addPatchShearStress(int strikeIndex, int dipIndex, double deltaPa);

  double radiusM() const { return radius_; }
  double timeSeconds() const { return timeSeconds_; }
  int stepCount() const { return stepCount_; }
  double plateVelocityMps() const { return plateVelocityMps_; }
  double stiffnessPaPerM() const { return stiffnessPaPerM_; }
  double dipRadians() const { return dipRadians_; }
  double alongStrikeLengthM() const;
  double downDipWidthM() const { return totalDownDipM_; }
  int alongStrikePatches() const { return nx_; }
  int downDipPatches() const { return nz_; }
  int patchCount() const { return static_cast<int>(patches_.size()); }
  int seismogenicCount() const;
  const FaultPatch& patch(int strikeIndex, int dipIndex) const;
  const std::vector<FaultPatch>& patches() const { return patches_; }
  const FaultGridParams& params() const { return params_; }
  const std::vector<Earthquake>& earthquakes() const { return earthquakes_; }
  double largestMagnitude() const;

 private:
  int indexOf(int strikeIndex, int dipIndex) const { return dipIndex * nx_ + strikeIndex; }
  void stepStickSlip(double dt);
  void stepRateState(double dt);
  void runStickSlipCascade();
  void recordRateStateEvents(const std::vector<double>& stepSlip, const std::vector<double>& peakVelocity);
  double solveRateStateVelocity(const FaultPatch& p, double a, double thetaS) const;
  void refreshPatch(int index);

  const PlanetaryInterior* interior_ = nullptr;
  FaultGridParams params_;
  D3 center_;
  D3 strikeAxis_;
  D3 dipAxis_;
  double radius_ = 0.0;
  double dipRadians_ = 0.0;
  double patchLengthM_ = 0.0;
  double patchWidthDownDipM_ = 0.0;
  double totalDownDipM_ = 0.0;
  double stiffnessPaPerM_ = 0.0;
  double plateVelocityMps_ = 0.0;
  int nx_ = 0;
  int nz_ = 0;
  double timeSeconds_ = 0.0;
  int stepCount_ = 0;
  int nextEventId_ = 1;
  std::vector<FaultPatch> patches_;
  std::vector<Earthquake> earthquakes_;
};

// ---------------------------------------------------------------------------------------------------------------
// 4. A tectonic region: active faults of all three Anderson styles (stick-slip and rate-and-state) with a slab.
// ---------------------------------------------------------------------------------------------------------------

enum class TectonicFeature : uint8_t { ThrustStickSlip = 0, NormalStickSlip, StrikeSlipRateState };

struct TectonicEvent {
  TectonicFeature feature = TectonicFeature::ThrustStickSlip;
  FaultStyle style = FaultStyle::Thrust;
  FaultRheology rheology = FaultRheology::StickSlip;
  Earthquake quake;
  int faultIndex = -1;  // source fault in its region or plate world; -1 when unknown
  D3 epicenter{};       // surface direction of the source fault at the time of the quake
};

struct TectonicRegionParams {
  FaultGridParams thrust;      // Thrust, stick-slip
  FaultGridParams normal;      // Normal, stick-slip
  FaultGridParams strikeSlip;  // Strike-slip, rate-and-state
  SubductionParams slab;
  // Preloads every seismogenic patch to this fraction of its critical shear, so a region starts with stored
  // elastic strain instead of waiting a full first cycle.
  double initialStressFraction = 0.0;
  TectonicRegionParams();
};

// Parameters fitted to a small, Earth-gravity world (the survival game's 3 km planet): a thick cold lithosphere
// so slab pull beats bending and stays cold through a play session, and rate-and-state plate rates above the
// 1e-12 m/s velocity floor. The formulas and radius scaling are the same as on the larger worlds.
TectonicRegionParams smallWorldTectonicParams(double radiusM);

// A region stepped on one geological clock. Each fault keeps its own history; new earthquakes are queued in
// pendingEvents() with the fault's style and rheology for gameplay to drain.
class TectonicRegion {
 public:
  TectonicRegion(const PlanetaryInterior& interior, const D3& centerDirection,
                 const TectonicRegionParams& params = {});

  void step(double dt);
  const TectonicRegionParams& params() const { return params_; }
  double radiusM() const { return radius_; }
  double timeSeconds() const { return time_; }
  const SubductingSlab& slab() const { return slab_; }
  int faultCount() const { return 3; }
  const FaultSystem& fault(int index) const;
  const FaultSystem& fault(TectonicFeature feature) const { return fault(static_cast<int>(feature)); }
  // Surface directions of the region and of each fault's epicentre (gameplay uses them for distance and shake).
  D3 centerDirection() const { return center_; }
  D3 epicenterDirection(TectonicFeature feature) const;
  const std::vector<TectonicEvent>& pendingEvents() const { return pending_; }
  void clearPendingEvents() { pending_.clear(); }
  std::size_t totalEventCount() const { return totalEvents_; }
  int deepQuakeNodeCount() const;
  double deepestBrittleDepthM() const { return slab_.maxBrittleDepthM(); }

 private:
  void recordNewEvents(TectonicFeature feature, const FaultSystem& fault, std::size_t before);

  const PlanetaryInterior* interior_ = nullptr;
  TectonicRegionParams params_;
  D3 center_;
  double radius_ = 0.0;
  double time_ = 0.0;
  SubductingSlab slab_;
  FaultSystem thrust_;
  FaultSystem normal_;
  FaultSystem strikeSlip_;
  std::vector<TectonicEvent> pending_;
  std::size_t totalEvents_ = 0;
};

// ---------------------------------------------------------------------------------------------------------------
// 5. Planet-scale plates: rigid plates on the sphere, boundaries from their relative motion, faults, slabs.
// ---------------------------------------------------------------------------------------------------------------

enum class PlateBoundaryStyle : uint8_t { Convergent = 0, Divergent, Transform };

// One edge of the plate mosaic: a great-circle arc where two Voronoi plates meet, with the motion across it.
struct PlateBoundaryArc {
  int plateA = -1, plateB = -1;
  int subductingPlate = -1, overridingPlate = -1;  // convergent arcs only
  D3 start, end, mid, normal;  // unit directions; normal = normalize(cross(start, end))
  double lengthRad = 0, lengthM = 0;
  double convergenceMps = 0, divergenceMps = 0, lateralMps = 0, relativeSpeedMps = 0;
  PlateBoundaryStyle style = PlateBoundaryStyle::Transform;
  FaultStyle faultStyle = FaultStyle::StrikeSlip;
  FaultRheology rheology = FaultRheology::RateState;
  double plateVelocityMps = 0;  // relative plate motion that loads the fault (m/s)
  // +1: the overriding side lies on the positive normal (cross(start, end)) side of the arc; -1: the other side.
  double sideSign = 1;
  double amplitudeFrac = 0, widthFrac = 0;  // landform height and width as fractions of the radius
  // Fresh ground offset grown by large earthquakes on this fault (metres): a scarp (thrust/normal) or a pressure
  // ridge and furrow (transform), localised near scarpCentre along the arc with half-span scarpSpan (fractions of L).
  double scarpOffsetM = 0, scarpCentre = 0.5, scarpSpan = 0.15;
  double carriedLoad = 0.5;  // preload inherited by the next fault that stands on this boundary
  double epochMoment = 0;    // seismic moment released on this fault since the last plate epoch (N*m)
  int faultIndex = -1, slabIndex = -1;
};

struct PlateWorldParams {
  // The whole tectonic world comes from this seed and the radius. It never depends on where the player stands.
  uint64_t seed = 1;
  int plateCount = 0;              // 0: chosen from the seed (5 to 7)
  double initialStressFraction = 0.5;  // preload of seismogenic patches, fraction of critical shear
  int maxBoundaries = 16;          // most boundary arcs kept (longest first); each becomes one fault and one landform
  // Plate evolution: every evolutionIntervalSeconds of geological time the plate motions, cell seeds and fault
  // layout are updated from the fault activity of the last epoch. 0 keeps the mosaic fixed.
  double evolutionIntervalSeconds = 3.0e11;  // 100 real seconds at the survival clock
  double momentScaleJ = 2.0e15;              // moment that counts as a fully active boundary in one epoch
  double splitMomentJ = 4.0e15;              // a plate releasing more moment than this can split into two plates
  int maxPlates = 9;
  // Fresh scarps: earthquakes at or above this magnitude raise a ground offset by scarpSlipGain * mean slip.
  double scarpMinMagnitude = 3.5;
  double scarpSlipGain = 3.0;
  double scarpCapFraction = 0.012;           // most cumulative scarp offset as a fraction of the radius
};

// A complete tectonic world on the sphere: plate seeds and Euler rotation vectors, Voronoi plate boundaries, boundary
// motion (convergent / divergent / transform), a fault along each boundary fed by that relative motion, a subducting
// slab under each convergent boundary, and cross-fault stress transfer between earthquakes.
class VolcanoWorld;
struct VolcanoEruption;

class PlateTectonics {
 public:
  PlateTectonics(const PlanetaryInterior& interior, const PlateWorldParams& params = {});
  ~PlateTectonics();

  // Advances the geological clock by dt seconds: slabs sink, faults load and rupture, and each new earthquake
  // hands an elastic stress change to patches of the other faults. Events are queued in pendingEvents().
  // At each plate epoch the plate rotation vectors, cell seeds, fault layout and slabs evolve from the fault
  // activity of the last epoch: boundaries shift, faults are added or retired, and a very active plate can split.
  void step(double dt);

  double radiusM() const { return radius_; }
  double timeSeconds() const { return time_; }
  uint64_t seed() const { return params_.seed; }
  int plateCount() const { return static_cast<int>(plates_.size()); }
  int plateAt(const D3& dir) const;
  D3 plateVelocityMps(int plate, const D3& at) const;
  bool oceanic(int plate) const;
  const std::vector<PlateBoundaryArc>& boundaries() const { return arcs_; }

  int faultCount() const { return static_cast<int>(faults_.size()); }
  const FaultSystem& fault(int index) const { return faults_[static_cast<std::size_t>(index)]; }
  int slabCount() const { return static_cast<int>(slabs_.size()); }
  const SubductingSlab& slab(int index) const { return slabs_[static_cast<std::size_t>(index)]; }
  int slabBoundary(int slabIndex) const { return slabArc_[static_cast<std::size_t>(slabIndex)]; }

  const std::vector<TectonicEvent>& pendingEvents() const { return pending_; }
  void clearPendingEvents() { pending_.clear(); }
  std::size_t totalEventCount() const { return totalEvents_; }
  std::size_t stressTransfers() const { return transfers_; }
  // Plate evolution history: epochs rebuilt, boundary faults born and retired, plates split and merged.
  int epochs() const { return epoch_; }
  int faultsBorn() const { return born_; }
  int faultsRetired() const { return retired_; }
  int plateSplits() const { return splits_; }
  int plateMerges() const { return merges_; }
  D3 plateSeed(int plate) const { return plate >= 0 && plate < plateCount() ? plates_[static_cast<std::size_t>(plate)].seed : D3{}; }
  D3 plateOmega(int plate) const {
    if (plate < 0 || plate >= plateCount()) return D3{};
    const Plate& p = plates_[static_cast<std::size_t>(plate)];
    return D3{ p.eulerAxis.x * p.angularSpeed, p.eulerAxis.y * p.angularSpeed, p.eulerAxis.z * p.angularSpeed };
  }

  // Index and angular distance (radians) of the boundary fault (or slab) nearest to a surface direction; -1 if none.
  int nearestFault(const D3& dir, double* angleRad = nullptr) const;
  int nearestSlab(const D3& dir, double* angleRad = nullptr) const;
  // Volcanoes of this world (magma chambers, eruptions, cones); complete type in volcanoes.h.
  const VolcanoWorld& volcanoes() const { return *volcanoes_; }
  VolcanoWorld& volcanoes() { return *volcanoes_; }

 private:
  struct Plate {
    D3 seed, eulerAxis;
    double angularSpeed = 0;  // rad/s about eulerAxis
    bool oceanic = false;
    double age = 0;           // 0 young, 1 old: decides which plate subducts when both are alike
  };

  void buildPlates(uint64_t rngSeed);
  void buildBoundaries();
  void buildFaultsAndSlabs(const std::vector<PlateBoundaryArc>* old = nullptr);
  void transferEventStress(const TectonicEvent& e);
  void evolvePlates();

  const PlanetaryInterior* interior_ = nullptr;
  PlateWorldParams params_;
  double radius_ = 0.0;
  double time_ = 0.0;
  std::vector<Plate> plates_;
  std::vector<PlateBoundaryArc> arcs_;
  std::vector<FaultSystem> faults_;
  std::vector<SubductingSlab> slabs_;
  std::vector<int> slabArc_;
  std::vector<TectonicEvent> pending_;
  std::size_t totalEvents_ = 0;
  std::size_t transfers_ = 0;
  uint64_t rng_ = 1;          // evolution stream, continued from the world seed
  double nextEpoch_ = 0;      // geological time of the next plate epoch
  int epoch_ = 0, born_ = 0, retired_ = 0, splits_ = 0, merges_ = 0;
  std::unique_ptr<VolcanoWorld> volcanoes_;
};

}  // namespace sandbox
