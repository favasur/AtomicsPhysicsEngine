// Headless planetary interior model: radial shells, a precomputed hydrostatic profile, temperature, mantle plumes
// and phase state. It reads the planet radius from a WorldAdapter and never stores a literal world radius.
// Crust queries delegate to geology.h so shallow rock strata and ore discs stay the same as deep geology queries.
#pragma once

#include <cstdint>
#include <vector>

#include "adapter.h"
#include "geology.h"

namespace sandbox {

// Body presets. The fractions below are normalized radius fractions x = r / R, never metres.
enum class BodyPreset : uint8_t { MainPlanet = 0, Moon, Rime, Ember };

// Physical uses the real radius with normal G. EarthAnalogue scales gravity and pressure by 6371000 / R so a
// small body can keep Earth-like interior pressure and gravity at the same normalized radius.
enum class InteriorMode : uint8_t { Physical = 0, EarthAnalogue };

// Radial layer identifiers, ordered from the outside inward.
enum class InteriorLayer : uint8_t { Crust = 0, UpperMantle, LowerMantle, OuterCore, InnerCore };

enum class InteriorPhase : uint8_t { Solid = 0, PartialMelt, Liquid };

// One interior sample at a unit direction and a depth below the local surface.
struct InteriorSample {
  InteriorLayer layer = InteriorLayer::Crust;
  double densityKgM3 = 0;
  double pressurePa = 0;
  double gravityMps2 = 0;
  double temperatureK = 0;
  double meltFraction = 0;  // 0 solid .. 1 liquid
  InteriorPhase phase = InteriorPhase::Solid;
  // Crust geology fields. Inside the crust they match geology::sampleAt at the same (n, depth).
  RockType rock = RockType::Sedimentary;
  OreType ore = OreType::None;
  double oreRichness = 0;
  double radiusM = 0;           // actual radius of this sample from the globe middle
  double normalizedRadius = 1;  // x = r / R
};

const char* interiorLayerName(InteriorLayer layer);
const char* interiorPhaseName(InteriorPhase phase);
BodyPreset bodyPresetForBody(int body);

class PlanetaryInterior {
 public:
  // The world provides body() and radius(). Depth is measured below the local surface (depth 0 is r = R).
  // EarthAnalogue is the default because the 600 km main planet needs Earth-like interior pressures.
  explicit PlanetaryInterior(const WorldAdapter& world, InteriorMode mode = InteriorMode::EarthAnalogue);
  PlanetaryInterior(const WorldAdapter& world, BodyPreset preset, InteriorMode mode = InteriorMode::EarthAnalogue);

  // Reuses a precomputed profile for the same body, radius, and mode. Gameplay code should use this instead of
  // building a new 384-shell profile every frame.
  static const PlanetaryInterior& cached(int body, double radius, InteriorMode mode);
  static const PlanetaryInterior& cached(const WorldAdapter& world, InteriorMode mode = InteriorMode::EarthAnalogue);

  // Precomputed profile accessors.
  double radiusM() const { return radius_; }
  BodyPreset preset() const { return preset_; }
  InteriorMode mode() const { return mode_; }
  double earthAnalogueScale() const { return scale_; }
  int shellCount() const { return static_cast<int>(shells_.size()); }
  double centerGravity() const { return 0.0; }
  double centerPressurePa() const { return centerPressure_; }

  // O(1) or O(log shellCount) query. Hydrostatic integration runs only at construction.
  InteriorSample sampleInterior(const D3& n, double depth) const;

 private:
  struct Shell {
    double xLo = 0, xHi = 0, xCenter = 0;
    double radiusCenter = 0;
    double densityKgM3 = 0;
    double gravityMps2 = 0;
    double pressurePa = 0;
    double temperatureK = 0;
  };

  void build();

  const WorldAdapter* world_ = nullptr;
  BodyPreset preset_ = BodyPreset::MainPlanet;
  InteriorMode mode_ = InteriorMode::EarthAnalogue;
  double radius_ = 0;
  double scale_ = 1;
  double centerPressure_ = 0;
  double centerTemperature_ = 0;
  double surfaceGravity_ = 0;
  std::vector<Shell> shells_;
};

}  // namespace sandbox
