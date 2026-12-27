#include "material_physics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace sandbox {
namespace {

constexpr double Pi = 3.14159265358979323846;
constexpr double Infinity = std::numeric_limits<double>::infinity();

// ---- small 3D vector helpers used for lattice geometry ----------------------------------------------------------

struct Vec3 {
  double x = 0, y = 0, z = 0;
};

Vec3 operator+(const Vec3& a, const Vec3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec3 operator-(const Vec3& a, const Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
Vec3 operator*(const Vec3& a, double s) { return { a.x * s, a.y * s, a.z * s }; }
double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double norm(const Vec3& a) { return std::sqrt(dot(a, a)); }

Vec3 cellVector(const CrystalLattice& lattice, int axis) {
  return { lattice.cellVectorsMeters[axis][0], lattice.cellVectorsMeters[axis][1],
           lattice.cellVectorsMeters[axis][2] };
}

Vec3 sitePosition(const CrystalLattice& lattice, std::size_t index) {
  const AtomSite& s = lattice.basis[index];
  return cellVector(lattice, 0) * s.fx + cellVector(lattice, 1) * s.fy + cellVector(lattice, 2) * s.fz;
}

double cellVolume(const CrystalLattice& lattice) {
  const Vec3 a = cellVector(lattice, 0), b = cellVector(lattice, 1), c = cellVector(lattice, 2);
  const Vec3 cross{ b.y * c.z - b.z * c.y, b.z * c.x - b.x * c.z, b.x * c.y - b.y * c.x };
  return std::fabs(dot(a, cross));
}

bool validSubstance(Substance s) { return static_cast<unsigned>(s) < SubstanceCount; }

// ---- explicit lattices ------------------------------------------------------------------------------------------

CrystalLattice makeSilicaLattice() {
  const double a = 4.9134 * Angstrom;
  const double c = 5.4052 * Angstrom;
  const double half = 0.5 * a;
  const double height = a * 0.86602540378443864676;  // a * sqrt(3) / 2
  CrystalLattice l;
  l.substance = Substance::Silica;
  l.crystalName = "alpha-quartz";
  // Hexagonal cell: a1 = (a, 0, 0), a2 = (-a/2, a*sqrt(3)/2, 0), a3 = (0, 0, c).
  l.cellVectorsMeters[0][0] = a;
  l.cellVectorsMeters[1][0] = -half;
  l.cellVectorsMeters[1][1] = height;
  l.cellVectorsMeters[2][2] = c;
  // Same fractional coordinates as quartzView() in beach/shaders/dive.frag: three Si and six O per cell.
  l.basis = {
    { Element::Silicon, 0.0606, 0.5303, 1.0 / 3.0 },
    { Element::Silicon, 0.5303, 0.4697, 2.0 / 3.0 },
    { Element::Silicon, 0.0, 0.0, 0.0 },
    { Element::Oxygen, 0.6769, 0.7331, 0.880900 },
    { Element::Oxygen, 0.9438, 0.2669, 0.119100 },
    { Element::Oxygen, 0.1168, 0.8534, 0.214233 },
    { Element::Oxygen, 0.3837, 0.5865, 0.452433 },
    { Element::Oxygen, 0.7972, 0.4135, 0.547567 },
    { Element::Oxygen, 0.2634, 0.1466, 0.785767 },
  };
  return l;
}

CrystalLattice makeIceLattice() {
  const double a = 4.5181 * Angstrom;
  const double c = 7.356 * Angstrom;
  const double half = 0.5 * a;
  const double height = a * 0.86602540378443864676;
  CrystalLattice l;
  l.substance = Substance::Water;
  l.crystalName = "ice Ih";
  l.cellVectorsMeters[0][0] = a;
  l.cellVectorsMeters[1][0] = -half;
  l.cellVectorsMeters[1][1] = height;
  l.cellVectorsMeters[2][2] = c;
  // Wurtzite-like oxygen sublattice, four molecules per hexagonal cell. Each O has two covalent H at 0.975 A along
  // two of its four tetrahedral O-O directions; every O...O bond carries exactly one proton (ice rules, 2 donated and
  // 2 accepted per molecule). The H list is grouped in pairs belonging to O0, O1, O2, O3.
  l.basis = {
    { Element::Oxygen, 1.0 / 3.0, 2.0 / 3.0, 0.0 },
    { Element::Oxygen, 2.0 / 3.0, 1.0 / 3.0, 0.5 },
    { Element::Oxygen, 1.0 / 3.0, 2.0 / 3.0, 0.375 },
    { Element::Oxygen, 2.0 / 3.0, 1.0 / 3.0, 0.875 },
    { Element::Hydrogen, 0.333333333333, 0.666666666667, 0.132544861 },
    { Element::Hydrogen, 0.098323639000, 0.549161820000, 0.955935682 },
    { Element::Hydrogen, 0.549161820000, 0.098323639000, 0.455935682 },
    { Element::Hydrogen, 0.666666666667, 0.333333333333, 0.632544861 },
    { Element::Hydrogen, 0.450838180000, 0.549161820000, 0.419064318 },
    { Element::Hydrogen, 0.098323639000, 0.549161820000, 0.419064318 },
    { Element::Hydrogen, 0.549161820000, 0.098323639000, 0.919064318 },
    { Element::Hydrogen, 0.549161820000, 0.450838180000, 0.919064318 },
  };
  return l;
}

CrystalLattice makeCopperLattice() {
  const double a = 3.6149 * Angstrom;
  CrystalLattice l;
  l.substance = Substance::Copper;
  l.crystalName = "FCC copper";
  l.cellVectorsMeters[0][0] = a;
  l.cellVectorsMeters[1][1] = a;
  l.cellVectorsMeters[2][2] = a;
  l.basis = {
    { Element::Copper, 0.0, 0.0, 0.0 },
    { Element::Copper, 0.0, 0.5, 0.5 },
    { Element::Copper, 0.5, 0.0, 0.5 },
    { Element::Copper, 0.5, 0.5, 0.0 },
  };
  return l;
}

CrystalLattice makeIronLattice() {
  const double a = 2.8665 * Angstrom;
  CrystalLattice l;
  l.substance = Substance::Iron;
  l.crystalName = "BCC alpha-iron";
  l.cellVectorsMeters[0][0] = a;
  l.cellVectorsMeters[1][1] = a;
  l.cellVectorsMeters[2][2] = a;
  l.basis = {
    { Element::Iron, 0.0, 0.0, 0.0 },
    { Element::Iron, 0.5, 0.5, 0.5 },
  };
  return l;
}

// An idealised cubic forsterite Mg2SiO4 cell: two isolated SiO4 tetrahedra, four Mg and eight O.
// It gives basalt and lava a real atomic density, molar mass, Si-O bond length and elastic/thermal scale.
CrystalLattice makeBasaltLattice() {
  const double a = 5.35 * Angstrom;
  const double d = 1.60 * Angstrom / (a * 1.7320508075688772);
  CrystalLattice l;
  l.substance = Substance::Basalt;
  l.crystalName = "forsterite Mg2SiO4 (idealised)";
  l.cellVectorsMeters[0][0] = a;
  l.cellVectorsMeters[1][1] = a;
  l.cellVectorsMeters[2][2] = a;
  l.basis = {
    { Element::Magnesium, 0.25, 0.25, 0.75 },
    { Element::Magnesium, 0.75, 0.75, 0.25 },
    { Element::Magnesium, 0.25, 0.75, 0.25 },
    { Element::Magnesium, 0.75, 0.25, 0.75 },
    { Element::Silicon, 0.0, 0.0, 0.0 },
    { Element::Silicon, 0.5, 0.5, 0.5 },
    { Element::Oxygen, d, d, d },
    { Element::Oxygen, 1.0 - d, 1.0 - d, d },
    { Element::Oxygen, 1.0 - d, d, 1.0 - d },
    { Element::Oxygen, d, 1.0 - d, 1.0 - d },
    { Element::Oxygen, 0.5 + d, 0.5 + d, 0.5 + d },
    { Element::Oxygen, 0.5 - d, 0.5 - d, 0.5 + d },
    { Element::Oxygen, 0.5 - d, 0.5 + d, 0.5 - d },
    { Element::Oxygen, 0.5 + d, 0.5 - d, 0.5 - d },
  };
  return l;
}

// ---- bond counting ----------------------------------------------------------------------------------------------

struct BondAccumulator {
  double count = 0;
  double lengthSum = 0;
  double minLength = Infinity;
  double meanLength() const { return count > 0 ? lengthSum / count : 0.0; }
};

bool silicaPair(Element a, Element b) {
  return (a == Element::Silicon && b == Element::Oxygen) || (a == Element::Oxygen && b == Element::Silicon);
}
bool iceHydroxylPair(Element a, Element b) {
  return (a == Element::Hydrogen && b == Element::Oxygen) || (a == Element::Oxygen && b == Element::Hydrogen);
}
bool iceOxygenPair(Element a, Element b) { return a == Element::Oxygen && b == Element::Oxygen; }
bool metalPair(Element, Element) { return true; }

template <typename Accept>
BondAccumulator countBonds(const CrystalLattice& lattice, double cutoffMeters, Accept accept) {
  BondAccumulator out;
  const std::size_t n = lattice.basis.size();
  for (std::size_t i = 0; i < n; i++) {
    const Vec3 pi = sitePosition(lattice, i);
    for (std::size_t j = 0; j < n; j++) {
      if (!accept(lattice.basis[i].element, lattice.basis[j].element)) continue;
      for (int tx = -2; tx <= 2; tx++) {
        for (int ty = -2; ty <= 2; ty++) {
          for (int tz = -2; tz <= 2; tz++) {
            if (i > j) continue;
            if (i == j) {
              const bool positiveShift = tx > 0 || (tx == 0 && (ty > 0 || (ty == 0 && tz > 0)));
              if (!positiveShift) continue;
            }
            const Vec3 image = sitePosition(lattice, j) + cellVector(lattice, 0) * static_cast<double>(tx) +
                               cellVector(lattice, 1) * static_cast<double>(ty) +
                               cellVector(lattice, 2) * static_cast<double>(tz);
            const double distance = norm(image - pi);
            if (!(distance > 1e-12) || distance > cutoffMeters) continue;
            out.count += 1.0;
            out.lengthSum += distance;
            out.minLength = std::min(out.minLength, distance);
          }
        }
      }
    }
  }
  return out;
}

double cellMolarMassKgMol(const CrystalLattice& lattice) {
  double sum = 0.0;
  for (const AtomSite& s : lattice.basis) sum += elementMolarMassKgPerMol(s.element);
  return sum;
}

// ---- numerical helpers -------------------------------------------------------------------------------------------

template <typename F>
double simpsonIntegral(F&& f, double a, double b, int intervals) {
  if (!(b > a)) return 0.0;
  if (intervals % 2 != 0) intervals++;
  const double h = (b - a) / static_cast<double>(intervals);
  double sum = f(a) + f(b);
  for (int i = 1; i < intervals; i++) {
    const double t = a + static_cast<double>(i) * h;
    sum += (i % 2 == 1 ? 4.0 : 2.0) * f(t);
  }
  return sum * h / 3.0;
}

// Integrand of the Debye Cv integral: x^4 e^x / (e^x - 1)^2 = x^4 e^-x / (1 - e^-x)^2.
double debyeCvIntegrand(double x) {
  if (x <= 1e-9) return 0.0;  // behaves as x^2 near zero
  const double e = std::exp(-x);
  const double d = 1.0 - e;
  return x * x * x * x * e / (d * d);
}

// Integrand of the Debye energy integral: x^3 / (e^x - 1) = x^3 e^-x / (1 - e^-x).
double debyeEnergyIntegrand(double x) {
  if (x <= 1e-9) return 0.0;  // behaves as x^2 near zero
  const double e = std::exp(-x);
  return x * x * x * e / (1.0 - e);
}

// Integrand of the Bloch-Grungeisen J5 integral: x^5 e^x / (e^x - 1)^2.
double blochIntegrand(double x) {
  if (x <= 1e-9) return 0.0;  // behaves as x^3 near zero
  const double e = std::exp(-x);
  const double d = 1.0 - e;
  return x * x * x * x * x * e / (d * d);
}

constexpr double DebyeCvIntegralInf = 25.975757609067316;  // 4*pi^4/15
constexpr double DebyeEnergyIntegralInf = 6.493939402266829;  // pi^4/15
constexpr double BlochJ5Inf = 124.4313306172044;  // 120*zeta(5)

// Cv of one mole of harmonic atoms in the Debye model, J/(mol K).
double debyeCvMolarAtoms(double temperatureK, double thetaK) {
  if (!(temperatureK > 0.0) || !(thetaK > 0.0)) return 0.0;
  const double x = thetaK / temperatureK;
  const double integral = x > 60.0 ? DebyeCvIntegralInf : simpsonIntegral(debyeCvIntegrand, 0.0, x, 96);
  return 9.0 * GasConstant * std::pow(temperatureK / thetaK, 3.0) * integral;
}

// Vibrational internal energy of one mole of harmonic atoms relative to 0 K, J/mol. Its derivative in T is Cv.
double debyeEnergyMolarAtoms(double temperatureK, double thetaK) {
  if (!(temperatureK > 0.0) || !(thetaK > 0.0)) return 0.0;
  const double x = thetaK / temperatureK;
  const double integral = x > 60.0 ? DebyeEnergyIntegralInf : simpsonIntegral(debyeEnergyIntegrand, 0.0, x, 96);
  return 9.0 * GasConstant * temperatureK * std::pow(temperatureK / thetaK, 3.0) * integral;
}

// Dimensionless Bloch-Grungeisen function f(x) = (1/x)^5 * integral_0^x t^5 e^t/(e^t-1)^2 dt, x = theta/T.
double blochGruneisenFunction(double x) {
  if (!(x > 0.0) || !std::isfinite(x)) return 0.0;
  if (x <= 1e-3) return 1.0 / (4.0 * x);  // high-temperature linear limit
  const double integral = x > 60.0 ? BlochJ5Inf : simpsonIntegral(blochIntegrand, 0.0, x, 96);
  return integral / std::pow(x, 5.0);
}

// ---- calibrated physical parameters ------------------------------------------------------------------------------

// Reference data are measured inputs (lattice constants in crystalLattice(), elastic moduli, cohesive/thermal
// reference points). Everything else in BulkProperties is computed from them.
struct SpeciesModel {
  const char* name;
  const char* formula;
  const char* crystalName;
  double latticeTemperatureK;
  double bulkModulusPa;
  double shearModulusPa;
  double gruneisen;
  double cpSolidRefJPerKgK;
  double calorimetricDebyeK;              // 0 => use the elastic Debye temperature derived from the lattice
  double alphaVOverridePerK;              // 0 => Gruneisen relation; ice uses a measured constant
  double solidConductivityRefWPerMK;      // 0 for metals (Wiedemann-Franz is used)
  bool solidConductivityCpScaling;        // multiply k by cp(T)/cpRef for phonon Umklapp scaling
  bool metallic;
  double roomResistivityOhmM;             // measured at RoomTemperatureK for metals
  double valenceElectronsPerAtom;         // free-electron count used for Fermi energy
  double meltingPointK;
  double boilingPointK;
  double latentHeatFusionJPerKg;
  double latentHeatVaporizationJPerKg;
  double liquidCpJPerKgK;                 // constant liquid Cp for non-water substances
  double gasCpJPerKgK;
  double fusionVolumeExpansion;           // (V_liquid - V_solid)/V_solid at the melting point
  double liquidAlphaVPerK;
  double liquidThermalConductivityRefWPerMK;
  double liquidViscosityPaS;
  double liquidSurfaceTensionNPerM;
  double liquidResistivityRatio;          // liquid electrical resistivity / solid at Tm
  double gasThermalConductivityWPerMK;
  double gasViscosityPaS;
  double densityReferenceK;               // lattice-constant measurement temperature; 0 means latticeTemperatureK
};

const SpeciesModel& speciesModel(Substance s) {
  static const SpeciesModel silica{
    "silica", "SiO2", "alpha-quartz", 293.15, 37.5e9, 44.0e9, 0.63, 740.0, 470.0, 0.0,
    7.0, true, false, 0.0, 0.0, 1986.0, 3220.0, 150000.0, 8.3e6, 1350.0, 900.0, 0.10, 1.0e-4, 2.0, 1.0e6, 0.30, 0.0,
    0.08, 2.0e-5, 0.0,
  };
  static const SpeciesModel water{
    "water", "H2O", "ice Ih", 273.15, 8.8e9, 3.5e9, 1.2, 2090.0, 225.0, 1.6e-4,
    2.2, false, false, 0.0, 0.0, 273.15, 373.15, 333550.0, 2256400.0, 4180.0, 2000.0, -0.08, 2.0e-4, 2.2, 1.0e-3,
    0.0728, 0.0, 0.0248, 1.2e-5, 250.0,
  };
  static const SpeciesModel copper{
    "copper", "Cu", "FCC copper", 293.15, 140.0e9, 48.0e9, 2.0, 385.0, 0.0, 0.0,
    0.0, false, true, CopperRoomResistivityOhmMeters, 1.0, 1357.77, 2835.0, 205000.0, 4.73e6, 494.0, 327.3, 0.055,
    1.0e-4, 170.0, 4.5e-3, 1.30, 2.4, 0.040, 1.3e-5, 0.0,
  };
  static const SpeciesModel iron{
    "iron", "Fe", "BCC alpha-iron", 293.15, 170.0e9, 82.0e9, 1.7, 449.0, 0.0, 0.0,
    0.0, false, true, IronRoomResistivityOhmMeters, 2.0, 1811.0, 3134.0, 247000.0, 6.09e6, 820.0, 372.4, 0.065,
    1.0e-4, 40.0, 5.5e-3, 1.90, 2.0, 0.040, 1.8e-5, 0.0,
  };
  static const SpeciesModel basalt{
    "basalt", "Mg2SiO4", "forsterite Mg2SiO4 (idealised)", 293.15, 50.0e9, 28.0e9, 1.2, 900.0, 450.0, 0.0,
    2.0, true, false, 0.0, 0.0, 1373.15, 3000.0, 400000.0, 6.0e6, 1200.0, 1200.0, 0.08, 5.0e-5, 1.6, 250.0,
    0.36, 0.0, 0.10, 3.0e-5, 0.0,
  };
  switch (s) {
    case Substance::Silica: return silica;
    case Substance::Water: return water;
    case Substance::Copper: return copper;
    case Substance::Iron: return iron;
    case Substance::Basalt: return basalt;
  }
  return silica;
}

double elasticDebyeTemperatureK(const SpeciesModel& m, const LatticeGeometry& g) {
  const double rho = g.densityKgM3;
  if (!(rho > 0.0)) return 0.0;
  const double vl = std::sqrt((m.bulkModulusPa + 4.0 * m.shearModulusPa / 3.0) / rho);
  const double vt = std::sqrt(m.shearModulusPa / rho);
  const double vAvgInv = (1.0 / (vl * vl * vl) + 2.0 / (vt * vt * vt)) / 3.0;
  const double vAvg = std::pow(vAvgInv, -1.0 / 3.0);
  return (ReducedPlanckConstant / BoltzmannConstant) * vAvg * std::cbrt(6.0 * Pi * Pi * g.atomsPerM3);
}

double calorimetricDebyeK(const SpeciesModel& m, const LatticeGeometry& g) {
  return m.calorimetricDebyeK > 0.0 ? m.calorimetricDebyeK : elasticDebyeTemperatureK(m, g);
}

// Solid Cp (J/kgK) from the normalized Debye Cv shape. It equals cpSolidRef at latticeTemperatureK and tends to
// the Dulong-Petit curve scaled to that reference at high temperature.
double solidCpAt(Substance s, double temperatureK) {
  if (!(temperatureK > 0.0)) return 0.0;
  const SpeciesModel& m = speciesModel(s);
  const LatticeGeometry& g = latticeGeometry(s);
  const double theta = calorimetricDebyeK(m, g);
  const double cvRef = debyeCvMolarAtoms(m.latticeTemperatureK, theta);
  if (!(cvRef > 0.0)) return m.cpSolidRefJPerKgK;
  return m.cpSolidRefJPerKgK * debyeCvMolarAtoms(temperatureK, theta) / cvRef;
}

// Solid enthalpy (J/kg) relative to 0 K, from integrating the normalized Debye Cv.
double solidEnthalpyPerKg(Substance s, double temperatureK) {
  if (!(temperatureK > 0.0)) return 0.0;
  const SpeciesModel& m = speciesModel(s);
  const LatticeGeometry& g = latticeGeometry(s);
  const double theta = calorimetricDebyeK(m, g);
  const double cvRef = debyeCvMolarAtoms(m.latticeTemperatureK, theta);
  if (!(cvRef > 0.0)) return m.cpSolidRefJPerKgK * temperatureK;
  return m.cpSolidRefJPerKgK * debyeEnergyMolarAtoms(temperatureK, theta) / cvRef;
}

// Volumetric thermal expansion (1/K) of the solid. Gruneisen relation alpha_V = gamma * C_V / (K * V_m).
double alphaVSolid(Substance s, double temperatureK) {
  const SpeciesModel& m = speciesModel(s);
  if (m.alphaVOverridePerK > 0.0) return m.alphaVOverridePerK;
  if (!(temperatureK > 0.0) || !(m.bulkModulusPa > 0.0)) return 0.0;
  const LatticeGeometry& g = latticeGeometry(s);
  // C_V per volume = cp * rhoRef (using Cp ~ Cv; the difference is small for these solids).
  return m.gruneisen * solidCpAt(s, temperatureK) * g.densityKgM3 / m.bulkModulusPa;
}

// V(T) / V(T_lattice) from integrating alpha_V over temperature.
double solidVolumeRatio(Substance s, double temperatureK) {
  const SpeciesModel& m = speciesModel(s);
  const double tRef = m.densityReferenceK > 0.0 ? m.densityReferenceK : m.latticeTemperatureK;
  if (temperatureK == tRef) return 1.0;
  const double lo = std::min(tRef, temperatureK);
  const double hi = std::max(tRef, temperatureK);
  const double magnitude = simpsonIntegral([s](double t) { return alphaVSolid(s, t); }, lo, hi, 24);
  const double logRatio = temperatureK >= tRef ? magnitude : -magnitude;
  return std::exp(logRatio);
}

double solidDensityAt(Substance s, double temperatureK) {
  const LatticeGeometry& g = latticeGeometry(s);
  return g.densityKgM3 / solidVolumeRatio(s, temperatureK);
}

// ---- water liquid structure -------------------------------------------------------------------------------------

// A two-state hydrogen-bond network model of liquid water. The open, ice-like tetrahedral fraction f(T) shrinks with
// heating and its molecular volume is the ice lattice molecular volume. The denser component expands normally. This
// reproduces the density maximum near 4 C, the expansion on freezing and the decrease toward boiling.
constexpr double WaterDenseVolumeAt4C = 0.0009783586228267332;   // m3/kg (dense component at about 4 C)
constexpr double WaterDenseBeta0PerK = 0.000608200888233966;    // 1/K
constexpr double WaterDenseBeta1PerK2 = -4.562720746855116e-07; // 1/K^2
constexpr double WaterDenseBeta2PerK3 = 6.20110965505451e-08;   // 1/K^3
constexpr double WaterTetrahedralFractionAt4C = 0.200;
constexpr double WaterTetrahedralDecayK = 45.51487001928972;
constexpr double WaterDensityReferenceK = 277.13;
constexpr double WaterReferenceSurfaceTensionNPerM = 0.0728;
constexpr double WaterReferenceTemperatureK = 293.15;
constexpr double WaterCriticalTemperatureK = 647.096;
constexpr double WaterReferenceViscosityPaS = 1.002e-3;

double waterTetrahedralFraction(double temperatureK) {
  const double dt = temperatureK - WaterDensityReferenceK;
  return WaterTetrahedralFractionAt4C * std::exp(-dt / WaterTetrahedralDecayK);
}

double waterLiquidDensity(double temperatureK) {
  const LatticeGeometry& ice = latticeGeometry(Substance::Water);
  const double dt = temperatureK - WaterDensityReferenceK;
  const double vDense =
      WaterDenseVolumeAt4C * (1.0 + WaterDenseBeta0PerK * dt + 0.5 * WaterDenseBeta1PerK2 * dt * dt +
                              (1.0 / 6.0) * WaterDenseBeta2PerK3 * dt * dt * dt);
  const double f = waterTetrahedralFraction(temperatureK);
  const double vIce = 1.0 / ice.densityKgM3;
  const double v = (1.0 - f) * vDense + f * vIce;
  return 1.0 / v;
}

double waterLiquidAlphaVPerK(double temperatureK) {
  const double h = 0.005;
  const double rho = waterLiquidDensity(temperatureK);
  const double dRho = (waterLiquidDensity(temperatureK + h) - waterLiquidDensity(temperatureK - h)) / (2.0 * h);
  return -dRho / rho;
}

// Hydrogen-bond enthalpy per mole from the measured latent heat and the change in tetrahedral fraction on freezing:
// L_f = E_H * (1 - f(Tm)) => E_H = L_f * M / (1 - f(Tm)).
double waterHydrogenBondMolarEnergyJPerMol() {
  const SpeciesModel& m = speciesModel(Substance::Water);
  const LatticeGeometry& g = latticeGeometry(Substance::Water);
  const double fAtMelt = waterTetrahedralFraction(m.meltingPointK);
  return m.latentHeatFusionJPerKg * g.molarMassKgPerMol / (1.0 - fAtMelt);
}

double waterLiquidHeatCapacityJPerKgK(double temperatureK) {
  // Measured liquid-water Cp over 0..100 C: a shallow minimum near 40 C.
  const double tc = temperatureK - 273.15;
  return 4217.0 - 1.58 * tc + 0.0157 * tc * tc;
}

double waterLiquidThermalConductivityWPerMK(double temperatureK) {
  const double dt = temperatureK - 273.15;
  return 0.561 + 0.00210 * dt - 9.2e-6 * dt * dt;
}

double waterLiquidViscosityPaS(double temperatureK) {
  // Arrhenius flow with activation energy 1.8 H-bonds, anchored to the measured viscosity at 20 C.
  const double ea = 1.8 * waterHydrogenBondMolarEnergyJPerMol();
  const double exponent = (ea / GasConstant) * (1.0 / temperatureK - 1.0 / WaterReferenceTemperatureK);
  return WaterReferenceViscosityPaS * std::exp(exponent);
}

double waterLiquidSurfaceTensionNPerM(double temperatureK) {
  // Capillary stress of a molecular surface: broken H-bond fraction times H-bond energy per molecular area.
  const LatticeGeometry& g = latticeGeometry(Substance::Water);
  const double eMol = waterHydrogenBondMolarEnergyJPerMol() / AvogadroConstant;
  const double rhoRef = waterLiquidDensity(WaterReferenceTemperatureK);
  const double molecularVolume = (g.molarMassKgPerMol / rhoRef) / AvogadroConstant;
  const double area = std::pow(molecularVolume, 2.0 / 3.0);
  constexpr double brokenBondFraction = 0.55;
  const double gammaRef = brokenBondFraction * eMol / area;
  // Critical-point scaling of the surface tension; anchored at the 20 C value.
  const double reduced = std::max(0.0, (WaterCriticalTemperatureK - temperatureK) /
                                         (WaterCriticalTemperatureK - WaterReferenceTemperatureK));
  const double scaled = std::pow(reduced, 1.26);
  return gammaRef * scaled;
}

// ---- basalt and lava liquid properties --------------------------------------------------------------------------
constexpr double BasaltReferenceTemperatureK = 1473.15;
constexpr double BasaltReferenceViscosityPaS = 250.0;
constexpr double BasaltViscosityActivationOverR = 150000.0 / 8.314462618;
constexpr double BasaltCriticalTemperatureK = 3000.0;

// Arrhenius viscosity: hot basaltic lava is still far thicker than water, and cools into a stiff, glassy flow.
double basaltLiquidViscosityPaS(double temperatureK) {
  if (!(temperatureK > 0.0)) return Infinity;
  return BasaltReferenceViscosityPaS * std::exp(BasaltViscosityActivationOverR * (1.0 / temperatureK - 1.0 / BasaltReferenceTemperatureK));
}

double basaltLiquidSurfaceTensionNPerM(double temperatureK) {
  const double reduced = std::clamp((BasaltCriticalTemperatureK - temperatureK) /
                                        (BasaltCriticalTemperatureK - BasaltReferenceTemperatureK), 0.0, 1.0);
  return 0.36 * std::pow(reduced, 1.2);
}

// ---- liquid and gas property functions --------------------------------------------------------------------------

double liquidCpAt(Substance s, double temperatureK) {
  if (s == Substance::Water) return waterLiquidHeatCapacityJPerKgK(temperatureK);
  return speciesModel(s).liquidCpJPerKgK;
}

// Integral of liquid Cp from the melting point to temperatureK, J/kg. Zero at or below Tm.
double liquidEnthalpyDeltaPerKg(Substance s, double temperatureK) {
  const SpeciesModel& m = speciesModel(s);
  if (temperatureK <= m.meltingPointK) return 0.0;
  if (s != Substance::Water) return m.liquidCpJPerKgK * (temperatureK - m.meltingPointK);
  return simpsonIntegral([s](double t) { return liquidCpAt(s, t); }, m.meltingPointK, temperatureK, 24);
}

double liquidDensityAt(Substance s, double temperatureK) {
  const SpeciesModel& m = speciesModel(s);
  if (s == Substance::Water) return waterLiquidDensity(temperatureK);
  const double rhoSolidMelt = solidDensityAt(s, m.meltingPointK);
  const double rhoLiquidMelt = rhoSolidMelt / (1.0 + m.fusionVolumeExpansion);
  return rhoLiquidMelt / std::exp(m.liquidAlphaVPerK * (temperatureK - m.meltingPointK));
}

double liquidAlphaVAt(Substance s, double temperatureK) {
  if (s == Substance::Water) return waterLiquidAlphaVPerK(temperatureK);
  return speciesModel(s).liquidAlphaVPerK;
}

// ---- electrical transport ---------------------------------------------------------------------------------------

constexpr double LorentzNumberWOhmPerK2 =
    (Pi * Pi / 3.0) * (BoltzmannConstant / ElementaryCharge) * (BoltzmannConstant / ElementaryCharge);

double solidMetalResistivity(Substance s, double temperatureK) {
  const SpeciesModel& m = speciesModel(s);
  if (!(temperatureK > 0.0) || !std::isfinite(temperatureK) || !m.metallic) return Infinity;
  const LatticeGeometry& g = latticeGeometry(s);
  const double theta = elasticDebyeTemperatureK(m, g);
  if (!(theta > 0.0)) return Infinity;
  const double fT = blochGruneisenFunction(theta / temperatureK);
  const double fRoom = blochGruneisenFunction(theta / RoomTemperatureK);
  if (!(fRoom > 0.0)) return Infinity;
  return m.roomResistivityOhmM * (fT / fRoom);
}

double liquidMetalResistivity(Substance s, double temperatureK) {
  const SpeciesModel& m = speciesModel(s);
  if (!m.metallic) return Infinity;
  const double rhoMelt = solidMetalResistivity(s, m.meltingPointK) * m.liquidResistivityRatio;
  return rhoMelt * (1.0 + 1.0e-4 * (temperatureK - m.meltingPointK));
}

double metalTempCoeffPerK(Substance s, double temperatureK) {
  const SpeciesModel& m = speciesModel(s);
  if (!m.metallic || !(temperatureK > 0.0)) return 0.0;
  const double h = std::max(1e-3, temperatureK * 1e-6);
  const double plus = electricalResistivityOhmMeters(s, temperatureK + h);
  const double minus = electricalResistivityOhmMeters(s, std::max(1e-6, temperatureK - h));
  const double rho = electricalResistivityOhmMeters(s, temperatureK);
  if (!(rho > 0.0) || !std::isfinite(plus) || !std::isfinite(minus)) return 0.0;
  const double span = temperatureK + h - std::max(1e-6, temperatureK - h);
  return (plus - minus) / (span * rho);
}

}  // namespace

// ---- public constants / lattice metadata ------------------------------------------------------------------------

const char* substanceName(Substance substance) {
  switch (substance) {
    case Substance::Silica: return "silica";
    case Substance::Water: return "water";
    case Substance::Copper: return "copper";
    case Substance::Iron: return "iron";
    case Substance::Basalt: return "basalt";
  }
  return "unknown";
}

const char* substanceFormula(Substance substance) {
  switch (substance) {
    case Substance::Silica: return "SiO2";
    case Substance::Water: return "H2O";
    case Substance::Copper: return "Cu";
    case Substance::Iron: return "Fe";
    case Substance::Basalt: return "Mg2SiO4";
  }
  return "";
}

const char* phaseName(MatterPhase phase) {
  switch (phase) {
    case MatterPhase::Solid: return "solid";
    case MatterPhase::Liquid: return "liquid";
    case MatterPhase::Gas: return "gas";
  }
  return "unknown";
}

const char* elementSymbol(Element element) {
  switch (element) {
    case Element::Silicon: return "Si";
    case Element::Oxygen: return "O";
    case Element::Hydrogen: return "H";
    case Element::Copper: return "Cu";
    case Element::Iron: return "Fe";
    case Element::Magnesium: return "Mg";
  }
  return "?";
}

double elementMolarMassKgPerMol(Element element) {
  switch (element) {
    case Element::Silicon: return 0.028085;
    case Element::Oxygen: return 0.015999;
    case Element::Hydrogen: return 0.001008;
    case Element::Copper: return 0.063546;
    case Element::Iron: return 0.055845;
    case Element::Magnesium: return 0.024305;
  }
  return 0.0;
}

bool substanceForMaterial(Material material, Substance& out) {
  switch (material) {
    case Material::Sand:
      out = Substance::Silica;
      return true;
    case Material::Water:
      out = Substance::Water;
      return true;
    case Material::CopperOre:
      out = Substance::Copper;
      return true;
    case Material::IronOre:
      out = Substance::Iron;
      return true;
    case Material::Gravel:
    case Material::StoneShard:
    case Material::Lava:
      out = Substance::Basalt;
      return true;
    default:
      return false;
  }
}

const CrystalLattice& crystalLattice(Substance substance) {
  static const CrystalLattice silica = makeSilicaLattice();
  static const CrystalLattice water = makeIceLattice();
  static const CrystalLattice copper = makeCopperLattice();
  static const CrystalLattice iron = makeIronLattice();
  static const CrystalLattice basalt = makeBasaltLattice();
  switch (substance) {
    case Substance::Silica: return silica;
    case Substance::Water: return water;
    case Substance::Copper: return copper;
    case Substance::Iron: return iron;
    case Substance::Basalt: return basalt;
  }
  return silica;
}

LatticeGeometry latticeGeometry(Substance substance) {
  LatticeGeometry out;
  if (!validSubstance(substance)) return out;
  const CrystalLattice& lattice = crystalLattice(substance);
  const double volume = cellVolume(lattice);
  const double cellMassKgPerMol = cellMolarMassKgMol(lattice);
  const double cellMassKg = cellMassKgPerMol / AvogadroConstant;
  const double atomsPerCell = static_cast<double>(lattice.basis.size());
  const double atomsPerFormulaUnit =
      substance == Substance::Silica || substance == Substance::Water ? 3.0 : substance == Substance::Basalt ? 7.0 : 1.0;

  out.cellVolumeM3 = volume;
  out.cellMassKg = cellMassKg;
  out.atomsPerCell = atomsPerCell;
  out.formulaUnitsPerCell = atomsPerCell / atomsPerFormulaUnit;
  out.molarMassKgPerMol = cellMassKgPerMol / out.formulaUnitsPerCell;
  out.densityKgM3 = volume > 0.0 ? cellMassKg / volume : 0.0;
  out.atomsPerM3 = volume > 0.0 ? atomsPerCell / volume : 0.0;

  BondAccumulator primary;
  switch (substance) {
    case Substance::Silica:
      primary = countBonds(lattice, 1.9 * Angstrom, silicaPair);
      break;
    case Substance::Water: {
      primary = countBonds(lattice, 1.10 * Angstrom, iceHydroxylPair);
      const BondAccumulator hydrogen = countBonds(lattice, 2.90 * Angstrom, iceOxygenPair);
      out.hydrogenBondsPerCell = hydrogen.count;
      out.hydrogenBondLengthM = hydrogen.meanLength();
      out.hydrogenBondsPerMolecule = out.formulaUnitsPerCell > 0.0 ? hydrogen.count / out.formulaUnitsPerCell : 0.0;
      break;
    }
    case Substance::Copper:
      primary = countBonds(lattice, 2.80 * Angstrom, metalPair);
      break;
    case Substance::Iron:
      primary = countBonds(lattice, 2.75 * Angstrom, metalPair);
      break;
    case Substance::Basalt:
      primary = countBonds(lattice, 1.9 * Angstrom, silicaPair);
      break;
  }
  out.bondsPerCell = primary.count;
  out.meanCoordinationNumber = atomsPerCell > 0.0 ? 2.0 * primary.count / atomsPerCell : 0.0;
  out.meanBondLengthM = primary.meanLength();
  out.nearestBondLengthM = std::isfinite(primary.minLength) ? primary.minLength : 0.0;
  return out;
}

// ---- equilibrium bulk properties --------------------------------------------------------------------------------

double electricalResistivityOhmMeters(Substance substance, double temperatureK) {
  if (!validSubstance(substance) || !(temperatureK > 0.0) || !std::isfinite(temperatureK)) return Infinity;
  const SpeciesModel& m = speciesModel(substance);
  if (!m.metallic) return Infinity;
  if (temperatureK < m.meltingPointK) return solidMetalResistivity(substance, temperatureK);
  if (temperatureK < m.boilingPointK) return liquidMetalResistivity(substance, temperatureK);
  return Infinity;
}

BulkProperties bulkProperties(Substance substance, double temperatureK) {
  BulkProperties out;
  if (!validSubstance(substance) || !(temperatureK > 0.0) || !std::isfinite(temperatureK) ||
      temperatureK > ThermalBody::MaxTemperatureK) {
    return out;
  }
  const SpeciesModel& m = speciesModel(substance);
  const LatticeGeometry& g = latticeGeometry(substance);

  out.substance = substance;
  out.temperatureK = temperatureK;
  out.molarMassKgPerMol = g.molarMassKgPerMol;
  out.meltingPointK = m.meltingPointK;
  out.boilingPointK = m.boilingPointK;
  out.latentHeatFusionJPerKg = m.latentHeatFusionJPerKg;
  out.latentHeatVaporizationJPerKg = m.latentHeatVaporizationJPerKg;
  out.metallic = m.metallic;
  out.electricalResistivityOhmM = Infinity;

  const double thetaElastic = elasticDebyeTemperatureK(m, g);
  const double thetaCal = calorimetricDebyeK(m, g);
  out.calorimetricDebyeTemperatureK = thetaCal;

  MatterPhase phase = MatterPhase::Gas;
  if (temperatureK <= m.meltingPointK) phase = MatterPhase::Solid;
  else if (temperatureK <= m.boilingPointK) phase = MatterPhase::Liquid;
  out.phase = phase;

  if (phase == MatterPhase::Solid) {
    const double rho = solidDensityAt(substance, temperatureK);
    out.densityKgM3 = rho;
    out.bulkModulusPa = m.bulkModulusPa;
    out.shearModulusPa = m.shearModulusPa;
    out.youngsModulusPa = 9.0 * m.bulkModulusPa * m.shearModulusPa / (3.0 * m.bulkModulusPa + m.shearModulusPa);
    out.poissonRatio =
        (3.0 * m.bulkModulusPa - 2.0 * m.shearModulusPa) / (2.0 * (3.0 * m.bulkModulusPa + m.shearModulusPa));
    const double vl = std::sqrt((m.bulkModulusPa + 4.0 * m.shearModulusPa / 3.0) / rho);
    const double vt = std::sqrt(m.shearModulusPa / rho);
    out.soundSpeedMps = std::pow((1.0 / (vl * vl * vl) + 2.0 / (vt * vt * vt)) / 3.0, -1.0 / 3.0);
    out.debyeTemperatureK = thetaElastic;
    out.gruneisenParameter = m.gruneisen;
    out.volumetricThermalExpansionPerK = alphaVSolid(substance, temperatureK);
    out.heatCapacityJPerKgK = solidCpAt(substance, temperatureK);
    if (m.metallic) {
      out.electricalResistivityOhmM = solidMetalResistivity(substance, temperatureK);
      out.thermalConductivityWPerMK = LorentzNumberWOhmPerK2 * temperatureK / out.electricalResistivityOhmM;
    } else {
      const double cpShape = m.solidConductivityCpScaling ? out.heatCapacityJPerKgK / m.cpSolidRefJPerKgK : 1.0;
      out.thermalConductivityWPerMK =
          m.solidConductivityRefWPerMK * (m.latticeTemperatureK / temperatureK) * cpShape;
    }
    out.viscosityPaS = Infinity;
    out.surfaceTensionNPerM = 0.0;
  } else if (phase == MatterPhase::Liquid) {
    out.densityKgM3 = liquidDensityAt(substance, temperatureK);
    out.heatCapacityJPerKgK = liquidCpAt(substance, temperatureK);
    out.volumetricThermalExpansionPerK = liquidAlphaVAt(substance, temperatureK);
    out.thermalConductivityWPerMK = m.liquidThermalConductivityRefWPerMK;
    out.viscosityPaS = m.liquidViscosityPaS;
    out.surfaceTensionNPerM = m.liquidSurfaceTensionNPerM;
    if (substance == Substance::Water) {
      out.thermalConductivityWPerMK = waterLiquidThermalConductivityWPerMK(temperatureK);
      out.viscosityPaS = waterLiquidViscosityPaS(temperatureK);
      out.surfaceTensionNPerM = waterLiquidSurfaceTensionNPerM(temperatureK);
    } else if (substance == Substance::Basalt) {
      out.thermalConductivityWPerMK = m.liquidThermalConductivityRefWPerMK;
      out.viscosityPaS = basaltLiquidViscosityPaS(temperatureK);
      out.surfaceTensionNPerM = basaltLiquidSurfaceTensionNPerM(temperatureK);
    } else if (m.metallic) {
      out.electricalResistivityOhmM = liquidMetalResistivity(substance, temperatureK);
    }
  } else {
    out.densityKgM3 = StandardPressurePa * out.molarMassKgPerMol / (GasConstant * temperatureK);
    out.volumetricThermalExpansionPerK = 1.0 / temperatureK;
    out.heatCapacityJPerKgK = m.gasCpJPerKgK;
    out.thermalConductivityWPerMK = m.gasThermalConductivityWPerMK;
    out.viscosityPaS = m.gasViscosityPaS;
    out.surfaceTensionNPerM = 0.0;
  }

  if (out.densityKgM3 > 0.0) {
    out.molarVolumeM3PerMol = out.molarMassKgPerMol / out.densityKgM3;
    out.thermalDiffusivityM2PerS =
        (out.heatCapacityJPerKgK > 0.0) ? out.thermalConductivityWPerMK / (out.densityKgM3 * out.heatCapacityJPerKgK)
                                       : 0.0;
  }

  if (m.metallic && phase != MatterPhase::Gas) {
    // Electron density follows the lattice/condensed density; Fermi energy and the Drude mean free path follow.
    const double numberDensity = out.densityKgM3 * AvogadroConstant / out.molarMassKgPerMol;
    out.freeElectronDensityPerM3 = m.valenceElectronsPerAtom * numberDensity;
    if (out.freeElectronDensityPerM3 > 0.0) {
      const double kF = std::cbrt(3.0 * Pi * Pi * out.freeElectronDensityPerM3);
      const double efJ = ReducedPlanckConstant * ReducedPlanckConstant * kF * kF / (2.0 * ElectronMass);
      out.fermiEnergyEv = efJ / ElementaryCharge;
      if (out.electricalResistivityOhmM > 0.0 && std::isfinite(out.electricalResistivityOhmM)) {
        const double tau =
            ElectronMass / (out.freeElectronDensityPerM3 * ElementaryCharge * ElementaryCharge * out.electricalResistivityOhmM);
        const double vF = std::sqrt(2.0 * efJ / ElectronMass);
        out.electronMeanFreePathM = vF * tau;
      }
    }
    out.electricalTempCoeffPerK = metalTempCoeffPerK(substance, temperatureK);
  }
  return out;
}

// ---- granular sand ----------------------------------------------------------------------------------------------

namespace {
constexpr double SandPorosity = 0.40;            // random loose packing of beach sand (void fraction)
constexpr double SandGrainRadiusM = 1.0e-4;      // 0.1 mm medium sand grain
constexpr double SandLayerDepthM = 0.05;         // one cell of the world sand height field (m)
constexpr double StandardGravityMps2 = 9.80665;
constexpr double WaterIceShelfThicknessM = 0.05; // one cell of the world ice shelf (m)
// Game-scaled surface heat transfer, chosen so a cold world freezes an ice-shelf cell in about the same time as
// before while the rate still follows the latent heat and undercooling.
constexpr double WaterPhaseHeatTransferWPerM2K = 7.0e5;
}  // namespace

SandProperties sandProperties(double temperatureK, double waterSaturation) {
  SandProperties out;
  if (!(temperatureK > 0.0) || !std::isfinite(temperatureK) || temperatureK > ThermalBody::MaxTemperatureK ||
      !std::isfinite(waterSaturation)) {
    return out;
  }
  const double saturation = std::clamp(waterSaturation, 0.0, 1.0);
  const BulkProperties quartz = bulkProperties(Substance::Silica, temperatureK);
  const BulkProperties water = bulkProperties(Substance::Water, temperatureK);

  constexpr double porosity = SandPorosity;
  constexpr double solidFraction = 1.0 - porosity;
  constexpr double dryFrictionAngleDeg = 33.0;
  constexpr double poreLubrication = 0.25;
  constexpr double capillaryFrictionPeak = 0.34;
  constexpr double airThermalConductivityWPerMK = 0.026;
  constexpr double dryContactFactor = 0.05;
  constexpr double wetContactGain = 0.45;

  const bool poreWaterLiquid = water.phase == MatterPhase::Liquid;
  out.temperatureK = temperatureK;
  out.waterSaturation = saturation;
  out.porosity = porosity;
  out.solidFraction = solidFraction;
  out.grainDensityKgM3 = quartz.densityKgM3;
  out.waterDensityKgM3 = water.densityKgM3;
  out.waterMassPerM3 = porosity * saturation * water.densityKgM3;
  out.bulkDensityKgM3 = solidFraction * quartz.densityKgM3 + out.waterMassPerM3;

  const double quartzMassPerM3 = solidFraction * quartz.densityKgM3;
  out.heatCapacityJPerKgK =
      (quartzMassPerM3 * quartz.heatCapacityJPerKgK + out.waterMassPerM3 * water.heatCapacityJPerKgK) /
      out.bulkDensityKgM3;

  // Grain-contact conduction grows as capillary water bridges more grain contacts; pores add a parallel fluid path.
  const double contact = dryContactFactor + (poreWaterLiquid ? wetContactGain * saturation : 0.0);
  out.thermalConductivityWPerMK = solidFraction * quartz.thermalConductivityWPerMK * contact +
                                  porosity * ((1.0 - saturation) * airThermalConductivityWPerMK +
                                              saturation * water.thermalConductivityWPerMK);

  // Effective Coulomb friction: dry grain friction is reduced by pore-water lubrication; pendular capillary bridges
  // add a cohesion term proportional to water surface tension that peaks at partial saturation and vanishes at both
  // dry and fully saturated limits.
  const double muDry = std::tan(dryFrictionAngleDeg * Pi / 180.0);
  const double poreFraction = poreWaterLiquid ? saturation : 0.0;
  const double tensionScale = poreWaterLiquid ? water.surfaceTensionNPerM / WaterReferenceSurfaceTensionNPerM : 0.0;
  const double capillary = capillaryFrictionPeak * tensionScale * 4.0 * saturation * (1.0 - saturation);
  out.frictionCoefficient = muDry * (1.0 - poreLubrication * poreFraction) + capillary;
  out.angleOfReposeDeg = std::atan(out.frictionCoefficient) * 180.0 / Pi;
  out.cohesionPa = poreWaterLiquid ? 2.0 * water.surfaceTensionNPerM * 4.0 * saturation * (1.0 - saturation) /
                                         SandGrainRadiusM
                                   : 0.0;
  return out;
}

SandFlowParameters sandFlowParameters(double temperatureK) {
  SandFlowParameters out;
  const SandProperties dry = sandProperties(temperatureK, 0.0);
  const SandProperties damp = sandProperties(temperatureK, 0.5);
  const SandProperties wet = sandProperties(temperatureK, 1.0);
  out.dryFrictionCoefficient = dry.frictionCoefficient;
  out.saturatedFrictionCoefficient = wet.frictionCoefficient;
  // sandProperties friction is mu_dry + lubrication * s + capillary * 4 s (1 - s); the midpoint sits at the
  // average of the endpoints plus the capillary peak.
  out.capillaryFrictionCoefficient =
      std::max(0.0, damp.frictionCoefficient - 0.5 * (out.dryFrictionCoefficient + out.saturatedFrictionCoefficient));
  out.capillaryCohesionPa = damp.cohesionPa;
  out.dryBulkDensityKgM3 = dry.bulkDensityKgM3;
  out.saturatedBulkDensityKgM3 = wet.bulkDensityKgM3;
  out.porosity = dry.porosity;

  // Pore-water motion: Washburn capillary fill sets the soak rate, and Kozeny-Carman Darcy flow sets gravity
  // drainage. Frozen or gaseous pore water leaves both rates zero.
  const BulkProperties water = bulkProperties(Substance::Water, temperatureK);
  if (water.phase == MatterPhase::Liquid && water.viscosityPaS > 0.0 && water.surfaceTensionNPerM > 0.0) {
    const double poreRadius = (2.0 / 3.0) * SandGrainRadiusM * SandPorosity / (1.0 - SandPorosity);
    const double washburnSeconds = 2.0 * water.viscosityPaS * SandLayerDepthM * SandLayerDepthM /
                                   (water.surfaceTensionNPerM * poreRadius);
    if (washburnSeconds > 0.0 && std::isfinite(washburnSeconds)) out.wettingRatePerS = 1.0 / washburnSeconds;
    const double grainDiameter = 2.0 * SandGrainRadiusM;
    const double conductivity = grainDiameter * grainDiameter * water.densityKgM3 * StandardGravityMps2 /
                                (180.0 * water.viscosityPaS) * std::pow(SandPorosity, 3.0) /
                                std::pow(1.0 - SandPorosity, 2.0);
    out.dryingRatePerS = conductivity / (SandPorosity * SandLayerDepthM);
    out.soakedDryingRatePerS = 4.0 * out.dryingRatePerS;
  }
  return out;
}

double sandFrictionCoefficient(const SandFlowParameters& params, double waterSaturation) {
  const double s = std::clamp(waterSaturation, 0.0, 1.0);
  return params.dryFrictionCoefficient +
         (params.saturatedFrictionCoefficient - params.dryFrictionCoefficient) * s +
         params.capillaryFrictionCoefficient * 4.0 * s * (1.0 - s);
}

double sandBulkDensityKgM3(const SandFlowParameters& params, double waterSaturation) {
  const double s = std::clamp(waterSaturation, 0.0, 1.0);
  return params.dryBulkDensityKgM3 + (params.saturatedBulkDensityKgM3 - params.dryBulkDensityKgM3) * s;
}

WaterFlowParameters waterFlowParameters(double temperatureK) {
  WaterFlowParameters out;
  if (!(temperatureK > 0.0) || !std::isfinite(temperatureK) || temperatureK > ThermalBody::MaxTemperatureK) return out;
  const SpeciesModel& m = speciesModel(Substance::Water);
  const LatticeGeometry& ice = latticeGeometry(Substance::Water);
  const double meltK = m.meltingPointK, boilK = m.boilingPointK;
  out.temperatureK = temperatureK;
  out.phase = temperatureK <= meltK ? MatterPhase::Solid
              : temperatureK <= boilK ? MatterPhase::Liquid
                                      : MatterPhase::Gas;
  // Flow properties are those of liquid water, held just inside the melting/boiling range for frozen or vapour states.
  const double liquidK = std::clamp(temperatureK, meltK + 1.0e-3, boilK - 1.0e-3);
  out.densityKgM3 = waterLiquidDensity(liquidK);
  out.viscosityPaS = waterLiquidViscosityPaS(liquidK);
  out.referenceViscosityPaS = waterLiquidViscosityPaS(WaterReferenceTemperatureK);
  out.surfaceTensionNPerM = waterLiquidSurfaceTensionNPerM(liquidK);
  out.densityMaxTemperatureK = WaterDensityReferenceK;
  out.densityMaxKgM3 = waterLiquidDensity(WaterDensityReferenceK);
  const double rho20 = waterLiquidDensity(WaterReferenceTemperatureK);
  const double dt20 = WaterReferenceTemperatureK - WaterDensityReferenceK;
  out.densityCurvaturePerK2 = std::max(0.0, (out.densityMaxKgM3 - rho20) / (out.densityMaxKgM3 * dt20 * dt20));
  out.iceDensityKgM3 = ice.densityKgM3;
  out.iceExpansionRatio = waterLiquidDensity(meltK + 1.0e-6) / out.iceDensityKgM3;
  out.meltingPointK = meltK;
  out.boilingPointK = boilK;
  out.latentHeatFusionJPerKg = m.latentHeatFusionJPerKg;
  out.latentHeatVaporizationJPerKg = m.latentHeatVaporizationJPerKg;
  out.heatCapacityJPerKgK = waterLiquidHeatCapacityJPerKgK(liquidK);
  out.thermalConductivityWPerMK = waterLiquidThermalConductivityWPerMK(liquidK);
  const double energyPerM2 = out.iceDensityKgM3 * WaterIceShelfThicknessM * out.latentHeatFusionJPerKg;
  if (energyPerM2 > 0.0) {
    out.freezeRatePerS = temperatureK < meltK ? WaterPhaseHeatTransferWPerM2K * (meltK - temperatureK) / energyPerM2 : 0.0;
    out.meltRatePerS = temperatureK > meltK ? WaterPhaseHeatTransferWPerM2K * (temperatureK - meltK) / energyPerM2 : 0.0;
  }
  return out;
}

double waterCurveDensityKgM3(const WaterFlowParameters& params, double temperatureK) {
  const double dt = temperatureK - params.densityMaxTemperatureK;
  return std::max(0.0, params.densityMaxKgM3 * (1.0 - params.densityCurvaturePerK2 * dt * dt));
}

LavaFlowParameters lavaFlowParameters(double temperatureK) {
  LavaFlowParameters out;
  if (!(temperatureK > 0.0) || !std::isfinite(temperatureK) || temperatureK > ThermalBody::MaxTemperatureK) return out;
  const SpeciesModel& m = speciesModel(Substance::Basalt);
  const double meltK = m.meltingPointK, boilK = m.boilingPointK;
  out.temperatureK = temperatureK;
  out.phase = temperatureK <= meltK ? MatterPhase::Solid
              : temperatureK <= boilK ? MatterPhase::Liquid
                                       : MatterPhase::Gas;
  // Flow properties are those of the liquid melt, held just inside the melting/boiling range for solid or vapour states.
  const double liquidK = std::clamp(temperatureK, meltK + 1.0e-3, boilK - 1.0e-3);
  out.densityKgM3 = liquidDensityAt(Substance::Basalt, liquidK);
  out.viscosityPaS = basaltLiquidViscosityPaS(liquidK);
  out.referenceViscosityPaS = basaltLiquidViscosityPaS(BasaltReferenceTemperatureK);
  out.referenceTemperatureK = BasaltReferenceTemperatureK;
  out.surfaceTensionNPerM = basaltLiquidSurfaceTensionNPerM(liquidK);
  out.meltingPointK = meltK;
  out.boilingPointK = boilK;
  out.solidDensityKgM3 = solidDensityAt(Substance::Basalt, meltK);
  const double liquidAtMelt = liquidDensityAt(Substance::Basalt, meltK + 1.0e-6);
  out.solidExpansionRatio = out.solidDensityKgM3 > 0.0 ? liquidAtMelt / out.solidDensityKgM3 : 1.0;
  out.latentHeatFusionJPerKg = m.latentHeatFusionJPerKg;
  out.latentHeatVaporizationJPerKg = m.latentHeatVaporizationJPerKg;
  out.heatCapacityJPerKgK = liquidCpAt(Substance::Basalt, liquidK);
  out.thermalConductivityWPerMK = m.liquidThermalConductivityRefWPerMK;
  constexpr double LavaCrustThicknessM = 0.05;
  constexpr double LavaPhaseHeatTransferWPerM2K = 4.0e4;
  const double energyPerM2 = out.solidDensityKgM3 * LavaCrustThicknessM * out.latentHeatFusionJPerKg;
  if (energyPerM2 > 0.0) {
    out.freezeRatePerS = temperatureK < meltK ? LavaPhaseHeatTransferWPerM2K * (meltK - temperatureK) / energyPerM2 : 0.0;
    out.meltRatePerS = temperatureK > meltK ? LavaPhaseHeatTransferWPerM2K * (temperatureK - meltK) / energyPerM2 : 0.0;
  }
  return out;
}

OrganicIgnition lavaOrganicContact(double lavaTemperatureK, OrganicFuel fuel, double moisture) {
  OrganicIgnition out;
  if (!(lavaTemperatureK > 0.0) || !std::isfinite(lavaTemperatureK) || fuel == OrganicFuel::None) return out;
  const double wet = std::clamp(std::isfinite(moisture) ? moisture : 0.0, 0.0, 1.0);
  const double ignitionK = (fuel == OrganicFuel::Grass ? 520.0 : 573.0) + 40.0 * wet;
  if (lavaTemperatureK < ignitionK) return out;
  const double excess = (lavaTemperatureK - ignitionK) / 200.0;
  out.ignites = true;
  out.ignitionTimeS = (fuel == OrganicFuel::Grass ? 0.08 : 0.20) / (0.5 + excess) + 0.05 * wet;
  out.charRatePerS = (fuel == OrganicFuel::Grass ? 0.90 : 0.35) / (0.5 + 0.15 * wet);
  const double ambient = RoomTemperatureK;
  out.heatFluxWPerM2 = StefanBoltzmannConstant * (std::pow(lavaTemperatureK, 4.0) - std::pow(ambient, 4.0));
  return out;
}

LavaWaterContact lavaWaterContact(double lavaMassKg, double lavaTemperatureK, double waterMassKg,
                                  double waterTemperatureK) {
  LavaWaterContact out;
  if (!(lavaMassKg > 0.0) || !(waterMassKg > 0.0) || !(lavaTemperatureK > 0.0) || !(waterTemperatureK > 0.0) ||
      !std::isfinite(lavaMassKg) || !std::isfinite(waterMassKg) || !std::isfinite(lavaTemperatureK) ||
      !std::isfinite(waterTemperatureK) || lavaTemperatureK > ThermalBody::MaxTemperatureK ||
      waterTemperatureK > ThermalBody::MaxTemperatureK || lavaTemperatureK <= speciesModel(Substance::Basalt).meltingPointK)
    return out;
  ThermalBody lava(Substance::Basalt, lavaMassKg, lavaTemperatureK);
  ThermalBody water(Substance::Water, waterMassKg, waterTemperatureK);
  if (!lava.valid() || !water.valid()) return out;
  // Find the heat flow q from the lava to the water where the two temperatures meet.
  double lo = 0.0, hi = lava.enthalpyJ();
  for (int i = 0; i < 64; i++) {
    const double mid = 0.5 * (lo + hi);
    ThermalBody l = lava, w = water;
    l.addHeat(-mid);
    w.addHeat(mid);
    if (l.temperatureK() > w.temperatureK()) lo = mid;
    else hi = mid;
  }
  const double q = 0.5 * (lo + hi);
  lava.addHeat(-q);
  water.addHeat(q);
  out.contact = true;
  out.steamMassKg = waterMassKg * water.vaporizedFraction();
  out.quenchedFraction = 1.0 - lava.meltedFraction();
  out.finalLavaTemperatureK = lava.temperatureK();
  out.finalWaterTemperatureK = water.temperatureK();
  out.lavaSolidified = lava.phase() == MatterPhase::Solid || lava.meltedFraction() < 1.0;
  return out;
}

// ---- ThermalBody ------------------------------------------------------------------------------------------------

namespace {

struct EnthalpyBounds {
  double hSolidMelt = 0;
  double hMeltEnd = 0;
  double hBoil = 0;
  double hBoilEnd = 0;
  double hMax = 0;
};

EnthalpyBounds enthalpyBounds(Substance substance, double massKg) {
  const SpeciesModel& m = speciesModel(substance);
  EnthalpyBounds b;
  const double hSolidMeltPerKg = solidEnthalpyPerKg(substance, m.meltingPointK);
  const double hLiquidBoilPerKg = hSolidMeltPerKg + m.latentHeatFusionJPerKg +
                                  liquidEnthalpyDeltaPerKg(substance, m.boilingPointK);
  b.hSolidMelt = massKg * hSolidMeltPerKg;
  b.hMeltEnd = b.hSolidMelt + massKg * m.latentHeatFusionJPerKg;
  b.hBoil = massKg * hLiquidBoilPerKg;
  b.hBoilEnd = b.hBoil + massKg * m.latentHeatVaporizationJPerKg;
  b.hMax = b.hBoilEnd + massKg * m.gasCpJPerKgK * (ThermalBody::MaxTemperatureK - m.boilingPointK);
  return b;
}

// Finds T in [lo, hi] where a monotonically increasing energy function reaches target.
template <typename F>
double bisectTemperature(F&& energyAt, double target, double lo, double hi) {
  for (int i = 0; i < 64; i++) {
    const double mid = 0.5 * (lo + hi);
    if (energyAt(mid) < target) lo = mid;
    else hi = mid;
  }
  return 0.5 * (lo + hi);
}

double gasCp(Substance substance) { return speciesModel(substance).gasCpJPerKgK; }

// Enthalpy per kilogram of a single phase at temperatureK relative to 0 K. Valid within that phase's temperature range
// and at its boundary temperatures (for example pure liquid at the melting point uses h_solid(Tm) + Lf).
double purePhaseEnthalpyPerKg(Substance substance, MatterPhase phase, double temperatureK) {
  const SpeciesModel& m = speciesModel(substance);
  const double hSolidMelt = solidEnthalpyPerKg(substance, m.meltingPointK);
  const double hLiquidMelt = hSolidMelt + m.latentHeatFusionJPerKg;
  if (phase == MatterPhase::Solid) return solidEnthalpyPerKg(substance, temperatureK);
  if (phase == MatterPhase::Liquid) return hLiquidMelt + liquidEnthalpyDeltaPerKg(substance, temperatureK);
  const double hLiquidBoil = hLiquidMelt + liquidEnthalpyDeltaPerKg(substance, m.boilingPointK);
  return hLiquidBoil + m.latentHeatVaporizationJPerKg + m.gasCpJPerKgK * (temperatureK - m.boilingPointK);
}

}  // namespace

ThermalBody::ThermalBody(Substance substance, double massKg, double temperatureK) {
  if (!validSubstance(substance) || !(massKg > 0.0) || !std::isfinite(massKg) || !(temperatureK >= 0.0) ||
      !std::isfinite(temperatureK) || temperatureK > MaxTemperatureK) {
    return;
  }
  substance_ = substance;
  massKg_ = massKg;
  valid_ = true;
  setTemperature(temperatureK);
}

double ThermalBody::heatCapacityJPerK() const {
  if (!valid_) return 0.0;
  if (phase_ == MatterPhase::Solid) return massKg_ * solidCpAt(substance_, temperatureK_);
  if (phase_ == MatterPhase::Liquid) return massKg_ * liquidCpAt(substance_, temperatureK_);
  return massKg_ * gasCp(substance_);
}

void ThermalBody::updateFromEnthalpy() {
  const SpeciesModel& m = speciesModel(substance_);
  const EnthalpyBounds b = enthalpyBounds(substance_, massKg_);
  enthalpyJ_ = std::clamp(enthalpyJ_, 0.0, b.hMax);
  const double h = enthalpyJ_;

  if (h <= b.hSolidMelt) {
    phase_ = MatterPhase::Solid;
    meltedFraction_ = 0.0;
    vaporizedFraction_ = 0.0;
    temperatureK_ = bisectTemperature([this](double t) { return massKg_ * solidEnthalpyPerKg(substance_, t); }, h, 0.0,
                                      m.meltingPointK);
  } else if (h < b.hMeltEnd) {
    phase_ = MatterPhase::Liquid;  // solid and liquid coexist at Tm; meltedFraction reports the mix
    temperatureK_ = m.meltingPointK;
    meltedFraction_ = (h - b.hSolidMelt) / (b.hMeltEnd - b.hSolidMelt);
    vaporizedFraction_ = 0.0;
  } else if (h < b.hBoil) {
    phase_ = MatterPhase::Liquid;
    meltedFraction_ = 1.0;
    vaporizedFraction_ = 0.0;
    const double base = solidEnthalpyPerKg(substance_, m.meltingPointK) + m.latentHeatFusionJPerKg;
    temperatureK_ = bisectTemperature(
        [this, base](double t) { return massKg_ * (base + liquidEnthalpyDeltaPerKg(substance_, t)); }, h,
        m.meltingPointK, m.boilingPointK);
  } else if (h < b.hBoilEnd) {
    phase_ = MatterPhase::Gas;  // liquid and gas coexist at Tb; vaporizedFraction reports the mix
    temperatureK_ = m.boilingPointK;
    meltedFraction_ = 1.0;
    vaporizedFraction_ = (h - b.hBoil) / (b.hBoilEnd - b.hBoil);
  } else {
    phase_ = MatterPhase::Gas;
    meltedFraction_ = 1.0;
    vaporizedFraction_ = 1.0;
    const double hBoilPerKg = b.hBoil / massKg_;
    temperatureK_ = bisectTemperature(
        [this, hBoilPerKg, m](double t) {
          return massKg_ * (hBoilPerKg + m.gasCpJPerKgK * (t - m.boilingPointK));
        },
        h, m.boilingPointK, MaxTemperatureK);
  }
}

bool ThermalBody::addHeat(double joules) {
  if (!valid_ || !std::isfinite(joules)) return false;
  const EnthalpyBounds b = enthalpyBounds(substance_, massKg_);
  enthalpyJ_ = std::clamp(enthalpyJ_ + joules, 0.0, b.hMax);
  updateFromEnthalpy();
  return true;
}

bool ThermalBody::setTemperature(double temperatureK) {
  if (!valid_ || !(temperatureK >= 0.0) || !std::isfinite(temperatureK) || temperatureK > MaxTemperatureK) {
    return false;
  }
  const SpeciesModel& m = speciesModel(substance_);
  const EnthalpyBounds b = enthalpyBounds(substance_, massKg_);
  double h = 0.0;
  if (temperatureK <= m.meltingPointK) {
    h = massKg_ * solidEnthalpyPerKg(substance_, temperatureK);
  } else if (temperatureK < m.boilingPointK) {
    h = massKg_ * (solidEnthalpyPerKg(substance_, m.meltingPointK) + m.latentHeatFusionJPerKg +
                   liquidEnthalpyDeltaPerKg(substance_, temperatureK));
  } else {
    h = massKg_ * (solidEnthalpyPerKg(substance_, m.meltingPointK) + m.latentHeatFusionJPerKg +
                   liquidEnthalpyDeltaPerKg(substance_, m.boilingPointK) + m.latentHeatVaporizationJPerKg +
                   m.gasCpJPerKgK * (temperatureK - m.boilingPointK));
  }
  enthalpyJ_ = std::clamp(h, 0.0, b.hMax);
  updateFromEnthalpy();
  return true;
}

bool ThermalBody::step(double ambientK, double dtSeconds, double conductanceWPerK, double netHeatWatts) {
  if (!valid_ || !(ambientK >= 0.0) || !std::isfinite(ambientK) || ambientK > MaxTemperatureK ||
      !(dtSeconds >= 0.0) || !std::isfinite(dtSeconds) || !(conductanceWPerK >= 0.0) ||
      !std::isfinite(conductanceWPerK) || !std::isfinite(netHeatWatts)) {
    return false;
  }
  if (dtSeconds == 0.0 || (conductanceWPerK == 0.0 && netHeatWatts == 0.0)) return true;

  const SpeciesModel& m = speciesModel(substance_);
  const EnthalpyBounds b = enthalpyBounds(substance_, massKg_);
  constexpr double MaxTempStepK = 2.0;
  constexpr double MaxPhaseFractionStep = 0.05;
  constexpr double BoundaryToleranceK = 1e-9;
  double remaining = dtSeconds;
  const double initialDuration = dtSeconds;

  for (int iteration = 0; iteration < 200000 && remaining > 1e-12 * initialDuration; iteration++) {
    const double temperature = temperatureK_;
    const double rate = netHeatWatts + conductanceWPerK * (ambientK - temperature);
    const bool atMelt = std::fabs(temperature - m.meltingPointK) <= BoundaryToleranceK;
    const bool atBoil = std::fabs(temperature - m.boilingPointK) <= BoundaryToleranceK;
    const bool coexistingMelt =
        atMelt && phase_ == MatterPhase::Liquid && meltedFraction_ > 0.0 && meltedFraction_ < 1.0;
    const bool coexistingBoil =
        atBoil && phase_ == MatterPhase::Gas && vaporizedFraction_ > 0.0 && vaporizedFraction_ < 1.0;
    const bool meltingPlateau =
        atMelt && ((phase_ == MatterPhase::Solid && rate > 0.0) || coexistingMelt ||
                   (phase_ == MatterPhase::Liquid && meltedFraction_ >= 1.0 && rate < 0.0));
    const bool boilingPlateau =
        atBoil && ((phase_ == MatterPhase::Liquid && rate > 0.0) || coexistingBoil ||
                   (phase_ == MatterPhase::Gas && vaporizedFraction_ >= 1.0 && rate < 0.0));

    // On a latent-heat plateau temperature is pinned at the transition point. The heat rate is constant, so advance
    // until the phase fraction changes by at most 5% or the remaining interval ends.
    if (meltingPlateau || boilingPlateau) {
      if (rate == 0.0) break;
      const double latent = meltingPlateau ? m.latentHeatFusionJPerKg : m.latentHeatVaporizationJPerKg;
      const double energyLimit = std::max(massKg_ * latent * MaxPhaseFractionStep, 1e-12);
      double dtSub = std::min(remaining, energyLimit / std::fabs(rate));
      if (!(dtSub > 0.0) || !std::isfinite(dtSub)) dtSub = remaining;
      enthalpyJ_ = std::clamp(enthalpyJ_ + rate * dtSub, 0.0, b.hMax);
      updateFromEnthalpy();
      remaining -= dtSub;
      continue;
    }

    if (rate == 0.0) break;  // thermal equilibrium with the ambient/power input

    const MatterPhase phase = phase_;
    const double cp = phase == MatterPhase::Solid
                          ? solidCpAt(substance_, temperature)
                          : phase == MatterPhase::Liquid ? liquidCpAt(substance_, temperature)
                                                         : gasCp(substance_);
    const double capacity = massKg_ * cp;
    if (!(capacity > 0.0) || !std::isfinite(capacity)) break;

    const double lowT = phase == MatterPhase::Solid
                            ? 0.0
                            : phase == MatterPhase::Liquid ? m.meltingPointK : m.boilingPointK;
    const double highT = phase == MatterPhase::Solid
                             ? m.meltingPointK
                             : phase == MatterPhase::Liquid ? m.boilingPointK : MaxTemperatureK;

    double dtSub = remaining;
    double targetTemperature = temperature;

    if (conductanceWPerK > 0.0) {
      // Exact solution of C dT/dt = P + G (T_ambient - T) for constant C over the substep. Limit each substep to
      // a small temperature change and stop at a phase boundary, where the plateau handler takes over.
      const double k = conductanceWPerK / capacity;
      const double equilibrium =
          std::isfinite(netHeatWatts / conductanceWPerK)
              ? ambientK + netHeatWatts / conductanceWPerK
              : (rate > 0.0 ? Infinity : -Infinity);
      if (!std::isfinite(equilibrium) || equilibrium == temperature) {
        dtSub = std::min(remaining, capacity * MaxTempStepK / std::fabs(rate));
        const double deltaT = rate * dtSub / capacity;
        targetTemperature = std::clamp(temperature + deltaT, lowT, highT);
      } else {
        const double exponent = -k * remaining;
        const double decay = exponent < -745.0 ? 0.0 : std::exp(exponent);
        const double endTemperature = equilibrium + (temperature - equilibrium) * decay;
        if (std::fabs(endTemperature - temperature) <= MaxTempStepK && endTemperature >= lowT &&
            endTemperature <= highT) {
          dtSub = remaining;
          targetTemperature = endTemperature;
        } else {
          const double direction = equilibrium > temperature ? 1.0 : -1.0;
          const double limited = std::clamp(temperature + direction * MaxTempStepK, lowT, highT);
          if (limited == temperature) break;  // pinned against an external temperature limit
          const double ratio = (limited - equilibrium) / (temperature - equilibrium);
          double timeToLimit = ratio > 0.0 && ratio < 1.0 ? -std::log(ratio) / k : remaining;
          if (!(timeToLimit > 0.0) || !std::isfinite(timeToLimit)) timeToLimit = remaining;
          dtSub = std::min(remaining, timeToLimit);
          const double subExponent = -k * dtSub;
          const double subDecay = subExponent < -745.0 ? 0.0 : std::exp(subExponent);
          targetTemperature = equilibrium + (temperature - equilibrium) * subDecay;
          targetTemperature = std::clamp(targetTemperature, lowT, highT);
        }
      }
    } else {
      // No heat exchange: the heat rate is the constant net power. Convert the maximum temperature step to the
      // exact single-phase enthalpy change so energy is conserved exactly, even across a phase boundary.
      const double direction = rate > 0.0 ? 1.0 : -1.0;
      const double limited = std::clamp(temperature + direction * MaxTempStepK, lowT, highT);
      if (limited == temperature) break;
      const double enthalpyToLimit =
          massKg_ * (purePhaseEnthalpyPerKg(substance_, phase, limited) -
                     purePhaseEnthalpyPerKg(substance_, phase, temperature));
      const double timeToLimit = enthalpyToLimit / rate;
      if (!(timeToLimit > 0.0) || !std::isfinite(timeToLimit) || timeToLimit >= remaining) {
        dtSub = remaining;
        targetTemperature = std::clamp(temperature + rate * dtSub / capacity, lowT, highT);
      } else {
        dtSub = timeToLimit;
        targetTemperature = limited;
      }
    }

    if (!(dtSub > 0.0) || !std::isfinite(dtSub)) break;
    double energy = massKg_ * (purePhaseEnthalpyPerKg(substance_, phase, targetTemperature) -
                               purePhaseEnthalpyPerKg(substance_, phase, temperature));
    if (conductanceWPerK == 0.0 && dtSub == remaining) energy = rate * dtSub;
    if (!std::isfinite(energy)) break;
    enthalpyJ_ = std::clamp(enthalpyJ_ + energy, 0.0, b.hMax);
    updateFromEnthalpy();
    remaining -= dtSub;
  }
  return true;
}

}  // namespace sandbox
