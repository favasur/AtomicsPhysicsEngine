// Standalone console tests for the headless sandbox module (PR 1, PR 2 and PR 3).
// No engine, GPU, window or file access. Exit code 0 means all checks passed.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "adapter.h"
#include "cave_gen.h"
#include "crafting.h"
#include "edit_store.h"
#include "geology.h"
#include "interaction.h"
#include "inventory.h"
#include "material.h"
#include "prospect.h"
#include "raycast.h"
#include "recipes.h"
#include "sandbox_file.h"
#include "trees.h"
#include "tunnel.h"
#include "tunnel_mesh.h"
#include "../../beach/sandbox_sink.h"

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what);
  }
}

bool near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }

sandbox::PlanetAnchor makeAnchor(double x, double y, double z, double height) {
  const double l = std::sqrt(x * x + y * y + z * z);
  return sandbox::PlanetAnchor{ x / l, y / l, z / l, height };
}

double len3(const double v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

double dot3(const double a[3], const double b[3]) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void unitDir(double v[3]) {
  const double l = len3(v);
  if (l > 0) {
    v[0] /= l;
    v[1] /= l;
    v[2] /= l;
  }
}

sandbox::PlanetAnchor anchorOfPoint(const sandbox::WorldAdapter& world, const double p[3]) {
  const double r = len3(p);
  sandbox::PlanetAnchor a;
  a.nx = p[0] / r;
  a.ny = p[1] / r;
  a.nz = p[2] / r;
  a.height = r - world.radius();
  return a;
}

sandbox::PlanetAnchor offsetGround(const sandbox::WorldAdapter& world, const sandbox::PlanetAnchor& base, double dx,
                                   double dz) {
  const sandbox::ChartFrame chart = world.chartOf(base);
  const sandbox::LocalPoint local = world.toLocal(base);
  sandbox::PlanetAnchor a = world.anchorAt(chart, local.x + dx, local.z + dz, 0);
  a.height = world.groundHeight(a);
  return a;
}

// Middle anchor of a log segment (same rule as EditStore duplicate lookup).
sandbox::PlanetAnchor midAnchorOf(const sandbox::PlanetAnchor& a, const sandbox::PlanetAnchor& b) {
  sandbox::PlanetAnchor m;
  const double x = a.nx + b.nx, y = a.ny + b.ny, z = a.nz + b.nz;
  const double l = std::sqrt(x * x + y * y + z * z);
  if (l > 1e-12) {
    m.nx = x / l;
    m.ny = y / l;
    m.nz = z / l;
  }
  m.height = (a.height + b.height) * 0.5;
  return m;
}

uint32_t itemCount(const std::vector<sandbox::RecipeItem>& items, sandbox::Material material) {
  uint32_t total = 0;
  for (const sandbox::RecipeItem& item : items) {
    if (item.material == material) total += item.count;
  }
  return total;
}

// Planet adapter with a chosen radius for the geology tests. It only needs the methods the geology code uses.
class RadiusWorld final : public sandbox::WorldAdapter {
 public:
  RadiusWorld(double radius, int body) : radius_(radius), body_(body) {}
  int body() const override { return body_; }
  double radius() const override { return radius_; }
  sandbox::ChartFrame chartOf(const sandbox::PlanetAnchor&) const override { return sandbox::ChartFrame{}; }
  sandbox::PlanetAnchor anchorAt(const sandbox::ChartFrame&, double, double, double) const override {
    return sandbox::PlanetAnchor{};
  }
  sandbox::LocalPoint toLocal(const sandbox::PlanetAnchor&) const override { return sandbox::LocalPoint{}; }
  void axesAt(const sandbox::PlanetAnchor&, double cx[3], double cz[3]) const override {
    cx[0] = 0;
    cx[1] = 0;
    cx[2] = 0;
    cz[0] = 0;
    cz[1] = 0;
    cz[2] = 0;
  }
  double groundHeight(const sandbox::PlanetAnchor&) const override { return 0.0; }
  void planetPoint(const sandbox::PlanetAnchor& a, double& x, double& y, double& z) const override {
    const double r = radius_ + a.height;
    x = a.nx * r;
    y = a.ny * r;
    z = a.nz * r;
  }
  double distanceMeters(const sandbox::PlanetAnchor& a, const sandbox::PlanetAnchor& b) const override {
    const double d = std::clamp(a.nx * b.nx + a.ny * b.ny + a.nz * b.nz, -1.0, 1.0);
    return radius_ * std::acos(d);
  }

 private:
  double radius_;
  int body_;
};

sandbox::D3 dir3(double x, double y, double z) {
  const sandbox::D3 v = sandbox::normalized(sandbox::D3{ x, y, z });
  return v;
}

bool findDisc(const sandbox::WorldAdapter& world, sandbox::OreType want, sandbox::OreDisc& out) {
  static const double axes[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
  static const double t1s[6][3] = { { 0, 1, 0 }, { 0, 1, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 } };
  static const double t2s[6][3] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
  const int n = 14;
  for (int f = 0; f < 6; f++) {
    for (int iy = 0; iy < n; iy++) {
      for (int ix = 0; ix < n; ix++) {
        const double u = -0.88 + 1.76 * ix / (n - 1);
        const double v = -0.88 + 1.76 * iy / (n - 1);
        const sandbox::D3 dir = dir3(axes[f][0] + t1s[f][0] * u + t2s[f][0] * v,
                                     axes[f][1] + t1s[f][1] * u + t2s[f][1] * v,
                                     axes[f][2] + t1s[f][2] * u + t2s[f][2] * v);
        sandbox::OreDisc disc;
        if (sandbox::discAtDirection(world, dir, disc) && disc.ore == want) {
          out = disc;
          return true;
        }
      }
    }
  }
  return false;
}

bool findEmptyDirection(const sandbox::WorldAdapter& world, sandbox::D3& out) {
  static const double axes[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
  static const double t1s[6][3] = { { 0, 1, 0 }, { 0, 1, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 } };
  static const double t2s[6][3] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
  const int n = 14;
  for (int f = 0; f < 6; f++) {
    for (int iy = 0; iy < n; iy++) {
      for (int ix = 0; ix < n; ix++) {
        const double u = -0.88 + 1.76 * ix / (n - 1);
        const double v = -0.88 + 1.76 * iy / (n - 1);
        const sandbox::D3 dir = dir3(axes[f][0] + t1s[f][0] * u + t2s[f][0] * v,
                                     axes[f][1] + t1s[f][1] * u + t2s[f][1] * v,
                                     axes[f][2] + t1s[f][2] * u + t2s[f][2] * v);
        sandbox::OreDisc disc;
        if (!sandbox::discAtDirection(world, dir, disc)) {
          out = dir;
          return true;
        }
      }
    }
  }
  return false;
}

bool allNone(const sandbox::NodeReadings& r) {
  return r.copper == sandbox::ReadingTier::None && r.tin == sandbox::ReadingTier::None &&
         r.iron == sandbox::ReadingTier::None;
}

struct Probe {
  sandbox::PlanetAnchor origin;
  double dir[3] = {};
  sandbox::RayHit hit;
};

bool shootAt(const sandbox::WorldAdapter& world, double x, double y, double z, Probe& out) {
  sandbox::PlanetAnchor base = makeAnchor(x, y, z, 0);
  base.height = world.groundHeight(base);
  out.origin = base;
  out.origin.height = base.height + 2.5;
  double cx[3] = {}, cz[3] = {};
  world.axesAt(base, cx, cz);
  double dir[3] = { -base.nx * 0.85 + cx[0] * 0.45 + cz[0] * 0.25, -base.ny * 0.85 + cx[1] * 0.45 + cz[1] * 0.25,
                    -base.nz * 0.85 + cx[2] * 0.45 + cz[2] * 0.25 };
  unitDir(dir);
  for (int i = 0; i < 3; i++) out.dir[i] = dir[i];
  out.hit = sandbox::raycastGround(world, out.origin, out.dir, 16.0);
  return out.hit.hit;
}

Probe findGoodHit(const sandbox::WorldAdapter& world) {
  static const double probes[][3] = { { 0.9, 0.35, -0.25 },  { 0.35, 0.9, 0.2 },  { -0.5, 0.6, 0.4 }, { 0.2, -0.8, 0.5 },
                                      { 0.7, 0.2, 0.65 },   { -0.85, 0.25, 0.3 }, { 0.1, 0.55, -0.82 }, { -0.3, -0.4, -0.85 } };
  Probe best;
  bool have = false;
  double bestRadial = -2.0;
  for (const auto& p : probes) {
    Probe c;
    if (!shootAt(world, p[0], p[1], p[2], c)) continue;
    const double radial[3] = { c.hit.anchor.nx, c.hit.anchor.ny, c.hit.anchor.nz };
    const double d = dot3(c.hit.normal, radial);
    if (!have || d > bestRadial) {
      best = c;
      bestRadial = d;
      have = true;
    }
    if (d > 0.995 && c.hit.anchor.height > 0.5) break;
  }
  return best;
}

void testMaterials() {
  using sandbox::Material;
  check(sandbox::isBulk(Material::Sand), "sand is bulk material");
  check(sandbox::isBulk(Material::Dirt), "dirt is bulk material");
  check(sandbox::isBulk(Material::Gravel), "gravel is bulk material");
  check(sandbox::isBulk(Material::StoneShard), "stone shards are bulk material");
  check(sandbox::isBulk(Material::Water), "water is bulk material");
  check(!sandbox::isBulk(Material::Wood), "wood is not bulk material");
  check(!sandbox::isBulk(Material::None), "none is not bulk material");
  check(sandbox::LookupStep == 0.25, "hash key step is 0.25 m");
  check(sandbox::DuplicateTolerance > 0 && sandbox::DuplicateTolerance < sandbox::LookupStep,
        "duplicate tolerance is separate from the hash key step");
}

void testAdapterPlanet() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  check(world.body() == 0, "planet adapter has body 0");
  check(world.radius() > 0, "planet radius comes from the world adapter");

  const PlanetAnchor probe = makeAnchor(0.9, 0.35, -0.25, 0);
  const ChartFrame chart = world.chartOf(probe);
  check(chart.id != 0, "chart id is set");
  check(near(len3(chart.N), 1.0, 1e-12), "chart N is a unit vector");

  const PlanetAnchor base = world.anchorAt(chart, 0, 0, 0);
  const LocalPoint baseLocal = world.toLocal(base);
  check(baseLocal.chartId == chart.id, "chart origin maps back to the same chart");
  check(baseLocal.body == 0, "local point reports the body");
  check(near(baseLocal.x, 0, 1e-6) && near(baseLocal.z, 0, 1e-6), "chart origin maps to x=0, z=0");
  check(near(baseLocal.y, 0, 0), "height over sea is kept");

  const PlanetAnchor off = world.anchorAt(chart, 120.0, -80.0, 12.5);
  const LocalPoint offLocal = world.toLocal(off);
  check(offLocal.chartId == chart.id, "offset point stays on the same chart");
  check(near(offLocal.x, 120.0, 1e-6) && near(offLocal.z, -80.0, 1e-6), "chart coordinates round-trip in metres");
  check(near(offLocal.y, 12.5, 0), "height over sea round-trips exactly");

  const double up[3] = { off.nx, off.ny, off.nz };
  const double step = std::hypot(120.0, -80.0) / world.radius();
  const double expectedDot = 1.0 / std::sqrt(1.0 + step * step);
  check(dot3(up, chart.N) < 1.0 && near(dot3(up, chart.N), expectedDot, 1e-12),
        "up vector turns away from the chart normal on the round planet");

  double cx[3], cz[3];
  world.axesAt(off, cx, cz);
  check(near(len3(cx), 1.0, 1e-9) && near(len3(cz), 1.0, 1e-9), "local axes have unit length");
  check(near(dot3(cx, up), 0.0, 1e-9) && near(dot3(cz, up), 0.0, 1e-9), "local axes are level at the point");
  check(near(dot3(cx, cz), 0.0, 1e-9), "local axes are square to each other");
  const double crossXZ[3] = { cx[1] * cz[2] - cx[2] * cz[1], cx[2] * cz[0] - cx[0] * cz[2],
                              cx[0] * cz[1] - cx[1] * cz[0] };
  check(near(dot3(crossXZ, up), -1.0, 1e-9), "local axes follow the planet normal");

  const double surface = world.distanceMeters(base, off);
  check(near(surface, std::hypot(120.0, -80.0), 1e-3), "surface distance matches chart metres for a short step");

  double px = 0, py = 0, pz = 0;
  world.planetPoint(off, px, py, pz);
  check(near(std::sqrt(px * px + py * py + pz * pz), world.radius() + 12.5, 1e-6),
        "planet point lies at radius plus height over sea");

  const double ground = world.groundHeight(off);
  check(std::isfinite(ground), "untouched ground height is finite");
}

void testAdapterMoon() {
  using namespace sandbox;
  AnalyticAdapter moon(1);
  check(moon.body() == 1, "moon adapter has body 1");
  check(moon.radius() > 0, "moon radius comes from the world adapter");

  const PlanetAnchor probe = makeAnchor(0.2, 0.8, 0.55, 0);
  const ChartFrame chart = moon.chartOf(probe);
  const PlanetAnchor a = moon.anchorAt(chart, 30.0, -25.0, 7.25);
  const LocalPoint local = moon.toLocal(a);
  check(local.chartId == chart.id, "moon point stays on the same chart");
  check(local.body == 1, "moon local point reports body 1");
  check(near(local.x, 30.0, 1e-6) && near(local.z, -25.0, 1e-6), "moon chart coordinates round-trip");
  check(near(local.y, 7.25, 0), "moon height over sea round-trips exactly");

  double px = 0, py = 0, pz = 0;
  moon.planetPoint(a, px, py, pz);
  check(near(std::sqrt(px * px + py * py + pz * pz), moon.radius() + 7.25, 1e-6),
        "moon point lies at moon radius plus height");

  const double moonGround = moon.groundHeight(a);
  check(std::isfinite(moonGround), "moon untouched ground height is finite");

  // Switching back to the planet must restore the planet formulas and their radius.
  AnalyticAdapter planet(0);
  check(planet.radius() > moon.radius(), "planet radius returns after the moon and is larger");
  const PlanetAnchor back = planet.anchorAt(planet.chartOf(probe), 10.0, 20.0, 1.0);
  const LocalPoint bl = planet.toLocal(back);
  check(near(bl.x, 10.0, 1e-6) && near(bl.z, 20.0, 1e-6), "planet coordinates work after the moon");
}

void testRecordsAcrossChartChange() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const PlanetAnchor start = makeAnchor(0.9, 0.35, -0.25, 0);
  double cx[3], cz[3];
  world.axesAt(start, cx, cz);
  const ChartFrame first = world.chartOf(start);
  const double R = world.radius();
  PlanetAnchor away = start;
  ChartFrame second = first;
  bool changed = false;
  for (double d = 32.0; d <= 4096.0 && !changed; d *= 2.0) {
    double dir[3] = { start.nx + cx[0] * (d / R), start.ny + cx[1] * (d / R), start.nz + cx[2] * (d / R) };
    const double l = len3(dir);
    dir[0] /= l;
    dir[1] /= l;
    dir[2] /= l;
    away.nx = dir[0];
    away.ny = dir[1];
    away.nz = dir[2];
    away.height = world.groundHeight(away);
    second = world.chartOf(away);
    if (second.id != first.id) changed = true;
  }
  check(changed, "walking far enough reaches a second chart");
  if (!changed) return;

  EditStore store;
  BulkEdit edit;
  edit.anchor = away;
  edit.material = Material::Sand;
  edit.amount = 0.5;
  edit.kind = EditKind::Deposited;
  check(store.addBulk(world, edit), "place a record across a chart boundary");
  const LocalPoint local = world.toLocal(away);
  check(local.chartId == second.id, "record lies on the second chart");
  const PlanetAnchor back = world.anchorAt(second, local.x, local.z, local.y);
  const BulkEdit* found = store.findBulkNear(world, back, 0.001);
  check(found != nullptr && found->id == edit.id, "record survives the chart id change");
  check(found != nullptr && found->anchor.nx == away.nx && found->anchor.ny == away.ny &&
            found->anchor.nz == away.nz && found->anchor.height == away.height,
        "record keeps its full double anchor across the chart change");
  check(store.removeBulk(edit.id) && store.bulkCount() == 0, "record can be removed after the chart change");
  (void)cz;
}

void testRaycastGround() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hits ground on the curved planet");
  if (!p.hit.hit) return;
  check(p.hit.distance > 0 && p.hit.distance <= 16.0, "hit distance lies along the ray");

  double originPoint[3] = {};
  world.planetPoint(p.origin, originPoint[0], originPoint[1], originPoint[2]);
  const double onRay[3] = { originPoint[0] + p.dir[0] * p.hit.distance, originPoint[1] + p.dir[1] * p.hit.distance,
                            originPoint[2] + p.dir[2] * p.hit.distance };
  check(near(p.hit.point[0], onRay[0], 1e-6) && near(p.hit.point[1], onRay[1], 1e-6) &&
            near(p.hit.point[2], onRay[2], 1e-6),
        "hit point lies on the ray");
  check(near(len3(p.hit.point), world.radius() + p.hit.anchor.height, 1e-3),
        "hit point lies at radius plus ground height on the curved planet");
  const PlanetAnchor at = anchorOfPoint(world, p.hit.point);
  PlanetAnchor flat = at;
  flat.height = 0;
  check(near(p.hit.anchor.height, world.groundHeight(flat), 1e-6), "hit anchor height matches the ground height");
  const double originRadial[3] = { p.origin.nx, p.origin.ny, p.origin.nz };
  const double hitRadial[3] = { p.hit.anchor.nx, p.hit.anchor.ny, p.hit.anchor.nz };
  check(dot3(originRadial, hitRadial) < 1.0, "hit direction turns on the curved planet");

  const double upDir[3] = { p.origin.nx, p.origin.ny, p.origin.nz };
  check(!raycastGround(world, p.origin, upDir, 32.0).hit, "ray that points away from the planet misses");
}

void testRaycastNormalAndAdjacent() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the normal check");
  if (!p.hit.hit) return;

  check(near(len3(p.hit.normal), 1.0, 1e-9), "surface normal is unit length");
  const double radial[3] = { p.hit.anchor.nx, p.hit.anchor.ny, p.hit.anchor.nz };
  check(dot3(p.hit.normal, radial) > 0.0, "surface normal points outward");

  // Expected normal from the ground slope along the local level axes: radial - slope.
  const double R = world.radius();
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);
  const double probe = 0.25;
  auto groundAt = [&](double ax, double az) {
    double q[3] = { radial[0] + (cx[0] * ax + cz[0] * az) / R, radial[1] + (cx[1] * ax + cz[1] * az) / R,
                    radial[2] + (cx[2] * ax + cz[2] * az) / R };
    unitDir(q);
    return world.groundHeight(PlanetAnchor{ q[0], q[1], q[2], 0 });
  };
  const double sx = (groundAt(probe, 0) - groundAt(-probe, 0)) / (2 * probe);
  const double sz = (groundAt(0, probe) - groundAt(0, -probe)) / (2 * probe);
  double expected[3] = { radial[0] - cx[0] * sx - cz[0] * sz, radial[1] - cx[1] * sx - cz[1] * sz,
                         radial[2] - cx[2] * sx - cz[2] * sz };
  unitDir(expected);
  check(dot3(p.hit.normal, expected) > 1.0 - 1e-9, "normal is the radial direction plus the ground slope");
  const double k = dot3(p.hit.normal, radial);
  check(near(dot3(p.hit.normal, cx), -sx * k, 1e-9) && near(dot3(p.hit.normal, cz), -sz * k, 1e-9),
        "normal tilts against the ground slope");

  const double delta[3] = { p.hit.adjacent[0] - p.hit.point[0], p.hit.adjacent[1] - p.hit.point[1],
                            p.hit.adjacent[2] - p.hit.point[2] };
  check(near(len3(delta), AdjacentStep, 1e-9) && near(dot3(delta, p.hit.normal), AdjacentStep, 1e-9),
        "adjacent point is AdjacentStep along the normal");
  const PlanetAnchor adj = anchorOfPoint(world, p.hit.adjacent);
  PlanetAnchor adjFlat = adj;
  adjFlat.height = 0;
  check(adj.height > world.groundHeight(adjFlat) + 0.05, "adjacent point sits outside the hit surface");
}

void testHarvestGround() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the ground harvest");
  if (!p.hit.hit) return;

  const Material mats[] = { Material::Sand, Material::Dirt, Material::Gravel, Material::StoneShard, Material::Water };
  for (Material m : mats) {
    EditStore store;
    const HarvestResult h = harvestBulk(world, store, p.hit, m, 0.25);
    check(h.ok && h.fromGround, "harvest of untouched ground succeeds");
    check(!h.drops.empty(), "harvest returns drops");
    bool matches = !h.drops.empty();
    double total = 0;
    for (const Drop& d : h.drops) {
      if (d.material != m) matches = false;
      total += d.amount;
    }
    check(matches, "harvest drops match the ground material");
    check(near(total, 0.25, 1e-9), "harvest drops keep the requested amount");
    check(store.bulkCount() == 1, "harvest leaves a removed bulk record");
  }
  {
    EditStore store;
    const HarvestResult wood = harvestBulk(world, store, p.hit, Material::Wood, 0.25);
    check(!wood.ok && wood.drops.empty(), "harvest rejects non-bulk wood as ground material");
  }
}

void testPlaceAndHarvest() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the place and harvest checks");
  if (!p.hit.hit) return;
  EditStore store;

  const PlayerCapsule here{ p.hit.anchor, 0.35, 1.8 };
  const PlaceResult blocked = placeBulk(world, store, p.hit, Material::Sand, 0.4, here);
  check(!blocked.ok && blocked.error == PlaceError::PlayerOverlap, "placing into the player capsule is rejected");
  check(store.bulkCount() == 0, "rejected placement stores nothing");

  const PlanetAnchor away = offsetGround(world, p.hit.anchor, 4.0, 0.0);
  const PlayerCapsule elsewhere{ away, 0.35, 1.8 };
  const PlaceResult wood = placeBulk(world, store, p.hit, Material::Wood, 0.4, elsewhere);
  check(!wood.ok && wood.error == PlaceError::NotBulkMaterial, "place rejects wood as bulk material");
  const PlaceResult zero = placeBulk(world, store, p.hit, Material::Sand, 0.0, elsewhere);
  check(!zero.ok && zero.error == PlaceError::BadAmount, "place rejects a zero amount");

  const double volume = 0.4;
  const PlaceResult placed = placeBulk(world, store, p.hit, Material::Gravel, volume, elsewhere);
  check(placed.ok && placed.error == PlaceError::None, "place outside the player capsule succeeds");
  check(placed.edit.anchor.nx == p.hit.anchor.nx && placed.edit.anchor.ny == p.hit.anchor.ny &&
            placed.edit.anchor.nz == p.hit.anchor.nz && placed.edit.anchor.height == p.hit.anchor.height,
        "placed record keeps the full double ground anchor");
  check(placed.edit.material == Material::Gravel && placed.edit.amount == volume &&
            placed.edit.kind == EditKind::Deposited,
        "placed record keeps material, volume and kind");
  check(placed.edit.id != 0 && store.bulkCount() == 1, "placed record is stored");
  const BulkEdit* stored = store.findBulkNear(world, p.hit.anchor, 0.001);
  check(stored != nullptr && stored->id == placed.edit.id, "placed record is found at the hit anchor");

  const PlaceResult again = placeBulk(world, store, p.hit, Material::Sand, volume, elsewhere);
  check(!again.ok && again.error == PlaceError::Occupied, "placing again at an occupied point is rejected");
  check(store.bulkCount() == 1, "rejected occupied placement changes nothing");

  const HarvestResult back = harvestBulk(world, store, p.hit, Material::Sand, 0.1);
  check(back.ok && !back.fromGround, "harvest takes the placed bulk record");
  check(back.drops.size() == 1 && back.drops[0].material == Material::Gravel && near(back.drops[0].amount, volume, 0),
        "place and harvest round-trip returns drops that match material and amount");
  check(store.bulkCount() == 0, "harvest removes the placed record from the store");
}

void testInventoryStacks() {
  using namespace sandbox;
  Inventory inv;
  check(inv.slotCount() == InventorySlots && InventorySlots == 36, "inventory has 36 slots");
  check(inv.selected() == 0, "first hotbar slot is selected by default");
  bool allEmpty = true;
  for (int i = 0; i < inv.slotCount(); i++) allEmpty = allEmpty && inv.stack(i).empty();
  check(allEmpty, "new inventory is empty");

  check(inv.add(Material::Sand, 10) == 0, "add sand with no leftover");
  check(inv.stack(0).material == Material::Sand && inv.stack(0).count == 10, "sand goes into the first slot");
  check(inv.add(Material::Sand, 50) == 0 && inv.stack(0).count == 60, "sand merges into the existing stack");
  check(inv.add(Material::Sand, 10) == 0, "add sand past the stack limit");
  check(inv.stack(0).count == MaxStack && inv.stack(1).material == Material::Sand && inv.stack(1).count == 6,
        "stack stops at the limit and the rest starts a new stack");
  check(inv.count(Material::Sand) == 70, "count sums all sand stacks");
  check(inv.add(Material::Dirt, 3) == 0 && inv.stack(2).material == Material::Dirt && inv.stack(2).count == 3,
        "a new material does not merge with sand");
  check(inv.add(Material::None, 5) == 5, "none material is not added");
  check(inv.add(Material::Sand, 0) == 0 && inv.count(Material::Sand) == 70, "zero count adds nothing");

  Inventory limit;
  check(limit.add(Material::Gravel, MaxStack * 2 + 2) == 0, "add more than two stacks");
  check(limit.stack(0).count == MaxStack && limit.stack(1).count == MaxStack && limit.stack(2).count == 2,
        "stacks fill up to the limit in order");
  Inventory full;
  const uint32_t cap = static_cast<uint32_t>(MaxStack) * static_cast<uint32_t>(InventorySlots);
  check(full.add(Material::Dirt, cap + 5) == 5, "extra items are returned when the inventory is full");
  check(full.count(Material::Dirt) == cap, "full inventory keeps exactly the capacity");
  check(full.add(Material::Sand, 1) == 1, "no room for another material in a full inventory");

  Inventory split;
  split.add(Material::Dirt, 30);
  check(split.split(0, 10) == 1, "split puts the new stack in the first empty slot");
  check(split.stack(0).count == 20 && split.stack(1).material == Material::Dirt && split.stack(1).count == 10,
        "split keeps part in the first stack and puts the rest in the new stack");
  check(split.split(0, 0) == -1, "split with zero count is rejected");
  check(split.split(0, 20) == -1, "split of the whole stack is rejected");
  check(split.split(0, 25) == -1, "split above the stack count is rejected");
  check(split.split(3, 1) == -1, "split from an empty slot is rejected");
  check(split.split(-1, 1) == -1, "split from a bad slot is rejected");
  check(split.split(0, 5) == 2, "second split uses the next empty slot");
  check(split.count(Material::Dirt) == 30, "split keeps the total count");
  Inventory splitFull;
  splitFull.add(Material::Dirt, cap);
  check(splitFull.split(0, 1) == -1, "split fails when there is no empty slot");

  Inventory rem;
  rem.add(Material::Gravel, 80);
  check(rem.stack(0).count == MaxStack && rem.stack(1).count == 16, "gravel fills two stacks");
  check(!rem.remove(Material::Gravel, 81) && rem.count(Material::Gravel) == 80 && rem.stack(0).count == MaxStack,
        "remove of more than held is rejected and changes nothing");
  check(!rem.remove(Material::Sand, 1) && rem.count(Material::Sand) == 0, "remove of another material is rejected");
  check(rem.remove(Material::Gravel, 20) && rem.stack(0).count == 44 && rem.stack(1).count == 16,
        "remove takes items from the first stack first");
  check(rem.remove(Material::Gravel, 44) && rem.stack(0).empty() && rem.stack(1).count == 16,
        "remove empties a stack when it takes all items");
  check(rem.remove(Material::Gravel, 16) && rem.count(Material::Gravel) == 0, "remove takes items from later stacks");
  check(!rem.remove(Material::None, 1), "remove of none material is rejected");
}

void testHotbarSelection() {
  using namespace sandbox;
  Inventory inv;
  check(inv.selected() == 0 && inv.selectedStack().empty(), "hotbar starts on an empty slot 0");
  check(inv.hotbarStack(HotbarSlots - 1).empty() && inv.hotbarStack(HotbarSlots).empty(), "hotbar has 9 slots");

  inv.add(Material::Sand, MaxStack);           // slot 0
  inv.add(Material::Dirt, MaxStack);           // slot 1
  inv.add(Material::Gravel, MaxStack);         // slot 2
  inv.add(Material::StoneShard, MaxStack);     // slot 3
  inv.add(Material::Water, MaxStack);          // slot 4
  inv.add(Material::Wood, MaxStack);           // slot 5
  inv.add(Material::Sand, 1);                  // slot 6
  inv.add(Material::Dirt, 1);                  // slot 7
  inv.add(Material::Gravel, 1);                // slot 8
  inv.add(Material::StoneShard, 1);            // slot 9

  check(inv.select(0) && inv.selectedStack().material == Material::Sand, "selected stack follows slot 0");
  check(inv.select(4) && inv.selected() == 4 && inv.selectedStack().material == Material::Water,
        "selecting a hotbar slot shows its stack");
  check(inv.select(8) && inv.selectedStack().material == Material::Gravel && inv.selectedStack().count == 1,
        "last hotbar slot 8 can be selected");
  check(!inv.select(HotbarSlots) && inv.selected() == 8, "slot 9 is outside the hotbar and changes nothing");
  check(!inv.select(-1) && inv.selected() == 8, "negative hotbar index changes nothing");
  check(inv.hotbarStack(HotbarSlots).empty(), "hotbarStack rejects a slot outside the hotbar");
  check(inv.stack(InventorySlots).empty(), "stack rejects a slot outside the inventory");
}

void testRecipes() {
  using namespace sandbox;
  const Material mats[] = { Material::Sand, Material::Dirt, Material::Gravel, Material::StoneShard, Material::Water,
                            Material::Wood };

  RecipeBook book;
  std::string err;
  check(book.loadFromFile("recipes.txt", &err), "recipes.txt loads");
  if (book.all().empty()) {
    std::printf("recipe load error: %s\n", err.c_str());
    return;
  }
  check(book.find("gravel_from_stone") != nullptr, "gravel_from_stone is in recipes.txt");
  check(book.find("sand_from_gravel") != nullptr, "sand_from_gravel is in recipes.txt");
  check(book.find("dirt_mix") != nullptr, "dirt_mix is in recipes.txt");
  check(book.all().size() >= 3, "recipes.txt has the planned recipes");

  bool allValid = true;
  for (const Recipe& r : book.all()) {
    if (r.id.empty() || r.inputs.empty() || r.outputs.empty()) allValid = false;
    for (const RecipeItem& it : r.inputs) {
      if (it.material == Material::None || it.count == 0) allValid = false;
    }
    for (const RecipeItem& it : r.outputs) {
      if (it.material == Material::None || it.count == 0) allValid = false;
    }
  }
  check(allValid, "every recipe has valid inputs and outputs");

  // Every recipe in recipes.txt crafts from stocked inputs, consumes them and adds the outputs.
  for (const Recipe& r : book.all()) {
    Inventory inv;
    bool stocked = true;
    for (const RecipeItem& it : r.inputs) {
      if (inv.add(it.material, it.count * 3) != 0) stocked = false;
    }
    check(stocked, "stock the inputs for a recipe");
    uint32_t before[6] = {};
    for (int i = 0; i < 6; i++) before[i] = inv.count(mats[i]);
    const CraftResult cr = book.craft(r.id, inv);
    check(cr.ok && cr.error == CraftError::None, "recipe crafts from stocked inputs");
    bool countsOk = true;
    for (int i = 0; i < 6; i++) {
      const uint32_t expect = before[i] - itemCount(r.inputs, mats[i]) + itemCount(r.outputs, mats[i]);
      if (inv.count(mats[i]) != expect) countsOk = false;
    }
    check(countsOk, "craft consumes the inputs and adds the outputs");
  }

  // Every recipe with exact input counts leaves nothing of the inputs and adds the outputs.
  for (const Recipe& r : book.all()) {
    Inventory inv;
    for (const RecipeItem& it : r.inputs) inv.add(it.material, it.count);
    check(book.canCraft(r.id, inv), "canCraft is true with exact inputs");
    const CraftResult cr = book.craft(r.id, inv);
    check(cr.ok, "recipe crafts with exact inputs");
    bool consumed = true, made = true;
    for (const RecipeItem& it : r.inputs) {
      if (inv.count(it.material) != itemCount(r.outputs, it.material)) consumed = false;
    }
    for (const RecipeItem& it : r.outputs) {
      if (inv.count(it.material) < it.count) made = false;
    }
    check(consumed, "exact inputs are consumed");
    check(made, "outputs are added");
  }

  {
    Inventory inv;
    inv.add(Material::Dirt, 5);
    const CraftResult cr = book.craft("gravel_from_stone", inv);
    check(!cr.ok && cr.error == CraftError::MissingInputs, "craft without inputs fails cleanly");
    check(inv.count(Material::Dirt) == 5 && inv.count(Material::Gravel) == 0 && inv.count(Material::StoneShard) == 0,
          "failed craft changes nothing");
    check(!book.canCraft("gravel_from_stone", inv), "canCraft is false without inputs");
  }

  {
    Inventory inv;
    const uint32_t fill = static_cast<uint32_t>((InventorySlots - 2) * MaxStack);
    check(inv.add(Material::Sand, MaxStack) == 0 && inv.add(Material::Gravel, MaxStack) == 0 &&
              inv.add(Material::Water, fill) == 0,
          "inventory for the full-output check is ready");
    check(book.canCraft("dirt_mix", inv), "canCraft is true when the inputs exist but there is no room");
    const CraftResult cr = book.craft("dirt_mix", inv);
    check(!cr.ok && cr.error == CraftError::OutputFull, "craft fails cleanly when outputs do not fit");
    check(inv.count(Material::Sand) == MaxStack && inv.count(Material::Gravel) == MaxStack &&
              inv.count(Material::Dirt) == 0 && inv.count(Material::Water) == fill,
          "craft with no room changes nothing");
  }

  {
    Inventory inv;
    inv.add(Material::Sand, 7);
    const CraftResult cr = book.craft("no_such_recipe", inv);
    check(!cr.ok && cr.error == CraftError::UnknownRecipe, "unknown recipe fails cleanly");
    check(inv.count(Material::Sand) == 7 && inv.count(Material::Dirt) == 0, "unknown recipe changes nothing");
    check(!book.canCraft("no_such_recipe", inv), "unknown recipe cannot be crafted");
    check(!book.craft("", inv).ok, "empty recipe id fails cleanly");
    check(book.find("no_such_recipe") == nullptr, "unknown recipe is not found");
  }

  {
    RecipeBook small;
    check(small.loadFromText("# comment\r\n  mix :  1 sand + 2 dirt -> 3 gravel  # tail\r\n", &err) &&
              small.all().size() == 1 && small.all()[0].id == "mix" && small.all()[0].inputs.size() == 2 &&
              small.all()[0].outputs.size() == 1 && small.all()[0].outputs[0].material == Material::Gravel &&
              small.all()[0].outputs[0].count == 3,
          "parser handles comments, CRLF and extra spaces");
    check(!small.loadFromText("broken: 1 sand 2 gravel", &err) && !err.empty(), "parser rejects a line without '->'");
    check(!small.loadFromText("broken 1 sand -> 2 gravel", &err) && !err.empty(),
          "parser rejects a line without ':'");
    check(!small.loadFromText("bad: 1 mud -> 2 gravel", &err) && !err.empty(), "parser rejects an unknown material");
    check(!small.loadFromText("bad: 0 sand -> 2 gravel", &err) && !err.empty(), "parser rejects a zero count");
    check(!small.loadFromText("bad: 1 sand -> 0 gravel", &err) && !err.empty(), "parser rejects a zero output count");
    check(!small.loadFromText("bad: -> 2 gravel", &err) && !err.empty(), "parser rejects missing inputs");
    check(!small.loadFromText("bad: 1 sand ->", &err) && !err.empty(), "parser rejects missing outputs");
    check(!small.loadFromText("mix: 1 sand -> 2 gravel\nmix: 1 dirt -> 2 sand\n", &err) && !err.empty(),
          "parser rejects a duplicate recipe id");
    check(!small.loadFromText("# only comments\n", &err) && !err.empty(), "parser rejects a text with no recipes");
    check(small.all().size() == 1 && small.all()[0].id == "mix", "failed load keeps the old recipes");
    check(!small.loadFromFile("no_such_recipes_file.txt", &err) && !err.empty(), "missing recipe file fails cleanly");
  }
}

void testCraftingKnappingAndClay() {
  using namespace sandbox;
  ItemLedger ledger;
  check(ledger.count(Material::StoneShard) == 0 && ledger.count(CraftItem::Clay) == 0, "a new item ledger is empty");
  check(ledger.count(Material::None) == 0 && ledger.count(CraftItem::None) == 0 &&
            ledger.count(static_cast<CraftItem>(255)) == 0,
        "invalid item indices read as zero");

  ledger.add(Material::StoneShard, 5);
  check(ledger.count(Material::StoneShard) == 5, "items accumulate in the ledger");
  check(!ledger.remove(Material::StoneShard, 6) && ledger.count(Material::StoneShard) == 5,
        "removing more than held fails and leaves the ledger unchanged");
  check(ledger.remove(Material::StoneShard, 0) && ledger.remove(Material::StoneShard, 2) &&
            ledger.count(Material::StoneShard) == 3,
        "removing zero or part of a stack leaves the rest");
  ledger.add(Material::None, 4);
  ledger.add(CraftItem::None, 4);
  check(ledger.count(Material::None) == 0 && ledger.count(CraftItem::None) == 0, "adding None is ignored");

  bool craftNamesOk = CraftItemCount == 17;
  std::vector<std::string> craftNames;
  for (std::size_t i = 1; i < CraftItemCount; i++) {
    const CraftItem item = static_cast<CraftItem>(i);
    const char* name = craftItemName(item);
    if (name == nullptr || name[0] == '\0' || std::strcmp(name, "none") == 0 ||
        std::find(craftNames.begin(), craftNames.end(), name) != craftNames.end()) {
      craftNamesOk = false;
    }
    craftNames.emplace_back(name != nullptr ? name : "");
  }
  check(craftNamesOk, "every craft item has a unique non-empty name");
  check(std::strcmp(craftItemName(CraftItem::None), "none") == 0 &&
            std::strcmp(craftItemName(CraftItem::Count), "none") == 0,
        "None and Count have no craft item name");

  // Stone-shard knapping: axe, knife, shovel and prospecting pick.
  bool knapRulesOk = KnapToolCount == 4;
  std::vector<std::string> knapIds;
  for (std::size_t i = 0; i < KnapToolCount; i++) {
    const KnapTool tool = static_cast<KnapTool>(i);
    const KnappingRecipe* rule = knappingRecipe(tool);
    if (rule == nullptr || rule->tool != tool || rule->output == CraftItem::None || rule->stoneShards == 0 ||
        rule->strikes == 0 || rule->id == nullptr || rule->id[0] == '\0' || rule->what == nullptr ||
        rule->what[0] == '\0' || std::strcmp(knapToolName(tool), "none") == 0 ||
        std::find(knapIds.begin(), knapIds.end(), rule->id) != knapIds.end()) {
      knapRulesOk = false;
    }
    if (rule != nullptr) knapIds.emplace_back(rule->id != nullptr ? rule->id : "");
  }
  check(knapRulesOk, "all four knapping tools have valid unique recipes");
  check(knappingRecipe(static_cast<KnapTool>(KnapToolCount)) == nullptr &&
            std::strcmp(knapToolName(static_cast<KnapTool>(KnapToolCount)), "none") == 0,
        "unknown knapping tools are rejected");

  for (std::size_t i = 0; i < KnapToolCount; i++) {
    const KnapTool tool = static_cast<KnapTool>(i);
    const KnappingRecipe* rule = knappingRecipe(tool);
    if (rule == nullptr) continue;
    ItemLedger l;
    l.add(Material::StoneShard, rule->stoneShards + 2);
    const KnapResult res = knapStoneTool(tool, l);
    check(res.ok && res.error == KnapError::None && res.output == rule->output && res.outputCount == 1 &&
              res.shardsUsed == rule->stoneShards && res.strikes == rule->strikes,
          "knapping a tool returns its recipe output, shard cost and strikes");
    check(l.count(rule->output) == 1 && l.count(Material::StoneShard) == 2,
          "knapping consumes exactly the recipe shards and adds one tool");

    ItemLedger poor;
    poor.add(Material::StoneShard, rule->stoneShards - 1);
    const KnapResult miss = knapStoneTool(tool, poor);
    check(!miss.ok && miss.error == KnapError::MissingShards && miss.output == CraftItem::None &&
              poor.count(Material::StoneShard) == rule->stoneShards - 1 && poor.count(rule->output) == 0,
          "knapping with too few shards fails and changes nothing");
  }

  {
    ItemLedger l;
    l.add(Material::StoneShard, 99);
    const KnapResult res = knapStoneTool(static_cast<KnapTool>(KnapToolCount), l);
    check(!res.ok && res.error == KnapError::UnknownTool && l.count(Material::StoneShard) == 99,
          "knapping an unknown tool fails and changes nothing");
  }

  // Clay forming: bowl, crucible and tool/ingot molds.
  bool clayRulesOk = ClayFormCount == 4;
  std::vector<std::string> formIds;
  for (std::size_t i = 0; i < ClayFormCount; i++) {
    const ClayForm form = static_cast<ClayForm>(i);
    const ClayFormRecipe* rule = clayFormRecipe(form);
    if (rule == nullptr || rule->form != form || rule->unfired == CraftItem::None || rule->fired == CraftItem::None ||
        rule->unfired == rule->fired || rule->clay == 0 || rule->strokes == 0 || !(rule->fireSeconds > 0.0) ||
        rule->id == nullptr || rule->id[0] == '\0' || rule->what == nullptr || rule->what[0] == '\0' ||
        std::strcmp(clayFormName(form), "none") == 0 ||
        std::find(formIds.begin(), formIds.end(), rule->id) != formIds.end()) {
      clayRulesOk = false;
    }
    if (rule != nullptr) formIds.emplace_back(rule->id != nullptr ? rule->id : "");
  }
  check(clayRulesOk, "all four clay forms have valid unique recipes");
  check(clayFormRecipe(static_cast<ClayForm>(ClayFormCount)) == nullptr &&
            std::strcmp(clayFormName(static_cast<ClayForm>(ClayFormCount)), "none") == 0,
        "unknown clay forms are rejected");

  for (std::size_t i = 0; i < ClayFormCount; i++) {
    const ClayForm form = static_cast<ClayForm>(i);
    const ClayFormRecipe* rule = clayFormRecipe(form);
    if (rule == nullptr) continue;
    const uint32_t batch = 3;
    ItemLedger l;
    l.add(CraftItem::Clay, rule->clay * batch + 1);
    const ClayFormResult res = formClay(form, batch, l);
    check(res.ok && res.error == ClayFormError::None && res.unfired == rule->unfired && res.count == batch &&
              res.clayUsed == rule->clay * batch && res.strokes == rule->strokes * batch,
          "forming clay returns the unfired item, count, clay cost and strokes");
    check(l.count(rule->unfired) == batch && l.count(CraftItem::Clay) == 1,
          "clay forming consumes the recipe clay and adds the unfired batch");

    ItemLedger stocked;
    stocked.add(CraftItem::Clay, 100);
    const ClayFormResult zero = formClay(form, 0, stocked);
    const ClayFormResult tooMany = formClay(form, ClayFormMaxBatch + 1, stocked);
    check(!zero.ok && zero.error == ClayFormError::BadCount && !tooMany.ok &&
              tooMany.error == ClayFormError::BadCount && stocked.count(CraftItem::Clay) == 100,
          "clay forming rejects zero and oversized batches without consuming clay");

    ItemLedger empty;
    const ClayFormResult miss = formClay(form, 1, empty);
    check(!miss.ok && miss.error == ClayFormError::MissingClay && miss.unfired == CraftItem::None &&
              empty.count(rule->unfired) == 0 && empty.count(CraftItem::Clay) == 0,
          "forming clay without raw clay fails and changes nothing");
  }

  {
    ItemLedger l;
    l.add(CraftItem::Clay, 50);
    const ClayFormResult res = formClay(static_cast<ClayForm>(ClayFormCount), 1, l);
    check(!res.ok && res.error == ClayFormError::UnknownForm && l.count(CraftItem::Clay) == 50,
          "forming an unknown shape fails and changes nothing");
  }
}

void testPitKilnAndSmelting() {
  using namespace sandbox;

  // Pit kilns: load, light with wood, fire for the recipe duration, collect fired clay.
  {
    PitKilnState kiln;
    ItemLedger empty;
    check(empty.count(Material::Wood) == 0 && !kiln.loaded() && !kiln.firing() && !kiln.done(),
          "a new pit kiln is empty");
    check(loadPitKiln(kiln, ClayForm::Bowl, 1, empty) == PitKilnError::MissingItems,
          "loading missing unfired clay fails");
    check(lightPitKiln(kiln, empty) == PitKilnError::EmptyKiln, "lighting an empty kiln fails");
    check(collectPitKiln(kiln, empty) == PitKilnError::EmptyKiln, "collecting an empty kiln fails");

    ItemLedger stocked;
    stocked.add(CraftItem::ClayBowl, 20);
    check(loadPitKiln(kiln, static_cast<ClayForm>(ClayFormCount), 1, stocked) == PitKilnError::UnknownForm,
          "loading an unknown clay form fails");
    check(loadPitKiln(kiln, ClayForm::Bowl, 0, stocked) == PitKilnError::BadCount &&
              loadPitKiln(kiln, ClayForm::Bowl, PitKilnCapacity + 1, stocked) == PitKilnError::BadCount,
          "loading zero or too many items fails");
    check(kiln.phase == PitKilnPhase::Empty && stocked.count(CraftItem::ClayBowl) == 20,
          "failed pit-kiln loads leave the kiln and ledger unchanged");
  }

  for (std::size_t i = 0; i < ClayFormCount; i++) {
    const ClayForm form = static_cast<ClayForm>(i);
    const ClayFormRecipe* rule = clayFormRecipe(form);
    if (rule == nullptr) continue;
    const uint32_t batch = 2;
    ItemLedger l;
    l.add(rule->unfired, batch + 1);
    PitKilnState kiln;
    check(loadPitKiln(kiln, form, batch, l) == PitKilnError::None, "pit kiln loads formed clay");
    check(kiln.phase == PitKilnPhase::Loaded && kiln.loaded() && !kiln.firing() && !kiln.done() &&
              kiln.form == form && kiln.count == batch && kiln.duration == rule->fireSeconds && kiln.elapsed == 0.0,
          "a loaded pit kiln keeps the form, count and firing duration");
    check(l.count(rule->unfired) == 1 && l.count(rule->fired) == 0,
          "loading the kiln takes the unfired items from the ledger");
    check(loadPitKiln(kiln, form, 1, l) == PitKilnError::AlreadyLoaded && l.count(rule->unfired) == 1,
          "a loaded pit kiln rejects a second load");
    check(collectPitKiln(kiln, l) == PitKilnError::NotReady && l.count(rule->fired) == 0,
          "an unlit pit kiln has nothing to collect");
    check(lightPitKiln(kiln, l) == PitKilnError::MissingFuel && kiln.phase == PitKilnPhase::Loaded,
          "lighting a kiln without wood fails");
    advancePitKiln(kiln, rule->fireSeconds);
    check(kiln.phase == PitKilnPhase::Loaded && kiln.elapsed == 0.0, "an unlit pit kiln does not fire");

    const uint32_t needWood = batch * PitKilnWoodPerItem;
    if (needWood > 1) {
      l.add(Material::Wood, needWood - 1);
      check(lightPitKiln(kiln, l) == PitKilnError::MissingFuel && l.count(Material::Wood) == needWood - 1 &&
                kiln.phase == PitKilnPhase::Loaded,
            "lighting with too little wood fails and keeps the wood");
    }
    l.add(Material::Wood, needWood - l.count(Material::Wood));
    check(lightPitKiln(kiln, l) == PitKilnError::None, "lighting a loaded kiln with wood succeeds");
    check(kiln.phase == PitKilnPhase::Firing && kiln.firing() && l.count(Material::Wood) == 0,
          "a lit kiln fires and consumes its fuel wood");
    check(lightPitKiln(kiln, l) == PitKilnError::AlreadyLit, "a firing kiln cannot be lit twice");

    advancePitKiln(kiln, 0.0);
    advancePitKiln(kiln, -1.0);
    advancePitKiln(kiln, std::nan(""));
    check(kiln.phase == PitKilnPhase::Firing && kiln.elapsed == 0.0,
          "zero, negative and NaN steps do not advance the kiln");
    advancePitKiln(kiln, rule->fireSeconds * 0.5);
    check(kiln.phase == PitKilnPhase::Firing && near(kiln.elapsed, rule->fireSeconds * 0.5, 1e-12),
          "the pit kiln advances by partial time");
    check(collectPitKiln(kiln, l) == PitKilnError::NotReady && l.count(rule->fired) == 0 &&
              kiln.phase == PitKilnPhase::Firing,
          "a firing kiln has nothing to collect yet");
    advancePitKiln(kiln, rule->fireSeconds);
    check(kiln.phase == PitKilnPhase::Done && kiln.done() && kiln.loaded() && !kiln.firing() &&
              kiln.elapsed == rule->fireSeconds,
          "the pit kiln finishes at the recipe duration and clamps elapsed time");
    advancePitKiln(kiln, 5.0);
    check(kiln.phase == PitKilnPhase::Done && kiln.elapsed == rule->fireSeconds,
          "extra time does not overfire a done kiln");
    check(collectPitKiln(kiln, l) == PitKilnError::None, "a done pit kiln gives up its fired items");
    check(l.count(rule->fired) == batch && l.count(rule->unfired) == 1,
          "collecting the kiln adds the fired batch");
    check(kiln.phase == PitKilnPhase::Empty && !kiln.loaded() && kiln.count == 0 && kiln.elapsed == 0.0 &&
              kiln.duration == 0.0,
          "collecting resets the pit kiln");
    check(collectPitKiln(kiln, l) == PitKilnError::EmptyKiln, "an emptied kiln cannot be collected twice");
  }

  // Crucible / bloomery smelting and their recipe table.
  bool smeltRulesOk = SmeltRecipeCount == 3;
  std::vector<std::string> smeltIds;
  for (const SmeltRecipe& r : SmeltRules) {
    const bool oreOk = r.ore == Material::CopperOre || r.ore == Material::TinOre || r.ore == Material::IronOre;
    const bool outputOk = r.output == CraftItem::CopperBar || r.output == CraftItem::TinBar ||
                          r.output == CraftItem::IronBar;
    const bool vesselOk = (r.method == SmeltMethod::Crucible && r.vessel == CraftItem::FiredCrucible) ||
                          (r.method == SmeltMethod::Bloomery && r.vessel == CraftItem::None);
    if (!oreOk || !outputOk || !vesselOk || r.oreCount == 0 || r.fuelWood == 0 || r.outputCount == 0 ||
        !(r.seconds > 0.0) || !(r.temperatureC > 0.0) || r.id == nullptr || r.id[0] == '\0' || r.what == nullptr ||
        r.what[0] == '\0' || std::strcmp(smeltMethodName(r.method), "none") == 0 ||
        smeltRecipe(r.method, r.ore) != &r || std::find(smeltIds.begin(), smeltIds.end(), r.id) != smeltIds.end()) {
      smeltRulesOk = false;
    }
    smeltIds.emplace_back(r.id != nullptr ? r.id : "");
  }
  check(smeltRulesOk, "crucible and bloomery smelt recipes are complete and unique");
  check(smeltRecipe(SmeltMethod::Crucible, Material::IronOre) == nullptr &&
            smeltRecipe(SmeltMethod::Bloomery, Material::CopperOre) == nullptr &&
            smeltRecipe(SmeltMethod::Crucible, Material::Sand) == nullptr,
        "unsupported method/ore combinations have no smelt recipe");
  check(std::strcmp(smeltMethodName(static_cast<SmeltMethod>(SmeltMethodCount)), "none") == 0,
        "unknown smelt methods have no name");

  for (const SmeltRecipe& rule : SmeltRules) {
    ItemLedger noOre;
    noOre.add(rule.ore, rule.oreCount - 1);
    noOre.add(Material::Wood, rule.fuelWood + 1);
    if (rule.vessel != CraftItem::None) noOre.add(rule.vessel, 1);
    SmeltState badState;
    check(startSmelting(rule.method, rule.ore, noOre, badState) == SmeltError::MissingOre && !badState.active &&
              noOre.count(rule.ore) == rule.oreCount - 1 && noOre.count(Material::Wood) == rule.fuelWood + 1,
          "smelting without enough ore fails and changes nothing");

    ItemLedger noFuel;
    noFuel.add(rule.ore, rule.oreCount);
    noFuel.add(Material::Wood, rule.fuelWood - 1);
    if (rule.vessel != CraftItem::None) noFuel.add(rule.vessel, 1);
    check(startSmelting(rule.method, rule.ore, noFuel, badState) == SmeltError::MissingFuel && !badState.active &&
              noFuel.count(rule.ore) == rule.oreCount && noFuel.count(Material::Wood) == rule.fuelWood - 1,
          "smelting without enough fuel fails and changes nothing");

    ItemLedger l;
    l.add(rule.ore, rule.oreCount + 1);
    l.add(Material::Wood, rule.fuelWood + 2);
    SmeltState state;
    if (rule.vessel != CraftItem::None) {
      check(startSmelting(rule.method, rule.ore, l, state) == SmeltError::MissingVessel && !state.active &&
                l.count(rule.ore) == rule.oreCount + 1 && l.count(Material::Wood) == rule.fuelWood + 2,
            "crucible smelting without a fired crucible fails and consumes nothing");
      l.add(rule.vessel, 1);
    }
    check(startSmelting(rule.method, rule.ore, l, state) == SmeltError::None && state.active && !state.done() &&
              state.elapsed == 0.0 && state.recipe.output == rule.output && state.recipe.seconds == rule.seconds,
          "smelting starts with its recipe state");
    check(l.count(rule.ore) == 1 && l.count(Material::Wood) == 2 &&
              (rule.vessel == CraftItem::None || l.count(rule.vessel) == 1),
          "starting a smelt consumes ore and fuel and keeps the vessel");
    check(startSmelting(rule.method, rule.ore, l, state) == SmeltError::AlreadyActive &&
              l.count(rule.ore) == 1 && l.count(Material::Wood) == 2,
          "a second smelt cannot start while one is active");
    check(finishSmelting(state, l) == SmeltError::NotReady && state.active && l.count(rule.output) == 0,
          "an unheated smelt cannot finish");
    advanceSmelting(state, 0.0);
    advanceSmelting(state, -1.0);
    advanceSmelting(state, std::nan(""));
    check(state.active && state.elapsed == 0.0, "invalid smelt steps do not advance the smelt");
    advanceSmelting(state, rule.seconds * 0.5);
    check(state.active && near(state.elapsed, rule.seconds * 0.5, 1e-12) && !state.done(),
          "the smelt advances by partial time");
    check(finishSmelting(state, l) == SmeltError::NotReady && state.active && l.count(rule.output) == 0,
          "a half-heated smelt cannot finish");
    advanceSmelting(state, rule.seconds);
    check(state.active && state.done() && state.elapsed == rule.seconds,
          "smelting finishes at the recipe duration and clamps elapsed time");
    check(finishSmelting(state, l) == SmeltError::None && !state.active && state.elapsed == 0.0 &&
              l.count(rule.output) == rule.outputCount &&
              (rule.vessel == CraftItem::None || l.count(rule.vessel) == 1),
          "finishing a smelt adds its bar and keeps the fired crucible");
    check(finishSmelting(state, l) == SmeltError::NotActive && l.count(rule.output) == rule.outputCount,
          "finishing the same smelt twice fails without adding more bars");
  }

  for (const SmeltRecipe& rule : SmeltRules) {
    ItemLedger l;
    l.add(rule.ore, rule.oreCount);
    l.add(Material::Wood, rule.fuelWood);
    if (rule.vessel != CraftItem::None) l.add(rule.vessel, 1);
    check(smeltOre(rule.method, rule.ore, l) == SmeltError::None && l.count(rule.ore) == 0 &&
              l.count(Material::Wood) == 0 && l.count(rule.output) == rule.outputCount &&
              (rule.vessel == CraftItem::None || l.count(rule.vessel) == 1),
          "one-call smelting consumes exact ore and fuel, makes the bar and keeps the vessel");
  }

  {
    ItemLedger l;
    l.add(Material::IronOre, 3);
    l.add(Material::Wood, 3);
    l.add(CraftItem::FiredCrucible, 1);
    check(smeltOre(SmeltMethod::Crucible, Material::IronOre, l) == SmeltError::UnknownRecipe &&
              l.count(Material::IronOre) == 3 && l.count(Material::Wood) == 3 &&
              l.count(CraftItem::FiredCrucible) == 1 && l.count(CraftItem::IronBar) == 0,
          "smelting an unsupported ore fails and changes nothing");

    ItemLedger poor;
    poor.add(Material::CopperOre, 2);
    poor.add(Material::Wood, 1);
    check(smeltOre(SmeltMethod::Crucible, Material::CopperOre, poor) == SmeltError::MissingVessel &&
              poor.count(Material::CopperOre) == 2 && poor.count(Material::Wood) == 1 &&
              poor.count(CraftItem::CopperBar) == 0,
          "one-call crucible smelting without the vessel fails and consumes nothing");
  }
}

void testBulkStore() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const ChartFrame chart = world.chartOf(makeAnchor(0.9, 0.35, -0.25, 0));
  EditStore store;

  BulkEdit sand;
  sand.anchor = world.anchorAt(chart, 12.5, -3.25, 2.0);
  sand.material = Material::Sand;
  sand.amount = 0.05;
  sand.kind = EditKind::Deposited;
  check(store.addBulk(world, sand), "add a sand bulk edit");
  check(sand.id != 0 && sand.revision != 0, "bulk edit gets id and revision");
  check(sand.body == 0, "bulk edit takes the adapter body");
  check(store.bulkCount() == 1, "one bulk record is stored");

  const BulkEdit* found = store.findBulkNear(world, sand.anchor);
  check(found != nullptr && found->id == sand.id, "find bulk record by its anchor");
  check(found != nullptr && found->material == Material::Sand && found->amount == 0.05, "bulk fields are stored");
  check(found != nullptr && found->anchor.height == 2.0 && found->anchor.nx == sand.anchor.nx &&
            found->anchor.ny == sand.anchor.ny && found->anchor.nz == sand.anchor.nz,
        "record keeps full double coordinates");

  BulkEdit duplicate;
  duplicate.anchor = world.anchorAt(chart, 12.5 + 0.01, -3.25, 2.0);
  duplicate.material = Material::Dirt;
  duplicate.amount = 0.01;
  check(!store.addBulk(world, duplicate), "duplicate within 2 cm is rejected");
  check(store.bulkCount() == 1, "rejected duplicate is not stored");

  // Two edits 0.10 m apart both stay. The 0.25 m hash step does not snap or merge records.
  BulkEdit other;
  other.anchor = world.anchorAt(chart, 12.5 + 0.10, -3.25, 2.0);
  other.material = Material::Gravel;
  other.amount = 0.03;
  check(store.addBulk(world, other), "edit 0.10 m away is accepted");
  check(store.bulkCount() == 2, "two close bulk records are stored");
  check(other.anchor.nx != sand.anchor.nx || other.anchor.ny != sand.anchor.ny ||
            other.anchor.nz != sand.anchor.nz,
        "close records keep different full double anchors");
  const BulkEdit* nearOther = store.findBulkNear(world, other.anchor, 0.01);
  check(nearOther != nullptr && nearOther->id == other.id, "find returns the record near the anchor");
  check(nearOther != nullptr && nearOther->anchor.nx == other.anchor.nx &&
            nearOther->anchor.ny == other.anchor.ny && nearOther->anchor.nz == other.anchor.nz &&
            nearOther->anchor.height == other.anchor.height,
        "stored record keeps full double anchor values");
  check(store.findBulkNear(world, world.anchorAt(chart, 12.5 + 0.055, -3.25, 2.0), 0.01) == nullptr,
        "no record is found in the gap between two edits");

  BulkEdit water;
  water.anchor = world.anchorAt(chart, 40.0, 10.0, 3.123456789012345);
  water.material = Material::Water;
  water.amount = 1.25;
  check(store.addBulk(world, water), "add a water edit");
  const BulkEdit* foundWater = store.findBulkNear(world, water.anchor, 0.001);
  check(foundWater != nullptr && foundWater->anchor.height == 3.123456789012345 &&
            foundWater->material == Material::Water && foundWater->amount == 1.25,
        "water record keeps exact double height and volume");

  BulkEdit stone;
  stone.anchor = world.anchorAt(chart, -30.0, 22.0, 1.5);
  stone.material = Material::StoneShard;
  stone.amount = 0.2;
  check(store.addBulk(world, stone), "stone shards use the bulk store");

  BulkEdit wood;
  wood.anchor = world.anchorAt(chart, -50.0, 22.0, 1.5);
  wood.material = Material::Wood;
  wood.amount = 1.0;
  check(!store.addBulk(world, wood), "wood is rejected by the bulk store");

  BulkEdit badAmount;
  badAmount.anchor = world.anchorAt(chart, -55.0, 22.0, 1.5);
  badAmount.material = Material::Sand;
  badAmount.amount = 0;
  check(!store.addBulk(world, badAmount), "zero amount is rejected");

  BulkEdit badAnchor;
  badAnchor.anchor = PlanetAnchor{ 0, 0, 0, 1 };
  badAnchor.material = Material::Sand;
  badAnchor.amount = 0.1;
  check(!store.addBulk(world, badAnchor), "zero anchor is rejected");
  check(store.bulkCount() == 4, "invalid edits are not stored");

  check(store.removeBulk(water.id), "remove a bulk record");
  check(store.findBulkNear(world, water.anchor, 0.001) == nullptr, "removed record is gone");
  check(!store.removeBulk(water.id), "removing the same record twice returns false");
  check(store.bulkCount() == 3, "bulk count drops after remove");

  BulkEdit again;
  again.anchor = water.anchor;
  again.material = Material::Dirt;
  again.amount = 0.01;
  check(store.addBulk(world, again), "the same place can be edited again after remove");
  check(again.id != water.id, "a new record gets a new id");
  check(store.bulkCount() == 4, "bulk count after re-adding");
}

void testLogStore() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const ChartFrame chart = world.chartOf(makeAnchor(0.9, 0.35, -0.25, 0));
  EditStore store;

  const PlanetAnchor a = world.anchorAt(chart, 10.0, 5.0, 3.3);
  const PlanetAnchor b = world.anchorAt(chart, 14.0, 5.0, 3.3);
  LogRecord log;
  log.a = a;
  log.b = b;
  log.length = 4.0;
  log.radius = 0.15;
  log.state = LogState::Static;
  check(store.addLog(world, log), "add a static log");
  check(log.id != 0 && log.revision != 0 && log.body == 0, "log gets id, revision and body");
  check(store.logCount() == 1, "one log record is stored");

  const PlanetAnchor mid = world.anchorAt(chart, 12.0, 5.0, 3.3);
  const LogRecord* found = store.findLogNear(world, mid);
  check(found != nullptr && found->id == log.id, "find log near its middle");
  check(found != nullptr && found->state == LogState::Static, "static log keeps its state");
  check(found != nullptr && found->a.height == 3.3 && found->b.height == 3.3 && found->a.nx == log.a.nx &&
            found->b.nx == log.b.nx,
        "log keeps full double endpoints");
  check(found != nullptr && found->length == 4.0 && found->radius == 0.15, "log keeps its length and radius");

  const double along = store.distanceToLog(world, log, mid);
  check(along >= 0.0 && along < 0.01, "point at log middle lies on the log");

  const PlanetAnchor beside = world.anchorAt(chart, 12.0, 6.0, 3.3);
  const double side = store.distanceToLog(world, log, beside);
  check(near(side, 1.0, 0.01), "point 1 m to the side is 1 m from the log");

  LogRecord dup = log;
  dup.id = 0;
  check(!store.addLog(world, dup), "duplicate log with the same middle is rejected");
  check(store.logCount() == 1, "rejected duplicate log is not stored");

  LogRecord loose;
  loose.a = world.anchorAt(chart, 20.0, 5.0, 3.4);
  loose.b = world.anchorAt(chart, 22.5, 5.0, 3.4);
  loose.length = 2.5;
  loose.radius = 0.12;
  loose.state = LogState::Loose;
  check(store.addLog(world, loose), "add a loose log");
  check(loose.id != 0 && loose.id != log.id, "loose log gets a new id");
  check(store.logCount() == 2, "two log records are stored");
  const LogRecord* foundLoose = store.findLogNear(world, world.anchorAt(chart, 21.25, 5.0, 3.4));
  check(foundLoose != nullptr && foundLoose->state == LogState::Loose, "loose log is found and keeps its state");

  LogRecord bad;
  bad.a = a;
  bad.b = a;
  bad.length = 1.0;
  bad.radius = 0.1;
  check(!store.addLog(world, bad), "log with equal endpoints is rejected");
  bad.a = a;
  bad.b = b;
  bad.length = 0;
  bad.radius = 0.1;
  check(!store.addLog(world, bad), "log with zero length is rejected");
  bad.length = 4.0;
  bad.radius = 0;
  check(!store.addLog(world, bad), "log with zero radius is rejected");

  check(store.removeLog(log.id), "remove a log record");
  check(store.findLogNear(world, mid) == nullptr, "removed log is gone");
  check(store.logCount() == 1, "log count drops after remove");
  check(!store.removeLog(log.id), "removing the same log twice returns false");
}

void testTreeCutSegments() {
  using namespace sandbox;
  const double pi = std::acos(-1.0);
  AnalyticAdapter world(0);
  PlanetAnchor base = makeAnchor(0.9, 0.35, -0.25, 0.0);
  base.height = world.groundHeight(base);
  Tree tree;
  tree.base = base;
  tree.height = 7.0;
  tree.baseRadius = 0.35;
  tree.topRadius = 0.10;

  check(near(treeTrunkRadius(tree, 0.0), tree.baseRadius, 1e-12) &&
            near(treeTrunkRadius(tree, tree.height * 0.5), (tree.baseRadius + tree.topRadius) * 0.5, 1e-12) &&
            near(treeTrunkRadius(tree, tree.height), tree.topRadius, 1e-12),
        "trunk radius tapers linearly from base to top");
  check(near(treeTrunkRadius(tree, -1.0), tree.baseRadius, 1e-12) &&
            near(treeTrunkRadius(tree, tree.height + 1.0), tree.topRadius, 1e-12),
        "trunk radius clamps outside the trunk");
  const double expectedTrunk =
      pi * tree.height * (tree.baseRadius * tree.baseRadius + tree.baseRadius * tree.topRadius +
                          tree.topRadius * tree.topRadius) / 3.0;
  check(near(treeTrunkVolume(tree), expectedTrunk, 1e-9), "whole trunk volume is the tapered frustum formula");
  check(near(treeTrunkVolume(tree, 0.0, 2.0) + treeTrunkVolume(tree, 2.0, tree.height), treeTrunkVolume(tree), 1e-9),
        "trunk volumes add across a horizontal split");
  check(treeTrunkVolume(tree, 3.0, 3.0) == 0.0 && treeTrunkVolume(tree, 4.0, 2.0) == 0.0,
        "empty or inverted trunk intervals have zero volume");

  EditStore store;
  const double logLen = 2.5;
  const LocalPoint baseLocal = world.toLocal(base);
  TreeCutResult cut = cutTreeToLogs(world, store, tree, 1.0, 0.0, logLen, 0.0);
  check(cut.ok && cut.error == TreeCutError::None, "cutting a tree into logs succeeds");
  check(cut.segments == 3 && cut.logs.size() == 3 && store.logCount() == 3, "a 7 m trunk cut in 2.5 m logs makes 3 segments");
  check(near(cut.trunkVolume, expectedTrunk, 1e-9) && near(cut.stumpVolume, 0.0, 1e-12) &&
            near(cut.cutVolume, expectedTrunk, 1e-9),
        "a ground-level cut fells the whole trunk volume");
  check(near(cut.logVolume, cut.cutVolume, 1e-9), "summed log volume equals the felled trunk volume");
  check(near(cut.stumpTop.height, base.height, 1e-12), "ground-level cut leaves the stump top at the base height");

  double measuredVolume = 0.0;
  bool geometryOk = true, storedOk = true, looseOk = true, uniqueIds = true, orderOk = true;
  double along = 0.0;
  const std::vector<LogRecord> stored = store.logRecords(world);
  if (stored.size() != cut.logs.size()) storedOk = false;
  for (std::size_t i = 0; i < cut.logs.size(); i++) {
    const LogRecord& l = cut.logs[i];
    const double d = world.distanceMeters(l.a, l.b);
    const bool finite = std::isfinite(l.a.nx) && std::isfinite(l.a.ny) && std::isfinite(l.a.nz) &&
                        std::isfinite(l.a.height) && std::isfinite(l.b.nx) && std::isfinite(l.b.ny) &&
                        std::isfinite(l.b.nz) && std::isfinite(l.b.height);
    if (!finite || !(l.radius > 0.0) || !(l.length > 0.0) || !near(d, l.length, 1e-6)) geometryOk = false;
    if (!(l.a.height > base.height) || l.length > logLen + 1e-9) geometryOk = false;
    if (l.state != LogState::Loose) looseOk = false;
    if (l.id == 0 || l.revision == 0) uniqueIds = false;
    if (i > 0 && l.id <= cut.logs[i - 1].id) uniqueIds = false;
    const double pieceLen = i + 1 < cut.logs.size() ? logLen : tree.height - 2.0 * logLen;
    if (!near(l.length, pieceLen, 1e-4)) geometryOk = false;
    const PlanetAnchor m = midAnchorOf(l.a, l.b);
    const LogRecord* found = store.findLogNear(world, m);
    if (found == nullptr || found->id != l.id || found->length != l.length || found->radius != l.radius ||
        found->a.nx != l.a.nx || found->b.nz != l.b.nz || found->state != LogState::Loose) {
      storedOk = false;
    }
    if (i < stored.size()) {
      const LogRecord& s = stored[i];
      if (s.id != l.id || s.radius != l.radius || s.length != l.length || s.a.nx != l.a.nx ||
          s.a.height != l.a.height || s.b.nx != l.b.nx || s.state != LogState::Loose) {
        storedOk = false;
      }
    }
    const LocalPoint la = world.toLocal(l.a);
    const LocalPoint lb = world.toLocal(l.b);
    if (!near(la.x, baseLocal.x + along, 1e-3) || !near(la.z, baseLocal.z, 1e-3) ||
        !near(lb.x, baseLocal.x + along + pieceLen, 1e-3) || !near(lb.z, baseLocal.z, 1e-3)) {
      orderOk = false;
    }
    along += pieceLen;
    measuredVolume += logSegmentVolume(l);
  }
  check(geometryOk, "every log has finite double endpoints, its measured length, a positive radius and its cut span");
  check(storedOk, "all cut logs are stored with matching geometry and Loose state");
  check(looseOk, "tree-cut logs default to Loose so falling logs can use a body slot");
  check(uniqueIds, "each cut log gets a distinct nonzero id and revision");
  check(orderOk, "log segments run in order from the stump along the fall direction");
  check(near(measuredVolume, cut.cutVolume, 1e-9), "pi * radius^2 * length over all segments conserves trunk volume");

  // Cutting above ground keeps the stump and only fells the upper trunk.
  EditStore partialStore;
  TreeCutResult partial = cutTreeToLogs(world, partialStore, tree, 0.6, -0.8, 1.0, 1.5);
  check(partial.ok && partial.error == TreeCutError::None, "cutting above the base succeeds");
  check(partial.segments == 6 && partialStore.logCount() == 6, "5.5 m of trunk cut in 1 m logs makes 6 segments");
  check(near(partial.stumpVolume, treeTrunkVolume(tree, 0.0, 1.5), 1e-9) &&
            near(partial.cutVolume, treeTrunkVolume(tree, 1.5, tree.height), 1e-9) &&
            near(partial.stumpVolume + partial.cutVolume, partial.trunkVolume, 1e-9),
        "stump and felled volumes partition the whole trunk");
  check(near(partial.logVolume, partial.cutVolume, 1e-9) && near(partial.stumpTop.height, base.height + 1.5, 1e-12),
        "an elevated cut conserves felled volume and records the stump cut plane");
  bool partialVolumes = true;
  for (const LogRecord& l : partial.logs) {
    if (!near(logSegmentVolume(l), pi * l.radius * l.radius * l.length, 1e-12)) partialVolumes = false;
    if (!near(l.length, partial.logs.back().id == l.id ? 0.5 : 1.0, 1e-4)) partialVolumes = false;
  }
  check(partial.logs.size() == 6 && near(partial.logs.back().length, 0.5, 1e-4),
        "the final short log keeps its exact remainder length");
  check(partialVolumes && near(logSegmentVolume(partial.logs.front()), pi * partial.logs.front().radius *
                                                                             partial.logs.front().radius *
                                                                             partial.logs.front().length,
                               1e-12),
        "logSegmentVolume matches pi * r^2 * length for every segment");

  // A caller can place settled logs directly as Static and move a stored log between states.
  EditStore staticStore;
  TreeCutResult settled = cutTreeToLogs(world, staticStore, tree, 1.0, 0.0, 2.5, 0.0, LogState::Static);
  bool allStatic = settled.ok && settled.segments == 3;
  for (const LogRecord& l : settled.logs) allStatic = allStatic && l.state == LogState::Static;
  check(allStatic, "requesting Static places settled logs directly in the static state");
  const uint64_t firstId = cut.logs[0].id;
  const uint32_t firstRevision = cut.logs[0].revision;
  check(store.setLogState(firstId, LogState::Static), "a Loose log can settle into a Static record");
  const LogRecord* moved = store.findLogNear(world, midAnchorOf(cut.logs[0].a, cut.logs[0].b));
  check(moved != nullptr && moved->id == firstId && moved->state == LogState::Static &&
            moved->revision > firstRevision,
        "settling a log changes its state and revision in place");
  check(!store.setLogState(firstId, static_cast<LogState>(7)) && moved != nullptr &&
            moved->state == LogState::Static,
        "an invalid log state is rejected without changing the record");
  check(!store.setLogState(0xffffffffull, LogState::Static), "setting the state of an unknown log fails");

  EditStore badStateStore;
  const TreeCutResult badStateCut =
      cutTreeToLogs(world, badStateStore, tree, 1.0, 0.0, 2.5, 0.0, static_cast<LogState>(7));
  check(!badStateCut.ok && badStateCut.error == TreeCutError::StoreRejected && badStateStore.logCount() == 0 &&
            badStateStore.logRecords(world).empty(),
        "cutting with an invalid log state is rejected without storing records");

  // Invalid inputs fail before touching the store.
  const std::size_t beforeInvalid = store.logCount();
  const TreeCutResult badHeight = cutTreeToLogs(world, store, Tree{ base, 0.0, 0.3, 0.1 }, 1.0, 0.0);
  const TreeCutResult badRadius = cutTreeToLogs(world, store, Tree{ base, 5.0, 0.2, 0.3 }, 1.0, 0.0);
  Tree nanTree = tree;
  nanTree.base.nx = std::nan("");
  check(badHeight.error == TreeCutError::InvalidTree && badRadius.error == TreeCutError::InvalidTree &&
            cutTreeToLogs(world, store, nanTree, 1.0, 0.0).error == TreeCutError::InvalidTree &&
            !badHeight.ok && !badRadius.ok,
        "invalid tree dimensions or anchors are rejected");
  check(cutTreeToLogs(world, store, tree, 0.0, 0.0).error == TreeCutError::InvalidDirection &&
            cutTreeToLogs(world, store, tree, std::nan(""), 0.0).error == TreeCutError::InvalidDirection,
        "zero or non-finite fall directions are rejected");
  check(cutTreeToLogs(world, store, tree, 1.0, 0.0, 0.0).error == TreeCutError::InvalidLogLength &&
            cutTreeToLogs(world, store, tree, 1.0, 0.0, -1.0).error == TreeCutError::InvalidLogLength &&
            cutTreeToLogs(world, store, tree, 1.0, 0.0, std::nan("")).error == TreeCutError::InvalidLogLength,
        "zero, negative or non-finite log lengths are rejected");
  check(cutTreeToLogs(world, store, tree, 1.0, 0.0, 2.5, -0.1).error == TreeCutError::CutHeightOutOfRange &&
            cutTreeToLogs(world, store, tree, 1.0, 0.0, 2.5, tree.height).error ==
                TreeCutError::CutHeightOutOfRange &&
            cutTreeToLogs(world, store, tree, 1.0, 0.0, 2.5, tree.height + 1.0).error ==
                TreeCutError::CutHeightOutOfRange,
        "a negative or too-high cut height is rejected");
  check(cutTreeToLogs(world, store, tree, 1.0, 0.0, 0.01, 0.0).error == TreeCutError::TooManySegments,
        "a cut producing more than the segment limit is rejected");
  check(store.logCount() == beforeInvalid, "invalid tree cuts add no records");

  // A late duplicate rollback removes earlier segments from the same attempt.
  EditStore referenceStore;
  const TreeCutResult reference = cutTreeToLogs(world, referenceStore, tree, 1.0, 0.0, 2.5, 0.0);
  check(reference.ok && reference.segments == 3, "reference tree cut builds segments for the rollback check");
  EditStore blockedStore;
  LogRecord blocker = reference.logs[1];
  blocker.id = 0;
  blocker.revision = 0;
  check(blockedStore.addLog(world, blocker), "a blocker log occupies the middle segment position");
  const TreeCutResult blocked = cutTreeToLogs(world, blockedStore, tree, 1.0, 0.0, 2.5, 0.0);
  check(!blocked.ok && blocked.error == TreeCutError::StoreRejected && blocked.logs.empty() &&
            blocked.segments == 0 && blocked.logVolume == 0.0,
        "a duplicate segment rejects the whole tree cut");
  check(blockedStore.logCount() == 1 && blockedStore.logRecords(world).size() == 1 &&
            blockedStore.logRecords(world)[0].id == blocker.id,
        "a rejected tree cut rolls back every segment added during the attempt");

  // Static tree logs persist through LOGS; loose ones are not saved.
  const std::string path = "sandbox_tree_logs_test.bin";
  std::string err;
  check(saveSandboxFile(path, world, staticStore, &err), "static tree logs save to the sandbox file");
  EditStore loaded;
  SandboxSaveStats stats;
  check(loadSandboxFile(path, world, loaded, &stats, &err), "static tree logs load from the sandbox file");
  const std::vector<LogRecord> loadedLogs = loaded.logRecords(world);
  bool roundTripOk = stats.logs == static_cast<uint32_t>(settled.segments) &&
                     loadedLogs.size() == settled.logs.size();
  double loadedVolume = 0.0;
  for (std::size_t i = 0; i < loadedLogs.size() && i < settled.logs.size(); i++) {
    const LogRecord& a = loadedLogs[i];
    const LogRecord& b = settled.logs[i];
    if (a.state != LogState::Static || a.length != b.length || a.radius != b.radius || a.a.nx != b.a.nx ||
        a.a.ny != b.a.ny || a.a.nz != b.a.nz || a.a.height != b.a.height || a.b.nx != b.b.nx ||
        a.b.ny != b.b.ny || a.b.nz != b.b.nz || a.b.height != b.b.height) {
      roundTripOk = false;
    }
    loadedVolume += logSegmentVolume(a);
  }
  check(roundTripOk, "loaded static logs keep their double endpoints, length, radius and Static state");
  check(near(loadedVolume, settled.logVolume, 1e-9), "loaded tree logs still conserve the felled trunk volume");

  check(staticStore.setLogState(settled.logs[1].id, LogState::Loose), "one tree log can be marked loose again");
  check(saveSandboxFile(path, world, staticStore, &err), "a store with a loose tree log saves");
  EditStore loadedStaticOnly;
  SandboxSaveStats looseStats;
  check(loadSandboxFile(path, world, loadedStaticOnly, &looseStats, &err), "the file with a loose log loads");
  check(looseStats.logs == 2 && loadedStaticOnly.logCount() == 2,
        "LOGS saves only the Static tree logs and skips loose ones");
  std::remove(path.c_str());

  // The same cut works on the moon radius with an arbitrary fall direction.
  AnalyticAdapter moon(1);
  PlanetAnchor moonBase = makeAnchor(-0.4, 0.8, 0.3, 0.0);
  moonBase.height = moon.groundHeight(moonBase);
  EditStore moonStore;
  const Tree moonTree{ moonBase, 5.0, 0.25, 0.05 };
  const TreeCutResult moonCut = cutTreeToLogs(moon, moonStore, moonTree, 0.3, -0.4, 2.0, 0.0);
  bool moonOk = moonCut.ok && moonCut.segments == 3 && moonStore.logCount() == 3 &&
                near(moonCut.logVolume, moonCut.cutVolume, 1e-9);
  for (const LogRecord& l : moonCut.logs) {
    const LogRecord* found = moonStore.findLogNear(moon, midAnchorOf(l.a, l.b));
    if (l.body != 1 || found == nullptr || found->id != l.id || !near(moon.distanceMeters(l.a, l.b), l.length, 1e-6)) {
      moonOk = false;
    }
  }
  check(moonOk, "tree cutting uses the adapter radius and body on the moon");
}

void testStrataDeterminism() {
  using namespace sandbox;
  RadiusWorld world(600000.0, 0);
  const D3 dirs[] = { dir3(0.9, 0.35, -0.25), dir3(-0.4, 0.8, 0.3), dir3(0.1, -0.7, 0.6) };
  bool deterministic = true, ordered = true;
  bool seen[4] = {};
  for (const D3& dir : dirs) {
    int prev = 0;
    for (double depth = 0; depth <= 600.0; depth += 2.0) {
      const RockType r = strataAt(world, dir, depth);
      deterministic = deterministic && r == strataAt(world, dir, depth);
      const int rank = static_cast<int>(r);
      if (rank < prev) ordered = false;
      prev = rank;
      seen[rank] = true;
    }
  }
  check(deterministic, "strata are deterministic at the same direction and depth");
  check(ordered, "strata stay in depth order and never cross");
  check(seen[0] && seen[1] && seen[2] && seen[3], "all four rock layers appear with depth");
}

void testOreHostRules() {
  using namespace sandbox;
  RadiusWorld world(600000.0, 0);
  const OreType ores[3] = { OreType::Copper, OreType::Tin, OreType::Iron };
  for (OreType ore : ores) {
    OreDisc disc;
    const bool found = findDisc(world, ore, disc);
    check(found, "an ore disc of each type is generated");
    if (!found) continue;
    const RockType host = strataAt(world, disc.center, disc.depth);
    check(hostSupports(host, disc.ore), "every generated disc sits in a compatible host rock");
    const GeologySample sample = sampleAt(world, disc.center, disc.depth);
    check(sample.ore == disc.ore, "a sample at the disc center returns its ore");
    check(sample.rock == host, "a sample at the disc center returns the host rock");
    check(sample.richness > 0.0 && sample.richness <= 1.0, "a sample at the disc center has positive richness");
    check(sampleAt(world, disc.center, disc.depth).ore == sample.ore, "sampleAt is deterministic");
  }

  bool hostOk = true;
  bool richnessOk = true;
  const D3 dirs[] = { dir3(0.9, 0.35, -0.25), dir3(-0.6, 0.2, 0.75), dir3(0.3, -0.8, -0.4) };
  for (const D3& dir : dirs) {
    for (double depth = 0; depth <= 520.0; depth += 3.0) {
      const GeologySample s = sampleAt(world, dir, depth);
      if (s.ore != OreType::None) {
        if (!hostSupports(s.rock, s.ore)) hostOk = false;
      }
      if (s.richness < 0.0 || s.richness > 1.0) richnessOk = false;
    }
  }
  check(hostOk, "no sample at any depth puts ore in an incompatible host rock");
  check(richnessOk, "sample richness stays within 0..1");
}

void testRadiusInvariance() {
  using namespace sandbox;
  RadiusWorld small(120000.0, 0), large(600000.0, 0), moon(31700.0, 1);
  const D3 dirs[] = { dir3(0.9, 0.35, -0.25), dir3(-0.4, 0.8, 0.3), dir3(0.1, -0.7, 0.6) };

  bool sameStrata = true;
  for (const D3& dir : dirs) {
    for (double depth = 0; depth <= 520.0; depth += 7.0) {
      const RockType rs = strataAt(small, dir, depth), rl = strataAt(large, dir, depth),
                      rm = strataAt(moon, dir, depth);
      if (rs != rl || rs != rm) sameStrata = false;
    }
  }
  check(sameStrata, "strata match at 120000 m, 600000 m and moon 31700 m");

  OreDisc disc;
  check(findDisc(large, OreType::Copper, disc), "a test disc is found at 600000 m");
  OreDisc ds;
  const bool hasSmall = discAtDirection(small, disc.center, ds);
  check(hasSmall && ds.ore == disc.ore && ds.depth == disc.depth && ds.radius == disc.radius &&
            ds.thickness == disc.thickness,
        "the same direction cell gives the same disc at 120000 m");

  // On the disc center direction the lateral offset is zero, so depth samples do not depend on the radius.
  bool sameSamples = true;
  for (double depth = 0; depth <= 520.0; depth += 7.0) {
    const GeologySample ss = sampleAt(small, disc.center, depth), sl = sampleAt(large, disc.center, depth);
    if (ss.rock != sl.rock || ss.ore != sl.ore || ss.richness != sl.richness) sameSamples = false;
    const RockType rs = strataAt(small, disc.center, depth), rl = strataAt(large, disc.center, depth);
    if (rs != rl) sameSamples = false;
  }
  check(sameSamples, "sampleAt matches at 120000 m and 600000 m");

  const GeologySample cs = sampleAt(small, disc.center, disc.depth);
  const GeologySample cl = sampleAt(large, disc.center, disc.depth);
  check(cs.ore == disc.ore && cl.ore == disc.ore && cs.richness == cl.richness,
        "sampleAt at the disc center matches at both planet radii");

  OreDisc dm;
  check(findDisc(moon, OreType::Copper, dm), "a test disc is found on the moon");
  const GeologySample cm = sampleAt(moon, dm.center, dm.depth);
  check(cm.ore == dm.ore && cm.richness > 0.0, "sampleAt works on the moon radius");

  const DensityResult dsm = densitySearch(small, disc.center);
  const DensityResult dlg = densitySearch(large, disc.center);
  check(near(dsm.copper, dlg.copper, 1e-12) && near(dsm.tin, dlg.tin, 1e-12) && near(dsm.iron, dlg.iron, 1e-12),
        "densitySearch matches at 120000 m and 600000 m");
  check(dsm.copper > 0.0 && dsm.copper <= 1.0, "density is positive at a copper disc center");
  const DensityResult dmu = densitySearch(moon, dm.center);
  check(dmu.copper > 0.0 && dmu.copper <= 1.0 && dmu.tin >= 0.0 && dmu.tin <= 1.0,
        "densitySearch gives a bounded copper probability at a moon disc");

  NodeReadings ns, nl;
  check(nodeSearch(small, disc.center, disc.depth, 10.0, ns), "node search works at 120000 m");
  check(nodeSearch(large, disc.center, disc.depth, 10.0, nl), "node search works at 600000 m");
  check(ns.get(disc.ore) == ReadingTier::Large && ns.get(disc.ore) == nl.get(disc.ore),
        "node search gives the same center reading at both planet radii");
}

void testDensityAndNodeSearch() {
  using namespace sandbox;
  RadiusWorld world(600000.0, 0);
  OreDisc cu;
  check(findDisc(world, OreType::Copper, cu), "a copper disc is found for prospecting");

  const DensityResult d1 = densitySearch(world, cu.center);
  const DensityResult d2 = densitySearch(world, cu.center);
  check(d1.copper == d2.copper && d1.tin == d2.tin && d1.iron == d2.iron, "densitySearch is deterministic");
  check(d1.copper > 0.0 && d1.copper <= 1.0 && d1.tin >= 0.0 && d1.tin <= 1.0 && d1.iron >= 0.0 &&
            d1.iron <= 1.0,
        "density probabilities stay within 0..1 and show copper at a copper disc");

  NodeReadings center;
  check(nodeSearch(world, cu.center, cu.depth, 10.0, center), "node search accepts a 10 m radius");
  check(center.get(cu.ore) == ReadingTier::Large, "node search at the disc center reads Large");
  check(center.get(OreType::Tin) == ReadingTier::None && center.get(OreType::Iron) == ReadingTier::None,
        "node search reports None for other ores at a single-ore disc");

  NodeReadings nearRim;
  check(nodeSearch(world, cu.center, cu.depth + 20.0, 10.0, nearRim), "node search accepts a deeper sample");
  check(static_cast<int>(nearRim.get(cu.ore)) < static_cast<int>(ReadingTier::Large),
        "node search reads lower away from the disc center");

  NodeReadings far;
  check(nodeSearch(world, cu.center, cu.depth + 40.0, 12.0, far), "node search accepts a 12 m radius");
  check(allNone(far), "node search reads None when the disc is beyond the search radius");

  D3 empty;
  check(findEmptyDirection(world, empty), "an empty direction cell is found");
  NodeReadings emptyRead;
  check(nodeSearch(world, empty, 200.0, 10.0, emptyRead), "node search works in an empty cell");
  check(allNone(emptyRead), "node search reads None in a cell with no disc");
  const DensityResult emptyDensity = densitySearch(world, empty);
  check(std::isfinite(emptyDensity.copper) && emptyDensity.copper >= 0.0 && emptyDensity.copper <= 1.0,
        "regional density is still a bounded probability in an empty cell");

  NodeReadings bad;
  check(!nodeSearch(world, cu.center, cu.depth, 5.0, bad), "node search rejects a radius below 6 m");
  check(allNone(bad), "rejected node search leaves the readings unchanged");
  check(!nodeSearch(world, cu.center, cu.depth, 13.0, bad), "node search rejects a radius above 12 m");
  check(!nodeSearch(world, cu.center, cu.depth, std::nan(""), bad), "node search rejects a non-finite radius");
}

void testSandboxHud() {
  using namespace sandbox;
  RadiusWorld world(600000.0, 0);
  OreDisc cu;
  check(findDisc(world, OreType::Copper, cu), "a copper disc is found for the HUD prospect check");
  DensityResult density;
  NodeReadings readings;
  check(prospectAt(world, cu.center, cu.depth, 10.0, density, readings), "a live prospect accepts the 10 m default radius");
  check(density.copper > 0.0 && readings.get(OreType::Copper) != ReadingTier::None,
        "a live prospect fills regional density and node readings");
  const std::string region = densityText(density);
  check(region.find("Cu ") == 0 && region.find('%') != std::string::npos && region.find("Sn ") != std::string::npos &&
            region.find("Fe ") != std::string::npos,
        "the regional HUD text shows copper, tin and iron probabilities");
  check(nodeText(readings) == "Cu large Sn none Fe none", "the node HUD text names each ore reading");
  check(densityText(DensityResult{}) == "Cu 0% Sn 0% Fe 0%", "empty density formats as zero percentages");
  check(nodeText(NodeReadings{}) == "Cu none Sn none Fe none", "empty node readings format as none");
  DensityResult lastDensity;
  lastDensity.tin = 0.25;
  NodeReadings lastReadings;
  lastReadings.tin = ReadingTier::Small;
  check(!prospectAt(world, cu.center, cu.depth, 5.0, lastDensity, lastReadings) && lastDensity.tin == 0.25 &&
            lastReadings.tin == ReadingTier::Small,
        "a live prospect rejects a radius below 6 m and leaves the last readings");
  check(!prospectAt(world, cu.center, cu.depth, 13.0, lastDensity, lastReadings),
        "a live prospect rejects a radius above 12 m");
  check(!prospectAt(world, cu.center, cu.depth, std::nan(""), lastDensity, lastReadings),
        "a live prospect rejects a non-finite radius");

  ItemStack stack;
  check(stack.volume() == 0.0, "an empty stack has zero volume");
  stack.material = Material::Sand;
  stack.count = 5;
  check(near(stack.volume(), 1.25), "a sand stack reports its volume in cubic metres");
  stack.material = Material::CopperOre;
  stack.count = 4;
  check(near(stack.volume(), 0.25), "an ore shard stack reports 0.0625 m3 per item");

  RecipeBook book;
  std::string err;
  check(book.loadFromText("a: 1 sand -> 2 gravel\nb: 1 stone_shard -> 2 gravel\nc: 2 gravel -> 3 sand\n", &err),
        "the HUD recipe book loads for firstCraftable");
  Inventory inv;
  check(book.firstCraftable(inv) == nullptr, "no active recipe shows when nothing can be crafted");
  inv.add(Material::StoneShard, 2);
  const Recipe* active = book.firstCraftable(inv);
  check(active != nullptr && active->id == "b", "the active recipe is the first one the inventory can craft");
  inv.add(Material::Sand, 1);
  active = book.firstCraftable(inv);
  check(active != nullptr && active->id == "a", "the active recipe follows file order when more than one can be crafted");
  check(book.craft("a", inv).ok, "crafting the active recipe works");
  active = book.firstCraftable(inv);
  check(active != nullptr && active->id == "b", "the active recipe updates after a craft");
}

void testExcavationStore() {
  using namespace sandbox;
  RadiusWorld world(600000.0, 0);
  EditStore store;
  const PlanetAnchor at = makeAnchor(0.9, 0.35, -0.25, 0);

  ExcavationRecord shaft;
  shaft.nx = at.nx;
  shaft.ny = at.ny;
  shaft.nz = at.nz;
  shaft.depth = 12.3456789012345;
  shaft.radius = 1.75;
  check(store.addExcavation(world, shaft), "add an excavation node");
  check(shaft.id != 0 && shaft.revision != 0 && shaft.body == 0, "excavation gets id, revision and body");
  check(store.excavationCount() == 1, "one excavation node is stored");

  ExcavationRecord probe = shaft;
  probe.id = 0;
  probe.radius = 0.0;  // ignored by find
  const ExcavationRecord* found = store.findExcavationNear(world, probe);
  check(found != nullptr && found->id == shaft.id, "find the excavation node near its direction and depth");
  check(found != nullptr && found->nx == shaft.nx && found->ny == shaft.ny && found->nz == shaft.nz &&
            found->depth == shaft.depth && found->radius == shaft.radius,
        "excavation keeps its full double direction, depth and radius");

  ExcavationRecord dup = shaft;
  dup.id = 0;
  dup.depth += 0.01;
  check(!store.addExcavation(world, dup), "a duplicate excavation within 2 cm is rejected");
  check(store.excavationCount() == 1, "rejected excavation is not stored");

  ExcavationRecord second = shaft;
  second.id = 0;
  second.depth += 2.0;
  check(store.addExcavation(world, second), "a second shaft at another depth on the same direction is stored");
  check(store.excavationCount() == 2, "two excavation nodes are stored");
  probe.depth = second.depth;
  const ExcavationRecord* foundSecond = store.findExcavationNear(world, probe);
  check(foundSecond != nullptr && foundSecond->id == second.id, "the deeper shaft is found at its own depth");
  probe.depth = shaft.depth + 1.0;
  check(store.findExcavationNear(world, probe) == nullptr, "no shaft is found between the two depths");

  ExcavationRecord bad = shaft;
  bad.id = 0;
  bad.nx = 0;
  bad.ny = 0;
  bad.nz = 0;
  check(!store.addExcavation(world, bad), "an excavation with a zero direction is rejected");
  bad = shaft;
  bad.id = 0;
  bad.radius = 0.0;
  check(!store.addExcavation(world, bad), "an excavation with zero radius is rejected");
  bad = shaft;
  bad.id = 0;
  bad.depth = -1.0;
  check(!store.addExcavation(world, bad), "an excavation with negative depth is rejected");
  check(store.excavationCount() == 2, "invalid excavation records are not stored");

  check(store.removeExcavation(shaft.id), "remove an excavation node");
  check(store.excavationCount() == 1, "excavation count drops after remove");
  probe.depth = shaft.depth;
  check(store.findExcavationNear(world, probe) == nullptr, "removed excavation is gone");
  check(!store.removeExcavation(shaft.id), "removing the same excavation twice returns false");
}

void testGeologyTerrainBridge() {
  using namespace sandbox;
  AnalyticAdapter world(0);

  check(materialForRock(RockType::Sedimentary) == Material::Sand, "sedimentary rock harvests as sand");
  check(materialForRock(RockType::Metamorphic) == Material::StoneShard, "metamorphic rock harvests as stone shards");
  check(materialForRock(RockType::Igneous) == Material::Gravel, "igneous rock harvests as gravel");
  check(materialForRock(RockType::DeepBasalt) == Material::StoneShard, "deep basalt harvests as stone shards");

  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the geology terrain bridge check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  const double depth = surface - p.hit.anchor.height > 0 ? surface - p.hit.anchor.height : 0.0;
  check(groundRockAt(world, p.hit.anchor) == strataAt(world, n, depth),
        "ground rock at a hit matches the strata at its depth below the surface");

  PlanetAnchor deep = p.hit.anchor;
  deep.height = surface - 500.0;
  check(groundRockAt(world, deep) == RockType::DeepBasalt, "ground 500 m below the surface is deep basalt");
  check(groundRockAt(world, deep) == strataAt(world, n, 500.0), "deep ground rock matches strataAt at 500 m");

  EditStore store;
  const double oneDig = 0.25 / (3.14159265358979323846 * DigRadius * DigRadius);
  const Material ground = materialForRock(groundRockAt(world, p.hit.anchor));
  const HarvestResult h = harvestBulk(world, store, p.hit, ground, 0.25);
  check(h.ok && h.fromGround, "harvest of ground rock succeeds");
  check(store.bulkCount() == 1, "harvest keeps one removed bulk record");
  check(store.excavationCount() == 1, "harvest of ground leaves one excavation record");
  const double firstDepth = dugDepthAt(world, store, p.hit.anchor, DigRadius);
  check(firstDepth >= oneDig - 1e-9, "one dig lowers the hole floor by at least one dig depth");
  check(groundRockAt(world, store, p.hit.anchor) == strataAt(world, n, firstDepth),
        "ground rock with the store counts the removed ground in the depth");
  ExcavationRecord probe;
  probe.nx = p.hit.anchor.nx;
  probe.ny = p.hit.anchor.ny;
  probe.nz = p.hit.anchor.nz;
  probe.depth = firstDepth;
  const ExcavationRecord* dug = store.findExcavationNear(world, probe);
  check(dug != nullptr, "excavation record is found at the dug direction and depth");
  check(dug != nullptr && dug->radius == DigRadius, "excavation record keeps the dig radius");
  check(dug != nullptr && dug->nx == p.hit.anchor.nx && dug->ny == p.hit.anchor.ny && dug->nz == p.hit.anchor.nz,
        "excavation record keeps the full double hit direction");
  check(!recordDig(world, store, p.hit), "a second dig at the same place does not add a duplicate excavation");
  check(store.excavationCount() == 1, "duplicate dig leaves the excavation count unchanged");

  // A second harvest at the same hit point digs below the first removed record.
  const HarvestResult again = harvestBulk(world, store, p.hit, ground, 0.25);
  check(again.ok && again.fromGround, "a second harvest at the same hit point succeeds");
  check(store.bulkCount() == 2 && store.excavationCount() == 2, "each dig adds a bulk record and an excavation");
  const double secondDepth = dugDepthAt(world, store, p.hit.anchor, DigRadius);
  check(near(secondDepth - firstDepth, oneDig, 1e-9), "a repeated dig adds one dig depth to the hole floor");
  check(secondDepth > firstDepth, "a repeated dig reaches deeper ground");
  check(groundRockAt(world, store, p.hit.anchor) == strataAt(world, n, secondDepth),
        "ground rock after a repeated dig matches strataAt at the deeper depth");
  probe.depth = secondDepth;
  const ExcavationRecord* deeper = store.findExcavationNear(world, probe);
  check(deeper != nullptr && deeper->id != dug->id, "the repeated dig leaves a deeper excavation record");
}

void testDeepStrataRubble() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the deep strata rubble check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);

  // Find the first depth where the rock becomes a deeper stone stratum.
  double boundary = 0;
  for (double d = 0.0; d < 300.0; d += 0.25) {
    if (strataAt(world, n, d) != RockType::Sedimentary) {
      boundary = d;
      break;
    }
  }
  check(boundary > 0.0, "a deeper stone stratum exists below the surface");
  if (!(boundary > 0.0)) return;

  const double oneDig = 0.25 / (3.14159265358979323846 * DigRadius * DigRadius);
  RayHit deepHit = p.hit;
  deepHit.anchor.nx = n.x;
  deepHit.anchor.ny = n.y;
  deepHit.anchor.nz = n.z;
  deepHit.anchor.height = surface - (boundary - 0.25);  // one dig crosses into the stone layer
  EditStore store;
  const Material ground = materialForRock(groundRockAt(world, store, deepHit.anchor));
  const HarvestResult dig = harvestBulk(world, store, deepHit, ground, 0.25);
  check(dig.ok && dig.fromGround, "a dig into deeper strata succeeds");
  check(dig.drops.empty(), "a dig into deeper strata gives no direct drop");
  check(dig.rubble == 4, "a deep stone dig fills the new floor with four shard records");
  check(dig.rubbleEdits.size() == 4, "the deep dig returns its shard records for the live terrain pile");
  bool shardRecordsOk = dig.rubbleEdits.size() == 4;
  for (const BulkEdit& e : dig.rubbleEdits) {
    if (!e.loose || e.kind != EditKind::Deposited || e.material != Material::StoneShard || !(e.amount > 0))
      shardRecordsOk = false;
  }
  check(shardRecordsOk, "each returned rubble record is loose deposited stone shard material");
  check(store.bulkCount() == 5, "one removed record and four deposited shard records are stored");
  check(store.excavationCount() == 1, "the deep stone dig leaves an excavation record");

  const double floorDepth = dugDepthAt(world, store, deepHit.anchor, DigRadius);
  check(strataAt(world, n, floorDepth) != RockType::Sedimentary, "the new hole floor is in the deeper stratum");
  RayHit nextHit = deepHit;
  nextHit.anchor.height = surface - floorDepth;
  const BulkEdit* shard = store.findDepositNear(world, nextHit.anchor, HarvestTolerance);
  check(shard != nullptr && shard->material == Material::StoneShard && shard->loose,
        "a loose cobblestone shard sits on the new floor");

  // The live terrain piles the shards above the floor. A grab on that raised pile still finds and takes one shard
  // instead of digging deeper, and adds no excavation record.
  RayHit pileHit = nextHit;
  pileHit.anchor.height = surface - floorDepth + DigRadius;
  check(store.findDepositNear(world, pileHit.anchor, HarvestTolerance) == nullptr,
        "a raised pile hit is out of the plain tolerance for findDepositNear");
  check(store.findDepositUnder(world, pileHit.anchor, HarvestTolerance) != nullptr,
        "a raised pile hit finds a shard in the column under it");
  const HarvestResult pileGrab = harvestBulk(world, store, pileHit, ground, 0.25);
  check(pileGrab.ok && !pileGrab.fromGround && pileGrab.loose, "a grab on the raised rubble pile takes a shard");
  check(pileGrab.drops.size() == 1 && pileGrab.drops[0].material == Material::StoneShard,
        "a grab on the raised pile returns stone shard material");
  check(store.excavationCount() == 1, "a grab on the raised pile adds no excavation record");

  // Each grab removes one shard instead of digging deeper. All four must go before the next dig.
  for (int i = 0; i < 3; i++) {
    const HarvestResult grab = harvestBulk(world, store, nextHit, ground, 0.25);
    check(grab.ok && !grab.fromGround && grab.loose, "grabbing rubble takes a shard instead of digging deeper");
    check(grab.drops.size() == 1 && grab.drops[0].material == Material::StoneShard,
          "a grabbed shard returns stone shard material");
    check(store.excavationCount() == 1, "grabbing rubble adds no excavation record");
  }
  check(store.bulkCount() == 1, "only the removed ground record remains after the rubble is cleared");
  check(store.findDepositNear(world, nextHit.anchor, HarvestTolerance) == nullptr, "no shard remains on the floor");

  const HarvestResult deeper = harvestBulk(world, store, nextHit, ground, 0.25);
  check(deeper.ok && deeper.fromGround, "after clearing the rubble the player can dig further");
  check(deeper.rubble == 4 && deeper.drops.empty(), "the next deep dig fills the new floor with shards again");
  check(store.excavationCount() == 2, "the next dig adds a deeper excavation record");
  const double deeperDepth = dugDepthAt(world, store, nextHit.anchor, DigRadius);
  check(near(deeperDepth - floorDepth, oneDig, 1e-9), "the next dig goes one dig deeper");
}

void testDeepStrataOreDrops() {
  using namespace sandbox;
  constexpr double Pi = 3.14159265358979323846;
  AnalyticAdapter world(0);
  const double oneDig = 0.25 / (Pi * DigRadius * DigRadius);

  check(!hostSupports(RockType::Sedimentary, OreType::Copper) &&
            !hostSupports(RockType::Sedimentary, OreType::Tin) &&
            !hostSupports(RockType::Igneous, OreType::Iron) &&
            !hostSupports(RockType::DeepBasalt, OreType::Iron),
        "the sampleAt host-rock rules reject incompatible hosts");

  const OreType ores[] = { OreType::Copper, OreType::Tin, OreType::Iron };
  for (OreType want : ores) {
    OreDisc disc;
    const bool found = findDisc(world, want, disc);
    check(found, "an ore disc is found for the deep-strata ore drop check");
    if (!found) continue;
    const D3 n = normalized(disc.center);
    const GeologySample centreSample = sampleAt(world, n, disc.depth);
    const RockType host = strataAt(world, n, disc.depth);
    check(centreSample.ore == want && centreSample.richness > 0.0,
          "sampleAt reports the disc ore at its center");
    check(hostSupports(host, want), "the disc ore sits in a host rock that supports it");

    // Start one dig above the disc center depth so the new floor lands on the disc center.
    const PlanetAnchor flat{ n.x, n.y, n.z, 0.0 };
    const double surface = world.groundHeight(flat);
    RayHit hit;
    hit.hit = true;
    hit.anchor = flat;
    hit.anchor.height = surface - (disc.depth - oneDig);
    EditStore store;
    const Material ground = materialForRock(groundRockAt(world, hit.anchor));
    const HarvestResult dig = harvestBulk(world, store, hit, ground, 0.25);
    const double floorDepth = dugDepthAt(world, store, hit.anchor, DigRadius);
    const GeologySample floorSample = sampleAt(world, n, floorDepth);
    check(dig.ok && dig.fromGround, "a dig into ore-bearing rock succeeds");
    check(floorSample.ore == want, "the new hole floor lies inside the ore disc");
    check(dig.drops.size() == 1 && dig.drops[0].material == materialForOre(want) &&
              near(dig.drops[0].amount, 0.25, 1e-9),
          "an ore dig drops one 0.25 m3 drop of the ore material");
    check(dig.drops.size() == 1 && itemCountForVolume(dig.drops[0].material, dig.drops[0].amount) == 4,
          "one ore dig gives four counted ore nuggets");
    check(dig.rubble == 0 && dig.rubbleEdits.empty(), "an ore dig leaves no stone rubble on the floor");
    check(store.bulkCount() == 1 && store.excavationCount() == 1,
          "an ore dig keeps one removed bulk record and one excavation record");
    PlanetAnchor floorAnchor = hit.anchor;
    floorAnchor.height = surface - floorDepth;
    const BulkEdit* removed = store.findBulkNear(world, floorAnchor, 0.05);
    check(removed != nullptr && removed->kind == EditKind::Removed && removed->material == ground,
          "the removed ore-bearing ground record stays at the new hole floor");
  }

  // A deep stone dig away from every ore disc keeps the old cobblestone rubble behavior.
  D3 empty;
  const bool haveEmpty = findEmptyDirection(world, empty);
  check(haveEmpty, "a direction without an ore disc is found for the stone rubble check");
  if (haveEmpty) {
    PlanetAnchor flat{ empty.x, empty.y, empty.z, 0.0 };
    const double surface = world.groundHeight(flat);
    double boundary = 0;
    for (double d = 0.0; d < 300.0; d += 0.25) {
      if (strataAt(world, empty, d) != RockType::Sedimentary) {
        boundary = d;
        break;
      }
    }
    check(boundary > 0.0, "a deeper stone stratum exists away from every ore disc");
    if (boundary > 0.0) {
      RayHit stoneHit;
      stoneHit.hit = true;
      stoneHit.anchor = flat;
      stoneHit.anchor.height = surface - (boundary - 0.25);
      EditStore stoneStore;
      const Material ground = materialForRock(groundRockAt(world, stoneHit.anchor));
      const HarvestResult stone = harvestBulk(world, stoneStore, stoneHit, ground, 0.25);
      const double floorDepth = dugDepthAt(world, stoneStore, stoneHit.anchor, DigRadius);
      check(sampleAt(world, empty, floorDepth).ore == OreType::None,
            "sampleAt reports no ore at the non-ore stone floor");
      check(stone.ok && stone.fromGround && stone.drops.empty(), "a deep non-ore stone dig gives no direct drop");
      check(stone.rubble == 4 && stone.rubbleEdits.size() == 4,
            "a deep non-ore stone dig keeps four loose rubble shards");
      bool stoneShards = stone.rubbleEdits.size() == 4;
      for (const BulkEdit& e : stone.rubbleEdits) {
        if (!e.loose || e.kind != EditKind::Deposited || e.material != Material::StoneShard ||
            !near(e.amount, 0.0625, 1e-12)) {
          stoneShards = false;
        }
      }
      check(stoneShards, "the non-ore rubble shards are 0.0625 m3 loose stone shards");
      check(stoneStore.bulkCount() == 5 && stoneStore.excavationCount() == 1,
            "the non-ore stone dig stores one removed record, four shards and one excavation");
    }
  }
}

void testRubbleBridgeEdits() {
  using namespace sandbox;
  const float local[3] = { 12.5f, 3.0f, -7.25f };
  BulkEdit shard;
  shard.material = Material::StoneShard;
  shard.amount = 0.0625;
  shard.kind = EditKind::Deposited;
  shard.loose = true;
  const EngineEdit pile = toEngineEdit(shard, local);
  check(pile.useBrush && pile.brushMode == 2, "a loose shard record makes a terrain pile edit");
  check(near(pile.radius, ShardBrushRadius, 1e-6) && near(pile.amount, 0.0625, 1e-6) && pile.paint[1] == 1.f,
        "a loose shard pile spreads, keeps its volume and paints gravel");
  check(pile.at[0] == local[0] && pile.at[1] == local[1] && pile.at[2] == local[2],
        "a shard pile edit keeps the record anchor");
  BulkEdit grab = shard;
  grab.kind = EditKind::Removed;
  const EngineEdit clear = toEngineEdit(grab, local);
  check(clear.useBrush && clear.brushMode == 1, "a loose shard grab makes a terrain dig edit");
  check(clear.radius == pile.radius && near(clear.amount, pile.amount, 1e-9),
        "a grab removes exactly the pile brush it was given");
  BulkEdit floorDig;
  floorDig.material = Material::StoneShard;
  floorDig.amount = 0.25;
  floorDig.kind = EditKind::Removed;
  const EngineEdit dug = toEngineEdit(floorDig, local, static_cast<float>(DigRadius));
  check(dug.radius == static_cast<float>(DigRadius) && near(dug.amount, 0.25, 1e-9),
        "a ground dig keeps the dig radius even in stone ground");

  const double surface = 100.0, radius = DigRadius;
  const double oneDig = 0.25 / (3.14159265358979323846 * radius * radius);
  const double oldDepth = 2.0, floorDepth = oldDepth + oneDig;
  const double floorHit = surface - oldDepth;
  const float flat = digAmountForFloor(floorHit, surface, floorDepth, radius, 0.25);
  check(near(flat, 0.25, 1e-5), "a dig at the hole floor uses one dig of volume");
  const double sideHit = surface - 1.25;
  const float side = digAmountForFloor(sideHit, surface, floorDepth, radius, 0.9);
  check(side > 0.25f, "a dig part way up the side removes extra ground");
  check(near(sideHit - side / (3.14159265358979323846 * radius * radius), surface - floorDepth, 1e-5),
        "the dig leaves the visible floor at the recorded depth");
  check(digAmountForFloor(NAN, surface, floorDepth, radius, 0.25) == 0.25f,
        "a missing hit height falls back to the plain dig amount");
}

void testRubbleVolumeRoundTrip() {
  using namespace sandbox;
  constexpr double Pi = 3.14159265358979323846;
  check(near(itemVolume(Material::StoneShard), 0.0625, 1e-12), "one cobblestone shard item holds 0.0625 m3");
  check(near(itemVolume(Material::Sand), 0.25, 1e-12) && near(itemVolume(Material::Gravel), 0.25, 1e-12) &&
            near(itemVolume(Material::Water), 0.25, 1e-12),
        "a normal bulk item still holds one 0.25 m3 scoop");
  check(itemCountForVolume(Material::StoneShard, 0.0625) == 1, "a loose shard drop gives one shard item");
  check(itemCountForVolume(Material::StoneShard, 0.25) == 4, "a full stone dig worth of shards gives four items");
  check(itemCountForVolume(Material::Sand, 0.25) == 1 && itemCountForVolume(Material::Sand, 0.0) == 0 &&
            itemCountForVolume(Material::None, 0.25) == 0,
        "normal bulk item counts are unchanged");

  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the rubble volume round trip");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  double boundary = 0;
  for (double d = 0.0; d < 300.0; d += 0.25) {
    if (strataAt(world, n, d) != RockType::Sedimentary) {
      boundary = d;
      break;
    }
  }
  check(boundary > 0.0, "a deeper stone stratum exists for the rubble volume check");
  if (!(boundary > 0.0)) return;

  // One deep stone dig: the loose shards it spawns total the volume of the dug hole.
  RayHit deepHit = p.hit;
  deepHit.anchor.nx = n.x;
  deepHit.anchor.ny = n.y;
  deepHit.anchor.nz = n.z;
  deepHit.anchor.height = surface - (boundary - 0.25);
  EditStore store;
  const Material ground = materialForRock(groundRockAt(world, store, deepHit.anchor));
  const double holeVolume = 0.25;
  const HarvestResult dig = harvestBulk(world, store, deepHit, ground, holeVolume);
  check(dig.ok && dig.fromGround && dig.rubble == 4, "the deep dig spawns four shards");
  double spawned = 0;
  for (const BulkEdit& shard : dig.rubbleEdits) spawned += shard.amount;
  check(near(spawned, holeVolume, 1e-9), "the spawned shard pile totals the volume of the dug hole");
  // The dig starts at the simulated hit depth; only the depth it adds is the volume this dig removed.
  const double preDepth = surface - deepHit.anchor.height;
  const double floorDepth = dugDepthAt(world, store, deepHit.anchor, DigRadius);
  check(near(Pi * DigRadius * DigRadius * (floorDepth - preDepth), holeVolume, 1e-9),
        "the hole depth gained and radius hold the same volume as the spawned pile");
  RayHit floorHit = deepHit;
  floorHit.anchor.height = surface - floorDepth;
  const BulkEdit* removed = store.findBulkNear(world, floorHit.anchor, 0.001);
  check(removed != nullptr && removed->kind == EditKind::Removed && near(removed->amount, spawned, 1e-9),
        "the removed ground record and the spawned pile keep the same volume");

  // Grab one shard and throw the item it gave back: both move 0.0625 m3, so the pile does not grow.
  const HarvestResult grab = harvestBulk(world, store, floorHit, ground, holeVolume);
  check(grab.ok && !grab.fromGround && grab.loose, "a grabbed loose shard leaves the hole floor");
  check(grab.drops.size() == 1 && grab.drops[0].material == Material::StoneShard &&
            near(grab.drops[0].amount, ShardItemVolume, 1e-12),
        "one grab returns 0.0625 m3 of stone shard");
  const uint32_t got = grab.drops.empty() ? 0 : itemCountForVolume(grab.drops[0].material, grab.drops[0].amount);
  check(got == 1, "one grabbed shard is one carried item");
  const double thrown = got * itemVolume(Material::StoneShard);
  check(near(thrown, 0.0625, 1e-12), "the shard item holds the 0.0625 m3 the grab returned");

  RayHit put = p.hit;
  put.anchor = offsetGround(world, p.hit.anchor, 4.0, 0.0);
  const PlanetAnchor away = offsetGround(world, p.hit.anchor, 8.0, 0.0);
  const PlayerCapsule elsewhere{ away, 0.35, 1.8 };
  const PlaceResult placed = placeBulk(world, store, put, Material::StoneShard, thrown, elsewhere);
  check(placed.ok && near(placed.edit.amount, 0.0625, 1e-12), "one thrown shard item places 0.0625 m3");
  const float local[3] = {};
  const EngineEdit pile = toEngineEdit(placed.edit, local);
  check(pile.useBrush && near(pile.amount, placed.edit.amount, 1e-6) && near(pile.radius, ShardBrushRadius, 1e-6),
        "the thrown shard pile uses the grabbed piece volume and shard radius");
  const HarvestResult pickUp = harvestBulk(world, store, put, ground, holeVolume);
  check(pickUp.ok && !pickUp.fromGround && !pickUp.loose && pickUp.drops.size() == 1 &&
            near(pickUp.drops[0].amount, 0.0625, 1e-12),
        "picking the thrown shard up returns the same 0.0625 m3");

  // Clear the rest of the rubble and count what the player can throw back.
  uint32_t shardItems = got;
  for (int i = 0; i < 3; i++) {
    const HarvestResult more = harvestBulk(world, store, floorHit, ground, holeVolume);
    check(more.ok && !more.fromGround && more.loose, "each grab takes one more loose shard");
    if (!more.drops.empty()) shardItems += itemCountForVolume(more.drops[0].material, more.drops[0].amount);
  }
  check(shardItems == 4 && store.bulkCount() == 1, "clearing the rubble gives four shard items");
  check(near(shardItems * itemVolume(Material::StoneShard), holeVolume, 1e-12),
        "the cleared shards can be thrown back as exactly the volume of the dug hole");
}

void testBrushDigRecords() {
  using namespace sandbox;
  constexpr double Pi = 3.14159265358979323846;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the engine brush dig record check");
  if (!p.hit.hit) return;
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);

  // Editor-like brush steps at one spot: one removed record follows the floor and keeps the summed volume.
  EditStore store;
  const double radius = DigRadius, lowering = 0.01;
  RayHit hit = p.hit;
  const double startHeight = hit.anchor.height;
  for (int i = 0; i < 6; i++) {
    check(brushDig(world, store, hit, radius, lowering, Material::Sand), "a brush dig step is recorded");
    hit.anchor.height -= lowering;  // the next frame looks at the lowered ground
  }
  check(store.bulkCount() == 1, "brush digs at one spot keep one removed record");
  const BulkEdit* rec = store.findBulkNear(world, hit.anchor, 0.05);
  check(rec != nullptr && rec->kind == EditKind::Removed && rec->material == Material::Sand,
        "the brush dig leaves a removed ground record at the new floor");
  check(near(rec ? rec->amount : 0.0, 6 * lowering * Pi * radius * radius, 1e-9),
        "the brush dig record keeps the removed volume of every step");
  check(near(rec ? rec->anchor.height : 0.0, startHeight - 6 * lowering, 1e-9),
        "the brush dig record floor follows the lowered ground");
  check(near(dugDepthAt(world, store, p.hit.anchor, DigRadius), surface - startHeight + 6 * lowering, 1e-9),
        "the brush dug depth is known from the original surface hit");
  check(store.excavationCount() == 1, "the brush dig also leaves an excavation record");

  // The later sandbox dig starts from the recorded floor, goes one dig deeper, and its brush amount is one dig.
  RayHit floorHit = hit;
  const double oneDig = 0.25 / (Pi * DigRadius * DigRadius);
  const double preDepth = dugDepthAt(world, store, floorHit.anchor, DigRadius);
  const HarvestResult dig = harvestBulk(world, store, floorHit, Material::Sand, 0.25);
  check(dig.ok && dig.fromGround, "a sandbox dig after an engine brush dig succeeds");
  const double floorDepth = dugDepthAt(world, store, floorHit.anchor, DigRadius);
  check(near(floorDepth, preDepth + oneDig, 1e-9), "the sandbox dig goes one dig below the brush-dug floor");
  check(near(digAmountForFloor(floorHit.anchor.height, surface, floorDepth, DigRadius, 0.25), 0.25, 1e-5),
        "the bridge dig amount from the brush-dug floor is one dig");
  PlanetAnchor want = floorHit.anchor;
  want.height -= oneDig;
  const BulkEdit* after = store.findBulkNear(world, want, 0.01);
  check(after != nullptr && after->kind == EditKind::Removed && near(after->anchor.height, want.height, 1e-9),
        "the sandbox dig record sits one dig below the visible brush-dug floor");

  // The brush digging through an older deeper removed record merges it instead of being blocked by the duplicate rule.
  EditStore mergeStore;
  RayHit m = p.hit;
  m.anchor.height = surface - 0.30;
  BulkEdit nearOld;
  nearOld.anchor = m.anchor;
  nearOld.anchor.height = surface - 0.31;
  nearOld.material = Material::Sand;
  nearOld.amount = 0.2;
  nearOld.kind = EditKind::Removed;
  check(mergeStore.addBulk(world, nearOld), "a floor record is stored for the merge check");
  BulkEdit deepOld;
  deepOld.anchor = m.anchor;
  deepOld.anchor.height = surface - 0.65;
  deepOld.material = Material::Sand;
  deepOld.amount = 0.7;
  deepOld.kind = EditKind::Removed;
  check(mergeStore.addBulk(world, deepOld), "an older deeper record is stored for the merge check");
  const double step = 0.33;
  check(brushDig(world, mergeStore, m, radius, step, Material::Sand), "the deep brush dig step is recorded");
  check(mergeStore.bulkCount() == 1, "the brush dig merges the older removed record it reaches");
  const BulkEdit* merged = mergeStore.findBulkNear(world, m.anchor, 0.40);
  check(merged != nullptr && near(merged->anchor.height, surface - 0.64, 1e-9),
        "the merged record holds the deepest brush-dug floor");
  check(merged != nullptr && near(merged->amount, 0.2 + 0.7 + step * Pi * radius * radius, 1e-9),
        "the merged record keeps the removed volume of all merged steps");
}

void testTunnelMaterials() {
  using namespace sandbox;
  check(isBulk(Material::CopperOre) && isBulk(Material::TinOre) && isBulk(Material::IronOre),
        "ore shards are bulk materials");
  check(near(itemVolume(Material::CopperOre), 0.0625, 1e-12) &&
            near(itemVolume(Material::TinOre), 0.0625, 1e-12) &&
            near(itemVolume(Material::IronOre), 0.0625, 1e-12),
        "ore shard items hold 0.0625 m3");
  check(near(itemVolume(Material::StoneShard), 0.0625, 1e-12),
        "cobblestone shard volume is unchanged");
  check(itemCountForVolume(Material::CopperOre, 0.25) == 4, "an ore dig of 0.25 m3 fills four ore shard items");
  check(materialForOre(OreType::Copper) == Material::CopperOre && materialForOre(OreType::Tin) == Material::TinOre &&
            materialForOre(OreType::Iron) == Material::IronOre && materialForOre(OreType::None) == Material::None,
        "ore types map to their ore shard materials");
  Material parsed = Material::None;
  check(RecipeBook::parseMaterial("copper_ore", parsed) && parsed == Material::CopperOre,
        "the recipe parser knows copper ore");
  check(RecipeBook::parseMaterial("tin_ore", parsed) && parsed == Material::TinOre,
        "the recipe parser knows tin ore");
  check(RecipeBook::parseMaterial("iron_ore", parsed) && parsed == Material::IronOre,
        "the recipe parser knows iron ore");
  check(quantizeTunnelRadius(0.4) == 1.0 && quantizeTunnelRadius(1.0) == 1.0,
        "a drift radius starts at the 1.0 m walkable minimum");
  check(quantizeTunnelRadius(1.3) == 1.25 && quantizeTunnelRadius(2.0) == 2.0 &&
            quantizeTunnelRadius(2.4) == 2.5 && quantizeTunnelRadius(9.0) == 2.5,
        "a drift radius is clamped to 1.0..2.5 m in 0.25 m steps");
  check(quantizeTunnelRadius(1.25) == 1.25 && quantizeTunnelRadius(2.5) == 2.5,
        "the 1.25 m and 2.5 m radius steps are kept exactly");
  check(near(TunnelDigVolume, 4.0 * TunnelShardVolume, 1e-12) && TunnelShards == 4,
        "one dig removes 0.25 m3 as four 0.0625 m3 shards");
  check(near(2.0 * MinTunnelRadius, 2.0, 1e-12) && MinTunnelRadius >= 1.0,
        "the 1.0 m drift radius is at least 2.0 m tall");
  Inventory inv;
  check(inv.add(Material::IronOre, 3) == 0 && inv.count(Material::IronOre) == 3,
        "ore shards fit in the inventory");
}

void testTunnelDriftStep() {
  using namespace sandbox;
  constexpr double Pi = 3.14159265358979323846;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the drift tunnel check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);

  // A drift 120 m underground: one dig removes 0.25 m3 and advances 0.25 / (pi * 1^2) m.
  EditStore store;
  PlanetAnchor face{ n.x, n.y, n.z, surface - 120.0 };
  const TunnelDigResult first = mineTunnel(world, store, face, cx);
  check(first.ok && !first.widened && !first.caveIn, "a level dig starts a drift tunnel");
  check(first.radius == 1.0, "a new drift starts at the 1.0 m walkable radius");
  const double step = TunnelDigVolume / (Pi * 1.0 * 1.0);
  check(near(first.step, step, 1e-9) && first.step > 0.0794 && first.step < 0.0798,
        "a 0.25 m3 dig advances the 1.0 m drift by 0.25 / (pi r^2) m");
  check(near(first.amount, 0.25, 1e-12), "one drift dig removes 0.25 m3");
  check(store.tunnelNodes(world).size() == 1 && store.excavationCount() == 1,
        "the drift node is stored as one excavation record");
  const ExcavationRecord* node = store.findTunnelNodeById(first.nodeId);
  check(node != nullptr && node->kind == static_cast<uint8_t>(ExcavationKind::Tunnel),
        "the drift node is a tunnel node");
  check(node != nullptr && node->radius == 1.0, "the drift node keeps its 1.0 m radius");
  check(node != nullptr && near(node->height, face.height, 1e-9), "a level drift keeps the same height over sea");
  if (node == nullptr) return;
  // Copy the record before the next dig mutates the store: stored pointers only live until the next store change.
  const ExcavationRecord nodeCopy = *node;
  node = &nodeCopy;
  const D3 nd = d3FromAnchor(PlanetAnchor{ node->nx, node->ny, node->nz, 0 });
  check(near(node->depth, world.groundHeight(PlanetAnchor{ nd.x, nd.y, nd.z, 0 }) - node->height, 1e-9),
        "the drift node records its depth below the local surface");
  ExcavationRecord probe;
  probe.nx = node->nx;
  probe.ny = node->ny;
  probe.nz = node->nz;
  probe.depth = node->depth;
  check(store.findExcavationNear(world, probe) == nullptr, "the shaft lookup ignores tunnel nodes");

  // Deep stone gives four loose 0.0625 m3 shards (cobblestone, or ore inside an ore disc).
  check(first.rubble == 4 && first.rubbleEdits.size() == 4 && first.drops.empty(),
        "a deep drift dig gives four loose shards and no direct drop");
  double shardVolume = 0;
  bool shardOk = first.rubbleEdits.size() == 4;
  for (const BulkEdit& e : first.rubbleEdits) {
    shardVolume += e.amount;
    if (!near(e.amount, 0.0625, 1e-12) || !e.loose || e.kind != EditKind::Deposited || e.anchor.height > node->height ||
        !(e.material == Material::StoneShard || e.material == Material::CopperOre || e.material == Material::TinOre ||
          e.material == Material::IronOre)) {
      shardOk = false;
    }
  }
  check(near(shardVolume, 0.25, 1e-9), "the four drift shards hold the 0.25 m3 dug volume");
  check(shardOk, "the drift shards are loose 0.0625 m3 cobblestone or ore records on the tunnel floor");
  check(store.bulkCount() == 4, "the four drift shards are stored bulk records");

  // The next dig continues from the face and adds a connected node one step further along.
  const TunnelDigResult second = mineTunnel(world, store, first.face, cx);
  check(second.ok && !second.widened && !second.caveIn, "the next dig continues the drift from its face");
  check(store.tunnelNodes(world).size() == 2, "the second dig adds a connected tunnel node");
  const ExcavationRecord* node2 = store.findTunnelNodeById(second.nodeId);
  check(node2 != nullptr && near(node2->height, node->height, 1e-9),
        "connected drift nodes share one level height over sea");
  const double gap = world.distanceMeters(PlanetAnchor{ node->nx, node->ny, node->nz, 0 },
                                          PlanetAnchor{ node2 ? node2->nx : 0, node2 ? node2->ny : 0,
                                                        node2 ? node2->nz : 0, 0 });
  check(gap > 0.079 && gap < 0.081, "connected drift nodes sit one dig step apart");
  check(node2 != nullptr && node2->radius == node->radius, "the continued drift keeps the node radius");

  // A vertical aim is a vertical dig, not a drift step.
  const double up[3] = { -n.x, -n.y, -n.z };
  const TunnelDigResult rejected = mineTunnel(world, store, second.face, up);
  check(!rejected.ok && store.tunnelNodes(world).size() == 2, "a vertical aim does not change the drift");

  // The same drift step at the moon radius: the step comes from WorldAdapter::radius().
  AnalyticAdapter moon(1);
  EditStore moonStore;
  double mcx[3] = {}, mcz[3] = {};
  moon.axesAt(face, mcx, mcz);
  const TunnelDigResult moonDig = mineTunnel(moon, moonStore, face, mcx);
  check(moonDig.ok && moonDig.radius == 1.0, "a drift can be dug on the moon");
  const ExcavationRecord* moonNode = moonStore.findTunnelNodeById(moonDig.nodeId);
  check(moonNode != nullptr && moonNode->body == 1 && moon.radius() < world.radius(),
        "the moon drift node belongs to the moon body");
  check(moonNode != nullptr &&
            near(moon.distanceMeters(PlanetAnchor{ face.nx, face.ny, face.nz, 0 },
                                     PlanetAnchor{ moonNode->nx, moonNode->ny, moonNode->nz, 0 }),
                 step, 1e-6),
        "the moon drift advances one dig step at the moon radius");
}

void testTunnelWideningAndSupport() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the wide hall check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);

  // A drift that starts at the surface: its bore reaches the ground.
  EditStore store;
  const PlanetAnchor face{ n.x, n.y, n.z, surface };
  const TunnelDigResult start = mineTunnel(world, store, face, cx);
  check(start.ok && start.radius == 1.0 && !start.caveIn, "a surface drift starts at 1.0 m");
  const ExcavationRecord* node = store.findTunnelNodeById(start.nodeId);
  check(node != nullptr, "the surface drift node exists");
  if (node == nullptr) return;
  const uint64_t hallId = node->id;
  const double hallHeight = node->height;
  check(isNodeSupported(world, store, hallId), "a 1.0 m drift is self-supporting in rock");

  // Widen one 0.25 m step at a time: 1.0 -> 1.25 stays safe, 1.5 m near the surface caves in.
  const TunnelDigResult w1 = widenTunnelNode(world, store, hallId);
  check(w1.ok && w1.widened && w1.radius == 1.25 && !w1.caveIn, "widening to 1.25 m stays self-supporting");
  check(store.findTunnelNodeById(hallId)->radius == 1.25, "the node keeps the wider 1.25 m radius");
  const TunnelDigResult w2 = widenTunnelNode(world, store, hallId);
  check(w2.ok && w2.widened && w2.radius == 1.5, "the next widening makes a 1.5 m hall");
  check(w2.caveIn, "an unsupported 1.5 m hall near the surface caves in");
  check(w2.rubble == 4 && w2.rubbleEdits.size() == 4 && w2.drops.empty(),
        "the cave-in spawns four loose shards on the tunnel floor");
  double caveVolume = 0;
  bool caveShardsOk = w2.rubbleEdits.size() == 4;
  for (const BulkEdit& e : w2.rubbleEdits) {
    caveVolume += e.amount;
    if (e.material != Material::StoneShard || !near(e.amount, 0.0625, 1e-12) || !e.loose ||
        e.kind != EditKind::Deposited || e.anchor.height > hallHeight) {
      caveShardsOk = false;
    }
  }
  check(near(caveVolume, 0.25, 1e-9), "the cave-in rubble conserves the 0.25 m3 dug volume");
  check(caveShardsOk, "the cave-in rubble is loose 0.0625 m3 cobblestone on the tunnel floor");
  const ExcavationRecord* after = store.findTunnelNodeById(hallId);
  check(after != nullptr && near(after->collapse, CaveInCeilingRaise, 1e-9),
        "the cave-in raises the local ceiling slightly");
  check(after != nullptr && after->radius == 1.5, "the caved-in hall keeps its 1.5 m radius");
  check(!isNodeSupported(world, store, hallId), "the wide hall stays unsupported without timber");

  // A timber post from floor to ceiling at the hall stabilizes it.
  const ExcavationRecord* hall = store.findTunnelNodeById(hallId);
  if (hall == nullptr) return;
  SupportBeam post;
  post.radius = 0.08;
  post.a = PlanetAnchor{ hall->nx, hall->ny, hall->nz, hall->height - hall->radius };
  post.b = PlanetAnchor{ hall->nx, hall->ny, hall->nz, hall->height + hall->radius + hall->collapse };
  check(store.addSupportBeam(world, post) && post.id != 0 && post.body == 0, "a timber support beam is stored");
  check(store.supportBeamCount() == 1, "one support beam is stored");
  check(isNodeSupported(world, store, hallId), "a support beam within 2.0 m stabilizes the wide hall");
  const TunnelDigResult w3 = widenTunnelNode(world, store, hallId);
  check(w3.ok && w3.widened && w3.radius == 1.75 && !w3.caveIn,
        "a supported hall widens to 1.75 m without a cave-in");
  check(w3.rubble == 4 || w3.drops.size() == 1, "a supported widening gives the normal dig product");

  // A beam farther than 2.0 m from the node does not count.
  EditStore farStore;
  const TunnelDigResult farStart = mineTunnel(world, farStore, face, cx);
  check(farStart.ok, "a second surface drift starts for the far beam check");
  widenTunnelNode(world, farStore, farStart.nodeId);                     // 1.25
  const TunnelDigResult farWide = widenTunnelNode(world, farStore, farStart.nodeId);  // 1.5, caves in
  check(farWide.caveIn && !isNodeSupported(world, farStore, farStart.nodeId),
        "the far beam check hall starts unsupported");
  const ExcavationRecord* farNode = farStore.findTunnelNodeById(farStart.nodeId);
  if (farNode == nullptr) return;
  const LocalPoint fl = world.toLocal(PlanetAnchor{ farNode->nx, farNode->ny, farNode->nz, farNode->height });
  const ChartFrame fc = world.chartOf(PlanetAnchor{ farNode->nx, farNode->ny, farNode->nz, 0 });
  SupportBeam farPost;
  farPost.radius = 0.08;
  farPost.a = world.anchorAt(fc, fl.x + 3.0, fl.z, farNode->height - farNode->radius);
  farPost.b = world.anchorAt(fc, fl.x + 3.0, fl.z, farNode->height + farNode->radius + farNode->collapse);
  check(farStore.addSupportBeam(world, farPost), "the far beam is stored");
  check(!isNodeSupported(world, farStore, farStart.nodeId), "a beam beyond 2.0 m does not support the hall");

  // Deep in solid rock the intact cover holds a 2.0 m hall without timber.
  EditStore deep;
  const PlanetAnchor deepFace{ n.x, n.y, n.z, surface - 12.0 };
  const TunnelDigResult deepStart = mineTunnel(world, deep, deepFace, cx);
  check(deepStart.ok && isNodeSupported(world, deep, deepStart.nodeId), "a 1.0 m drift deep in rock is supported");
  widenTunnelNode(world, deep, deepStart.nodeId);  // 1.25
  const TunnelDigResult deepWide = widenTunnelNode(world, deep, deepStart.nodeId);  // 1.5
  check(deepWide.ok && deepWide.radius == 1.5 && !deepWide.caveIn && isNodeSupported(world, deep, deepStart.nodeId),
        "a 1.5 m hall deep in rock is held by intact cover");
  widenTunnelNode(world, deep, deepStart.nodeId);  // 1.75
  const TunnelDigResult hall2 = widenTunnelNode(world, deep, deepStart.nodeId);  // 2.0
  check(hall2.ok && hall2.radius == 2.0 && !hall2.caveIn,
        "a 2.0 m hall deep in solid rock is stable without timber");
  check(isNodeSupported(world, deep, deepStart.nodeId), "a 2.0 m node deep in rock has intact rock separation");
  const ExcavationRecord* deepNode = deep.findTunnelNodeById(deepStart.nodeId);
  check(deepNode != nullptr && near(deepNode->height, deepFace.height, 1e-9),
        "widening keeps the tunnel node height over sea");
  widenTunnelNode(world, deep, deepStart.nodeId);  // 2.25
  widenTunnelNode(world, deep, deepStart.nodeId);  // 2.5
  const TunnelDigResult cap = widenTunnelNode(world, deep, deepStart.nodeId);
  const ExcavationRecord* capped = deep.findTunnelNodeById(deepStart.nodeId);
  check(!cap.ok && capped != nullptr && capped->radius == 2.5, "widening stops at the 2.5 m maximum");
}

void testTunnelPortalMask() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the portal mask check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);

  EditStore store;
  const PlanetAnchor face{ n.x, n.y, n.z, surface };
  const TunnelDigResult mouth = mineTunnel(world, store, face, cx);
  check(mouth.ok, "a drift that starts at the surface is dug");
  if (!mouth.ok) return;
  const ExcavationRecord* node = store.findTunnelNodeById(mouth.nodeId);
  check(node != nullptr, "the portal mouth node exists");
  if (node == nullptr) return;
  const uint64_t nodeId = node->id;
  PortalMask mask;
  const std::size_t oneCells = buildPortalMask(world, store, mask);
  check(oneCells > 0 && mask.count() == oneCells, "a 1.0 m drift that meets the surface marks portal cells");
  const LocalPoint local = world.toLocal(PlanetAnchor{ node->nx, node->ny, node->nz, node->height });
  const int64_t cellX = static_cast<int64_t>(std::floor(local.x / PortalCellSize));
  const int64_t cellZ = static_cast<int64_t>(std::floor(local.z / PortalCellSize));
  check(mask.test(local.chartId, cellX, cellZ), "the doorway cell at the mouth is marked");
  check(!mask.test(local.chartId, cellX + 200, cellZ), "a cell far from the mouth is not marked");
  bool within = true;
  for (const PortalCell& c : mask.cells()) {
    const double mx = (static_cast<double>(c.x) + 0.5) * PortalCellSize;
    const double mz = (static_cast<double>(c.z) + 0.5) * PortalCellSize;
    if (c.chart != local.chartId || std::hypot(mx - local.x, mz - local.z) > node->radius + 1e-9) within = false;
  }
  check(within, "the 1.0 m portal cells stay inside the node radius");
  check(mask.trackedNodes() == 1, "the full portal build tracks the owning mouth node");

  // Widen the mouth to a 2.0 m hall: the portal opening grows with the node's own radius.
  for (int i = 0; i < 4; i++) widenTunnelNode(world, store, nodeId);  // 1.25, 1.5, 1.75, 2.0
  const ExcavationRecord* wide = store.findTunnelNodeById(nodeId);
  check(wide != nullptr && wide->radius == 2.0, "the portal mouth node widens to a 2.0 m hall");
  PortalMask wideMask;
  const std::size_t wideCells = buildPortalMask(world, store, wideMask);
  check(wideCells > oneCells, "a wider hall marks a wider portal opening");
  const PortalChange wideChange = updatePortalCellsForNode(world, store, nodeId, mask);
  check(wideChange.present && wideChange.added == wideCells - oneCells && wideChange.kept == oneCells &&
            wideChange.removed == 0,
        "refreshing a widened node adds only its new portal cells and keeps its old ones");
  bool sameCells = mask.count() == wideCells;
  for (const PortalCell& c : wideMask.cells()) {
    if (!mask.test(c.chart, c.x, c.z)) sameCells = false;
  }
  check(sameCells && mask.trackedNodes() == 1, "the incrementally updated mouth matches the full portal mask");
  const PortalChange same = updatePortalCellsForNode(world, store, nodeId, mask);
  check(same.present && same.added == 0 && same.removed == 0 && same.kept == wideCells && mask.count() == wideCells,
        "refresh of an unchanged tunnel node keeps its portal cells");
  bool wideWithin = true;
  for (const PortalCell& c : wideMask.cells()) {
    const double mx = (static_cast<double>(c.x) + 0.5) * PortalCellSize;
    const double mz = (static_cast<double>(c.z) + 0.5) * PortalCellSize;
    if (c.chart != local.chartId || std::hypot(mx - local.x, mz - local.z) > 2.0 + 1e-9) wideWithin = false;
  }
  check(wideWithin, "the 2.0 m portal cells stay inside the 2.0 m radius");

  // A player standing in the doorway is handed to the tunnel collision and falls to the hall floor.
  PortalMask fresh;
  buildPortalMask(world, store, fresh);
  TunnelPlayerState atMouth;
  atMouth.feet = PlanetAnchor{ node->nx, node->ny, node->nz,
                               world.groundHeight(PlanetAnchor{ node->nx, node->ny, node->nz, 0 }) };
  TunnelPlayerStep door;
  for (int i = 0; i < 10; i++) {
    door = stepTunnel(world, store, fresh, atMouth, 0.0, 0.0, -1.0);
    atMouth.feet = door.feet;
    if (!door.insideTunnel || door.onFloor) break;
  }
  check(door.insideTunnel, "the player at the portal is inside the tunnel space, not on the heightfield");
  const ExcavationRecord* hall = store.findTunnelNodeById(nodeId);
  check(hall != nullptr && near(door.feet.height, hall->height - hall->radius, 1e-9) && door.onFloor,
        "the player at the portal stands on the hall floor, not on the surface");

  // Removing the node clears the portal mask again.
  check(store.removeExcavation(nodeId), "the portal node can be removed");
  const PortalChange gone = updatePortalCellsForNode(world, store, nodeId, mask);
  check(!gone.present && gone.removed == wideCells && gone.added == 0 && gone.kept == 0 && mask.empty() &&
            mask.trackedNodes() == 0,
        "removing a tunnel node clears only the portal cells it owned");
  PortalMask cleared;
  check(buildPortalMask(world, store, cleared) == 0 && cleared.empty(), "removing the node clears the portal mask");

  // A drift under a dug pit opens a portal through the lowered pit floor and nowhere else.
  const PlanetAnchor pitBase = offsetGround(world, p.hit.anchor, 30.0, 0.0);
  PlanetAnchor pitFlat = pitBase;
  pitFlat.height = 0.0;
  const double pitSurface = world.groundHeight(pitFlat);
  EditStore pitStore;
  ExcavationRecord pitNode;
  pitNode.nx = pitFlat.nx;
  pitNode.ny = pitFlat.ny;
  pitNode.nz = pitFlat.nz;
  pitNode.height = pitSurface - 1.4;
  pitNode.radius = 1.0;
  pitNode.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
  check(pitStore.addTunnelNode(world, pitNode), "a drift 1.4 m under the ground is stored for the pit portal check");
  const PlanetAnchor pitAnchor{ pitNode.nx, pitNode.ny, pitNode.nz, pitNode.height };
  const LocalPoint pitLocal = world.toLocal(pitAnchor);
  const int64_t pitX = static_cast<int64_t>(std::floor(pitLocal.x / PortalCellSize));
  const int64_t pitZ = static_cast<int64_t>(std::floor(pitLocal.z / PortalCellSize));
  PortalMask pitMask;
  buildPortalMask(world, pitStore, pitMask);
  check(!pitMask.test(pitLocal.chartId, pitX, pitZ),
        "a roofed drift 1.4 m underground makes no portal cell at its centre");
  BulkEdit pitFloor;
  pitFloor.anchor = PlanetAnchor{ pitFlat.nx, pitFlat.ny, pitFlat.nz, pitSurface - 0.5 };
  pitFloor.material = Material::Sand;
  pitFloor.amount = 0.25;
  pitFloor.kind = EditKind::Removed;
  check(pitStore.addBulk(world, pitFloor), "the dug pit floor record is stored");
  const PortalChange pitChange = updatePortalCellsForNode(world, pitStore, pitNode.id, pitMask);
  check(pitChange.present && pitChange.added > 0, "refreshing one node after a ground edit adds its new portal cells");
  check(pitMask.test(pitLocal.chartId, pitX, pitZ),
        "the drift that meets the dug pit floor marks the pit doorway cell");
  check(pitMask.count() > 0 && pitMask.count() < 200, "only the pit doorway cells are marked");

  // Refreshing one portal mouth leaves the portal cells owned by another mouth unchanged.
  EditStore twoStore;
  ExcavationRecord mouthA;
  mouthA.nx = n.x;
  mouthA.ny = n.y;
  mouthA.nz = n.z;
  mouthA.height = surface;
  mouthA.radius = 1.0;
  mouthA.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
  check(twoStore.addTunnelNode(world, mouthA), "the first portal mouth node is stored");
  const PlanetAnchor bBase = offsetGround(world, p.hit.anchor, 6.0, 0.0);
  PlanetAnchor bFlat = bBase;
  bFlat.height = 0.0;
  const double surfaceB = world.groundHeight(bFlat);
  ExcavationRecord mouthB;
  mouthB.nx = bFlat.nx;
  mouthB.ny = bFlat.ny;
  mouthB.nz = bFlat.nz;
  mouthB.height = surfaceB;
  mouthB.radius = 1.0;
  mouthB.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
  check(twoStore.addTunnelNode(world, mouthB), "the second portal mouth node is stored");
  PortalMask twoMask;
  const PortalChange aSet = updatePortalCellsForNode(world, twoStore, mouthA.id, twoMask);
  check(aSet.present && aSet.added > 0 && twoMask.trackedNodes() == 1, "the first mouth adds its portal cells alone");
  const PortalChange bSet = updatePortalCellsForNode(world, twoStore, mouthB.id, twoMask);
  check(bSet.present && bSet.added > 0 && twoMask.trackedNodes() == 2 &&
            twoMask.count() == aSet.added + bSet.added,
        "the second mouth adds its own portal cells without touching the first");
  check(twoStore.removeExcavation(mouthB.id), "the second portal mouth node can be removed");
  const PortalChange bGone = updatePortalCellsForNode(world, twoStore, mouthB.id, twoMask);
  check(!bGone.present && bGone.removed == bSet.added && bGone.added == 0 && twoMask.count() == aSet.added &&
            twoMask.trackedNodes() == 1,
        "removing the second mouth clears only its cells and keeps the first mouth's cells");
  const LocalPoint aLocal = world.toLocal(PlanetAnchor{ mouthA.nx, mouthA.ny, mouthA.nz, mouthA.height });
  const int64_t aCellX = static_cast<int64_t>(std::floor(aLocal.x / PortalCellSize));
  const int64_t aCellZ = static_cast<int64_t>(std::floor(aLocal.z / PortalCellSize));
  check(twoMask.test(aLocal.chartId, aCellX, aCellZ),
        "the first mouth doorway cell is still marked after the second is removed");
}

void testTunnelCollision() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the tunnel collision check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);

  EditStore store;
  const PlanetAnchor face{ n.x, n.y, n.z, surface - 10.0 };
  const TunnelDigResult dig = mineTunnel(world, store, face, cx);
  check(dig.ok, "a drift 10 m underground is dug for collision");
  if (!dig.ok) return;
  const ExcavationRecord* node = store.findTunnelNodeById(dig.nodeId);
  if (node == nullptr) {
    check(false, "the collision drift node exists");
    return;
  }
  const double floorH = node->height - node->radius;
  const double ceilH = node->height + node->radius + node->collapse;

  PortalMask portals;
  check(buildPortalMask(world, store, portals) == 0 && portals.empty(), "a drift 10 m underground makes no portal");

  TunnelPlayerState player;
  player.feet = PlanetAnchor{ node->nx, node->ny, node->nz, floorH };
  player.eyeHeight = 1.6;
  player.radius = 0.35;
  const TunnelPlayerStep step = stepTunnel(world, store, portals, player, 0.0, 0.0, -0.5);
  check(step.insideTunnel, "a player in the drift is inside the tunnel volume");
  check(step.onFloor && near(step.feet.height, floorH, 1e-9),
        "the player stands on the tunnel floor and does not return to the surface");
  check(step.feet.height < surface - 5.0, "the tunnel floor is far below the surface heightfield");
  check(step.headroom >= 1.6, "the 1.0 m drift has room for a 1.6 m eye height");
  check(near(step.eye.height - step.feet.height, 1.6, 1e-9), "the eye sits 1.6 m above the feet");

  // Side wall: a 5 m sideways move is clamped to the tube wall.
  const TunnelPlayerStep wall = stepTunnel(world, store, portals, player, 5.0, 0.0, 0.0);
  check(wall.insideTunnel && wall.hitWall, "moving sideways inside the drift hits the tunnel wall");
  const double lateral = world.distanceMeters(PlanetAnchor{ wall.feet.nx, wall.feet.ny, wall.feet.nz, 0 },
                                              PlanetAnchor{ node->nx, node->ny, node->nz, 0 });
  check(lateral <= node->radius - player.radius + 0.02, "the wall push keeps the player inside the drift bore");
  check(near(wall.feet.height, floorH, 1e-9), "the wall push keeps the player on the tunnel floor");

  // Roof: a player lifted into the ceiling is pushed down under the roof.
  TunnelPlayerState high = player;
  high.feet.height = floorH + 1.0;
  const TunnelPlayerStep roof = stepTunnel(world, store, portals, high, 0.0, 0.0, 0.0);
  check(roof.insideTunnel && roof.hitRoof, "the tunnel roof pushes the player down");
  check(roof.feet.height + player.eyeHeight <= ceilH + 1e-9, "the eye stays under the tunnel ceiling");
  check(roof.headroom >= 1.6 - 1e-9, "the 1.6 m eye still fits under the roof");

  // A player standing at the roof clamp stays inside on the next step (no fall back to the heightfield).
  TunnelPlayerState underRoof;
  underRoof.feet = roof.feet;
  underRoof.eyeHeight = 1.6;
  underRoof.radius = 0.35;
  const TunnelPlayerStep again = stepTunnel(world, store, portals, underRoof, 0.02, 0.0, 0.0);
  check(again.insideTunnel && near(again.feet.height, roof.feet.height, 1e-9),
        "the player under the roof stays in the tunnel space on the next step");

  // Outside every tunnel and portal cell the heightfield takes over again.
  const PlanetAnchor outside = offsetGround(world, p.hit.anchor, 12.0, 0.0);
  TunnelPlayerState free;
  free.feet = outside;
  const TunnelPlayerStep out = stepTunnel(world, store, portals, free, 0.1, 0.0, 0.0);
  check(!out.insideTunnel, "outside the tunnel and its portals the heightfield stays in charge");
  check(near(out.feet.height, outside.height, 1e-9), "outside the tunnel the feet height is unchanged by the tunnel");

  // A wider 2.0 m hall pushes the wall farther out than the 1.0 m drift.
  EditStore hallStore;
  const PlanetAnchor hallFace{ n.x, n.y, n.z, surface - 12.0 };
  const TunnelDigResult hallDig = mineTunnel(world, hallStore, hallFace, cx);
  check(hallDig.ok, "a drift deep in rock starts for the wide-hall collision check");
  widenTunnelNode(world, hallStore, hallDig.nodeId);  // 1.25
  widenTunnelNode(world, hallStore, hallDig.nodeId);  // 1.5
  widenTunnelNode(world, hallStore, hallDig.nodeId);  // 1.75
  const TunnelDigResult hallWide = widenTunnelNode(world, hallStore, hallDig.nodeId);  // 2.0
  check(hallWide.ok && hallWide.radius == 2.0 && !hallWide.caveIn, "the 2.0 m collision hall is built");
  const ExcavationRecord* hn = hallStore.findTunnelNodeById(hallDig.nodeId);
  if (hn != nullptr) {
    PortalMask none;
    TunnelPlayerState hp;
    hp.feet = PlanetAnchor{ hn->nx, hn->ny, hn->nz, hn->height - hn->radius };
    const TunnelPlayerStep wideWall = stepTunnel(world, hallStore, none, hp, 5.0, 0.0, 0.0);
    const double wideLateral = world.distanceMeters(PlanetAnchor{ wideWall.feet.nx, wideWall.feet.ny, wideWall.feet.nz, 0 },
                                                    PlanetAnchor{ hn->nx, hn->ny, hn->nz, 0 });
    check(wideWall.insideTunnel && wideWall.hitWall && wideLateral > 1.2 && wideLateral <= 2.0 - 0.35 + 0.02,
          "the 2.0 m hall lets the player stand farther from the axis than the 1.0 m drift");
    check(wideWall.headroom >= 3.9, "the 2.0 m hall has about 4.0 m of headroom");
  }
}

void testTunnelSaveFile() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the tunnel save check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);

  EditStore store;
  const PlanetAnchor face{ n.x, n.y, n.z, surface - 12.0 };
  const TunnelDigResult dig = mineTunnel(world, store, face, cx);
  check(dig.ok, "the saved drift is dug");
  if (!dig.ok) return;
  for (int i = 0; i < 4; i++) widenTunnelNode(world, store, dig.nodeId);  // 1.25 .. 2.0
  const ExcavationRecord* n0 = store.findTunnelNodeById(dig.nodeId);
  check(n0 != nullptr && n0->radius == 2.0 && n0->collapse == 0.0, "the saved hall is 2.0 m wide with no cave-in");
  if (n0 == nullptr) return;
  const TunnelDigResult dig2 = mineTunnel(world, store, PlanetAnchor{ n0->nx, n0->ny, n0->nz, n0->height }, cx);
  check(dig2.ok && dig2.radius == 2.0 && store.tunnelNodes(world).size() == 2,
        "the wider hall advances with its own 2.0 m radius");
  SupportBeam post;
  post.radius = 0.08;
  post.a = PlanetAnchor{ n0->nx, n0->ny, n0->nz, n0->height - n0->radius };
  post.b = PlanetAnchor{ n0->nx, n0->ny, n0->nz, n0->height + n0->radius + n0->collapse };
  check(store.addSupportBeam(world, post), "the saved support beam is stored");
  const double endA = post.a.height, endB = post.b.height, beamRadius = post.radius;

  const std::string path = "sandbox_tunnels_test.bin";
  std::string err;
  check(saveSandboxFile(path, world, store, &err), "the sandbox file saves the tunnel nodes and support beams");
  EditStore loaded;
  SandboxSaveStats stats;
  err.clear();
  check(loadSandboxFile(path, world, loaded, &stats, &err), "the sandbox file loads");
  check(stats.tunnels == 2 && stats.supports == 1, "the TUNN and SUPP sections keep every record");
  check(loaded.tunnelNodes(world).size() == 2 && loaded.supportBeamCount() == 1,
        "the loaded store holds both tunnel nodes and the beam");
  const ExcavationRecord* r0 =
      loaded.findTunnelNodeNear(world, PlanetAnchor{ n0->nx, n0->ny, n0->nz, n0->height }, 0.001);
  check(r0 != nullptr && r0->radius == 2.0 && r0->height == n0->height && r0->nx == n0->nx && r0->ny == n0->ny &&
            r0->nz == n0->nz && r0->collapse == n0->collapse && r0->ore == n0->ore &&
            r0->kind == static_cast<uint8_t>(ExcavationKind::Tunnel),
        "a loaded tunnel node keeps its double anchor, radius, collapse and kind");
  const SupportBeam* lb =
      loaded.findSupportBeamNear(world, PlanetAnchor{ n0->nx, n0->ny, n0->nz, 0.5 * (endA + endB) }, 0.05);
  check(lb != nullptr && lb->a.height == endA && lb->b.height == endB && lb->radius == beamRadius,
        "the loaded support beam keeps its double endpoints and radius");
  check(lb != nullptr && lb->a.nx == n0->nx && lb->b.nx == n0->nx, "the loaded beam keeps its planet anchor");

  // A file without TUNN or SUPP (an older sandbox file with an unknown section) loads with zero tunnels.
  const std::string oldPath = "sandbox_tunnels_old.bin";
  bool wrote = false;
  if (std::FILE* f = std::fopen(oldPath.c_str(), "wb")) {
    const uint8_t head[12] = { 'A', 'S', 'B', 'X', 1, 0, 0, 0, 1, 0, 0, 0 };
    const uint8_t sec[12] = { 'O', 'L', 'D', 'X', 4, 0, 0, 0, 0, 0, 0, 0 };
    wrote = std::fwrite(head, 1, 12, f) == 12 && std::fwrite(sec, 1, 12, f) == 12;
    std::fclose(f);
  }
  check(wrote, "an older sandbox file without tunnel sections is written");
  EditStore oldLoaded;
  SandboxSaveStats oldStats;
  check(loadSandboxFile(oldPath, world, oldLoaded, &oldStats, &err), "a file without TUNN or SUPP loads cleanly");
  check(oldStats.tunnels == 0 && oldStats.supports == 0 && oldStats.bulk == 0 && oldStats.logs == 0 &&
            oldStats.shafts == 0 && !oldStats.inventoryLoaded && oldLoaded.tunnelNodes(world).empty() &&
            oldLoaded.supportBeamCount() == 0,
        "a file without tunnel sections has no tunnels or beams");
  check(!loadSandboxFile("sandbox_tunnels_missing.bin", world, oldLoaded, &oldStats, &err),
        "a missing sandbox file fails to load");
  std::remove(path.c_str());
  std::remove(oldPath.c_str());
}

void testSandboxSaveFile() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the full sandbox save check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);

  EditStore store;
  const PlanetAnchor removedBase = offsetGround(world, p.hit.anchor, 0.0, 0.0);
  BulkEdit removed;
  removed.anchor = removedBase;
  removed.anchor.height = surface - 0.5;
  removed.material = Material::Dirt;
  removed.amount = 0.25;
  removed.kind = EditKind::Removed;
  check(store.addBulk(world, removed), "the removed-ground record is stored for the save check");
  const PlanetAnchor shardBase = offsetGround(world, p.hit.anchor, 2.0, 0.0);
  BulkEdit shards;
  shards.anchor = shardBase;
  shards.anchor.height = shardBase.height + 0.05;
  shards.material = Material::StoneShard;
  shards.amount = 0.0625;
  shards.kind = EditKind::Deposited;
  shards.loose = true;
  check(store.addBulk(world, shards), "the loose shard pile is stored for the save check");
  const PlanetAnchor depositBase = offsetGround(world, p.hit.anchor, 4.0, 1.0);
  BulkEdit deposit;
  deposit.anchor = depositBase;
  deposit.anchor.height = depositBase.height + 0.1;
  deposit.material = Material::Sand;
  deposit.amount = 0.5;
  deposit.kind = EditKind::Deposited;
  check(store.addBulk(world, deposit), "the deposited bulk record is stored for the save check");

  LogRecord log;
  log.a = offsetGround(world, p.hit.anchor, -2.0, 2.0);
  log.a.height += 0.3;
  log.b = offsetGround(world, p.hit.anchor, -1.0, 2.0);
  log.b.height += 0.3;
  log.length = world.distanceMeters(log.a, log.b);
  log.radius = 0.12;
  log.state = LogState::Static;
  check(store.addLog(world, log), "the static log is stored for the save check");

  const PlanetAnchor shaftBase = offsetGround(world, p.hit.anchor, 6.0, 0.0);
  ExcavationRecord shaft;
  shaft.nx = shaftBase.nx;
  shaft.ny = shaftBase.ny;
  shaft.nz = shaftBase.nz;
  shaft.depth = 4.0;
  shaft.radius = 0.8;
  shaft.kind = static_cast<uint8_t>(ExcavationKind::Shaft);
  check(store.addExcavation(world, shaft), "the shaft node is stored for the save check");

  ExcavationRecord tunnel;
  tunnel.nx = n.x;
  tunnel.ny = n.y;
  tunnel.nz = n.z;
  tunnel.height = surface - 6.0;
  tunnel.radius = 1.25;
  tunnel.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
  check(store.addTunnelNode(world, tunnel), "the tunnel node is stored for the save check");
  SupportBeam beam;
  beam.a = PlanetAnchor{ n.x, n.y, n.z, tunnel.height - 1.25 };
  beam.b = PlanetAnchor{ n.x, n.y, n.z, tunnel.height + 1.25 };
  beam.radius = 0.08;
  check(store.addSupportBeam(world, beam), "the support beam is stored for the save check");

  Inventory inv;
  check(inv.add(Material::Sand, 5) == 0, "the sand stack fits in the save inventory");
  check(inv.add(Material::Wood, 2) == 0, "the wood stack fits in the save inventory");
  check(inv.add(Material::CopperOre, 3) == 0, "the copper ore stack fits in the save inventory");
  check(inv.add(Material::Water, MaxStack + 12) == 0, "the water stacks fit in the save inventory");
  check(inv.select(2), "the save inventory selects hotbar slot 3");

  const std::string path = "sandbox_all_test.bin";
  std::string err;
  check(saveSandboxFile(path, world, store, inv, &err),
        "the full sandbox file saves inventory, bulk, logs and excavations");
  EditStore loaded;
  Inventory loadedInv;
  loadedInv.add(Material::Gravel, 1);
  SandboxSaveStats stats;
  check(loadSandboxFile(path, world, loaded, loadedInv, &stats, &err), "the full sandbox file loads");
  check(stats.inventoryLoaded && stats.inventoryStacks == 5, "the INVT section keeps all five inventory stacks");
  bool sameInv = loadedInv.selected() == inv.selected();
  for (int i = 0; i < InventorySlots; i++) {
    const ItemStack& a = inv.stack(i);
    const ItemStack& b = loadedInv.stack(i);
    if (a.material != b.material || a.count != b.count) sameInv = false;
  }
  check(sameInv && loadedInv.count(Material::Sand) == 5 && loadedInv.count(Material::Wood) == 2 &&
            loadedInv.count(Material::CopperOre) == 3 && loadedInv.count(Material::Water) == MaxStack + 12,
        "the loaded inventory keeps slot layout, counts, materials and hotbar slot");
  check(stats.bulk == 3 && stats.loose == 1 && stats.logs == 1 && stats.shafts == 1 && stats.tunnels == 1 &&
            stats.supports == 1,
        "the loaded file reports every saved record");
  const BulkEdit* lr = loaded.findBulkNear(world, removed.anchor, 0.01);
  check(lr != nullptr && lr->kind == EditKind::Removed && lr->material == Material::Dirt && lr->amount == 0.25 &&
            !lr->loose && lr->anchor.height == removed.anchor.height,
        "the removed-ground record keeps its double anchor, material and kind");
  const BulkEdit* ls = loaded.findBulkNear(world, shards.anchor, 0.01);
  check(ls != nullptr && ls->loose && ls->material == Material::StoneShard && ls->amount == 0.0625,
        "the loose shard pile keeps its loose flag and shard volume");
  const BulkEdit* ld = loaded.findBulkNear(world, deposit.anchor, 0.01);
  check(ld != nullptr && ld->kind == EditKind::Deposited && !ld->loose && ld->amount == 0.5 &&
            ld->material == Material::Sand,
        "the placed bulk record keeps its deposit kind and amount");
  const std::vector<LogRecord> llogs = loaded.logRecords(world);
  check(llogs.size() == 1 && llogs[0].state == LogState::Static && llogs[0].radius == 0.12 &&
            llogs[0].length == log.length && llogs[0].a.nx == log.a.nx && llogs[0].a.ny == log.a.ny &&
            llogs[0].a.nz == log.a.nz && llogs[0].a.height == log.a.height && llogs[0].b.height == log.b.height,
        "the static log keeps its double endpoints, length, radius and state");
  const ExcavationRecord probeShaft = shaft;
  const ExcavationRecord* lsh = loaded.findExcavationNear(world, probeShaft, 1e-6);
  check(lsh != nullptr && lsh->depth == 4.0 && lsh->radius == 0.8 &&
            lsh->kind == static_cast<uint8_t>(ExcavationKind::Shaft),
        "the shaft keeps its depth, radius and kind");
  const ExcavationRecord* lt =
      loaded.findTunnelNodeNear(world, PlanetAnchor{ tunnel.nx, tunnel.ny, tunnel.nz, tunnel.height }, 0.001);
  check(lt != nullptr && lt->radius == 1.25 && lt->height == tunnel.height &&
            lt->kind == static_cast<uint8_t>(ExcavationKind::Tunnel),
        "the tunnel node keeps its height over sea and radius");
  check(loaded.supportBeamCount() == 1, "the support beam is loaded with the other records");

  // A file saved without inventory has no INVT section and leaves an existing inventory unchanged.
  const std::string storeOnlyPath = "sandbox_store_only_test.bin";
  check(saveSandboxFile(storeOnlyPath, world, store, &err), "the store-only overload saves without an inventory");
  EditStore storeOnlyLoaded;
  Inventory untouched;
  untouched.add(Material::Sand, 7);
  SandboxSaveStats storeOnlyStats;
  check(loadSandboxFile(storeOnlyPath, world, storeOnlyLoaded, untouched, &storeOnlyStats, &err),
        "a file without INVT loads into an existing inventory");
  check(!storeOnlyStats.inventoryLoaded && untouched.count(Material::Sand) == 7 &&
            storeOnlyLoaded.bulkCount() == 3 && storeOnlyLoaded.logCount() == 1,
        "a file without INVT leaves the inventory unchanged and still loads other records");

  std::array<ItemStack, InventorySlots> bad{};
  bad[0] = ItemStack{ Material::Sand, MaxStack + 1 };
  check(!untouched.restore(bad, 0) && untouched.count(Material::Sand) == 7, "restore rejects a stack above MaxStack");
  bad[0] = ItemStack{ Material::None, 1 };
  check(!untouched.restore(bad, 0), "restore rejects Material::None with a count");
  bad = {};
  check(!untouched.restore(bad, HotbarSlots), "restore rejects a selected slot outside the hotbar");

  auto readFile = [](const std::string& file, std::vector<uint8_t>& out) {
    out.clear();
    FILE* f = std::fopen(file.c_str(), "rb");
    if (f == nullptr) return false;
    uint8_t buf[4096];
    std::size_t got = 0;
    while ((got = std::fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + got);
    std::fclose(f);
    return true;
  };
  auto writeFile = [](const std::string& file, const std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(file.c_str(), "wb");
    if (f == nullptr) return false;
    const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    std::fclose(f);
    return ok;
  };
  auto put32 = [](std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 0; i < 4; i++) b.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xff));
  };
  auto put64 = [](std::vector<uint8_t>& b, double v) {
    uint64_t bits = 0;
    std::memcpy(&bits, &v, 8);
    for (int i = 0; i < 8; i++) b.push_back(static_cast<uint8_t>((bits >> (8 * i)) & 0xff));
  };
  using SectionList = std::vector<std::pair<std::string, std::vector<uint8_t>>>;
  auto makeFile = [&](uint32_t version, const SectionList& secs) {
    std::vector<uint8_t> b;
    put32(b, 0x58425341u);
    put32(b, version);
    put32(b, static_cast<uint32_t>(secs.size()));
    for (const auto& s : secs) {
      for (char ch : s.first) b.push_back(static_cast<uint8_t>(ch));
      put32(b, static_cast<uint32_t>(s.second.size()));
      b.insert(b.end(), s.second.begin(), s.second.end());
    }
    return b;
  };
  auto loadFails = [&](const std::vector<uint8_t>& bytes, const std::string& file, const char* what) {
    check(writeFile(file, bytes), "a corrupt sandbox file is written for the test");
    EditStore cs;
    Inventory ci;
    ci.add(Material::Sand, 2);
    SandboxSaveStats st;
    std::string e;
    const bool ok = loadSandboxFile(file, world, cs, ci, &st, &e);
    check(!ok && !e.empty() && cs.bulkCount() == 0 && cs.logCount() == 0 && cs.excavationCount() == 0 &&
              cs.supportBeamCount() == 0 && ci.count(Material::Sand) == 2,
          what);
    std::remove(file.c_str());
  };

  std::vector<uint8_t> saved;
  check(readFile(path, saved) && saved.size() > 24, "the saved sandbox file can be read for version tests");
  std::vector<uint8_t> badVersion = saved;
  badVersion[4] = static_cast<uint8_t>(SandboxFileVersion + 1);
  badVersion[5] = badVersion[6] = badVersion[7] = 0;
  writeFile("sandbox_bad_version.bin", badVersion);
  EditStore vStore;
  Inventory vInv;
  SandboxSaveStats vStats;
  std::string vErr;
  check(!loadSandboxFile("sandbox_bad_version.bin", world, vStore, vInv, &vStats, &vErr) &&
            vErr.find("version") != std::string::npos && vStore.bulkCount() == 0,
        "a newer sandbox file version is rejected safely");
  std::remove("sandbox_bad_version.bin");
  std::vector<uint8_t> zeroVersion = saved;
  zeroVersion[4] = zeroVersion[5] = zeroVersion[6] = zeroVersion[7] = 0;
  writeFile("sandbox_zero_version.bin", zeroVersion);
  check(!loadSandboxFile("sandbox_zero_version.bin", world, vStore, vInv, &vStats, &vErr),
        "version 0 of the sandbox file is rejected");
  std::remove("sandbox_zero_version.bin");
  const SectionList noSections;
  const std::vector<uint8_t> oldEmpty = makeFile(1, noSections);
  writeFile("sandbox_v1_empty.bin", oldEmpty);
  EditStore v1Store;
  Inventory v1Inv;
  v1Inv.add(Material::Dirt, 3);
  SandboxSaveStats v1Stats;
  check(loadSandboxFile("sandbox_v1_empty.bin", world, v1Store, v1Inv, &v1Stats, &vErr) && !v1Stats.inventoryLoaded &&
            v1Stats.bulk == 0 && v1Inv.count(Material::Dirt) == 3,
        "a version 1 file without new sections loads cleanly and keeps the inventory");
  std::remove("sandbox_v1_empty.bin");

  std::vector<uint8_t> truncated = saved;
  truncated.resize(truncated.size() - 8);
  loadFails(truncated, "sandbox_truncated.bin", "a truncated sandbox file fails without changing records or inventory");
  std::vector<uint8_t> badMagic = saved;
  badMagic[0] = 'X';
  loadFails(badMagic, "sandbox_bad_magic.bin", "a wrong magic in the sandbox file fails safely");
  loadFails(std::vector<uint8_t>(8, 0), "sandbox_short_header.bin", "a short sandbox header fails safely");
  std::vector<uint8_t> overrun;
  put32(overrun, 0x58425341u);
  put32(overrun, SandboxFileVersion);
  put32(overrun, 1);
  for (char ch : std::string("BULK")) overrun.push_back(static_cast<uint8_t>(ch));
  put32(overrun, 100);
  loadFails(overrun, "sandbox_overrun.bin", "a section longer than the file fails safely");

  std::vector<uint8_t> badInv;
  put32(badInv, static_cast<uint32_t>(InventorySlots));
  put32(badInv, 0);
  for (int i = 0; i < InventorySlots; i++) {
    put32(badInv, static_cast<uint32_t>(Material::Sand));
    put32(badInv, i == 0 ? MaxStack + 1 : 0);
  }
  loadFails(makeFile(SandboxFileVersion, { { "INVT", badInv } }), "sandbox_bad_inv.bin",
            "a bad inventory record fails without changing records or inventory");

  std::vector<uint8_t> badBulk;
  put32(badBulk, 1);
  badBulk.push_back(0);
  badBulk.push_back(0);
  badBulk.push_back(0);
  badBulk.push_back(0);
  put32(badBulk, static_cast<uint32_t>(Material::Sand));
  put64(badBulk, 0.25);
  put64(badBulk, std::nan(""));
  put64(badBulk, 1.0);
  put64(badBulk, 0.0);
  put64(badBulk, 0.0);
  loadFails(makeFile(SandboxFileVersion, { { "BULK", badBulk } }), "sandbox_bad_bulk.bin",
            "a bad bulk record fails safely");

  std::vector<uint8_t> badLogs;
  put32(badLogs, 1);
  badLogs.push_back(0);
  badLogs.push_back(static_cast<uint8_t>(LogState::Loose));
  badLogs.push_back(0);
  badLogs.push_back(0);
  put64(badLogs, 0.1);
  put64(badLogs, 1.0);
  put64(badLogs, 1.0);
  put64(badLogs, 0.0);
  put64(badLogs, 0.0);
  put64(badLogs, 0.0);
  put64(badLogs, 0.0);
  put64(badLogs, 1.0);
  put64(badLogs, 0.0);
  put64(badLogs, 0.0);
  loadFails(makeFile(SandboxFileVersion, { { "LOGS", badLogs } }), "sandbox_bad_logs.bin",
            "a non-static log record fails safely");

  std::vector<uint8_t> badExcv;
  put32(badExcv, 1);
  badExcv.push_back(0);
  badExcv.push_back(0);
  badExcv.push_back(0);
  badExcv.push_back(0);
  put64(badExcv, 1.0);
  put64(badExcv, 0.0);
  put64(badExcv, 0.0);
  put64(badExcv, -1.0);
  put64(badExcv, 0.8);
  loadFails(makeFile(SandboxFileVersion, { { "EXCV", badExcv } }), "sandbox_bad_excv.bin",
            "a bad shaft record fails safely");

  std::vector<uint8_t> badTunn;
  put32(badTunn, 1);
  badTunn.push_back(0);
  badTunn.push_back(0);
  badTunn.push_back(0);
  badTunn.push_back(0);
  put64(badTunn, 1.0);
  put64(badTunn, 0.0);
  put64(badTunn, 0.0);
  put64(badTunn, 0.0);
  put64(badTunn, std::nan(""));
  put64(badTunn, 0.0);
  loadFails(makeFile(SandboxFileVersion, { { "TUNN", badTunn } }), "sandbox_bad_tunn.bin",
            "a bad tunnel record fails safely");

  std::remove(path.c_str());
  std::remove(storeOnlyPath.c_str());
}

void testTunnelMesh() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the tunnel mesh check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0;
  const double surface = world.groundHeight(flat);
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);

  EditStore store;
  const uint32_t rev0 = store.revision();
  const PlanetAnchor face{ n.x, n.y, n.z, surface - 10.0 };
  const TunnelDigResult d0 = mineTunnel(world, store, face, cx);
  const TunnelDigResult d1 = d0.ok ? mineTunnel(world, store, d0.face, cx) : TunnelDigResult{};
  check(d0.ok && d1.ok, "a two-node drift is dug for the tunnel mesh");
  if (!(d0.ok && d1.ok)) return;
  const uint32_t revDug = store.revision();
  check(revDug > rev0, "the store revision changes when tunnel nodes are added");
  const ExcavationRecord* a = store.findTunnelNodeById(d0.nodeId);
  const ExcavationRecord* b = store.findTunnelNodeById(d1.nodeId);
  if (a == nullptr || b == nullptr) {
    check(false, "the mesh drift nodes exist");
    return;
  }
  const uint64_t chart = world.chartOf(PlanetAnchor{ a->nx, a->ny, a->nz, a->height }).id;

  const uint64_t sig0 = tunnelMeshSignature(world, store, chart);
  TunnelMesh mesh;
  buildTunnelMesh(world, store, chart, mesh);
  check(mesh.signature == sig0 && mesh.nodes == 2 && mesh.segments == 1 && !mesh.truncated,
        "two connected drift nodes build one ring segment");
  check(mesh.groups.size() == 1 && mesh.rebuiltGroups == 1 && mesh.keptGroups == 0,
        "the first build creates the one tunnel group");
  check(mesh.vertices.size() == TunnelMeshVerticesPerSegment && mesh.vertices.size() <= MaxTunnelMeshVertices,
        "the tunnel mesh stays inside its vertex budget");
  check(mesh.vertices[0].y > surface - 12.0 && mesh.vertices[0].y < surface - 8.0,
        "the mesh ring sits at the node centreline height, not at the surface heightfield");

  // Every vertex uses a node's own radius, its normal points to the centreline, and its colour matches sampleAt there.
  const LocalPoint la = world.toLocal(PlanetAnchor{ a->nx, a->ny, a->nz, a->height });
  const LocalPoint lb = world.toLocal(PlanetAnchor{ b->nx, b->ny, b->nz, b->height });
  const ChartFrame cf = world.chartOf(PlanetAnchor{ a->nx, a->ny, a->nz, a->height });
  bool inward = true, radiusOk = true, colourOk = true;
  for (const TunnelMeshVertex& v : mesh.vertices) {
    const double da = std::sqrt((v.x - la.x) * (v.x - la.x) + (v.y - a->height) * (v.y - a->height) +
                                (v.z - la.z) * (v.z - la.z));
    const double db = std::sqrt((v.x - lb.x) * (v.x - lb.x) + (v.y - b->height) * (v.y - b->height) +
                                (v.z - lb.z) * (v.z - lb.z));
    const double cx0 = da <= db ? la.x : lb.x, cy0 = da <= db ? a->height : b->height, cz0 = da <= db ? la.z : lb.z;
    const double r0 = da <= db ? a->radius : b->radius, d0r = da <= db ? da : db;
    if (!near(d0r, r0, 1e-6)) radiusOk = false;
    if (!(v.nx * (v.x - cx0) + v.ny * (v.y - cy0) + v.nz * (v.z - cz0) < 0.0f)) inward = false;
  }
  check(radiusOk, "each mesh ring uses its node's own radius");
  check(inward, "all tunnel mesh normals point inward towards the centreline");
  const TunnelMeshVertex& v0 = mesh.vertices[0];
  const PlanetAnchor va = world.anchorAt(cf, v0.x, v0.z, v0.y);
  PlanetAnchor vflat = va;
  vflat.height = 0.0;
  const double depth = std::max(0.0, world.groundHeight(vflat) - v0.y);
  const double vn = std::sqrt(va.nx * va.nx + va.ny * va.ny + va.nz * va.nz);
  float rgb[3] = {};
  tunnelColour(sampleAt(world, D3{ va.nx / vn, va.ny / vn, va.nz / vn }, depth), rgb);
  colourOk = near(v0.r, rgb[0], 1e-5) && near(v0.g, rgb[1], 1e-5) && near(v0.b, rgb[2], 1e-5);
  check(colourOk, "tunnel mesh vertex colours come from sampleAt strata and ore");

  // The draw distance check uses the node centres: inside about 80 m the tunnel is drawn, farther it is skipped.
  check(mesh.nodeCenters.size() == 2, "the mesh keeps the centre of every tunnel node for the draw range check");
  const TunnelMeshNode& cn = mesh.nodeCenters[0];
  check(tunnelMeshNear(mesh, cn.x, cn.height - 1.6, cn.z, TunnelDrawRange),
        "a tunnel node inside the 80 m draw range keeps the tunnel draw on");
  check(tunnelMeshNear(mesh, cn.x + TunnelDrawRange + cn.radius - 1.0, cn.height, cn.z, TunnelDrawRange),
        "a tunnel node just inside the 80 m draw range is drawn");
  check(!tunnelMeshNear(mesh, cn.x + TunnelDrawRange + cn.radius + 1.0, cn.height, cn.z, TunnelDrawRange),
        "no tunnel node within 80 m skips the tunnel draw");
  TunnelMesh emptyMesh;
  check(!tunnelMeshNear(emptyMesh, 0.0, 0.0, 0.0), "an empty tunnel mesh is never drawn");

  // A normal that points away from the centreline is flipped; one that already points inward is kept.
  TunnelMeshVertex flipTest;
  flipTest.x = 2.0;
  flipTest.nx = 1.0f;
  flipTest.ny = flipTest.nz = 0.0f;
  const bool flipped = flipNormalTowardCenterline(flipTest, 0.0, 0.0, 0.0);
  check(flipped && flipTest.nx == -1.0f, "a normal that points away from the centreline is flipped towards it");
  check(!flipNormalTowardCenterline(flipTest, 0.0, 0.0, 0.0) && flipTest.nx == -1.0f,
        "a normal that already points to the centreline is kept");

  // An unchanged group keeps its cached geometry: no rebuild.
  updateTunnelMesh(world, store, chart, mesh);
  check(mesh.rebuiltGroups == 0 && mesh.keptGroups == 1 && mesh.groups.size() == 1,
        "an unchanged tunnel group keeps its cached mesh and is not rebuilt");

  // Signature is stable without a change and moves when the node changes; a widening rebuilds with the wider ring.
  check(tunnelMeshSignature(world, store, chart) == sig0, "the tunnel mesh signature is stable without a node change");
  const uint32_t revBeforeWide = store.revision();
  const TunnelDigResult wide = widenTunnelNode(world, store, d0.nodeId);
  check(wide.ok, "a drift node widens for the mesh check");
  check(store.revision() > revBeforeWide, "the store revision changes when a tunnel node is widened");
  const uint64_t groupSigBefore = mesh.groups.empty() ? 0 : mesh.groups[0].signature;
  updateTunnelMesh(world, store, chart, mesh);
  check(mesh.signature != sig0 && mesh.nodes == 2 && mesh.rebuiltGroups == 1 && mesh.keptGroups == 0 && !mesh.groups.empty() &&
            mesh.groups[0].signature != groupSigBefore,
        "widening a node rebuilds just its tunnel group");
  const ExcavationRecord* aw = store.findTunnelNodeById(d0.nodeId);
  const ExcavationRecord* bw = store.findTunnelNodeById(d1.nodeId);
  bool wideRadius = aw != nullptr && bw != nullptr;
  if (aw != nullptr && bw != nullptr) {
    for (const TunnelMeshVertex& v : mesh.vertices) {
      const double dA = std::sqrt((v.x - la.x) * (v.x - la.x) + (v.y - aw->height) * (v.y - aw->height) +
                                  (v.z - la.z) * (v.z - la.z));
      const double dB = std::sqrt((v.x - lb.x) * (v.x - lb.x) + (v.y - bw->height) * (v.y - bw->height) +
                                  (v.z - lb.z) * (v.z - lb.z));
      const double want = dA <= dB ? aw->radius : bw->radius, got = dA <= dB ? dA : dB;
      if (!near(got, want, 1e-6)) wideRadius = false;
    }
  }
  check(wideRadius, "the rebuilt mesh uses each node's own new radius");
  // Two drifts far apart in the same chart form two groups; changing one rebuilds only that group.
  EditStore twoStore;
  const TunnelDigResult a0 = mineTunnel(world, twoStore, face, cx);
  const TunnelDigResult a1 = a0.ok ? mineTunnel(world, twoStore, a0.face, cx) : TunnelDigResult{};
  double bx = la.x + 1.5;
  PlanetAnchor faceB = world.anchorAt(cf, bx, la.z, surface - 10.0);
  if (world.chartOf(faceB).id != chart) {
    bx = la.x - 1.5;
    faceB = world.anchorAt(cf, bx, la.z, surface - 10.0);
  }
  const TunnelDigResult b0 = mineTunnel(world, twoStore, faceB, cx);
  const TunnelDigResult b1 = b0.ok ? mineTunnel(world, twoStore, b0.face, cx) : TunnelDigResult{};
  check(world.chartOf(faceB).id == chart && a0.ok && a1.ok && b0.ok && b1.ok,
        "two separate drifts are dug in one chart for the dirty-group check");
  if (world.chartOf(faceB).id == chart && a0.ok && a1.ok && b0.ok && b1.ok) {
    TunnelMesh two;
    updateTunnelMesh(world, twoStore, chart, two);
    check(two.groups.size() == 2 && two.rebuiltGroups == 2 && two.keptGroups == 0 && two.segments == 2 &&
              two.vertices.size() == 2 * TunnelMeshVerticesPerSegment,
          "two separate drifts form two tunnel groups");
    const uint64_t keyA = a0.nodeId < a1.nodeId ? a0.nodeId : a1.nodeId;
    const uint64_t keyB = b0.nodeId < b1.nodeId ? b0.nodeId : b1.nodeId;
    uint64_t sigA = 0, sigB = 0;
    std::vector<TunnelMeshVertex> beforeB;
    for (const TunnelMeshGroup& g : two.groups) {
      if (g.key == keyA) sigA = g.signature;
      if (g.key == keyB) {
        sigB = g.signature;
        beforeB = g.vertices;
      }
    }
    check(keyA != keyB && sigA != 0 && sigB != 0 && beforeB.size() == TunnelMeshVerticesPerSegment,
          "each tunnel group has its own key and cached geometry");
    const TunnelDigResult growA = widenTunnelNode(world, twoStore, a0.nodeId);
    updateTunnelMesh(world, twoStore, chart, two);
    uint64_t sigAAfter = 0, sigBAfter = 0;
    bool sameB = false, sameVertsB = false;
    for (const TunnelMeshGroup& g : two.groups) {
      if (g.key == keyA) sigAAfter = g.signature;
      if (g.key == keyB) {
        sigBAfter = g.signature;
        sameB = g.vertices.size() == beforeB.size();
        sameVertsB = sameB && std::equal(g.vertices.begin(), g.vertices.end(), beforeB.begin(),
                                         [](const TunnelMeshVertex& x, const TunnelMeshVertex& y) {
                                           return x.x == y.x && x.y == y.y && x.z == y.z && x.nx == y.nx && x.ny == y.ny &&
                                                  x.nz == y.nz && x.r == y.r && x.g == y.g && x.b == y.b;
                                         });
      }
    }
    check(growA.ok && two.groups.size() == 2 && two.rebuiltGroups == 1 && two.keptGroups == 1,
          "changing one drift rebuilds only its own tunnel group");
    check(sigAAfter != sigA && sigBAfter == sigB && sameVertsB,
          "the unchanged tunnel group keeps its signature and cached vertices");
    updateTunnelMesh(world, twoStore, chart, two);
    check(two.rebuiltGroups == 0 && two.keptGroups == 2, "a second update with no change rebuilds no tunnel group");
  }
  TunnelMesh none;
  buildTunnelMesh(world, store, chart + 12345, none);
  check(none.vertices.empty() && none.nodes == 0, "another chart has no tunnel mesh");
}

bool sameCaveFeature(const sandbox::CaveFeature& a, const sandbox::CaveFeature& b) {
  return a.key == b.key && a.seed == b.seed && a.type == b.type && a.n.x == b.n.x && a.n.y == b.n.y &&
         a.n.z == b.n.z && a.depth == b.depth && a.radius == b.radius && a.length == b.length &&
         a.pillarRadius == b.pillarRadius && a.hasMouth == b.hasMouth;
}

bool sameMeshVertex(const sandbox::TunnelMeshVertex& a, const sandbox::TunnelMeshVertex& b) {
  return a.x == b.x && a.y == b.y && a.z == b.z && a.nx == b.nx && a.ny == b.ny && a.nz == b.nz && a.r == b.r &&
         a.g == b.g && a.b == b.b;
}

sandbox::ExcavationRecord syntheticNaturalNode(const sandbox::WorldAdapter& world, const sandbox::ChartFrame& chart,
                                               double x, double z, double height, double depth, double radius,
                                               uint64_t sampleIndex, uint64_t featureTag = 0x1234567ull) {
  using namespace sandbox;
  ExcavationRecord r;
  r.id = CaveVirtualIdBit | ((featureTag & ((1ull << 51) - 1ull)) << 12) | (sampleIndex & 0xfffu);
  r.body = static_cast<uint8_t>(world.body());
  const PlanetAnchor a = world.anchorAt(chart, x, z, height);
  r.nx = a.nx;
  r.ny = a.ny;
  r.nz = a.nz;
  r.depth = depth;
  r.height = height;
  r.radius = radius;
  r.revision = 1;
  r.collapse = 0.0;
  r.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
  const double len = std::sqrt(a.nx * a.nx + a.ny * a.ny + a.nz * a.nz);
  r.ore = static_cast<uint8_t>(sampleAt(world, D3{a.nx / len, a.ny / len, a.nz / len}, depth).ore);
  return r;
}

bool sameCaveNode(const sandbox::ExcavationRecord& a, const sandbox::ExcavationRecord& b) {
  return a.id == b.id && a.body == b.body && a.nx == b.nx && a.ny == b.ny && a.nz == b.nz && a.depth == b.depth &&
         a.radius == b.radius && a.revision == b.revision && a.height == b.height && a.collapse == b.collapse &&
         a.kind == b.kind && a.ore == b.ore;
}

void testCaveGeneratorDescriptors() {
  using namespace sandbox;
  RadiusWorld large(600000.0, 0), small(120000.0, 0), moon0(31700.0, 0), moon1(31700.0, 1);

  bool deterministic = true, typeMatches = true, rangesOk = true, keysOk = true;
  bool seen[3] = {};
  CaveFeature probe;
  bool haveProbe = false;
  for (int j = 0; j < 5; j++) {
    for (int i = 0; i < 14; i++) {
      for (int band = 0; band < static_cast<int>(CaveDepthBands); band++) {
        const CaveFeatureKey key{ 0, 8140 + i, 8170 + j, band };
        CaveFeature f, again;
        if (!caveFeatureInCell(large, key, f)) continue;
        if (!caveFeatureInCell(large, key, again) || !sameCaveFeature(f, again)) deterministic = false;
        if (f.key != key) keysOk = false;
        if (cavePassageTypeAt(large, f.n, f.depth) != f.type) typeMatches = false;
        const int ti = static_cast<int>(f.type);
        if (ti >= 0 && ti < 3) seen[ti] = true;
        if (f.type == CavePassageType::Fissure) {
          if (f.radius < 1.0 - 1e-12 || f.radius > 1.25 + 1e-12 || f.length < 18.0 - 1e-9 || f.length > 32.0 + 1e-9)
            rangesOk = false;
        } else if (f.type == CavePassageType::Conduit) {
          if (f.radius < 1.25 - 1e-12 || f.radius > 1.80 + 1e-12 || f.length < 24.0 - 1e-9 ||
              f.length > 46.0 + 1e-9)
            rangesOk = false;
        } else {
          if (f.radius < 1.80 - 1e-12 || f.radius > 2.50 + 1e-12 || !(f.pillarRadius > 0.0) || !(f.length > 0.0))
            rangesOk = false;
        }
        if (!haveProbe) {
          probe = f;
          haveProbe = true;
          CaveFeature byDirection;
          if (!caveFeatureAt(large, f.n, f.depth, byDirection) || !sameCaveFeature(f, byDirection))
            deterministic = false;
        }
      }
    }
  }
  check(haveProbe, "the angular cave cells carry generated natural cave features");
  check(deterministic && typeMatches && keysOk, "cave features are deterministic and use the strata passage blend");
  check(seen[0] && seen[1] && seen[2], "fissures, conduits and dissolution chambers all appear");
  check(rangesOk, "each cave family uses its radius and length range and chambers keep a pillar radius");

  // A feature retained on the 31.7 km moon must also exist at 120 km and 600 km, with the same descriptor.
  bool gotMoon = false, invariant = true, moonBodyOk = false;
  CaveFeature moonFeature;
  for (int j = 8168; j <= 8216 && !gotMoon; j++) {
    for (int i = 8168; i <= 8216 && !gotMoon; i++) {
      for (int band = 0; band < static_cast<int>(CaveDepthBands) && !gotMoon; band++) {
        const CaveFeatureKey key{ 0, i, j, band };
        CaveFeature f;
        if (!caveFeatureInCell(moon0, key, f)) continue;
        gotMoon = true;
        moonFeature = f;
        CaveFeature atLarge, atSmall;
        if (!caveFeatureInCell(large, key, atLarge) || !sameCaveFeature(f, atLarge)) invariant = false;
        if (!caveFeatureInCell(small, key, atSmall) || !sameCaveFeature(f, atSmall)) invariant = false;
      }
    }
  }
  check(gotMoon, "the moon radius generates natural cave features");
  check(invariant, "a cave feature keeps its descriptor across 120 km, 600 km and moon radii");
  if (gotMoon) {
    check(moonFeature.depth >= CaveMinDepth && moonFeature.depth < CaveMaxDepth &&
              moonFeature.key.depthBand >= 0 && moonFeature.key.depthBand < static_cast<int>(CaveDepthBands),
          "a cave feature sits inside its depth band");
  }

  bool gotMoonBody = false;
  for (int j = 8168; j <= 8216 && !gotMoonBody; j++) {
    for (int i = 8168; i <= 8216 && !gotMoonBody; i++) {
      for (int band = 0; band < static_cast<int>(CaveDepthBands) && !gotMoonBody; band++) {
        CaveFeature f;
        if (caveFeatureInCell(moon1, CaveFeatureKey{ 0, i, j, band }, f)) {
          gotMoonBody = cavePassageTypeAt(moon1, f.n, f.depth) == f.type &&
                        f.radius >= 1.0 - 1e-12 && f.radius <= 2.50 + 1e-12;
          if (gotMoonBody) break;
        }
      }
    }
  }
  check(gotMoonBody, "natural caves also generate deterministically on the moon body");
}

void testCaveStreamCache() {
  using namespace sandbox;
  RadiusWorld world(600000.0, 0);
  CaveFeature chosen;
  bool found = false;
  for (int dj = 0; dj < 12 && !found; dj++) {
    for (int di = 0; di < 12 && !found; di++) {
      for (int band = 0; band < static_cast<int>(CaveDepthBands) && !found; band++) {
        CaveFeature f;
        if (!caveFeatureInCell(world, CaveFeatureKey{ 0, 8186 + di, 8186 + dj, band }, f)) continue;
        if (f.type == CavePassageType::Chamber) continue;  // its loop does not cross the anchor at radius zero
        chosen = f;
        found = true;
      }
    }
  }
  check(found, "a fissure or conduit feature is found near the test direction");
  if (!found) return;

  const PlanetAnchor viewer{ chosen.n.x, chosen.n.y, chosen.n.z, -chosen.depth };  // RadiusWorld ground is 0
  const PlanetAnchor viewerFlat{ viewer.nx, viewer.ny, viewer.nz, 0.0 };
  CaveStreamCache cache;
  cache.update(world, viewer);
  const std::vector<ExcavationRecord>& nodes = cache.nodes();
  check(!nodes.empty() && cache.stats().nodes == nodes.size() &&
            cache.stats().featuresLoaded == cache.features().size() && cache.stats().featuresLoaded > 0 &&
            cache.stats().featuresFound >= cache.stats().featuresLoaded && cache.stats().cellsProbed > 0 &&
            cache.stats().slotsTested > 0,
        "the streamed cave cache materialises only the active bubble features");
  bool chosenLoaded = false;
  for (const CaveFeature& f : cache.features())
    if (sameCaveFeature(f, chosen)) chosenLoaded = true;
  check(chosenLoaded, "the anchor feature is loaded into the cache descriptor list");

  bool inBubble = true, fieldsOk = true, idsOk = true, depthsOk = true;
  std::vector<uint64_t> ids;
  ids.reserve(nodes.size());
  for (const ExcavationRecord& n : nodes) {
    const PlanetAnchor flat{ n.nx, n.ny, n.nz, 0.0 };
    const double across = world.distanceMeters(viewerFlat, flat);
    const double dist = std::hypot(across, viewer.height - n.height);
    if (!(dist <= CaveActiveRadius + 1e-6)) inBubble = false;
    if ((n.id & CaveVirtualIdBit) == 0 || n.id == 0) idsOk = false;
    if (n.body != 0 || n.kind != static_cast<uint8_t>(ExcavationKind::Tunnel) || n.collapse != 0.0 ||
        n.radius < 1.0 - 1e-9 || n.radius > 2.50 + 1e-9)
      fieldsOk = false;
    if (!(n.depth > 0.0) || !near(n.height, -n.depth, 1e-9)) depthsOk = false;
    ids.push_back(n.id);
  }
  std::sort(ids.begin(), ids.end());
  check(std::adjacent_find(ids.begin(), ids.end()) == ids.end() && idsOk, "virtual cave node ids are set and unique");
  check(inBubble, "every cached natural cave node centre lies inside the 80 m active bubble");
  check(fieldsOk && depthsOk, "cached cave nodes are tunnel records with positive depth and family radii");

  // Nodes are sorted by virtual id, whose high bits identify a feature and low bits keep the sample order.
  // At least one complete resampled chain (the chosen anchor feature) keeps consecutive nodes inside link reach.
  std::size_t bestChain = 0;
  bool bestSequential = false, bestLinked = false;
  for (std::size_t start = 0; start < nodes.size();) {
    const uint64_t group = nodes[start].id >> 12;
    std::size_t end = start + 1;
    while (end < nodes.size() && (nodes[end].id >> 12) == group) end++;
    if (end - start > bestChain) {
      bestChain = end - start;
      bestSequential = true;
      bestLinked = true;
      for (std::size_t k = start + 1; k < end; k++) {
        if ((nodes[k].id & 0xfffu) != (nodes[k - 1].id & 0xfffu) + 1u) bestSequential = false;
        const ExcavationRecord& a = nodes[k - 1];
        const ExcavationRecord& b = nodes[k];
        const double dAcross = world.distanceMeters(PlanetAnchor{ a.nx, a.ny, a.nz, 0.0 },
                                                    PlanetAnchor{ b.nx, b.ny, b.nz, 0.0 });
        const double d3 = std::sqrt(dAcross * dAcross + (a.height - b.height) * (a.height - b.height));
        const double reach = std::max(0.30, 0.25 * (a.radius + b.radius));
        if (d3 > reach + 1e-9) bestLinked = false;
      }
    }
    start = end;
  }
  check(bestChain >= 10 && bestSequential && bestLinked,
        "consecutive resampled cave nodes stay close enough to link into tunnel chains");

  CaveStreamCache repeat;
  repeat.update(world, viewer);
  bool sameNodes = repeat.nodes().size() == nodes.size() && repeat.features().size() == cache.features().size();
  if (sameNodes) {
    for (std::size_t i = 0; i < nodes.size() && sameNodes; i++)
      if (!sameCaveNode(nodes[i], repeat.nodes()[i])) sameNodes = false;
    for (std::size_t i = 0; i < cache.features().size() && sameNodes; i++)
      if (!sameCaveFeature(cache.features()[i], repeat.features()[i])) sameNodes = false;
  }
  check(sameNodes, "streaming the same viewer twice gives identical cave nodes and features");

  CaveStreamCache tight;
  tight.update(world, viewer, 6.0);
  bool tightInside = !tight.nodes().empty() && tight.nodes().size() < nodes.size();
  for (const ExcavationRecord& n : tight.nodes()) {
    const double across = world.distanceMeters(viewerFlat, PlanetAnchor{ n.nx, n.ny, n.nz, 0.0 });
    if (!(std::hypot(across, viewer.height - n.height) <= 6.0 + 1e-6)) tightInside = false;
  }
  check(tightInside, "a smaller active radius keeps a strict in-bubble subset of the cave nodes");

  const PlanetAnchor farViewer{ -chosen.n.x, -chosen.n.y, -chosen.n.z, -chosen.depth };
  const PlanetAnchor farFlat{ farViewer.nx, farViewer.ny, farViewer.nz, 0.0 };
  cache.update(world, farViewer);
  bool farInside = true, oldGone = true;
  for (const ExcavationRecord& n : cache.nodes()) {
    const double across = world.distanceMeters(farFlat, PlanetAnchor{ n.nx, n.ny, n.nz, 0.0 });
    if (!(std::hypot(across, farViewer.height - n.height) <= CaveActiveRadius + 1e-6)) farInside = false;
    if (std::binary_search(ids.begin(), ids.end(), n.id)) oldGone = false;
  }
  check(farInside && oldGone, "moving the viewer unloads the old bubble and keeps only the new active nodes");

  cache.clear();
  check(cache.empty() && cache.nodes().empty() && cache.features().empty() && cache.stats().nodes == 0,
        "clearing the streamed cave cache drops all active nodes");

  // Natural cave nodes never enter EditStore or the sandbox save file: an empty store saves the same bytes
  // before and after streaming a non-empty cave bubble.
  EditStore store;
  const std::string pathA = "sandbox_caves_empty_a.bin", pathB = "sandbox_caves_empty_b.bin";
  std::string err;
  check(saveSandboxFile(pathA, world, store, &err), "the empty sandbox file saves before cave streaming");
  cache.update(world, viewer);
  check(!cache.empty() && store.excavationCount() == 0 && store.tunnelNodes(world).empty() && store.revision() == 0,
        "streaming natural caves never writes nodes into EditStore");
  check(saveSandboxFile(pathB, world, store, &err), "the sandbox file saves after cave streaming");
  auto bytesOf = [](const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  const std::string bytesA = bytesOf(pathA), bytesB = bytesOf(pathB);
  check(!bytesA.empty() && bytesA == bytesB, "untouched natural caves add zero bytes to the sandbox save file");
  std::remove(pathA.c_str());
  std::remove(pathB.c_str());
}

void testCaveWallShapeAndOres() {
  using namespace sandbox;
  const double pi = 3.14159265358979323846;
  bool finiteOk = true, boundsOk = true;
  const RockType rocks[4] = { RockType::Sedimentary, RockType::Metamorphic, RockType::Igneous, RockType::DeepBasalt };
  for (uint64_t h = 1; h <= 8; h++) {
    for (RockType rock : rocks) {
      for (int s = 0; s < TunnelMeshSides; s++) {
        const double a = 2.0 * pi * s / TunnelMeshSides;
        const double sc = naturalCaveWallScale(rock, a, s, TunnelMeshSides, h * 0x9e3779b97f4a7c15ull);
        if (!std::isfinite(sc)) finiteOk = false;
        if (sc < 0.70 - 1e-12 || sc > 1.30 + 1e-12) boundsOk = false;
      }
    }
  }
  check(finiteOk && boundsOk, "natural cave wall modulation stays finite and bounded inside its ring band");

  // Sedimentary: vertical extremes flatten and stepped ledges jump around the ring.
  const uint64_t sh = 0x243f6a8885a308d3ull;
  const double sedTop = naturalCaveWallScale(RockType::Sedimentary, pi * 0.5, 2, 10, sh);
  const double sedSide = naturalCaveWallScale(RockType::Sedimentary, 0.0, 0, 10, sh);
  check(sedTop < sedSide - 0.03, "sedimentary cave rings flatten ceilings and floors into bedded walls");
  bool sedStep = false;
  double prevSed = naturalCaveWallScale(RockType::Sedimentary, 0.0, 0, 10, sh);
  for (int i = 1; i < 360; i++) {
    const double cur = naturalCaveWallScale(RockType::Sedimentary, 2.0 * pi * i / 360.0, i % 10, 10, sh);
    if (std::fabs(cur - prevSed) > 0.03) sedStep = true;
    prevSed = cur;
  }
  check(sedStep, "sedimentary ledges step discretely around the ring");

  // Metamorphic: tilted angular slots are symmetric under a half turn and depend on the tilt axis.
  bool metaSym = true, metaVaries = false, metaTilted = false;
  for (uint64_t h = 1; h <= 8; h++) {
    const double m0 = naturalCaveWallScale(RockType::Metamorphic, 0.0, 0, 10, h);
    const double m90 = naturalCaveWallScale(RockType::Metamorphic, pi * 0.5, 2, 10, h);
    if (std::fabs(m0 - m90) > 0.05) metaTilted = true;
    double lo = 2.0, hi = -1.0;
    for (int i = 0; i < 120; i++) {
      const double a = 2.0 * pi * i / 120.0;
      const double v = naturalCaveWallScale(RockType::Metamorphic, a, i % 10, 10, h);
      const double vHalf = naturalCaveWallScale(RockType::Metamorphic, a + pi, (i + 60) % 10, 10, h);
      if (std::fabs(v - vHalf) > 1e-9) metaSym = false;
      lo = std::min(lo, v);
      hi = std::max(hi, v);
    }
    if (hi - lo > 0.25) metaVaries = true;
  }
  check(metaSym && metaVaries && metaTilted,
        "metamorphic cave rings cut a tilted faceted slot that repeats across opposite walls");

  // Igneous and deep basalt: rough blocky walls and a domed ceiling.
  double topAvg = 0.0, bottomAvg = 0.0;
  int topN = 0, bottomN = 0;
  bool rough = true;
  for (uint64_t h = 1; h <= 48; h++) {
    double side[10];
    for (int s = 0; s < 10; s++) {
      const double a = 2.0 * pi * s / 10.0;
      const double sc = naturalCaveWallScale(RockType::Igneous, a, s, 10, h * 0x9e3779b97f4a7c15ull);
      side[s] = sc;
      if (std::sin(a) > 0.55) {
        topAvg += sc;
        topN++;
      } else if (std::sin(a) < -0.55) {
        bottomAvg += sc;
        bottomN++;
      }
    }
    if (std::fabs(side[0] - side[1]) < 0.01 && std::fabs(side[1] - side[2]) < 0.01) rough = false;
  }
  check(topN > 0 && bottomN > 0 && topAvg / topN > bottomAvg / bottomN + 0.03,
        "igneous cave rings dome the ceiling above the floor");
  check(rough, "igneous cave rings have rough blocky wall facets");
  double dbTop = 0.0, dbBottom = 0.0;
  for (uint64_t h = 1; h <= 48; h++) {
    for (int s = 0; s < 10; s++) {
      const double a = 2.0 * pi * s / 10.0;
      const double sc = naturalCaveWallScale(RockType::DeepBasalt, a, s, 10, h * 0x9e3779b97f4a7c15ull);
      if (std::sin(a) > 0.55) dbTop += sc;
      else if (std::sin(a) < -0.55) dbBottom += sc;
    }
  }
  const double topCount = 48.0 * 3.0;
  check(dbTop / topCount > dbBottom / topCount + 0.03, "deep basalt cave rings keep domed cooling-pocket walls");

  // Natural cave mesh: modulation only on natural ids, sampled ore colours on the modulated wall.
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the natural cave wall mesh check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0.0;
  const double surface = world.groundHeight(flat);
  const double height = surface - 5.0;
  const PlanetAnchor anchor{ n.x, n.y, n.z, height };
  const ChartFrame chart = world.chartOf(anchor);
  const LocalPoint local = world.toLocal(anchor);
  std::vector<ExcavationRecord> extras;
  extras.push_back(syntheticNaturalNode(world, chart, local.x, local.z, height, 5.0, 1.5, 0));
  extras.push_back(syntheticNaturalNode(world, chart, local.x + 0.42, local.z, height, 5.0, 1.5, 1));
  EditStore empty;
  TunnelMesh naturalMesh;
  buildTunnelMesh(world, empty, extras, chart.id, naturalMesh);
  check(naturalMesh.nodes == 2 && naturalMesh.segments == 1 && naturalMesh.groups.size() == 1 &&
            naturalMesh.vertices.size() == TunnelMeshVerticesPerSegment,
        "two linked cache-only cave nodes build a natural cave mesh segment");
  check(naturalMesh.signature == tunnelMeshSignature(world, empty, extras, chart.id) && !naturalMesh.truncated,
        "the natural cave mesh signature covers cache-only nodes without touching the store");
  check(empty.excavationCount() == 0 && empty.tunnelNodes(world).empty() && empty.revision() == 0,
        "building a natural cave mesh writes nothing to EditStore");

  const LocalPoint la = world.toLocal(world.anchorAt(chart, local.x, local.z, height));
  const LocalPoint lb = world.toLocal(world.anchorAt(chart, local.x + 0.42, local.z, height));
  bool naturalRadiusOk = true, naturalModulated = false, naturalInward = true, naturalColourOk = true;
  for (const TunnelMeshVertex& v : naturalMesh.vertices) {
    const double da = std::sqrt((v.x - la.x) * (v.x - la.x) + (v.y - height) * (v.y - height) +
                                (v.z - la.z) * (v.z - la.z));
    const double db = std::sqrt((v.x - lb.x) * (v.x - lb.x) + (v.y - height) * (v.y - height) +
                                (v.z - lb.z) * (v.z - lb.z));
    const double r0 = da <= db ? extras[0].radius : extras[1].radius;
    const double cx0 = da <= db ? la.x : lb.x, cz0 = da <= db ? la.z : lb.z;
    const double d0 = da <= db ? da : db;
    if (!(d0 >= 0.70 * r0 - 1e-6 && d0 <= 1.30 * r0 + 1e-6)) naturalRadiusOk = false;
    if (std::fabs(d0 - r0) > 0.01) naturalModulated = true;
    if (!(v.nx * (v.x - cx0) + v.ny * (v.y - height) + v.nz * (v.z - cz0) < 0.0)) naturalInward = false;
    const PlanetAnchor va = world.anchorAt(chart, v.x, v.z, v.y);
    PlanetAnchor vflat = va;
    vflat.height = 0.0;
    const double ground = world.groundHeight(vflat);
    const double depth = std::isfinite(ground) ? std::max(0.0, ground - v.y) : 0.0;
    const double ln = std::sqrt(va.nx * va.nx + va.ny * va.ny + va.nz * va.nz);
    const D3 dir = ln > 1e-12 ? D3{ va.nx / ln, va.ny / ln, va.nz / ln } : D3{ 0, 1, 0 };
    float rgb[3] = {};
    tunnelColour(sampleAt(world, dir, depth), rgb);
    if (!near(v.r, rgb[0], 1e-5) || !near(v.g, rgb[1], 1e-5) || !near(v.b, rgb[2], 1e-5)) naturalColourOk = false;
  }
  check(naturalRadiusOk && naturalModulated, "natural cave rings modulate their radius by rock type instead of plain circles");
  check(naturalInward, "modulated natural cave normals still point toward the centreline");
  check(naturalColourOk, "modulated natural cave vertex colours come from sampleAt at the wall point");

  TunnelMesh cachedMesh = naturalMesh;
  updateTunnelMesh(world, empty, extras, chart.id, cachedMesh);
  check(cachedMesh.rebuiltGroups == 0 && cachedMesh.keptGroups == 1 && cachedMesh.groups.size() == 1 &&
            cachedMesh.vertices.size() == naturalMesh.vertices.size(),
        "an unchanged natural cave group keeps its cached mesh");
  std::vector<ExcavationRecord> changedExtras = extras;
  changedExtras[1].radius = 1.75;
  updateTunnelMesh(world, empty, changedExtras, chart.id, cachedMesh);
  check(cachedMesh.rebuiltGroups == 1 && cachedMesh.keptGroups == 0 && cachedMesh.signature != naturalMesh.signature,
        "changing a natural cave descriptor rebuilds its group without EditStore involvement");

  // Synthetic extras whose virtual bit is not set are ignored, so store nodes cannot be duplicated through the cache.
  std::vector<ExcavationRecord> fakeExtras = extras;
  fakeExtras[0].id &= ~CaveVirtualIdBit;
  fakeExtras[1].id &= ~CaveVirtualIdBit;
  TunnelMesh fakeMesh;
  buildTunnelMesh(world, empty, fakeExtras, chart.id, fakeMesh);
  check(fakeMesh.nodes == 0 && fakeMesh.vertices.empty() && fakeMesh.groups.empty(),
        "the cache overload ignores extra records that are not cache-only natural cave nodes");

  // A player tunnel pair in EditStore keeps its exact circular rings and its group is identical in a mesh that also
  // carries separate natural cave nodes in the same chart.
  EditStore playerStore;
  ExcavationRecord pa = extras[0], pb = extras[1];
  pa.id = pb.id = 0;  // addTunnelNode assigns real store ids
  pa.ore = pb.ore = 0;
  check(playerStore.addTunnelNode(world, pa) && playerStore.addTunnelNode(world, pb), "the player tunnel pair is stored");
  TunnelMesh playerMesh, playerViaOverload;
  buildTunnelMesh(world, playerStore, chart.id, playerMesh);
  std::vector<ExcavationRecord> farExtras;
  farExtras.push_back(syntheticNaturalNode(world, chart, local.x + 5.0, local.z, height, 5.0, 1.5, 0, 0x3333333ull));
  farExtras.push_back(syntheticNaturalNode(world, chart, local.x + 5.42, local.z, height, 5.0, 1.5, 1, 0x3333333ull));
  buildTunnelMesh(world, playerStore, farExtras, chart.id, playerViaOverload);
  check(playerMesh.nodes == 2 && playerMesh.segments == 1 && playerMesh.vertices.size() == TunnelMeshVerticesPerSegment,
        "the player tunnel pair builds its ordinary mesh");
  check(playerViaOverload.nodes == 4 && playerViaOverload.groups.size() == 2 &&
            playerViaOverload.segments == 2,
        "natural cave nodes in the same chart add a separate group next to the player tunnel group");
  const uint64_t playerGroupKey = playerMesh.groups.empty() ? 0 : playerMesh.groups[0].key;
  const TunnelMeshGroup* plainGroup = nullptr;
  const TunnelMeshGroup* mixedGroup = nullptr;
  for (const TunnelMeshGroup& g : playerMesh.groups)
    if (g.key == playerGroupKey) plainGroup = &g;
  for (const TunnelMeshGroup& g : playerViaOverload.groups)
    if (g.key == playerGroupKey) mixedGroup = &g;
  bool sameGroup = plainGroup != nullptr && mixedGroup != nullptr &&
                   plainGroup->vertices.size() == mixedGroup->vertices.size() &&
                   plainGroup->signature == mixedGroup->signature;
  if (sameGroup) {
    for (std::size_t i = 0; i < plainGroup->vertices.size(); i++) {
      if (!sameMeshVertex(plainGroup->vertices[i], mixedGroup->vertices[i])) sameGroup = false;
    }
  }
  check(sameGroup && playerMesh.signature != playerViaOverload.signature,
        "cached natural nodes do not alter ordinary player tunnel mesh output");
  bool plainRadius = true;
  for (const TunnelMeshVertex& v : playerMesh.vertices) {
    const double da = std::sqrt((v.x - la.x) * (v.x - la.x) + (v.y - height) * (v.y - height) +
                                (v.z - la.z) * (v.z - la.z));
    const double db = std::sqrt((v.x - lb.x) * (v.x - lb.x) + (v.y - height) * (v.y - height) +
                                (v.z - lb.z) * (v.z - lb.z));
    const double r0 = da <= db ? 1.5 : 1.5;
    const double d0 = da <= db ? da : db;
    if (!near(d0, r0, 1e-6)) plainRadius = false;
  }
  check(plainRadius, "player tunnel rings stay plain circles of their node radius");

  // An ore-bearing wall: vertices whose sampleAt lands in a disc expose the ore colour.
  OreDisc disc;
  bool foundDisc = findDisc(world, OreType::Copper, disc);
  check(foundDisc, "a copper disc is found for the exposed ore mesh check");
  if (foundDisc) {
    PlanetAnchor cuFlat{ disc.center.x, disc.center.y, disc.center.z, 0.0 };
    const double cuGround = world.groundHeight(cuFlat);
    const double cuHeight = cuGround - disc.depth;
    const PlanetAnchor cuAnchor{ disc.center.x, disc.center.y, disc.center.z, cuHeight };
    const ChartFrame cuChart = world.chartOf(cuAnchor);
    const LocalPoint cuLocal = world.toLocal(cuAnchor);
    std::vector<ExcavationRecord> cuNodes;
    cuNodes.push_back(syntheticNaturalNode(world, cuChart, cuLocal.x, cuLocal.z, cuHeight, disc.depth, 2.0, 0, 0x2222222ull));
    cuNodes.push_back(syntheticNaturalNode(world, cuChart, cuLocal.x + 0.42, cuLocal.z, cuHeight, disc.depth, 2.0, 1, 0x2222222ull));
    TunnelMesh cuMesh;
    buildTunnelMesh(world, empty, cuNodes, cuChart.id, cuMesh);
    bool cuOre = false, cuColour = true;
    for (const TunnelMeshVertex& v : cuMesh.vertices) {
      const PlanetAnchor va = world.anchorAt(cuChart, v.x, v.z, v.y);
      PlanetAnchor vflat = va;
      vflat.height = 0.0;
      const double ground = world.groundHeight(vflat);
      const double depth = std::isfinite(ground) ? std::max(0.0, ground - v.y) : 0.0;
      const double ln = std::sqrt(va.nx * va.nx + va.ny * va.ny + va.nz * va.nz);
      const D3 dir = ln > 1e-12 ? D3{ va.nx / ln, va.ny / ln, va.nz / ln } : D3{ 0, 1, 0 };
      const GeologySample sample = sampleAt(world, dir, depth);
      if (sample.ore != OreType::None && sample.richness > 0.0) cuOre = true;
      float rgb[3] = {};
      tunnelColour(sample, rgb);
      if (!near(v.r, rgb[0], 1e-5) || !near(v.g, rgb[1], 1e-5) || !near(v.b, rgb[2], 1e-5)) cuColour = false;
    }
    check(cuMesh.vertices.size() == TunnelMeshVerticesPerSegment && cuOre && cuColour,
          "natural cave walls expose ore discs through sampleAt colours at modulated vertices");
  }

  // A streamed cache's own natural nodes render through the overload, never through the store-only overload.
  CaveFeature nearFeature;
  bool gotFeature = false;
  const CaveFeatureKey baseKey = caveFeatureKeyAt(n, 5.0);
  for (int band = 0; band < 7 && !gotFeature; band++) {
    for (int dj = -6; dj <= 6 && !gotFeature; dj++) {
      for (int di = -6; di <= 6 && !gotFeature; di++) {
        CaveFeatureKey k = baseKey;
        k.i += di;
        k.j += dj;
        k.depthBand = band;
        CaveFeature f;
        if (caveFeatureInCell(world, k, f)) {
          nearFeature = f;
          gotFeature = true;
        }
      }
    }
  }
  check(gotFeature, "a natural feature is found near the good hit for the mesh stream check");
  if (gotFeature) {
    PlanetAnchor ff{ nearFeature.n.x, nearFeature.n.y, nearFeature.n.z, 0.0 };
    const double fg = world.groundHeight(ff);
    const PlanetAnchor streamViewer{ nearFeature.n.x, nearFeature.n.y, nearFeature.n.z, fg - nearFeature.depth };
    CaveStreamCache live;
    live.update(world, streamViewer);
    check(!live.empty(), "the natural feature streams into the cave cache");
    const uint64_t streamChart = world.chartOf(PlanetAnchor{ nearFeature.n.x, nearFeature.n.y, nearFeature.n.z, 0.0 }).id;
    TunnelMesh streamMesh, storeOnlyMesh;
    buildTunnelMesh(world, empty, live.nodes(), streamChart, streamMesh);
    buildTunnelMesh(world, empty, streamChart, storeOnlyMesh);
    bool streamWithin = true;
    int streamModulated = 0;
    for (const TunnelMeshVertex& v : streamMesh.vertices) {
      bool within = false, plain = false;
      for (const TunnelMeshNode& nc : streamMesh.nodeCenters) {
        const double dx = v.x - nc.x, dy = v.y - nc.height, dz = v.z - nc.z;
        const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d >= 0.70 * nc.radius - 1e-6 && d <= 1.30 * nc.radius + 1e-6) within = true;
        if (std::fabs(d - nc.radius) <= 1e-6) plain = true;
      }
      if (!within) streamWithin = false;
      if (within && !plain) streamModulated++;
    }
    check(streamWithin && streamModulated > 0,
          "streamed natural cave rings are strata-modulated rather than plain circular pipes");
    check(streamMesh.nodes > 0 && streamMesh.segments > 0 && !streamMesh.vertices.empty() &&
              streamMesh.vertices.size() <= MaxTunnelMeshVertices,
          "streamed natural cave nodes render triangles through the natural-node mesh overload");
    check(storeOnlyMesh.nodes == 0 && storeOnlyMesh.vertices.empty(),
          "the same streamed natural caves render nothing through the store-only mesh overload");
    check(streamMesh.signature == tunnelMeshSignature(world, empty, live.nodes(), streamChart) &&
              empty.excavationCount() == 0,
          "streamed natural cave mesh signatures stay outside EditStore");
  }
}

void testCaveChamberCaveIns() {
  using namespace sandbox;
  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the natural cave-in check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0.0;
  const double surface = world.groundHeight(flat);
  const PlanetAnchor anchor{ n.x, n.y, n.z, surface - 1.5 };
  const ChartFrame chart = world.chartOf(anchor);
  const LocalPoint local = world.toLocal(anchor);

  // A near-surface 2.0 m natural chamber has no roof cover and no beam: it caves in and is stored.
  ExcavationRecord wide = syntheticNaturalNode(world, chart, local.x, local.z, surface - 1.5, 1.5, 2.0, 0);
  EditStore store;
  check(isNaturalCaveId(wide.id), "a generated natural node id is marked cache-only");
  check(!isNaturalNodeSupported(world, store, wide), "a wide near-surface natural chamber is unsupported");
  NaturalCaveInResult in = caveInNaturalNode(world, store, wide);
  check(in.applied && in.newlyStored && !in.supported && in.widened && in.nodeId != 0 && !isNaturalCaveId(in.nodeId),
        "an unsupported wide natural chamber caves in and is adopted as a real store node");
  check(near(in.ceilingRaise, CaveInCeilingRaise, 1e-12), "the natural cave-in raises the ceiling by the existing step");
  check(in.rubble == 4 && in.rubble == TunnelShards && in.rubbleEdits.size() == 4,
        "the natural cave-in drops four loose shard records");
  double rubbleVolume = 0.0;
  bool rubbleOk = true;
  for (const BulkEdit& e : in.rubbleEdits) {
    rubbleVolume += e.amount;
    if (e.material != Material::StoneShard || !near(e.amount, TunnelShardVolume, 1e-12) || !e.loose ||
        e.kind != EditKind::Deposited || e.anchor.height > in.node.height) {
      rubbleOk = false;
    }
  }
  check(near(rubbleVolume, TunnelDigVolume, 1e-9) && rubbleOk,
        "natural cave-in rubble is 4 x 0.0625 m3 loose StoneShard on the floor, conserving 0.25 m3");
  check(store.tunnelNodes(world).size() == 1 && store.bulkCount() == 4 && store.supportBeamCount() == 0,
        "only the caved-in natural chamber and its rubble enter EditStore");
  const ExcavationRecord* stored = store.findTunnelNodeById(in.nodeId);
  check(stored != nullptr && stored->radius == 2.0 && near(stored->collapse, CaveInCeilingRaise, 1e-12) &&
            near(stored->height, anchor.height, 1e-12) && stored->kind == static_cast<uint8_t>(ExcavationKind::Tunnel),
        "the adopted tunnel record keeps its radius, height and raised collapse");
  check(near(in.node.collapse, CaveInCeilingRaise, 1e-12) && in.node.id == in.nodeId,
        "the cave-in result reports the stored record after collapse");

  // A second collapse at the same natural anchor updates that stored node instead of duplicating it. The existing
  // rubble positions are already occupied, so addBulk rejects duplicate shards and no extra volume is stacked.
  NaturalCaveInResult again = caveInNaturalNode(world, store, wide);
  check(again.applied && !again.newlyStored && again.nodeId == in.nodeId && again.rubble == 0 &&
            store.tunnelNodes(world).size() == 1 && store.bulkCount() == 4,
        "a second natural cave-in at the same anchor updates the adopted node without stacking duplicate rubble");
  const ExcavationRecord* twice = store.findTunnelNodeById(in.nodeId);
  check(twice != nullptr && near(twice->collapse, 2.0 * CaveInCeilingRaise, 1e-12),
        "repeat natural cave-ins raise the ceiling up to the existing cap");

  // A timber beam within support reach stabilizes the same chamber: no new store or rubble writes.
  SupportBeam post;
  post.radius = 0.08;
  post.a = PlanetAnchor{ anchor.nx, anchor.ny, anchor.nz, anchor.height - wide.radius };
  post.b = PlanetAnchor{ anchor.nx, anchor.ny, anchor.nz, anchor.height + wide.radius + twice->collapse };
  check(store.addSupportBeam(world, post), "a timber beam supports the natural chamber check");
  const uint32_t revBefore = store.revision();
  const std::size_t bulkBefore = store.bulkCount();
  NaturalCaveInResult held = caveInNaturalNode(world, store, *twice);
  check(!held.applied && !held.newlyStored && held.supported && held.widened &&
            store.revision() == revBefore && store.bulkCount() == bulkBefore && store.tunnelNodes(world).size() == 1,
        "a supported natural chamber does not cave in or write anything to the store");

  // A narrow natural fissure/conduit (radius <= 1.25 m) is self-supporting even near the surface.
  const PlanetAnchor bBase = offsetGround(world, p.hit.anchor, 8.0, 0.0);
  PlanetAnchor bFlat = bBase;
  bFlat.height = 0.0;
  const double surfaceB = world.groundHeight(bFlat);
  const ChartFrame chartB = world.chartOf(PlanetAnchor{ bFlat.nx, bFlat.ny, bFlat.nz, surfaceB - 1.5 });
  const LocalPoint localB = world.toLocal(PlanetAnchor{ bFlat.nx, bFlat.ny, bFlat.nz, surfaceB - 1.5 });
  ExcavationRecord narrow = syntheticNaturalNode(world, chartB, localB.x, localB.z, surfaceB - 1.5, 1.5, 1.25, 2);
  EditStore untouched;
  NaturalCaveInResult narrowResult = caveInNaturalNode(world, untouched, narrow);
  check(!narrowResult.applied && !narrowResult.newlyStored && narrowResult.supported && !narrowResult.widened &&
            untouched.excavationCount() == 0 && untouched.bulkCount() == 0 && untouched.revision() == 0,
        "a narrow natural passage is self-supporting and stays cache-only");

  // A wide chamber deep in rock is held by intact rock cover and stays cache-only.
  ExcavationRecord deep = syntheticNaturalNode(world, chartB, localB.x, localB.z, surfaceB - 20.0, 20.0, 2.5, 3);
  NaturalCaveInResult deepResult = caveInNaturalNode(world, untouched, deep);
  check(!deepResult.applied && !deepResult.newlyStored && deepResult.supported && deepResult.widened &&
            untouched.excavationCount() == 0 && untouched.bulkCount() == 0 && untouched.revision() == 0,
        "a wide natural chamber deep in rock is supported by intact cover and stays cache-only");

  // A beam within 2.0 m holds a near-surface wide chamber without storing the chamber.
  EditStore beamOnly;
  SupportBeam guard;
  guard.radius = 0.08;
  guard.a = PlanetAnchor{ bFlat.nx, bFlat.ny, bFlat.nz, surfaceB - 1.5 - 2.0 };
  guard.b = PlanetAnchor{ bFlat.nx, bFlat.ny, bFlat.nz, surfaceB - 1.5 + 2.0 };
  check(beamOnly.addSupportBeam(world, guard), "the guard beam is stored");
  const uint32_t beamRev = beamOnly.revision();
  ExcavationRecord aroundBeam = syntheticNaturalNode(world, chartB, localB.x, localB.z, surfaceB - 1.5, 1.5, 2.0, 4);
  NaturalCaveInResult guarded = caveInNaturalNode(world, beamOnly, aroundBeam);
  check(!guarded.applied && !guarded.newlyStored && guarded.supported && beamOnly.tunnelNodes(world).empty() &&
            beamOnly.bulkCount() == 0 && beamOnly.revision() == beamRev,
        "a beam-supported natural chamber is not stored and does not write rubble");
  check(isNaturalNodeSupported(world, beamOnly, aroundBeam), "isNaturalNodeSupported agrees with the beam rule");
  check(!isNaturalNodeSupported(world, untouched, aroundBeam), "isNaturalNodeSupported agrees with rock cover");

  // The saved TUNN and BULK sections carry the caved-in chamber and its four loose 0.0625 m3 shards.
  const std::string path = "sandbox_cave_in_test.bin";
  std::string err;
  check(saveSandboxFile(path, world, store, &err), "the caved-in natural chamber saves through the existing file");
  EditStore loaded;
  SandboxSaveStats stats;
  err.clear();
  check(loadSandboxFile(path, world, loaded, &stats, &err), "the caved-in natural chamber file loads");
  check(stats.tunnels == 1 && stats.bulk == 4 && loaded.tunnelNodes(world).size() == 1 && loaded.bulkCount() == 4,
        "the loaded file keeps the adopted chamber and all rubble records");
  const ExcavationRecord* loadedNode = loaded.findTunnelNodeNear(world, anchor, 0.001);
  check(loadedNode != nullptr && loadedNode->radius == 2.0 && near(loadedNode->collapse, 2.0 * CaveInCeilingRaise, 1e-12),
        "the loaded tunnel node keeps the natural chamber radius and collapse");
  bool loadedRubble = true;
  uint32_t looseCount = 0;
  for (const BulkEdit& e : loaded.bulkRecords(world)) {
    if (e.loose) {
      looseCount++;
      if (e.material != Material::StoneShard || !near(e.amount, TunnelShardVolume, 1e-12)) loadedRubble = false;
    }
  }
  check(looseCount == 4 && loadedRubble, "every loaded natural cave-in pile is a loose 0.0625 m3 StoneShard");
  std::remove(path.c_str());

  // The cache wrapper applies the same rule to a streamed node (a narrow one stays cache-only) and rejects unknown ids.
  RadiusWorld radiusWorld(600000.0, 0);
  CaveFeature any;
  bool got = false;
  for (int dj = -2; dj <= 2 && !got; dj++) {
    for (int di = -2; di <= 2 && !got; di++) {
      for (int band = 0; band < 4 && !got; band++) {
        CaveFeature f;
        if (caveFeatureInCell(radiusWorld, CaveFeatureKey{ 0, static_cast<int>(CaveFeatureKey{}.i) + 8190 + di, 8190 + dj, band }, f) &&
            f.type != CavePassageType::Chamber) {
          any = f;
          got = true;
        }
      }
    }
  }
  if (got) {
    CaveStreamCache cache;
    cache.update(radiusWorld, PlanetAnchor{ any.n.x, any.n.y, any.n.z, -any.depth });
    if (!cache.empty()) {
      const ExcavationRecord& first = cache.nodes().front();
      EditStore cacheStore;
      NaturalCaveInResult wrapper = caveInCaveNode(radiusWorld, cacheStore, cache, first.id);
      const bool narrowNode = first.radius <= SelfSupportRadius;
      check(narrowNode ? (!wrapper.applied && wrapper.supported && cacheStore.excavationCount() == 0 &&
                          cacheStore.bulkCount() == 0 && cacheStore.revision() == 0)
                       : true,
            "caveInCaveNode keeps a supported streamed node out of EditStore");
      NaturalCaveInResult missing = caveInCaveNode(radiusWorld, cacheStore, cache, 0xdeadbeefull);
      check(!missing.applied && !missing.newlyStored && cacheStore.excavationCount() == 0,
            "caveInCaveNode ignores unknown natural node ids");
    }
  }
}

void testCaveWaterPools() {
  using namespace sandbox;
  RadiusWorld world(600000.0, 0);
  const D3 dir = normalized(D3{ 0.9, 0.35, -0.25 });
  const CaveWaterRegion r1 = caveWaterRegionAt(world, dir);
  const CaveWaterRegion r1b = caveWaterRegionAt(world, dir);
  const double ground = world.groundHeight(PlanetAnchor{ dir.x, dir.y, dir.z, 0.0 });
  const double span = CaveMaxDepth - CaveMinDepth;
  const double minDepth = CaveMinDepth + span * 0.04;
  const double maxDepth = CaveMinDepth + span * CaveWaterMaxDepthRatio;
  check(r1.key == r1b.key && r1.waterHeight == r1b.waterHeight && std::isfinite(r1.waterHeight),
        "a cave water region has one deterministic waterHeight");
  check(near(r1.center.x * r1.center.x + r1.center.y * r1.center.y + r1.center.z * r1.center.z, 1.0, 1e-9),
        "the water region centre is a unit direction");
  check(r1.waterHeight <= ground - minDepth + 1e-9 && r1.waterHeight >= ground - maxDepth - 1e-9 &&
            r1.waterHeight < 0.0 && ground == 0.0,
        "perched waterHeight sits below ground and sea level inside the aquifer depth range");
  check(near(caveWaterHeightAt(world, dir), r1.waterHeight, 1e-12), "caveWaterHeightAt returns the region waterHeight");

  // Nearby directions in one angular region share its waterHeight; separate regions have independent values.
  bool sameRegionSame = true;
  int testedSame = 0;
  for (int f = 0; f < 6; f++) {
    for (int i = 0; i < 6 && testedSame < 12; i++) {
      const double u = -0.5 + 0.3 * i;
      const double v = 0.15;
      D3 center;
      switch (f) {
        case 0: center = normalized(D3{ 1.0, u, v }); break;
        case 1: center = normalized(D3{ -1.0, u, v }); break;
        case 2: center = normalized(D3{ u, 1.0, v }); break;
        case 3: center = normalized(D3{ u, -1.0, v }); break;
        case 4: center = normalized(D3{ u, v, 1.0 }); break;
        default: center = normalized(D3{ u, v, -1.0 }); break;
      }
      const double w0 = caveWaterHeightAt(world, center);
      const double w1 = caveWaterHeightAt(world, normalized(D3{ center.x * 1.00003, center.y * 1.00003, center.z * 1.00003 }));
      if (!near(w0, w1, 1e-12)) sameRegionSame = false;
      testedSame++;
    }
  }
  check(sameRegionSame, "directions inside one angular water region share the same waterHeight");

  std::vector<CaveWaterRegionKey> keys;
  std::vector<double> heights;
  bool rangeOk = true;
  for (int f = 0; f < 6; f++) {
    for (int i = 0; i < 9; i++) {
      for (int j = 0; j < 3; j++) {
        const double u = -0.7 + 0.17 * i;
        const double v = -0.4 + 0.35 * j;
        D3 d;
        switch (f) {
          case 0: d = normalized(D3{ 1.0, u, v }); break;
          case 1: d = normalized(D3{ -1.0, u, v }); break;
          case 2: d = normalized(D3{ u, 1.0, v }); break;
          case 3: d = normalized(D3{ u, -1.0, v }); break;
          case 4: d = normalized(D3{ u, v, 1.0 }); break;
          default: d = normalized(D3{ u, v, -1.0 }); break;
        }
        const CaveWaterRegion r = caveWaterRegionAt(world, d);
        if (r.waterHeight > ground - minDepth + 1e-9 || r.waterHeight < ground - maxDepth - 1e-9 || !(r.waterHeight < 0.0))
          rangeOk = false;
        if (std::find(keys.begin(), keys.end(), r.key) == keys.end()) {
          keys.push_back(r.key);
          heights.push_back(r.waterHeight);
        }
      }
    }
  }
  std::size_t distinctHeights = 0;
  for (std::size_t i = 0; i < heights.size(); i++) {
    bool first = true;
    for (std::size_t j = 0; j < i; j++)
      if (near(heights[j], heights[i], 1e-12)) first = false;
    if (first) distinctHeights++;
  }
  check(keys.size() > 4 && distinctHeights > 1 && rangeOk,
        "separate angular water regions hold independent waterHeight values without touching sea level");

  // Dry / partial / flooded states from the node floor and ceiling against the region plane.
  ExcavationRecord node;
  node.kind = static_cast<uint8_t>(ExcavationKind::Tunnel);
  node.radius = 1.5;
  node.collapse = 0.0;
  const double w = r1.waterHeight;
  node.height = w + node.radius;  // floor exactly at the water plane
  check(caveFloodState(node, w) == CaveFloodState::Dry, "a cave node whose floor is at the water table is dry");
  node.height = w + node.radius + 0.5;
  check(caveFloodState(node, w) == CaveFloodState::Dry, "a cave node above the region water table is dry");
  node.height = w;
  check(caveFloodState(node, w) == CaveFloodState::Partial,
        "a cave node whose floor dips below the water plane floods partially");
  node.height = w - node.radius - 0.5;
  check(caveFloodState(node, w) == CaveFloodState::Flooded, "a cave node wholly below the water plane is flooded");
  node.height = w - 2.0;
  node.collapse = 1.0;  // floor w-3.5, ceiling w-2+1.5+1 = w+0.5
  check(caveFloodState(node, w) == CaveFloodState::Partial,
        "a collapsed ceiling above the water plane still leaves a partially flooded cave node");
  node.height = w - node.radius - 0.5;
  node.collapse = 0.5;  // ceiling exactly at the water plane
  check(caveFloodState(node, w) == CaveFloodState::Flooded, "a ceiling at or below the water plane counts as flooded");

  // Streamed cache flood counts follow the same per-region water plane and leave the surface height untouched.
  CaveFeature deepFeature;
  bool gotDeep = false;
  for (int band = static_cast<int>(CaveDepthBands) - 1; band >= 0 && !gotDeep; band--) {
    for (int dj = -6; dj <= 6 && !gotDeep; dj++) {
      for (int di = -6; di <= 6 && !gotDeep; di++) {
        CaveFeatureKey key{ 0, 8190 + di, 8190 + dj, band };
        CaveFeature f;
        if (!caveFeatureInCell(world, key, f)) continue;
        if (f.type == CavePassageType::Chamber) continue;
        const double wh = caveWaterHeightAt(world, f.n);
        if (f.depth > -wh + 6.0) {
          deepFeature = f;
          gotDeep = true;
        }
      }
    }
  }
  check(gotDeep, "a deep natural feature below its region water table is found");
  if (gotDeep) {
    const PlanetAnchor flatViewer{ deepFeature.n.x, deepFeature.n.y, deepFeature.n.z, 0.0 };
    const double viewerGround = world.groundHeight(flatViewer);
    const PlanetAnchor viewer{ deepFeature.n.x, deepFeature.n.y, deepFeature.n.z, viewerGround - deepFeature.depth };
    const double groundBefore = world.groundHeight(flatViewer);
    CaveStreamCache cache;
    cache.update(world, viewer);
    uint32_t recomputedFlooded = 0;
    bool regionMatches = true;
    std::vector<CaveWaterRegionKey> touched;
    for (const ExcavationRecord& c : cache.nodes()) {
      const double wh = caveWaterHeightAt(world, normalized(D3{ c.nx, c.ny, c.nz }));
      if (caveFloodState(c, wh) != CaveFloodState::Dry) recomputedFlooded++;
      const CaveWaterRegionKey key = caveWaterRegionKeyAt(normalized(D3{ c.nx, c.ny, c.nz }));
      const bool whOk = wh < 0.0 && near(wh, caveWaterHeightAt(world, normalized(D3{ c.nx, c.ny, c.nz })), 1e-12);
      if (!whOk) regionMatches = false;
      if (std::find(touched.begin(), touched.end(), key) == touched.end()) touched.push_back(key);
    }
    const double groundAfter = world.groundHeight(flatViewer);
    check(regionMatches && cache.stats().floodedNodes == recomputedFlooded && cache.stats().floodedNodes > 0,
          "streamed nodes below their independent region waterHeight flood and are counted");
    check(cache.waterRegions().size() == touched.size() && cache.stats().waterRegions == cache.waterRegions().size(),
          "the cache reports one water region per distinct angular region it touched");
    bool uniqueRegions = true;
    for (std::size_t i = 0; i < cache.waterRegions().size(); i++) {
      const CaveWaterRegion& r = cache.waterRegions()[i];
      if (!std::isfinite(r.waterHeight) || !(r.waterHeight < 0.0)) uniqueRegions = false;
      for (std::size_t j = i + 1; j < cache.waterRegions().size(); j++)
        if (cache.waterRegions()[j].key == r.key) uniqueRegions = false;
    }
    check(uniqueRegions, "each reported water region carries its own finite perched waterHeight");
    check(groundBefore == groundAfter && groundAfter == 0.0,
          "cave water tables never alter the surface grid or sea level");
  }
}

void testCaveMouthPortals() {
  using namespace sandbox;
  check(caveMouthPinchRadius(1.5, 0.0) == CaveMouthMinRadius, "the mouth pinch clamps to the 0.25 m minimum at zero depth");
  check(near(caveMouthPinchRadius(1.5, 1.5), 0.75, 1e-12), "the mouth pinch scales the radius linearly under 3.0 m");
  check(caveMouthPinchRadius(1.5, 2.999) < 1.5 && caveMouthPinchRadius(1.5, 2.999) > 0.75,
        "the mouth pinch is still active just above the 3.0 m threshold");
  check(caveMouthPinchRadius(1.5, 3.0) == 1.5 && caveMouthPinchRadius(1.5, 20.0) == 1.5,
        "cave bores at or below 3.0 m depth are unpinched");
  check(caveMouthPinchRadius(0.20, 1.0) == 0.20, "the mouth pinch never enlarges or shrinks below a narrower raw radius");

  AnalyticAdapter world(0);
  const Probe p = findGoodHit(world);
  check(p.hit.hit, "ray hit for the natural cave mouth portal check");
  if (!p.hit.hit) return;
  const D3 n = normalized(d3FromAnchor(p.hit.anchor));
  PlanetAnchor flat = p.hit.anchor;
  flat.height = 0.0;
  const double surface = world.groundHeight(flat);
  double cx[3] = {}, cz[3] = {};
  world.axesAt(p.hit.anchor, cx, cz);

  // Find a shallow generated mouth feature near the test direction, deep enough inside to pass the 3.0 m pinch.
  CaveFeature mouth;
  bool found = false;
  const CaveFeatureKey baseKey = caveFeatureKeyAt(n, 1.0);
  for (int dj = -100; dj <= 100 && !found; dj++) {
    for (int di = -100; di <= 100 && !found; di++) {
      CaveFeatureKey k = baseKey;
      k.i += di;
      k.j += dj;
      k.depthBand = 0;
      CaveFeature f;
      if (!caveFeatureInCell(world, k, f)) continue;
      if (f.hasMouth && f.depth > 2.0 && f.type != CavePassageType::Chamber) {
        mouth = f;
        found = true;
      }
    }
  }
  check(found, "a shallow generated cave feature with a mouth is found");
  if (!found) return;
  check(mouth.depth > CaveMouthShallowDepth && mouth.depth < CaveMouthPinchDepth && mouth.hasMouth,
        "the generated mouth anchor sits under 3.0 m with a rising ramp");

  PlanetAnchor mFlat{ mouth.n.x, mouth.n.y, mouth.n.z, 0.0 };
  const double mGround = world.groundHeight(mFlat);
  const PlanetAnchor viewer{ mouth.n.x, mouth.n.y, mouth.n.z, mGround - mouth.depth };
  CaveStreamCache cache;
  cache.update(world, viewer);
  check(!cache.empty(), "the generated mouth feature streams into the active cave cache");
  const ExcavationRecord* mouthNode = nullptr;
  bool deepNode = false;
  bool pinchOk = true;
  uint32_t shallowNodes = 0;
  for (const ExcavationRecord& c : cache.nodes()) {
    if (c.depth < CaveMouthPinchDepth) {
      shallowNodes++;
      const double limit = std::max(CaveMouthMinRadius, 1.80 * c.depth / CaveMouthPinchDepth);
      if (c.radius > limit + 1e-9 || c.radius < CaveMouthMinRadius - 1e-9) pinchOk = false;
      if (std::fabs(c.radius - CaveMouthMinRadius) < 1e-12 && c.depth <= CaveMouthShallowDepth + 1e-6) {
        if (mouthNode == nullptr || c.depth < mouthNode->depth) mouthNode = &c;
      }
    } else {
      deepNode = true;
    }
  }
  const ExcavationRecord* shallowest = nullptr;
  for (const ExcavationRecord& c : cache.nodes()) {
    if (shallowest == nullptr || c.depth < shallowest->depth) shallowest = &c;
  }
  check(shallowest != nullptr && shallowest->radius == CaveMouthMinRadius && shallowest->depth < 0.5,
        "the shallowest natural mouth node is pinched to the 0.25 m mouth radius");
  check(shallowNodes > 0 && deepNode && pinchOk,
        "every natural cave node under 3.0 m honours the pinch rule while deeper nodes stay unpinched");
  if (shallowest == nullptr) return;
  mouthNode = shallowest;

  EditStore store;
  PortalMask caveMask, overloadMask;
  const std::size_t caveCells = buildCavePortalMask(world, store, cache, caveMask);
  const std::size_t overloadCells = buildPortalMask(world, store, cache.nodes(), overloadMask);
  check(caveCells > 0 && caveCells == overloadCells && caveCells == caveMask.count(),
        "a generated cave mouth marks portal cells through the existing PortalMask");
  bool sameCells = caveMask.count() == overloadMask.count();
  for (const PortalCell& c : caveMask.cells())
    if (!overloadMask.test(c.chart, c.x, c.z)) sameCells = false;
  check(sameCells, "both natural portal mask entry points mark identical doors");

  bool ownersShallow = true, cellsInside = true;
  std::size_t ownedNatural = 0;
  for (const ExcavationRecord& c : cache.nodes()) {
    const std::vector<PortalCell>* owned = caveMask.cellsOwnedBy(c.id);
    if (owned == nullptr) continue;
    ownedNatural += owned->size();
    if (c.depth >= CaveMouthPinchDepth || c.radius + 1e-9 < c.depth) ownersShallow = false;
    const LocalPoint nl = world.toLocal(PlanetAnchor{ c.nx, c.ny, c.nz, c.height });
    const ChartFrame nc = world.chartOf(PlanetAnchor{ c.nx, c.ny, c.nz, c.height });
    for (const PortalCell& pc : *owned) {
      if (pc.chart != nc.id) cellsInside = false;
      const double mx = (static_cast<double>(pc.x) + 0.5) * PortalCellSize;
      const double mz = (static_cast<double>(pc.z) + 0.5) * PortalCellSize;
      if (std::hypot(mx - nl.x, mz - nl.z) > c.radius + 1e-9) cellsInside = false;
    }
  }
  check(ownersShallow && caveMask.trackedNodes() > 0 && ownedNatural == caveMask.count(),
        "only shallow pinched natural cave mouth nodes own portal cells");
  check(cellsInside, "natural cave portal cells stay inside their pinched mouth radius");

  // Compare with the same shallow node widened artificially to 1.0 m: the pinch keeps the mouth opening small.
  const std::vector<PortalCell>* mouthCells = caveMask.cellsOwnedBy(mouthNode->id);
  ExcavationRecord unpinched = *mouthNode;
  unpinched.radius = 1.0;
  const std::vector<PortalCell> wideList = portalCellsForNodeList(world, store, unpinched);
  check(mouthCells != nullptr && !mouthCells->empty() && wideList.size() > mouthCells->size(),
        "the depth-under-3.0 m pinch shrinks the generated mouth doorway versus an unpinched radius");

  // Incremental natural-node update: refresh keeps cells, a non-tunnel record releases only its own cells.
  PortalMask incMask = caveMask;
  const PortalChange refresh = updatePortalCellsForNode(world, store, *mouthNode, incMask);
  check(refresh.present && refresh.added == 0 && refresh.removed == 0 && mouthCells != nullptr &&
            refresh.kept == mouthCells->size() && incMask.count() == caveMask.count(),
        "refreshing an unchanged natural mouth node keeps its portal cells");
  PortalMask releaseMask = caveMask;
  const std::size_t countBefore = releaseMask.count();
  ExcavationRecord gone = *mouthNode;
  gone.kind = static_cast<uint8_t>(ExcavationKind::Shaft);
  const PortalChange released = updatePortalCellsForNode(world, store, gone, releaseMask);
  const std::size_t ownedCount = mouthCells != nullptr ? mouthCells->size() : 0;
  check(!released.present && released.removed == ownedCount && released.added == 0 &&
            releaseMask.count() == countBefore - ownedCount && releaseMask.cellsOwnedBy(mouthNode->id) == nullptr,
        "releasing a natural mouth node clears only its own portal cells");

  // Store-only mask ignores natural caves; adding a real player mouth to the store combines both masks.
  PortalMask storeOnly;
  check(buildPortalMask(world, store, storeOnly) == 0 && storeOnly.empty(),
        "generated cave mouths never appear in the store-only portal mask");
  check(store.excavationCount() == 0 && store.revision() == 0 && store.bulkCount() == 0,
        "building cave mouth portal masks leaves EditStore untouched");
  const TunnelDigResult playerMouth = mineTunnel(world, store, PlanetAnchor{ n.x, n.y, n.z, surface }, cx);
  check(playerMouth.ok, "a real player drift mouth is stored alongside the generated cave mouths");
  PortalMask combined;
  const std::size_t combinedCells = buildPortalMask(world, store, cache.nodes(), combined);
  bool combinedHasCave = true, combinedHasStore = true;
  if (mouthCells != nullptr) {
    for (const PortalCell& c : *mouthCells)
      if (!combined.test(c.chart, c.x, c.z)) combinedHasCave = false;
  }
  const std::vector<PortalCell>* playerCells = combined.cellsOwnedBy(playerMouth.nodeId);
  if (playerCells == nullptr) combinedHasStore = false;
  check(combinedCells >= caveCells && combined.trackedNodes() >= 2 && combinedHasCave && combinedHasStore,
        "the combined portal mask keeps both generated cave mouths and store tunnel mouths");
}

}  // namespace

int main() {
  testMaterials();
  testAdapterPlanet();
  testAdapterMoon();
  testRecordsAcrossChartChange();
  testRaycastGround();
  testRaycastNormalAndAdjacent();
  testHarvestGround();
  testPlaceAndHarvest();
  testInventoryStacks();
  testHotbarSelection();
  testRecipes();
  testCraftingKnappingAndClay();
  testPitKilnAndSmelting();
  testBulkStore();
  testLogStore();
  testTreeCutSegments();
  testStrataDeterminism();
  testOreHostRules();
  testRadiusInvariance();
  testDensityAndNodeSearch();
  testSandboxHud();
  testExcavationStore();
  testGeologyTerrainBridge();
  testDeepStrataRubble();
  testDeepStrataOreDrops();
  testRubbleBridgeEdits();
  testRubbleVolumeRoundTrip();
  testBrushDigRecords();
  testTunnelMaterials();
  testTunnelDriftStep();
  testTunnelWideningAndSupport();
  testTunnelPortalMask();
  testTunnelCollision();
  testTunnelSaveFile();
  testSandboxSaveFile();
  testTunnelMesh();
  testCaveGeneratorDescriptors();
  testCaveStreamCache();
  testCaveWallShapeAndOres();
  testCaveChamberCaveIns();
  testCaveWaterPools();
  testCaveMouthPortals();
  std::printf("sandbox tests: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
