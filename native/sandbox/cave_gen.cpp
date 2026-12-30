#include "cave_gen.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "tunnel.h"

namespace sandbox {
namespace {

constexpr double Pi = 3.14159265358979323846;
constexpr double TwoPi = 2.0 * Pi;
constexpr double CaveFeatureDensity = 3.0e-5;  // features per square metre per depth band
constexpr double CaveFeatureReach = 32.0;      // metres; conservative anchor-to-node reach of any family
constexpr double CaveCurveStep = 0.05;         // metres of curve parameter between dense samples
constexpr double ChamberRadiusSwing = 0.22;    // metres; max radius above the nominal chamber radius
constexpr double CaveMouthChance = 0.55;       // fraction of shallow band-0 fissure/conduit cells that form a mouth

uint64_t mix64(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}

struct Rng {
  uint64_t s = 0;
  explicit Rng(uint64_t seed) : s(mix64(seed)) {}
  uint64_t next() {
    s = mix64(s + 0x9e3779b97f4a7c15ull);
    return s;
  }
  double unit() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
};

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }

bool finiteAnchor(const PlanetAnchor& a) {
  return std::isfinite(a.nx) && std::isfinite(a.ny) && std::isfinite(a.nz) && std::isfinite(a.height) &&
         (a.nx * a.nx + a.ny * a.ny + a.nz * a.nz) > 1e-12;
}

bool validKey(const CaveFeatureKey& key) {
  const int n = static_cast<int>(CaveAngularGrid);
  return key.face >= 0 && key.face < 6 && key.i >= 0 && key.i < n && key.j >= 0 && key.j < n && key.depthBand >= 0 &&
         key.depthBand < static_cast<int>(CaveDepthBands);
}

D3 cellCenterDirection(const CaveFeatureKey& key) {
  const double cell = 2.0 / CaveAngularGrid;
  const double u = -1.0 + (static_cast<double>(key.i) + 0.5) * cell;
  const double v = -1.0 + (static_cast<double>(key.j) + 0.5) * cell;
  switch (key.face) {
    case 0: return normalized(D3{ 1.0, u, v });
    case 1: return normalized(D3{ -1.0, u, v });
    case 2: return normalized(D3{ u, 1.0, v });
    case 3: return normalized(D3{ u, -1.0, v });
    case 4: return normalized(D3{ u, v, 1.0 });
    default: return normalized(D3{ u, v, -1.0 });
  }
}

D3 faceDirection(int face, double u, double v) {
  switch (face) {
    case 0: return normalized(D3{ 1.0, u, v });
    case 1: return normalized(D3{ -1.0, u, v });
    case 2: return normalized(D3{ u, 1.0, v });
    case 3: return normalized(D3{ u, -1.0, v });
    case 4: return normalized(D3{ u, v, 1.0 });
    default: return normalized(D3{ u, v, -1.0 });
  }
}

// Solid angle / physical area of one angular cell at the world's surface. This is the only place the angular
// grid meets the planet radius; feature seeds, types and shapes never use the radius.
double cellSurfaceArea(const WorldAdapter& world, const CaveFeatureKey& key) {
  const double radius = world.radius();
  if (!(radius > 0.0) || !std::isfinite(radius)) return 0.0;
  const double cell = 2.0 / CaveAngularGrid;
  const double u = -1.0 + (static_cast<double>(key.i) + 0.5) * cell;
  const double v = -1.0 + (static_cast<double>(key.j) + 0.5) * cell;
  const double rho2 = 1.0 + u * u + v * v;
  const double area = radius * radius * cell * cell / (rho2 * std::sqrt(rho2));
  return std::isfinite(area) && area > 0.0 ? area : 0.0;
}

uint64_t keySeed(const WorldAdapter& world, const CaveFeatureKey& key) {
  uint64_t h = 0x6a09e667f3bcc909ull;
  h = mix64(h ^ (static_cast<uint64_t>(key.face + 1) * 0x9e3779b97f4a7c15ull));
  h = mix64(h ^ (static_cast<uint64_t>(key.i + 1) * 0xc2b2ae3d27d4eb4full));
  h = mix64(h ^ (static_cast<uint64_t>(key.j + 1) * 0x165667b19e3779f9ull));
  h = mix64(h ^ (static_cast<uint64_t>(key.depthBand + 1) * 0xd6e8feb86659fd93ull));
  h = mix64(h ^ (static_cast<uint64_t>(world.body() + 1) * 0xa5a3564e27f8862full));
  return h;
}

void tangentBasis(const D3& n, D3& t1, D3& t2) {
  const D3 ref = std::fabs(n.z) < 0.9 ? D3{ 0.0, 0.0, 1.0 } : D3{ 1.0, 0.0, 0.0 };
  const D3 c{ ref.y * n.z - ref.z * n.y, ref.z * n.x - ref.x * n.z, ref.x * n.y - ref.y * n.x };
  t1 = normalized(c);
  t2 = D3{ n.y * t1.z - n.z * t1.y, n.z * t1.x - n.x * t1.z, n.x * t1.y - n.y * t1.x };
}

D3 rotateDirection(const WorldAdapter& world, const D3& anchor, const D3& tangent, double metres) {
  const double radius = world.radius();
  if (!(radius > 0.0) || !std::isfinite(radius) || !std::isfinite(metres)) return anchor;
  const double theta = metres / radius;
  const double c = std::cos(theta), s = std::sin(theta);
  return normalized(D3{ anchor.x * c + tangent.x * s, anchor.y * c + tangent.y * s, anchor.z * c + tangent.z * s });
}

// Depth below the local surface of the contact between strata boundary and boundary + 1 (0 = Sedimentary/
// Metamorphic, 1 = Metamorphic/Igneous, 2 = Igneous/DeepBasalt). Strata rank only increases with depth.
double contactDepthAt(const WorldAdapter& world, const D3& n, int boundary) {
  double lo = 0.0, hi = 1024.0;
  for (int k = 0; k < 24; k++) {
    const double mid = 0.5 * (lo + hi);
    if (static_cast<int>(strataAt(world, n, mid)) > boundary) hi = mid;
    else lo = mid;
  }
  return 0.5 * (lo + hi);
}

void contactGradient(const WorldAdapter& world, const D3& n, const D3& t1, const D3& t2, int boundary, double& g1,
                     double& g2) {
  g1 = 0.0;
  g2 = 0.0;
  if (!(world.radius() > 0.0) || !std::isfinite(world.radius())) return;
  const double step = 8.0;
  const D3 ap = rotateDirection(world, n, t1, step), am = rotateDirection(world, n, t1, -step);
  const D3 bp = rotateDirection(world, n, t2, step), bm = rotateDirection(world, n, t2, -step);
  g1 = (contactDepthAt(world, ap, boundary) - contactDepthAt(world, am, boundary)) / (2.0 * step);
  g2 = (contactDepthAt(world, bp, boundary) - contactDepthAt(world, bm, boundary)) / (2.0 * step);
  const double mag = std::hypot(g1, g2);
  if (mag > 0.2 && mag > 0.0) {
    g1 *= 0.2 / mag;
    g2 *= 0.2 / mag;
  }
}

struct CurvePoint {
  double u = 0.0;  // local tangent axis t1 offset, metres
  double v = 0.0;  // depth offset from the feature anchor, metres (positive is deeper)
  double w = 0.0;  // local tangent axis t2 offset, metres
  double radius = 0.0;
};

struct CurveParams {
  D3 t1, t2;
  double fu = 0.0, fw = 0.0;  // forward axis in (t1, t2)
  double su = 0.0, sw = 0.0;  // side axis in (t1, t2)
  double sideAmp1 = 0.0, sideWl1 = 1.0, sideAmp2 = 0.0, sideWl2 = 1.0;
  double dip = 0.0;
  double g1 = 0.0, g2 = 0.0;  // contact slope following for conduits
  double depthAmp1 = 0.0, depthWl1 = 1.0, depthAmp2 = 0.0, depthWl2 = 1.0;
  double radAmp = 0.0, radWl = 1.0;
  double phase1 = 0.0, phase2 = 0.0, phase3 = 0.0, phase4 = 0.0;
  // Chamber fields.
  double orbit = 0.0, startAngle = 0.0, span = 0.0;
  int lobes = 1;
  double mouthSlope = 0.0;  // depth gain per metre along the ramp of a shallow mouth feature
};

CurveParams makeCurveParams(const WorldAdapter& world, const CaveFeature& f) {
  CurveParams p;
  tangentBasis(f.n, p.t1, p.t2);
  Rng rng(mix64(f.seed ^ 0xbb67ae8584caa73bull));
  const double angle = TwoPi * rng.unit();
  const double ca = std::cos(angle), sa = std::sin(angle);
  p.fu = ca;
  p.fw = sa;
  p.su = -sa;
  p.sw = ca;
  p.phase1 = TwoPi * rng.unit();
  p.phase2 = TwoPi * rng.unit();
  p.phase3 = TwoPi * rng.unit();
  p.phase4 = TwoPi * rng.unit();
  if (f.hasMouth && f.type != CavePassageType::Chamber && f.length > 1e-9 && f.depth > CaveMouthShallowDepth) {
    // The shallow end (s = -length / 2) sits at CaveMouthShallowDepth; the ramp descends towards +s.
    p.mouthSlope = 2.0 * (f.depth - CaveMouthShallowDepth) / f.length;
  }

  switch (f.type) {
    case CavePassageType::Fissure:
      p.sideAmp1 = 0.45 + 0.75 * rng.unit();
      p.sideWl1 = std::max(4.0, f.length * (0.30 + 0.25 * rng.unit()));
      p.sideAmp2 = 0.10 + 0.25 * rng.unit();
      p.sideWl2 = 2.8 + 2.5 * rng.unit();
      p.dip = (rng.unit() < 0.5 ? -1.0 : 1.0) * (0.06 + 0.13 * rng.unit());
      p.depthAmp1 = 0.25 + 0.35 * rng.unit();
      p.depthWl1 = std::max(5.0, f.length * (0.55 + 0.35 * rng.unit()));
      p.depthAmp2 = 0.08 + 0.12 * rng.unit();
      p.depthWl2 = 3.0 + 2.5 * rng.unit();
      p.radAmp = 0.05 + 0.04 * rng.unit();
      p.radWl = 4.0 + 3.0 * rng.unit();
      break;
    case CavePassageType::Conduit: {
      const int boundary = rng.unit() < 0.5 ? 0 : 1;  // sedimentary/metamorphic or metamorphic/igneous contact
      contactGradient(world, f.n, p.t1, p.t2, boundary, p.g1, p.g2);
      p.sideAmp1 = 1.2 + 1.8 * rng.unit();
      p.sideWl1 = std::max(6.0, f.length * (0.45 + 0.35 * rng.unit()));
      p.sideAmp2 = 0.35 + 0.65 * rng.unit();
      p.sideWl2 = 4.0 + 4.0 * rng.unit();
      p.depthAmp1 = 0.70 + 1.0 * rng.unit();
      p.depthWl1 = std::max(7.0, f.length * (0.50 + 0.40 * rng.unit()));
      p.depthAmp2 = 0.20 + 0.35 * rng.unit();
      p.depthWl2 = 3.5 + 3.0 * rng.unit();
      p.radAmp = 0.07 + 0.06 * rng.unit();
      p.radWl = 5.0 + 3.0 * rng.unit();
      break;
    }
    case CavePassageType::Chamber: {
      const double maxUsed = std::min(MaxTunnelRadius, f.radius + ChamberRadiusSwing);
      p.orbit = f.pillarRadius + maxUsed;
      p.span = f.length / p.orbit;
      p.startAngle = TwoPi * rng.unit();
      p.lobes = 2 + static_cast<int>(rng.next() % 3ull);
      p.depthAmp1 = 1.0 + 0.9 * rng.unit();
      p.depthWl1 = std::max(6.0, f.length * (0.60 + 0.50 * rng.unit()));
      p.depthAmp2 = 0.15 + 0.20 * rng.unit();
      p.depthWl2 = 3.5 + 2.5 * rng.unit();
      p.radAmp = 0.10 + 0.11 * rng.unit();
      p.radWl = 5.0 + 3.0 * rng.unit();
      break;
    }
  }
  return p;
}

CurvePoint curvePoint(const CurveParams& p, const CaveFeature& f, double s) {
  CurvePoint out;
  switch (f.type) {
    case CavePassageType::Fissure: {
      const double side = p.sideAmp1 * std::sin(TwoPi * s / p.sideWl1 + p.phase1) +
                          p.sideAmp2 * std::sin(TwoPi * s / p.sideWl2 + p.phase2);
      out.u = p.fu * s + p.su * side;
      out.w = p.fw * s + p.sw * side;
      out.v = p.mouthSlope > 0.0 ? s * p.mouthSlope
                                  : p.dip * s + p.depthAmp1 * std::sin(TwoPi * s / p.depthWl1 + p.phase2) +
                                        p.depthAmp2 * std::sin(TwoPi * s / p.depthWl2 + p.phase3);
      out.radius = std::clamp(f.radius + p.radAmp * std::sin(TwoPi * s / p.radWl + p.phase4), 1.0, 1.25);
      break;
    }
    case CavePassageType::Conduit: {
      const double side = p.sideAmp1 * std::sin(TwoPi * s / p.sideWl1 + p.phase1) +
                          p.sideAmp2 * std::sin(TwoPi * s / p.sideWl2 + p.phase2);
      out.u = p.fu * s + p.su * side;
      out.w = p.fw * s + p.sw * side;
      out.v = p.mouthSlope > 0.0 ? s * p.mouthSlope
                                  : p.g1 * out.u + p.g2 * out.w +
                                        p.depthAmp1 * std::sin(TwoPi * s / p.depthWl1 + p.phase2) +
                                        p.depthAmp2 * std::sin(TwoPi * s / p.depthWl2 + p.phase3);
      out.radius = std::clamp(f.radius + p.radAmp * std::sin(TwoPi * s / p.radWl + p.phase4), 1.25, 1.80);
      break;
    }
    case CavePassageType::Chamber: {
      const double theta = p.startAngle + s / p.orbit;
      out.u = p.orbit * std::cos(theta);
      out.w = p.orbit * std::sin(theta);
      out.v = p.depthAmp1 * std::sin(TwoPi * s / p.depthWl1 + p.phase1) +
              p.depthAmp2 * std::sin(TwoPi * s / p.depthWl2 + p.phase2);
      out.radius = std::clamp(
          f.radius + p.radAmp * std::cos(static_cast<double>(p.lobes) * theta + p.phase4), 1.80, 2.50);
      break;
    }
  }
  return out;
}

double curveDistance(const CurvePoint& a, const CurvePoint& b) {
  const double du = a.u - b.u, dv = a.v - b.v, dw = a.w - b.w;
  return std::sqrt(du * du + dv * dv + dw * dw);
}

// Samples a feature curve and resamples it by 3D centreline distance so consecutive nodes stay within
// CaveNodeSpacing and link in the existing tunnel mesh. The emitted radius is the family-clamped radius.
std::vector<CurvePoint> sampleFeatureCurve(const WorldAdapter& world, const CaveFeature& f) {
  std::vector<CurvePoint> out;
  if (!(f.length > 0.0) || !std::isfinite(f.length) || !std::isfinite(f.depth)) return out;
  const CurveParams p = makeCurveParams(world, f);
  const int steps = std::max(1, static_cast<int>(std::ceil(f.length / CaveCurveStep)));
  const double s0 = -0.5 * f.length;
  CurvePoint lastGenerated = curvePoint(p, f, s0);
  CurvePoint lastEmitted = lastGenerated;
  out.push_back(lastEmitted);
  double accumulated = 0.0;
  for (int k = 1; k <= steps; k++) {
    const double s = s0 + f.length * static_cast<double>(k) / static_cast<double>(steps);
    const CurvePoint cp = curvePoint(p, f, s);
    accumulated += curveDistance(cp, lastGenerated);
    lastGenerated = cp;
    if (accumulated >= CaveNodeSpacing) {
      out.push_back(cp);
      lastEmitted = cp;
      accumulated = 0.0;
    }
  }
  if (curveDistance(lastEmitted, lastGenerated) > 0.02) out.push_back(lastGenerated);
  return out;
}

uint64_t virtualNodeId(const CaveFeature& f, uint32_t sampleIndex) {
  const uint64_t hash = mix64(f.seed ^ 0x3c6ef372fe94f82bull) & ((1ull << 51) - 1ull);
  return CaveVirtualIdBit | (hash << 12) | static_cast<uint64_t>(sampleIndex & 0xfffu);
}

void faceViewCoordinates(int face, const D3& view, bool& ok, double& u, double& v) {
  ok = false;
  u = 0.0;
  v = 0.0;
  double denom = 0.0, a = 0.0, b = 0.0;
  switch (face) {
    case 0:
    case 1:
      denom = std::fabs(view.x);
      a = view.y;
      b = view.z;
      break;
    case 2:
    case 3:
      denom = std::fabs(view.y);
      a = view.x;
      b = view.z;
      break;
    default:
      denom = std::fabs(view.z);
      a = view.x;
      b = view.y;
      break;
  }
  if (!(denom > 1e-15) || !std::isfinite(denom)) return;
  u = a / denom;
  v = b / denom;
  ok = std::isfinite(u) && std::isfinite(v);
}

D3 faceNormal(int face) {
  switch (face) {
    case 0: return D3{ 1.0, 0.0, 0.0 };
    case 1: return D3{ -1.0, 0.0, 0.0 };
    case 2: return D3{ 0.0, 1.0, 0.0 };
    case 3: return D3{ 0.0, -1.0, 0.0 };
    case 4: return D3{ 0.0, 0.0, 1.0 };
    default: return D3{ 0.0, 0.0, -1.0 };
  }
}

}  // namespace

CaveFeatureKey caveFeatureKeyAt(const D3& n, double depth) {
  CaveFeatureKey key;
  if (std::isfinite(depth) && depth > CaveMinDepth) {
    const double band = std::floor((depth - CaveMinDepth) / CaveDepthBandHeight);
    if (band > 0.0) {
      key.depthBand = band >= static_cast<double>(CaveDepthBands - 1) ? static_cast<int>(CaveDepthBands - 1)
                                                                     : static_cast<int>(band);
    }
  }
  D3 nn = normalized(n);
  if (!(dot3(nn, nn) > 0.5)) nn = D3{ 1.0, 0.0, 0.0 };
  const double ax = std::fabs(nn.x), ay = std::fabs(nn.y), az = std::fabs(nn.z);
  double u = 0.0, v = 0.0;
  if (ax >= ay && ax >= az) {
    key.face = nn.x >= 0.0 ? 0 : 1;
    u = nn.y / ax;
    v = nn.z / ax;
  } else if (ay >= az) {
    key.face = nn.y >= 0.0 ? 2 : 3;
    u = nn.x / ay;
    v = nn.z / ay;
  } else {
    key.face = nn.z >= 0.0 ? 4 : 5;
    u = nn.x / az;
    v = nn.y / az;
  }
  const int grid = static_cast<int>(CaveAngularGrid);
  key.i = std::clamp(static_cast<int>(std::floor((u + 1.0) * 0.5 * CaveAngularGrid)), 0, grid - 1);
  key.j = std::clamp(static_cast<int>(std::floor((v + 1.0) * 0.5 * CaveAngularGrid)), 0, grid - 1);
  return key;
}

CavePassageType cavePassageTypeAt(const WorldAdapter& world, const D3& n, double depth) {
  const CaveFeatureKey key = caveFeatureKeyAt(n, depth);
  const D3 anchor = cellCenterDirection(key);
  const double d = std::isfinite(depth) ? std::max(0.0, depth) : 0.0;
  const uint64_t seed = keySeed(world, key);
  const double raw = static_cast<double>(mix64(seed ^ 0x510e527fade682d1ull) >> 11) * (1.0 / 9007199254740992.0);
  double bias = 0.0;
  switch (strataAt(world, anchor, d)) {
    case RockType::Sedimentary: bias = 0.12; break;   // karst dissolution bays
    case RockType::Metamorphic: bias = 0.03; break;   // better conduits and chambers along contacts
    case RockType::Igneous: bias = -0.06; break;
    case RockType::DeepBasalt: bias = -0.14; break;   // tight deep fissures dominate
  }
  const double v = clamp01(raw + bias);
  if (v < 0.36) return CavePassageType::Fissure;
  if (v < 0.72) return CavePassageType::Conduit;
  return CavePassageType::Chamber;
}

bool caveFeatureInCell(const WorldAdapter& world, const CaveFeatureKey& key, CaveFeature& out) {
  out = CaveFeature{};
  if (!validKey(key)) return false;
  const double area = cellSurfaceArea(world, key);
  if (!(area > 0.0)) return false;
  const double probability = std::min(0.85, CaveFeatureDensity * area);
  if (!(probability > 0.0)) return false;
  const uint64_t seed = keySeed(world, key);
  const double spawn = static_cast<double>(mix64(seed ^ 0x9b05688c2b3e6c1full) >> 11) * (1.0 / 9007199254740992.0);
  if (spawn >= probability) return false;

  Rng rng(mix64(seed ^ 0x1f83d9abfb41bd6bull));
  CaveFeature f;
  f.key = key;
  f.seed = seed;
  f.n = cellCenterDirection(key);
  f.depth = CaveMinDepth + (static_cast<double>(key.depthBand) + 0.10 + 0.80 * rng.unit()) * CaveDepthBandHeight;
  if (f.depth > CaveMaxDepth - 0.01) f.depth = CaveMaxDepth - 0.01;
  const CavePassageType shallowType = cavePassageTypeAt(world, f.n, f.depth);
  if (key.depthBand == 0 && shallowType != CavePassageType::Chamber && rng.unit() < CaveMouthChance) {
    const double mouthDepth = CaveMinDepth + 1.9 * rng.unit();  // 0.8 .. 2.7 m, inside the shallow band
    if (cavePassageTypeAt(world, f.n, mouthDepth) != CavePassageType::Chamber) {
      f.depth = mouthDepth;
      f.hasMouth = true;
    }
  }
  f.type = cavePassageTypeAt(world, f.n, f.depth);

  switch (f.type) {
    case CavePassageType::Fissure:
      f.radius = lerp(1.0, 1.25, rng.unit());
      f.length = 18.0 + 14.0 * rng.unit();
      break;
    case CavePassageType::Conduit:
      f.radius = lerp(1.25, 1.80, rng.unit());
      f.length = 24.0 + 22.0 * rng.unit();
      break;
    case CavePassageType::Chamber: {
      f.radius = lerp(1.80, 2.50, rng.unit());
      f.pillarRadius = 0.70 + 0.55 * rng.unit();
      const double maxUsed = std::min(MaxTunnelRadius, f.radius + ChamberRadiusSwing);
      const double orbit = f.pillarRadius + maxUsed;
      const double span = (210.0 + 100.0 * rng.unit()) * Pi / 180.0;
      f.length = orbit * span;
      break;
    }
  }
  if (!(f.radius > 0.0) || !(f.length > 0.0) || !std::isfinite(f.radius) || !std::isfinite(f.length)) return false;
  out = f;
  return true;
}

bool caveFeatureAt(const WorldAdapter& world, const D3& n, double depth, CaveFeature& out) {
  return caveFeatureInCell(world, caveFeatureKeyAt(n, depth), out);
}

bool isNaturalCaveId(uint64_t nodeId) { return (nodeId & CaveVirtualIdBit) != 0; }

double caveMouthPinchRadius(double radius, double depth) {
  if (!(radius > 0.0) || !std::isfinite(radius)) return 0.0;
  if (!std::isfinite(depth) || !(depth < CaveMouthPinchDepth)) return radius;
  const double d = std::max(0.0, depth);
  const double pinched = std::max(CaveMouthMinRadius, radius * (d / CaveMouthPinchDepth));
  return std::min(radius, pinched);
}

CaveWaterRegionKey caveWaterRegionKeyAt(const D3& n) {
  const CaveFeatureKey cell = caveFeatureKeyAt(n, 0.0);
  const int cellsPerRegion = std::max(1, static_cast<int>(CaveAngularGrid) / CaveWaterRegionGrid);
  CaveWaterRegionKey key;
  key.face = cell.face;
  key.i = std::clamp(cell.i / cellsPerRegion, 0, CaveWaterRegionGrid - 1);
  key.j = std::clamp(cell.j / cellsPerRegion, 0, CaveWaterRegionGrid - 1);
  return key;
}

CaveWaterRegion caveWaterRegionAt(const WorldAdapter& world, const D3& n) {
  CaveWaterRegion out;
  out.key = caveWaterRegionKeyAt(n);
  const double regionWidth = 2.0 / static_cast<double>(CaveWaterRegionGrid);
  const double u = -1.0 + (static_cast<double>(out.key.i) + 0.5) * regionWidth;
  const double v = -1.0 + (static_cast<double>(out.key.j) + 0.5) * regionWidth;
  out.center = faceDirection(out.key.face, u, v);
  uint64_t seed = mix64(0x7137449123ef65cdull ^ (static_cast<uint64_t>(out.key.face + 1) * 0x9e3779b97f4a7c15ull));
  seed = mix64(seed ^ (static_cast<uint64_t>(out.key.i + 1) * 0xc2b2ae3d27d4eb4full));
  seed = mix64(seed ^ (static_cast<uint64_t>(out.key.j + 1) * 0x165667b19e3779f9ull));
  seed = mix64(seed ^ (static_cast<uint64_t>(world.body() + 1) * 0xd6e8feb86659fd93ull));
  Rng rng(seed);
  const double span = std::max(0.0, CaveMaxDepth - CaveMinDepth);
  const double aquiferDepth = CaveMinDepth + span * (0.04 + (CaveWaterMaxDepthRatio - 0.04) * rng.unit());
  const PlanetAnchor flat{ out.center.x, out.center.y, out.center.z, 0.0 };
  const double ground = world.groundHeight(flat);
  out.waterHeight = (std::isfinite(ground) ? ground : 0.0) - aquiferDepth;
  return out;
}

double caveWaterHeightAt(const WorldAdapter& world, const D3& n) {
  return caveWaterRegionAt(world, n).waterHeight;
}

CaveFloodState caveFloodState(const ExcavationRecord& node, double waterHeight) {
  if (!std::isfinite(waterHeight) || !std::isfinite(node.height) || !std::isfinite(node.radius) ||
      !(node.radius > 0.0)) {
    return CaveFloodState::Dry;
  }
  const double collapse = std::isfinite(node.collapse) && node.collapse > 0.0 ? node.collapse : 0.0;
  const double floor = node.height - node.radius;
  const double ceiling = node.height + node.radius + collapse;
  if (floor >= waterHeight - 1e-12) return CaveFloodState::Dry;
  if (ceiling <= waterHeight + 1e-12) return CaveFloodState::Flooded;
  return CaveFloodState::Partial;
}

const ExcavationRecord* CaveStreamCache::findNode(uint64_t id) const {
  for (const ExcavationRecord& n : nodes_) {
    if (n.id == id) return &n;
  }
  return nullptr;
}

std::size_t buildCavePortalMask(const WorldAdapter& world, const EditStore& store, const CaveStreamCache& caves,
                                PortalMask& mask) {
  return buildPortalMask(world, store, caves.nodes(), mask);
}

NaturalCaveInResult caveInCaveNode(const WorldAdapter& world, EditStore& store, const CaveStreamCache& caves,
                                   uint64_t nodeId) {
  const ExcavationRecord* node = caves.findNode(nodeId);
  if (node == nullptr) return NaturalCaveInResult{};
  return caveInNaturalNode(world, store, *node);
}

void CaveStreamCache::clear() {
  nodes_.clear();
  features_.clear();
  waterRegions_.clear();
  stats_ = CaveStreamStats{};
}

void CaveStreamCache::update(const WorldAdapter& world, const PlanetAnchor& viewer, double activeRadius) {
  clear();
  if (!finiteAnchor(viewer) || !std::isfinite(activeRadius) || activeRadius < 0.0) return;
  const double radiusM = world.radius();
  if (!(radiusM > 0.0) || !std::isfinite(radiusM)) return;

  const D3 viewDir = normalized(D3{ viewer.nx, viewer.ny, viewer.nz });
  if (!(dot3(viewDir, viewDir) > 0.5)) return;
  const PlanetAnchor viewerFlat{ viewDir.x, viewDir.y, viewDir.z, 0.0 };
  const double searchRadius = activeRadius + CaveFeatureReach;
  const double searchAngle = searchRadius / radiusM;
  if (!std::isfinite(searchAngle)) return;
  const double cosLimit = searchAngle >= Pi ? -2.0 : std::cos(std::min(Pi, searchAngle + 1e-12));
  const double cellAngle = 2.0 / CaveAngularGrid;
  const int grid = static_cast<int>(CaveAngularGrid);
  const uint8_t body = static_cast<uint8_t>(world.body());

  for (int face = 0; face < 6; face++) {
    bool ok = false;
    double u0 = 0.0, v0 = 0.0;
    faceViewCoordinates(face, viewDir, ok, u0, v0);
    if (!ok) continue;
    if (searchAngle < Pi * 0.5 && dot3(viewDir, faceNormal(face)) <= 0.0) continue;

    // Skip faces whose nearest point is still outside the search cap (for example a side face when the viewer
    // is at the centre of another face).
    const D3 nearest = cellCenterDirection(
        CaveFeatureKey{ face, std::clamp(static_cast<int>(std::floor((std::clamp(u0, -1.0, 1.0) + 1.0) * 0.5 * CaveAngularGrid)),
                                        0, grid - 1),
                        std::clamp(static_cast<int>(std::floor((std::clamp(v0, -1.0, 1.0) + 1.0) * 0.5 * CaveAngularGrid)),
                                   0, grid - 1),
                        0 });
    const double nearestLimit = searchAngle + 4.0 * cellAngle;
    if (nearestLimit < Pi && dot3(viewDir, nearest) < std::cos(nearestLimit)) continue;

    // Generous gnomonic range; exact angular distance is checked per cell centre below.
    const double span = searchAngle * 4.0 * (1.0 + u0 * u0 + v0 * v0) + 2.0 * cellAngle;
    const int iLo = std::max(0, static_cast<int>(std::floor((u0 - span + 1.0) * 0.5 * CaveAngularGrid)) - 1);
    const int iHi = std::min(grid - 1, static_cast<int>(std::floor((u0 + span + 1.0) * 0.5 * CaveAngularGrid)) + 1);
    const int jLo = std::max(0, static_cast<int>(std::floor((v0 - span + 1.0) * 0.5 * CaveAngularGrid)) - 1);
    const int jHi = std::min(grid - 1, static_cast<int>(std::floor((v0 + span + 1.0) * 0.5 * CaveAngularGrid)) + 1);
    for (int j = jLo; j <= jHi; j++) {
      for (int i = iLo; i <= iHi; i++) {
        const CaveFeatureKey base{ face, i, j, 0 };
        const D3 cellDir = cellCenterDirection(base);
        if (dot3(viewDir, cellDir) < cosLimit) continue;
        stats_.cellsProbed++;

        for (int band = 0; band < static_cast<int>(CaveDepthBands); band++) {
          CaveFeatureKey key = base;
          key.depthBand = band;
          stats_.slotsTested++;
          CaveFeature f;
          if (!caveFeatureInCell(world, key, f)) continue;
          stats_.featuresFound++;

          const PlanetAnchor anchorFlat{ f.n.x, f.n.y, f.n.z, 0.0 };
          const double anchorGround = world.groundHeight(anchorFlat);
          if (!std::isfinite(anchorGround)) continue;
          const double anchorHeight = anchorGround - f.depth;
          const double acrossAnchor = world.distanceMeters(viewerFlat, anchorFlat);
          const double anchorGap = std::sqrt(acrossAnchor * acrossAnchor +
                                             (viewer.height - anchorHeight) * (viewer.height - anchorHeight));
          if (!(anchorGap <= activeRadius + CaveFeatureReach + 1e-9)) continue;

          const std::vector<CurvePoint> curve = sampleFeatureCurve(world, f);
          D3 t1, t2;
          tangentBasis(f.n, t1, t2);
          bool loaded = false;
          for (std::size_t k = 0; k < curve.size(); k++) {
            const CurvePoint& cp = curve[k];
            const double horiz = std::hypot(cp.u, cp.w);
            D3 n = f.n;
            if (horiz > 1e-12) {
              D3 tangent = normalized(D3{ t1.x * cp.u + t2.x * cp.w, t1.y * cp.u + t2.y * cp.w,
                                          t1.z * cp.u + t2.z * cp.w });
              n = rotateDirection(world, f.n, tangent, horiz);
            }
            const double depth = f.depth + cp.v;
            if (!std::isfinite(depth) || !(depth > 0.05) || !std::isfinite(cp.radius) || !(cp.radius > 0.0)) continue;
            const PlanetAnchor flat{ n.x, n.y, n.z, 0.0 };
            const double ground = world.groundHeight(flat);
            if (!std::isfinite(ground)) continue;
            const double height = ground - depth;
            const double across = world.distanceMeters(viewerFlat, flat);
            const double dy = viewer.height - height;
            const double dist = std::sqrt(across * across + dy * dy);
            if (!(dist <= activeRadius + 1e-9)) continue;

            ExcavationRecord rec;
            rec.id = virtualNodeId(f, static_cast<uint32_t>(k));
            rec.body = body;
            rec.nx = n.x;
            rec.ny = n.y;
            rec.nz = n.z;
            rec.depth = depth;
            rec.radius = caveMouthPinchRadius(cp.radius, depth);
            if (!(rec.radius > 0.0)) continue;
            rec.revision = 1;
            rec.height = height;
            rec.collapse = 0.0;
            rec.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
            rec.ore = static_cast<uint8_t>(sampleAt(world, n, depth).ore);
            const CaveWaterRegion water = caveWaterRegionAt(world, n);
            if (caveFloodState(rec, water.waterHeight) != CaveFloodState::Dry) stats_.floodedNodes++;
            waterRegions_.push_back(water);
            nodes_.push_back(rec);
            loaded = true;
          }
          if (loaded) {
            features_.push_back(f);
            stats_.featuresLoaded++;
          }
        }
      }
    }
  }

  std::sort(nodes_.begin(), nodes_.end(), [](const ExcavationRecord& a, const ExcavationRecord& b) {
    return a.id < b.id;
  });
  std::sort(waterRegions_.begin(), waterRegions_.end(),
            [](const CaveWaterRegion& a, const CaveWaterRegion& b) { return a.key < b.key; });
  waterRegions_.erase(std::unique(waterRegions_.begin(), waterRegions_.end(),
                                  [](const CaveWaterRegion& a, const CaveWaterRegion& b) { return a.key == b.key; }),
                      waterRegions_.end());
  stats_.nodes = static_cast<uint32_t>(nodes_.size());
  stats_.waterRegions = static_cast<uint32_t>(waterRegions_.size());
}

}  // namespace sandbox
