// Building materials for the homestead: wattle-and-daub, adobe, hempcrete and concrete.
//
// All values are headless and deterministic. The heat-loss formula uses linear HDR-safe float math so an
// enclosure solver can plug wall thickness, moisture and binder cure state straight into indoor temperature.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sandbox::homestead {

enum class WallMaterialKind : uint8_t {
  WattleAndDaub = 0,
  Adobe = 1,
  Hempcrete = 2,
  Concrete = 3
};

struct WallMaterialProps {
  WallMaterialKind kind = WallMaterialKind::Adobe;
  float dry_density_kg_m3 = 1600.0f;
  float conductivity_w_mk = 0.55f;     // Lower insulates better
  float specific_heat_j_kgk = 950.0f;  // Drives volumetric thermal mass (rho * cp)
  float vapor_breathability = 0.45f;   // 0 = vapor tight, 1 = fast humidity buffering
  float rain_erosion_rate = 0.25f;     // Unrendered surface loss per hour of heavy rain
  float load_bearing_factor = 1.0f;    // 0 = requires timber frame for roof loads
  float cure_days_full = 7.0f;         // Sun-drying (adobe) or lime carbonation (hempcrete)
};

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

inline const char* wall_material_name(WallMaterialKind kind) {
  switch (kind) {
    case WallMaterialKind::WattleAndDaub: return "wattle and daub";
    case WallMaterialKind::Adobe: return "adobe";
    case WallMaterialKind::Hempcrete: return "hempcrete";
    case WallMaterialKind::Concrete: return "concrete";
    default: return "none";
  }
}

inline WallMaterialProps make_wall_material(WallMaterialKind kind, float mix_ratio) {
  const float f = std::clamp(mix_ratio, 0.0f, 0.35f);
  switch (kind) {
    case WallMaterialKind::Adobe:
      return WallMaterialProps{
        WallMaterialKind::Adobe,
        1700.0f - 1100.0f * f,      // Lighter as straw fraction rises
        0.55f - 0.65f * f,          // Straw cuts conductivity toward ~0.32 W/(m*K)
        960.0f,
        0.45f,
        0.35f * (1.0f - 0.5f * f),  // Needs eaves or plaster in storms
        1.0f,                       // Self-supporting thick masonry
        6.0f                        // Sun-dry time before full strength
      };
    case WallMaterialKind::Hempcrete:
      return WallMaterialProps{
        WallMaterialKind::Hempcrete,
        330.0f,
        0.075f,  // High insulation around timber posts
        1400.0f,
        0.90f,   // Strong indoor humidity buffering
        0.08f,   // Lime-bound matrix resists washout once cured
        0.0f,    // Non-load-bearing timber infill
        28.0f    // Gradual lime carbonation curve
      };
    case WallMaterialKind::Concrete: {
      const float agg = std::clamp(mix_ratio, 0.45f, 0.70f);
      return WallMaterialProps{
        WallMaterialKind::Concrete,
        2150.0f + 350.0f * agg,  // ~2,360 kg/m^3 at 0.60 aggregate
        1.30f + 0.90f * agg,     // ~1.84 W/(m*K); stone aggregate conducts faster
        960.0f,                  // J/(kg*K)
        0.06f,                   // Low vapor breathability; traps indoor humidity
        0.005f,                  // Negligible rain erosion once hydrated
        1.4f,                    // Carries heavy roofs, hearths, and retaining loads
        28.0f                    // Hydraulic cure curve to full strength
      };
    }
    default:
      return WallMaterialProps{
        WallMaterialKind::WattleAndDaub,
        1250.0f,
        0.42f,
        920.0f,
        0.50f,
        0.45f,
        0.15f,
        3.0f
      };
  }
}

// Effective heat flux (W/m^2) across a wall span of given thickness (m), rising while damp.
inline float wall_heat_loss_w_m2(const WallMaterialProps& mat, float thickness_m, float moisture_01,
                                 float delta_temp_k) {
  const float wet_multiplier = 1.0f + 1.8f * clamp01(moisture_01);
  const float k_eff = mat.conductivity_w_mk * wet_multiplier;
  const float safe_t = std::max(thickness_m, 0.05f);
  return (k_eff / safe_t) * delta_temp_k;
}

inline float wall_heat_capacity_j_m2k(const WallMaterialProps& mat, float thickness_m) {
  return mat.dry_density_kg_m3 * mat.specific_heat_j_kgk * std::max(thickness_m, 0.05f);
}

inline float wall_r_value_m2k_w(const WallMaterialProps& mat, float thickness_m, float moisture_01) {
  const float k_eff = mat.conductivity_w_mk * (1.0f + 1.8f * clamp01(moisture_01));
  return std::max(thickness_m, 0.05f) / std::max(k_eff, 1e-6f);
}

// ---- Bricks: every masonry brick is 0.5 m long ----
inline constexpr float BrickLengthM = 0.5f;
inline constexpr float BrickWidthM = 0.20f;
inline constexpr float BrickHeightM = 0.10f;
inline constexpr float BrickVolumeM3 = BrickLengthM * BrickWidthM * BrickHeightM;

// Weathering state shared by bricks and wall spans: moisture (0..1), binder cure (0..1), surface loss (0..1).
inline void advance_masonry_weather(WallMaterialKind kind, const WallMaterialProps& material, float& moisture,
                                    float& cure_fraction, float& rain_erosion, float ambient_temp_c, float rain_01,
                                    float shelter_01, float plaster_01, double dt_seconds) {
  if (!(dt_seconds > 0.0) || !std::isfinite(dt_seconds)) return;
  const float days = static_cast<float>(dt_seconds / 86400.0);
  const float hours = static_cast<float>(dt_seconds / 3600.0);
  const float temp = std::clamp((ambient_temp_c + 5.0f) / 20.0f, 0.0f, 1.5f);
  const float cover = 1.0f - 0.80f * clamp01(shelter_01);
  const float plaster = 1.0f - 0.90f * clamp01(plaster_01);
  const float exposure = clamp01(rain_01) * cover * plaster;

  // Wetting and drying speeds depend on the material.
  float dry_target = 0.03f;
  if (kind == WallMaterialKind::Hempcrete) dry_target = 0.08f;
  else if (kind == WallMaterialKind::Concrete) dry_target = 0.22f;
  float target = dry_target;
  if (exposure > 0.001f) {
    const float absorb = kind == WallMaterialKind::Adobe || kind == WallMaterialKind::WattleAndDaub ? 0.85f
                         : kind == WallMaterialKind::Hempcrete                                        ? 0.55f
                                                                                                      : 0.18f;
    target = std::min(1.0f, target + exposure * absorb);
  }
  const float dry_rate = ((kind == WallMaterialKind::Adobe || kind == WallMaterialKind::WattleAndDaub) ? 0.65f : 0.25f) *
                         (0.35f + temp);
  const float alpha = 1.0f - std::exp(-dry_rate * days);
  moisture = std::clamp(moisture + (target - moisture) * alpha, 0.0f, 1.0f);

  // Adobe and daub harden as they dry; hempcrete carbonates while breathing; concrete hydrates with water.
  float factor = 0.0f;
  switch (kind) {
    case WallMaterialKind::Adobe:
    case WallMaterialKind::WattleAndDaub:
      factor = std::clamp((0.55f - moisture) / 0.45f, 0.0f, 1.0f);
      break;
    case WallMaterialKind::Hempcrete:
      factor = std::clamp(1.0f - std::fabs(moisture - 0.45f) / 0.55f, 0.20f, 1.0f);
      break;
    case WallMaterialKind::Concrete:
      factor = std::clamp(0.25f + moisture / 0.35f, 0.25f, 1.0f);
      break;
  }
  const float full_seconds = std::max(0.05f, material.cure_days_full) * 86400.0f;
  cure_fraction = std::clamp(cure_fraction + static_cast<float>(dt_seconds) / full_seconds * factor * temp, 0.0f, 1.0f);

  // Heavy rain wears unrendered faces. Cured material and plaster resist it.
  if (exposure > 0.001f) {
    const float cure_protect = 1.0f - 0.75f * cure_fraction;
    const float erode = material.rain_erosion_rate * exposure * 0.05f * hours * cure_protect * plaster;
    rain_erosion = std::clamp(rain_erosion + erode, 0.0f, 1.0f);
  }
}

struct Brick {
  WallMaterialProps material{};
  float length_m = BrickLengthM;
  float width_m = BrickWidthM;
  float height_m = BrickHeightM;
  float moisture = 0.25f;
  float cure_fraction = 0.0f;
  float rain_erosion = 0.0f;
};

inline Brick make_brick(WallMaterialKind kind, float mix_ratio, float moisture = 0.25f, float cure_fraction = 0.0f) {
  Brick b;
  b.material = make_wall_material(kind, mix_ratio);
  b.moisture = clamp01(moisture);
  b.cure_fraction = clamp01(cure_fraction);
  return b;
}

inline float brick_volume_m3(const Brick& b) { return b.length_m * b.width_m * b.height_m; }

inline float brick_dry_mass_kg(const Brick& b) { return b.material.dry_density_kg_m3 * brick_volume_m3(b); }

inline float brick_strength_fraction(const Brick& b) {
  return clamp01(b.cure_fraction) * (1.0f - clamp01(b.rain_erosion));
}

inline void advance_brick_cure(Brick& b, float ambient_temp_c, float rain_01, float shelter_01, double dt_seconds) {
  advance_masonry_weather(b.material.kind, b.material, b.moisture, b.cure_fraction, b.rain_erosion, ambient_temp_c,
                          rain_01, shelter_01, 0.0f, dt_seconds);
}

// ---- A wall span for an enclosure microclimate solver ----
struct WallState {
  WallMaterialProps material{};
  float thickness_m = 0.30f;
  float moisture = 0.30f;
  float cure_fraction = 0.0f;
  float rain_erosion = 0.0f;
  float plaster = 0.0f;  // 0 = bare, 1 = lime or tempered-clay render
};

inline WallState make_wall_state(WallMaterialKind kind, float mix_ratio, float thickness_m, float moisture = 0.30f) {
  WallState wall;
  wall.material = make_wall_material(kind, mix_ratio);
  wall.thickness_m = std::max(thickness_m, 0.05f);
  wall.moisture = clamp01(moisture);
  return wall;
}

// Wall thickness, moisture and binder cure state set the heat loss directly.
inline float wall_heat_loss_state_w_m2(const WallState& wall, float delta_temp_k) {
  const float m = clamp01(wall.moisture) * (1.0f - 0.25f * clamp01(wall.cure_fraction));
  return wall_heat_loss_w_m2(wall.material, wall.thickness_m, m, delta_temp_k);
}

inline void advance_wall_state(WallState& wall, float ambient_temp_c, float rain_01, float shelter_01,
                               double dt_seconds) {
  advance_masonry_weather(wall.material.kind, wall.material, wall.moisture, wall.cure_fraction, wall.rain_erosion,
                          ambient_temp_c, rain_01, shelter_01, wall.plaster, dt_seconds);
}

// ---- Indoor microclimate: room air temperature from the wall span ----

struct RoomClimate {
  float air_temp_c = 18.0f;
  float volume_m3 = 48.0f;
  float wall_area_m2 = 30.0f;          // Envelope area that uses this wall state
  float air_changes_per_hour = 0.5f;  // Ventilation and draught leakage
  float heating_w = 0.0f;             // Hearth or heater output
  float solar_gain_w = 0.0f;          // Sun through windows or an open door
  float extra_loss_w_per_k = 0.0f;    // Windows, roof and thermal bridges not in the wall area
  float wall_mass_share = 0.25f;      // 0..1 part of wall heat capacity that follows room air
};

inline float room_air_heat_capacity_j_k(const RoomClimate& room) {
  constexpr float kAirDensity = 1.2f;        // kg/m^3
  constexpr float kAirSpecificHeat = 1005.0f;  // J/(kg*K)
  return kAirDensity * kAirSpecificHeat * std::max(room.volume_m3, 0.1f);
}

inline float room_wall_heat_loss_coeff_w_k(const RoomClimate& room, const WallState& wall) {
  // wall_heat_loss_state_w_m2 uses wall thickness, moisture and binder cure through the WallState.
  const float per_m2 = wall_heat_loss_state_w_m2(wall, 1.0f);
  return std::max(0.0f, room.wall_area_m2) * std::max(0.0f, per_m2);
}

inline float room_ventilation_loss_coeff_w_k(const RoomClimate& room) {
  constexpr float kAirDensity = 1.2f;
  constexpr float kAirSpecificHeat = 1005.0f;
  const float ach = std::clamp(room.air_changes_per_hour, 0.0f, 60.0f);
  return kAirDensity * kAirSpecificHeat * std::max(room.volume_m3, 0.0f) * ach / 3600.0f;
}

inline float room_effective_heat_capacity_j_k(const RoomClimate& room, const WallState& wall) {
  const float air = room_air_heat_capacity_j_k(room);
  const float wall_mass = wall_heat_capacity_j_m2k(wall.material, wall.thickness_m) *
                          std::max(0.0f, room.wall_area_m2) * clamp01(room.wall_mass_share);
  return std::max(air + wall_mass, 1.0f);
}

// Advances room temperature over dt_seconds. The step is exponential, so it is stable for long or short steps.
// Wall thickness, moisture and cure state set the loss coefficient, and wall mass slows the change.
inline void step_indoor_microclimate(RoomClimate& room, const WallState& wall, float outside_temp_c,
                                     double dt_seconds) {
  if (!(dt_seconds > 0.0) || !std::isfinite(dt_seconds)) return;
  if (!std::isfinite(room.air_temp_c)) room.air_temp_c = outside_temp_c;
  const float dt = static_cast<float>(std::min(dt_seconds, 86400.0 * 365.0));
  const float capacity = room_effective_heat_capacity_j_k(room, wall);
  const float loss = room_wall_heat_loss_coeff_w_k(room, wall) + room_ventilation_loss_coeff_w_k(room) +
                     std::max(0.0f, room.extra_loss_w_per_k);
  const float gain = std::max(0.0f, room.heating_w) + std::max(0.0f, room.solar_gain_w);

  float next = room.air_temp_c;
  if (loss <= 1e-6f) {
    next += gain * dt / capacity;
  } else {
    const float equilibrium = outside_temp_c + gain / loss;
    const float tau = capacity / loss;
    const float alpha = 1.0f - std::exp(-dt / std::max(tau, 1e-3f));
    next += (equilibrium - next) * alpha;
  }
  room.air_temp_c = std::clamp(next, -60.0f, 80.0f);
}

// ---- Limestone deposits: natural settings that build mineable carbonate rock ----
// Most limestone forms in clear, warm, shallow shelf seas and carbonate platforms in low latitudes
// (about 40 degrees of the equator or less), away from muddy river mouths: reefs, ooid shoals, lime
// muds and shell beds. Tufa and travertine also precipitate at freshwater springs and lake shores.
enum class LimestoneKind : uint8_t {
  ShelfGrainstone = 0,
  ReefTalus,
  LagoonalMud,
  TufaTravertine,
  Count
};

struct LimestoneDepositType {
  LimestoneKind kind = LimestoneKind::ShelfGrainstone;
  const char* id = "";
  const char* name = "";
  const char* setting = "";
  float maxAbsLatDeg = 40.0f;
  float minHeightM = 0.8f;
  float maxHeightM = 38.0f;
  float maxSlopeDeg = 16.0f;
};

inline const LimestoneDepositType* limestoneDepositTypes() {
  static const LimestoneDepositType T[static_cast<int>(LimestoneKind::Count)] = {
      { LimestoneKind::ShelfGrainstone, "shelf_grainstone", "Shelf limestone",
        "Warm shallow carbonate shelf or platform, away from river mud", 40.0f, 0.8f, 38.0f, 16.0f },
      { LimestoneKind::ReefTalus, "reef_talus", "Reef limestone",
        "Warm shallow reef and fore-reef talus on a shelf edge", 35.0f, 0.8f, 25.0f, 18.0f },
      { LimestoneKind::LagoonalMud, "lagoonal_lime_mud", "Lime mudstone",
        "Quiet shallow lagoon or tidal flat behind a carbonate shoal", 40.0f, 0.6f, 20.0f, 10.0f },
      { LimestoneKind::TufaTravertine, "tufa_travertine", "Tufa limestone",
        "Freshwater spring, lake shore or marsh where calcite precipitates", 60.0f, 0.4f, 12.0f, 14.0f },
  };
  return T;
}

inline const LimestoneDepositType& limestoneDepositType(LimestoneKind kind) {
  const int k = std::clamp(int(kind), 0, int(LimestoneKind::Count) - 1);
  return limestoneDepositTypes()[k];
}

}  // namespace sandbox::homestead
