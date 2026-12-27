// Deterministic procedural galaxy and planet catalog. Stateless: every value comes only from (galaxySeed, sector, body).
// No catalog entry is cached or written to disk; a save is created later only for an explicit world edit.
#pragma once

#include <cstdint>
#include <string>

namespace sandbox::universe {

struct SectorCoord {
  int32_t x = 0, y = 0, z = 0;
};

struct Atmosphere {
  float oxygen = 0.0f, nitrogen = 0.0f, co2 = 0.0f, exotic = 0.0f;
  float scatterR = 0.0f, scatterG = 0.0f, scatterB = 0.0f;
};

struct SurfacePalette {
  float rockR = 0.0f, rockG = 0.0f, rockB = 0.0f;
  float foliageR = 0.0f, foliageG = 0.0f, foliageB = 0.0f;
  float water = 0.0f;  // liquid surface fraction, 0..1
  float ice = 0.0f;    // frozen surface fraction, 0..1
};

struct StrataBands {
  double sedimentary = 0.0;  // bottom depth of the sedimentary band, metres
  double metamorphic = 0.0;
  double igneous = 0.0;
  double deepBasalt = 0.0;
};

struct OreParams {
  float copper = 0.0f, tin = 0.0f, iron = 0.0f;  // relative deposit density weights, 0..1
};

struct PlanetSpec {
  uint64_t planetSeed = 0;
  double radius = 0.0;
  float surfaceGravity = 0.0f;
  float seaLevel = 0.0f;
  float axialTiltRad = 0.0f;
  float temperatureK = 0.0f;
  Atmosphere atmosphere;
  SurfacePalette palette;
  StrataBands strata;
  OreParams ore;
  float orbitalDistanceAU = 0.0f;
};

// SplitMix64 state advance and hashing.
uint64_t splitmix64(uint64_t& state);
uint64_t splitmix64Mix(uint64_t value);

// The 64-bit planet seed is a hash of all five identity values.
uint64_t planetSeedFor(uint64_t galaxySeed, const SectorCoord& sector, uint32_t bodyIndex);

// Top-down rule chain:
// star/orbital distance -> temperature and atmosphere -> sky scattering and liquid/ice state ->
// rock/foliage palette -> terrain strata and ore parameters.
PlanetSpec makePlanetSpec(uint64_t galaxySeed, const SectorCoord& sector, uint32_t bodyIndex);
PlanetSpec makePlanetSpec(uint64_t planetSeed);
bool samePlanetSpec(const PlanetSpec& a, const PlanetSpec& b);

// Lowercase 16-digit zero-padded seed hex and the lazy delta save file name.
std::string seedHex(uint64_t seed);
std::string saveName(uint64_t seed);
std::string savePath(const std::string& savesDirectory, uint64_t seed);

}  // namespace sandbox::universe
