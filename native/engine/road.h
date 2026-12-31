// Bezier roads on the planet: a 2D plan-view cubic Bezier flattened into arc-length samples for lateral offsets, and one
// grade-limited elevation profile h(s) shared by every cross-section, so a road across a slope stays level sideways.
// A RoadNetwork joins segments at shared RoadNode elevations and fills the corners between them with flat junction pads.
// H_final is used by contact checks (Game::groundAt, moving.inc, sandbox adapter), by the strip mesh (road.vert/road.frag)
// and by the planet terrain shader (common.glsl reads the arc-length samples from ROADG). The raw planet formulas in
// planet::height() stay untouched: roads sit on top of them. No Vulkan or window dependency, so the sandbox can include this.
// The vehicle model builds on wheelTest: four vertical wheel raycasts onto H_final feed a spring-damper suspension at each
// corner (heave, pitch and roll), with throttle, brake and bicycle steering, and a pure-pursuit driver that follows a route.
#pragma once
#include "planet.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace road {
struct V2 {  // metres in the local (east, north) tangent plane of the road's chart: x along Chart::X, z along Chart::Z
  double x = 0, z = 0;
};

inline V2 operator+(V2 a, V2 b) { return { a.x + b.x, a.z + b.z }; }

inline V2 operator-(V2 a, V2 b) { return { a.x - b.x, a.z - b.z }; }

inline V2 operator*(V2 a, double t) { return { a.x * t, a.z * t }; }

inline double dot2(V2 a, V2 b) { return a.x * b.x + a.z * b.z; }

inline double cross2(V2 a, V2 b) { return a.x * b.z - a.z * b.x; }

inline double len2(V2 a) { return std::sqrt(dot2(a, a)); }

inline V2 perpLeft(V2 t) { return { -t.z, t.x }; }  // rotateLeft(tangent)

inline double smooth01(double u) { return u * u * (3 - 2 * u); }

// optional junction markings drawn per pixel in road.frag from the pad record; no extra geometry
enum Marking : uint32_t {
  kMarkNone = 0,
  kMarkTurnArcs = 1u << 0,  // turn guide arcs between incoming and outgoing lane offsets
  kMarkStopBars = 1u << 1,  // stop bar across each arm at the pad edge
  kMarkHatch = 1u << 2,     // hatched yellow box in the middle of the junction
  kMarkAll = kMarkTurnArcs | kMarkStopBars | kMarkHatch,
};

// surface mode of a road sample: fill cuts/fills the terrain, a bridge keeps the terrain untouched and adds piers, a tunnel
// leaves the hillside surface intact and adds an inward arch shell
enum SurfaceMode : uint8_t { kSurfaceFill = 0, kSurfaceBridge = 1, kSurfaceTunnel = 2 };

// one traffic lane of a road segment: signed lateral offset (+left of node0 -> node1) and travel direction
// (+1 travels node0 -> node1, -1 travels node1 -> node0). Forward lanes keep right (negative w), backward lanes keep right
// on the opposite side (positive w), so a two-lane road is {-1.75, +1} and {+1.75, -1}.
struct Lane {
  double w = 0;
  int dir = 1;
};

// a road type is a lane layout: overall carriageway width plus how many lanes run each way. Asymmetric and one-way layouts
// have zero lanes in one direction or unequal counts. The offsets are spread evenly across the carriageway.
struct RoadType {
  const char* name = "";
  double halfWidth = 3.5;
  int forward = 1, backward = 1;
};

inline const std::vector<RoadType>& roadTypes() {
  static const std::vector<RoadType> types = {
    { "Two-lane", 3.5, 1, 1 },
    { "One-way 2", 3.5, 2, 0 },
    { "2+1", 5.25, 2, 1 },
    { "Four-lane", 7.0, 2, 2 },
    { "One-way 3", 5.25, 3, 0 },
    { "3+1", 7.0, 3, 1 },
  };
  return types;
}

inline int roadTypeCount() { return int(roadTypes().size()); }

inline const RoadType& roadTypeAt(int index) {
  const auto& t = roadTypes();
  return t[size_t(std::clamp(index, 0, int(t.size()) - 1))];
}

// road placement tools and snapping options
enum RoadPlacementMode : int { kPlaceFreeform = 0, kPlaceStraight = 1, kPlaceCurved = 2, kPlaceGrid = 3, kUpgradeRoad = 4, kDeleteRoad = 5 };

struct SnapSettings {
  bool nodes = true, segments = true, angles = true, grid = false, guidelines = true;
  double nodeRadius = 5.0, segmentRadius = 2.5;
  double angleStepDeg = 15.0, angleToleranceDeg = 6.0;
  double guidelineToleranceDeg = 8.0, guidelineReach = 18.0;
  double gridSpacing = 8.0;
};

struct SnapResult {
  V2 p;
  int node = -1, seg = -1;
  double t = 0, s = 0;
  bool onNode = false, onSegment = false, onAngle = false, onGrid = false, onGuideline = false;
};

// procedural junction marking styles drawn per pixel in road.frag
enum MarkLineStyle : int { kLineSolid = 0, kLineDashed = 1, kLineDoubleSolid = 2, kLineDoubleDashed = 3 };
enum MarkCrossStyle : int { kCrossZebra = 0, kCrossDoubleZebra = 1, kCrossParallel = 2, kCrossLadder = 3 };
enum MarkFillStyle : int { kFillChevron = 0, kFillStripes = 1, kFillGrid = 2, kFillSolid = 3, kFillPavement = 4, kFillGrass = 5 };

// a dynamic marking anchor: nodeOrSegmentId, approach arm index, lateral offset across the arm and shift along the arm.
// It stores no frozen world position, so it follows a moved node, a widened road or a split segment.
struct MarkPoint {
  int target = -1;          // node ID (segment == false) or segment ID (segment == true)
  bool segment = false;
  int approach = 0;         // pad arm index for node anchors
  double lateralW = 0;      // metres to the left of the arm direction (node) or left of travel (segment)
  double splitShift = 0;    // metres outward from the node (node) or arc length along the segment (segment)
};

struct MarkLine {
  MarkPoint a, b;
  int style = kLineSolid;
  uint32_t color = 0xE8E8DC, color2 = 0xE8E8DC;
  float width = 0.14f, dash = 1.5f, gap = 1.5f;
};

struct MarkCrosswalk {
  MarkPoint a, b;
  int style = kCrossZebra;
  uint32_t color = 0xE8E8DC, color2 = 0xD0D0C8;
  float width = 2.4f;
};

struct MarkFiller {
  std::vector<MarkPoint> outline;
  int style = kFillStripes;
  uint32_t color = 0xE0C030;
};

// one saved template line in normalized pad coordinates (x, z divided by radius), with rotation and mirror applied later
struct TplLine {
  float ax = 0, az = 0, bx = 0, bz = 0;
  int style = kLineSolid;
  uint32_t color = 0xE8E8DC, color2 = 0xE8E8DC;
  float width = 0.14f, dash = 1.5f, gap = 1.5f;
};

struct MarkTemplate {
  std::string name;
  float radius = 1;
  std::vector<TplLine> lines;
};

// one arc-length sample of the centreline: plan position, arc length, unit left normal, centreline height over the sea, and
// the approximate embankment toe widths on the left (+normal) and right (-normal) sides (used for bounds and mesh columns)
struct Sample {
  double x = 0, z = 0, s = 0;
  double nx = 0, nz = 1;
  double h = 0;
  double el = 0, er = 0;
  double terrain = 0;      // raw terrain height under the centreline
  uint8_t mode = kSurfaceFill;
  uint8_t wall = 0;        // cut deep enough for a retaining wall
  uint8_t rail = 0;        // high fill or bridge with a guardrail
};

// a query point in the road's local plane: arc length, signed lateral offset (+ is left) and profile height
struct Query {
  bool inside = false;
  double s = 0, w = 0, h = 0;
  double over = 0;  // metres past a segment end along the tangent (0 inside the polyline span)
  int mode = kSurfaceFill;
  int wall = 0, rail = 0;
  double terrain = 0;
};

// a connection point shared by one or more segments; h is the common deck elevation so meeting roads never make a step
struct RoadNode {
  V2 p;
  double h = 0;
  double radius = 0;
  std::vector<V2> patch;  // convex junction patch at h, in chart-local metres
  uint32_t marks = kMarkAll;  // per-node marking rule (Marking bits); 0 draws none
  double laneOffset = 0;       // +-w lane offset for guide arcs; 0 uses half the road half width
};

// one cubic Bezier P0..P3 with its own half-width, sample array and the node IDs its two ends are pinned to
struct RoadSegment {
  static constexpr int kLut = 512;         // steps of t in the arc-length lookup table
  static constexpr double kSpacing = 1.0;  // metres between arc-length samples
  static constexpr int kMinSeg = 2, kMaxSeg = 1024;
  static constexpr double kSmooth = 12.0;  // metres, half width of the moving average over raw terrain
  static constexpr double kMaxToe = 80.0;  // metres, longest embankment toe that is followed
  static constexpr double kBridgeRise = 8.0;    // fill higher than this over raw terrain becomes a bridge
  static constexpr double kBridgeWater = 2.0;   // clearance over below-sea-level terrain
  static constexpr double kTunnelDepth = 6.0;   // overburden deeper than this becomes a tunnel
  static constexpr double kWallCut = 1.0;       // cut deeper than this gets a retaining wall
  static constexpr double kWallRun = 0.45;      // narrow run used by a retaining wall instead of a wide slope
  static constexpr double kFillRail = 2.0;      // high fill above terrain that gets a guardrail
  static constexpr double kPierSpacing = 20.0;
  static constexpr double kLotSpacing = 18.0, kLotDepth = 6.0, kLotHalf = 5.0, kShoulder = 1.5;

  V2 ctrl[4];  // P0, P1, P2, P3 in the chart's local plane
  int node0 = -1, node1 = -1;
  int type = 0;            // index into roadTypes(), -1 for a custom width/layout
  std::vector<Lane> lanes; // real lane array: offsets and directions, regenerated from the type
  double halfWidth = 3.5;
  double maxGrade = 0.10;  // |dh/ds| limit (10 percent)
  double repose = 1.5;     // m: horizontal run per metre of embankment height (1.5 : 1)
  double length = 0, ds = 1;
  double flatStart = 0, flatEnd = 0;  // metres of flat approach at each shared node
  std::vector<double> lut;  // cumulative arc length at kLut + 1 values of t
  std::vector<Sample> sample;
  struct BridgePier { V2 p; double top = 0, bottom = 0; };
  struct Lot { V2 c; double yaw = 0, halfLen = 5, halfWid = 3, h = 0; int side = 1; };
  std::vector<BridgePier> piers;
  std::vector<Lot> lots;
  double minX = 0, maxX = 0, minZ = 0, maxZ = 0;

  V2 at(double t) const {
    const double u = 1 - t;
    return ctrl[0] * (u * u * u) + ctrl[1] * (3 * u * u * t) + ctrl[2] * (3 * u * t * t) + ctrl[3] * (t * t * t);
  }

  // parameter t of arc length s through the lookup table
  double tOfS(double s) const {
    if (lut.size() < 2 || !(length > 0)) return 0;
    s = std::clamp(s, 0.0, length);
    auto it = std::lower_bound(lut.begin(), lut.end(), s);
    const int i = int(it - lut.begin());
    if (i <= 0) return 0;
    if (i >= int(lut.size())) return 1;
    const double s0 = lut[i - 1], s1 = lut[i], f = s1 > s0 ? (s - s0) / (s1 - s0) : 0;
    return ((i - 1) + f) / double(kLut);
  }

  // flatten the plan curve into arc-length samples with unit left normals (rotateLeft(tangent) = (-tz, tx))
  void flatten() {
    sample.clear();
    lut.assign(kLut + 1, 0.0);
    length = 0;
    V2 prev = at(0);
    for (int i = 1; i <= kLut; i++) {
      const V2 p = at(i / double(kLut));
      lut[i] = lut[i - 1] + len2(p - prev);
      prev = p;
    }
    length = lut[kLut];
    minX = maxX = minZ = maxZ = 0;
    if (!(length > 1e-4)) return;
    const int n = std::clamp(int(std::ceil(length / kSpacing)), kMinSeg, kMaxSeg);
    ds = length / n;
    sample.resize(size_t(n + 1));
    for (int i = 0; i <= n; i++) {
      const double s = i * ds;
      const V2 p = at(tOfS(s));
      sample[size_t(i)].x = p.x;
      sample[size_t(i)].z = p.z;
      sample[size_t(i)].s = s;
    }
    auto pos = [&](int k) { return V2{ sample[size_t(k)].x, sample[size_t(k)].z }; };
    for (int i = 0; i <= n; i++) {
      const V2 d = i == 0 ? pos(1) - pos(0) : i == n ? pos(n) - pos(n - 1) : pos(i + 1) - pos(i - 1);
      const double l = len2(d);
      const double tx = l > 1e-12 ? d.x / l : 1, tz = l > 1e-12 ? d.z / l : 0;
      sample[size_t(i)].nx = -tz;
      sample[size_t(i)].nz = tx;
    }
  }

  // build h(s): raw terrain, moving average, endpoints pinned to the shared node heights, the forward/backward
  // |dh/ds| <= maxGrade clamp (with smoothing passes so grade crests are not sharp kinks), and flat junction approaches
  void buildProfile(const planet::Chart& chart, double hStart, double hEnd, double flat0, double flat1) {
    flatten();
    const int n = int(sample.size()) - 1;
    if (n < kMinSeg) return;
    // raw terrain under each sample, then a moving average
    std::vector<double> h(size_t(n + 1));
    for (int i = 0; i <= n; i++) {
      Sample& q = sample[size_t(i)];
      q.terrain = planet::height(chart.dir(q.x, q.z));
      h[size_t(i)] = q.terrain;
    }
    const int w = std::max(1, int(std::llround(kSmooth / ds)));
    std::vector<double> tmp(size_t(n + 1));
    for (int pass = 0; pass < 2; pass++) {
      for (int i = 0; i <= n; i++) {
        double sum = 0;
        int cnt = 0;
        for (int k = std::max(0, i - w); k <= std::min(n, i + w); k++) {
          sum += h[size_t(k)];
          cnt++;
        }
        tmp[size_t(i)] = sum / cnt;
      }
      h.swap(tmp);
      h[0] = hStart;
      h[size_t(n)] = hEnd;
    }
    // clamp the longitudinal grade |dh/ds| <= maxGrade, with both endpoints pinned to their shared node elevation. A
    // steeper natural rise is cut into the hill; a steeper fall stays raised as an embankment over the gully. A short
    // smoothing pass between clamps rounds the grade crests without letting any slope pass the limit.
    double g = maxGrade;
    g = std::max(g, (std::fabs(hEnd - hStart) / length) * 1.0001 + 1e-12);
    const double step = g * ds;
    auto clampPass = [&]() {
      h[0] = hStart;
      h[size_t(n)] = hEnd;
      for (int pass = 0; pass < 16; pass++) {
        for (int i = 1; i < n; i++) h[size_t(i)] = std::clamp(h[size_t(i)], h[size_t(i - 1)] - step, h[size_t(i - 1)] + step);
        for (int i = n - 1; i > 0; i--) h[size_t(i)] = std::clamp(h[size_t(i)], h[size_t(i + 1)] - step, h[size_t(i + 1)] + step);
      }
    };
    clampPass();
    for (int it = 0; it < 12; it++) {
      for (int i = 1; i < n; i++) tmp[size_t(i)] = 0.25 * h[size_t(i - 1)] + 0.5 * h[size_t(i)] + 0.25 * h[size_t(i + 1)];
      for (int i = 1; i < n; i++) h[size_t(i)] = tmp[size_t(i)];
      clampPass();
    }
    // hold the junction approach flat for the computed flat lengths, rounded up to the sample grid so every roadbed point
    // under the junction pad stays at the node height and the pad meets the road with no step
    const int j0 = std::clamp(int(std::ceil((flat0 - 1e-9) / ds)), 0, n);
    const int j1 = std::clamp(int(std::ceil((flat1 - 1e-9) / ds)), 0, n);
    for (int i = 0; i <= j0; i++) h[size_t(i)] = hStart;
    for (int i = n - j1; i <= n; i++) h[size_t(i)] = hEnd;
    clampPass();
    // classify fill, bridge and tunnel from the profile height against the raw terrain, and mark retaining walls and rails
    for (int i = 0; i <= n; i++) {
      Sample& q = sample[size_t(i)];
      q.h = h[size_t(i)];
      const double d = q.h - q.terrain;
      if (d > kBridgeRise || (q.terrain < -0.5 && q.h > q.terrain + kBridgeWater))
        q.mode = kSurfaceBridge;
      else if (-d > kTunnelDepth)
        q.mode = kSurfaceTunnel;
      else
        q.mode = kSurfaceFill;
      q.wall = q.mode == kSurfaceFill && -d > kWallCut;
      q.rail = q.mode == kSurfaceBridge || (q.mode == kSurfaceFill && d > kFillRail);
    }
    // approximate embankment toe widths for bounds and mesh columns: E = m * |h(s) - H_terrain| at the toe. Bridges and
    // tunnels do not disturb the terrain, and a retaining wall holds the cut inside a narrow strip.
    for (int i = 0; i <= n; i++) {
      Sample& q = sample[size_t(i)];
      if (q.mode != kSurfaceFill) {
        q.el = q.er = 0;
        continue;
      }
      if (q.wall) {
        q.el = q.er = kWallRun;
        continue;
      }
      for (int side = -1; side <= 1; side += 2) {
        double E = 0;
        for (int k = 0; k < 6; k++) {
          const double qx = q.x + q.nx * side * (halfWidth + E), qz = q.z + q.nz * side * (halfWidth + E);
          E = std::clamp(repose * std::fabs(q.h - planet::height(chart.dir(qx, qz))), 0.0, kMaxToe);
        }
        (side > 0 ? q.el : q.er) = E;
      }
    }
    // bridge piers every kPierSpacing, and flat roadside lot pads every kLotSpacing outside the shoulder
    piers.clear();
    lots.clear();
    double nextPier = std::min(kPierSpacing * 0.5, length * 0.5);
    double nextLot = 6.0;
    for (int i = 0; i <= n; i++) {
      const Sample& q = sample[size_t(i)];
      if (q.mode == kSurfaceBridge && q.s >= nextPier && q.s > 4.0 && q.s < length - 4.0) {
        if (q.terrain < q.h - 0.2) piers.push_back({ { q.x, q.z }, q.h, q.terrain });
        while (nextPier <= q.s) nextPier += kPierSpacing;
      }
      if (q.mode == kSurfaceFill && q.s >= nextLot && q.s > 6.0 && q.s <= length - 6.0) {
        const double tx = q.nz, tz = -q.nx, yaw = std::atan2(tz, tx);
        for (int side = -1; side <= 1; side += 2) {
          const double off = side * (halfWidth + kShoulder + kLotDepth * 0.5);
          Lot lot;
          lot.c = { q.x + q.nx * off, q.z + q.nz * off };
          lot.yaw = yaw;
          lot.halfLen = kLotHalf;
          lot.halfWid = kLotDepth * 0.5;
          lot.h = q.h;
          lot.side = side;
          lots.push_back(lot);
        }
        while (nextLot <= q.s) nextLot += kLotSpacing;
      }
    }
    // bounds padded by the largest possible toe, so a point inside the bounds can still be on a bank
    minX = maxX = sample[0].x;
    minZ = maxZ = sample[0].z;
    for (const Sample& q : sample) {
      minX = std::min(minX, q.x);
      maxX = std::max(maxX, q.x);
      minZ = std::min(minZ, q.z);
      maxZ = std::max(maxZ, q.z);
    }
    const double pad = halfWidth + kMaxToe;
    minX -= pad;
    maxX += pad;
    minZ -= pad;
    maxZ += pad;
  }

  // closest point on the arc-length polyline: arc length s and signed lateral offset w
  Query nearest(double qx, double qz) const {
    Query best;
    if (sample.size() < 2 || qx < minX || qx > maxX || qz < minZ || qz > maxZ) return best;
    double bestD = 1e300, bt = 0, bx = 0, bz = 0, bestOver = 1e300;
    int bi = 0;
    for (int i = 0; i + 1 < int(sample.size()); i++) {
      const Sample& a = sample[size_t(i)];
      const Sample& b = sample[size_t(i + 1)];
      const double dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz;
      if (l2 <= 1e-18) continue;
      const double raw = ((qx - a.x) * dx + (qz - a.z) * dz) / l2;
      const double t = std::clamp(raw, 0.0, 1.0);
      const double over = (raw < 0 ? -raw : raw > 1 ? raw - 1 : 0) * std::sqrt(l2);
      const double cx = a.x + dx * t, cz = a.z + dz * t, d2 = (qx - cx) * (qx - cx) + (qz - cz) * (qz - cz);
      if (d2 < bestD) {
        bestD = d2;
        bi = i;
        bt = t;
        bx = cx;
        bz = cz;
        bestOver = over;
      }
    }
    if (bestD >= 1e299) return best;
    const Sample& a = sample[size_t(bi)];
    const Sample& b = sample[size_t(bi + 1)];
    double nx = a.nx + (b.nx - a.nx) * bt, nz = a.nz + (b.nz - a.nz) * bt;
    const double nl = std::sqrt(nx * nx + nz * nz);
    if (nl > 1e-12) {
      nx /= nl;
      nz /= nl;
    } else {
      nx = a.nx;
      nz = a.nz;
    }
    best.inside = true;
    best.s = (bi + bt) * ds;
    best.w = (qx - bx) * nx + (qz - bz) * nz;
    best.h = a.h + (b.h - a.h) * bt;
    best.over = bestOver;
    const Sample& ns = bt < 0.5 ? a : b;
    best.mode = ns.mode;
    best.wall = ns.wall;
    best.rail = ns.rail;
    best.terrain = a.terrain + (b.terrain - a.terrain) * bt;
    return best;
  }

  // deck height and influence weight at a query, for the network's combined H_final: weight 1 inside the roadbed, then
  // 1 - smoothstep(u) across the bank with u = (|w| - W) / E and E = repose * |h(s) - H_terrain(Q)|
  void influence(const Query& q, double hTerrain, double& weight, double& deck) const {
    const double a = std::fabs(q.w);
    double E = std::min(repose * std::fabs(q.h - hTerrain), kMaxToe);
    if (q.mode == kSurfaceBridge || q.mode == kSurfaceTunnel) E = 0;  // no earth bank in the air or inside the hill
    else if (q.wall) E = kWallRun;
    deck = q.h;
    if (q.over > 0.5) {  // a short cap at the ends fills corners; beyond that the segment stops
      weight = 0;
      return;
    }
    if (a <= halfWidth) {
      weight = 1;
      return;
    }
    if (E <= 1e-5 || a >= halfWidth + E) {
      weight = 0;
      return;
    }
    weight = 1.0 - smooth01((a - halfWidth) / E);
  }
};

// rebuild a segment's real lane array from its road type, spreading lanes evenly across the carriageway
inline void rebuildLanesFromType(RoadSegment& s) {
  s.lanes.clear();
  const RoadType& t = roadTypeAt(s.type);
  const int total = t.forward + t.backward;
  if (total <= 0) return;
  s.halfWidth = t.halfWidth;
  const double lw = 2.0 * s.halfWidth / double(total);
  // forward lanes keep right (negative w), backward lanes keep right on the opposite side (positive w)
  for (int k = 0; k < t.forward; k++) s.lanes.push_back({ -s.halfWidth + (k + 0.5) * lw, 1 });
  for (int k = 0; k < t.backward; k++) s.lanes.push_back({ s.halfWidth - (k + 0.5) * lw, -1 });
}

inline void scaleLanes(RoadSegment& s, double newHalfWidth) {
  const double old = s.halfWidth;
  if (!(old > 1e-9)) return;
  const double f = newHalfWidth / old;
  for (Lane& l : s.lanes) l.w *= f;
  s.halfWidth = newHalfWidth;
}

struct PadArm {  // one road arm that leaves a junction pad, for stop bars and turn guide arcs
  V2 dir;               // unit direction from the node out along the arm
  double halfWidth = 0, exitDist = 0;  // road half width, distance to where the pad polygon ends along dir
  int leaving = 0, approaching = 0;    // real lanes travelling outward along the arm and toward the node
};

struct Pad {  // flat junction patch polygon at height h, banks outside
  V2 c;
  std::vector<V2> poly;  // convex hull, CCW in the chart plane
  double h = 0, repose = 1.5;
  uint32_t marks = 0;  // Marking bits for this junction
  double laneOffset = 1.75;
  std::vector<PadArm> arms;  // the segments that meet here
};

// one strip vertex, three vec4 for the shader: local chart x, height - datum, local chart z, kind (0 road, 1 bank);
// normal xyz, lateral distance from the centreline; arc length s, signed lateral offset w (+ left), half width, distance
// to the nearest segment end (negative on banks and junction patches, where no lane markings are drawn)
struct Vertex {
  float x = 0, y = 0, z = 0, kind = 0;
  float nx = 0, ny = 1, nz = 0, side = 0;
  float s = 0, w = 0, halfWidth = 0, edgeDist = -1;
};

static_assert(sizeof(Vertex) == 48);

// one terrain-override record for ROADG, two vec4: view-chart x, z, tangent x, z; height - datum, half width, repose,
// segment code (-1 for a junction pad)
struct GpuSample {
  float x = 0, y = 0, z = 0, w = 0;
  float h = 0, W = 0, repose = 0, code = 0;
};

static_assert(sizeof(GpuSample) == 32);

inline std::vector<V2> convexHull(std::vector<V2> pts) {
  std::sort(pts.begin(), pts.end(), [](V2 a, V2 b) { return a.x < b.x || (a.x == b.x && a.z < b.z); });
  std::vector<V2> u;
  for (const V2& p : pts) {
    if (u.empty() || std::fabs(p.x - u.back().x) > 1e-9 || std::fabs(p.z - u.back().z) > 1e-9) u.push_back(p);
  }
  if (u.size() < 3) return u;
  std::vector<V2> h;
  auto cross = [](V2 o, V2 a, V2 b) { return cross2(a - o, b - o); };
  for (const V2& p : u) {
    while (h.size() >= 2 && cross(h[h.size() - 2], h.back(), p) <= 1e-9) h.pop_back();
    h.push_back(p);
  }
  const size_t lower = h.size();
  for (size_t i = u.size() - 1; i-- > 0;) {
    while (h.size() > lower && cross(h[h.size() - 2], h.back(), u[i]) <= 1e-9) h.pop_back();
    h.push_back(u[i]);
  }
  if (!h.empty()) h.pop_back();
  return h;
}

// distance along a ray from p (inside the polygon) to where it leaves the convex polygon; 0 when it misses
inline double rayExitDistance(V2 p, V2 dir, const std::vector<V2>& poly) {
  double best = 1e300;
  for (size_t i = 0; i < poly.size(); i++) {
    const V2 A = poly[i], E = poly[(i + 1) % poly.size()] - A;
    const double den = cross2(dir, E);
    if (std::fabs(den) < 1e-12) continue;
    const double t = cross2(A - p, E) / den, u = cross2(A - p, dir) / den;
    if (t > 1e-9 && u >= -1e-9 && u <= 1.0 + 1e-9) best = std::min(best, t);
  }
  return best < 1e299 ? best : 0.0;
}

// Euclidean distance to a convex polygon (0 inside); hull vertices are CCW
inline double polygonDistance(const std::vector<V2>& poly, V2 p, bool& inside) {
  double best = 1e300;
  inside = true;
  for (size_t i = 0; i < poly.size(); i++) {
    const V2 A = poly[i], E = poly[(i + 1) % poly.size()] - A;
    if (cross2(E, p - A) < -1e-9) inside = false;
    const double l2 = dot2(E, E), t = l2 > 1e-18 ? std::clamp(dot2(p - A, E) / l2, 0.0, 1.0) : 0.0;
    best = std::min(best, len2(p - (A + E * t)));
  }
  return inside ? 0.0 : best;
}

// the connected road network of the current body/chart
struct RoadNetwork {
  planet::Chart chart;
  int body = 0;
  std::vector<RoadNode> nodes;
  std::vector<RoadSegment> segs;
  std::vector<Pad> pads;
  std::vector<MarkLine> markLines;
  std::vector<MarkCrosswalk> markCrosswalks;
  std::vector<MarkFiller> markFillers;
  std::vector<MarkTemplate> templates;
  double minX = 0, maxX = 0, minZ = 0, maxZ = 0;

  int addNode(V2 p, double h = 1e300, uint32_t marks = kMarkAll, double laneOffset = 0) {
    RoadNode nd;
    nd.p = p;
    nd.h = h > 1e200 ? planet::height(chart.dir(p.x, p.z)) : h;
    nd.marks = marks;
    nd.laneOffset = laneOffset;
    nodes.push_back(nd);
    return int(nodes.size()) - 1;
  }

  // P0 and P3 are the node positions; p1 and p2 are the two free Bezier handles. roadType >= 0 selects a named road type
  // (its widths and real lane array); roadType < 0 derives a two-way layout from halfWidth.
  int addSegment(int n0, int n1, V2 p1, V2 p2, double halfWidth = 3.5, double maxGrade = 0.10, double repose = 1.5,
                 int roadType = -1) {
    RoadSegment s;
    s.node0 = n0;
    s.node1 = n1;
    s.ctrl[0] = nodes[size_t(n0)].p;
    s.ctrl[1] = p1;
    s.ctrl[2] = p2;
    s.ctrl[3] = nodes[size_t(n1)].p;
    s.maxGrade = maxGrade;
    s.repose = repose;
    if (roadType >= 0 && roadType < roadTypeCount()) {
      s.type = roadType;
      rebuildLanesFromType(s);
    } else {
      s.type = -1;  // custom width
      s.halfWidth = halfWidth;
      // right-hand two-lane fallback: forward lane right of centre, backward lane left of centre
      s.lanes.push_back({ -halfWidth * 0.5, 1 });
      s.lanes.push_back({ halfWidth * 0.5, -1 });
    }
    segs.push_back(std::move(s));
    return int(segs.size()) - 1;
  }

  // change a segment's road type and real lane layout, then rebuild pads, profiles and render samples
  bool setSegmentType(int segIndex, int roadType) {
    if (segIndex < 0 || segIndex >= int(segs.size())) return false;
    RoadSegment& s = segs[size_t(segIndex)];
    s.type = std::clamp(roadType, 0, roadTypeCount() - 1);
    rebuildLanesFromType(s);
    build();
    return true;
  }

  // record index of a pad header in gpuSamples(): all segment samples come first, then each pad header, polygon and arms
  size_t gpuPadHeaderIndex(size_t pad) const {
    size_t idx = 0;
    for (const RoadSegment& s : segs)
      if (s.sample.size() >= 2) idx += s.sample.size();
    for (size_t i = 0; i < pad && i < pads.size(); i++) idx += 1 + pads[i].poly.size() + pads[i].arms.size();
    return idx;
  }

  // per-node marking rule; marks 0 turns the procedural markings off
  void setMarking(int node, uint32_t marks, double laneOffset = 0) {
    if (node < 0 || node >= int(nodes.size())) return;
    nodes[size_t(node)].marks = marks;
    nodes[size_t(node)].laneOffset = std::max(0.0, laneOffset);
  }

  // pad arms of a node in the same order as the GPU arm records (pads keep their arms; a straight node derives them)
  std::vector<PadArm> nodeArms(int node) const {
    std::vector<PadArm> out;
    if (node < 0 || node >= int(nodes.size())) return out;
    const V2 np = nodes[size_t(node)].p;
    for (const Pad& pd : pads)
      if (len2(pd.c - np) < 1e-6 && !pd.arms.empty()) return pd.arms;
    for (const RoadSegment& s : segs) {
      const int n = int(s.sample.size());
      if (n < 2) continue;
      bool atNode = false, atEnd = false;
      if (s.node0 == node) atNode = true;
      else if (s.node1 == node) { atNode = true; atEnd = true; }
      if (!atNode) continue;
      const V2 d = atEnd ? V2{ s.sample[size_t(n - 1)].x - s.sample[size_t(n - 2)].x,
                               s.sample[size_t(n - 1)].z - s.sample[size_t(n - 2)].z }
                         : V2{ s.sample[0].x - s.sample[1].x, s.sample[0].z - s.sample[1].z };
      const double l = len2(d);
      PadArm arm;
      arm.dir = l > 1e-12 ? d * (1 / l) : V2{ 1, 0 };
      arm.halfWidth = s.halfWidth;
      arm.exitDist = s.halfWidth;
      out.push_back(arm);
    }
    return out;
  }

  // anchor position in the chart plane: node anchors ride the pad perimeter (arm exit distance plus splitShift, lateralW
  // to the left of the arm); segment anchors ride the segment centreline at arc length splitShift, offset left by lateralW
  bool resolveAnchor(const MarkPoint& mp, V2& out) const {
    if (!mp.segment) {
      if (mp.target < 0 || mp.target >= int(nodes.size())) return false;
      const std::vector<PadArm> arms = nodeArms(mp.target);
      if (arms.empty()) return false;
      const int ai = ((mp.approach % int(arms.size())) + int(arms.size())) % int(arms.size());
      const PadArm& arm = arms[size_t(ai)];
      const V2 left = perpLeft(arm.dir);
      const double reach = arm.exitDist > 0 ? arm.exitDist : arm.halfWidth;
      out = nodes[size_t(mp.target)].p + arm.dir * (reach + mp.splitShift) + left * mp.lateralW;
      return true;
    }
    if (mp.target < 0 || mp.target >= int(segs.size())) return false;
    const RoadSegment& sg = segs[size_t(mp.target)];
    if (sg.sample.size() < 2) return false;
    const double s = std::clamp(mp.splitShift, 0.0, sg.length);
    const double fi = std::clamp(s / sg.ds, 0.0, double(sg.sample.size() - 1));
    const int i = std::min(int(fi), int(sg.sample.size()) - 2);
    const double f = fi - i;
    const Sample& a = sg.sample[size_t(i)];
    const Sample& b = sg.sample[size_t(i + 1)];
    double nx = a.nx + (b.nx - a.nx) * f, nz = a.nz + (b.nz - a.nz) * f;
    const double nl = std::hypot(nx, nz);
    if (nl > 1e-12) { nx /= nl; nz /= nl; }
    out = { a.x + (b.x - a.x) * f + nx * mp.lateralW, a.z + (b.z - a.z) * f + nz * mp.lateralW };
    return true;
  }

  // virtual point splitting: one anchor becomes two anchors shifted apart by spread along the arm and across it
  void splitPoint(const MarkPoint& src, MarkPoint& a, MarkPoint& b, double spread = 0.12) const {
    a = src;
    b = src;
    a.splitShift -= spread;
    b.splitShift += spread;
  }

  int addLine(MarkPoint a, MarkPoint b, int style = kLineSolid, uint32_t color = 0xE8E8DC, float width = 0.14f,
              float dash = 1.5f, float gap = 1.5f, uint32_t color2 = 0xE8E8DC) {
    MarkLine l;
    l.a = a; l.b = b; l.style = style; l.color = color; l.color2 = color2; l.width = width; l.dash = dash; l.gap = gap;
    markLines.push_back(l);
    return int(markLines.size()) - 1;
  }

  int addCrosswalk(MarkPoint a, MarkPoint b, int style = kCrossZebra, uint32_t color = 0xE8E8DC,
                   uint32_t color2 = 0xD0D0C8, float width = 2.4f) {
    MarkCrosswalk c;
    c.a = a; c.b = b; c.style = style; c.color = color; c.color2 = color2; c.width = width;
    markCrosswalks.push_back(c);
    return int(markCrosswalks.size()) - 1;
  }

  int addFiller(const std::vector<MarkPoint>& outline, int style = kFillStripes, uint32_t color = 0xE0C030) {
    MarkFiller f;
    f.outline = outline; f.style = style; f.color = color;
    markFillers.push_back(std::move(f));
    return int(markFillers.size()) - 1;
  }

  // template capture: normalized line endpoints relative to the node centre and a radius, so rotation and mirror work
  bool saveTemplate(int node, const std::string& name) {
    if (node < 0 || node >= int(nodes.size())) return false;
    const V2 np = nodes[size_t(node)].p;
    double radius = 8.0;
    for (const Pad& pd : pads)
      if (len2(pd.c - np) < 1e-6) radius = std::max(radius, nodes[size_t(node)].radius);
    MarkTemplate tpl;
    tpl.name = name;
    tpl.radius = float(radius);
    for (const MarkLine& l : markLines) {
      if (l.a.segment || l.b.segment || l.a.target != node || l.b.target != node) continue;
      V2 a, b;
      if (!resolveAnchor(l.a, a) || !resolveAnchor(l.b, b)) continue;
      TplLine tl;
      tl.ax = float((a.x - np.x) / radius); tl.az = float((a.z - np.z) / radius);
      tl.bx = float((b.x - np.x) / radius); tl.bz = float((b.z - np.z) / radius);
      tl.style = l.style; tl.color = l.color; tl.color2 = l.color2;
      tl.width = l.width; tl.dash = l.dash; tl.gap = l.gap;
      tpl.lines.push_back(tl);
    }
    if (tpl.lines.empty()) return false;
    for (MarkTemplate& t : templates)
      if (t.name == name) { t = tpl; return true; }
    templates.push_back(std::move(tpl));
    return true;
  }

  // stamp a saved template on a node with quarter-turn rotation steps and an optional mirror; anchors stay dynamic
  bool applyTemplate(const std::string& name, int node, int rotation = 0, bool mirror = false) {
    if (node < 0 || node >= int(nodes.size())) return false;
    const MarkTemplate* tpl = nullptr;
    for (const MarkTemplate& t : templates)
      if (t.name == name) { tpl = &t; break; }
    if (tpl == nullptr) return false;
    const V2 np = nodes[size_t(node)].p;
    auto anchorAt = [&](float nx, float nz) {
      V2 p{ nx, nz };
      if (mirror) p.x = -p.x;
      for (int k = 0; k < ((rotation % 4) + 4) % 4; k++) p = { -p.z, p.x };
      p = { p.x * tpl->radius, p.z * tpl->radius };
      const V2 world = np + p;
      const std::vector<PadArm> arms = nodeArms(node);
      MarkPoint mp;
      mp.target = node;
      if (!arms.empty()) {
        int best = 0;
        double bestDot = -1e300;
        for (size_t i = 0; i < arms.size(); i++) {
          const double dp = dot2(world - np, arms[i].dir);
          if (dp > bestDot) { bestDot = dp; best = int(i); }
        }
        const PadArm& arm = arms[size_t(best)];
        const V2 rel = world - np;
        const double reach = arm.exitDist > 0 ? arm.exitDist : arm.halfWidth;
        mp.approach = best;
        mp.splitShift = dot2(rel, arm.dir) - reach;
        mp.lateralW = dot2(rel, perpLeft(arm.dir));
      } else {
        mp.target = -1;
      }
      return mp;
    };
    for (const TplLine& tl : tpl->lines) {
      const MarkPoint a = anchorAt(tl.ax, tl.az), b = anchorAt(tl.bx, tl.bz);
      if (a.target < 0 || b.target < 0) continue;
      addLine(a, b, tl.style, tl.color, tl.width, tl.dash, tl.gap, tl.color2);
    }
    return true;
  }

  // unit direction that leaves a node along its road, closest to the direction of toward; a node with no road points at toward
  V2 nodeTangent(int node, V2 toward) const {
    if (node < 0 || node >= int(nodes.size())) return { 0, 0 };
    const RoadNode& nd = nodes[size_t(node)];
    V2 want = toward - nd.p;
    const double wl = len2(want);
    if (wl > 1e-12) want = want * (1 / wl);
    V2 best{ 0, 0 };
    double bestDot = -1e300;
    for (const RoadSegment& s : segs) {
      const int n = int(s.sample.size());
      if (n < 2) continue;
      for (int end = 0; end < 2; end++) {
        if ((end == 0 ? s.node0 : s.node1) != node) continue;
        V2 d = end == 0 ? V2{ s.sample[1].x - s.sample[0].x, s.sample[1].z - s.sample[0].z }
                        : V2{ s.sample[size_t(n - 2)].x - s.sample[size_t(n - 1)].x,
                              s.sample[size_t(n - 2)].z - s.sample[size_t(n - 1)].z };
        const double l = len2(d);
        if (l <= 1e-12) continue;
        d = d * (1 / l);
        // the handle leaves the node in the continuation direction of the existing road (opposite its outward ray)
        const double dp = -dot2(d, want);
        if (dp > bestDot) {
          bestDot = dp;
          best = d * -1;
        }
      }
    }
    return bestDot > -1e299 ? best : want;
  }

  // split segs[segIndex] at curve parameter t with De Casteljau: the original curve stays exact, a new shared node is made
  // at the split point, and the segment becomes its two halves. Returns the new node ID, or -1.
  int splitSegment(int segIndex, double t, uint32_t marks = kMarkAll) {
    if (segIndex < 0 || segIndex >= int(segs.size())) return -1;
    t = std::clamp(t, 1e-4, 1.0 - 1e-4);
    const RoadSegment orig = segs[size_t(segIndex)];
    if (orig.sample.size() < 2) return -1;
    const V2 p0 = orig.ctrl[0], p1 = orig.ctrl[1], p2 = orig.ctrl[2], p3 = orig.ctrl[3];
    const V2 q0 = p0 + (p1 - p0) * t, q1 = p1 + (p2 - p1) * t, q2 = p2 + (p3 - p2) * t;
    const V2 r0 = q0 + (q1 - q0) * t, r1 = q1 + (q2 - q1) * t;
    const V2 m = r0 + (r1 - r0) * t;
    const Query at = orig.nearest(m.x, m.z);
    const double h = at.inside ? at.h : planet::height(chart.dir(m.x, m.z));
    const int mid = addNode(m, h, marks, 0);
    RoadSegment left = orig, right = orig;
    left.ctrl[0] = p0; left.ctrl[1] = q0; left.ctrl[2] = r0; left.ctrl[3] = m;
    left.node0 = orig.node0; left.node1 = mid;
    right.ctrl[0] = m; right.ctrl[1] = r1; right.ctrl[2] = q2; right.ctrl[3] = p3;
    right.node0 = mid; right.node1 = orig.node1;
    for (RoadSegment* s : { &left, &right }) {
      s->lut.clear(); s->sample.clear(); s->length = 0; s->flatStart = s->flatEnd = 0;
    }
    segs[size_t(segIndex)] = left;
    segs.push_back(right);
    const int rightId = int(segs.size()) - 1;
    const double leftLen = at.inside ? at.s : orig.length * t;
    auto moveAnchor = [&](MarkPoint& mp) {
      if (!mp.segment || mp.target != segIndex) return;
      if (mp.splitShift > leftLen) {
        mp.target = rightId;
        mp.splitShift -= leftLen;
      }
    };
    for (MarkLine& l : markLines) { moveAnchor(l.a); moveAnchor(l.b); }
    for (MarkCrosswalk& c : markCrosswalks) { moveAnchor(c.a); moveAnchor(c.b); }
    for (MarkFiller& f : markFillers) for (MarkPoint& mp : f.outline) moveAnchor(mp);
    return mid;
  }

  // node a click at p attaches to: an existing node within nodeSnap, else a segment split at its nearest point when p lies on
  // or near the roadbed (segSnap metres beyond the half width), else a new node at p with the given height (auto terrain
  // when h is left at 1e300)
  int snapPoint(V2 p, uint32_t marks = kMarkAll, double nodeSnap = 5.0, double segSnap = 1.5, double h = 1e300) {
    int bestNode = -1;
    double bestD = nodeSnap;
    if (nodeSnap > 0)
      for (size_t i = 0; i < nodes.size(); i++) {
        const double d = len2(p - nodes[i].p);
        if (d < bestD) {
          bestD = d;
          bestNode = int(i);
        }
      }
    if (bestNode >= 0) return bestNode;
    int bestSeg = -1;
    double bestLateral = 1e300, bestT = 0;
    if (segSnap > 0)
      for (size_t i = 0; i < segs.size(); i++) {
        const RoadSegment& s = segs[i];
        if (s.sample.size() < 2) continue;
        const Query q = s.nearest(p.x, p.z);
        if (!q.inside || q.over > 0.5) continue;
        const double lateral = std::fabs(q.w);
        if (lateral > s.halfWidth + segSnap) continue;
        if (lateral < bestLateral) {
          bestLateral = lateral;
          bestSeg = int(i);
          bestT = s.tOfS(q.s);
        }
      }
    if (bestSeg >= 0) return splitSegment(bestSeg, bestT, marks);
    return addNode(p, h, marks, 0);
  }

  // snapping query: node, then segment centreline, then guideline/angle direction from an optional start point, then grid
  SnapResult snapQuery(V2 p, const SnapSettings& st, const V2* start = nullptr, bool allowLinks = true) const {
    SnapResult r;
    r.p = p;
    if (allowLinks && st.nodes) {
      double best = st.nodeRadius;
      for (size_t i = 0; i < nodes.size(); i++) {
        const double d = len2(p - nodes[i].p);
        if (d < best) {
          best = d;
          r.node = int(i);
          r.onNode = true;
        }
      }
      if (r.onNode) {
        r.p = nodes[size_t(r.node)].p;
        return r;
      }
    }
    if (allowLinks && st.segments) {
      double best = st.segmentRadius;
      int bestSeg = -1;
      double bestS = 0, bestT = 0;
      for (size_t i = 0; i < segs.size(); i++) {
        const RoadSegment& sg = segs[i];
        if (sg.sample.size() < 2) continue;
        const Query q = sg.nearest(p.x, p.z);
        if (!q.inside || q.over > 0.5) continue;
        const double d = std::max(0.0, std::fabs(q.w) - sg.halfWidth);
        if (d < best) {
          best = d;
          bestSeg = int(i);
          bestS = q.s;
          bestT = sg.tOfS(q.s);
        }
      }
      if (bestSeg >= 0) {
        const RoadSegment& sg = segs[size_t(bestSeg)];
        const double fi = std::clamp(bestS / sg.ds, 0.0, double(sg.sample.size() - 1));
        const int i = std::min(int(fi), int(sg.sample.size()) - 2);
        const double f = fi - i;
        const Sample& a = sg.sample[size_t(i)];
        const Sample& b = sg.sample[size_t(i + 1)];
        r.p = { a.x + (b.x - a.x) * f, a.z + (b.z - a.z) * f };
        r.seg = bestSeg;
        r.s = bestS;
        r.t = bestT;
        r.onSegment = true;
        return r;
      }
    }
    if (start != nullptr) {
      const V2 v = p - *start;
      const double vl = len2(v);
      if (vl > 1e-6) {
        double bestAng = 1e300;
        V2 bestDir{ 0, 0 };
        bool found = false;
        bool asGuideline = false;
        if (st.guidelines) {
          // guideline directions from segments that touch or pass near the start point
          for (const RoadSegment& sg : segs) {
            const int n = int(sg.sample.size());
            if (n < 2) continue;
            for (int end = 0; end < 2; end++) {
              const Sample& sm = sg.sample[size_t(end == 0 ? 0 : n - 1)];
              if (std::hypot(sm.x - start->x, sm.z - start->z) > st.guidelineReach) continue;
              const Sample& in = sg.sample[size_t(end == 0 ? 1 : n - 2)];
              V2 d{ sm.x - in.x, sm.z - in.z };
              const double dl = len2(d);
              if (dl <= 1e-12) continue;
              d = d * (1 / dl);
              const double dp = dot2(v, d);
              const double px = start->x + d.x * dp, pz = start->z + d.z * dp;
              const double dvx = p.x - px, dvz = p.z - pz;
              const double off = std::hypot(dvx, dvz);
              const double ang = std::atan2(off, std::fabs(dp));
              if (ang <= st.guidelineToleranceDeg * 3.14159265358979323846 / 180.0 && ang < bestAng) {
                bestAng = ang;
                bestDir = { px, pz };
                found = true;
                asGuideline = true;
              }
            }
          }
        }
        if (st.angles && st.angleStepDeg > 0.01) {
          const double a = std::atan2(v.z, v.x);
          const double step = st.angleStepDeg * 3.14159265358979323846 / 180.0;
          const double snapped = std::round(a / step) * step;
          double diff = std::fabs(a - snapped);
          if (diff > 3.14159265358979323846) diff = 2 * 3.14159265358979323846 - diff;
          if (diff <= st.angleToleranceDeg * 3.14159265358979323846 / 180.0 && diff < bestAng) {
            bestAng = diff;
            bestDir = { start->x + std::cos(snapped) * vl, start->z + std::sin(snapped) * vl };
            found = true;
            asGuideline = false;
          }
        }
        if (found) {
          r.p = bestDir;
          r.onGuideline = asGuideline;
          r.onAngle = !asGuideline;
          return r;
        }
      }
    }
    if (st.grid && st.gridSpacing > 0.01) {
      const V2 g{ std::round(p.x / st.gridSpacing) * st.gridSpacing, std::round(p.z / st.gridSpacing) * st.gridSpacing };
      if (len2(g - p) > 1e-9) {
        r.p = g;
        r.onGrid = true;
      }
    }
    return r;
  }

  // nearest segment to a plan point, for upgrade and delete tools
  int segmentAt(V2 p, double extra = 2.0, Query* out = nullptr) const {
    int bestSeg = -1;
    double best = 1e300;
    Query bestQ;
    for (size_t i = 0; i < segs.size(); i++) {
      const RoadSegment& sg = segs[i];
      if (sg.sample.size() < 2) continue;
      const Query q = sg.nearest(p.x, p.z);
      if (!q.inside || q.over > 1.0) continue;
      const double d = std::max(0.0, std::fabs(q.w) - sg.halfWidth);
      if (d <= extra && d < best) {
        best = d;
        bestSeg = int(i);
        bestQ = q;
      }
    }
    if (bestSeg >= 0 && out != nullptr) *out = bestQ;
    return bestSeg;
  }

  // two-click road placement: attach or create both ends, derive P1 and P2 from the node tangents (or keep straight),
  // add the segment, and rebuild the junction pads and profiles. Returns the new segment ID, or -1.
  int placeSegment(V2 a, V2 b, double halfWidth = 3.5, double maxGrade = 0.10, double repose = 1.5,
                   uint32_t junctionMarks = kMarkAll, double h0 = 1e300, double h1 = 1e300,
                   const SnapSettings* snaps = nullptr, bool straight = false, int roadType = -1) {
    const int type = std::clamp(roadType, 0, roadTypeCount() - 1);
    const double w = roadType >= 0 ? roadTypeAt(type).halfWidth : halfWidth;
    const double nodeSnap = snaps ? (snaps->nodes ? snaps->nodeRadius : 0.0) : 5.0;
    const double segSnap = snaps ? (snaps->segments ? snaps->segmentRadius : 1.5) : 1.5;
    const size_t segBefore = segs.size();
    const int n0 = snapPoint(a, junctionMarks, nodeSnap, segSnap, h0);
    if (segs.size() != segBefore) build();  // a split must be flattened before the second click can snap to its halves
    const int n1 = snapPoint(b, junctionMarks, nodeSnap, segSnap, h1);
    if (n0 < 0 || n1 < 0 || n0 == n1) return -1;
    const V2 p0 = nodes[size_t(n0)].p, p1 = nodes[size_t(n1)].p;
    const double len = len2(p1 - p0);
    if (len < 1.0) return -1;
    int id = -1;
    if (straight) {
      id = addSegment(n0, n1, p0 + (p1 - p0) * (1.0 / 3.0), p0 + (p1 - p0) * (2.0 / 3.0), w, maxGrade, repose,
                      roadType >= 0 ? type : -1);
    } else {
      const V2 t0 = nodeTangent(n0, p1), t1 = nodeTangent(n1, p0);
      const double handle = std::clamp(len * 0.36, 1.0, 60.0);
      id = addSegment(n0, n1, p0 + t0 * handle, p1 + t1 * handle, w, maxGrade, repose, roadType >= 0 ? type : -1);
    }
    build();
    return id;
  }

  // three-click curved placement: a = start, bend = tangent control point, b = end. The quadratic curve
  // a -> bend -> b is converted exactly to a cubic Bezier.
  int placeCurved(V2 a, V2 bend, V2 b, double halfWidth = 3.5, double maxGrade = 0.10, double repose = 1.5,
                  uint32_t junctionMarks = kMarkAll, double h0 = 1e300, double h1 = 1e300,
                  const SnapSettings* snaps = nullptr, int roadType = -1) {
    const int type = std::clamp(roadType, 0, roadTypeCount() - 1);
    const double w = roadType >= 0 ? roadTypeAt(type).halfWidth : halfWidth;
    const double nodeSnap = snaps ? (snaps->nodes ? snaps->nodeRadius : 0.0) : 5.0;
    const double segSnap = snaps ? (snaps->segments ? snaps->segmentRadius : 1.5) : 1.5;
    const size_t segBefore = segs.size();
    const int n0 = snapPoint(a, junctionMarks, nodeSnap, segSnap, h0);
    if (segs.size() != segBefore) build();
    const int n1 = snapPoint(b, junctionMarks, nodeSnap, segSnap, h1);
    if (n0 < 0 || n1 < 0 || n0 == n1) return -1;
    const V2 p0 = nodes[size_t(n0)].p, p3 = nodes[size_t(n1)].p;
    if (len2(p3 - p0) < 1.0) return -1;
    const V2 p1 = p0 + (bend - p0) * (2.0 / 3.0);
    const V2 p2 = p3 + (bend - p3) * (2.0 / 3.0);
    const int id = addSegment(n0, n1, p1, p2, w, maxGrade, repose, roadType >= 0 ? type : -1);
    build();
    return id;
  }

  // three-click grid placement: a = corner, b = width corner, c = point on the length side. Builds a rectangular block
  // of four straight segments. h[0..3] are the four corner heights (p0, p1, p2, p3). Returns the segment count added.
  int placeGrid(V2 a, V2 b, V2 c, const double h[4], double halfWidth = 3.5, double maxGrade = 0.10,
                double repose = 1.5, uint32_t junctionMarks = kMarkAll, const SnapSettings* snaps = nullptr,
                int roadType = -1) {
    const int type = std::clamp(roadType, 0, roadTypeCount() - 1);
    const double roadW = roadType >= 0 ? roadTypeAt(type).halfWidth : halfWidth;
    const V2 w = b - a;
    const double wl = len2(w);
    if (wl < 2.0) return -1;
    const V2 dirW = w * (1 / wl);
    const V2 n = perpLeft(dirW);
    const double side = dot2(c - a, n) >= 0 ? 1.0 : -1.0;
    double L = std::fabs(dot2(c - a, n));
    if (snaps && snaps->grid && snaps->gridSpacing > 0.01) L = std::max(2.0, std::round(L / snaps->gridSpacing) * snaps->gridSpacing);
    if (L < 2.0) return -1;
    const V2 p0 = a, p1 = b, p2 = b + n * (side * L), p3 = a + n * (side * L);
    const double nodeSnap = snaps ? (snaps->nodes ? snaps->nodeRadius : 0.0) : 5.0;
    const double segSnap = snaps ? (snaps->segments ? snaps->segmentRadius : 1.5) : 1.5;
    const int n0 = snapPoint(p0, junctionMarks, nodeSnap, segSnap, h[0]);
    const int n1 = snapPoint(p1, junctionMarks, nodeSnap, segSnap, h[1]);
    const int n2 = snapPoint(p2, junctionMarks, nodeSnap, segSnap, h[2]);
    const int n3 = snapPoint(p3, junctionMarks, nodeSnap, segSnap, h[3]);
    if (n0 < 0 || n1 < 0 || n2 < 0 || n3 < 0) return -1;
    auto straightSeg = [&](int na, int nb) {
      const V2 q0 = nodes[size_t(na)].p, q1 = nodes[size_t(nb)].p;
      if (len2(q1 - q0) < 1.0) return -1;
      return addSegment(na, nb, q0 + (q1 - q0) * (1.0 / 3.0), q0 + (q1 - q0) * (2.0 / 3.0), roadW, maxGrade, repose,
                        roadType >= 0 ? type : -1);
    };
    int added = 0;
    const int ids[4] = { straightSeg(n0, n1), straightSeg(n1, n2), straightSeg(n2, n3), straightSeg(n3, n0) };
    for (int id : ids) added += id >= 0 ? 1 : 0;
    build();
    return added == 4 ? 4 : -1;
  }

  // upgrade: change a segment width, keeping the lane count and scaling lane offsets with the roadbed
  bool upgradeSegment(int segIndex, double newHalfWidth) {
    if (segIndex < 0 || segIndex >= int(segs.size())) return false;
    RoadSegment& s = segs[size_t(segIndex)];
    const double w = std::clamp(newHalfWidth, 2.5, 8.0);
    if (s.type >= 0 && std::fabs(roadTypeAt(s.type).halfWidth - w) > 1e-6) s.type = -1;  // custom width now
    scaleLanes(s, w);
    build();
    return true;
  }

  // reverse a segment direction and mirror its segment-anchored markings so they stay on the same side
  bool reverseSegment(int segIndex) {
    if (segIndex < 0 || segIndex >= int(segs.size())) return false;
    RoadSegment& s = segs[size_t(segIndex)];
    if (s.sample.size() < 2) return false;
    std::swap(s.node0, s.node1);
    std::swap(s.ctrl[0], s.ctrl[3]);
    std::swap(s.ctrl[1], s.ctrl[2]);
    for (Lane& l : s.lanes) { l.w = -l.w; l.dir = -l.dir; }  // reverse travel direction and mirror the lane offset
    const double len = s.length;
    auto mirror = [&](MarkPoint& mp) {
      if (!mp.segment || mp.target != segIndex) return;
      mp.splitShift = std::max(0.0, len - mp.splitShift);
      mp.lateralW = -mp.lateralW;
    };
    for (MarkLine& l : markLines) { mirror(l.a); mirror(l.b); }
    for (MarkCrosswalk& c : markCrosswalks) { mirror(c.a); mirror(c.b); }
    for (MarkFiller& f : markFillers) for (MarkPoint& mp : f.outline) mirror(mp);
    build();
    return true;
  }

  // delete a segment and clean up orphan nodes, marking references and template-free data; returns true on success
  bool deleteSegment(int segIndex) {
    if (segIndex < 0 || segIndex >= int(segs.size())) return false;
    const int oldNode0 = segs[size_t(segIndex)].node0, oldNode1 = segs[size_t(segIndex)].node1;
    const size_t oldNodeCount = nodes.size();
    segs.erase(segs.begin() + segIndex);
    std::vector<int> remap(oldNodeCount, -1);
    std::vector<char> used(oldNodeCount, 0);
    for (const RoadSegment& s : segs) {
      if (s.node0 >= 0 && s.node0 < int(oldNodeCount)) used[size_t(s.node0)] = 1;
      if (s.node1 >= 0 && s.node1 < int(oldNodeCount)) used[size_t(s.node1)] = 1;
    }
    int next = 0;
    for (size_t i = 0; i < oldNodeCount; i++) {
      if (used[i]) remap[i] = next++;
      else if (int(i) == oldNode0 || int(i) == oldNode1) remap[i] = -1;
      else remap[i] = next++;  // keep unrelated isolated nodes
    }
    for (RoadSegment& s : segs) {
      if (s.node0 >= 0 && s.node0 < int(oldNodeCount)) s.node0 = remap[size_t(s.node0)];
      if (s.node1 >= 0 && s.node1 < int(oldNodeCount)) s.node1 = remap[size_t(s.node1)];
    }
    std::vector<RoadNode> newNodes;
    newNodes.reserve(oldNodeCount);
    for (size_t i = 0; i < oldNodeCount; i++) {
      const bool removed = (int(i) == oldNode0 || int(i) == oldNode1) && !used[i];
      if (!removed) newNodes.push_back(nodes[i]);
    }
    nodes.swap(newNodes);
    auto fixPoint = [&](MarkPoint& mp) {
      if (mp.target < 0) return;
      if (mp.segment) {
        if (mp.target == segIndex) { mp.target = -1; return; }
        if (mp.target > segIndex) mp.target--;
      } else {
        if (mp.target < int(oldNodeCount)) {
          const int m = remap[size_t(mp.target)];
          if (m < 0) mp.target = -1;
          else mp.target = m;
        }
      }
    };
    auto validPoint = [&](const MarkPoint& mp) { return mp.target >= 0; };
    for (MarkLine& l : markLines) { fixPoint(l.a); fixPoint(l.b); }
    markLines.erase(std::remove_if(markLines.begin(), markLines.end(),
                                   [&](const MarkLine& l) { return !validPoint(l.a) || !validPoint(l.b); }),
                    markLines.end());
    for (MarkCrosswalk& c : markCrosswalks) { fixPoint(c.a); fixPoint(c.b); }
    markCrosswalks.erase(std::remove_if(markCrosswalks.begin(), markCrosswalks.end(),
                                        [&](const MarkCrosswalk& c) { return !validPoint(c.a) || !validPoint(c.b); }),
                         markCrosswalks.end());
    for (MarkFiller& f : markFillers) {
      for (MarkPoint& mp : f.outline) fixPoint(mp);
      f.outline.erase(std::remove_if(f.outline.begin(), f.outline.end(), [&](const MarkPoint& mp) { return !validPoint(mp); }),
                      f.outline.end());
    }
    markFillers.erase(std::remove_if(markFillers.begin(), markFillers.end(),
                                     [](const MarkFiller& f) { return f.outline.size() < 3; }),
                      markFillers.end());
    build();
    return true;
  }

  bool deleteSegmentAt(V2 p, double extra = 2.0) {
    const int id = segmentAt(p, extra);
    return id >= 0 && deleteSegment(id);
  }

  // delete every segment attached to the nearest node within radius; returns the number removed
  int deleteSegmentsAtNode(V2 p, double radius = 4.0) {
    int node = -1;
    double best = radius;
    for (size_t i = 0; i < nodes.size(); i++) {
      const double d = len2(p - nodes[i].p);
      if (d < best) { best = d; node = int(i); }
    }
    if (node < 0) return 0;
    int removed = 0;
    for (;;) {
      int hit = -1;
      for (size_t i = 0; i < segs.size(); i++)
        if (segs[i].node0 == node || segs[i].node1 == node) { hit = int(i); break; }
      if (hit < 0) break;
      // node may be remapped after each delete, so find the nearest node again by position
      const V2 np = nodes[size_t(node)].p;
      if (!deleteSegment(hit)) break;
      removed++;
      node = -1;
      best = radius;
      for (size_t i = 0; i < nodes.size(); i++) {
        const double d = len2(np - nodes[i].p);
        if (d < best) { best = d; node = int(i); }
      }
      if (node < 0) break;
    }
    return removed;
  }

  // flatten the plan curves first, build the flat junction patches from the convex hull of the left and right +-W edge
  // points of every segment that enters a node, then build every segment profile (pinned to the shared node heights and
  // held flat across its junction patch), and finally the junction pads
  void build() {
    for (RoadSegment& s : segs) s.flatten();
    for (RoadNode& nd : nodes) {
      nd.patch.clear();
      nd.radius = 0;
    }
    struct Inc {
      int seg;
      bool atEnd;
      double w, repose;
      V2 outward;  // unit direction from the node out along this segment
    };
    auto outwardAt = [](const RoadSegment& sg, bool atEnd) {
      const int n = int(sg.sample.size());
      V2 d = atEnd ? V2{ sg.sample[size_t(n - 2)].x - sg.sample[size_t(n - 1)].x,
                         sg.sample[size_t(n - 2)].z - sg.sample[size_t(n - 1)].z }
                   : V2{ sg.sample[1].x - sg.sample[0].x, sg.sample[1].z - sg.sample[0].z };
      const double l = len2(d);
      return l > 1e-12 ? d * (1 / l) : V2{ 1, 0 };
    };
    std::vector<std::vector<Inc>> inc(nodes.size());
    for (size_t si = 0; si < segs.size(); si++) {
      const RoadSegment& sg = segs[si];
      if (sg.sample.size() < 2) continue;
      if (sg.node0 >= 0 && sg.node0 < int(nodes.size()))
        inc[size_t(sg.node0)].push_back({ int(si), false, sg.halfWidth, sg.repose, outwardAt(sg, false) });
      if (sg.node1 >= 0 && sg.node1 < int(nodes.size()))
        inc[size_t(sg.node1)].push_back({ int(si), true, sg.halfWidth, sg.repose, outwardAt(sg, true) });
    }
    for (size_t ni = 0; ni < nodes.size(); ni++) {
      RoadNode& nd = nodes[ni];
      std::vector<V2> edgePts;
      for (const Inc& in : inc[ni]) {
        const RoadSegment& sg = segs[size_t(in.seg)];
        const int n = int(sg.sample.size());
        V2 dir = in.atEnd
                     ? V2{ sg.sample[size_t(n - 1)].x - sg.sample[size_t(n - 2)].x,
                           sg.sample[size_t(n - 1)].z - sg.sample[size_t(n - 2)].z }
                     : V2{ sg.sample[0].x - sg.sample[1].x, sg.sample[0].z - sg.sample[1].z };
        const double dl = len2(dir);
        if (dl <= 1e-12) continue;
        dir = dir * (1 / dl);
        const V2 nl = perpLeft(dir);
        edgePts.push_back(nd.p + nl * in.w);
        edgePts.push_back(nd.p - nl * in.w);
      }
      if (inc[ni].size() < 2 || edgePts.size() < 3) continue;
      std::vector<V2> hull = convexHull(edgePts);
      if (hull.size() < 3) continue;
      double area = 0;
      for (size_t i = 0; i < hull.size(); i++) area += cross2(hull[i] - nd.p, hull[(i + 1) % hull.size()] - nd.p);
      area = std::fabs(area) * 0.5;
      if (area < 0.25) continue;  // straight-through node: the two road strips already meet
      double r = 0;
      for (const V2& v : hull) r = std::max(r, len2(v - nd.p));
      nd.patch = hull;
      nd.radius = r;
    }
    pads.clear();
    for (size_t ni = 0; ni < nodes.size(); ni++) {
      const RoadNode& nd = nodes[ni];
      if (nd.patch.size() < 3) continue;
      double maxRepose = 1.5;
      for (const Inc& in : inc[ni]) maxRepose = std::max(maxRepose, in.repose);
      Pad pd;
      pd.c = nd.p;
      pd.poly = nd.patch;
      pd.h = nd.h;
      pd.repose = maxRepose;
      pd.marks = nd.marks;
      double avgW = 0;
      for (const Inc& in : inc[ni]) {
        avgW += in.w;
        PadArm arm;
        arm.dir = in.outward;
        arm.halfWidth = in.w;
        arm.exitDist = rayExitDistance(nd.p, arm.dir, nd.patch);
        const RoadSegment& sg = segs[size_t(in.seg)];
        if (!sg.lanes.empty()) {
          for (const Lane& ln : sg.lanes) {
            const bool leaves = (ln.dir > 0) != in.atEnd;
            (leaves ? arm.leaving : arm.approaching)++;
          }
        } else {
          arm.leaving = arm.approaching = 1;
        }
        pd.arms.push_back(arm);
      }
      if (!inc[ni].empty()) avgW /= double(inc[ni].size());
      pd.laneOffset = nd.laneOffset > 0 ? nd.laneOffset : std::max(0.5, avgW * 0.5);
      pads.push_back(std::move(pd));
    }
    // farthest distance from the node where the junction pad still covers the segment's roadbed (|w| <= W): the deck is
    // held flat for that length, so pad and roadbed meet at the node height at every lateral offset, with no step. The pad
    // is convex, so the farthest point is either on a hull vertex inside the roadbed or on one of the two roadbed edges.
    auto flatReach = [](const RoadNode& nd, V2 dir, double W) {
      const V2 left = perpLeft(dir);
      double best = std::max(rayExitDistance(nd.p + left * W, dir, nd.patch), rayExitDistance(nd.p - left * W, dir, nd.patch));
      for (const V2& v : nd.patch) {
        const V2 d = v - nd.p;
        const double along = dot2(d, dir);
        if (along > 0 && std::fabs(dot2(d, left)) <= W + 1e-9) best = std::max(best, along);
      }
      return std::max(0.0, best);
    };
    for (size_t si = 0; si < segs.size(); si++) {
      RoadSegment& s = segs[si];
      const int n = int(s.sample.size());
      if (n < 2) continue;
      const double hStart = s.node0 >= 0 ? nodes[size_t(s.node0)].h : planet::height(chart.dir(s.sample[0].x, s.sample[0].z));
      const double hEnd = s.node1 >= 0 ? nodes[size_t(s.node1)].h : planet::height(chart.dir(s.sample[size_t(n - 1)].x, s.sample[size_t(n - 1)].z));
      double flat0 = 0, flat1 = 0;
      if (s.node0 >= 0 && nodes[size_t(s.node0)].patch.size() >= 3) {
        V2 dir{ s.sample[1].x - s.sample[0].x, s.sample[1].z - s.sample[0].z };
        const double dl = len2(dir);
        if (dl > 1e-12) flat0 = flatReach(nodes[size_t(s.node0)], dir * (1 / dl), s.halfWidth);
      }
      if (s.node1 >= 0 && nodes[size_t(s.node1)].patch.size() >= 3) {
        V2 dir{ s.sample[size_t(n - 2)].x - s.sample[size_t(n - 1)].x, s.sample[size_t(n - 2)].z - s.sample[size_t(n - 1)].z };
        const double dl = len2(dir);
        if (dl > 1e-12) flat1 = flatReach(nodes[size_t(s.node1)], dir * (1 / dl), s.halfWidth);
      }
      s.flatStart = flat0;
      s.flatEnd = flat1;
      s.buildProfile(chart, hStart, hEnd, flat0, flat1);
    }
    if (segs.empty()) {
      minX = maxX = minZ = maxZ = 0;
      return;
    }
    minX = minZ = 1e300;
    maxX = maxZ = -1e300;
    for (const RoadSegment& s : segs) {
      minX = std::min(minX, s.minX);
      maxX = std::max(maxX, s.maxX);
      minZ = std::min(minZ, s.minZ);
      maxZ = std::max(maxZ, s.maxZ);
    }
    for (const Pad& pd : pads) {
      double r = 0;
      for (const V2& v : pd.poly) r = std::max(r, len2(v - pd.c));
      const double padv = r + RoadSegment::kMaxToe;
      minX = std::min(minX, pd.c.x - padv);
      maxX = std::max(maxX, pd.c.x + padv);
      minZ = std::min(minZ, pd.c.z - padv);
      maxZ = std::max(maxZ, pd.c.z + padv);
    }
  }

  // combined H_final at a local plan point, given the raw terrain height there. Every segment and junction pad that
  // touches Q gives a deck height and an influence weight; overlapping deck heights blend in proportion to the weights,
  // and the strongest weight decides how far the point moves from the terrain toward that blended deck
  double heightLocal(double qx, double qz, double hTerrain, bool* onRoad = nullptr, bool includeTunnels = false) const {
    double sumW = 0, sumWH = 0, maxW = 0, fullW = 0, fullH = 0;
    auto add = [&](double wt, double deck, double close = 1) {
      if (!(wt > 0)) return;
      sumW += wt;
      sumWH += wt * deck;
      maxW = std::max(maxW, wt);
      if (wt >= 0.999 && close > 0) {  // inside a deck: weight by closeness so the nearest road wins
        fullW += close;
        fullH += close * deck;
      }
    };
    if (qx >= minX && qx <= maxX && qz >= minZ && qz <= maxZ) {
      for (const RoadSegment& sg : segs) {
        const Query q = sg.nearest(qx, qz);
        if (!q.inside) continue;
        if (q.mode == kSurfaceTunnel && !includeTunnels) continue;  // keep the hillside intact over a tunnel
        double wt = 0, deck = 0;
        sg.influence(q, hTerrain, wt, deck);
        const double f = std::min(std::fabs(q.w) / std::max(sg.halfWidth, 1e-9), 1.0), cw = (1 - f * f) * (1 - f * f);
        add(wt, deck, cw);
        if (q.rail && q.over <= 0.5) {  // a raised guardrail curb at the roadbed edge gives bodies a physical barrier
          const double aw = std::fabs(q.w);
          if (aw > sg.halfWidth - 0.05 && aw < sg.halfWidth + 0.22) add(1.0, q.h + 0.75, 0.5);
        }
      }
      for (const Pad& pd : pads) {
        bool inside = false;
        const double d = polygonDistance(pd.poly, V2{ qx, qz }, inside);
        const double E = std::min(pd.repose * std::fabs(pd.h - hTerrain), RoadSegment::kMaxToe);
        double wt = 0;
        if (inside)
          wt = 1;
        else if (E > 1e-5 && d < E)
          wt = 1.0 - smooth01(d / E);
        add(wt, pd.h);
      }
      for (const RoadSegment& sg : segs) {
        for (const RoadSegment::Lot& lot : sg.lots) {
          const double dx = qx - lot.c.x, dz = qz - lot.c.z;
          const double cs = std::cos(lot.yaw), sn = std::sin(lot.yaw);
          const double lx = dx * cs + dz * sn, lz = -dx * sn + dz * cs;
          if (std::fabs(lx) <= lot.halfLen && std::fabs(lz) <= lot.halfWid) add(1.0, lot.h, 0.5);
        }
      }
    }
    if (onRoad) *onRoad = maxW > 0;
    if (fullW > 0) return fullH / fullW;  // a roadbed or junction interior always wins over a bank
    if (!(sumW > 0)) return hTerrain;
    return hTerrain + maxW * (sumWH / sumW - hTerrain);
  }

  double finalLocal(double qx, double qz, bool includeTunnels = false) const {
    const double ht = planet::height(chart.dir(qx, qz));
    return heightLocal(qx, qz, ht, nullptr, includeTunnels);
  }

  // terrain-shader samples in the view chart's metres (or the same chart's local metres), heights relative to datum
  std::vector<GpuSample> gpuSamples(const planet::Chart& view, double datum, double bb[4]) const {
    std::vector<GpuSample> out;
    bb[0] = bb[1] = 1e30;
    bb[2] = bb[3] = -1e30;
    auto toView = [&](double x, double z, double& vx, double& vz) {
      if (chart.id == view.id) {
        vx = x;
        vz = z;
      } else {
        view.at(chart.dir(x, z), vx, vz);
      }
    };
    auto grow = [&](double x, double z, double pad) {
      bb[0] = std::min(bb[0], x - pad);
      bb[1] = std::min(bb[1], z - pad);
      bb[2] = std::max(bb[2], x + pad);
      bb[3] = std::max(bb[3], z + pad);
    };
    for (size_t si = 0; si < segs.size(); si++) {
      const RoadSegment& sg = segs[si];
      const int n = int(sg.sample.size());
      if (n < 2) continue;
      std::vector<double> vx(static_cast<size_t>(n)), vz(static_cast<size_t>(n));
      for (int i = 0; i < n; i++) toView(sg.sample[size_t(i)].x, sg.sample[size_t(i)].z, vx[size_t(i)], vz[size_t(i)]);
      const double pad = sg.halfWidth + RoadSegment::kMaxToe;
      for (int i = 0; i < n; i++) {
        double tx = 0, tz = 0;
        if (chart.id == view.id) {  // left normal (-tz, tx) => tangent (nz, -nx)
          tx = sg.sample[size_t(i)].nz;
          tz = -sg.sample[size_t(i)].nx;
        } else {
          const int a = std::max(0, i - 1), b = std::min(n - 1, i + 1);
          const double dx = vx[size_t(b)] - vx[size_t(a)], dz = vz[size_t(b)] - vz[size_t(a)], l = std::hypot(dx, dz);
          tx = l > 1e-12 ? dx / l : 1;
          tz = l > 1e-12 ? dz / l : 0;
        }
        GpuSample gs;
        gs.x = float(vx[size_t(i)]);
        gs.y = float(vz[size_t(i)]);
        gs.z = float(tx);
        gs.w = float(tz);
        const Sample& sm = sg.sample[size_t(i)];
        gs.h = float(sm.h - datum);
        gs.W = float(sg.halfWidth);
        const float rr = float(sg.repose);
        // mode flag in the sign of repose: bridge -repose, wall -(50+repose), tunnel -(500+repose)
        gs.repose = sm.mode == kSurfaceTunnel ? -(500.f + rr) : sm.mode == kSurfaceBridge ? -rr : sm.wall ? -(50.f + rr) : rr;
        gs.code = float(si);
        out.push_back(gs);
        grow(vx[size_t(i)], vz[size_t(i)], pad);
      }
    }
    for (size_t pi = 0; pi < pads.size(); pi++) {
      const Pad& pd = pads[pi];
      double vx = 0, vz = 0;
      toView(pd.c.x, pd.c.z, vx, vz);
      // header: (cx, cz, vertex count, marks | arm count << 8), (height - datum, lane offset, repose, -1). The marking
      // bits and arms let road.frag draw turn guides, stop bars and the hatched box without extra geometry.
      GpuSample gs;
      gs.x = float(vx);
      gs.y = float(vz);
      gs.z = float(pd.poly.size());
      gs.w = float((pd.marks & 0xFFu) | ((uint32_t(pd.arms.size()) & 0xFFu) << 8) | ((uint32_t(pi) & 0xFFFFu) << 16));
      gs.h = float(pd.h - datum);
      gs.W = float(pd.laneOffset);
      gs.repose = float(pd.repose);
      gs.code = -1;
      out.push_back(gs);
      double r = 0;
      for (const V2& v : pd.poly) {  // polygon vertices: (x, z, 0, 0), (0, 0, 0, -2)
        double px = 0, pz = 0;
        toView(v.x, v.z, px, pz);
        GpuSample vg;
        vg.x = float(px);
        vg.y = float(pz);
        vg.code = -2;
        out.push_back(vg);
        r = std::max(r, len2(v - pd.c));
      }
      // arm records: (outward dir x, z, half width, -3), (distance to pad edge, leaving lanes, approaching lanes, -3)
      for (const PadArm& arm : pd.arms) {
        double dx = arm.dir.x, dz = arm.dir.z;
        if (chart.id != view.id) {
          double ox = 0, oz = 0, px = 0, pz = 0;
          toView(pd.c.x, pd.c.z, ox, oz);
          toView(pd.c.x + dx, pd.c.z + dz, px, pz);
          dx = px - ox;
          dz = pz - oz;
          const double l = std::hypot(dx, dz);
          if (l > 1e-12) {
            dx /= l;
            dz /= l;
          }
        }
        GpuSample ag;
        ag.x = float(dx);
        ag.y = float(dz);
        ag.z = float(arm.halfWidth);
        ag.w = -3.f;
        ag.h = float(arm.exitDist);
        ag.W = float(arm.leaving);
        ag.repose = float(arm.approaching);
        ag.code = -3;
        out.push_back(ag);
      }
      grow(vx, vz, r + RoadSegment::kMaxToe);
    }
    // flat roadside lot pads: (centre x, z, cos yaw, sin yaw), (half length, half width, height - datum, -4)
    for (const RoadSegment& sg : segs) {
      for (const RoadSegment::Lot& lot : sg.lots) {
        double vx = 0, vz = 0, ex = 0, ez = 0;
        toView(lot.c.x, lot.c.z, vx, vz);
        toView(lot.c.x + std::cos(lot.yaw), lot.c.z + std::sin(lot.yaw), ex, ez);
        double cs = ex - vx, sn = ez - vz;
        const double l = std::hypot(cs, sn);
        if (l > 1e-12) { cs /= l; sn /= l; }
        GpuSample lg;
        lg.x = float(vx);
        lg.y = float(vz);
        lg.z = float(cs);
        lg.w = float(sn);
        lg.h = float(lot.halfLen);
        lg.W = float(lot.halfWid);
        lg.repose = float(lot.h - datum);
        lg.code = -4.f;
        out.push_back(lg);
        grow(vx, vz, std::max(lot.halfLen, lot.halfWid));
      }
    }
    if (out.empty()) bb[0] = bb[1] = bb[2] = bb[3] = 0;
    return out;
  }

  // custom marking records for ROADG, appended after the terrain samples. All coordinates are relative to the pad centre,
  // like the vRoad pad coordinates in road.frag. Codes: -10 line A, -11 line B, -12 crosswalk A, -13 crosswalk B,
  // -14 filler header, -15 filler vertex. padIndex sits in the record so only the owning pad draws it.
  std::vector<GpuSample> gpuMarks(const planet::Chart& view, double datum) const {
    (void)datum;
    std::vector<GpuSample> out;
    auto toView = [&](double x, double z, double& vx, double& vz) {
      if (chart.id == view.id) { vx = x; vz = z; }
      else view.at(chart.dir(x, z), vx, vz);
    };
    for (size_t pi = 0; pi < pads.size(); pi++) {
      const Pad& pd = pads[pi];
      int node = -1;
      for (size_t ni = 0; ni < nodes.size(); ni++)
        if (len2(nodes[ni].p - pd.c) < 1e-6) { node = int(ni); break; }
      if (node < 0) continue;
      double cx = 0, cz = 0;
      toView(pd.c.x, pd.c.z, cx, cz);
      const float padIndex = float(pi);
      auto localPoint = [&](const MarkPoint& mp, V2& local, bool& ok) {
        V2 v;
        ok = false;
        if (mp.segment || mp.target != node || !resolveAnchor(mp, v)) return;
        double vx = 0, vz = 0;
        toView(v.x, v.z, vx, vz);
        local = { vx - cx, vz - cz };
        ok = true;
      };
      for (const MarkLine& l : markLines) {
        V2 a, b;
        bool oa = false, ob = false;
        localPoint(l.a, a, oa);
        localPoint(l.b, b, ob);
        if (!oa || !ob) continue;
        GpuSample r;
        r.x = float(a.x); r.y = float(a.z); r.z = float(b.x); r.w = float(b.z);
        r.h = float(l.color & 0xFFFFFFu); r.W = l.width; r.repose = float(l.style); r.code = -10.f;
        out.push_back(r);
        GpuSample s;
        s.x = float(l.color2 & 0xFFFFFFu); s.y = l.dash; s.z = l.gap; s.w = padIndex;
        s.code = -11.f;
        out.push_back(s);
      }
      for (const MarkCrosswalk& c : markCrosswalks) {
        V2 a, b;
        bool oa = false, ob = false;
        localPoint(c.a, a, oa);
        localPoint(c.b, b, ob);
        if (!oa || !ob) continue;
        GpuSample r;
        r.x = float(a.x); r.y = float(a.z); r.z = float(b.x); r.w = float(b.z);
        r.h = float(c.color & 0xFFFFFFu); r.W = c.width; r.repose = float(c.style); r.code = -12.f;
        out.push_back(r);
        GpuSample s;
        s.x = float(c.color2 & 0xFFFFFFu); s.w = padIndex; s.code = -13.f;
        out.push_back(s);
      }
      for (const MarkFiller& f : markFillers) {
        if (f.outline.size() < 3) continue;
        std::vector<V2> pts;
        bool owner = true;
        for (const MarkPoint& mp : f.outline) {
          V2 v;
          bool ok = false;
          localPoint(mp, v, ok);
          if (!ok) { owner = false; break; }
          pts.push_back(v);
        }
        if (!owner) continue;
        GpuSample h;
        h.x = float(f.style); h.y = float(f.color & 0xFFFFFFu); h.z = float(pts.size()); h.w = padIndex;
        h.code = -14.f;
        out.push_back(h);
        for (const V2& v : pts) {
          GpuSample vg;
          vg.x = float(v.x); vg.y = float(v.z); vg.code = -15.f;
          out.push_back(vg);
        }
      }
    }
    // asphalt lane markings (road type lane boundaries and segment-anchored user lines) reuse the marking line records
    appendLaneMarkRecords(out);
    return out;
  }

  // portal mask cells at tunnel mouths: narrow rectangles around the first and last tunnel sample of every tunnel run,
  // in this network chart's cell coordinates for the given cell size. Returns false when the road has no tunnel mouths.
  bool tunnelMouthCells(double cellSize, std::vector<std::pair<int64_t, int64_t>>& out) const {
    out.clear();
    if (!(cellSize > 0)) return false;
    for (const RoadSegment& sg : segs) {
      const int n = int(sg.sample.size());
      if (n < 2) continue;
      for (int i = 0; i < n; i++) {
        const Sample& sm = sg.sample[size_t(i)];
        if (sm.mode != kSurfaceTunnel) continue;
        const bool start = i == 0 || sg.sample[size_t(i - 1)].mode != kSurfaceTunnel;
        const bool end = i + 1 == n || sg.sample[size_t(i + 1)].mode != kSurfaceTunnel;
        if (!start && !end) continue;
        const double tx = sm.nz, tz = -sm.nx;  // tangent
        const double halfW = sg.halfWidth + 0.35, halfL = 0.75;
        for (double a = -halfL; a <= halfL + 1e-9; a += cellSize) {
          for (double w = -halfW; w <= halfW + 1e-9; w += cellSize) {
            const double x = sm.x + tx * a + sm.nx * w, z = sm.z + tz * a + sm.nz * w;
            out.emplace_back(int64_t(std::floor(x / cellSize)), int64_t(std::floor(z / cellSize)));
          }
        }
      }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return !out.empty();
  }

  // append asphalt marking-tool records in (s, w) segment coordinates, owned by 100000 + segment index. Lane
  // boundaries from the road type plus any F8 segment-anchored lines, crosswalks and fillers reuse the pad renderer.
  void appendLaneMarkRecords(std::vector<GpuSample>& out) const {
    auto emitLine = [&](int seg, double s0, double w0, double s1, double w1, int style, uint32_t c1, uint32_t c2,
                        float width, float dash, float gap) {
      // record -10: A = (s0, w0, s1, w1), B = (color1, width, style, code); record -11: C = (color2, dash, gap, owner)
      GpuSample r;
      r.x = float(s0); r.y = float(w0); r.z = float(s1); r.w = float(w1);
      r.h = float(c1 & 0xFFFFFFu); r.W = width; r.repose = float(style); r.code = -10.f;
      out.push_back(r);
      GpuSample st;
      st.x = float(c2 & 0xFFFFFFu); st.y = dash; st.z = gap; st.w = float(100000 + seg);
      st.code = -11.f;
      out.push_back(st);
    };
    for (size_t si = 0; si < segs.size(); si++) {
      const RoadSegment& sg = segs[si];
      const int owner = 100000 + int(si);
      auto clampS = [&](double s) { return std::clamp(s, 0.0, sg.length); };
      if (sg.lanes.size() >= 2 && sg.length > 6.0) {
        std::vector<Lane> sorted = sg.lanes;
        std::sort(sorted.begin(), sorted.end(), [](const Lane& a, const Lane& b) { return a.w < b.w; });
        double lastBoundary = -1e300;
        for (size_t k = 0; k + 1 < sorted.size(); k++) {
          const double wb = 0.5 * (sorted[k].w + sorted[k + 1].w);
          if (std::fabs(wb - lastBoundary) < 0.05) continue;
          lastBoundary = wb;
          const bool opposing = sorted[k].dir != sorted[k + 1].dir;
          if (opposing)
            emitLine(int(si), 2.4, wb, sg.length - 2.4, wb, kLineDoubleSolid, 0xE0C030, 0xE0C030, 0.14f, 1.5f, 1.5f);
          else
            emitLine(int(si), 2.4, wb, sg.length - 2.4, wb, kLineDashed, 0xE8E8DC, 0xE8E8DC, 0.14f, 3.0f, 4.5f);
        }
      }
      // marking editor shapes placed with segment anchors render on the asphalt in the same (s, w) frame
      for (const MarkLine& l : markLines) {
        if (!l.a.segment || !l.b.segment || l.a.target != int(si) || l.b.target != int(si)) continue;
        emitLine(int(si), clampS(l.a.splitShift), l.a.lateralW, clampS(l.b.splitShift), l.b.lateralW, l.style, l.color,
                 l.color2, l.width, l.dash, l.gap);
      }
      for (const MarkCrosswalk& c : markCrosswalks) {
        if (!c.a.segment || !c.b.segment || c.a.target != int(si) || c.b.target != int(si)) continue;
        GpuSample r;
        r.x = float(clampS(c.a.splitShift)); r.y = float(c.a.lateralW); r.z = float(clampS(c.b.splitShift));
        r.w = float(c.b.lateralW);
        r.h = float(c.color & 0xFFFFFFu); r.W = c.width; r.repose = float(c.style); r.code = -12.f;
        out.push_back(r);
        GpuSample st;
        st.x = float(c.color2 & 0xFFFFFFu); st.w = float(owner); st.code = -13.f;
        out.push_back(st);
      }
      for (const MarkFiller& f : markFillers) {
        if (f.outline.size() < 3) continue;
        bool own = true;
        for (const MarkPoint& mp : f.outline)
          if (!mp.segment || mp.target != int(si)) { own = false; break; }
        if (!own) continue;
        GpuSample h;
        h.x = float(f.style); h.y = float(f.color & 0xFFFFFFu); h.z = float(f.outline.size()); h.w = float(owner);
        h.code = -14.f;
        out.push_back(h);
        for (const MarkPoint& mp : f.outline) {
          GpuSample vg;
          vg.x = float(clampS(mp.splitShift)); vg.y = float(mp.lateralW); vg.code = -15.f;
          out.push_back(vg);
        }
      }
    }
  }
};

// deterministic hash of the lane layout (counts, directions and offsets), used to invalidate the traffic lane graph
inline uint64_t laneLayoutSignature(const RoadNetwork& net) {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
  mix(net.segs.size());
  for (const RoadSegment& sg : net.segs) {
    mix(uint64_t(sg.type + 7));
    mix(uint64_t(std::llround(sg.halfWidth * 1000.0)));
    mix(sg.lanes.size());
    for (const Lane& l : sg.lanes) {
      mix(uint64_t(l.dir + 3));
      mix(uint64_t(std::llround(l.w * 1000.0)));
    }
  }
  return h;
}

// ---- the network of the world (shared by the engine and the sandbox adapter: inline statics, like planet.h) ----
inline RoadNetwork& network() {
  static RoadNetwork net;
  return net;
}

inline void clear() { network() = RoadNetwork(); }

// H_final for a planet direction: terrainH is the raw planet::height() there. Returns terrainH when no road touches Q.
// onRoad: true when Q is inside a roadbed, a junction pad or an embankment.
inline double height(const planet::D3& n, double terrainH, bool* onRoad = nullptr) {
  const RoadNetwork& net = network();
  if (onRoad) *onRoad = false;
  if (planet::foreign || net.body != planet::body || net.segs.empty()) return terrainH;
  const double d = planet::dot(n, net.chart.N);
  if (!(d > 0.2)) return terrainH;
  const double q = planet::R / d, x = planet::dot(n, net.chart.X) * q, z = planet::dot(n, net.chart.Z) * q;
  if (x < net.minX || x > net.maxX || z < net.minZ || z > net.maxZ) return terrainH;
  return net.heightLocal(x, z, terrainH, onRoad);
}

// Triangle-list mesh for the card. Each segment cross-section has 11 vertices from the left toe across the level roadbed
// to the right toe; heights come from the same combined H_final as the CPU contacts, with the terrain shader applying the
// same override. Junction patches are flat fans at their shared node height. datum: height over the sea minus what the
// chart's camera height uses (same as tunnel.inc).
inline void buildMesh(const planet::Chart& view, double datum, std::vector<Vertex>& out) {
  out.clear();
  RoadNetwork& net = network();
  if (planet::foreign || net.body != planet::body || net.segs.empty()) return;
  if (planet::dot(net.chart.N, view.N) < 0.75) return;
  constexpr int COLS = 11;
  constexpr double kLift = 0.03;  // the road surface sits just above the displaced terrain triangles
  auto toView = [&](double x, double z, double& vx, double& vz) {
    if (net.chart.id == view.id) {
      vx = x;
      vz = z;
    } else {
      view.at(net.chart.dir(x, z), vx, vz);
    }
  };
  auto tri = [&](const Vertex& a, const Vertex& b, const Vertex& c) {
    out.push_back(a);
    out.push_back(b);
    out.push_back(c);
  };
  auto quad = [&](const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
    tri(a, b, c);
    tri(b, d, c);
  };
  auto simple = [&](double x, double z, double y, float kind, float nx, float ny, float nz) {
    Vertex v;
    double vx = 0, vz = 0;
    toView(x, z, vx, vz);
    v.x = float(vx);
    v.y = float(y - datum);
    v.z = float(vz);
    v.kind = kind;
    v.nx = nx;
    v.ny = ny;
    v.nz = nz;
    v.edgeDist = -1.f;
    return v;
  };
  for (size_t segIndex = 0; segIndex < net.segs.size(); segIndex++) {
    const RoadSegment& r = net.segs[segIndex];
    const int n = int(r.sample.size());
    if (n < 2) continue;
    std::vector<Vertex> grid(size_t(n) * COLS);
    for (int i = 0; i < n; i++) {
      const Sample& sm = r.sample[size_t(i)];
      for (int c = 0; c < COLS; c++) {
        double w = 0, E = 0;
        if (c <= 4) {
          E = sm.el;
          w = -r.halfWidth - E * (4 - c) / 4.0;
        } else if (c == 5) {
          w = 0;
        } else {
          E = sm.er;
          w = r.halfWidth + E * (c - 6) / 4.0;
        }
        const double qx = sm.x + sm.nx * w, qz = sm.z + sm.nz * w;
        const planet::D3 nDir = net.chart.dir(qx, qz);
        const double ht = planet::height(nDir);
        const double y = net.heightLocal(qx, qz, ht, nullptr, true);
        const double dd = 0.35;
        const double gx = (net.finalLocal(qx + dd, qz, true) - net.finalLocal(qx - dd, qz, true)) / (2 * dd);
        const double gz = (net.finalLocal(qx, qz + dd, true) - net.finalLocal(qx, qz - dd, true)) / (2 * dd);
        const double nl = std::sqrt(gx * gx + 1 + gz * gz);
        double vx = 0, vz = 0;
        toView(qx, qz, vx, vz);
        const double a = std::fabs(w);
        const float kind = a <= r.halfWidth + 1e-9 ? 0.f : sm.wall ? 3.f : 1.f;
        Vertex& v = grid[size_t(i) * COLS + c];
        v.x = float(vx);
        v.y = float(y - datum + kLift);
        v.z = float(vz);
        v.kind = kind;
        v.nx = float(-gx / nl);
        v.ny = float(1 / nl);
        v.nz = float(-gz / nl);
        v.side = float(segIndex);  // segment index for asphalt lane-marking records (road.frag reads it as vSeg)
        v.s = float(sm.s);
        v.w = float(w);
        v.halfWidth = float(r.halfWidth);
        v.edgeDist = kind < 0.5f ? float(std::min(sm.s, r.length - sm.s)) : -1.f;
      }
    }
    for (int i = 0; i + 1 < n; i++)
      for (int c = 0; c + 1 < COLS; c++) {
        const Vertex& a = grid[size_t(i) * COLS + c];
        const Vertex& b = grid[size_t(i) * COLS + c + 1];
        const Vertex& d = grid[size_t(i + 1) * COLS + c];
        const Vertex& e = grid[size_t(i + 1) * COLS + c + 1];
        out.push_back(a);
        out.push_back(b);
        out.push_back(d);
        out.push_back(b);
        out.push_back(e);
        out.push_back(d);
      }
    // bridge piers: square concrete columns straight down to the raw terrain
    for (const RoadSegment::BridgePier& pier : r.piers) {
      const double bot = pier.bottom - 0.4, top = pier.top - 0.05, hx = 0.65, hz = 0.65;
      const double cs[4][2] = { { -hx, -hz }, { hx, -hz }, { hx, hz }, { -hx, hz } };
      for (int k = 0; k < 4; k++) {
        const int k2 = (k + 1) & 3;
        const double x0 = pier.p.x + cs[k][0], z0 = pier.p.z + cs[k][1];
        const double x1 = pier.p.x + cs[k2][0], z1 = pier.p.z + cs[k2][1];
        const double ex = x1 - x0, ez = z1 - z0, el = std::max(1e-6, std::hypot(ex, ez));
        const float nx = float(ez / el), nz = float(-ex / el);
        const Vertex a = simple(x0, z0, bot, 4.f, nx, 0.f, nz);
        const Vertex b = simple(x1, z1, bot, 4.f, nx, 0.f, nz);
        const Vertex c = simple(x0, z0, top, 4.f, nx, 0.f, nz);
        const Vertex d = simple(x1, z1, top, 4.f, nx, 0.f, nz);
        quad(a, b, c, d);
      }
    }
    // guardrails on high fills and bridges: a steel rail strip at each roadbed edge, plus posts every few samples
    for (int i = 0; i + 1 < n; i++) {
      const Sample& s0 = r.sample[size_t(i)];
      const Sample& s1 = r.sample[size_t(i + 1)];
      if (!(s0.rail && s1.rail)) continue;
      for (int side = -1; side <= 1; side += 2) {
        const double off = side * (r.halfWidth + 0.12);
        const double x0 = s0.x + s0.nx * off, z0 = s0.z + s0.nz * off;
        const double x1 = s1.x + s1.nx * off, z1 = s1.z + s1.nz * off;
        const float nx = float(side * s0.nx), nz = float(side * s0.nz);
        quad(simple(x0, z0, s0.h + 0.42, 6.f, nx, 0.f, nz), simple(x1, z1, s1.h + 0.42, 6.f, nx, 0.f, nz),
             simple(x0, z0, s0.h + 0.80, 6.f, nx, 0.f, nz), simple(x1, z1, s1.h + 0.80, 6.f, nx, 0.f, nz));
      }
      if (i % 4 == 0) {
        for (int side = -1; side <= 1; side += 2) {
          const double off = side * (r.halfWidth + 0.12), ph = 0.08;
          const double px = s0.x + s0.nx * off, pz = s0.z + s0.nz * off;
          const double ax = s0.nz, az = -s0.nx;  // tangent
          const Vertex a = simple(px - ax * ph, pz - az * ph, s0.h, 6.f, float(s0.nx), 0.f, float(s0.nz));
          const Vertex b = simple(px + ax * ph, pz + az * ph, s0.h, 6.f, float(s0.nx), 0.f, float(s0.nz));
          const Vertex c = simple(px - ax * ph, pz - az * ph, s0.h + 0.85, 6.f, float(s0.nx), 0.f, float(s0.nz));
          const Vertex d = simple(px + ax * ph, pz + az * ph, s0.h + 0.85, 6.f, float(s0.nx), 0.f, float(s0.nz));
          quad(a, b, c, d);
        }
      }
    }
    // tunnel lining: an inward-facing arched shell around the deck, only over contiguous tunnel samples
    constexpr int ARCH = 7;
    for (int i = 0; i + 1 < n; i++) {
      const Sample& s0 = r.sample[size_t(i)];
      const Sample& s1 = r.sample[size_t(i + 1)];
      if (s0.mode != kSurfaceTunnel || s1.mode != kSurfaceTunnel) continue;
      const double rad = r.halfWidth + 0.35;
      for (int k = 0; k + 1 < ARCH; k++) {
        const double t0 = 3.14159265358979323846 * k / (ARCH - 1), t1 = 3.14159265358979323846 * (k + 1) / (ARCH - 1);
        const double w0 = rad * std::cos(t0), y0 = s0.h + rad * 0.9 * std::sin(t0);
        const double w1 = rad * std::cos(t1), y1 = s0.h + rad * 0.9 * std::sin(t1);
        const double w2 = rad * std::cos(t0), y2 = s1.h + rad * 0.9 * std::sin(t0);
        const double w3 = rad * std::cos(t1), y3 = s1.h + rad * 0.9 * std::sin(t1);
        const float nx0 = float(-std::cos(t0) * s0.nx), nz0 = float(-std::cos(t0) * s0.nz);
        const float nx1 = float(-std::cos(t1) * s0.nx), nz1 = float(-std::cos(t1) * s0.nz);
        const Vertex a = simple(s0.x + s0.nx * w0, s0.z + s0.nz * w0, y0, 5.f, nx0, float(-std::sin(t0)), nz0);
        const Vertex b = simple(s0.x + s0.nx * w1, s0.z + s0.nz * w1, y1, 5.f, nx1, float(-std::sin(t1)), nz1);
        const Vertex c = simple(s1.x + s1.nx * w2, s1.z + s1.nz * w2, y2, 5.f, nx0, float(-std::sin(t0)), nz0);
        const Vertex d = simple(s1.x + s1.nx * w3, s1.z + s1.nz * w3, y3, 5.f, nx1, float(-std::sin(t1)), nz1);
        quad(a, b, c, d);
      }
    }
    // flat roadside lots: gravel pads flush with the road profile
    for (const RoadSegment::Lot& lot : r.lots) {
      const double cs = std::cos(lot.yaw), sn = std::sin(lot.yaw);
      const double ax = lot.halfLen, az = lot.halfWid, y = lot.h + kLift;
      const Vertex v0 = simple(lot.c.x - cs * ax - sn * az, lot.c.z - sn * ax + cs * az, y, 7.f, 0, 1, 0);
      const Vertex v1 = simple(lot.c.x + cs * ax - sn * az, lot.c.z + sn * ax + cs * az, y, 7.f, 0, 1, 0);
      const Vertex v2 = simple(lot.c.x - cs * ax + sn * az, lot.c.z - sn * ax - cs * az, y, 7.f, 0, 1, 0);
      const Vertex v3 = simple(lot.c.x + cs * ax + sn * az, lot.c.z + sn * ax - cs * az, y, 7.f, 0, 1, 0);
      quad(v0, v1, v2, v3);
    }
  }
  // flat junction patches: fans at the shared node elevation. vRoad holds local pad coordinates (x, z), the pad header
  // record index and -2, so road.frag draws the node's marking rule procedurally from the pad record.
  for (size_t pi = 0; pi < net.pads.size(); pi++) {
    const Pad& pd = net.pads[pi];
    if (pd.poly.size() < 3) continue;
    double cx = 0, cz = 0;
    toView(pd.c.x, pd.c.z, cx, cz);
    const float y = float(pd.h - datum + kLift), hdr = float(net.gpuPadHeaderIndex(pi));
    Vertex center;
    center.x = float(cx);
    center.y = y;
    center.z = float(cz);
    center.kind = 0;
    center.nx = 0;
    center.ny = 1;
    center.nz = 0;
    center.s = 0;
    center.w = 0;
    center.halfWidth = hdr;
    center.edgeDist = -2;
    for (size_t k = 0; k < pd.poly.size(); k++) {
      const V2& p0 = pd.poly[k];
      const V2& p1 = pd.poly[(k + 1) % pd.poly.size()];
      double x0 = 0, z0 = 0, x1 = 0, z1 = 0;
      toView(p0.x, p0.z, x0, z0);
      toView(p1.x, p1.z, x1, z1);
      Vertex a = center, b = center, c = center;
      a.x = float(x0);
      a.z = float(z0);
      a.s = float(x0 - cx);
      a.w = float(z0 - cz);
      b.x = float(x1);
      b.z = float(z1);
      b.s = float(x1 - cx);
      b.w = float(z1 - cz);
      out.push_back(a);
      out.push_back(b);
      out.push_back(c);
    }
  }
}

// ---- 4-raycast wheel test body (CPU): drives the selected segment path and probes the four wheels vertically ----
struct WheelTestResult {
  bool ok = false;
  int steps = 0;
  double length = 0;
  double maxRoll = 0, maxPitch = 0, maxGrade = 0, maxGradeStep = 0;
  double rollAt = 0, gradeStepAt = 0;
};

inline WheelTestResult wheelTest(const RoadNetwork& net, const std::vector<int>& path, double wheelbase = 2.6,
                                 double track = 1.6, double step = 0.15) {
  WheelTestResult res;
  std::vector<const RoadSegment*> order;
  for (int id : path)
    if (id >= 0 && id < int(net.segs.size())) order.push_back(&net.segs[size_t(id)]);
  if (order.empty()) return res;
  double total = 0;
  for (const RoadSegment* s : order) total += s->length;
  res.length = total;
  auto pointAt = [&](double dist, double& x, double& z, double& tx, double& tz, double& nx, double& nz) {
    double rem = std::clamp(dist, 0.0, total);
    const RoadSegment* s = order.back();
    for (size_t i = 0; i < order.size(); i++) {
      if (rem <= order[i]->length || i + 1 == order.size()) {
        s = order[i];
        break;
      }
      rem -= order[i]->length;
    }
    rem = std::clamp(rem, 0.0, s->length);
    const int n = int(s->sample.size());
    const double fi = std::clamp(rem / s->ds, 0.0, double(n - 1));
    const int i = std::min(int(fi), n - 2);
    const double f = fi - i;
    const Sample& a = s->sample[size_t(i)];
    const Sample& b = s->sample[size_t(i + 1)];
    x = a.x + (b.x - a.x) * f;
    z = a.z + (b.z - a.z) * f;
    nx = a.nx + (b.nx - a.nx) * f;
    nz = a.nz + (b.nz - a.nz) * f;
    const double nl = std::hypot(nx, nz);
    if (nl > 1e-12) {
      nx /= nl;
      nz /= nl;
    }
    tx = nz;
    tz = -nx;
  };
  auto probe = [&](double px, double pz) { return net.finalLocal(px, pz, true); };
  double prevGrade = 0;
  bool havePrev = false;
  res.ok = true;
  const double start = wheelbase * 0.5, end = total - wheelbase * 0.5;
  for (double d = start; d <= end + 1e-9; d += step) {
    double cx = 0, cz = 0, tx = 0, tz = 0, nx = 0, nz = 0;
    pointAt(d, cx, cz, tx, tz, nx, nz);
    const double hb = wheelbase * 0.5, ht = track * 0.5;
    const double hFL = probe(cx + tx * hb + nx * ht, cz + tz * hb + nz * ht);
    const double hFR = probe(cx + tx * hb - nx * ht, cz + tz * hb - nz * ht);
    const double hRL = probe(cx - tx * hb + nx * ht, cz - tz * hb + nz * ht);
    const double hRR = probe(cx - tx * hb - nx * ht, cz - tz * hb - nz * ht);
    const double left = 0.5 * (hFL + hRL), right = 0.5 * (hFR + hRR);
    const double front = 0.5 * (hFL + hFR), rear = 0.5 * (hRL + hRR);
    const double roll = std::atan2(left - right, track);
    const double pitch = std::atan2(front - rear, wheelbase);
    const double grade = (front - rear) / wheelbase;
    res.steps++;
    if (std::fabs(roll) > res.maxRoll) {
      res.maxRoll = std::fabs(roll);
      res.rollAt = d;
    }
    res.maxPitch = std::max(res.maxPitch, std::fabs(pitch));
    res.maxGrade = std::max(res.maxGrade, std::fabs(grade));
    if (havePrev && std::fabs(grade - prevGrade) / step > res.maxGradeStep) {
      res.maxGradeStep = std::fabs(grade - prevGrade) / step;
      res.gradeStepAt = d;
    }
    prevGrade = grade;
    havePrev = true;
  }
  res.ok = res.steps > 10 && res.maxRoll < 0.03 && res.maxPitch <= 0.102 && res.maxGrade <= 0.102 &&
           res.maxGradeStep <= 0.12;
  return res;
}

// ---- drivable vehicle: the four wheel raycasts of wheelTest now act through a spring-damper suspension at each corner ----

constexpr double kGravity = 9.81;
constexpr double kEndStop = 4.0;  // metres before the route end where the driver brings the car to rest

// one step of driver input: throttle and brake in 0..1, steer in -1 (right) .. +1 (left)
struct VehicleInput {
  double throttle = 0, brake = 0, steer = 0;
};

// Wheel order FL, FR, RL, RR. The body has a centre height y, pitch (nose up +) and roll (left side up +) in the chart's
// local frame. Each wheel probes H_final vertically at its plan corner: the probe distance against the rest length gives
// the spring compression, its rate gives the damper force, and the four wheel forces drive heave, pitch and roll. Body
// attitude also reacts to forward acceleration (squat and dive) and to sideways acceleration in a bend.
struct Vehicle {
  double wheelbase = 2.6, track = 1.6, cgHeight = 0.55;
  double mass = 1200, springK = 17000, springC = 1500;
  double restLen = 0.62;                  // body corner height over the ground with the spring uncompressed
  double maxComp = 0.30, maxDroop = 0.08;  // bump stop and wheel droop limits, from rest
  double bumpK = 170000, bumpC = 6000;
  double maxAccel = 6.0, brakeDecel = 9.0, dragK = 0.0012, rollRes = 0.12;
  double maxSteer = 0.50;  // rad at the front wheels, reduced with speed

  double x = 0, z = 0, yaw = 0;  // plan position and heading (forward = cos yaw, sin yaw)
  double s = 0, v = 0;           // route arc length (set by the driver) and forward speed
  double y = 0, yVel = 0, pitch = 0, pitchVel = 0, roll = 0, rollVel = 0;
  double comp[4] = {}, compVel[4] = {}, ground[4] = {};  // compression (negative in droop), rate, probed ground height
  bool contact[4] = {};
  double accel = 0, yawRate = 0, latAccel = 0, grade = 0;

  // steering lock that stays comfortable at speed: full lock at rest, less as the car goes faster
  double steerLimit() const { return maxSteer / (1.0 + 0.006 * v * v); }

  void offsets(double dx[4], double dz[4]) const {
    const double hb = wheelbase * 0.5, ht = track * 0.5;
    dx[0] = hb; dx[1] = hb; dx[2] = -hb; dx[3] = -hb;
    dz[0] = ht; dz[1] = -ht; dz[2] = ht; dz[3] = -ht;
  }

  // plan positions of the four wheel contact points
  void corners(double px[4], double pz[4]) const {
    const double fx = std::cos(yaw), fz = std::sin(yaw), lx = -fz, lz = fx;
    double dx[4], dz[4];
    offsets(dx, dz);
    for (int i = 0; i < 4; i++) {
      px[i] = x + fx * dx[i] + lx * dz[i];
      pz[i] = z + fz * dx[i] + lz * dz[i];
    }
  }

  // put the car on the ground at (px, pz) facing heading: the body lies parallel to the four probed wheel points at sag
  void place(const RoadNetwork& net, double px, double pz, double heading, double speed = 0) {
    x = px;
    z = pz;
    yaw = heading;
    v = speed;
    yVel = pitchVel = rollVel = 0;
    double wx[4], wz[4];
    corners(wx, wz);
    for (int i = 0; i < 4; i++) ground[i] = net.finalLocal(wx[i], wz[i], true);
    const double front = ground[0] + ground[1], rear = ground[2] + ground[3], left = ground[0] + ground[2],
                 right = ground[1] + ground[3];
    grade = (front - rear) / (2 * wheelbase);
    pitch = std::atan2(front - rear, 2 * wheelbase);
    roll = std::atan2(left - right, 2 * track);
    const double sag = mass * kGravity / (4 * springK);
    y = 0.25 * (ground[0] + ground[1] + ground[2] + ground[3]) + restLen - sag;
    for (int i = 0; i < 4; i++) {
      comp[i] = sag;
      compVel[i] = 0;
      contact[i] = true;
    }
    accel = yawRate = latAccel = 0;
  }

  // advance by dt, split into small steps so the springs and dampers stay stable
  void step(const RoadNetwork& net, double dt, const VehicleInput& in) {
    if (!(dt > 0)) return;
    const int n = std::max(1, int(std::ceil(dt * 240.0)));
    const double h = dt / n;
    for (int k = 0; k < n; k++) substep(net, h, in);
  }

  void substep(const RoadNetwork& net, double h, const VehicleInput& in) {
    const double thr = std::clamp(in.throttle, 0.0, 1.0), brk = std::clamp(in.brake, 0.0, 1.0);
    const double steerIn = std::clamp(in.steer, -1.0, 1.0);
    double dx[4], dz[4], wx[4], wz[4];
    offsets(dx, dz);
    corners(wx, wz);
    // raycast each wheel onto H_final, then compression = rest length minus body corner height over that ground
    double force[4];
    for (int i = 0; i < 4; i++) {
      const double prev = comp[i];
      ground[i] = net.finalLocal(wx[i], wz[i], true);
      comp[i] = restLen - (y + pitch * dx[i] + roll * dz[i] - ground[i]);
      compVel[i] = (comp[i] - prev) / h;
      double f = 0;
      contact[i] = comp[i] > -maxDroop;  // beyond droop the wheel hangs free
      if (contact[i]) {
        f = springK * comp[i] + springC * compVel[i];  // in tension the spring pulls the body back down
        if (comp[i] > maxComp) f += bumpK * (comp[i] - maxComp) + bumpC * compVel[i];
      }
      force[i] = f;
    }
    // speed along the heading: throttle, brake, drag and the grade under the wheels
    grade = ((ground[0] + ground[1]) - (ground[2] + ground[3])) / (2 * wheelbase);
    double aDrive = thr * maxAccel - kGravity * grade / std::sqrt(1.0 + grade * grade) - dragK * v * std::fabs(v);
    if (v > 1e-6) aDrive -= rollRes;
    double vNew = v + aDrive * h;
    if (vNew < 0) vNew = 0;
    if (brk > 0) vNew = std::max(0.0, vNew - brk * brakeDecel * h);
    accel = (vNew - v) / h;
    v = vNew;
    // bicycle steering: yaw rate = v * tan(steer) / wheelbase, with less lock at speed
    const double delta = steerIn * steerLimit();
    yawRate = v * std::tan(delta) / wheelbase;
    latAccel = v * yawRate;
    const double mid = yaw + 0.5 * yawRate * h;
    x += v * std::cos(mid) * h;
    z += v * std::sin(mid) * h;
    yaw += yawRate * h;
    // heave, pitch and roll from the four wheel forces, plus squat/dive and body lean in a bend
    const double fFront = 0.5 * (force[0] + force[1]), fRear = 0.5 * (force[2] + force[3]);
    const double fLeft = 0.5 * (force[0] + force[2]), fRight = 0.5 * (force[1] + force[3]);
    const double sumF = force[0] + force[1] + force[2] + force[3];
    const double ip = mass * (wheelbase * wheelbase + 4 * cgHeight * cgHeight) / 12.0;
    const double ir = mass * (track * track + 4 * cgHeight * cgHeight) / 12.0;
    yVel += (sumF / mass - kGravity) * h;
    pitchVel += ((fFront - fRear) * wheelbase + mass * accel * cgHeight) / ip * h;
    rollVel += ((fLeft - fRight) * track + mass * latAccel * cgHeight) / ir * h;
    y += yVel * h;
    pitch = std::clamp(pitch + pitchVel * h, -0.6, 0.6);
    roll = std::clamp(roll + rollVel * h, -0.6, 0.6);
  }
};

// a drive path through the network: segment IDs in travel order, each driven from node0 to node1
struct Route {
  const RoadNetwork* net = nullptr;
  std::vector<const RoadSegment*> seg;
  std::vector<double> cum;  // distance from the route start to the start of each segment; cum.back() is the route length
  double length = 0;

  bool build(const RoadNetwork& n, const std::vector<int>& path) {
    net = &n;
    seg.clear();
    cum.assign(1, 0.0);
    length = 0;
    for (int id : path)
      if (id >= 0 && id < int(n.segs.size()) && n.segs[id].sample.size() >= 2) seg.push_back(&n.segs[id]);
    for (const RoadSegment* s : seg) {
      length += s->length;
      cum.push_back(length);
    }
    return !seg.empty();
  }

  // segment index that owns route distance dist; exact segment boundaries stay on the earlier segment
  size_t indexAt(double dist) const {
    size_t k = 0;
    dist = std::clamp(dist, 0.0, length);
    while (k + 1 < seg.size() && dist > cum[k + 1]) k++;
    return k;
  }

  // point, unit tangent and left normal at route distance dist (clamped to the route ends)
  void pointAt(double dist, double& x, double& z, double& tx, double& tz, double& nx, double& nz) const {
    x = z = tx = tz = nx = nz = 0;
    if (seg.empty()) return;
    const size_t k = indexAt(dist);
    const RoadSegment* s = seg[k];
    const double rem = std::clamp(std::clamp(dist, 0.0, length) - cum[k], 0.0, s->length);
    const int n = int(s->sample.size());
    const double fi = std::clamp(rem / s->ds, 0.0, double(n - 1));
    const int i = std::min(int(fi), n - 2);
    const double f = fi - i;
    const Sample& a = s->sample[size_t(i)];
    const Sample& b = s->sample[size_t(i + 1)];
    x = a.x + (b.x - a.x) * f;
    z = a.z + (b.z - a.z) * f;
    nx = a.nx + (b.nx - a.nx) * f;
    nz = a.nz + (b.nz - a.nz) * f;
    const double nl = std::hypot(nx, nz);
    if (nl > 1e-12) {
      nx /= nl;
      nz /= nl;
    }
    tx = nz;
    tz = -nx;
  }

  // nearest centreline point of the route to (qx, qz): returns the route distance, outDist is the plan distance there
  double nearest(double qx, double qz, double& outDist) const {
    double bestD2 = 1e300, bestS = 0;
    for (size_t k = 0; k < seg.size(); k++) {
      const Query q = seg[k]->nearest(qx, qz);
      if (!q.inside) continue;
      double px = 0, pz = 0, tx = 0, tz = 0, nx = 0, nz = 0;
      pointAt(cum[k] + q.s, px, pz, tx, tz, nx, nz);
      const double d2 = (qx - px) * (qx - px) + (qz - pz) * (qz - pz);
      if (d2 < bestD2) {
        bestD2 = d2;
        bestS = std::clamp(cum[k] + q.s, 0.0, length);
      }
    }
    outDist = bestD2 < 1e299 ? std::sqrt(bestD2) : 1e300;
    return bestS;
  }
};

// pure-pursuit driver: steers toward a point ahead on the route, slows for bends, starts gently and stops at the route end
inline VehicleInput followRoute(const Route& route, Vehicle& car, double cruise = 10.0) {
  VehicleInput in;
  if (route.seg.empty()) return in;
  double offset = 0;
  car.s = route.nearest(car.x, car.z, offset);
  const double look = std::clamp(3.0 + 0.5 * car.v, 3.5, 12.0);  // metres ahead of the car on the route
  double x = 0, z = 0, tx = 0, tz = 0, nx = 0, nz = 0;
  route.pointAt(car.s + look, x, z, tx, tz, nx, nz);
  const double fx = std::cos(car.yaw), fz = std::sin(car.yaw), lx = -fz, lz = fx;
  const double dx = x - car.x, dz = z - car.z;
  const double ahead = dx * fx + dz * fz, left = dx * lx + dz * lz;
  // pure-pursuit curvature kappa = 2 * left / distance^2, so the steering angle is atan(wheelbase * kappa)
  const double dist2 = std::max(1e-6, ahead * ahead + left * left);
  const double steerAngle = std::atan2(2.0 * car.wheelbase * left, dist2);
  const double steerLimit = car.steerLimit();
  in.steer = std::clamp(steerAngle / std::max(1e-6, steerLimit), -1.0, 1.0);
  // planned speed: cruise, limited by the bends ahead and by the stop at the route end
  const double latComfort = 3.2;    // m/s^2 sideways in a bend
  const double brakeComfort = 3.5;  // m/s^2 to slow for a bend or the stop
  double vTarget = cruise;
  // the scan starts a little behind the car, so a bend still limits the speed until the car has driven through it
  for (double d = -3.0; d <= 45.0; d += 3.0) {
    double ax = 0, az = 0, atx = 0, atz = 0, anx = 0, anz = 0, bx = 0, bz = 0, btx = 0, btz = 0, bnx = 0, bnz = 0;
    route.pointAt(car.s + d, ax, az, atx, atz, anx, anz);
    route.pointAt(car.s + d + 4.0, bx, bz, btx, btz, bnx, bnz);
    const double turn = std::fabs(std::atan2(atx * btz - atz * btx, atx * btx + atz * btz));
    if (turn > 1e-4) {  // the tangent turned this much over 4 m: radius = 4 / turn
      const double vBend = std::sqrt(latComfort * 4.0 / turn);
      vTarget = std::min(vTarget, std::sqrt(vBend * vBend + 2.0 * brakeComfort * std::max(0.0, d - 1.0)));
    }
  }
  // while the car is still turning hard, hold the speed to what that steering angle can corner at comfortably
  const double steerNow = std::fabs(in.steer) * steerLimit;
  if (steerNow > 1e-3) vTarget = std::min(vTarget, std::sqrt(latComfort * car.wheelbase / std::tan(steerNow)));
  const double remaining = std::max(0.0, route.length - car.s - kEndStop);
  vTarget = std::min(vTarget, std::sqrt(2.0 * brakeComfort * remaining));
  if (vTarget < 0.05 && car.v < 0.4) {
    in.throttle = 0;
    in.brake = 1;
  } else if (car.v < vTarget - 0.15) {
    in.throttle = std::clamp(0.15 + (vTarget - car.v) * 0.35, 0.0, 1.0);
  } else if (car.v > vTarget + 0.1) {
    in.brake = std::clamp((car.v - vTarget) * 0.8, 0.0, 1.0);
  } else {
    in.throttle = 0.12;
  }
  return in;
}

// ---- lane graph and autonomous vehicles: one signed lane offset per directed segment edge, smooth connectors across the
// junction pad, and a pure-pursuit driver that uses the same four-raycast wheel model as followRoute ----
struct LaneEdge {
  int seg = -1;
  bool forward = true;
  double w = 0;  // signed lateral offset in the segment's own (+left) frame
};

struct LaneConnector {
  int fromEdge = -1, toEdge = -1, node = -1;
  std::vector<V2> pts;
  double length = 0;
};

struct LaneGraph {
  bool rightHand = true;
  std::vector<LaneEdge> edges;
  std::vector<LaneConnector> connectors;

  bool build(const RoadNetwork& net, double laneFrac = 0.5, bool rh = true) {
    rightHand = rh;
    edges.clear();
    connectors.clear();
    for (size_t i = 0; i < net.segs.size(); i++) {
      const RoadSegment& sg = net.segs[i];
      if (sg.sample.size() < 2) continue;
      if (!sg.lanes.empty()) {
        // real lane arrays: every lane becomes a directed edge at its own signed lateral offset
        for (const Lane& ln : sg.lanes) edges.push_back({ int(i), ln.dir >= 0, rh ? ln.w : -ln.w });
        continue;
      }
      const double w = std::max(0.5, sg.halfWidth * laneFrac);
      // legacy fallback (no lane array): right-hand traffic keeps right: forward lane on -left, backward on +left
      edges.push_back({ int(i), true, rh ? -w : w });
      edges.push_back({ int(i), false, rh ? w : -w });
    }
    auto nodeAt = [&](const LaneEdge& e) { const RoadSegment& sg = net.segs[size_t(e.seg)]; return e.forward ? sg.node1 : sg.node0; };
    auto startNode = [&](const LaneEdge& e) { const RoadSegment& sg = net.segs[size_t(e.seg)]; return e.forward ? sg.node0 : sg.node1; };
    auto travelDir = [&](const LaneEdge& e, bool atEnd) {
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      const int n = int(sg.sample.size());
      V2 d = atEnd ? V2{ sg.sample[size_t(n - 1)].x - sg.sample[size_t(n - 2)].x,
                         sg.sample[size_t(n - 1)].z - sg.sample[size_t(n - 2)].z }
                   : V2{ sg.sample[1].x - sg.sample[0].x, sg.sample[1].z - sg.sample[0].z };
      const double l = len2(d);
      if (l > 1e-12) d = d * (1 / l);
      if (!e.forward) d = d * -1;
      return d;
    };
    auto edgeEndPoint = [&](const LaneEdge& e) {
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      const Sample& sm = e.forward ? sg.sample.back() : sg.sample.front();
      return V2{ sm.x + sm.nx * e.w, sm.z + sm.nz * e.w };
    };
    auto edgeStartPoint = [&](const LaneEdge& e) {
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      const Sample& sm = e.forward ? sg.sample.front() : sg.sample.back();
      return V2{ sm.x + sm.nx * e.w, sm.z + sm.nz * e.w };
    };
    for (size_t fi = 0; fi < edges.size(); fi++) {
      for (size_t ti = 0; ti < edges.size(); ti++) {
        const LaneEdge& a = edges[fi];
        const LaneEdge& b = edges[ti];
        if (nodeAt(a) != startNode(b) || nodeAt(a) < 0) continue;
        const int node = nodeAt(a);
        if (a.seg == b.seg) {  // U-turn only when the node has no other outgoing edge
          bool other = false;
          for (const LaneEdge& e : edges)
            if (startNode(e) == node && e.seg != a.seg) other = true;
          if (other) continue;
        }
        const V2 p0 = edgeEndPoint(a), p3 = edgeStartPoint(b);
        const V2 t0 = travelDir(a, true), t3 = travelDir(b, false);
        const double d = len2(p3 - p0);
        LaneConnector c;
        c.fromEdge = int(fi);
        c.toEdge = int(ti);
        c.node = node;
        if (d < 0.05) {
          // coincident lane endpoints (straight continuation or same-offset lane change): keep the lane-level link
          c.pts = { p0, p3 };
          c.length = d;
          connectors.push_back(std::move(c));
          continue;
        }
        const V2 p1 = p0 + t0 * (d / 3.0), p2 = p3 - t3 * (d / 3.0);
        constexpr int STEPS = 10;
        V2 prev = p0;
        c.pts.push_back(p0);
        for (int k = 1; k <= STEPS; k++) {
          const double t = k / double(STEPS), u = 1 - t;
          const V2 p = p0 * (u * u * u) + p1 * (3 * u * u * t) + p2 * (3 * u * t * t) + p3 * (t * t * t);
          c.length += len2(p - prev);
          prev = p;
          c.pts.push_back(p);
        }
        connectors.push_back(std::move(c));
      }
    }
    return !edges.empty();
  }
};

struct LaneSample {
  double x = 0, z = 0, y = 0, tx = 1, tz = 0;
};

// a sampled lane path through edges and connectors, with cumulative length and the arc distance of every junction stop bar
struct LanePath {
  std::vector<LaneSample> samples;
  std::vector<double> cum;
  std::vector<double> stops;
  std::vector<int> edgeOrder;
  double length = 0;
  bool stopAtEnd = true;

  bool empty() const { return samples.size() < 2; }

  bool build(const RoadNetwork& net, const LaneGraph& graph, int startEdge, int maxEdges = 4, int turnBias = 0) {
    samples.clear();
    cum.clear();
    stops.clear();
    edgeOrder.clear();
    length = 0;
    if (startEdge < 0 || startEdge >= int(graph.edges.size()) || maxEdges <= 0) return false;
    auto append = [&](const LaneSample& p) {
      if (!samples.empty()) {
        const LaneSample& q = samples.back();
        length += std::hypot(p.x - q.x, p.z - q.z);
      }
      samples.push_back(p);
      cum.push_back(length);
    };
    auto edgePose = [&](const LaneEdge& e, double dist, LaneSample& out) {
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      const double s = e.forward ? dist : sg.length - dist;
      const double fi = std::clamp(s / sg.ds, 0.0, double(sg.sample.size() - 1));
      const int i = std::min(int(fi), int(sg.sample.size()) - 2);
      const double f = fi - i;
      const Sample& a = sg.sample[size_t(i)];
      const Sample& b = sg.sample[size_t(i + 1)];
      double nx = a.nx + (b.nx - a.nx) * f, nz = a.nz + (b.nz - a.nz) * f;
      const double nl = std::hypot(nx, nz);
      if (nl > 1e-12) { nx /= nl; nz /= nl; }
      double tx = nz, tz = -nx;
      if (!e.forward) { tx = -tx; tz = -tz; }
      const double fx = a.nx + (b.nx - a.nx) * f, fz = a.nz + (b.nz - a.nz) * f;
      out.x = a.x + (b.x - a.x) * f + fx * e.w;
      out.z = a.z + (b.z - a.z) * f + fz * e.w;
      out.y = a.h + (b.h - a.h) * f;
      out.tx = tx;
      out.tz = tz;
    };
    auto startPoint = [&](int edge) {
      const LaneEdge& e = graph.edges[size_t(edge)];
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      const Sample& sm = e.forward ? sg.sample.front() : sg.sample.back();
      return V2{ sm.x + sm.nx * e.w, sm.z + sm.nz * e.w };
    };
    auto endPoint = [&](int edge) {
      const LaneEdge& e = graph.edges[size_t(edge)];
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      const Sample& sm = e.forward ? sg.sample.back() : sg.sample.front();
      return V2{ sm.x + sm.nx * e.w, sm.z + sm.nz * e.w };
    };
    auto endNode = [&](int edge) {
      const LaneEdge& e = graph.edges[size_t(edge)];
      return e.forward ? net.segs[size_t(e.seg)].node1 : net.segs[size_t(e.seg)].node0;
    };
    auto startNode = [&](int edge) {
      const LaneEdge& e = graph.edges[size_t(edge)];
      return e.forward ? net.segs[size_t(e.seg)].node0 : net.segs[size_t(e.seg)].node1;
    };
    auto dirAt = [&](int edge, bool atEnd) {
      const LaneEdge& e = graph.edges[size_t(edge)];
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      const int n = int(sg.sample.size());
      V2 d = atEnd ? V2{ sg.sample[size_t(n - 1)].x - sg.sample[size_t(n - 2)].x,
                         sg.sample[size_t(n - 1)].z - sg.sample[size_t(n - 2)].z }
                   : V2{ sg.sample[1].x - sg.sample[0].x, sg.sample[1].z - sg.sample[0].z };
      const double l = len2(d);
      if (l > 1e-12) d = d * (1 / l);
      if (!e.forward) d = d * -1;
      return d;
    };
    int cur = startEdge;
    for (int step = 0; step < maxEdges; step++) {
      const LaneEdge& e = graph.edges[size_t(cur)];
      const RoadSegment& sg = net.segs[size_t(e.seg)];
      edgeOrder.push_back(cur);
      const int n = std::max(2, int(std::ceil(sg.length / 1.0)));
      for (int k = 0; k <= n; k++) {
        if (step > 0 && k == 0) continue;  // the connector already ends at this edge start
        LaneSample p;
        edgePose(e, sg.length * k / double(n), p);
        append(p);
      }
      // stop bar near the end of this segment (before the junction pad)
      stops.push_back(std::max(0.0, length - 2.0));
      const int node = endNode(cur);
      if (node < 0) break;
      // choose the next outgoing edge
      int best = -1;
      double bestScore = -1e300;
      const V2 tin = dirAt(cur, true);
      for (int cand = 0; cand < int(graph.edges.size()); cand++) {
        if (startNode(cand) != node) continue;
        if (cand == cur) continue;
        if (graph.edges[size_t(cand)].seg == e.seg) continue;
        const V2 tout = dirAt(cand, false);
        const double dp = dot2(tin, tout), cr = cross2(tin, tout);
        // lane-level preference: keep right through straight/right turns and take the inner lane on a left turn
        const LaneEdge& ce = graph.edges[size_t(cand)];
        const double rightness = ce.forward ? -ce.w : ce.w;  // positive = further right in this travel direction
        const double laneBias = cr > 0.25 ? -0.03 : 0.03;
        const double score = dp - double(turnBias) * 0.6 * cr + laneBias * rightness;
        if (score > bestScore) { bestScore = score; best = cand; }
      }
      if (best < 0) break;
      // smooth connector across the pad
      const LaneConnector* conn = nullptr;
      for (const LaneConnector& c : graph.connectors)
        if (c.fromEdge == cur && c.toEdge == best) { conn = &c; break; }
      if (conn != nullptr) {
        const LaneSample& prev = samples.back();
        const double y0 = prev.y, y1 = net.nodes[size_t(node)].h;
        for (size_t k = 1; k < conn->pts.size(); k++) {
          LaneSample p;
          p.x = conn->pts[k].x;
          p.z = conn->pts[k].z;
          p.y = y0 + (y1 - y0) * (double(k) / double(conn->pts.size() - 1));
          p.tx = conn->pts[k].x - conn->pts[k - 1].x;
          p.tz = conn->pts[k].z - conn->pts[k - 1].z;
          const double l = std::hypot(p.tx, p.tz);
          if (l > 1e-12) { p.tx /= l; p.tz /= l; }
          append(p);
        }
      } else {
        // straight patch across the node when the connector is missing
        const V2 p0 = endPoint(cur), p3 = startPoint(best);
        LaneSample p;
        p.x = p3.x; p.z = p3.z; p.y = net.nodes[size_t(node)].h;
        p.tx = tin.x; p.tz = tin.z;
        append(p);
        (void)p0;
      }
      cur = best;
    }
    // the last edge stops before the path end; drop its stop bar there because the end stop already covers it
    while (!stops.empty() && length - stops.back() < kEndStop + 2.5) stops.pop_back();
    return samples.size() >= 2;
  }

  void pointAt(double dist, double& x, double& z, double& tx, double& tz, double& nx, double& nz) const {
    x = z = tx = tz = nx = nz = 0;
    if (samples.size() < 2) return;
    dist = std::clamp(dist, 0.0, length);
    auto it = std::lower_bound(cum.begin(), cum.end(), dist);
    size_t i = size_t(it - cum.begin());
    if (i == 0) i = 0;
    else if (i >= cum.size()) i = cum.size() - 1;
    const size_t j = std::min(i, samples.size() - 2);
    const double seg = std::max(1e-9, cum[j + 1] - cum[j]);
    const double f = std::clamp((dist - cum[j]) / seg, 0.0, 1.0);
    const LaneSample& a = samples[j];
    const LaneSample& b = samples[j + 1];
    x = a.x + (b.x - a.x) * f;
    z = a.z + (b.z - a.z) * f;
    tx = a.tx + (b.tx - a.tx) * f;
    tz = a.tz + (b.tz - a.tz) * f;
    const double l = std::hypot(tx, tz);
    if (l > 1e-12) { tx /= l; tz /= l; }
    nx = -tz;
    nz = tx;
  }

  double nearest(double qx, double qz, double& outDist) const {
    double best = 1e300, bestS = 0;
    for (size_t i = 0; i + 1 < samples.size(); i++) {
      const LaneSample& a = samples[i];
      const LaneSample& b = samples[i + 1];
      const double dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz;
      const double t = l2 > 1e-12 ? std::clamp(((qx - a.x) * dx + (qz - a.z) * dz) / l2, 0.0, 1.0) : 0.0;
      const double px = a.x + dx * t, pz = a.z + dz * t;
      const double d2 = (qx - px) * (qx - px) + (qz - pz) * (qz - pz);
      if (d2 < best) {
        best = d2;
        bestS = cum[i] + (cum[i + 1] - cum[i]) * t;
      }
    }
    outDist = best < 1e299 ? std::sqrt(best) : 1e300;
    return bestS;
  }
};

// lane driver state: current path distance, next stop bar and remaining stop time
struct LaneDriver {
  double s = 0, wait = 0;
  std::size_t stopIndex = 0;
  bool holding = false;
};

inline VehicleInput driveLane(const LanePath& path, Vehicle& car, LaneDriver& d, double dt, double cruise = 8.0,
                              bool stopBars = true) {
  VehicleInput in;
  if (path.empty()) return in;
  double offset = 0;
  d.s = path.nearest(car.x, car.z, offset);
  if (stopBars && d.stopIndex < path.stops.size()) {
    const double stopAt = path.stops[d.stopIndex];
    if (!d.holding && d.s >= stopAt - 1.5 && d.s <= stopAt + 1.0 && car.v < 0.4) {
      d.holding = true;
      d.wait = 0;
    }
    if (d.holding) {
      d.wait += dt;
      if (d.wait >= 1.2) {
        d.holding = false;
        d.stopIndex++;
      }
    }
  }
  const double look = std::clamp(3.0 + 0.5 * car.v, 3.5, 12.0);
  double x = 0, z = 0, tx = 0, tz = 0, nx = 0, nz = 0;
  path.pointAt(d.s + look, x, z, tx, tz, nx, nz);
  const double fx = std::cos(car.yaw), fz = std::sin(car.yaw), lx = -fz, lz = fx;
  const double dx = x - car.x, dz = z - car.z;
  const double ahead = dx * fx + dz * fz, left = dx * lx + dz * lz;
  const double dist2 = std::max(1e-6, ahead * ahead + left * left);
  const double steerAngle = std::atan2(2.0 * car.wheelbase * left, dist2);
  in.steer = std::clamp(steerAngle / std::max(1e-6, car.steerLimit()), -1.0, 1.0);
  if (d.holding) {
    in.throttle = 0;
    in.brake = 1;
    return in;
  }
  const double latComfort = 3.0, brakeComfort = 3.5;
  double vTarget = cruise;
  for (double dd = -2.0; dd <= 35.0; dd += 3.0) {
    double ax = 0, az = 0, atx = 0, atz = 0, anx = 0, anz = 0, bx = 0, bz = 0, btx = 0, btz = 0, bnx = 0, bnz = 0;
    path.pointAt(d.s + dd, ax, az, atx, atz, anx, anz);
    path.pointAt(d.s + dd + 4.0, bx, bz, btx, btz, bnx, bnz);
    const double turn = std::fabs(std::atan2(atx * btz - atz * btx, atx * btx + atz * btz));
    if (turn > 1e-4) {
      const double vBend = std::sqrt(latComfort * 4.0 / turn);
      vTarget = std::min(vTarget, std::sqrt(vBend * vBend + 2.0 * brakeComfort * std::max(0.0, dd - 1.0)));
    }
  }
  if (stopBars && d.stopIndex < path.stops.size()) {
    const double remStop = path.stops[d.stopIndex] - d.s - 0.3;
    if (remStop > -0.8) vTarget = std::min(vTarget, std::sqrt(2.0 * brakeComfort * std::max(0.0, remStop)));
  }
  const double remaining = std::max(0.0, path.length - d.s - kEndStop);
  vTarget = std::min(vTarget, std::sqrt(2.0 * brakeComfort * remaining));
  const double steerNow = std::fabs(in.steer) * car.steerLimit();
  if (steerNow > 1e-3) vTarget = std::min(vTarget, std::sqrt(latComfort * car.wheelbase / std::tan(steerNow)));
  if (vTarget < 0.05 && car.v < 0.4) {
    in.throttle = 0;
    in.brake = 1;
  } else if (car.v < vTarget - 0.15) {
    in.throttle = std::clamp(0.15 + (vTarget - car.v) * 0.35, 0.0, 1.0);
  } else if (car.v > vTarget + 0.1) {
    in.brake = std::clamp((car.v - vTarget) * 0.8, 0.0, 1.0);
  } else {
    in.throttle = 0.12;
  }
  return in;
}

struct TrafficCar {
  Vehicle car;
  LanePath path;
  LaneDriver driver;
  double cruise = 8.0;
  bool stopBars = true;
  bool active = false;
};

inline bool spawnLaneCar(const RoadNetwork& net, const LaneGraph& graph, int startEdge, TrafficCar& tc,
                         double cruise = 8.0, int maxEdges = 4, int turnBias = 0, bool stopBars = true) {
  tc.cruise = cruise;
  tc.stopBars = stopBars;
  tc.driver = LaneDriver();
  tc.active = tc.path.build(net, graph, startEdge, maxEdges, turnBias);
  if (!tc.active) return false;
  double x = 0, z = 0, tx = 0, tz = 0, nx = 0, nz = 0;
  const double startS = std::min(3.5, std::max(0.0, tc.path.length * 0.25));
  tc.path.pointAt(startS, x, z, tx, tz, nx, nz);
  tc.driver.s = startS;
  tc.car.place(net, x, z, std::atan2(tz, tx), 0.0);
  return true;
}

inline void stepLaneCar(const RoadNetwork& net, TrafficCar& tc, double dt) {
  if (!tc.active || tc.path.empty() || !(dt > 0)) return;
  const VehicleInput in = driveLane(tc.path, tc.car, tc.driver, dt, tc.cruise, tc.stopBars);
  tc.car.step(net, dt, in);
}

struct LaneTestResult {
  bool ok = false, finished = false, stoppedAtBar = false;
  double time = 0, reached = 0, maxOffset = 0, stopSpeed = 0, maxSpeed = 0;
  int frames = 0, edges = 0;
};

inline LaneTestResult laneTest(const RoadNetwork& net, const LaneGraph& graph, int startEdge, double cruise = 8.0,
                               int maxEdges = 4, int turnBias = 0, bool stopBars = true) {
  LaneTestResult res;
  TrafficCar tc;
  if (!spawnLaneCar(net, graph, startEdge, tc, cruise, maxEdges, turnBias, stopBars)) return res;
  res.edges = int(tc.path.edgeOrder.size());
  const double dt = 1.0 / 60.0;
  while (res.time < 140.0) {
    stepLaneCar(net, tc, dt);
    res.time += dt;
    res.frames++;
    double off = 0;
    const double s = tc.path.nearest(tc.car.x, tc.car.z, off);
    res.maxOffset = std::max(res.maxOffset, off);
    res.maxSpeed = std::max(res.maxSpeed, tc.car.v);
    if (stopBars) {
      for (double st : tc.path.stops) {
        if (std::fabs(s - st) < 1.2 && tc.car.v < 0.2) res.stoppedAtBar = true;
      }
      if (tc.driver.stopIndex >= tc.path.stops.size() && tc.path.length - s < kEndStop + 1.5 && tc.car.v < 0.1) break;
    } else if (tc.path.length - s < kEndStop + 1.0 && tc.car.v < 0.1) {
      break;
    }
  }
  res.reached = tc.driver.s;
  res.stopSpeed = tc.car.v;
  res.finished = tc.driver.s >= tc.path.length - kEndStop - 3.0 && tc.car.v < 0.25;
  res.ok = res.finished && res.maxOffset < 1.0 && res.maxSpeed <= cruise + 3.0 && (!stopBars || res.stoppedAtBar);
  return res;
}

// ---- driven test: the car follows the route through followRoute and reports how the suspension, crests and junctions went ----
struct VehicleTestResult {
  bool ok = false, finished = false;
  double length = 0, time = 0, reached = 0, stopSpeed = 0, maxSpeed = 0;
  int frames = 0;
  double airTime = 0, minComp = 0, maxComp = 0, maxCompVel = 0, maxOffset = 0;
  double maxPitch = 0, maxRoll = 0, maxPitchRate = 0, maxRollRate = 0, maxPitchErr = 0;
  double maxLatAccel = 0, maxHeaveAccel = 0;
  double crestS = 0, crestDrop = 0, crestPitch = 0, crestHeave = 0, crestComp = 0;
  double junctionS = 0, junctionTurn = 0, junctionRoll = 0, junctionOffset = 0, junctionPitchErr = 0, junctionHeave = 0,
         junctionAir = 0, stepGap = 0;
};

inline VehicleTestResult vehicleTest(const RoadNetwork& net, const std::vector<int>& path, double cruise = 10.0,
                                     double wheelbase = 2.6, double track = 1.6) {
  VehicleTestResult res;
  Route route;
  if (!route.build(net, path)) return res;
  res.length = route.length;
  Vehicle car;
  car.wheelbase = wheelbase;
  car.track = track;
  const double startS = 3.5;
  double sx = 0, sz = 0, stx = 0, stz = 0, snx = 0, snz = 0;
  route.pointAt(startS, sx, sz, stx, stz, snx, snz);
  car.place(net, sx, sz, std::atan2(stz, stx));
  car.s = startS;
  auto heightAt = [&](double d) {
    double x = 0, z = 0, tx = 0, tz = 0, nx = 0, nz = 0;
    route.pointAt(d, x, z, tx, tz, nx, nz);
    return net.finalLocal(x, z, true);
  };
  // sharpest grade crest: the largest drop of the road grade from before a point to after it
  double bestDrop = 0;
  for (double d = 6.0; d <= route.length - 6.0; d += 0.5) {
    const double gBefore = (heightAt(d - 0.75) - heightAt(d - 1.75));
    const double gAfter = (heightAt(d + 1.75) - heightAt(d + 0.75));
    if (gBefore - gAfter > bestDrop) {
      bestDrop = gBefore - gAfter;
      res.crestS = d;
    }
  }
  res.crestDrop = bestDrop;
  // junction with the largest heading change between consecutive route segments
  double bestTurn = 0;
  for (size_t k = 1; k < route.seg.size(); k++) {
    const double js = route.cum[k];
    double ax = 0, az = 0, atx = 0, atz = 0, anx = 0, anz = 0, bx = 0, bz = 0, btx = 0, btz = 0, bnx = 0, bnz = 0;
    route.pointAt(js - 0.5, ax, az, atx, atz, anx, anz);
    route.pointAt(js + 0.5, bx, bz, btx, btz, bnx, bnz);
    const double turn = std::fabs(std::atan2(atx * btz - atz * btx, atx * btx + atz * btz));
    if (turn > bestTurn) {
      bestTurn = turn;
      res.junctionS = js;
      res.junctionTurn = turn;
    }
    res.stepGap = std::max(res.stepGap, std::fabs(route.seg[k - 1]->sample.back().h - route.seg[k]->sample.front().h));
  }
  const double dt = 1.0 / 60.0;
  double prevYVel = car.yVel, time = 0;
  while (time < 120.0) {
    if (route.length - car.s < kEndStop + 1.0 && car.v < 0.05) break;
    const VehicleInput in = followRoute(route, car, cruise);
    car.step(net, dt, in);
    time += dt;
    res.frames++;
    double offset = 0;
    car.s = route.nearest(car.x, car.z, offset);
    const double heaveAccel = std::fabs(car.yVel - prevYVel) / dt;
    prevYVel = car.yVel;
    const double roadPitch =
        std::atan2((car.ground[0] + car.ground[1]) - (car.ground[2] + car.ground[3]), 2 * car.wheelbase);
    const double pitchErr = std::fabs(car.pitch - roadPitch);
    const bool air = !car.contact[0] || !car.contact[1] || !car.contact[2] || !car.contact[3];
    if (air) res.airTime += dt;
    res.maxSpeed = std::max(res.maxSpeed, car.v);
    res.maxOffset = std::max(res.maxOffset, offset);
    res.maxPitch = std::max(res.maxPitch, std::fabs(car.pitch));
    res.maxRoll = std::max(res.maxRoll, std::fabs(car.roll));
    res.maxPitchRate = std::max(res.maxPitchRate, std::fabs(car.pitchVel));
    res.maxRollRate = std::max(res.maxRollRate, std::fabs(car.rollVel));
    res.maxPitchErr = std::max(res.maxPitchErr, pitchErr);
    res.maxLatAccel = std::max(res.maxLatAccel, std::fabs(car.latAccel));
    res.maxHeaveAccel = std::max(res.maxHeaveAccel, heaveAccel);
    for (int i = 0; i < 4; i++) {
      res.minComp = std::min(res.minComp, car.comp[i]);
      res.maxComp = std::max(res.maxComp, car.comp[i]);
      res.maxCompVel = std::max(res.maxCompVel, std::fabs(car.compVel[i]));
      if (res.crestS > 0 && std::fabs(car.s - res.crestS) <= 8.0) res.crestComp = std::max(res.crestComp, car.comp[i]);
    }
    if (res.crestS > 0 && std::fabs(car.s - res.crestS) <= 8.0) {
      res.crestPitch = std::max(res.crestPitch, pitchErr);
      res.crestHeave = std::max(res.crestHeave, heaveAccel);
    }
    if (res.junctionS > 0 && car.s >= res.junctionS - 8.0 && car.s <= res.junctionS + 12.0) {
      res.junctionRoll = std::max(res.junctionRoll, std::fabs(car.roll));
      res.junctionOffset = std::max(res.junctionOffset, offset);
      res.junctionPitchErr = std::max(res.junctionPitchErr, pitchErr);
      res.junctionHeave = std::max(res.junctionHeave, heaveAccel);
      if (air) res.junctionAir += dt;
    }
  }
  res.time = time;
  res.reached = car.s;
  res.stopSpeed = car.v;
  res.finished = car.s >= route.length - kEndStop - 1.0 && car.v < 0.1;
  res.ok = res.finished && res.airTime == 0 && res.minComp > -car.maxDroop + 1e-4 && res.maxComp < car.maxComp + 0.02 &&
           res.maxCompVel < 2.0 && res.maxRoll < 0.10 && res.maxPitch < 0.20 && res.maxPitchErr < 0.08 &&
           res.maxPitchRate < 1.2 && res.maxRollRate < 1.2 && res.maxOffset < 3.0 && res.maxHeaveAccel < 10.0 &&
           res.stepGap < 1e-6 && res.junctionAir == 0 && res.junctionRoll < 0.10 && res.junctionOffset < 3.0 &&
           (res.crestS <= 0 || (res.crestPitch < 0.08 && res.crestHeave < 10.0));
  return res;
}

}  // namespace road
