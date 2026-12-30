#include "universe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sandbox::universe {
namespace {

constexpr uint64_t kGolden = 0x9e3779b97f4a7c15ull;
constexpr uint64_t kBodySalt = 0xd6e8feb86659fd93ull;
constexpr uint64_t kSectorSalt = 0xa0761d6478bd642full;

uint64_t mixOne(uint64_t value) {
  uint64_t z = value + kGolden;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

struct Stream {
  uint64_t state;
  explicit Stream(uint64_t seed) : state(seed) {}
  uint64_t next() { return splitmix64(state); }
  double unit() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
  double range(double lo, double hi) { return lo + (hi - lo) * unit(); }
  double symmetric() { return unit() * 2.0 - 1.0; }
};

float clamp01(double v) { return static_cast<float>(std::clamp(v, 0.0, 1.0)); }

void normalizeGas(Atmosphere& a) {
  double sum = std::max(0.0, double(a.oxygen)) + std::max(0.0, double(a.nitrogen)) + std::max(0.0, double(a.co2)) +
               std::max(0.0, double(a.exotic));
  if (!(sum > 1e-9)) {
    a.oxygen = 0.0f;
    a.nitrogen = 1.0f;
    a.co2 = 0.0f;
    a.exotic = 0.0f;
    return;
  }
  a.oxygen = static_cast<float>(std::max(0.0, double(a.oxygen)) / sum);
  a.nitrogen = static_cast<float>(std::max(0.0, double(a.nitrogen)) / sum);
  a.co2 = static_cast<float>(std::max(0.0, double(a.co2)) / sum);
  a.exotic = static_cast<float>(std::max(0.0, double(a.exotic)) / sum);
}

}  // namespace

uint64_t splitmix64(uint64_t& state) {
  state += kGolden;
  uint64_t z = state;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

uint64_t splitmix64Mix(uint64_t value) { return mixOne(value); }

uint64_t planetSeedFor(uint64_t galaxySeed, const SectorCoord& sector, uint32_t bodyIndex) {
  uint64_t h = mixOne(galaxySeed ^ kSectorSalt);
  h = mixOne(h ^ (static_cast<uint64_t>(static_cast<uint32_t>(sector.x)) * 0x9e3779b97f4a7c15ull));
  h = mixOne(h ^ (static_cast<uint64_t>(static_cast<uint32_t>(sector.y)) * 0xc2b2ae3d27d4eb4full));
  h = mixOne(h ^ (static_cast<uint64_t>(static_cast<uint32_t>(sector.z)) * 0x165667b19e3779f9ull));
  h = mixOne(h ^ (static_cast<uint64_t>(bodyIndex) * kBodySalt));
  return h;
}

PlanetSpec makePlanetSpec(uint64_t planetSeed) {
  PlanetSpec spec{};  // value-initialize: no uninitialized padding bytes in the returned struct
  spec.planetSeed = planetSeed;
  Stream s(mixOne(planetSeed ^ 0x6a09e667f3bcc909ull));

  // 1. Star and orbital distance.
  const double orbitRoll = s.unit();
  const double orbitAU = 0.22 + 4.2 * orbitRoll * orbitRoll;
  spec.orbitalDistanceAU = static_cast<float>(orbitAU);
  const double luminosity = s.range(0.55, 1.65);
  const double equilibrium = 278.0 * std::pow(luminosity, 0.25) / std::sqrt(std::max(orbitAU, 0.2));
  const double greenhouse = s.range(-28.0, 62.0);
  const double tempK = std::clamp(equilibrium + greenhouse, 38.0, 520.0);
  spec.temperatureK = static_cast<float>(tempK);

  // 2. Atmosphere gas mix is constrained by temperature and orbit.
  const double cold = std::clamp((230.0 - tempK) / 160.0, 0.0, 1.0);
  const double hot = std::clamp((tempK - 310.0) / 160.0, 0.0, 1.0);
  Atmosphere a;
  a.oxygen = s.range(0.02, 0.32) * std::clamp((tempK - 190.0) / 110.0, 0.0, 1.0) * (1.0 - 0.75 * hot);
  a.nitrogen = s.range(0.26, 0.78) * (1.0 - 0.45 * hot);
  a.co2 = s.range(0.02, 0.30) + 0.35 * hot + 0.18 * cold;
  a.exotic = s.range(0.0, 0.16) + 0.40 * cold;
  normalizeGas(a);

  // 3. Sky scattering and liquid/ice state come from the gas mix and temperature.
  const double rayleigh = 0.55 + 0.45 * a.nitrogen + 0.25 * a.oxygen;
  a.scatterR = clamp01(0.18 + 0.44 * a.co2 + 0.12 * s.unit() + 0.22 * hot);
  a.scatterG = clamp01(0.17 + 0.42 * a.oxygen + 0.12 * a.nitrogen * rayleigh);
  a.scatterB = clamp01(0.14 + 0.68 * a.nitrogen + 0.25 * a.exotic);
  spec.atmosphere = a;
  const double liquid = std::clamp((tempK - 235.0) / 85.0, 0.0, 1.0) * std::clamp(0.35 + 0.65 * (a.nitrogen + a.co2), 0.0, 1.0);
  spec.palette.water = static_cast<float>(std::clamp(liquid, 0.0, 1.0));
  spec.palette.ice = static_cast<float>(std::clamp(1.0 - (tempK - 210.0) / 95.0, 0.0, 1.0));
  spec.seaLevel = static_cast<float>(std::clamp((s.unit() - 0.35) * 2.0, -1.0, 1.0));

  // 4. Rock and foliage palettes follow temperature, atmosphere and liquid state.
  const double rockWarm = std::clamp((tempK - 200.0) / 260.0, 0.0, 1.0);
  const double rockTint = s.range(-0.14, 0.14);
  spec.palette.rockR = clamp01(0.24 + 0.34 * rockWarm + rockTint + 0.10 * a.co2);
  spec.palette.rockG = clamp01(0.23 + 0.23 * rockWarm + rockTint * 0.6 + 0.12 * a.nitrogen);
  spec.palette.rockB = clamp01(0.20 + 0.12 * (1.0 - rockWarm) + 0.18 * spec.palette.ice - rockTint * 0.4);
  const double foliageTemp = std::clamp(1.0 - std::fabs(tempK - 292.0) / 150.0, 0.0, 1.0);
  const double foliageDry = std::clamp((305.0 - tempK) / 100.0, 0.0, 1.0);
  spec.palette.foliageR = clamp01(0.20 + 0.38 * foliageDry + 0.20 * (1.0 - foliageTemp) + 0.10 * a.co2);
  spec.palette.foliageG = clamp01(0.26 + 0.34 * foliageTemp + 0.12 * a.nitrogen);
  spec.palette.foliageB = clamp01(0.14 + 0.20 * foliageTemp - 0.08 * foliageDry + 0.12 * a.exotic);

  // 5. Terrain strata and ore parameters are the last stage of the chain.
  const double scale = s.range(0.72, 1.38);
  spec.radius = 120000.0 + 780000.0 * (0.35 + 0.65 * s.unit()) * scale;
  spec.radius = std::clamp(spec.radius, 120000.0, 1200000.0);
  spec.surfaceGravity = static_cast<float>(std::clamp(3.2 + 7.8 * s.unit() + 0.45 * (spec.radius / 600000.0), 2.0, 18.0));
  spec.axialTiltRad = static_cast<float>(s.range(0.0, 0.62));
  spec.strata.sedimentary = s.range(18.0, 62.0) * (1.0 + 0.15 * (1.0 - spec.palette.ice));
  spec.strata.metamorphic = spec.strata.sedimentary + s.range(42.0, 138.0);
  spec.strata.igneous = spec.strata.metamorphic + s.range(90.0, 270.0);
  spec.strata.deepBasalt = spec.strata.igneous + s.range(140.0, 420.0);
  const double metal = std::clamp(0.55 + 0.35 * (a.exotic + a.co2) + 0.20 * s.symmetric(), 0.15, 1.0);
  spec.ore.copper = clamp01(metal * s.range(0.35, 1.0));
  spec.ore.tin = clamp01(metal * s.range(0.25, 1.0));
  spec.ore.iron = clamp01(metal * s.range(0.40, 1.0));
  return spec;
}

PlanetSpec makePlanetSpec(uint64_t galaxySeed, const SectorCoord& sector, uint32_t bodyIndex) {
  return makePlanetSpec(planetSeedFor(galaxySeed, sector, bodyIndex));
}

bool samePlanetSpec(const PlanetSpec& a, const PlanetSpec& b) {
  return a.planetSeed == b.planetSeed && a.radius == b.radius && a.surfaceGravity == b.surfaceGravity &&
         a.seaLevel == b.seaLevel && a.axialTiltRad == b.axialTiltRad && a.temperatureK == b.temperatureK &&
         a.atmosphere.oxygen == b.atmosphere.oxygen && a.atmosphere.nitrogen == b.atmosphere.nitrogen &&
         a.atmosphere.co2 == b.atmosphere.co2 && a.atmosphere.exotic == b.atmosphere.exotic &&
         a.atmosphere.scatterR == b.atmosphere.scatterR && a.atmosphere.scatterG == b.atmosphere.scatterG &&
         a.atmosphere.scatterB == b.atmosphere.scatterB && a.palette.rockR == b.palette.rockR &&
         a.palette.rockG == b.palette.rockG && a.palette.rockB == b.palette.rockB &&
         a.palette.foliageR == b.palette.foliageR && a.palette.foliageG == b.palette.foliageG &&
         a.palette.foliageB == b.palette.foliageB && a.palette.water == b.palette.water &&
         a.palette.ice == b.palette.ice && a.strata.sedimentary == b.strata.sedimentary &&
         a.strata.metamorphic == b.strata.metamorphic && a.strata.igneous == b.strata.igneous &&
         a.strata.deepBasalt == b.strata.deepBasalt && a.ore.copper == b.ore.copper && a.ore.tin == b.ore.tin &&
         a.ore.iron == b.ore.iron && a.orbitalDistanceAU == b.orbitalDistanceAU;
}

std::string seedHex(uint64_t seed) {
  char b[17];
  std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(seed));
  return std::string(b);
}

std::string saveName(uint64_t seed) { return "world_" + seedHex(seed) + ".bin"; }

std::string savePath(const std::string& savesDirectory, uint64_t seed) {
  if (savesDirectory.empty()) return saveName(seed);
  const char last = savesDirectory.back();
  if (last == '/' || last == '\\') return savesDirectory + saveName(seed);
  return savesDirectory + "/" + saveName(seed);
}

}  // namespace sandbox::universe
