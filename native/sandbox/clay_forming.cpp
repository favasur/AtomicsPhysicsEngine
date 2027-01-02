#include "clay_forming.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "seasons.h"

namespace sandbox::clay {
namespace {

constexpr double Pi = 3.14159265358979323846;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double smoothStep(double a, double b, double x) {
  const double t = clamp01((x - a) / (b - a));
  return t * t * (3.0 - 2.0 * t);
}

ColorRgb mixColor(ColorRgb a, ColorRgb b, double t) {
  t = clamp01(t);
  return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

// Deterministic integer hash and smooth value noise, used as continuous fields in chart-local metres.
uint64_t mixBits(uint64_t x) {
  x ^= x >> 30;
  x *= 0xbf58476d1ce4e5b9ull;
  x ^= x >> 27;
  x *= 0x94d049bb133111ebull;
  x ^= x >> 31;
  return x;
}

uint64_t seedFor(uint64_t seed, uint64_t type) {
  return mixBits(seed ^ (0x9e3779b97f4a7c15ull * (type + 1)));
}

double hash2(uint64_t seed, int x, int z) {
  const uint64_t a = mixBits(seed + static_cast<uint64_t>(x) * 0x1f123bb5ull);
  const uint64_t b = mixBits(a ^ (static_cast<uint64_t>(z) * 0x5f356495ull));
  return static_cast<double>(b >> 11) * (1.0 / 9007199254740992.0);  // 0..1
}

double valueNoise(double x, double z, uint64_t seed) {
  const double fx = std::floor(x), fz = std::floor(z);
  const int ix = static_cast<int>(fx), iz = static_cast<int>(fz);
  const double tx = x - fx, tz = z - fz;
  const double ux = tx * tx * (3.0 - 2.0 * tx), uz = tz * tz * (3.0 - 2.0 * tz);
  const double a = hash2(seed, ix, iz), b = hash2(seed, ix + 1, iz);
  const double c = hash2(seed, ix, iz + 1), d = hash2(seed, ix + 1, iz + 1);
  return (a + (b - a) * ux) * (1.0 - uz) + (c + (d - c) * ux) * uz;
}

double fbm(double x, double z, uint64_t seed, int octaves = 3) {
  double sum = 0.0, amp = 0.5, freq = 1.0, norm = 0.0;
  for (int i = 0; i < octaves; i++) {
    sum += amp * valueNoise(x * freq, z * freq, mixBits(seed + static_cast<uint64_t>(i) * 977ull));
    norm += amp;
    amp *= 0.5;
    freq *= 2.03;
  }
  return norm > 0.0 ? sum / norm : 0.0;
}

struct FieldShape {
  double wavelengthM = 90.0;
  double anisotropy = 1.0;  // > 1 stretches lenses along x
  double threshold = 0.50;
  double maxThicknessM = 10.0;
  double negativeScaleM = 1.2;
  double depthBiasM = 1.5;
  double depthSpanM = 3.0;
};

FieldShape shapeFor(ClayType type) {
  switch (type) {
    case ClayType::PrimaryKaolin:
      // Residual weathering mantles: broad hill-top lenses, thin overburden, thick saprolite core.
      return { 165.0, 1.20, 0.47, 10.0, 1.6, 0.2, 6.0 };
    case ClayType::SedimentaryGreyBlue:
      // Floodplain/swamp/lakebed sheets: wide, smooth and shallow, with broad seam thickness.
      return { 210.0, 0.82, 0.43, 12.0, 1.1, 0.1, 4.0 };
    case ClayType::Fireclay:
      // Narrow palaeosol underclays: thin, discontinuous strips beneath coal/peat measures.
      return { 95.0, 2.20, 0.56, 2.5, 0.8, 0.4, 28.0 };
    case ClayType::RedAlluvial:
      // Riverbanks and glacial drift sheets: broad, modest thickness, close to the surface.
      return { 145.0, 0.95, 0.44, 8.0, 1.2, 0.1, 3.5 };
    default:
      return {};
  }
}

uint64_t typeIndexOf(ClayType type) { return static_cast<uint64_t>(type); }

bool validClayType(ClayType type) {
  return static_cast<unsigned>(type) < static_cast<unsigned>(ClayType::Count);
}

}  // namespace

const ClayDepositType* clayTypes() {
  static const ClayDepositType types[ClayTypeCount] = {
    {
      ClayType::PrimaryKaolin,
      "primary_kaolin",
      "Primary kaolin",
      "Granite, granodiorite, feldspar-rich gneiss or feldspar dykes",
      "Residual in-situ weathering mantle and hydrothermal alteration",
      "Acid rainwater and hydrothermal fluids leach feldspars to kaolinite over granite; quartz and mica "
      "remain as grit. Deposits form bleached, lens-shaped saprolite pockets under a thin soil/laterite cap.",
      0.0, 8.0, 1.5, 10.0,
      { "Lichen, heather, stunted spruce/pine and bracken on leached, poorly fertile ground",
        "Gentle to steep rounded granite tors and hill shoulders; residual caps and weathered outcrops",
        "Well-drained ridge or upper slope; water table usually 4-12 m down, seeps only at slope breaks",
        { 0.80, 0.79, 0.74 } },
      { 0.20, 12000.0, 0.09, 0.012, 0.015, { 0.78, 0.76, 0.70 }, { 0.93, 0.91, 0.85 }, 1250.0, 0.06 },
      "Nagar Parkar kaolin study (thickness 1.5-10 m, overburden ~2.1 m, firing shrinkage 6-13% at 1360 C); "
      "Czechoslovak kaolin deposits (exploitable thickness 7-13 m); USGS Bulletin 1091 (residual clay)."
    },
    {
      ClayType::SedimentaryGreyBlue,
      "sedimentary_grey_blue",
      "Sedimentary grey-blue clay",
      "Weathered upland sediment transported into quiet water; glacial rock flour in lake basins",
      "Floodplains, swamps, lakebeds and glacial lake varves",
      "Fine silt and clay settle from slow or standing water. Fresh clay is dark blue-grey; exposure to air "
      "oxidizes iron and turns it yellow-buff. Lakebeds are laminated/varved; floodplain seams are lens-shaped.",
      0.1, 6.0, 1.0, 12.0,
      { "Reeds, sedge, willow, alder and marsh grasses on wet floodplain or lake margin",
        "Nearly flat floodplain, swamp hollow, oxbow or lakebed; low relief and poor drainage",
        "Shallow water table, commonly 0-2 m below the surface; seasonal standing water and gleying",
        { 0.34, 0.38, 0.41 } },
      { 0.28, 8000.0, 0.11, 0.060, 0.040, { 0.28, 0.32, 0.36 }, { 0.62, 0.42, 0.24 }, 1050.0, 0.05 },
      "USGS Bulletin 678 (dark blue-gray fresh, yellow oxidized, laminated glacial clay); GSI Palai report "
      "(water of plasticity 10.9-24.1%, fired shrinkage 6.2-7.4%); Alberta clay ceramic property tables."
    },
    {
      ClayType::Fireclay,
      "fireclay_underclay",
      "Fireclay / refractory underclay",
      "Ancient coal-measure mudstone/seat earth weathered in place over coal or peat",
      "Rooted palaeosol directly beneath coal or peat seams",
      "A seatearth palaeosol formed under peat swamps; roots and Stigmaria rootlets penetrate the clay. "
      "Usually pale grey/buff with dark carbon and iron mottles, hard and semi-plastic, thin but refractory.",
      0.5, 35.0, 0.3, 2.5,
      { "Ferns, horsetails and coal-measure flora; dark organic-rich soil above the seam",
        "Rolling coal-measure ground, stream cuttings and old shallow pit spoil heaps",
        "Moderate water table, 2-8 m down; iron-stained seeps along the underlying seam",
        { 0.48, 0.45, 0.40 } },
      { 0.18, 18000.0, 0.065, 0.025, 0.020, { 0.55, 0.52, 0.46 }, { 0.78, 0.70, 0.58 }, 1350.0, 0.08 },
      "British Geological Survey fireclay mineral dossiers (typically <1 m, rarely >3 m; Passage Group up to "
      "5-6 m; rootlets, kaolinite-illite, refractory); USGS Professional Paper 1306; USGS Bulletin 1363."
    },
    {
      ClayType::RedAlluvial,
      "red_alluvial_terracotta",
      "Common red / terracotta alluvial clay",
      "Iron-bearing river silt, glacial drift and weathered rock debris",
      "Riverbanks, overbank flood deposits, glacial drift and lake basins",
      "Iron oxides coat fine particles and pigment the clay red-brown. Deposits are near-surface, stony at the "
      "base, and fire to warm terracotta/earthenware colours; good for pots, tiles and bricks.",
      0.0, 4.0, 1.0, 8.0,
      { "Willow, bramble, meadow grasses, horsetail and riverside herbs on iron-rich soil",
        "River cutbanks, terrace slopes, glacial drift mounds and gentle enclosed hollows",
        "Variable water table, 1-6 m down; iron-stained seepage at riverbanks and gravel contacts",
        { 0.52, 0.29, 0.20 } },
      { 0.24, 10000.0, 0.10, 0.095, 0.045, { 0.45, 0.22, 0.13 }, { 0.72, 0.30, 0.16 }, 1000.0, 0.045 },
      "BC Minfile 092GSE024 and Nova Scotia OFR 02-01 (drift/lake clay); TRB 945 (clay shrinkage and plasticity); "
      "earthenware firing 950-1100 C, dry shrinkage ~4-8.5%."
    },
  };
  return types;
}

const ClayDepositType& clayTypeInfo(ClayType type) {
  if (!validClayType(type)) return clayTypes()[0];
  return clayTypes()[static_cast<std::size_t>(type)];
}

const char* clayTypeName(ClayType type) {
  if (!validClayType(type)) return "none";
  return clayTypeInfo(type).name;
}

ColorRgb firingColorShift(ClayType type) {
  const ClayPhysicalParams& p = clayTypeInfo(type).physical;
  return { p.firedColor.r - p.unfiredColor.r, p.firedColor.g - p.unfiredColor.g, p.firedColor.b - p.unfiredColor.b };
}

ClayField::ClayField(const WorldAdapter& world, const ChartFrame& chart, uint64_t seed)
    : world_(&world), chart_(chart), seed_(seed) {}

double ClayField::groundY(double x, double z) const {
  if (world_ == nullptr) return 0.0;
  const PlanetAnchor a = world_->anchorAt(chart_, x, z, 0.0);
  const PlanetAnchor flat{ a.nx, a.ny, a.nz, 0.0 };
  const double g = world_->groundHeight(flat);
  return std::isfinite(g) ? g : 0.0;
}

double ClayField::top_y(ClayType type, double x, double z) const {
  if (!validClayType(type)) return groundY(x, z);
  const FieldShape shape = shapeFor(type);
  const uint64_t typeSeed = seedFor(seed_, typeIndexOf(type));
  const double wx = x / shape.wavelengthM, wz = z / shape.wavelengthM;
  // Top of the seam follows a broad, gentle burial-depth field.
  const double d = fbm(wx * 0.70 + 11.3, wz * 0.70 - 4.7, mixBits(typeSeed ^ 0x51ed270bull), 2);
  const double depth = shape.depthBiasM + shape.depthSpanM * clamp01(d);
  return groundY(x, z) - depth;
}

double ClayField::thickness(ClayType type, double x, double z) const {
  if (!validClayType(type)) return 0.0;
  const FieldShape shape = shapeFor(type);
  const uint64_t typeSeed = seedFor(seed_, typeIndexOf(type));
  const double wx = (x / shape.wavelengthM) * shape.anisotropy + 3.1 * typeIndexOf(type);
  const double wz = z / shape.wavelengthM;
  // Two scales: broad lens/stratum shape plus smaller continuous seams. Noise is in [0, 1].
  const double broad = fbm(wx, wz, mixBits(typeSeed ^ 0x6a09e667ull), 3);
  const double detail = valueNoise(wx * 3.7, wz * 3.7, mixBits(typeSeed ^ 0xbb67ae85ull)) - 0.5;
  const double raw = clamp01(broad * 0.86 + 0.14 * (0.5 + detail));
  const double delta = raw - shape.threshold;
  if (delta > 0.0) {
    const double full = std::max(1e-6, 1.0 - shape.threshold);
    const double t = clamp01(delta / full);
    // Smooth growth from the pinch-out edge to the full typical seam thickness.
    return shape.maxThicknessM * t * t * (3.0 - 2.0 * t);
  }
  return -shape.negativeScaleM * std::min(1.0, -delta / std::max(1e-6, shape.threshold));
}

ClayDepositSample ClayField::sample(ClayType type, double x, double z) const {
  ClayDepositSample out;
  out.type = type;
  if (!validClayType(type)) return out;
  const ClayDepositType& info = clayTypeInfo(type);
  const double surface = groundY(x, z);
  const double signedT = thickness(type, x, z);
  const double top = top_y(type, x, z);
  out.signedThicknessM = signedT;
  out.present = signedT > 0.0;
  out.thicknessM = out.present ? signedT : 0.0;
  out.topY = top;
  out.bottomY = top - out.thicknessM;
  out.depthBelowSurfaceM = std::max(0.0, surface - top);
  out.clayFraction = out.present ? clamp01(out.thicknessM / std::max(0.25, info.seamThicknessMinM)) : 0.0;
  // Moisture is highest near the water table; deeper clay is slightly drier.
  const double depthMix = smoothStep(0.0, 30.0, out.depthBelowSurfaceM);
  out.moisture = info.physical.defaultMoisture * (1.04 - 0.12 * depthMix);
  out.tauYPa = info.physical.tauYPa * (1.0 + 0.14 * depthMix);
  return out;
}

ClayColumnSample ClayField::column(double x, double z) const {
  ClayColumnSample out;
  if (world_ == nullptr) return out;
  out.valid = true;
  out.x = x;
  out.z = z;
  out.groundY = groundY(x, z);
  out.presentCount = 0;
  for (std::size_t i = 0; i < ClayTypeCount; i++) {
    out.layers[i] = sample(AllClayTypes[i], x, z);
    if (out.layers[i].present) out.presentCount++;
  }
  return out;
}

ClayColumnSample sampleClayColumn(const WorldAdapter& world, const PlanetAnchor& anchor, uint64_t seed) {
  const ChartFrame chart = world.chartOf(anchor);
  const LocalPoint local = world.toLocal(anchor);
  ClayField field(world, chart, seed);
  return field.column(local.x, local.z);
}

bool sampleDominantClay(const WorldAdapter& world, const PlanetAnchor& anchor, ClayDepositSample& out, uint64_t seed) {
  const ClayColumnSample col = sampleClayColumn(world, anchor, seed);
  if (!col.valid || col.presentCount == 0) return false;
  const ClayDepositSample* best = nullptr;
  for (const ClayDepositSample& layer : col.layers)
    if (layer.present && (best == nullptr || layer.thicknessM > best->thicknessM)) best = &layer;
  if (best == nullptr) return false;
  out = *best;
  return true;
}

ClaySurfaceClues sampleSurfaceClues(const WorldAdapter& world, const PlanetAnchor& anchor, double yearAngleRad,
                                    uint64_t seed) {
  ClaySurfaceClues out;
  const ChartFrame chart = world.chartOf(anchor);
  const LocalPoint local = world.toLocal(anchor);
  const double x = local.x, z = local.z;
  ClayField field(world, chart, seed);
  const double g = field.groundY(x, z);
  const double gx = field.groundY(x + 1.0, z), gxm = field.groundY(x - 1.0, z);
  const double gz = field.groundY(x, z + 1.0), gzm = field.groundY(x, z - 1.0);
  const double sx = 0.5 * (gx - gxm), sz = 0.5 * (gz - gzm);
  out.slopeDeg = std::atan(std::sqrt(sx * sx + sz * sz)) * 180.0 / Pi;

  const PlanetAnchor flat{ anchor.nx, anchor.ny, anchor.nz, 0.0 };
  const double waterNoise = fbm(x / 110.0 + 9.7, z / 110.0 - 2.1, mixBits(seed ^ 0x3c6ef372ull), 2);
  // Low coastal ground and floodplains have a shallow water table; ridges are well drained.
  const double coastal = 1.0 - smoothStep(2.0, 45.0, g);
  double waterDepth = 1.0 + 7.0 * clamp01(waterNoise) - 1.4 * coastal - std::min(2.5, out.slopeDeg * 0.10);
  waterDepth = std::clamp(waterDepth, 0.35, 9.0);
  out.waterTableDepthM = waterDepth;
  out.wetness = clamp01((8.0 - waterDepth) / 7.0);

  // Temperature follows latitude and season; strip-axis coordinate is +Z as in sandbox seasons.
  const double len = std::sqrt(anchor.nx * anchor.nx + anchor.ny * anchor.ny + anchor.nz * anchor.nz);
  const double sinLat = len > 0.0 ? anchor.nz / len : 0.0;
  const double seasonal = seasons::T_EQUATOR_C - seasons::T_LATITUDE_C * sinLat * sinLat +
                          seasons::T_SEASON_C * sinLat * std::sin(yearAngleRad - seasons::THERMAL_LAG_RAD);
  out.temperatureC = seasonal - seasons::LAPSE_C_PER_M * std::max(0.0, g);
  out.temperatureC = std::clamp(out.temperatureC, -45.0, 50.0);

  // Soil tint reads the shallowest clay that is near the surface, mixed with local earth noise.
  ColorRgb earth{ 0.34 + 0.06 * clamp01(waterNoise), 0.29 + 0.04 * clamp01(waterNoise), 0.21 };
  ColorRgb tinted = earth;
  double tintedWeight = 0.35;
  for (std::size_t i = 0; i < ClayTypeCount; i++) {
    const ClayDepositSample s = field.sample(AllClayTypes[i], x, z);
    if (!s.present) continue;
    const double nearSurface = 1.0 - smoothStep(1.0, 12.0, s.depthBelowSurfaceM);
    const double w = 0.10 + 0.75 * nearSurface * clamp01(s.thicknessM / 4.0);
    const ColorRgb c = clayTypeInfo(AllClayTypes[i]).indicators.soilTint;
    tinted = { tinted.r + c.r * w, tinted.g + c.g * w, tinted.b + c.b * w };
    tintedWeight += w;
  }
  out.soilTint = { tinted.r / tintedWeight, tinted.g / tintedWeight, tinted.b / tintedWeight };

  const bool cold = out.temperatureC < 4.0;
  const bool dry = out.wetness < 0.32;
  if (cold) out.vegetation = "lichen, heather and stunted conifers on thin soil";
  else if (out.wetness > 0.68 && out.slopeDeg < 14.0) out.vegetation = "reeds, sedge, willow and marsh grasses";
  else if (out.wetness > 0.52 && out.slopeDeg < 10.0) out.vegetation = "meadow grasses, alder and hazel";
  else if (dry) out.vegetation = "scrub, sparse grass and dry-tolerant herbs";
  else if (out.slopeDeg > 18.0) out.vegetation = "bracken, heather and scattered pine on rocky slope";
  else out.vegetation = "mixed grass, fern and low scrub";

  // Score each clay from slope, drainage, temperature and soil tint. Scores are relative and deterministic.
  auto colorDistance = [](ColorRgb a, ColorRgb b) {
    const double dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
    return std::sqrt(dr * dr + dg * dg + db * db);
  };
  const double lowland = 1.0 - smoothStep(10.0, 25.0, out.slopeDeg);
  const double moderateSlope = 1.0 - smoothStep(2.0, 9.0, std::fabs(out.slopeDeg - 16.0));
  const double warm = smoothStep(2.0, 14.0, out.temperatureC);
  for (std::size_t i = 0; i < ClayTypeCount; i++) {
    const ClayDepositType& info = clayTypes()[i];
    double score = 0.0;
    const double colorMatch = 1.0 - clamp01(colorDistance(out.soilTint, info.indicators.soilTint) / 0.65);
    switch (info.type) {
      case ClayType::PrimaryKaolin:
        score = 0.42 * moderateSlope + 0.22 * (1.0 - clamp01(out.wetness * 0.9)) + 0.12 * warm +
                0.24 * colorMatch;
        break;
      case ClayType::SedimentaryGreyBlue:
        score = 0.36 * lowland + 0.34 * smoothStep(0.35, 0.9, out.wetness) + 0.10 * (1.0 - clamp01((out.waterTableDepthM - 3.0) / 5.0)) +
                0.20 * colorMatch;
        break;
      case ClayType::Fireclay:
        score = 0.24 * moderateSlope + 0.20 * lowland + 0.18 * (1.0 - clamp01(std::fabs(out.temperatureC - 12.0) / 28.0)) +
                0.38 * colorMatch;
        break;
      case ClayType::RedAlluvial:
        score = 0.28 * lowland + 0.22 * smoothStep(0.15, 0.65, out.wetness) + 0.14 * warm + 0.36 * colorMatch;
        break;
      default: break;
    }
    out.scores[i] = clamp01(score);
  }
  int best = 0;
  for (int i = 1; i < static_cast<int>(ClayTypeCount); i++)
    if (out.scores[i] > out.scores[best]) best = i;
  out.likelyType = AllClayTypes[best];
  // Confidence is the gap between the best and second-best clue match, mapped to 0..1.
  double second = 0.0;
  for (int i = 0; i < static_cast<int>(ClayTypeCount); i++)
    if (i != best) second = std::max(second, out.scores[i]);
  out.confidence = clamp01(0.55 * out.scores[best] + 0.45 * std::max(0.0, out.scores[best] - second));
  out.valid = true;
  return out;
}

// ---- Hand-forming clay: vessels, slabs, molding input and Pit Kiln checks ----

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

float clampf(float x, float lo, float hi) {
  return std::max(lo, std::min(hi, x));
}

float wrap_angle_delta(float d) {
  while (d > kPi) d -= kTwoPi;
  while (d < -kPi) d += kTwoPi;
  return d;
}

// Smooth C1 cosine bell kernel on [0, radius]
float cosine_kernel(float dist, float radius) {
  if (dist >= radius || radius <= 1e-6f) return 0.0f;
  const float u = dist / radius;
  return 0.5f * (1.0f + std::cos(kPi * u));
}

float yield_factor(float moisture, float pressure) {
  // Wetter clay yields easily; drier clay requires firmer pressure before flowing permanently.
  const float tau_y = 0.08f + 0.35f * (1.0f - clampf(moisture, 0.0f, 1.0f));
  if (pressure <= tau_y) return 0.12f;  // Slight elastic spring-back
  return clampf((pressure - tau_y) / (1.0f - tau_y), 0.12f, 1.0f);
}

void renormalize_vessel_volume(VesselShell& v) {
  const float cur = compute_vessel_volume(v);
  if (cur <= 1e-9f || v.initial_volume <= 1e-9f) return;
  // Uniform radial thickness scale preserving floor closure and ring heights
  const float scale = std::cbrt(v.initial_volume / cur);
  for (auto& ring : v.rings) {
    ring.y *= scale;
    ring.r_inner *= scale;
    ring.r_outer *= scale;
  }
  for (auto& d : v.delta_r) {
    d *= scale;
  }
}

void renormalize_slab_volume(HeightfieldSlab& s) {
  const float cur = compute_slab_volume(s);
  if (cur <= 1e-9f || s.initial_volume <= 1e-9f) return;
  const float scale = s.initial_volume / cur;
  for (auto& cell : s.h) {
    cell *= scale;
  }
}

void apply_vessel_lmb(VesselShell& v, float cursor_r, float cursor_theta, float cursor_y, float tool_radius, float flow,
                      float angular_speed, float dt) {
  // Rotating the mouse around the center axis while holding LMB spreads the contact
  // smoothly around all angles, opening and throwing symmetric pot walls.
  const float rotary_blend = clampf(std::fabs(angular_speed) / 2.2f, 0.0f, 1.0f);
  const float max_y = std::max(v.rings.back().y, 0.02f);
  const float target_y = clampf(cursor_y, 0.0f, max_y);

  for (std::size_t i = 0; i < VesselShell::kRingCount; ++i) {
    VesselRing& ring = v.rings[i];
    const float wy = cosine_kernel(std::fabs(ring.y - target_y), tool_radius * 1.45f);
    if (wy <= 0.0f) continue;

    const float press = flow * wy * dt * 0.09f;

    // Pressing near the center opens the vessel cavity and pushes displaced clay outward.
    if (rotary_blend > 0.15f || cursor_r <= ring.r_inner + tool_radius) {
      const float r_in_old = ring.r_inner;
      const float r_out_old = ring.r_outer;
      const float cross_area = std::max(1e-6f, r_out_old * r_out_old - r_in_old * r_in_old);

      // Keep bottom rings closed so the pot holds liquid/grain.
      if (i >= 4) {
        const float open_amount = press * (0.35f + 0.65f * rotary_blend);
        ring.r_inner = std::min(r_in_old + open_amount, 0.24f);
        // Conserve ring cross-sectional area: r_out^2 - r_in^2 = const
        ring.r_outer = std::sqrt(ring.r_inner * ring.r_inner + cross_area);
      } else {
        // Pressing the floor spreads the base slightly wider while conserving thickness
        ring.r_outer = std::min(r_out_old + press * 0.25f, 0.24f);
      }

      // Dragging around the circumference also welds coil seams smooth.
      ring.seam_weld = clampf(ring.seam_weld + wy * (0.4f + rotary_blend) * dt * 1.8f, 0.0f, 1.0f);
    }

    // Local dimple/indentation when pressing slowly at a specific angle
    const float local_weight = (1.0f - rotary_blend) * wy;
    if (local_weight > 0.001f) {
      for (std::size_t a = 0; a < VesselShell::kAngleCount; ++a) {
        const float theta = (kTwoPi * static_cast<float>(a)) / static_cast<float>(VesselShell::kAngleCount);
        const float dtheta = std::fabs(wrap_angle_delta(theta - cursor_theta));
        const float arc_dist = dtheta * std::max(ring.r_outer, 0.025f);
        const float wa = cosine_kernel(arc_dist, tool_radius * 1.25f);
        if (wa > 0.0f) {
          float& dr = v.delta_r[i * VesselShell::kAngleCount + a];
          dr = clampf(dr - local_weight * wa * flow * dt * 0.035f, -0.025f, 0.035f);
        }
      }
    }
  }

  renormalize_vessel_volume(v);
}

void apply_vessel_rmb_pinch_raise(VesselShell& v, float cursor_y, float tool_radius, float flow, float dt) {
  // Pinching squeezes wall thickness thinner and converts the displaced ring volume
  // into upward wall height (dy > 0) for all rings at and above the pinch zone.
  const float max_y = std::max(v.rings.back().y, 0.02f);
  const float target_y = clampf(cursor_y, 0.008f, max_y);
  constexpr float kMinWall = 0.0045f;  // 4.5 mm physical floor before tearing

  float cumulative_dy = 0.0f;
  for (std::size_t i = 0; i < VesselShell::kRingCount; ++i) {
    VesselRing& ring = v.rings[i];
    ring.y += cumulative_dy;

    if (i < 4) continue;  // Keep base disc intact

    const float wy = cosine_kernel(std::fabs(ring.y - target_y), tool_radius * 1.6f);
    if (wy <= 0.0f) continue;

    const float wall = std::max(0.0f, ring.r_outer - ring.r_inner);
    if (wall > kMinWall) {
      const float squeeze = std::min(wall - kMinWall, flow * wy * dt * 0.028f);
      const float r_mid = 0.5f * (ring.r_inner + ring.r_outer);
      const float new_wall = wall - squeeze;

      ring.r_inner = std::max(0.004f, r_mid - 0.5f * new_wall);
      ring.r_outer = ring.r_inner + new_wall;

      // Volume conservation: thinning wall by (squeeze / wall) raises this band proportionally
      const float band_h =
          (i + 1 < VesselShell::kRingCount) ? std::max(0.002f, v.rings[i + 1].y - ring.y) : 0.004f;
      cumulative_dy += band_h * (squeeze / wall) * 0.85f;
    }

    // Pinching between wet fingers also blends coil seams
    ring.seam_weld = clampf(ring.seam_weld + wy * dt * 1.4f, 0.0f, 1.0f);
  }

  renormalize_vessel_volume(v);
}

}  // namespace

ClayMass make_clay_lump(uint64_t id, Vec3 world_pos, float volume_m3, ClayFormKind kind, float moisture) {
  ClayMass mass{};
  mass.id = id;
  mass.world_pos = world_pos;
  mass.kind = kind;

  const float safe_vol = std::max(volume_m3, 1e-5f);

  if (kind == ClayFormKind::VesselShell) {
    mass.vessel.moisture = clampf(moisture, 0.0f, 1.0f);
    mass.vessel.initial_volume = safe_vol;
    mass.vessel.delta_r.fill(0.0f);

    // Start as a slightly flattened resting dome/mound of wet clay
    const float r_eq = std::cbrt((3.0f * safe_vol) / (4.0f * kPi));
    const float h_total = r_eq * 1.15f;
    for (std::size_t i = 0; i < VesselShell::kRingCount; ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(VesselShell::kRingCount - 1);
      const float dome = std::sqrt(std::max(0.02f, 1.0f - std::pow(2.0f * t - 0.8f, 2.0f)));
      mass.vessel.rings[i].y = t * h_total;
      mass.vessel.rings[i].r_inner = 0.0f;
      mass.vessel.rings[i].r_outer = std::max(0.012f, r_eq * 1.18f * dome);
      mass.vessel.rings[i].seam_weld = 1.0f;
    }
    renormalize_vessel_volume(mass.vessel);
  } else {
    mass.slab.moisture = clampf(moisture, 0.0f, 1.0f);
    mass.slab.initial_volume = safe_vol;
    mass.slab.h.fill(0.0f);

    const float cell_size = (2.0f * mass.slab.half_extent) / static_cast<float>(HeightfieldSlab::kGrid);
    const float pad_radius =
        std::clamp(std::sqrt(safe_vol / (kPi * 0.022f)), 0.04f, mass.slab.half_extent * 0.85f);
    for (std::size_t z = 0; z < HeightfieldSlab::kGrid; ++z) {
      const float pz = -mass.slab.half_extent + (static_cast<float>(z) + 0.5f) * cell_size;
      for (std::size_t x = 0; x < HeightfieldSlab::kGrid; ++x) {
        const float px = -mass.slab.half_extent + (static_cast<float>(x) + 0.5f) * cell_size;
        const float dist = std::hypot(px, pz);
        mass.slab.h[z * HeightfieldSlab::kGrid + x] = 0.024f * cosine_kernel(dist, pad_radius);
      }
    }
    renormalize_slab_volume(mass.slab);
  }

  return mass;
}

float compute_vessel_volume(const VesselShell& v) {
  float vol = 0.0f;
  for (std::size_t i = 0; i + 1 < VesselShell::kRingCount; ++i) {
    const VesselRing& a = v.rings[i];
    const VesselRing& b = v.rings[i + 1];
    const float dy = std::max(0.0f, b.y - a.y);
    const float area_a = kPi * std::max(0.0f, a.r_outer * a.r_outer - a.r_inner * a.r_inner);
    const float area_b = kPi * std::max(0.0f, b.r_outer * b.r_outer - b.r_inner * b.r_inner);
    vol += 0.5f * (area_a + area_b) * dy;
  }
  return vol;
}

float compute_slab_volume(const HeightfieldSlab& s) {
  const float cell_size = (2.0f * s.half_extent) / static_cast<float>(HeightfieldSlab::kGrid);
  const float cell_area = cell_size * cell_size;
  float sum_h = 0.0f;
  for (float height : s.h) {
    sum_h += std::max(0.0f, height);
  }
  return sum_h * cell_area;
}

void attach_coil_to_rim(VesselShell& v, float coil_radius_m, float coil_length_m) {
  const float r = std::max(0.002f, coil_radius_m);
  const float len = std::max(0.01f, coil_length_m);
  const float added_vol = kPi * r * r * len;
  v.initial_volume += added_vol;

  // Raise upper rim band and mark an unwelded seam that must be smoothed before firing.
  const std::size_t start = VesselShell::kRingCount - 6;
  const float rim_r = std::max(0.025f, 0.5f * (v.rings.back().r_inner + v.rings.back().r_outer));
  const float dy_total = added_vol / std::max(1e-5f, kTwoPi * rim_r * (2.0f * r));
  for (std::size_t i = start; i < VesselShell::kRingCount; ++i) {
    const float t = static_cast<float>(i - start + 1) / static_cast<float>(VesselShell::kRingCount - start);
    v.rings[i].y += dy_total * t;
    v.rings[i].r_inner = std::max(0.004f, rim_r - r);
    v.rings[i].r_outer = rim_r + r;
    v.rings[i].seam_weld = 0.15f;  // Raw coil join until smoothed with LMB/RMB
  }
  renormalize_vessel_volume(v);
}

void press_slab_local(HeightfieldSlab& s, Vec2 center_xz, float radius_m, float depth_m) {
  if (depth_m <= 1e-6f || radius_m <= 1e-4f) return;
  const float cell_size = (2.0f * s.half_extent) / static_cast<float>(HeightfieldSlab::kGrid);
  const float cell_area = cell_size * cell_size;
  const float rim_outer = radius_m * 1.55f;
  float displaced_vol = 0.0f;
  float rim_weight_sum = 0.0f;
  std::array<float, HeightfieldSlab::kGrid * HeightfieldSlab::kGrid> rim_weights{};
  for (std::size_t z = 0; z < HeightfieldSlab::kGrid; ++z) {
    const float pz = -s.half_extent + (static_cast<float>(z) + 0.5f) * cell_size;
    for (std::size_t x = 0; x < HeightfieldSlab::kGrid; ++x) {
      const float px = -s.half_extent + (static_cast<float>(x) + 0.5f) * cell_size;
      const float d = std::hypot(px - center_xz.x, pz - center_xz.y);
      const std::size_t idx = z * HeightfieldSlab::kGrid + x;
      if (d < radius_m) {
        const float indent = depth_m * cosine_kernel(d, radius_m);
        const float removed = std::min(s.h[idx], indent);
        s.h[idx] -= removed;
        displaced_vol += removed * cell_area;
      } else if (d < rim_outer) {
        const float u = (d - radius_m) / (rim_outer - radius_m);
        const float w = std::sin(kPi * u);
        rim_weights[idx] = w;
        rim_weight_sum += w;
      }
    }
  }
  // Redistribute displaced clay radially into the surrounding lip to conserve volume.
  if (displaced_vol > 0.0f && rim_weight_sum > 1e-6f) {
    for (std::size_t idx = 0; idx < s.h.size(); ++idx) {
      if (rim_weights[idx] > 0.0f) {
        s.h[idx] += (displaced_vol * (rim_weights[idx] / rim_weight_sum)) / cell_area;
      }
    }
  }
}

void step_molding(MoldingController& ctrl, ClayMass& mass, const MoldingInput& in) {
  if (in.toggle_mode_pressed) {
    if (ctrl.active && ctrl.active_clay_id == mass.id) {
      ctrl.active = false;
      ctrl.action = MoldingAction::None;
      ctrl.has_prev_cursor = false;
      ctrl.smoothed_angular_speed = 0.0f;
    } else if (in.pointing_at_clay && in.target_clay_id == mass.id) {
      ctrl.active = true;
      ctrl.active_clay_id = mass.id;
      ctrl.has_prev_cursor = false;
      ctrl.smoothed_angular_speed = 0.0f;
    }
  }

  if (!ctrl.active || ctrl.active_clay_id != mass.id) {
    ctrl.action = MoldingAction::None;
    return;
  }

  const float dt = clampf(in.dt, 1e-4f, 0.05f);
  const float cursor_r = std::hypot(in.cursor_board_xz.x, in.cursor_board_xz.y);
  const float cursor_theta = std::atan2(in.cursor_board_xz.y, in.cursor_board_xz.x);

  if (ctrl.has_prev_cursor && cursor_r > 0.012f) {
    const float dtheta = wrap_angle_delta(cursor_theta - ctrl.prev_angle_rad);
    const float inst_omega = dtheta / dt;
    ctrl.smoothed_angular_speed = 0.80f * ctrl.smoothed_angular_speed + 0.20f * inst_omega;
  } else {
    ctrl.smoothed_angular_speed *= 0.85f;
  }
  ctrl.prev_angle_rad = cursor_theta;
  ctrl.has_prev_cursor = true;

  if (in.rmb_held) {
    ctrl.action = MoldingAction::PinchRaise;
  } else if (in.lmb_held) {
    ctrl.action = MoldingAction::PressLocal;
  } else {
    ctrl.action = MoldingAction::None;
    return;
  }

  const float moisture = (mass.kind == ClayFormKind::VesselShell) ? mass.vessel.moisture : mass.slab.moisture;
  const float flow = yield_factor(moisture, in.pressure);

  if (mass.kind == ClayFormKind::VesselShell) {
    if (ctrl.action == MoldingAction::PressLocal) {
      apply_vessel_lmb(mass.vessel, cursor_r, cursor_theta, in.cursor_height_y, in.tool_radius, flow,
                       ctrl.smoothed_angular_speed, dt);
    } else {
      apply_vessel_rmb_pinch_raise(mass.vessel, in.cursor_height_y, in.tool_radius, flow, dt);
    }
  } else {
    // Heightfield slab mode (molds and shingles): LMB presses locally, RMB pulls rim clay upward.
    const float sign = (ctrl.action == MoldingAction::PressLocal) ? 1.0f : -0.65f;
    if (sign > 0.0f) {
      press_slab_local(mass.slab, in.cursor_board_xz, in.tool_radius, 0.032f * flow * dt);
    } else {
      // Pinching/raising pulls neighboring clay inward into a taller rim ridge
      press_slab_local(mass.slab, in.cursor_board_xz, in.tool_radius * 1.35f, 0.020f * flow * dt);
    }
  }
}

KilnValidation validate_for_pit_kiln(const ClayMass& mass, float required_cavity_m3) {
  KilnValidation out{};
  constexpr float kMinSafeWall = 0.004f;  // 4 mm
  constexpr float kMaxSafeWall = 0.035f;  // 35 mm

  if (mass.kind == ClayFormKind::VesselShell) {
    const VesselShell& v = mass.vessel;
    out.open_floor = (v.rings[0].r_inner > 0.002f);
    out.min_wall_thickness_m = 1.0f;
    out.max_wall_thickness_m = 0.0f;
    out.min_seam_weld = 1.0f;
    for (std::size_t i = 4; i < VesselShell::kRingCount; ++i) {
      const float wall = std::max(0.0f, v.rings[i].r_outer - v.rings[i].r_inner);
      out.min_wall_thickness_m = std::min(out.min_wall_thickness_m, wall);
      out.max_wall_thickness_m = std::max(out.max_wall_thickness_m, wall);
      out.min_seam_weld = std::min(out.min_seam_weld, v.rings[i].seam_weld);
    }
    out.pour_height_m = v.rings.back().y;
    float cavity = 0.0f;
    for (std::size_t i = 0; i + 1 < VesselShell::kRingCount; ++i) {
      const float dy = std::max(0.0f, v.rings[i + 1].y - v.rings[i].y);
      const float a0 = kPi * v.rings[i].r_inner * v.rings[i].r_inner;
      const float a1 = kPi * v.rings[i + 1].r_inner * v.rings[i + 1].r_inner;
      cavity += 0.5f * (a0 + a1) * dy;
    }
    out.cavity_volume_m3 = cavity;
  } else {
    const HeightfieldSlab& s = mass.slab;
    const float cell_size = (2.0f * s.half_extent) / static_cast<float>(HeightfieldSlab::kGrid);
    const float cell_area = cell_size * cell_size;
    float min_floor = 1.0f;
    float max_h = 0.0f;
    for (float h : s.h) {
      if (h > 0.0005f) min_floor = std::min(min_floor, h);
      max_h = std::max(max_h, h);
    }
    out.min_wall_thickness_m = (min_floor < 0.99f) ? min_floor : 0.0f;
    out.max_wall_thickness_m = max_h;
    out.open_floor = (out.min_wall_thickness_m < 0.005f);
    out.pour_height_m = max_h * 0.85f;
    float cavity = 0.0f;
    for (float h : s.h) {
      if (h > 0.0005f && h < out.pour_height_m) {
        cavity += (out.pour_height_m - h) * cell_area;
      }
    }
    out.cavity_volume_m3 = cavity;
  }

  out.too_thin = (out.min_wall_thickness_m < kMinSafeWall);
  out.too_thick = (out.max_wall_thickness_m > kMaxSafeWall);
  out.unwelded_seams = (out.min_seam_weld < 0.65f);
  out.survives_firing =
      !out.open_floor && !out.too_thin && !out.too_thick && !out.unwelded_seams &&
      (out.cavity_volume_m3 >= required_cavity_m3);
  return out;
}

// ---- Masonry mixes: adobe, hempcrete and concrete bricks and pours ----

ClayMass make_masonry_lump(uint64_t id, Vec3 world_pos, float volume_m3, homestead::WallMaterialKind kind,
                           float mix_ratio, float moisture) {
  ClayMass mass = make_clay_lump(id, world_pos, volume_m3, ClayFormKind::HeightfieldSlab, moisture);
  mass.masonry = true;
  mass.wall_kind = kind;
  mass.mix_ratio = mix_ratio;
  mass.cure_fraction = 0.0f;
  // A 0.54 m square frame leaves room for a 0.5 m long brick and a render lip.
  mass.slab.half_extent = std::max(mass.slab.half_extent, 0.27f);
  mass.slab.moisture = clampf(moisture, 0.0f, 1.0f);
  renormalize_slab_volume(mass.slab);
  return mass;
}

homestead::WallMaterialProps masonry_props(const ClayMass& mass) {
  return homestead::make_wall_material(mass.wall_kind, mass.mix_ratio);
}

void advance_masonry_cure(ClayMass& mass, float ambient_temp_c, float rain_01, float shelter_01, double dt_seconds) {
  if (!mass.masonry || mass.kind != ClayFormKind::HeightfieldSlab) return;
  homestead::Brick state = homestead::make_brick(mass.wall_kind, mass.mix_ratio, mass.slab.moisture, mass.cure_fraction);
  homestead::advance_brick_cure(state, ambient_temp_c, rain_01, shelter_01, dt_seconds);
  mass.slab.moisture = state.moisture;
  mass.cure_fraction = state.cure_fraction;
}

bool cast_masonry_brick(const ClayMass& mass, homestead::Brick& out) {
  if (!mass.masonry || mass.kind != ClayFormKind::HeightfieldSlab) return false;
  const float volume = compute_slab_volume(mass.slab);
  if (volume < homestead::BrickVolumeM3 * 0.80f) return false;
  out = homestead::make_brick(mass.wall_kind, mass.mix_ratio, mass.slab.moisture, mass.cure_fraction);
  out.length_m = homestead::BrickLengthM;
  out.width_m = homestead::BrickWidthM;
  // Keep the 0.5 m brick footprint and derive height from the mix actually pressed into the frame.
  out.height_m = std::clamp(volume / (out.length_m * out.width_m), 0.04f, 0.16f);
  return true;
}

}  // namespace sandbox::clay
