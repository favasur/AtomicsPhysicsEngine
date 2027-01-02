// Continuous, non-voxel clay deposits for the sandbox.
//
// Real-world clay types are described from published deposit studies. Each type stores:
//   * formation setting (parent rock and depositional environment),
//   * typical depth of the seam top below the surface (metres),
//   * typical seam thickness (metres),
//   * readable surface indicators for field prospecting without UI markers,
//   * physical parameters for the clay-forming and Pit Kiln rules.
//
// Geometry is built from deterministic smooth noise: signed thickness fields `thickness(type, x, z)` and
// `top_y(type, x, z)` heightfields. Negative signed thickness is barren ground. There are no voxel blocks,
// bitmasks or chunk ownership in this module. Coordinates are chart-local metres; heights are metres over sea.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "adapter.h"
#include "homestead_materials.h"

namespace sandbox::clay {

enum class ClayType : uint8_t {
  PrimaryKaolin = 0,       // residual/hydrothermal weathering over granite or feldspathic rock
  SedimentaryGreyBlue = 1, // floodplain, swamp and lakebed clays (including glacial lake varves)
  Fireclay = 2,            // refractory underclay beneath coal or peat seams
  RedAlluvial = 3,         // iron-rich alluvial/glacial drift terracotta clay
  Count = 4,
};
constexpr std::size_t ClayTypeCount = static_cast<std::size_t>(ClayType::Count);
inline constexpr ClayType AllClayTypes[ClayTypeCount] = {
  ClayType::PrimaryKaolin, ClayType::SedimentaryGreyBlue, ClayType::Fireclay, ClayType::RedAlluvial,
};

struct ColorRgb {
  double r = 0.5, g = 0.5, b = 0.5;
};

// Physical parameters that feed the clay-forming and Pit Kiln code directly.
struct ClayPhysicalParams {
  double defaultMoisture = 0.20;       // wet-basis water mass fraction at workable plastic state
  double tauYPa = 10000.0;             // plastic yield threshold (Pa)
  double shrinkageRate = 0.08;         // linear drying + firing shrinkage, fraction of original length
  double ironOxideFraction = 0.03;     // mass fraction Fe2O3 equivalent, drives red/buff fired colour
  double fluxFraction = 0.03;          // mass fraction alkalis/alkaline earths, lowers vitrification temperature
  ColorRgb unfiredColor;               // fresh, moist clay colour
  ColorRgb firedColor;                 // oxidized Pit Kiln fired colour
  double safePitKilnTempC = 1000.0;    // highest safe Pit Kiln temperature (C) without bloating/slumping
  double maxWallThicknessM = 0.05;     // thickest safe wall for hand-formed pieces in a Pit Kiln
};

struct SurfaceIndicators {
  const char* vegetation = "";   // plants that favour this soil and drainage
  const char* slope = "";        // landform/slope clue
  const char* waterTable = "";   // depth-to-water clue
  ColorRgb soilTint;             // readable earth colour before digging
};

struct ClayDepositType {
  ClayType type = ClayType::PrimaryKaolin;
  const char* id = "";
  const char* name = "";
  const char* parentRock = "";
  const char* depositionalEnvironment = "";
  const char* formationSetting = "";
  double depthMinM = 0.0;          // typical shallowest seam-top depth below surface
  double depthMaxM = 0.0;          // typical deepest seam-top depth below surface
  double seamThicknessMinM = 0.0;  // typical seam thickness range
  double seamThicknessMaxM = 0.0;
  SurfaceIndicators indicators;
  ClayPhysicalParams physical;
  const char* source = "";         // geological/ceramic reference for the ranges and parameters
};

// The four researched clay types, indexed by ClayType.
const ClayDepositType* clayTypes();
const ClayDepositType& clayTypeInfo(ClayType type);
const char* clayTypeName(ClayType type);
ColorRgb firingColorShift(ClayType type);  // firedColor - unfiredColor component-wise

// One continuous sampled deposit within a column.
struct ClayDepositSample {
  ClayType type = ClayType::PrimaryKaolin;
  bool present = false;
  double signedThicknessM = 0.0;   // continuous signed thickness; <= 0 means barren
  double thicknessM = 0.0;         // max(0, signedThicknessM)
  double topY = 0.0;               // seam top height over sea (continuous even when barren)
  double bottomY = 0.0;            // topY - thicknessM
  double depthBelowSurfaceM = 0.0; // surfaceY - topY, clamped at zero
  double clayFraction = 0.0;       // 0..1 continuous fraction of the seam that is clay, 0 when barren
  double moisture = 0.0;           // effective moisture from the physical default plus depth variation
  double tauYPa = 0.0;             // effective plastic yield threshold
};

struct ClayColumnSample {
  bool valid = false;
  double x = 0.0, z = 0.0;   // chart-local metres
  double groundY = 0.0;      // ground height over sea
  ClayDepositSample layers[ClayTypeCount];
  int presentCount = 0;
};

// A continuous deposit field bound to one chart. Every sample is deterministic from the world seed, the type
// and chart-local (x, z). The same point always gives the same geometry at any planet radius.
class ClayField {
 public:
  ClayField(const WorldAdapter& world, const ChartFrame& chart, uint64_t seed = 0);

  double groundY(double x, double z) const;
  // Continuous signed seam thickness in metres: positive inside a lens/stratum, zero at the edge, negative outside.
  double thickness(ClayType type, double x, double z) const;
  // Continuous seam-top heightfield in metres over sea.
  double top_y(ClayType type, double x, double z) const;
  ClayDepositSample sample(ClayType type, double x, double z) const;
  ClayColumnSample column(double x, double z) const;

  const ChartFrame& chart() const { return chart_; }
  uint64_t seed() const { return seed_; }

 private:
  const WorldAdapter* world_ = nullptr;
  ChartFrame chart_{};
  uint64_t seed_ = 0;
};

// Deterministic world-gen sampling at a planet anchor. Resolves the anchor's chart and local coordinates.
ClayColumnSample sampleClayColumn(const WorldAdapter& world, const PlanetAnchor& anchor, uint64_t seed = 0);
// Convenience: picks the strongest present clay seam in a column, or false when no seam is present.
bool sampleDominantClay(const WorldAdapter& world, const PlanetAnchor& anchor, ClayDepositSample& out,
                        uint64_t seed = 0);

// Readable surface clues for field prospecting (no UI markers required).
struct ClaySurfaceClues {
  bool valid = false;
  double slopeDeg = 0.0;
  double waterTableDepthM = 0.0;  // estimated depth below the surface
  double wetness = 0.0;           // 0..1
  double temperatureC = 15.0;
  ColorRgb soilTint;
  const char* vegetation = "";
  ClayType likelyType = ClayType::PrimaryKaolin;
  double confidence = 0.0;        // 0..1 relative clue match
  double scores[ClayTypeCount] = {};  // 0..1 clue score for each type
};

// Samples terrain slope, estimated water table, climate and tinted soil, then scores each clay type from
// its documented indicators. yearAngleRad uses the sandbox seasons convention (0 at March equinox).
ClaySurfaceClues sampleSurfaceClues(const WorldAdapter& world, const PlanetAnchor& anchor, double yearAngleRad = 0.0,
                                    uint64_t seed = 0);

// ---- Hand-forming clay: vessels, slabs, molding input and Pit Kiln checks ----

struct Vec2 {
  float x = 0.0f;
  float y = 0.0f;
};

struct Vec3 {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
};

enum class ClayFormKind : uint8_t {
  VesselShell = 0,
  HeightfieldSlab = 1
};

enum class MoldingAction : uint8_t {
  None = 0,
  PressLocal = 1,  // LMB held
  PinchRaise = 2   // RMB held
};

struct VesselRing {
  float y = 0.0f;          // Height above ground/board plane (m)
  float r_inner = 0.0f;    // Inner radius (m); 0 means closed solid base
  float r_outer = 0.04f;   // Outer radius (m)
  float seam_weld = 1.0f;  // 0 = raw unwelded coil seam, 1 = fully smoothed
};

struct VesselShell {
  static constexpr std::size_t kRingCount = 48;
  static constexpr std::size_t kAngleCount = 32;

  std::array<VesselRing, kRingCount> rings{};
  // Smooth organic asymmetry (finger dimples, pulled spouts), stored row-major [ring * kAngleCount + angle]
  std::array<float, kRingCount * kAngleCount> delta_r{};
  float initial_volume = 0.0f;  // m^3
  float moisture = 0.65f;       // 0 = bone dry, 1 = slip/mud
};

struct HeightfieldSlab {
  static constexpr std::size_t kGrid = 64;

  float half_extent = 0.22f;  // Half-width of square work board (m)
  std::array<float, kGrid * kGrid> h{};
  float initial_volume = 0.0f;  // m^3
  float moisture = 0.65f;       // 0..1
};

struct ClayMass {
  uint64_t id = 0;
  Vec3 world_pos{};
  ClayFormKind kind = ClayFormKind::VesselShell;
  VesselShell vessel{};
  HeightfieldSlab slab{};

  // Masonry mix plug-in: adobe, hempcrete and concrete slabs use the same slab molding input.
  bool masonry = false;
  homestead::WallMaterialKind wall_kind = homestead::WallMaterialKind::Adobe;
  float mix_ratio = 0.20f;
  float cure_fraction = 0.0f;
};

struct MoldingInput {
  bool toggle_mode_pressed = false;  // True on the frame 'F' is pressed
  bool pointing_at_clay = false;
  uint64_t target_clay_id = 0;

  bool lmb_held = false;  // Local press; orbit mouse while held to form pots
  bool rmb_held = false;  // Pinch wall thinner and raise height

  Vec2 cursor_board_xz{};        // Cursor projection on clay's local XZ plane (m)
  float cursor_height_y = 0.02f; // Working contact height above base (m)
  float tool_radius = 0.024f;    // Finger/thumb/rib contact radius (m)
  float pressure = 0.65f;        // 0..1 downward or pinch force
  float dt = 1.0f / 60.0f;
};

struct MoldingController {
  bool active = false;
  uint64_t active_clay_id = 0;
  MoldingAction action = MoldingAction::None;

  bool has_prev_cursor = false;
  float prev_angle_rad = 0.0f;
  float smoothed_angular_speed = 0.0f;  // rad/s around clay center axis
};

struct KilnValidation {
  bool survives_firing = false;
  bool too_thin = false;
  bool too_thick = false;
  bool unwelded_seams = false;
  bool open_floor = false;

  float min_wall_thickness_m = 0.0f;
  float max_wall_thickness_m = 0.0f;
  float min_seam_weld = 1.0f;
  float pour_height_m = 0.0f;
  float cavity_volume_m3 = 0.0f;
};

// Initializes a resting ball/lump of wet clay of exact volume (m^3).
ClayMass make_clay_lump(uint64_t id, Vec3 world_pos, float volume_m3, ClayFormKind kind, float moisture = 0.65f);

// Integrates total clay volume directly from the continuous geometry.
float compute_vessel_volume(const VesselShell& v);
float compute_slab_volume(const HeightfieldSlab& s);

// Adds a rolled clay rope onto the vessel rim and leaves an unwelded spiral seam until smoothed.
void attach_coil_to_rim(VesselShell& v, float coil_radius_m, float coil_length_m);

// Applies a smooth volume-conserving press into the 2D slab (for stamps, thumbs, or tool blanks).
void press_slab_local(HeightfieldSlab& s, Vec2 center_xz, float radius_m, float depth_m);

// Advances molding mode state and applies LMB press/rotary-throw or RMB pinch/raise.
void step_molding(MoldingController& ctrl, ClayMass& mass, const MoldingInput& in);

// Evaluates physical survival and usable cavity metrics for the Pit Kiln.
KilnValidation validate_for_pit_kiln(const ClayMass& mass, float required_cavity_m3 = 0.0f);

// ---- Masonry mixes: adobe, hempcrete and concrete bricks and pours ----

// Makes a wet masonry slab with the same continuous heightfield slab used for clay molds.
ClayMass make_masonry_lump(uint64_t id, Vec3 world_pos, float volume_m3, homestead::WallMaterialKind kind,
                           float mix_ratio, float moisture = 0.65f);

// Material properties of a masonry mass, clamped to its material's mix ratio range.
homestead::WallMaterialProps masonry_props(const ClayMass& mass);

// Advances drying (adobe), carbonation (hempcrete) or hydration (concrete) on a shaped masonry mass.
// shelter_01 is roof/eaves cover (0 = open sky, 1 = fully sheltered).
void advance_masonry_cure(ClayMass& mass, float ambient_temp_c, float rain_01, float shelter_01, double dt_seconds);

// Strips a shaped masonry slab into one 0.5 m long brick. The brick inherits moisture, cure and material mix.
// Returns false when the slab has too little mix (below 80% of a full brick volume) or is not a masonry slab.
bool cast_masonry_brick(const ClayMass& mass, homestead::Brick& out);

}  // namespace sandbox::clay
