// Local sliding snow-deformation patch for foot, ski and snowboard contacts.
//
// The patch follows the player over the planet without touching the planet terrain:
//   snow surface y = y_ground + max(0, h_snow + delta_h)
// delta_h < 0 is a carved trough, delta_h > 0 is a displaced side berm. h_snow (snow depth) is kept
// separately and comes from the caller's elevation/weather snow model. Each texel also stores compaction
// (0 = loose powder, 1 = pressed crust) for shading and contact drag. Backend-neutral C++17, no GPU code.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace sandbox::snow {

struct Vec2 {
  float x = 0.0f;
  float z = 0.0f;
};

struct Vec3 {
  float x = 0.0f;
  float y = 1.0f;
  float z = 0.0f;
};

struct SnowTexel {
  float delta_h = 0.0f;     // snow_disp: height offset in metres (< 0 trough, > 0 raised berm)
  float compaction = 0.0f;  // 0 = loose powder, 1 = packed crust
};

struct SnowShadeParams {
  float roughness_scale = 1.0f;  // packed tracks tighten specular roughness
  float glitter_scale = 1.0f;    // packed tracks catch fewer flashes
  float blue_bounce = 1.0f;      // packed tracks shift subsurface bounce cooler
};

// Geometry / contact constants.
constexpr float kGravity = 9.80665f;
constexpr float kSnowBearingFactor = 100.0f;  // calibrated so a boot sinks about a boot depth in fresh powder
constexpr float kFreshDensityKgM3 = 120.0f;
constexpr float kPackedDensityKgM3 = 450.0f;
constexpr float kIceDensityKgM3 = 900.0f;

// Contact presets tuned for deep powder and compacted tracks (metres, newtons, square metres).
constexpr float kRiderMassKg = 78.0f;
constexpr float kRiderWeightN = kRiderMassKg * kGravity;
constexpr float kFootHalfLen = 0.14f;
constexpr float kFootHalfWidth = 0.075f;
constexpr float kFootAreaM2 = 0.024f;
constexpr float kFootCreativeAreaM2 = 0.030f;
constexpr float kFootPackRatio = 0.68f;
constexpr float kSnowboardHalfLen = 0.60f;
constexpr float kSnowboardHalfWidth = 0.14f;  // 28 cm board: wide enough for the 12.5 cm texels to hold the groove
constexpr float kSnowboardAreaM2 = 0.20f;
constexpr float kSnowboardPackRatio = 0.74f;

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// Snow density from wind packing and age: fresh powder ~120 kg/m3, wind-packed crust up to ~450 kg/m3.
inline float snow_density_kg_m3(float wind_speed_mps, float age_hours) {
  if (!std::isfinite(wind_speed_mps)) wind_speed_mps = 0.0f;
  if (!std::isfinite(age_hours)) age_hours = 0.0f;
  const float wind = clamp01(std::max(0.0f, wind_speed_mps) / 18.0f);
  const float age = clamp01(std::max(0.0f, age_hours) / 72.0f);
  return lerpf(kFreshDensityKgM3, kPackedDensityKgM3, clamp01(0.65f * wind + 0.35f * age));
}

inline float contact_pressure_pa(float normal_force_n, float contact_area_m2) {
  if (!std::isfinite(normal_force_n) || !std::isfinite(contact_area_m2)) return 0.0f;
  return std::max(0.0f, normal_force_n) / std::max(contact_area_m2, 1e-4f);
}

// Support-equilibrium sink: P = F/A, bearing capacity grows with density. Clamped to snow depth so hard
// ice or thin crust stops the contact. Fresh powder lets a boot plunge; wind slab only dimples.
inline float sink_depth_m(float normal_force_n, float contact_area_m2, float density_kg_m3, float snow_depth_m) {
  if (!std::isfinite(snow_depth_m) || !(snow_depth_m > 0.0f)) return 0.0f;
  if (!std::isfinite(density_kg_m3) || density_kg_m3 >= kIceDensityKgM3) return 0.0f;
  const float rho = std::clamp(density_kg_m3, 60.0f, kPackedDensityKgM3);
  const float pressure = contact_pressure_pa(normal_force_n, contact_area_m2);
  if (!(pressure > 0.0f)) return 0.0f;
  const float sink = pressure / (kSnowBearingFactor * rho * kGravity);
  return std::clamp(sink, 0.0f, snow_depth_m);
}

// Surface height: ground height plus the snow that remains after the local deformation.
inline float surface_height(float ground_y, float snow_depth_m, float delta_h) {
  if (!std::isfinite(ground_y)) return 0.0f;
  if (!std::isfinite(snow_depth_m)) snow_depth_m = 0.0f;
  if (!std::isfinite(delta_h)) delta_h = 0.0f;
  return ground_y + std::max(0.0f, snow_depth_m + delta_h);
}

inline SnowShadeParams shade_from_compaction(float compaction) {
  const float c = clamp01(compaction);
  SnowShadeParams o;
  o.roughness_scale = 1.0f - 0.28f * c;
  o.glitter_scale = 1.0f - 0.75f * c;
  o.blue_bounce = 1.0f + 0.35f * c;
  return o;
}

constexpr std::size_t kPatchRes = 256;
using PatchGrid = std::array<SnowTexel, kPatchRes * kPatchRes>;

// Bilinear result of a contact lookup used to feed movement feel.
struct ContactSample {
  float delta_h = 0.0f;
  float compaction = 0.0f;
  float surface_offset = 0.0f;  // metres of snow above ground: max(0, h_snow + delta_h)
  float drag_factor = 0.0f;     // 0 = firm, 1 = deep untouched powder
  float speed_scale = 1.0f;     // < 1 sinks and damps, >= 1 inside a packed track
};

// IEEE 754 binary32 -> binary16, enough for RG16F upload of delta_h and compaction.
inline std::uint16_t float_to_half(float value) {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof bits);
  const std::uint32_t sign = (bits >> 16) & 0x8000u;
  const std::uint32_t raw_exp = (bits >> 23) & 0xFFu;
  std::uint32_t mant = bits & 0x7FFFFFu;
  if (raw_exp == 0xFFu) return static_cast<std::uint16_t>(sign | 0x7C00u | (mant ? 0x0200u : 0u));
  int exp = static_cast<int>(raw_exp) - 127 + 15;
  if (exp <= 0) {
    if (exp < -10) return static_cast<std::uint16_t>(sign);
    mant |= 0x800000u;
    return static_cast<std::uint16_t>(sign | (mant >> (14 - exp)));
  }
  if (exp >= 31) return static_cast<std::uint16_t>(sign | 0x7BFFu);
  mant += 0x1000u + ((mant >> 13) & 1u);
  if (mant & 0x800000u) {
    mant = 0;
    if (++exp >= 31) return static_cast<std::uint16_t>(sign | 0x7BFFu);
  }
  return static_cast<std::uint16_t>(sign | (static_cast<std::uint32_t>(exp) << 10) | (mant >> 13));
}

struct SnowTrackPatch {
  static constexpr std::size_t kRes = kPatchRes;
  float cell_size = 0.125f;  // 32 m x 32 m sliding window around the player (12.5 cm per texel)
  int origin_ix = 0;         // snapped world-tangent cell index X of local column 0
  int origin_iz = 0;         // snapped world-tangent cell index Z of local row 0
  std::array<SnowTexel, kRes * kRes> cells{};

  void clear() {
    cells.fill(SnowTexel{});
    origin_ix = origin_iz = 0;
  }

  // Scrolls the patch in whole-cell steps so existing tracks stay locked to world coordinates and never shimmer.
  void recenter(Vec2 player_xz) {
    if (!std::isfinite(player_xz.x) || !std::isfinite(player_xz.z) || !(cell_size > 0.0f)) return;
    const int new_ix = static_cast<int>(std::floor(player_xz.x / cell_size)) - static_cast<int>(kRes / 2);
    const int new_iz = static_cast<int>(std::floor(player_xz.z / cell_size)) - static_cast<int>(kRes / 2);
    const int dx = new_ix - origin_ix;
    const int dz = new_iz - origin_iz;
    if (dx == 0 && dz == 0) return;

    std::array<SnowTexel, kRes * kRes> next{};
    if (std::abs(dx) < static_cast<int>(kRes) && std::abs(dz) < static_cast<int>(kRes)) {
      for (std::size_t z = 0; z < kRes; ++z) {
        const int src_z = static_cast<int>(z) + dz;
        if (src_z < 0 || src_z >= static_cast<int>(kRes)) continue;
        for (std::size_t x = 0; x < kRes; ++x) {
          const int src_x = static_cast<int>(x) + dx;
          if (src_x < 0 || src_x >= static_cast<int>(kRes)) continue;
          next[z * kRes + x] = cells[static_cast<std::size_t>(src_z) * kRes + static_cast<std::size_t>(src_x)];
        }
      }
    }
    cells = next;
    origin_ix = new_ix;
    origin_iz = new_iz;
  }

  // Bilinear sample in world/chart metres. Outside the 32 m window the deformation is zero.
  SnowTexel sample(Vec2 world_xz) const {
    SnowTexel out{};
    if (!std::isfinite(world_xz.x) || !std::isfinite(world_xz.z) || !(cell_size > 0.0f)) return out;
    const float tx = world_xz.x / cell_size - 0.5f - static_cast<float>(origin_ix);
    const float tz = world_xz.z / cell_size - 0.5f - static_cast<float>(origin_iz);
    const float max_c = static_cast<float>(kRes - 1);
    if (tx < 0.0f || tz < 0.0f || tx > max_c || tz > max_c) return out;
    const int x0 = static_cast<int>(std::floor(tx));
    const int z0 = static_cast<int>(std::floor(tz));
    const int x1 = std::min(x0 + 1, static_cast<int>(kRes - 1));
    const int z1 = std::min(z0 + 1, static_cast<int>(kRes - 1));
    const float fx = tx - static_cast<float>(x0), fz = tz - static_cast<float>(z0);
    auto at = [&](int x, int z) -> const SnowTexel& {
      return cells[static_cast<std::size_t>(z) * kRes + static_cast<std::size_t>(x)];
    };
    const SnowTexel& a = at(x0, z0);
    const SnowTexel& b = at(x1, z0);
    const SnowTexel& c = at(x0, z1);
    const SnowTexel& d = at(x1, z1);
    const float top_dh = lerpf(a.delta_h, b.delta_h, fx), bot_dh = lerpf(c.delta_h, d.delta_h, fx);
    const float top_c = lerpf(a.compaction, b.compaction, fx), bot_c = lerpf(c.compaction, d.compaction, fx);
    out.delta_h = lerpf(top_dh, bot_dh, fz);
    out.compaction = lerpf(top_c, bot_c, fz);
    return out;
  }

  float sample_delta_h(Vec2 world_xz) const { return sample(world_xz).delta_h; }
  float sample_compaction(Vec2 world_xz) const { return sample(world_xz).compaction; }

  // Snow surface height above ground at the point: y_surface = y_ground + max(0, h_snow + delta_h).
  float sample_surface_offset(Vec2 world_xz, float snow_depth_m) const {
    return std::max(0.0f, (std::isfinite(snow_depth_m) ? snow_depth_m : 0.0f) + sample_delta_h(world_xz));
  }

  // Net signed snow volume change in the patch (m^3), for diagnostics and conservation checks.
  double total_delta_volume_m3() const {
    double sum = 0.0;
    for (const SnowTexel& t : cells) sum += static_cast<double>(t.delta_h);
    return sum * static_cast<double>(cell_size) * static_cast<double>(cell_size);
  }

  // Stamps a boot print or ski/board segment and raises compacted side berms.
  // pack_ratio is the share of carved bulk volume pushed into the berms (0.55..0.75: snow compacts).
  void stamp_step(Vec2 center_xz, Vec2 dir, float half_len, float half_width, float snow_depth_m, float sink_m,
                  float pack_ratio = 0.65f) {
    stamp_step_ex(center_xz, dir, half_len, half_width, snow_depth_m, sink_m, pack_ratio, 1.0f);
  }

  // Contact-force overload: computes sink from density and pressure, then stamps the same way.
  void stamp_contact(Vec2 center_xz, Vec2 dir, float half_len, float half_width, float snow_depth_m,
                     float normal_force_n, float contact_area_m2, float density_kg_m3, float pack_ratio = 0.65f) {
    const float sink = sink_depth_m(normal_force_n, contact_area_m2, density_kg_m3, snow_depth_m);
    if (!(sink > 1e-4f)) return;
    const float sink_frac = clamp01(sink / std::max(snow_depth_m, 1e-4f));
    const float packing = std::clamp(0.25f + 0.85f * sink_frac, 0.2f, 1.0f);
    stamp_step_ex(center_xz, dir, half_len, half_width, snow_depth_m, sink, pack_ratio, packing);
  }

  // Sweeps a ski, snowboard or dragged foot along a ground path from start_xz to end_xz. The stamp spacing is
  // smaller than the footprint so the groove stays continuous with no gaps.
  void stamp_sweep(Vec2 start_xz, Vec2 end_xz, float half_len, float half_width, float snow_depth_m, float sink_m,
                   float pack_ratio = 0.65f) {
    const float dx = end_xz.x - start_xz.x, dz = end_xz.z - start_xz.z;
    const float len = std::hypot(dx, dz);
    Vec2 dir = len > 1e-5f ? Vec2{ dx / len, dz / len } : Vec2{ 1.0f, 0.0f };
    const float spacing = std::max(cell_size * 0.75f, half_width * 0.75f);
    const int steps = std::max(1, static_cast<int>(std::ceil(len / std::max(spacing, 1e-3f))));
    for (int i = 0; i <= steps; ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(steps);
      const Vec2 c{ lerpf(start_xz.x, end_xz.x, t), lerpf(start_xz.z, end_xz.z, t) };
      stamp_step_ex(c, dir, half_len, half_width, snow_depth_m, sink_m, pack_ratio, 1.0f);
    }
  }

  // Snowfall fills and softens tracks: delta_h relaxes by exp(-snowfall_rate * dt). Compaction fades slower.
  void relax_snowfall(float dt, float snowfall_rate_mps) {
    if (!std::isfinite(dt) || !(dt > 0.0f) || !std::isfinite(snowfall_rate_mps) || !(snowfall_rate_mps > 0.0f)) return;
    const float rate = clamp01(snowfall_rate_mps);
    const float k_h = std::exp(-rate * dt);
    const float k_c = std::exp(-0.15f * rate * dt);
    for (SnowTexel& t : cells) {
      t.delta_h *= k_h;
      t.compaction *= k_c;
      if (std::fabs(t.delta_h) < 1e-6f) t.delta_h = 0.0f;
      if (t.compaction < 1e-5f) t.compaction = 0.0f;
    }
  }

  // Writes the patch as RG16F (2 uint16 per texel, row-major, x fastest): R = delta_h, G = compaction.
  // out must hold kRes * kRes * 2 values.
  void write_rg16f(std::uint16_t* out) const {
    if (!out) return;
    for (std::size_t i = 0; i < cells.size(); ++i) {
      const float dh = std::clamp(cells[i].delta_h, -1.0f, 1.0f);
      const float c = clamp01(cells[i].compaction);
      out[2 * i] = float_to_half(dh);
      out[2 * i + 1] = float_to_half(c);
    }
  }

  // Samples surface deformation, compaction and movement feel under a foot/board at a world point.
  ContactSample sample_contact(Vec2 world_xz, float snow_depth_m, float normal_force_n = 780.0f,
                               float contact_area_m2 = 0.025f, float density_kg_m3 = 180.0f) const {
    ContactSample o{};
    const SnowTexel t = sample(world_xz);
    o.delta_h = t.delta_h;
    o.compaction = t.compaction;
    const float sd = std::isfinite(snow_depth_m) ? std::max(0.0f, snow_depth_m) : 0.0f;
    o.surface_offset = std::max(0.0f, sd + t.delta_h);
    if (!(sd > 1e-4f)) return o;
    const float sink = sink_depth_m(normal_force_n, contact_area_m2, density_kg_m3, sd);
    const float sink_frac = clamp01(sink / sd);
    const float packed = clamp01(t.compaction);
    const float loose = 1.0f - packed;
    const float cover = clamp01(o.surface_offset / sd);
    o.drag_factor = std::clamp(0.10f + cover * (0.35f + 0.65f * sink_frac) * loose + 0.15f * sink_frac, 0.0f, 1.5f);
    o.speed_scale = std::clamp(1.0f - 0.38f * o.drag_factor + 0.14f * packed, 0.50f, 1.08f);
    return o;
  }

 private:
  void stamp_step_ex(Vec2 center_xz, Vec2 dir, float half_len, float half_width, float snow_depth_m, float sink_m,
                     float pack_ratio, float compaction_gain) {
    if (!std::isfinite(center_xz.x) || !std::isfinite(center_xz.z) || !std::isfinite(dir.x) || !std::isfinite(dir.z) ||
        !(cell_size > 0.0f))
      return;
    half_len = std::max(0.0f, std::isfinite(half_len) ? half_len : 0.0f);
    half_width = std::max(0.0f, std::isfinite(half_width) ? half_width : 0.0f);
    const float depth = std::isfinite(snow_depth_m) ? std::max(0.0f, snow_depth_m) : 0.0f;
    const float target_sink = std::clamp(std::isfinite(sink_m) ? sink_m : 0.0f, 0.0f, depth);
    if (!(target_sink > 1e-4f)) return;

    const float len = std::max(1e-4f, std::hypot(dir.x, dir.z));
    const Vec2 fwd{ dir.x / len, dir.z / len };
    const Vec2 right{ -fwd.z, fwd.x };

    const float berm_width = std::max(cell_size * 1.5f, half_width * 0.9f);
    const float bound = half_len + half_width + berm_width;
    const float cell_area = cell_size * cell_size;

    const int min_x = std::max(0, static_cast<int>(std::floor((center_xz.x - bound) / cell_size)) - origin_ix);
    const int max_x = std::min(static_cast<int>(kRes) - 1,
                               static_cast<int>(std::ceil((center_xz.x + bound) / cell_size)) - origin_ix);
    const int min_z = std::max(0, static_cast<int>(std::floor((center_xz.z - bound) / cell_size)) - origin_iz);
    const int max_z = std::min(static_cast<int>(kRes) - 1,
                               static_cast<int>(std::ceil((center_xz.z + bound) / cell_size)) - origin_iz);
    if (min_x > max_x || min_z > max_z) return;

    auto capsule_sdf = [&](float px, float pz) {
      const float rx = px - center_xz.x;
      const float rz = pz - center_xz.z;
      const float along = std::clamp(rx * fwd.x + rz * fwd.z, -half_len, half_len);
      const float across = rx * right.x + rz * right.z;
      const float excess_along = (rx * fwd.x + rz * fwd.z) - along;
      return std::hypot(excess_along, across) - half_width;
    };
    auto forward_weight = [&](float px, float pz) {
      const float rx = px - center_xz.x;
      const float rz = pz - center_xz.z;
      const float along = std::clamp(rx * fwd.x + rz * fwd.z, -half_len, half_len);
      const float ex = rx - fwd.x * along, ez = rz - fwd.z * along;
      const float el = std::hypot(ex, ez);
      return el > 1e-5f ? std::max(0.0f, (ex * fwd.x + ez * fwd.z) / el) : 0.0f;
    };
    auto berm_weight = [&](float px, float pz, float d) {
      const float u = std::clamp(d / berm_width, 0.0f, 1.0f);
      return std::sin(3.14159265358979323846f * u) * (1.0f + 0.34f * forward_weight(px, pz));
    };

    float displaced_vol = 0.0f;
    float berm_weight_sum = 0.0f;
    for (int z = min_z; z <= max_z; ++z) {
      const float pz = (static_cast<float>(origin_iz + z) + 0.5f) * cell_size;
      for (int x = min_x; x <= max_x; ++x) {
        const float px = (static_cast<float>(origin_ix + x) + 0.5f) * cell_size;
        const float d = capsule_sdf(px, pz);
        SnowTexel& cell = cells[static_cast<std::size_t>(z) * kRes + static_cast<std::size_t>(x)];

        if (d < 0.0f) {
          const float t = std::clamp(-d / std::max(half_width, 1e-4f), 0.0f, 1.0f);
          const float desired = -target_sink * (0.5f - 0.5f * std::cos(3.14159265358979323846f * t));
          if (desired < cell.delta_h) {
            displaced_vol += (cell.delta_h - desired) * cell_area;
            cell.delta_h = desired;
          }
          cell.compaction = std::max(cell.compaction, clamp01(1.6f * t * compaction_gain));
        } else if (d < berm_width) {
          berm_weight_sum += berm_weight(px, pz, d);
        }
      }
    }

    if (!(displaced_vol > 0.0f) || !(berm_weight_sum > 1e-6f)) return;
    const float berm_vol = displaced_vol * std::clamp(pack_ratio, 0.0f, 1.0f);

    for (int z = min_z; z <= max_z; ++z) {
      const float pz = (static_cast<float>(origin_iz + z) + 0.5f) * cell_size;
      for (int x = min_x; x <= max_x; ++x) {
        const float px = (static_cast<float>(origin_ix + x) + 0.5f) * cell_size;
        const float d = capsule_sdf(px, pz);
        if (d >= 0.0f && d < berm_width) {
          const float u = d / berm_width;
          const float w = berm_weight(px, pz, d) / berm_weight_sum;
          SnowTexel& cell = cells[static_cast<std::size_t>(z) * kRes + static_cast<std::size_t>(x)];
          cell.delta_h += (berm_vol * w) / cell_area;
          cell.compaction =
              std::max(cell.compaction, clamp01(0.35f * std::sin(3.14159265358979323846f * u) * compaction_gain));
        }
      }
    }
  }
};

// Perturbed snow-surface normal from finite differences of h_snow + delta_h. Local tangent frame: x east, y up,
// z south. snow_depth_at is sampled at each offset point, so sloping snowpacks perturb the normal too.
template <class SnowDepthFn>
inline Vec3 surface_normal(const SnowTrackPatch& patch, Vec2 world_xz, SnowDepthFn&& snow_depth_at) {
  const float e = std::max(patch.cell_size, 1e-3f);
  auto height = [&](float x, float z) {
    const Vec2 q{ x, z };
    const float sd = snow_depth_at(q);
    return std::max(0.0f, (std::isfinite(sd) ? sd : 0.0f) + patch.sample_delta_h(q));
  };
  const float gx = (height(world_xz.x + e, world_xz.z) - height(world_xz.x - e, world_xz.z)) / (2.0f * e);
  const float gz = (height(world_xz.x, world_xz.z + e) - height(world_xz.x, world_xz.z - e)) / (2.0f * e);
  const float inv = 1.0f / std::sqrt(gx * gx + 1.0f + gz * gz);
  return Vec3{ -gx * inv, inv, -gz * inv };
}

inline Vec3 surface_normal(const SnowTrackPatch& patch, Vec2 world_xz, float snow_depth_m) {
  return surface_normal(patch, world_xz, [snow_depth_m](Vec2) { return snow_depth_m; });
}

}  // namespace sandbox::snow
