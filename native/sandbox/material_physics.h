// Lattice and molecular physics for the sandbox: alpha-quartz SiO2 (sand grains), ice Ih / liquid water,
// FCC copper and BCC iron. Each substance starts as an explicit crystal cell. Geometry gives molar volume, density,
// coordination and bond lengths; reference cohesive/elastic data then give Debye temperature, sound speeds, elastic
// moduli, heat capacity, thermal expansion, melting/freezing plateaus, and for metals Bloch-Gruneisen resistivity.
// A ThermalBody integrates enthalpy, phase fractions and heat exchange; sandProperties mixes quartz grains, pore water
// and air. Nothing here reads the world, renderer, files or shaders.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "material.h"

namespace sandbox {

// Exact SI defining constants and common physical values. All public quantities are SI (metres, kilograms, kelvin, ...).
inline constexpr double AvogadroConstant = 6.02214076e23;
inline constexpr double BoltzmannConstant = 1.380649e-23;
inline constexpr double PlanckConstant = 6.62607015e-34;
inline constexpr double ReducedPlanckConstant = 1.054571817e-34;
inline constexpr double ElementaryCharge = 1.602176634e-19;
inline constexpr double ElectronMass = 9.1093837015e-31;
inline constexpr double GasConstant = AvogadroConstant * BoltzmannConstant;
inline constexpr double StefanBoltzmannConstant = 5.670374419e-8;
inline constexpr double StandardPressurePa = 101325.0;

inline constexpr double Angstrom = 1e-10;
inline constexpr double RoomTemperatureK = 293.15;

// Room-temperature resistivities used to calibrate the copper and iron Bloch-Grungeisen curves. The lattice model
// reproduces these exactly at RoomTemperatureK and predicts the temperature dependence from each Debye temperature.
inline constexpr double CopperRoomResistivityOhmMeters = 1.68e-8;
inline constexpr double IronRoomResistivityOhmMeters = 9.71e-8;

enum class Substance : uint8_t {
  Silica = 0,  // alpha-quartz SiO2, the mineral of sand grains
  Water,       // ice Ih below the melting point, liquid water above it
  Copper,      // FCC Cu
  Iron,        // BCC alpha-Fe
  Basalt,      // forsterite Mg2SiO4 rock proxy: solid basalt below the solidus, liquid lava above it
};
inline constexpr std::size_t SubstanceCount = 5;

enum class MatterPhase : uint8_t { Solid = 0, Liquid = 1, Gas = 2 };
enum class Element : uint8_t { Silicon = 0, Oxygen, Hydrogen, Copper, Iron, Magnesium };

struct AtomSite {
  Element element = Element::Silicon;
  double fx = 0, fy = 0, fz = 0;  // fractional coordinates in the crystal cell
};

// A periodic crystal cell. Each row of cellVectorsMeters is one lattice translation vector in metres, so a site with
// fractional coordinates f sits at f.x * a[0] + f.y * a[1] + f.z * a[2] relative to the cell origin.
struct CrystalLattice {
  Substance substance = Substance::Silica;
  const char* crystalName = "";
  double cellVectorsMeters[3][3] = {};
  std::vector<AtomSite> basis;
};

const CrystalLattice& crystalLattice(Substance substance);

const char* substanceName(Substance substance);
const char* substanceFormula(Substance substance);
const char* phaseName(MatterPhase phase);
const char* elementSymbol(Element element);
double elementMolarMassKgPerMol(Element element);  // kg/mol, e.g. Si = 0.028085 kg/mol

// Maps bulk terrain/inventory materials that correspond to the modelled substances: Sand -> Silica, Water -> Water,
// CopperOre -> Copper, IronOre -> Iron, and rock/lava materials Gravel, StoneShard and Lava -> Basalt. Other
// materials return false and leave out unchanged.
bool substanceForMaterial(Material material, Substance& out);

// Geometry measured directly on the explicit lattice: cell volume, mass, density, formula units per cell, bond counts
// and lengths. Covalent/metal bonds use a nearest-neighbour cutoff; hydrogen bonds are counted separately.
struct LatticeGeometry {
  double cellVolumeM3 = 0;
  double cellMassKg = 0;
  double molarMassKgPerMol = 0;  // per formula unit: SiO2, H2O, Cu or Fe
  double formulaUnitsPerCell = 0;
  double atomsPerCell = 0;
  double densityKgM3 = 0;            // cell mass / cell volume at the lattice temperature
  double atomsPerM3 = 0;
  double bondsPerCell = 0;           // covalent (SiO2), O-H (ice) or nearest-metal bonds per cell
  double meanCoordinationNumber = 0; // 2 * bondsPerCell / atomsPerCell
  double nearestBondLengthM = 0;
  double meanBondLengthM = 0;
  double hydrogenBondsPerCell = 0;   // O...O hydrogen bonds in ice, zero elsewhere
  double hydrogenBondLengthM = 0;    // mean O...O distance in ice
  double hydrogenBondsPerMolecule = 0;
};

LatticeGeometry latticeGeometry(Substance substance);

// Equilibrium bulk properties at 1 atm for a condensed phase (or ideal gas above the boiling point). Fields that do
// not apply to a phase are zero or, for electrical resistivity / viscosity of non-conductors / solids, infinity.
struct BulkProperties {
  Substance substance = Substance::Silica;
  MatterPhase phase = MatterPhase::Solid;
  double temperatureK = 0;
  double molarMassKgPerMol = 0;
  double densityKgM3 = 0;
  double molarVolumeM3PerMol = 0;
  double bulkModulusPa = 0;
  double shearModulusPa = 0;
  double youngsModulusPa = 0;
  double poissonRatio = 0;
  double soundSpeedMps = 0;                    // isotropic Debye-average speed (3 / (1/vl^3 + 2/vt^3))^(1/3)
  double debyeTemperatureK = 0;                // elastic Debye temperature from sound speeds and atom number density
  double calorimetricDebyeTemperatureK = 0;    // Debye temperature of the heat-capacity curve
  double gruneisenParameter = 0;
  double volumetricThermalExpansionPerK = 0;   // (1/V) dV/dT
  double heatCapacityJPerKgK = 0;
  double thermalConductivityWPerMK = 0;
  double viscosityPaS = 0;                     // infinity for solids
  double surfaceTensionNPerM = 0;              // 0 for solids
  double electricalResistivityOhmM = 0;        // infinity for silica and water
  double electricalTempCoeffPerK = 0;          // d ln(rho) / dT at temperatureK for metals
  double freeElectronDensityPerM3 = 0;         // metals only
  double fermiEnergyEv = 0;                    // free-electron Fermi energy from the lattice electron density
  double electronMeanFreePathM = 0;            // Drude mean free path inferred from the resistivity
  double thermalDiffusivityM2PerS = 0;
  double meltingPointK = 0;
  double boilingPointK = 0;
  double latentHeatFusionJPerKg = 0;
  double latentHeatVaporizationJPerKg = 0;
  bool metallic = false;
};

// Computes equilibrium properties at temperatureK. Valid for finite T in (0, ThermalBody::MaxTemperatureK].
BulkProperties bulkProperties(Substance substance, double temperatureK);

// Temperature-dependent electrical resistivity. Returns infinity for silica/water, at and above the boiling point,
// and for non-finite or non-positive temperatures. At RoomTemperatureK copper and iron give the constants above.
double electricalResistivityOhmMeters(Substance substance, double temperatureK);

// Granular sand made of alpha-quartz grains with air/water-filled pore space. waterSaturation is the pore volume
// fraction holding water (0 = dry, 1 = saturated). The quartz grain density comes from the SiO2 lattice; pore water
// density, viscosity and surface tension come from the water model. Pore geometry is random loose packing (40% void).
struct SandProperties {
  double temperatureK = 0;
  double waterSaturation = 0;
  double porosity = 0;                    // void volume / bulk volume
  double solidFraction = 0;               // quartz volume / bulk volume
  double grainDensityKgM3 = 0;            // alpha-quartz from the crystal cell
  double waterDensityKgM3 = 0;            // pore water at temperatureK
  double bulkDensityKgM3 = 0;             // quartz + pore water mass per bulk volume
  double waterMassPerM3 = 0;              // kg of water per bulk volume
  double heatCapacityJPerKgK = 0;         // mass-weighted mixture (only wetted mass carries heat capacity)
  double thermalConductivityWPerMK = 0;   // grain-contact network plus parallel pore fluid
  double angleOfReposeDeg = 0;            // atan(mu_dry(1-lub*s) + capillary * 4s(1-s))
  double cohesionPa = 0;                  // capillary bridge stress, zero when dry, saturated or frozen
  double frictionCoefficient = 0;         // tan(angleOfReposeDeg)
};

SandProperties sandProperties(double temperatureK, double waterSaturation = 0.0);

// The flow-facing sand model used by the world sand simulation. It is derived from sandProperties at
// temperatureK:
// dry, saturated and capillary friction coefficients, dry and saturated bulk density, and the pore-water
// wetting/drying rates used by the height-field wetness update. The world shader receives these numbers in
// Globals::sandA and Globals::sandB and evaluates the same curves as sandFrictionCoefficient and
// sandBulkDensityKgM3, so the simulation has one source of truth.
struct SandFlowParameters {
  double dryFrictionCoefficient = 0.0;          // tan(angle of repose) when dry
  double saturatedFrictionCoefficient = 0.0;    // tan(angle of repose) when fully saturated
  double capillaryFrictionCoefficient = 0.0;    // peak of the capillary term multiplying 4 s (1 - s)
  double capillaryCohesionPa = 0.0;             // peak capillary bridge stress (Pa) at s = 0.5
  double dryBulkDensityKgM3 = 0.0;
  double saturatedBulkDensityKgM3 = 0.0;
  double porosity = 0.0;
  double wettingRatePerS = 0.0;                 // capillary soak rate at the top of a 5 cm sand layer
  double dryingRatePerS = 0.0;                  // gravity-drainage drying rate of that layer
  double soakedDryingRatePerS = 0.0;            // faster drainage while the sand is nearly saturated
};

SandFlowParameters sandFlowParameters(double temperatureK);
double sandFrictionCoefficient(const SandFlowParameters& params, double waterSaturation);
double sandBulkDensityKgM3(const SandFlowParameters& params, double waterSaturation);

// The flow-facing water model used by the world water simulation. It is derived from the ice lattice and the
// liquid-water model at temperatureK: density near its 4 C maximum, viscosity, surface tension, ice volume
// expansion, the melting and boiling points, latent heats, and game-scaled freezing/melting rates. The world
// shaders receive these numbers in Globals::waterA..waterD.
struct WaterFlowParameters {
  double temperatureK = 0;
  MatterPhase phase = MatterPhase::Liquid;
  double densityKgM3 = 0;                         // liquid density at temperatureK (or at the melting point if frozen)
  double viscosityPaS = 0;                        // dynamic viscosity of liquid water
  double referenceViscosityPaS = 0;               // at RoomTemperatureK, for relative flow damping
  double densityMaxTemperatureK = 0;              // about 4 C (277.13 K)
  double densityMaxKgM3 = 0;
  double densityCurvaturePerK2 = 0;               // rho(T) = rhoMax * (1 - curvature * (T - Tmax)^2)
  double iceDensityKgM3 = 0;                      // ice Ih from the open lattice
  double iceExpansionRatio = 1.0;                 // liquid density at the melting point / ice density
  double meltingPointK = 0;
  double boilingPointK = 0;
  double latentHeatFusionJPerKg = 0;
  double latentHeatVaporizationJPerKg = 0;
  double heatCapacityJPerKgK = 0;
  double thermalConductivityWPerMK = 0;
  double surfaceTensionNPerM = 0;
  double freezeRatePerS = 0;                      // positive below the melting point, zero otherwise
  double meltRatePerS = 0;                        // positive above the melting point, zero otherwise
};

WaterFlowParameters waterFlowParameters(double temperatureK);
// Compact density curve centered on the 4 C maximum, as evaluated by the shaders.
double waterCurveDensityKgM3(const WaterFlowParameters& params, double temperatureK);

// The flow-facing lava model, mirroring WaterFlowParameters for the hot, viscous basaltic melt. The world shaders
// receive these numbers in Globals::lavaA..lavaD and use the viscosity ratio to slow the crust drift.
struct LavaFlowParameters {
  double temperatureK = 0;
  MatterPhase phase = MatterPhase::Liquid;
  double densityKgM3 = 0;                         // liquid density at temperatureK (or at the solidus if frozen)
  double viscosityPaS = 0;                        // temperature-dependent dynamic viscosity
  double referenceViscosityPaS = 0;               // at referenceTemperatureK, for relative flow damping
  double referenceTemperatureK = 0;
  double surfaceTensionNPerM = 0;
  double meltingPointK = 0;
  double boilingPointK = 0;
  double solidDensityKgM3 = 0;                    // basalt at the melting point
  double solidExpansionRatio = 1.0;               // liquid density at melt / solid density
  double latentHeatFusionJPerKg = 0;
  double latentHeatVaporizationJPerKg = 0;
  double heatCapacityJPerKgK = 0;
  double thermalConductivityWPerMK = 0;
  double freezeRatePerS = 0;                      // positive below the melting point, zero otherwise
  double meltRatePerS = 0;                        // positive above the melting point, zero otherwise
};

LavaFlowParameters lavaFlowParameters(double temperatureK);

// What lava does when it touches organic matter. Grass catches sooner than wood; moisture delays both.
enum class OrganicFuel : uint8_t { None = 0, Grass = 1, Wood = 2 };

struct OrganicIgnition {
  bool ignites = false;
  double ignitionTimeS = 0;      // time to catch at this contact temperature
  double charRatePerS = 0;       // fraction of the dry mass burnt per second after catching
  double heatFluxWPerM2 = 0;     // radiant heat the lava throws at the fuel
};

OrganicIgnition lavaOrganicContact(double lavaTemperatureK, OrganicFuel fuel, double moisture = 0.0);

// Energy-conserving contact between a mass of molten basalt and liquid water or ice. Heat leaves the lava until
// both reach the same temperature; any water that reaches the boiling plateau becomes steam, and lava that crosses
// its solidus freezes into basalt crust.
struct LavaWaterContact {
  bool contact = false;
  double steamMassKg = 0;
  double quenchedFraction = 0;       // 0 liquid lava .. 1 fully solid basalt
  double finalLavaTemperatureK = 0;
  double finalWaterTemperatureK = 0;
  bool lavaSolidified = false;
};

LavaWaterContact lavaWaterContact(double lavaMassKg, double lavaTemperatureK, double waterMassKg,
                                  double waterTemperatureK);

// An enthalpy-based lump of one substance. addHeat and step move through solid, melting plateau, liquid, boiling
// plateau and gas while conserving energy; temperature is pinned at the transition point while a phase fraction
// changes. Energy is clamped to [0, MaxTemperatureK] and invalid inputs leave the body unchanged.
class ThermalBody {
 public:
  static constexpr double MaxTemperatureK = 10000.0;

  ThermalBody() = default;
  // A body with massKg > 0 at temperatureK; setTemperature performs the same validation.
  ThermalBody(Substance substance, double massKg, double temperatureK = RoomTemperatureK);

  bool valid() const { return valid_; }
  Substance substance() const { return substance_; }
  double massKg() const { return massKg_; }
  double temperatureK() const { return temperatureK_; }
  double enthalpyJ() const { return enthalpyJ_; }
  MatterPhase phase() const { return phase_; }
  // At temperatureK == meltingPointK: 0 for pure solid, 1 for pure liquid, between while melting/freezing. Else 0/1.
  double meltedFraction() const { return meltedFraction_; }
  // At temperatureK == boilingPointK: 0 for pure liquid, 1 for pure gas, between while boiling/condensing. Else 0/1.
  double vaporizedFraction() const { return vaporizedFraction_; }
  // Instantaneous single-phase heat capacity at the current temperature and phase (latent plateaus excluded).
  double heatCapacityJPerK() const;

  // Adds joules (positive heats, negative cools). Returns false for an invalid body or non-finite joules.
  bool addHeat(double joules);
  // Resets the body to a single-phase state at temperatureK (no partial melting/vaporization). At the exact melting
  // point this yields pure solid; at the exact boiling point it yields pure gas.
  bool setTemperature(double temperatureK);
  // Advances lumped heat exchange for dtSeconds with heat transfer coefficient conductanceWPerK to an ambient
  // temperature plus a constant net heat input in watts (for example Joule heating). Internally substeps so that
  // temperature changes and phase fractions stay small. Returns false if any argument is invalid, leaving the body
  // unchanged. dtSeconds == 0 is a valid no-op.
  bool step(double ambientK, double dtSeconds, double conductanceWPerK, double netHeatWatts = 0.0);

 private:
  void updateFromEnthalpy();

  bool valid_ = false;
  Substance substance_ = Substance::Silica;
  double massKg_ = 0.0;
  double enthalpyJ_ = 0.0;
  double temperatureK_ = 0.0;
  double meltedFraction_ = 0.0;
  double vaporizedFraction_ = 0.0;
  MatterPhase phase_ = MatterPhase::Solid;
};

}  // namespace sandbox
