// Headless checks for the vehicle core: planet-anchored state, surface queries, suspension, tyres, drivetrain,
// controls and sleeping. No engine, GPU, window or file access. Exit code 0 means all checks passed.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "adapter.h"
#include "edit_store.h"
#include "material.h"
#include "vehicle.h"
#include "cave_crawl.h"
#include "clay_forming.h"
#include "homestead_materials.h"
#include "global_wind.h"
#include "log_cabin.h"
#include "weather_events.h"
#include "wood_raft.h"
#include "snow_tracks.hpp"
#include "../engine/road.h"
#ifdef near
#undef near
#endif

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

namespace vh = sandbox::vehicle;

sandbox::PlanetAnchor makeAnchor(double x, double y, double z, double height = 0.0) {
  const double l = std::sqrt(x * x + y * y + z * z);
  return sandbox::PlanetAnchor{ x / l, y / l, z / l, height };
}

sandbox::PlanetAnchor toSandbox(const sandbox::PlanetAnchor& a) {
  return sandbox::PlanetAnchor{ a.nx, a.ny, a.nz, a.height };
}

vh::Vec3 anchorUp(const sandbox::PlanetAnchor& a) { return vh::normalized(vh::Vec3{ a.nx, a.ny, a.nz }); }

// Spherical ground with a constant material across the whole planet. The hit distance follows the real curved
// heightfield, so radial gravity, ray geometry and settlement are exercised without a full world adapter.
class SphereQuery final : public vh::VehicleSurfaceQuery {
 public:
  explicit SphereQuery(double radius = 600000.0, double ground = 0.0, double mu = 0.9, double sink = 0.0,
                       double rolling = 0.02, double normalTiltRad = 0.0)
      : radius_(radius), ground_(ground), mu_(mu), sink_(sink), rolling_(rolling), normalTiltRad_(normalTiltRad) {}

  double planetRadius() const override { return radius_; }

  bool castRay(const sandbox::PlanetAnchor& origin, const vh::Vec3& directionPlanet, double maxDistance,
               vh::SurfaceHit& hit) const override {
    hit = vh::SurfaceHit{};
    const vh::Vec3 d = vh::normalized(directionPlanet);
    const vh::Vec3 p0 = anchorUp(origin) * (radius_ + origin.height);
    const double b = vh::dot(p0, d);
    const double target = radius_ + ground_;
    const double c = vh::dot(p0, p0) - target * target;
    const double disc = b * b - c;
    if (disc < 0.0) return false;
    const double t = -b - std::sqrt(disc);
    if (!(t >= 0.0) || t > maxDistance || !std::isfinite(t)) return false;
    const vh::Vec3 p = p0 + d * t;
    const double r = vh::lengthOf(p);
    if (!(r > 1e-9)) return false;
    hit.hit = true;
    hit.distance = t;
    hit.height = ground_;
    hit.normal = p / r;
    if (normalTiltRad_ != 0.0) {
      const double ct = std::cos(normalTiltRad_), st = std::sin(normalTiltRad_);
      const vh::Vec3 radial = p / r;
      hit.normal = vh::normalized(vh::Vec3{ radial.x, radial.y * ct - radial.z * st, radial.y * st + radial.z * ct });
    }
    hit.friction = mu_;
    hit.sink = sink_;
    hit.rollingResistance = rolling_;
    hit.material = sandbox::Material::StoneShard;
    return true;
  }

 private:
  double radius_, ground_, mu_, sink_, rolling_, normalTiltRad_;
};

struct LaneCircle {
  double radius = 600000.0;
};

vh::LanePose circleLanePose(double sMeters, void* userData) {
  const LaneCircle& lane = *static_cast<const LaneCircle*>(userData);
  const double theta = sMeters / lane.radius;
  vh::LanePose pose;
  pose.pointPlanetM = { lane.radius * std::sin(theta), 0.0, lane.radius * std::cos(theta) };
  pose.tangentPlanet = { std::cos(theta), 0.0, -std::sin(theta) };
  pose.upPlanet = { std::sin(theta), 0.0, std::cos(theta) };
  return pose;
}

double staticHeightAboveGround(const vh::VehicleSpec& spec, double gravity) {
  const size_t n = spec.wheels.size();
  const double comp = spec.chassis.massKg * gravity / (double(n) * spec.wheels[0].springK);
  const double hardpointAboveCom = spec.wheels[0].hardpointLocal.z - spec.chassis.comLocal.z;
  return spec.wheels[0].restLen - comp - hardpointAboveCom;
}

vh::Vehicle placedCar(const vh::VehicleSpec& spec, const sandbox::PlanetAnchor& anchor, const vh::Quat& q,
                      double gravity, uint64_t id = 0, int body = 0) {
  vh::Vehicle v(spec);
  sandbox::PlanetAnchor a = makeAnchor(anchor.nx, anchor.ny, anchor.nz, anchor.height);
  v.reset(a, q, id, body);
  return v;
}

void testSurfaceProperties() {
  using sandbox::Material;
  const vh::SurfaceProperties dryStone = vh::surfacePropertiesFor(Material::StoneShard);
  const vh::SurfaceProperties drySand = vh::surfacePropertiesFor(Material::Sand);
  check(drySand.sink > dryStone.sink + 0.4, "sand sinks much more than stone");
  check(drySand.rollingResistance > dryStone.rollingResistance, "sand has higher rolling resistance than stone");
  check(dryStone.friction > drySand.friction, "stone has more dry grip than sand");

  vh::SurfaceConditions wet;
  wet.wetness = 1.0;
  const vh::SurfaceProperties wetStone = vh::surfacePropertiesFor(Material::StoneShard, wet);
  check(wetStone.friction < dryStone.friction * 0.85, "wet rock drops peak grip");

  vh::SurfaceConditions ice;
  ice.ice = 1.0;
  const vh::SurfaceProperties iceStone = vh::surfacePropertiesFor(Material::StoneShard, ice);
  check(iceStone.friction < wetStone.friction * 0.7, "ice drops grip sharply below wet rock");

  vh::SurfaceConditions snow;
  snow.snow = 1.0;
  const vh::SurfaceProperties snowStone = vh::surfacePropertiesFor(Material::StoneShard, snow);
  check(snowStone.friction < dryStone.friction * 0.7 && snowStone.sink > 0.1, "snow cuts grip and adds sink");
}

void testGravityQueriesAndPlanetAnchors() {
  sandbox::AnalyticAdapter planet(0);
  sandbox::AnalyticAdapter moon(1);
  const sandbox::PlanetAnchor probe = makeAnchor(0.3, 0.7, 0.64, 0.0);
  const double gp = vh::gravityAt(planet, probe);
  const double gm = vh::gravityAt(moon, probe);
  check(near(gp, 9.80665, 0.01), "the home planet has standard gravity");
  check(near(gm, 1.62, 0.05), "the moon has about 1.62 m/s^2 gravity");

  vh::WorldSurfaceQuery pq(planet);
  vh::WorldSurfaceQuery mq(moon);
  check(near(pq.planetRadius(), planet.radius(), 1e-9), "world surface query reports the planet radius");
  check(near(mq.planetRadius(), moon.radius(), 1e-9), "world surface query reports the moon radius");
  check(mq.planetRadius() < pq.planetRadius(), "the moon is smaller than the home planet");
}

void testOrientationAndTangentFrame() {
  const vh::Vec3 up = vh::normalized(vh::Vec3{ 0.3, 0.7, 0.64 });
  vh::Vec3 hint{ 1, 0, 0 };
  hint = vh::normalized(hint - up * vh::dot(hint, up));
  const vh::Quat q = vh::orientationFromUpForward(up, hint);
  const vh::Vec3 rotUp = vh::rotate(q, vh::Vec3{ 0, 0, 1 });
  const vh::Vec3 rotFwd = vh::rotate(q, vh::Vec3{ 1, 0, 0 });
  check(vh::dot(rotUp, up) > 1.0 - 1e-9, "orientation maps body up to the planet radial");
  check(vh::dot(rotFwd, hint) > 1.0 - 1e-9, "orientation maps body forward to the tangent heading");
  const sandbox::PlanetAnchor a{ up.x, up.y, up.z, 2.0 };
  const vh::TangentFrame frame = vh::tangentFrame(a, q);
  check(vh::dot(frame.up, up) > 1.0 - 1e-9, "tangent frame up is the radial");
  check(near(vh::dot(frame.forward, frame.right), 0.0, 1e-9) && near(vh::dot(frame.forward, frame.up), 0.0, 1e-9),
        "tangent frame axes are square");
  check(vh::dot(vh::cross(frame.up, frame.forward), frame.right) > 1.0 - 1e-9, "tangent frame is right-handed");
}

void testSixWheelContact() {
  vh::VehicleSpec spec = vh::makePassengerCarSpec();
  // Add two middle wheels: the wall is not hardcoded to four wheels.
  vh::WheelSpec middle = spec.wheels[2];
  middle.hardpointLocal.x = 0.0;
  middle.steerable = false;
  spec.wheels.push_back(middle);
  middle.hardpointLocal.y = 0.8;
  spec.wheels.push_back(middle);
  spec.drivetrain.driveSplit.assign(6, 0.0);
  spec.drivetrain.brakeTorque.assign(6, 1000.0);
  spec.drivetrain.handbrakeTorque.assign(6, 0.0);
  spec.drivetrain.driveSplit[2] = 1.0 / 3.0;
  spec.drivetrain.driveSplit[3] = 1.0 / 3.0;
  spec.drivetrain.driveSplit[4] = 1.0 / 3.0;
  const double g = 9.80665;
  SphereQuery surface;
  const sandbox::PlanetAnchor anchor{ 0, 0, 1, staticHeightAboveGround(spec, g) };
  vh::Vehicle v(spec);
  v.reset(anchor, vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 }));
  vh::VehicleControlInput in;
  in.brake = 1.0;
  v.substep(in, surface, g, 1.0 / 120.0);
  check(v.contacts().size() == 6, "all six wheel contact slots exist");
  double sumN = 0.0;
  bool allGrounded = v.contacts().size() == 6;
  for (const vh::WheelContact& c : v.contacts()) {
    if (!c.grounded) allGrounded = false;
    sumN += c.normalForce;
  }
  check(allGrounded, "all six wheels are grounded on flat ground");
  check(near(sumN, spec.chassis.massKg * g, 2.0), "six-wheel spring loads support the chassis weight");
}

void testSuspensionDampingAndAntiRoll() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double g = 9.80665;
  SphereQuery surface;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };

  // Start from rest, initialise the compression history, then move down: bump damping adds force.
  vh::Vehicle bump = placedCar(spec, rest, level, g);
  vh::VehicleControlInput held;
  held.brake = 1.0;
  bump.substep(held, surface, g, 1.0 / 120.0);
  bump.setVelocityLocal({ 0, 0, -0.5 });
  bump.substep(held, surface, g, 1.0 / 120.0);
  bump.substep(held, surface, g, 1.0 / 120.0);
  bool bumpSigns = true, bumpDamp = true;
  for (const vh::WheelContact& c : bump.contacts()) {
    if (!(c.compressionSpeed > 0.05)) bumpSigns = false;
    if (!(c.normalForce > spec.wheels[0].springK * c.compression)) bumpDamp = false;
  }
  check(bumpSigns && bumpDamp, "compression speed adds bump damping force above the spring force");
  check(spec.wheels[0].damperRebound > spec.wheels[0].damperBump, "rebound damping is stiffer than bump damping");

  // Move up from rest: rebound damping subtracts force and the contact stays compressed enough to hold.
  vh::Vehicle rebound = placedCar(spec, rest, level, g);
  rebound.substep(held, surface, g, 1.0 / 120.0);
  rebound.setVelocityLocal({ 0, 0, 0.5 });
  rebound.substep(held, surface, g, 1.0 / 120.0);
  rebound.substep(held, surface, g, 1.0 / 120.0);
  bool reboundSigns = true, reboundDamp = true;
  for (const vh::WheelContact& c : rebound.contacts()) {
    if (!(c.compressionSpeed < -0.05)) reboundSigns = false;
    if (!(c.normalForce < spec.wheels[0].springK * c.compression)) reboundDamp = false;
  }
  check(reboundSigns && reboundDamp, "extension speed subtracts rebound damping force from the spring force");

  // Rolled chassis: the compressed left side pushes up more. An anti-roll bar adds a restoring roll torque.
  const vh::Quat rolled = vh::multiply(vh::quatFromAxisAngle({ 1, 0, 0 }, 0.08), level);
  auto rolledSubstep = [&](double arb) {
    vh::VehicleSpec s = spec;
    s.chassis.antiRollK = arb;
    vh::Vehicle v = placedCar(s, rest, rolled, g);
    v.substep(held, surface, g, 1.0 / 120.0);
    return v;
  };
  const vh::Vehicle noBar = rolledSubstep(0.0);
  const vh::Vehicle withBar = rolledSubstep(25000.0);
  check(withBar.contacts()[0].compression > withBar.contacts()[1].compression,
        "the rolled left wheel compresses more than the right wheel");
  const double diffNoBar = noBar.contacts()[0].normalForce - noBar.contacts()[1].normalForce;
  const double diffWithBar = withBar.contacts()[0].normalForce - withBar.contacts()[1].normalForce;
  check(diffWithBar > diffNoBar + 10.0, "anti-roll transfer raises the load on the compressed side");
  check(withBar.lastForces().torqueLocal.x < noBar.lastForces().torqueLocal.x - 10.0,
        "anti-roll adds a restoring roll torque toward the unloaded side");
}

void testVehicleCoreFixes() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double g = 9.80665, dt = 1.0 / 120.0;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
  vh::VehicleControlInput held;
  held.brake = 1.0;

  // Anti-roll transfer cannot make a wheel normal load negative.
  {
    vh::VehicleSpec s = spec;
    s.chassis.antiRollK = 1.0e8;
    const vh::Quat rolled = vh::multiply(vh::quatFromAxisAngle({ 1, 0, 0 }, 0.08), level);
    vh::Vehicle v = placedCar(s, rest, rolled, g);
    v.substep(held, SphereQuery(), g, dt);
    bool finiteNonNegative = true;
    for (const vh::WheelContact& c : v.contacts()) {
      if (!std::isfinite(c.normalForce) || c.normalForce < 0.0) finiteNonNegative = false;
    }
    check(finiteNonNegative && v.contacts()[1].normalForce < 1e-6,
          "clamped anti-roll transfer keeps wheel normal loads non-negative");
  }

  // Suspension normal force scales by max(0, dot(chassisUp, hitNormal)).
  {
    const double tilt = 60.0 * 3.14159265358979323846 / 180.0;
    SphereQuery flat(600000.0, 0.0, 0.9, 0.0, 0.02, 0.0);
    SphereQuery tilted(600000.0, 0.0, 0.9, 0.0, 0.02, tilt);
    vh::Vehicle onFlat = placedCar(spec, rest, level, g);
    vh::Vehicle onTilt = placedCar(spec, rest, level, g);
    onFlat.substep(held, flat, g, dt);
    onTilt.substep(held, tilted, g, dt);
    check(near(onTilt.contacts()[0].normalForce, onFlat.contacts()[0].normalForce * std::cos(tilt), 1.0) &&
              onTilt.contacts()[0].normalForce < onFlat.contacts()[0].normalForce * 0.6,
          "suspension normal force scales by the chassis-up and hit-normal support cosine");
  }

  // Low-speed tyre relaxation keeps first-step lateral slip force small instead of jumping to full grip.
  {
    vh::Vehicle v = placedCar(spec, rest, level, g);
    v.setVelocityLocal({ 0.0, 1.0, 0.0 });
    vh::VehicleControlInput in;
    in.throttle = 0.2;
    v.substep(in, SphereQuery(600000.0, 0.0, 0.95), g, dt);
    bool relaxed = true;
    for (const vh::WheelContact& c : v.contacts()) {
      if (!c.grounded || !(c.lateralForce < 0.0) || !std::isfinite(c.lateralForce)) relaxed = false;
      if (std::fabs(c.lateralForce) > 0.25 * 0.95 * c.normalForce) relaxed = false;
    }
    check(relaxed, "low-speed tyre relaxation eases lateral force toward steady grip");
  }

  // Static friction holds a sliding vehicle below 1.5 m/s, but not above it.
  {
    SphereQuery grip(600000.0, 0.0, 0.95);
    vh::Vehicle slow = placedCar(spec, rest, level, g);
    slow.setVelocityLocal({ 1.0, 0.0, 0.0 });
    vh::VehicleControlInput coast;
    for (int i = 0; i < 120; i++) slow.substep(coast, grip, g, dt);
    check(std::fabs(slow.state().velocityLocal.x) < 0.02,
          "static friction hold stops sub-1.5 m/s creep");
    vh::Vehicle faster = placedCar(spec, rest, level, g);
    faster.setVelocityLocal({ 2.0, 0.0, 0.0 });
    faster.substep(coast, grip, g, dt);
    check(faster.state().velocityLocal.x > 1.5, "speeds above 1.5 m/s are not held by static friction");
  }
}

void testKinematicAlongLane() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double R = 600000.0;
  SphereQuery surface(R);
  vh::Vehicle v(spec);
  v.reset(makeAnchor(0, 0, 1, 0.0), vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 }), 9, 3);
  LaneCircle lane{ R };
  double s = 0.0;
  const double newS = vh::stepKinematicAlongLane(v, surface, s, 12.0, 0.5, &circleLanePose, &lane);
  const double theta = 6.0 / R;
  const vh::Vec3 up{ std::sin(theta), 0.0, std::cos(theta) };
  const vh::Vec3 forward{ std::cos(theta), 0.0, -std::sin(theta) };
  check(near(newS, 6.0, 1e-12) && near(s, 6.0, 1e-12) && near(v.state().velocityLocal.x, 12.0, 1e-12),
        "stepKinematicAlongLane advances arc length and body velocity");
  check(near(v.state().anchor.nx, up.x, 1e-9) && near(v.state().anchor.nz, up.z, 1e-9) &&
            near(v.state().anchor.height, 0.0, 1e-6),
        "stepKinematicAlongLane places the double planet anchor on the lane");
  check(vh::dot(vh::rotate(v.state().orientation, { 0, 0, 1 }), up) > 1.0 - 1e-9 &&
            vh::dot(vh::rotate(v.state().orientation, { 1, 0, 0 }), forward) > 1.0 - 1e-9,
        "stepKinematicAlongLane aligns the vehicle up and forward with the lane");
  const double before = s;
  vh::stepKinematicAlongLane(v, surface, s, 12.0, 0.0, &circleLanePose, &lane);
  check(s == before, "stepKinematicAlongLane ignores an invalid time step");
}

void testRoadTier1LaneFollower() {
  road::RoadNetwork net;
  net.chart = planet::Chart::of({ 0, 0, 1 });
  net.body = 0;
  const int n0 = net.addNode({ 0, 0 });
  const int n1 = net.addNode({ 60, 0 });
  const int seg = net.addSegment(n0, n1, { 20, 35 }, { 40, -35 }, 3.5, 0.2, 1.5, 0);
  (void)net.build();
  road::LaneGraph graph;
  bool built = graph.build(net, 0.5, true);
  int edge = -1;
  for (int i = 0; i < int(graph.edges.size()); i++)
    if (graph.edges[size_t(i)].seg == seg && graph.edges[size_t(i)].forward) { edge = i; break; }
  road::LanePath path;
  built = built && edge >= 0 && path.build(net, graph, edge, 1, 0);
  road::Tier1LaneFollower follower;
  const bool bound = built && follower.bind(net, path, 2.0, 9.0, 77, 0);
  bool advanced = false;
  if (bound) {
    const double startS = follower.s;
    const double startX = follower.car.state().anchor.nx;
    const double startZ = follower.car.state().anchor.nz;
    for (int i = 0; i < 24; i++) (void)follower.step(0.25);
    advanced = follower.s > startS + 40.0 &&
               (std::fabs(follower.car.state().anchor.nx - startX) > 1e-5 ||
                std::fabs(follower.car.state().anchor.nz - startZ) > 1e-5);
  }
  bool onSurface = bound;
  if (bound) {
    const sandbox::PlanetAnchor& a = follower.car.state().anchor;
    const planet::D3 dir = planet::unit({ a.nx, a.ny, a.nz });
    double lx = 0, lz = 0;
    net.chart.at(dir, lx, lz);
    const double surfaceH = net.finalLocal(lx, lz, true);
    onSurface = std::isfinite(a.height) && near(a.height, surfaceH, 1e-4) &&
                near(std::sqrt(a.nx * a.nx + a.ny * a.ny + a.nz * a.nz), 1.0, 1e-9);
  }
  check(bound && advanced && onSurface,
        "Tier 1 road lane follower advances along a curved lane and keeps its anchor on the road surface");

  road::TrafficWorld world;
  const bool worldBuilt = world.build(net, 0.5, true);
  world.setCamera(600.0, 0.0);
  const int id = worldBuilt && edge >= 0
                     ? world.spawn(edge, -1, road::trafficProfile(road::kVehicleCar, 1), 2.0, 9.0)
                     : -1;
  bool rail = false, railAdvanced = false, railSurface = false;
  if (id >= 0) {
    const road::TrafficAgent* a = world.findAgent(id);
    rail = a != nullptr && a->tier == road::kTierRail;
    const double startS = a ? a->s : 0.0;
    for (int i = 0; i < 60 && a != nullptr; i++) {
      world.step(0.05);
      a = world.findAgent(id);
      if (!a || !a->active) break;
    }
    if (a) {
      rail = rail && a->tier == road::kTierRail && a->railFollower.active && a->railBoundEdge == a->edge;
      railAdvanced = a->railFollower.s > startS + 20.0 && a->s > startS + 20.0;
      const sandbox::PlanetAnchor& an = a->railFollower.car.state().anchor;
      const planet::D3 dir = planet::unit({ an.nx, an.ny, an.nz });
      double lx = 0, lz = 0;
      net.chart.at(dir, lx, lz);
      railSurface = near(an.height, net.finalLocal(lx, lz, true), 1e-4) &&
                    near(std::sqrt(an.nx * an.nx + an.ny * an.ny + an.nz * an.nz), 1.0, 1e-9);
    }
  }
  check(rail && railAdvanced && railSurface,
        "Tier 1 rail traffic advances with stepKinematicAlongLane and stays on the lane surface");
}

void testSteeringRateAckermannAndSpeedSensitivity() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double g = 9.80665, dt = 1.0 / 120.0;
  SphereQuery surface;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
  vh::Vehicle v = placedCar(spec, rest, level, g);
  vh::VehicleControlInput in;
  in.brake = 1.0;
  in.steer = 1.0;
  v.substep(in, surface, g, dt);
  check(v.steerAngle() > 0.0 && v.steerAngle() <= spec.chassis.steerRate * dt + 1e-9,
        "steering angle is rate limited on the first step");
  for (int i = 0; i < 9; i++) v.substep(in, surface, g, dt);
  const double midAngle = v.steerAngle();
  check(midAngle > 0.15 && midAngle < spec.chassis.maxSteerAngle, "steering angle rises toward its target at the rate limit");
  check(v.wheelSteerAngles().size() == 4 && v.wheelSteerAngles()[0] > v.wheelSteerAngles()[1] &&
            v.wheelSteerAngles()[1] > 0.0,
        "Ackermann makes the inner left wheel turn sharper than the outer right wheel");
  check(near(v.wheelSteerAngles()[2], 0.0, 1e-12) && near(v.wheelSteerAngles()[3], 0.0, 1e-12),
        "non-steered rear wheels keep zero steering angle");
  for (int i = 0; i < 30; i++) v.substep(in, surface, g, dt);
  const double lowSpeedAngle = v.steerAngle();
  check(near(lowSpeedAngle, spec.chassis.maxSteerAngle, 1e-9), "holding steer at rest reaches full low-speed lock");

  // Release: steering returns toward the centre at the return rate.
  vh::VehicleControlInput release;
  release.brake = 1.0;
  v.substep(release, surface, g, dt);
  check(v.steerAngle() < lowSpeedAngle && v.steerAngle() >= 0.0, "releasing steer moves the angle back toward centre");

  // Same raw input at highway speed: maximum angle is scaled down by speed.
  vh::Vehicle fast = placedCar(spec, rest, level, g);
  fast.setVelocityLocal({ 30, 0, 0 });
  vh::VehicleControlInput fastIn;
  fastIn.steer = 1.0;
  for (int i = 0; i < 60; i++) fast.substep(fastIn, surface, g, dt);
  check(fast.steerAngle() > 0.0 && fast.steerAngle() < lowSpeedAngle * 0.25,
        "speed-sensitive steering scales the maximum angle down at highway speed");
}

void testGripRollingResistanceAndBrakeClamp() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double g = 9.80665, dt = 1.0 / 120.0;
  SphereQuery highGrip(600000.0, 0.0, 0.95);
  SphereQuery lowGrip(600000.0, 0.0, 0.20);
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };

  vh::Vehicle sliding = placedCar(spec, rest, level, g);
  sliding.setVelocityLocal({ 10.0, 5.0, 0.0 });
  vh::VehicleControlInput coast;
  sliding.substep(coast, highGrip, g, dt);
  bool circleOk = true, lateralOk = true;
  for (const vh::WheelContact& c : sliding.contacts()) {
    if (!c.grounded) circleOk = false;
    const double f = std::hypot(c.longitudinalForce, c.lateralForce);
    if (f > 0.95 * c.normalForce + 1e-6) circleOk = false;
    if (!(c.lateralForce < 0.0)) lateralOk = false;  // sliding right needs a leftward force
  }
  check(circleOk, "combined tyre force stays inside the friction circle");
  check(lateralOk, "lateral sliding generates an opposing lateral force");

  // High grip accelerates faster than low grip with the same car, engine and controls.
  vh::Vehicle fast = placedCar(spec, rest, level, g);
  vh::Vehicle slow = placedCar(spec, rest, level, g);
  vh::VehicleControlInput launch;
  launch.throttle = 1.0;
  for (int i = 0; i < 240; i++) {
    fast.substep(launch, highGrip, g, dt);
    slow.substep(launch, lowGrip, g, dt);
  }
  check(fast.state().velocityLocal.x > slow.state().velocityLocal.x + 1.0,
        "high-grip ground gives more launch acceleration than low-grip ground");

  // Sand sinks and resists rolling more than stone.
  SphereQuery sand(600000.0, 0.0, 0.55, 0.65, 0.05);
  SphereQuery stone(600000.0, 0.0, 0.90, 0.0, 0.012);
  vh::Vehicle onSand = placedCar(spec, rest, level, g);
  vh::Vehicle onStone = placedCar(spec, rest, level, g);
  onSand.setVelocityLocal({ 8, 0, 0 });
  onStone.setVelocityLocal({ 8, 0, 0 });
  onSand.substep(coast, sand, g, dt);
  onStone.substep(coast, stone, g, dt);
  double sandRoll = 0, stoneRoll = 0;
  for (const vh::WheelContact& c : onSand.contacts()) sandRoll += c.rollingResistance;
  for (const vh::WheelContact& c : onStone.contacts()) stoneRoll += c.rollingResistance;
  check(sandRoll > stoneRoll * 1.5, "sinking sand adds large rolling resistance");

  // Service brakes stop wheel spin and clamp at zero: wheels never rotate backward from braking.
  vh::Vehicle braking = placedCar(spec, rest, level, g);
  braking.setVelocityLocal({ 10, 0, 0 });
  vh::VehicleControlInput brake;
  brake.brake = 1.0;
  for (int i = 0; i < 360; i++) braking.substep(brake, highGrip, g, dt);
  const double speed = std::fabs(braking.state().velocityLocal.x);
  bool noReverseWheel = true;
  for (const vh::WheelContact& c : braking.contacts()) {
    if (c.wheelAngularSpeed < -1e-9) noReverseWheel = false;
  }
  check(speed < 0.3, "service brakes bring the vehicle to rest");
  check(noReverseWheel, "brakes clamp wheel spin at zero instead of spinning wheels backward");
}

void testDrivetrainReverseAndAutomaticHysteresis() {
  const double g = 9.80665, dt = 1.0 / 120.0;
  SphereQuery surface(600000.0, 0.0, 0.95);
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });

  {
    const vh::VehicleSpec spec = vh::makePassengerCarSpec();
    const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
    vh::Vehicle reverse = placedCar(spec, rest, level, g);
    vh::VehicleControlInput in;
    in.throttle = 1.0;
    in.gearRequest = -1;
    for (int i = 0; i < 240; i++) reverse.substep(in, surface, g, dt);
    check(reverse.gear() == -1, "explicit reverse gear request engages reverse");
    check(reverse.state().velocityLocal.x < -0.5, "reverse gear drives the vehicle backward");
    check(reverse.engineRpm() >= spec.drivetrain.idleRpm - 1e-6 &&
              reverse.engineRpm() <= spec.drivetrain.redlineRpm + 1e-6,
          "engine RPM stays clamped between idle and redline in reverse");
  }

  {
    vh::VehicleSpec spec = vh::makePassengerCarSpec();
    spec.chassis.massKg = 1000.0;
    spec.chassis.dragCdA = 0.5;
    spec.drivetrain.torqueCurve = { { 800, 180 }, { 2200, 210 }, { 3500, 190 }, { 4000, 170 } };
    spec.drivetrain.idleRpm = 800.0;
    spec.drivetrain.redlineRpm = 4000.0;
    spec.drivetrain.gearRatios = { -3.0, 2.5, 1.5 };
    spec.drivetrain.finalDriveRatio = 3.0;
    spec.drivetrain.upshiftRpm = 2200.0;
    spec.drivetrain.downshiftRpm = 1000.0;
    spec.drivetrain.shiftDelay = 0.5;
    const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
    vh::Vehicle v = placedCar(spec, rest, level, g);
    vh::VehicleControlInput in;
    in.throttle = 1.0;
    double shiftTime = -1.0, downTime = -1.0;
    bool upshifted = false, downshifted = false, rpmOk = true, stayedOffUntilDelay = true;
    const int steps = int(12.0 / dt);
    for (int i = 0; i < steps; i++) {
      v.substep(in, surface, g, dt);
      const double t = double(i + 1) * dt;
      if (v.engineRpm() < spec.drivetrain.idleRpm - 1e-6 || v.engineRpm() > spec.drivetrain.redlineRpm + 1e-6)
        rpmOk = false;
      if (v.gear() >= 2 && !upshifted) {
        upshifted = true;
        shiftTime = t;
        // A short full-throttle burst right after the shift must not shift again before the delay elapses.
        in.throttle = 1.0;
        for (int k = 0; k < 30; k++) {
          v.substep(in, surface, g, dt);
          if (v.gear() != 2) stayedOffUntilDelay = false;
        }
        vh::VehicleControlInput slow;
        slow.brake = 0.6;
        in = slow;
        continue;
      }
      if (upshifted && !downshifted && v.gear() == 1) {
        downshifted = true;
        downTime = t;
        break;
      }
    }
    check(upshifted, "automatic gearbox upshifts under full throttle");
    check(downshifted, "automatic gearbox downshifts when braking slows the car");
    check(rpmOk, "engine RPM stays between idle and redline during automatic shifts");
    check(stayedOffUntilDelay, "shift delay prevents an immediate second shift");
    check(downTime > shiftTime && downTime - shiftTime >= spec.drivetrain.shiftDelay - dt - 0.02,
          "downshift waits for the shift delay after the upshift");
    check(spec.drivetrain.upshiftRpm > spec.drivetrain.downshiftRpm, "upshift threshold sits above downshift threshold");
  }

  // Engine braking/spin under held brakes never sends RPM outside its clamp.
  {
    const vh::VehicleSpec spec = vh::makePassengerCarSpec();
    const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
    vh::Vehicle v = placedCar(spec, rest, level, g);
    vh::VehicleControlInput in;
    in.throttle = 1.0;
    in.brake = 1.0;
    for (int i = 0; i < 240; i++) v.substep(in, surface, g, dt);
    check(v.engineRpm() >= spec.drivetrain.idleRpm - 1e-6 &&
              v.engineRpm() <= spec.drivetrain.redlineRpm + 1e-6,
          "held brakes with full throttle keep engine RPM clamped");
    check(std::fabs(v.state().velocityLocal.x) < 0.1, "brakes hold the car against full throttle");
    bool noReverseWheel = true;
    for (const vh::WheelContact& c : v.contacts()) if (c.wheelAngularSpeed < -1e-9) noReverseWheel = false;
    check(noReverseWheel, "wheel spin stays clamped at zero against brakes and throttle");
  }
}

void testSleepWakeAndStaticRecord() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double g = 9.80665, dt = 1.0 / 120.0;
  SphereQuery surface;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
  vh::Vehicle v = placedCar(spec, rest, level, g, 42, 7);
  vh::VehicleControlInput idle;
  for (int i = 0; i < 3; i++) v.step(idle, surface, g, 0.25);
  check(!v.asleep(), "a settled car is still active before the sleep delay");
  for (int i = 0; i < 3; i++) v.step(idle, surface, g, 0.25);
  check(v.asleep(), "a settled parked car sleeps after the sleep delay");
  check(v.parkedRecord().valid && v.parkedRecord().id == 42 && v.parkedRecord().body == 7,
        "sleeping car keeps a static record with its id and body");
  check(near(v.parkedRecord().anchor.nx, v.state().anchor.nx, 1e-12) &&
            near(v.parkedRecord().anchor.height, v.state().anchor.height, 1e-9),
        "static record keeps the full double planet anchor");
  const vh::VehicleForces sleepingForces = v.step(idle, surface, g, 0.25);
  check(sleepingForces.forcePlanet.x == 0 && sleepingForces.forcePlanet.y == 0 &&
            sleepingForces.forcePlanet.z == 0,
        "sleeping car outputs no forces and uses no solver step");
  check(v.asleep() && v.state().velocityLocal.x == 0 && v.state().angularVelocityLocal.x == 0,
        "sleeping car stays asleep and motionless under zero input");

  // A bump wakes it and imparts linear and angular velocity; the static record is invalidated.
  v.bump({ spec.chassis.massKg * 2.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 });
  check(!v.asleep(), "a bump wakes a sleeping car");
  check(near(v.state().velocityLocal.x, 2.0, 1e-6), "bump impulse changes body-local velocity");
  check(v.state().angularVelocityLocal.y > 0.0, "an offset bump adds angular velocity");
  check(!v.parkedRecord().valid, "waking clears the static record");

  // Control input also wakes a parked car.
  vh::Vehicle w = placedCar(spec, rest, level, g, 43, 2);
  for (int i = 0; i < 6; i++) w.step(idle, surface, g, 0.25);
  check(w.asleep(), "second parked car sleeps");
  vh::VehicleControlInput drive;
  drive.throttle = 0.4;
  for (int i = 0; i < 2; i++) w.step(drive, surface, g, 0.25);
  check(!w.asleep(), "control input wakes a sleeping car");
  check(w.state().velocityLocal.x > 0.05, "woken car accelerates from control input");
  check(!w.parkedRecord().valid, "woken car no longer has a static record");
}

void testCurvedPlanetDriveAndMoonGravity() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double dt = 1.0 / 120.0;
  const double R = 600000.0;
  SphereQuery surface(R);
  // Start far from the +Y pole. Forward is a tangent direction, not global +Y.
  const sandbox::PlanetAnchor rest = makeAnchor(0.3, 0.7, 0.64, 0.0);
  vh::Vec3 up = anchorUp(rest);
  vh::Vec3 forward = vh::normalized(vh::Vec3{ -0.7, 0.3, 0.0 } - up * vh::dot(vh::Vec3{ -0.7, 0.3, 0.0 }, up));
  const vh::Quat q = vh::orientationFromUpForward(up, forward);
  const sandbox::PlanetAnchor start{ up.x, up.y, up.z, staticHeightAboveGround(spec, 9.80665) };
  vh::Vehicle v = placedCar(spec, start, q, 9.80665);
  vh::VehicleControlInput in;
  in.throttle = 1.0;
  for (int i = 0; i < 240; i++) v.substep(in, surface, 9.80665, dt);
  check(v.state().velocityLocal.x > 2.0, "the car accelerates in body forward on a curved planet");
  const vh::Vec3 newUp = anchorUp(v.state().anchor);
  check(vh::dot(newUp, up) < 1.0 - 1e-13, "driving moves the anchor to a new radial direction");
  check(std::fabs(v.state().anchor.height - start.height) < 0.4, "the car stays close to the ground while driving");
  check(vh::dot(vh::rotate(v.state().orientation, { 0, 0, 1 }), newUp) > 0.98,
        "the chassis stays aligned with the local radial up while driving");
  // Gravity points along -n: after a free-fall step the body-local up velocity is negative and height drops.
  vh::Vehicle planetFall = placedCar(spec, sandbox::PlanetAnchor{ up.x, up.y, up.z, 8.0 }, q, 9.80665);
  vh::Vehicle moonFall = placedCar(spec, sandbox::PlanetAnchor{ up.x, up.y, up.z, 8.0 }, q, 9.80665);
  vh::VehicleControlInput none;
  for (int i = 0; i < 60; i++) {
    planetFall.substep(none, surface, 9.80665, dt);
    moonFall.substep(none, surface, 1.62, dt);
  }
  check(planetFall.state().velocityLocal.z < -2.0 && planetFall.state().anchor.height < 7.9,
        "planet gravity pulls the chassis toward -n");
  check(moonFall.state().velocityLocal.z < 0.0 && moonFall.state().velocityLocal.z > planetFall.state().velocityLocal.z,
        "moon gravity pulls less than planet gravity on the same chassis");
  check(moonFall.state().anchor.height > planetFall.state().anchor.height,
        "the same chassis falls slower on the moon");
}

void testWorldSurfaceQueryAndTunnels() {
  sandbox::AnalyticAdapter world(0);
  const sandbox::PlanetAnchor flat = makeAnchor(0.2, 0.9, 0.3, 0.0);
  sandbox::PlanetAnchor ground{ flat.nx, flat.ny, flat.nz, world.groundHeight(toSandbox(flat)) };
  vh::WorldSurfaceQuery q(world);
  check(near(q.planetRadius(), world.radius(), 1e-9), "WorldSurfaceQuery exposes the adapter radius");
  sandbox::PlanetAnchor above = ground;
  above.height += 2.0;
  vh::SurfaceHit hit;
  const bool ok = q.castRay(above, -anchorUp(above), 10.0, hit);
  check(ok && hit.hit, "WorldSurfaceQuery hits the live heightfield");
  if (ok) {
    check(near(hit.distance, 2.0, 0.25), "heightfield hit distance is about the height above ground");
    check(near(hit.height, ground.height, 0.25), "heightfield hit reports the ground height over sea");
    check(hit.friction > 0.0 && hit.friction <= 2.0 && hit.sink >= 0.0 && hit.sink <= 1.0,
          "heightfield hit reports material friction and sink");
    vh::SurfaceHit wetHit;
    q.conditions.wetness = 1.0;
    q.castRay(above, -anchorUp(above), 10.0, wetHit);
    check(wetHit.hit && wetHit.friction < hit.friction, "wetness lowers the queried surface friction");
    q.conditions = vh::SurfaceConditions{};
  }

  // A tunnel floor below untouched ground: the heightfield is above it, but a ray from inside the bore hits the floor.
  std::vector<sandbox::ExcavationRecord> nodes;
  sandbox::ExcavationRecord node;
  node.id = 5;
  node.body = 0;
  node.nx = flat.nx; node.ny = flat.ny; node.nz = flat.nz;
  node.radius = 3.0;
  node.height = ground.height - 8.0;
  node.kind = static_cast<uint8_t>(sandbox::ExcavationKind::Tunnel);
  nodes.push_back(node);
  const double floor = node.height - node.radius;
  sandbox::PlanetAnchor inBore{ flat.nx, flat.ny, flat.nz, floor + 1.5 };
  vh::WorldSurfaceQuery tq(world, nullptr, &nodes);
  vh::SurfaceHit thit;
  const bool tok = tq.castRay(inBore, -anchorUp(inBore), 8.0, thit);
  check(tok && thit.hit, "WorldSurfaceQuery hits a tunnel floor from inside the bore");
  if (tok) {
    check(near(thit.height, floor, 0.05), "tunnel floor hit reports the tunnel floor height");
    check(near(thit.distance, 1.5, 0.05), "tunnel floor hit distance matches the height above the floor");
    check(vh::dot(thit.normal, anchorUp(inBore)) > 0.99, "tunnel floor normal points outward along the radial");
    check(thit.friction > 0.0 && thit.material != sandbox::Material::None, "tunnel floor carries rock friction and material");
  }
}

double vesselAnchorHeightForHullOrigin(const vh::VesselSpec& spec, double waterHeight, double hullOriginHeight) {
  return waterHeight + hullOriginHeight + spec.hull.comLocal.z;
}

vh::Vessel placedVessel(const vh::VesselSpec& spec, double hullOriginHeight, const vh::Quat& q,
                        double waterHeight = 0.0) {
  vh::Vessel v(spec);
  v.reset({ 0, 0, 1, vesselAnchorHeightForHullOrigin(spec, waterHeight, hullOriginHeight) }, q, 1, 0);
  return v;
}

void testWaterQueriesAndHullBuoyancy() {
  const double R = 600000.0, g = 9.80665;
  vh::FlatWaterQuery flat(R, 0.0, g);
  const sandbox::PlanetAnchor probe = makeAnchor(0.3, 0.7, 0.64, 0.0);
  vh::WaterSample sample;
  check(flat.sampleWater(probe, 0.0, sample) && near(sample.height, 0.0) &&
            near(vh::dot(sample.normalPlanet, anchorUp(probe)), 1.0, 1e-9) &&
            vh::lengthOf(sample.velocityPlanet) < 1e-12,
        "flat water query returns a level surface with zero velocity");
  check(near(flat.localGravityMps2(probe), g, 1e-9), "flat water query exposes local gravity");
  vh::WaveWaterQuery wave(R, 0.0, 0.4, 24.0, 4.0, g);
  vh::WaterSample w0, w1;
  const bool w0ok = wave.sampleWater(probe, 0.0, w0);
  const bool w1ok = wave.sampleWater(probe, 1.0, w1);
  check(w0ok && w1ok && std::fabs(w0.height - w1.height) > 0.1 && near(vh::lengthOf(w0.normalPlanet), 1.0, 1e-9) &&
            vh::lengthOf(w0.velocityPlanet) > 1e-6,
        "wave query changes height over time and returns a normal and orbital velocity");

  const vh::VehicleSpec base = vh::makePassengerCarSpec();
  (void)base;
  const vh::VesselSpec boatSpec = vh::makeBoatSpec();
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  vh::Vessel deep = placedVessel(boatSpec, -0.5, level);
  deep.substep({}, flat, g, 1.0 / 120.0);
  check(deep.lastForces().buoyancyForceN > boatSpec.hull.massKg * g,
        "a deeply submerged boat gets more buoyancy than its weight");
  check(deep.lastForces().submergedAreaM2 > 0.0 && deep.lastForces().submergedFraction > 0.0 &&
            deep.lastForces().submergedFraction <= 1.0,
        "submerged hull triangles report wetted area and fraction");
  check(std::isfinite(deep.lastForces().forcePlanet.z) && deep.lastForces().forceLocal.z > 0.0,
        "buoyancy pushes along local planet up");

  vh::VesselSpec freshSpec = boatSpec;
  freshSpec.hull.waterDensityKgM3 = 1000.0;
  vh::Vessel fresh = placedVessel(freshSpec, -0.5, level);
  vh::Vessel salt = placedVessel(boatSpec, -0.5, level);
  fresh.substep({}, flat, g, 1.0 / 120.0);
  salt.substep({}, flat, g, 1.0 / 120.0);
  check(salt.lastForces().buoyancyForceN > fresh.lastForces().buoyancyForceN * 1.02,
        "salt water gives about 2.5 percent more buoyancy than fresh water");

  const vh::Quat rolled = vh::multiply(vh::quatFromAxisAngle({ 1, 0, 0 }, 0.10), level);
  vh::Vessel heeled = placedVessel(boatSpec, -0.35, rolled);
  heeled.substep({}, flat, g, 1.0 / 120.0);
  check(heeled.lastForces().torqueLocal.x < -1.0, "a heeled boat gets a restoring roll torque from shifted buoyancy");
  check(std::fabs(heeled.lastForces().rightingArmM) > 1e-4, "the buoyancy centre produces a righting arm");
}

void testWorldWaterQueryUsesRealSea() {
  sandbox::AnalyticAdapter world(0);
  vh::WorldWaterQuery water(world, 1.0, 0.0);
  const double R = world.radius();
  check(near(water.planetRadius(), R, 1e-9), "WorldWaterQuery exposes the world radius");

  sandbox::PlanetAnchor ocean{}, land{};
  bool foundOcean = false, foundLand = false;
  for (int iy = -12; iy <= 12 && (!foundOcean || !foundLand); iy++) {
    for (int ix = -12; ix <= 12 && (!foundOcean || !foundLand); ix++) {
      const double y = iy / 12.0 * 0.85, a = ix / 12.0 * 3.14159265358979323846;
      const double r = std::sqrt(std::max(0.0, 1.0 - y * y));
      const sandbox::PlanetAnchor d = makeAnchor(r * std::cos(a), y, r * std::sin(a), 0.0);
      const double ground = world.groundHeight(d);
      if (!foundOcean && ground < -12.0) { ocean = d; foundOcean = true; }
      if (!foundLand && ground > 10.0) { land = d; foundLand = true; }
    }
  }
  check(foundOcean && foundLand, "the analytic planet has deep sea and high land to test against");
  if (foundOcean) {
    vh::WaterSample s0, s1, flat;
    const bool ok0 = water.sampleWater(ocean, 0.0, s0);
    const bool ok1 = water.sampleWater(ocean, 1.0, s1);
    check(ok0 && ok1 && s0.valid, "WorldWaterQuery returns water over low ground");
    check(s0.height > -1.0 && s0.height < 1.0, "world sea height stays near sea level over deep ocean");
    check(std::fabs(s0.height - s1.height) > 1e-4, "world waves change height with time");
    check(near(vh::lengthOf(s0.normalPlanet), 1.0, 1e-9), "world wave normal is a unit vector");
    check(vh::lengthOf(s0.velocityPlanet) > 1e-6, "world waves return a water particle velocity");
    check(vh::dot(s0.normalPlanet, anchorUp(ocean)) < 0.9999999, "wave slope tilts the world water normal");
    const double g = water.localGravityMps2(ocean);
    check(near(g, world.surfaceGravityMps2(ocean), 1e-9), "WorldWaterQuery exposes world local gravity");
    water.waveHeightFactor = 0.0;
    const bool flatOk = water.sampleWater(ocean, 0.0, flat);
    check(flatOk && near(flat.height, 0.0, 1e-12) && near(vh::dot(flat.normalPlanet, anchorUp(ocean)), 1.0, 1e-9) &&
              vh::lengthOf(flat.velocityPlanet) < 1e-12,
          "zero wave height gives a level sea that still follows world gravity and coast");
    water.waveHeightFactor = 1.0;
  }
  if (foundLand) {
    vh::WaterSample dry;
    check(!water.sampleWater(land, 0.0, dry) && !dry.valid, "WorldWaterQuery returns no water on high land");
  }

  if (foundOcean) {
    const vh::VesselSpec boatSpec = vh::makeBoatSpec();
    const vh::Vec3 up = anchorUp(ocean);
    const vh::Vec3 hint = vh::Vec3{ 0, 1, 0 } - up * up.y;
    const vh::Vec3 forward = vh::normalized(vh::lengthOf(hint) > 1e-6 ? hint : vh::Vec3{ 1, 0, 0 });
    const vh::Quat q = vh::orientationFromUpForward(up, forward);
    vh::WaterSample s;
    water.sampleWater(ocean, 0.0, s);
    vh::Vessel boat(boatSpec);
    boat.reset({ up.x, up.y, up.z, s.height - 0.5 + boatSpec.hull.comLocal.z }, q, 1, 0);
    const vh::VesselForces f = boat.substep({}, water, 1.0 / 120.0);
    check(f.buoyancyForceN > boatSpec.hull.massKg * water.localGravityMps2(ocean),
          "a boat in world water gets buoyancy from the real sea");
  }
}

void testVesselDemoSpawnsAndDrives() {
  sandbox::AnalyticAdapter world(0);
  vh::WorldWaterQuery water(world, 1.0, 0.0);
  sandbox::PlanetAnchor ocean{};
  bool foundOcean = false;
  for (int iy = -12; iy <= 12 && !foundOcean; iy++) {
    for (int ix = -12; ix <= 12 && !foundOcean; ix++) {
      const double y = iy / 12.0 * 0.85, a = ix / 12.0 * 3.14159265358979323846;
      const double r = std::sqrt(std::max(0.0, 1.0 - y * y));
      const sandbox::PlanetAnchor d = makeAnchor(r * std::cos(a), y, r * std::sin(a), 0.0);
      if (world.groundHeight(d) < -12.0) { ocean = d; foundOcean = true; }
    }
  }
  check(foundOcean, "the vessel demo test has open sea");
  if (!foundOcean) return;

  vh::VesselDemo demo;
  check(demo.spawnNear(world, water, ocean), "the vessel demo finds water and spawns all three vessels");
  check(demo.fleet().liveSlotCount() == 3 && demo.fleet().parkedCount() == 0,
        "the demo registers three live fleet vessels");
  check(demo.spec(0).type == vh::VesselType::Boat && demo.spec(1).type == vh::VesselType::Kayak &&
            demo.spec(2).type == vh::VesselType::JetSki,
        "the demo has one boat, one kayak and one jet ski");
  check(demo.vessel(0).spec().type == vh::VesselType::Boat &&
            demo.vessel(1).spec().type == vh::VesselType::Kayak &&
            demo.vessel(2).spec().type == vh::VesselType::JetSki,
        "the demo vessels use their own hull specs");
  check(demo.activeIndex() == 0, "the boat is the first active demo vessel");
  demo.select(2);
  check(demo.activeIndex() == 2 && demo.activeVessel().spec().type == vh::VesselType::JetSki,
        "selecting the jet ski makes it the active demo vessel");

  vh::VesselControlInput control;
  control.throttle = 1.0;
  control.steer = 0.6;
  control.strokeActive = true;
  for (int i = 0; i < 120; i++) demo.step(control, water, 1.0 / 120.0);
  check(vh::lengthOf(demo.vessel(2).state().velocityLocal) > 0.5,
        "the demo throttle drives the active vessel on world water");
  check(std::fabs(demo.vessel(0).state().velocityLocal.x) < 0.5,
        "idle demo vessels do not take the active throttle");
}

void testWindAndStormRaiseWaves() {
  sandbox::AnalyticAdapter world(0);
  vh::WorldWaterQuery water(world, 1.0, 0.0);
  sandbox::PlanetAnchor ocean{};
  bool foundOcean = false;
  for (int iy = -12; iy <= 12 && !foundOcean; iy++) {
    for (int ix = -12; ix <= 12 && !foundOcean; ix++) {
      const double y = iy / 12.0 * 0.85, a = ix / 12.0 * 3.14159265358979323846;
      const double r = std::sqrt(std::max(0.0, 1.0 - y * y));
      const sandbox::PlanetAnchor d = makeAnchor(r * std::cos(a), y, r * std::sin(a), 0.0);
      if (world.groundHeight(d) < -12.0) { ocean = d; foundOcean = true; }
    }
  }
  check(foundOcean, "the wave test has open sea");
  if (!foundOcean) return;
  auto range = [&](const vh::WorldWaterQuery& q) {
    double lo = 1e9, hi = -1e9;
    for (int i = 0; i < 360; i++) {
      vh::WaterSample s;
      if (q.sampleWater(ocean, 30.0 + i * 0.05, s) && s.valid) { lo = std::min(lo, s.height); hi = std::max(hi, s.height); }
    }
    return hi - lo;
  };
  water.setWindMps(0.0);
  const double calm = range(water);
  water.setWindMps(18.0);
  const double windy = range(water);
  check(windy > calm * 1.5, "increasing wind raises the wave height range");
  water.setWindMps(0.0);
  const vh::Vec3 eye = vh::normalized(vh::Vec3{ ocean.nx, ocean.ny, ocean.nz });
  water.setStorm(eye, 80.0, 2.2);
  const double storm = range(water);
  check(storm > calm * 2.0, "a nearby hurricane raises the local wave height");
  water.setStorm(-eye, 200.0, 2.2);
  const double farStorm = range(water);
  check(storm > farStorm * 1.3, "storm waves fade with distance from the eye");
  water.clearStorm();
  check(near(range(water), calm, 1e-6), "clearing the storm restores the calm sea");
}

void testHullPartialSubmersionAndSlamming() {
  const double g = 9.80665, dt = 1.0 / 120.0;
  vh::FlatWaterQuery flat;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const vh::VesselSpec spec = vh::makeBoatSpec();
  vh::Vessel shallow = placedVessel(spec, 0.10, level);
  vh::Vessel deep = placedVessel(spec, -0.30, level);
  shallow.substep({}, flat, g, dt);
  deep.substep({}, flat, g, dt);
  check(shallow.lastForces().submergedAreaM2 > 0.0 && shallow.lastForces().submergedFraction > 0.0 &&
            shallow.lastForces().submergedFraction < 1.0,
        "a partially submerged hull clips triangles against the water surface");
  check(deep.lastForces().submergedAreaM2 > shallow.lastForces().submergedAreaM2,
        "deeper immersion increases the clipped underwater area");

  vh::Vessel splash = placedVessel(spec, 0.45, level);
  splash.setVelocityLocal({ 0, 0, -4.0 });
  double maxSlam = 0.0;
  for (int i = 0; i < 40; i++) maxSlam = std::max(maxSlam, splash.substep({}, flat, g, dt).slammingForceN);
  check(maxSlam > 0.0, "a hull entering the water receives an upward wave-slam force");
}

void testBoatPlaningRudderAndHullSpeed() {
  const double g = 9.80665, dt = 1.0 / 120.0;
  vh::FlatWaterQuery flat;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const vh::VesselSpec boat = vh::makeBoatSpec();
  vh::Vessel planing = placedVessel(boat, 0.0, level);
  planing.setVelocityLocal({ 8, 0, 0 });
  const vh::VesselForces planingForces = planing.substep({}, flat, g, dt);
  check(planingForces.planingLiftN > 0.0, "angled bottom faces make upward planing lift at speed");
  const vh::VesselSpec displacement = vh::makeDisplacementBoatSpec();
  vh::Vessel heavy = placedVessel(displacement, 0.0, level);
  heavy.setVelocityLocal({ 8, 0, 0 });
  const vh::VesselForces heavyForces = heavy.substep({}, flat, g, dt);
  check(heavyForces.planingLiftN == 0.0, "the displacement preset has no planing lift");

  vh::VesselSpec noWave = boat;
  noWave.hull.waveMakingCdA = 0.0;
  vh::Vessel waveDrag = placedVessel(boat, 0.0, level);
  vh::Vessel noWaveDrag = placedVessel(noWave, 0.0, level);
  waveDrag.setVelocityLocal({ 10, 0, 0 });
  noWaveDrag.setVelocityLocal({ 10, 0, 0 });
  waveDrag.substep({}, flat, g, dt);
  noWaveDrag.substep({}, flat, g, dt);
  check(waveDrag.state().velocityLocal.x < noWaveDrag.state().velocityLocal.x - 1e-4 ||
            waveDrag.lastForces().dragForceN > noWaveDrag.lastForces().dragForceN + 1.0,
        "hull-speed wave-making drag climbs faster than plain drag");

  vh::VehicleControlInput unused;
  (void)unused;
  vh::VesselControlInput poweredIn;
  poweredIn.throttle = 1.0;
  poweredIn.steer = 1.0;
  vh::VesselControlInput coastIn;
  coastIn.steer = 1.0;
  vh::Vessel powered = placedVessel(boat, 0.10, level);
  vh::Vessel coast = placedVessel(boat, 0.10, level);
  powered.setVelocityLocal({ 4, 0, 0 });
  coast.setVelocityLocal({ 4, 0, 0 });
  powered.substep(poweredIn, flat, g, dt);
  coast.substep(coastIn, flat, g, dt);
  check(powered.lastForces().propulsionForceN > 0.0 && powered.state().angularVelocityLocal.z < -1e-5,
        "a boat with left rudder turns left under power");
  check(std::fabs(powered.state().angularVelocityLocal.z) > std::fabs(coast.state().angularVelocityLocal.z) * 1.1,
        "prop wash adds rudder turning force over a coasting boat");
}

void testKayakDirectionalDragPaddleAndStability() {
  const double g = 9.80665, dt = 1.0 / 120.0;
  vh::FlatWaterQuery flat;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const vh::VesselSpec spec = vh::makeKayakSpec();
  vh::Vessel forward = placedVessel(spec, 0.0, level);
  vh::Vessel sideways = placedVessel(spec, 0.0, level);
  forward.setVelocityLocal({ 6, 0, 0 });
  sideways.setVelocityLocal({ 0, 6, 0 });
  forward.substep({}, flat, g, dt);
  sideways.substep({}, flat, g, dt);
  check(std::fabs(forward.state().velocityLocal.x) > std::fabs(sideways.state().velocityLocal.y),
        "low forward drag and high sideways drag keep the kayak tracking straight");

  const vh::Quat smallRoll = vh::multiply(vh::quatFromAxisAngle({ 1, 0, 0 }, 0.08), level);
  const vh::Quat largeRoll = vh::multiply(vh::quatFromAxisAngle({ 1, 0, 0 }, 0.25), level);
  vh::Vessel smallHeel = placedVessel(spec, -0.25, smallRoll);
  vh::Vessel largeHeel = placedVessel(spec, -0.25, largeRoll);
  smallHeel.substep({}, flat, g, dt);
  largeHeel.substep({}, flat, g, dt);
  const vh::VesselForces smallForces = smallHeel.lastForces();
  const vh::VesselForces largeForces = largeHeel.lastForces();
  check(smallForces.torqueLocal.x < 0.0 && largeForces.torqueLocal.x < 0.0,
        "kayak buoyancy gives a restoring roll torque at small and large heel");
  check(std::fabs(largeForces.rightingArmM) >= std::fabs(smallForces.rightingArmM) * 0.95 &&
            std::fabs(largeForces.rightingArmM) > 1e-4,
        "the flared kayak hull tracks a growing righting arm with heel");

  vh::VesselControlInput centered;
  centered.throttle = 1.0;
  centered.strokeActive = true;
  vh::VesselControlInput sweep = centered;
  sweep.steer = 1.0;
  vh::Vessel straight = placedVessel(spec, 0.05, level);
  vh::Vessel turning = placedVessel(spec, 0.05, level);
  for (int i = 0; i < 24; i++) {
    straight.substep(centered, flat, g, dt);
    turning.substep(sweep, flat, g, dt);
  }
  check(straight.lastForces().propulsionForceN > 0.0 && straight.state().velocityLocal.x > 0.05,
        "a centred paddle stroke drives the kayak forward");
  check(std::fabs(straight.state().angularVelocityLocal.z) <
            std::fabs(turning.state().angularVelocityLocal.z) * 0.2,
        "a stroke near the hull drives straight with almost no yaw");
  check(turning.state().velocityLocal.x > 0.05 && turning.state().angularVelocityLocal.z < -0.01,
        "an off-centre sweep stroke turns the kayak sharply");
}

void testJetSkiThrustSteeringAirborneAndLean() {
  const double g = 9.80665, dt = 1.0 / 120.0;
  vh::FlatWaterQuery flat;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const vh::VesselSpec spec = vh::makeJetSkiSpec();
  vh::VesselControlInput full;
  full.throttle = 1.0;
  vh::Vessel rest = placedVessel(spec, 0.10, level);
  rest.substep(full, flat, g, dt);
  check(rest.jetIntakeSubmerged(), "the jet-ski intake is submerged at rest");
  const double thrustAtRest = rest.lastForces().propulsionForceN;
  check(thrustAtRest > 0.0, "the waterjet makes momentum-flux thrust at rest");
  vh::Vessel moving = placedVessel(spec, 0.10, level);
  moving.setVelocityLocal({ 8, 0, 0 });
  moving.substep(full, flat, g, dt);
  check(moving.lastForces().propulsionForceN > 0.0 &&
            moving.lastForces().propulsionForceN < thrustAtRest,
        "jet thrust tapers as forward speed rises");

  vh::VesselControlInput poweredIn;
  poweredIn.throttle = 1.0;
  poweredIn.steer = 1.0;
  vh::VesselControlInput coastIn;
  coastIn.steer = 1.0;
  vh::Vessel powered = placedVessel(spec, 0.10, level);
  vh::Vessel unpowered = placedVessel(spec, 0.10, level);
  powered.setVelocityLocal({ 3, 0, 0 });
  unpowered.setVelocityLocal({ 3, 0, 0 });
  powered.substep(poweredIn, flat, g, dt);
  unpowered.substep(coastIn, flat, g, dt);
  check(powered.lastForces().propulsionForceN > 0.0 && powered.state().angularVelocityLocal.z < -1e-5,
        "the swivelled jet nozzle turns the craft left under throttle");
  check(unpowered.lastForces().propulsionForceN == 0.0 &&
            std::fabs(unpowered.state().angularVelocityLocal.z) <
                std::fabs(powered.state().angularVelocityLocal.z) * 0.05,
        "releasing the throttle cuts thrust and removes jet steering authority");

  vh::Vessel air = placedVessel(spec, 1.0, level);
  vh::VesselControlInput airIn;
  airIn.throttle = 1.0;
  airIn.steer = 1.0;
  for (int i = 0; i < 30; i++) air.substep(airIn, flat, g, dt);
  check(!air.jetIntakeSubmerged() && air.lastForces().propulsionForceN == 0.0,
        "an airborne intake unloads the pump and cuts thrust");
  check(air.engineRpm() > rest.engineRpm() + 1000.0, "unloaded airborne pump lets engine RPM climb");

  vh::Vessel lean = placedVessel(spec, 0.10, level);
  vh::VesselControlInput leanIn;
  leanIn.steer = 1.0;
  for (int i = 0; i < 60; i++) lean.substep(leanIn, flat, g, dt);
  check(lean.comLocal().y < spec.hull.comLocal.y - 0.02, "left steering shifts rider centre of mass to the left");
}

void testVesselSleepStaticRecordAndFleet() {
  const double g = 9.80665, dt = 1.0 / 120.0;
  vh::FlatWaterQuery flat;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const vh::VesselSpec spec = vh::makeBoatSpec();
  vh::Vessel a = placedVessel(spec, 0.0, level);
  vh::Vessel b = placedVessel(spec, 0.0, level);
  vh::Vessel c = placedVessel(spec, 0.0, level);
  a.reset({ 0, 0, 1, vesselAnchorHeightForHullOrigin(spec, 0.0, 0.0) }, level, 11, 2);
  b.reset({ 0, 0, 1, vesselAnchorHeightForHullOrigin(spec, 0.0, 0.0) }, level, 12, 2);
  c.reset({ 0, 0, 1, vesselAnchorHeightForHullOrigin(spec, 0.0, 0.0) }, level, 13, 2);
  vh::VesselFleet fleet;
  check(vh::VesselFleet::MaxLiveSlots == 224, "the vessel fleet exposes 224 live vessel slots");
  check(fleet.add(a) && fleet.add(b) && fleet.add(c), "the vessel fleet registers active vessels");
  check(fleet.liveSlotCount() == 3 && fleet.parkedCount() == 0, "active vessels take live slots on registration");

  vh::VesselControlInput idle;
  for (int i = 0; i < 40 && !(a.asleep() && b.asleep()); i++) {
    a.step(idle, flat, g, 0.25);
    b.step(idle, flat, g, 0.25);
  }
  check(a.asleep() && b.asleep(), "a settled floating vessel sleeps after the sleep delay");
  check(a.parkedRecord().valid && a.parkedRecord().id == 11 && a.parkedRecord().body == 2,
        "a sleeping vessel keeps a static record with its id and body");
  check(near(a.parkedRecord().anchor.nx, a.state().anchor.nx, 1e-12) &&
            near(a.parkedRecord().anchor.height, a.state().anchor.height, 1e-9) &&
            near(a.parkedRecord().orientation.x, a.state().orientation.x, 1e-12),
        "a vessel static record copies its anchor and orientation");
  const vh::VesselForces sleepingForces = a.step(idle, flat, g, 0.25);
  check(sleepingForces.forcePlanet.x == 0.0 && sleepingForces.forcePlanet.y == 0.0 &&
            sleepingForces.forcePlanet.z == 0.0 && sleepingForces.buoyancyForceN == 0.0,
        "a sleeping vessel outputs no forces and uses no solver step");
  check(a.asleep() && a.state().velocityLocal.x == 0.0 && a.state().angularVelocityLocal.z == 0.0,
        "a sleeping vessel stays asleep and motionless under zero input");

  fleet.sync();
  check(fleet.liveSlotCount() == 1 && fleet.parkedCount() == 2,
        "sleeping floating vessels leave live slots and become static records");
  check(fleet.find(11) == &a && fleet.find(12) == &b && fleet.find(13) == &c,
        "the vessel fleet finds parked and live vessels by id");
  vh::Vessel* entered = fleet.enter(11);
  check(entered == &a && !a.asleep() && !a.parkedRecord().valid && fleet.liveSlotCount() == 2 &&
            fleet.parkedCount() == 1,
        "player entry wakes a parked vessel into a live slot and clears its static record");
  vh::Vessel* bumped = fleet.bump(12, { spec.hull.massKg * 2.0, 0.0, 0.0 });
  check(bumped == &b && !b.asleep() && near(b.state().velocityLocal.x, 2.0, 0.01) &&
            !b.parkedRecord().valid && fleet.liveSlotCount() == 3 && fleet.parkedCount() == 0,
        "a bump wakes a parked vessel into a live slot and applies the impulse");
  vh::Vessel duplicate(spec);
  duplicate.reset({ 0, 0, 1, 0.0 }, level, 11, 2);
  check(!fleet.add(duplicate), "the vessel fleet rejects a duplicate vessel id");

  // Steering alone is control input and wakes a sleeping vessel.
  a.wake();
  for (int i = 0; i < 40 && !a.asleep(); i++) a.step(idle, flat, g, 0.25);
  vh::VesselControlInput steer;
  steer.steer = 1.0;
  a.step(steer, flat, g, 0.25);
  check(!a.asleep(), "control input wakes a sleeping vessel");

  std::vector<vh::Vessel> many;
  many.reserve(225);
  for (int i = 0; i < 225; i++) {
    many.emplace_back(spec);
    many.back().reset({ 0, 0, 1, 0.0 }, level, uint64_t(200 + i), 2);
  }
  vh::VesselFleet full;
  int accepted = 0;
  for (vh::Vessel& vessel : many) if (full.add(vessel)) accepted++;
  check(accepted == 224 && full.liveSlotCount() == vh::VesselFleet::MaxLiveSlots,
        "active vessels stop at the 224 live slot cap");
  for (int i = 0; i < 40 && !many[0].asleep(); i++) many[0].step(idle, flat, g, 0.25);
  full.sync();
  check(many[0].asleep() && full.liveSlotCount() == 223 && full.parkedCount() == 1,
        "a sleeping vessel frees its live slot for another active vessel");
  check(full.add(many[224]) && full.liveSlotCount() == 224,
        "the freed live slot accepts a new active vessel");
  (void)dt;
}

void testSpringDamperPacejkaAndLoadSensitivity() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double g = 9.80665, dt = 1.0 / 120.0;
  const double cornerMass = spec.chassis.massKg / double(spec.wheels.size());
  const double ccrit = vh::criticalDamping(spec.wheels[0].springK, cornerMass);
  check(near(ccrit, std::sqrt(4.0 * spec.wheels[0].springK * cornerMass), 1e-9),
        "critical damping is 2 sqrt(k m) for one corner");
  const double bumpRatio = vh::dampingRatio(spec.wheels[0].damperBump, spec.wheels[0].springK, cornerMass);
  const double reboundRatio = vh::dampingRatio(spec.wheels[0].damperRebound, spec.wheels[0].springK, cornerMass);
  check(bumpRatio > 0.1 && reboundRatio > bumpRatio && reboundRatio < 1.0,
        "damping ratio shows a stiffer rebound than bump below critical damping");

  const vh::TireSpec tire;
  const double small = vh::pacejkaMagicFormula(0.02, 1000.0, tire.pacejkaBLong, tire.pacejkaCLong, tire.pacejkaELong);
  const double peak = vh::pacejkaMagicFormula(0.16, 1000.0, tire.pacejkaBLong, tire.pacejkaCLong, tire.pacejkaELong);
  const double slide = vh::pacejkaMagicFormula(0.90, 1000.0, tire.pacejkaBLong, tire.pacejkaCLong, tire.pacejkaELong);
  check(small > 0.0 && small < peak && peak <= 1000.0 + 1e-6 && slide < peak * 0.9,
        "Pacejka curve rises to a peak then falls off into a slide");

  const double nominalPeak = vh::tirePeakForce(0.90, 4000.0, 4000.0, 0.18);
  const double loadedPeak = vh::tirePeakForce(0.90, 8000.0, 4000.0, 0.18);
  check(near(nominalPeak, 3600.0, 1e-6), "nominal tyre peak force is mu times vertical load");
  check(loadedPeak < 2.0 * nominalPeak && loadedPeak > nominalPeak,
        "doubling vertical load raises peak force less than linearly");

  SphereQuery surface;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
  const sandbox::PlanetAnchor low{ 0, 0, 1, rest.height - 0.06 };
  vh::Vehicle v = placedCar(spec, low, level, g);
  vh::VehicleControlInput in;
  in.brake = 1.0;
  v.substep(in, surface, g, dt);
  bool bumpStopForce = false;
  const double bumpStart = spec.wheels[0].travel * spec.wheels[0].bumpStopStart;
  for (const vh::WheelContact& c : v.contacts()) {
    if (!c.grounded) continue;
    if (c.compression > bumpStart + 1e-6 && c.normalForce > spec.wheels[0].springK * c.compression + 1.0)
      bumpStopForce = true;
    if (c.compression > spec.wheels[0].travel + 1e-6) bumpStopForce = false;
  }
  check(bumpStopForce, "progressive bump stop adds force past its travel limit");
}

void testAutomaticWorldGravity() {
  sandbox::AnalyticAdapter planetWorld(0);
  sandbox::AnalyticAdapter moonWorld(1);
  const sandbox::PlanetAnchor probe = makeAnchor(0.3, 0.7, 0.64, 0.0);
  vh::WorldSurfaceQuery planetQuery(planetWorld);
  vh::WorldSurfaceQuery moonQuery(moonWorld);
  const double gp = planetQuery.localGravityMps2(probe);
  const double gm = moonQuery.localGravityMps2(probe);
  check(near(gp, vh::gravityAt(planetWorld, probe), 1e-12), "world query gravity matches gravityAt on the planet");
  check(near(gm, 1.62, 0.05), "world query gravity reads the moon surface gravity");
  const vh::Vec3 gv = vh::gravityVectorPlanet(planetWorld, probe);
  check(vh::dot(gv, anchorUp(probe)) < -9.0 && near(vh::lengthOf(gv), gp, 1e-9),
        "gravityVectorPlanet points straight toward -n with the adapter magnitude");

  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const sandbox::PlanetAnchor flat = makeAnchor(0.2, 0.9, 0.3, 0.0);
  const vh::Quat level = vh::orientationFromUpForward(anchorUp(flat), { 1, 0, 0 });
  const sandbox::PlanetAnchor start{ flat.nx, flat.ny, flat.nz, planetWorld.groundHeight(flat) + 8.0 };
  vh::Vehicle planetCar = placedCar(spec, start, level, gp);
  vh::Vehicle moonCar = placedCar(spec, start, level, gm);
  vh::VehicleControlInput none;
  const double dt = 1.0 / 120.0;
  for (int i = 0; i < 60; i++) {
    planetCar.step(none, planetQuery, dt);
    moonCar.step(none, moonQuery, dt);
  }
  check(planetCar.state().velocityLocal.z < -2.0 && planetCar.state().anchor.height < start.height - 0.8,
        "the surface query step pulls the chassis toward -n on the planet");
  check(moonCar.state().velocityLocal.z < 0.0 && moonCar.state().anchor.height > planetCar.state().anchor.height + 0.5,
        "the same vehicle feels lighter on the moon through the surface query");
}

void testAntiRollFeedsFrictionCircle() {
  const vh::VehicleSpec base = vh::makePassengerCarSpec();
  vh::VehicleSpec spec = base;
  spec.chassis.antiRollK = 25000.0;
  const double g = 9.80665, dt = 1.0 / 120.0;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const vh::Quat rolled = vh::multiply(vh::quatFromAxisAngle({ 1, 0, 0 }, 0.08), level);
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
  vh::Vehicle v = placedCar(spec, rest, rolled, g);
  v.setVelocityLocal({ 0.0, 8.0, 0.0 });
  vh::VehicleControlInput in;
  in.brake = 1.0;
  v.substep(in, SphereQuery(600000.0, 0.0, 0.95), g, dt);
  bool within = true, sawLoadTransfer = false;
  for (const vh::WheelContact& c : v.contacts()) {
    if (!c.grounded) continue;
    const double magnitude = std::hypot(c.longitudinalForce, c.lateralForce);
    if (magnitude > 0.95 * c.normalForce + 1e-6) within = false;
  }
  if (v.contacts().size() == 4 && v.contacts()[0].normalForce > v.contacts()[1].normalForce + 10.0) sawLoadTransfer = true;
  check(sawLoadTransfer, "anti-roll transfer changes the compressed and unloaded contact loads");
  check(within, "tyre force stays inside the friction circle scaled by the anti-roll-adjusted load");
}

void testDriveSplitNormalization() {
  const double g = 9.80665, dt = 1.0 / 120.0;
  SphereQuery surface(600000.0, 0.0, 0.95);
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  vh::VehicleSpec quarter = vh::makePassengerCarSpec();
  vh::VehicleSpec full = quarter;
  quarter.drivetrain.driveSplit = { 0.25, 0.25, 0.25, 0.25 };
  full.drivetrain.driveSplit = { 1.0, 1.0, 1.0, 1.0 };
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(quarter, g) };
  vh::Vehicle a = placedCar(quarter, rest, level, g);
  vh::Vehicle b = placedCar(full, rest, level, g);
  vh::VehicleControlInput launch;
  launch.throttle = 1.0;
  for (int i = 0; i < 120; i++) {
    a.substep(launch, surface, g, dt);
    b.substep(launch, surface, g, dt);
  }
  check(a.state().velocityLocal.x > 1.0 && near(a.state().velocityLocal.x, b.state().velocityLocal.x, 0.05),
        "normalized drive shares give the same AWD torque for {0.25,0.25,0.25,0.25} and {1,1,1,1}");
}

void testVehicleFleetParking() {
  const vh::VehicleSpec spec = vh::makePassengerCarSpec();
  const double g = 9.80665;
  SphereQuery surface;
  const vh::Quat level = vh::orientationFromUpForward({ 0, 0, 1 }, { 1, 0, 0 });
  const sandbox::PlanetAnchor rest{ 0, 0, 1, staticHeightAboveGround(spec, g) };
  vh::Vehicle a(spec), b(spec), c(spec);
  a.reset(rest, level, 1, 0);
  b.reset(rest, level, 2, 0);
  c.reset(rest, level, 3, 0);
  vh::VehicleFleet fleet;
  check(vh::VehicleFleet::MaxLiveSlots == 224, "the fleet exposes 224 live vehicle slots");
  check(fleet.add(a) && fleet.add(b) && fleet.add(c), "the fleet registers active vehicles");
  check(fleet.liveSlotCount() == 3 && fleet.parkedCount() == 0, "active vehicles take live slots on registration");

  vh::VehicleControlInput idle;
  for (int i = 0; i < 8; i++) {
    a.step(idle, surface, g, 0.25);
    b.step(idle, surface, g, 0.25);
  }
  check(a.asleep() && b.asleep(), "parked settled vehicles fall asleep");
  fleet.sync();
  check(fleet.liveSlotCount() == 1 && fleet.parkedCount() == 2,
        "sleeping parked vehicles leave live slots and become static records");
  check(fleet.find(1) == &a && fleet.find(2) == &b && fleet.find(3) == &c, "the fleet finds parked and live vehicles by id");

  vh::Vehicle* entered = fleet.enter(1);
  check(entered == &a && !a.asleep() && !a.parkedRecord().valid && fleet.liveSlotCount() == 2 && fleet.parkedCount() == 1,
        "player entry wakes a parked vehicle into a live slot and clears its static record");
  vh::Vehicle* bumped = fleet.bump(2, { spec.chassis.massKg * 2.0, 0.0, 0.0 });
  check(bumped == &b && !b.asleep() && near(b.state().velocityLocal.x, 2.0, 1e-6) &&
            fleet.liveSlotCount() == 3 && fleet.parkedCount() == 0,
        "a bump wakes a parked vehicle into a live slot and applies the impulse");

  vh::Vehicle duplicate(spec);
  duplicate.reset(rest, level, 1, 0);
  check(!fleet.add(duplicate), "the fleet rejects a duplicate vehicle id");

  std::vector<vh::Vehicle> many;
  many.reserve(225);
  for (int i = 0; i < 225; i++) {
    many.emplace_back(spec);
    many.back().reset(rest, level, uint64_t(100 + i), 0);
  }
  vh::VehicleFleet full;
  int accepted = 0;
  for (vh::Vehicle& vehicle : many) if (full.add(vehicle)) accepted++;
  check(accepted == 224 && full.liveSlotCount() == vh::VehicleFleet::MaxLiveSlots,
        "active vehicles stop at the 224 live slot cap");
  for (int i = 0; i < 8; i++) many[0].step(idle, surface, g, 0.25);
  full.sync();
  check(many[0].asleep() && full.liveSlotCount() == 223 && full.parkedCount() == 1,
        "a sleeping vehicle frees its live slot for another active vehicle");
  check(full.add(many[224]) && full.liveSlotCount() == 224,
        "the freed live slot accepts a new active vehicle");
}

void testWoodRaftAndFloatingLogs() {
  using namespace sandbox::wood_raft;
  const double g = 9.80665;
  vh::FlatWaterQuery flat(600000.0, 0.0, g);
  const vh::Vec3 up{ 0, 0, 1 }, forward{ 1, 0, 0 };

  const LogSpec log;
  const double vol = logVolumeM3(log), mass = logMassKg(log);
  check(vol > 0.2 && near(mass, vol * log.densityKgM3, 1e-9), "a log has a positive cylinder volume and mass");
  check(log.densityKgM3 < 1000.0, "seasoned wood is lighter than water and floats");
  const vh::VesselSpec singleSpec = makeLogVesselSpec(log);
  check(!singleSpec.hull.verticesLocal.empty() && singleSpec.hull.triangles.size() >= 36,
        "a single log builds a closed Vessel hull from the boat solver");
  vh::Vessel single(singleSpec);
  single.reset({ 0, 0, 1, 0.0 }, vh::orientationFromUpForward(up, forward), 1, 0);
  for (int i = 0; i < 600; i++) single.step(vh::VesselControlInput{}, flat, g, 1.0 / 120.0);
  const vh::VesselState& ss = single.state();
  check(std::fabs(ss.anchor.height) < 0.08, "a free log settles at the water surface");
  if (single.asleep()) single.wake();
  single.step(vh::VesselControlInput{}, flat, g, 1.0 / 120.0);
  check(single.lastForces().buoyancyForceN > mass * g * 0.85 && single.lastForces().buoyancyForceN < mass * g * 1.15,
        "a free log reaches hydrostatic equilibrium with the same hull solver as boats");

  Raft raft;
  RaftModule first;
  first.id = 1;
  first.log = log;
  first.logCount = 4;
  first.layers = 1;
  check(raft.create(first), "the first bundle of logs creates a raft module");
  check(raft.moduleCount() == 1 && raft.logCount() == 4, "the first raft module ties four logs together");
  check(raft.hull().triangles.size() >= 4 * 36, "the raft hull contains every log's submerged triangles");
  check(raft.totalMassKg() > 4.0 * mass && raft.displacementAtWaterlineKg() > raft.totalMassKg(),
        "tied logs displace more water than their own mass and have buoyancy reserve");
  check(raft.buoyancyReserveKg() > 300.0, "a four-log module carries useful cargo mass");
  const double len1 = raft.lengthM(), width1 = raft.widthM();
  check(len1 >= log.lengthM - 1e-9 && width1 > 2.0 * log.radiusM, "the raft hull has the length and width of its log bundle");

  check(raft.placeOnWater(flat, { 0, 0, 1, 0.0 }, forward), "the raft places onto water at its centre of mass");
  for (int i = 0; i < 720; i++) raft.step(flat, 1.0 / 120.0);
  const vh::VesselState& rs = raft.vessel().state();
  check(std::fabs(rs.anchor.height) < 0.10, "the raft settles on the water surface");
  if (raft.vessel().asleep()) raft.vessel().wake();
  raft.step(flat, 1.0 / 120.0);
  const vh::VesselForces rf = raft.vessel().lastForces();
  check(rf.buoyancyForceN > raft.totalMassKg() * g * 0.85 && rf.buoyancyForceN < raft.totalMassKg() * g * 1.15,
        "the raft floats with buoyancy balanced against its weight");
  const vh::Vec3 upNow = vh::normalized(vh::Vec3{ rs.anchor.nx, rs.anchor.ny, rs.anchor.nz });
  const vh::Vec3 raftUp = vh::rotate(vh::normalized(rs.orientation), { 0, 0, 1 });
  check(vh::dot(upNow, raftUp) > 0.95, "the tied raft stays upright on the water");

  RaftModule second;
  second.id = 2;
  second.log = log;
  second.logCount = 3;
  second.layers = 1;
  const double massBefore = raft.totalMassKg(), reserveBefore = raft.buoyancyReserveKg();
  check(raft.appendModule(second), "more logs can be tied on as a second raft module");
  check(raft.moduleCount() == 2 && raft.logCount() == 7, "the appended module extends the raft");
  check(raft.totalMassKg() > massBefore && raft.buoyancyReserveKg() > reserveBefore && raft.lengthM() > len1 * 1.5,
        "appending a module adds mass, buoyancy reserve and hull length");
  check(raft.placeOnWater(flat, makeAnchor(0.2, 0.1, 0.97), forward), "the extended raft places on water");
  for (int i = 0; i < 480; i++) raft.step(flat, 1.0 / 120.0);
  check(std::fabs(raft.vessel().state().anchor.height) < 0.12, "the extended raft still floats at the surface");
  Raft bad;
  RaftModule invalid;
  invalid.log.radiusM = 0.0;
  check(!bad.create(invalid), "a raft rejects a zero-radius log");
  check(!raft.appendSingleLog(invalid.log), "appending an invalid log fails without changing the raft");
  check(raft.logCount() == 7, "a rejected append leaves the raft unchanged");
}

void testLogCabinStacking() {
  using namespace sandbox::log_cabin;
  CabinSpec spec;
  check(validateCabinSpec(spec).ok, "the default log cabin spec is valid");
  const CabinPlan plan = generateCabinPlan(spec);
  check(plan.valid() && plan.slotCount() > 12 && plan.courses >= 8, "the cabin plan has stacked wall log courses");
  bool alternates = true, openingCut = true, orderOk = true;
  for (int i = 0; i < plan.slotCount(); i++) {
    const LogPlacement& p = plan.slots[static_cast<std::size_t>(i)];
    if (p.alongX != (p.course % 2 == 0)) alternates = false;
    if (p.radiusM <= 0.0 || p.lengthM <= 0.0) orderOk = false;
    if (p.course == 0 && p.alongX && p.wallSide == 0 && p.center.x - 0.5 * p.lengthM < 0.0 &&
        p.center.x + 0.5 * p.lengthM > 0.0)
      openingCut = false;
  }
  check(alternates, "successive log courses alternate direction at the corners");
  check(openingCut, "the door opening cuts the front wall log at ground level");
  bool windowCut = true;
  for (const LogPlacement& p : plan.slots) {
    if (!p.alongX && p.alongX == false && p.wallSide == 0 && p.course > 0 &&
        p.center.y + p.radiusM > spec.windowSillHeightM && p.center.y - p.radiusM < spec.windowSillHeightM + spec.windowHeightM &&
        p.center.z - 0.5 * p.lengthM < 0.0 && p.center.z + 0.5 * p.lengthM > 0.0)
      windowCut = false;
  }
  check(windowCut, "the window opening cuts the right wall logs at sill height");
  check(orderOk, "every planned cabin log has positive size");

  CabinBuilder builder(spec);
  int courseOne = -1;
  for (int i = 0; i < plan.slotCount(); i++)
    if (plan.slots[static_cast<std::size_t>(i)].course == 1) { courseOne = i; break; }
  const char* why = nullptr;
  check(courseOne >= 0 && !builder.canPlace(courseOne, &why),
        "an upper log course is rejected before the crossed course below is placed");
  check(builder.supportCount(courseOne) == 0, "support comes only from already placed logs");
  check(builder.place(courseOne, &why) == false, "placing a floating upper log fails");
  int placedSteps = 0;
  while (!builder.complete() && placedSteps < plan.slotCount() + 2) {
    if (!builder.placeNext(&why)) break;
    placedSteps++;
  }
  check(builder.complete() && builder.placedCount() == plan.slotCount(), "placing logs in supported order completes the cabin");
  check(placedSteps == plan.slotCount(), "every planned slot is used once");
  check(near(builder.usedLogLengthM(), plan.totalLogLengthM, 1e-6), "used log length matches the plan");
  check(builder.supportCount(courseOne) > 0, "upper cabin logs sit on crossed supports below");
  check(!builder.placeNext(&why), "a completed cabin rejects more logs");

  CabinBuilder freeBuild(spec);
  LogPlacement desired = plan.slots[0];
  desired.center.x += 0.15;
  const int snapped = freeBuild.snapSlot(desired, 1.0);
  check(snapped == 0, "cursor placement snaps to the nearest supported wall slot");
  check(freeBuild.placeAt(desired, 1.0, &why), "the snapped log can be placed");
  check(freeBuild.placedCount() == 1 && freeBuild.isPlaced(0), "free placement marks one cabin log placed");

  CabinSpec badSpec = spec;
  badSpec.doorWidthM = spec.widthM + 1.0;
  check(!validateCabinSpec(badSpec).ok, "an impossible door width is rejected");
  CabinBuilder invalid(badSpec);
  check(invalid.plan().slotCount() == 0 && !invalid.placeNext(&why), "an invalid cabin spec produces no placeable logs");
}

void testCaveCrawlPassages() {
  using namespace sandbox::cave_crawl;
  CrawlSpec spec;
  CrawlProfile profile(spec, 77);
  const double center = profile.pinchCenter(1);
  const CrawlSample pinch = profile.sample(center);
  check(pinch.requiresCrawl && pinch.requiredPosture == Posture::Crawling,
        "the pinch centre forces a crawling posture");
  check(pinch.roofHeightM < spec.crouchHeightM && pinch.radiusM < spec.pinchRadiusM + 0.02,
        "the crawl pinch is both low and narrow");
  const CrawlSample open = profile.sample(profile.pinchCenter(1) + 0.5 * spec.pinchSpacingM);
  check(!open.requiresCrawl && open.roofHeightM > spec.standingHeightM && open.requiredPosture == Posture::Standing,
        "normal cave passage between pinches allows standing");
  // Continuity: no step jumps in the roof or wall profile around a pinch.
  double maxRoofStep = 0.0, maxRadiusStep = 0.0;
  CrawlSample prev = profile.sample(center - 2.0);
  for (int i = 1; i <= 400; i++) {
    const CrawlSample cur = profile.sample(center - 2.0 + 4.0 * i / 400.0);
    maxRoofStep = std::max(maxRoofStep, std::fabs(cur.roofHeightM - prev.roofHeightM));
    maxRadiusStep = std::max(maxRadiusStep, std::fabs(cur.radiusM - prev.radiusM));
    prev = cur;
  }
  check(maxRoofStep < 0.04 && maxRadiusStep < 0.02, "crawl passage geometry is continuous with no voxel steps");
  check(std::fabs(profile.sample(center).roofHeightM - profile.sample(center).roofHeightM) < 1e-12,
        "crawl profile sampling is deterministic");

  CrawlWalker walker(profile, center - 3.2, 2.4);
  bool entered = false, left = false, lowEye = false, crawlSpeedOk = true;
  double minEye = 10.0;
  for (int i = 0; i < 900; i++) {
    const CrawlStepResult r = walker.step(1.0 / 60.0, 2.4, true);
    entered = entered || r.enteredCrawl;
    left = left || r.leftCrawl;
    minEye = std::min(minEye, r.eyeHeightM);
    if (r.posture == Posture::Crawling && r.speedMps > spec.crawlingSpeedMps + 0.05) crawlSpeedOk = false;
    if (r.posture == Posture::Standing && r.blockedByCeiling) lowEye = true;
  }
  check(entered && minEye < 0.6, "a walking player automatically drops to a low crawl posture in the pinch");
  check(crawlSpeedOk, "crawling speed is limited to the crawl passage speed");
  check(!lowEye, "standing is blocked under a low roof");
  check(left || walker.posture() == Posture::Standing, "the player can stand again after the pinch");

  sandbox::AnalyticAdapter world(0);
  const double R = world.radius();
  std::vector<sandbox::PlanetAnchor> line;
  const double arc = 28.0 / R;  // about 28 m of cave passage
  for (int i = 0; i < 140; i++) {
    const double a = arc * i / 139.0;
    line.push_back(sandbox::PlanetAnchor{ std::cos(a), std::sin(a), 0.0, 100.0 });
  }
  const std::vector<CrawlNode> nodes = generateCrawlNodes(world, line, profile);
  check(nodes.size() == line.size(), "the crawl profile applies to every cave centreline node");
  bool foundCrawl = false, foundWalk = false, monotonic = true;
  for (std::size_t i = 0; i < nodes.size(); i++) {
    foundCrawl = foundCrawl || nodes[i].requiresCrawl;
    foundWalk = foundWalk || nodes[i].requiredPosture == Posture::Standing;
    if (i > 0 && nodes[i].distanceAlongM <= nodes[i - 1].distanceAlongM) monotonic = false;
  }
  check(foundCrawl && foundWalk, "river cave nodes mix narrow crawl zones with walking passage");
  check(monotonic && nodes.back().distanceAlongM > 25.0, "cave node distances follow the centreline in metres");
}

void testGlobalWindAndWeatherEvents() {
  using namespace sandbox::global_wind;
  const GlobalWindModel wind;
  const auto atLat = [](double latDeg) {
    const double r = latDeg * 3.14159265358979323846 / 180.0;
    return Vec3{ std::cos(r), 0.0, std::sin(r) };
  };
  bool tangentOk = true;
  for (double lat : { -70.0, -45.0, -15.0, 0.0, 15.0, 35.0, 48.0, 78.0 }) {
    const Vec3 n = atLat(lat);
    const WindSample ws = wind.sample(n, 5000.0);
    tangentOk = tangentOk && ws.valid && std::fabs(vh::dot(ws.windPlanet, n)) < 1e-9;
  }
  check(tangentOk, "global wind is tangent to the planet everywhere");
  const WindSample trades = wind.sample(atLat(15.0), 5000.0);
  const WindSample westerlies = wind.sample(atLat(48.0), 5000.0);
  const WindSample polar = wind.sample(atLat(-78.0), 5000.0);
  check(trades.valid && trades.eastMps < -1.0, "Hadley trade winds blow westward near 15 degrees");
  check(westerlies.valid && westerlies.eastMps > 2.0, "mid-latitude westerlies blow eastward near 48 degrees");
  check(polar.valid && polar.eastMps < -0.5, "polar easterlies blow westward near the pole");
  check(std::fabs(trades.coriolisRadS) < westerlies.coriolisRadS && westerlies.coriolisRadS > 0.0 &&
            polar.coriolisRadS < 0.0,
        "the Coriolis parameter changes sign across the equator and peaks poleward");
  const GlobalWindModel again;
  const WindSample w2 = again.sample(atLat(48.0), 5000.0);
  check(near(westerlies.windPlanet.x, w2.windPlanet.x, 1e-12) &&
            near(westerlies.windPlanet.y, w2.windPlanet.y, 1e-12),
        "global wind sampling is deterministic");
  check(GlobalWindModel::itczShiftForYear(3.14159265358979323846 * 0.5) > 0.05,
        "the thermal equator shifts north in northern summer");

  using namespace sandbox::weather;
  WeatherConfig cfg;
  cfg.autoSpawn = false;
  cfg.wind.baseWindMps = 10.0;
  sandbox::AnalyticAdapter world(0);
  const sandbox::PlanetAnchor viewer{ 1.0, 0.0, 0.0, 0.0 };
  const Vec3 viewerDir{ 1.0, 0.0, 0.0 };
  SiteConditions mountain;
  mountain.valid = true;
  mountain.groundY = 900.0;
  mountain.slopeDeg = 38.0;
  mountain.downslopePlanet = Vec3{ 0.0, 0.0, -1.0 };
  mountain.temperatureC = -12.0;
  mountain.cold = 1.0;
  mountain.desert = 0.0;
  mountain.snowyMountain = true;
  mountain.desertRegion = false;
  check(avalancheRisk(38.0, 0.9, 12.0) > avalancheRisk(38.0, 0.1, 12.0),
        "deeper snow raises avalanche risk on a steep slope");
  check(avalancheRisk(38.0, 0.9, 12.0) > 0.58 && avalancheRisk(4.0, 1.5, 12.0) < 0.01,
        "avalanche risk is high on steep loaded slopes and absent on flat ground");
  check(sandSaltationFluxKgPerM2S(15.0, 1.0) > 0.002 && sandSaltationFluxKgPerM2S(2.0, 1.0) == 0.0,
        "sand saltation starts above the wind threshold");

  WeatherEvents events(cfg, 31415);
  const uint64_t blizId = events.spawnBlizzard(viewerDir, 1200.0, 2.0, 180.0);
  check(blizId != 0 && events.activeEvents().size() == 1, "a blizzard event can form in a snowy mountain region");
  const double snowStart = events.snowDepthAt(viewer);
  double snowAfterMid = snowStart;
  bool sawAvalanche = false;
  for (int i = 0; i < 300; i++) {
    const double t = 1.0 + i * 0.25;
    events.step(world, viewer, t, 1.0, 0.25, &mountain);
    if (i == 80) snowAfterMid = events.snowDepthAt(viewer);
    if (!events.avalanches().empty()) sawAvalanche = true;
  }
  const double snowLater = events.snowDepthAt(viewer);
  check(snowLater > snowAfterMid && snowAfterMid > snowStart + 0.05,
        "a blizzard accumulates snow continuously on the mountain surface");
  check(events.snowLobes().size() >= 1, "blizzard accumulation is stored as smooth snow lobes");
  check(events.avalancheCount() > 0 && sawAvalanche,
        "loaded blizzard snow raises the avalanche risk enough to release a slope avalanche");
  check(events.eventIntensityAt(viewer, EventKind::Blizzard) > 0.0, "the blizzard covers the mountain site");

  // Sandstorm accumulation and visibility at a hot desert site.
  SiteConditions desert;
  desert.valid = true;
  desert.groundY = 220.0;
  desert.slopeDeg = 5.0;
  desert.downslopePlanet = Vec3{ 0.0, 1.0, 0.0 };
  desert.temperatureC = 32.0;
  desert.cold = 0.0;
  desert.desert = 1.0;
  desert.snowyMountain = false;
  desert.desertRegion = true;
  WeatherEvents sandEvents(cfg, 27182);
  const double visClear = sandEvents.visibilityAt(viewer, 0.0);
  const uint64_t sandId = sandEvents.spawnSandstorm(viewerDir, 1200.0, 1.5, 120.0);
  check(sandId != 0 && sandEvents.sandstormIntensityAt(viewer) > 0.0, "a sandstorm event can form in a desert");
  const double sandStart = sandEvents.sandDepthAt(viewer);
  for (int i = 0; i < 20; i++) sandEvents.step(world, viewer, 1.0 + i * 0.5, 1.0, 0.5, &desert);
  const double sandLater = sandEvents.sandDepthAt(viewer);
  const double visStorm = sandEvents.visibilityAt(viewer, 12.0);
  check(sandLater > sandStart + 0.002 && sandEvents.sandLobes().size() >= 1,
        "a sandstorm deposits sand downwind as smooth lobes");
  check(visStorm < visClear * 0.5 && visStorm >= 12.0, "a sandstorm cuts visibility");

  // Storm centres are advected by the global wind model at mid-latitude westerlies.
  WeatherEvents drifting(cfg, 99);
  const Vec3 midLat = atLat(48.0);
  const sandbox::PlanetAnchor midAnchor{ midLat.x, midLat.y, midLat.z, 0.0 };
  SiteConditions mild;
  mild.valid = true;
  mild.slopeDeg = 2.0;
  mild.temperatureC = 15.0;
  drifting.spawnBlizzard(midLat, 900.0, 1.0, 400.0);
  const Vec3 before = drifting.activeEvents().front().center;
  const WindSample localWind = drifting.windAt(before, 0.0);
  for (int i = 0; i < 40; i++) drifting.step(world, midAnchor, i + 1.0, 0.0, 1.0, &mild);
  const Vec3 after = drifting.activeEvents().front().center;
  const Vec3 moved = after - before;
  check(vh::lengthOf(moved) > 1e-6 && vh::dot(moved, localWind.windPlanet) > 0.0,
        "weather events drift along the global air-current vector");

  WeatherEvents a(cfg, 1234), b(cfg, 1234);
  a.spawnBlizzard(viewerDir, 1000.0, 1.2, 80.0);
  b.spawnBlizzard(viewerDir, 1000.0, 1.2, 80.0);
  for (int i = 0; i < 10; i++) {
    a.step(world, viewer, 1.0 + i * 0.5, 0.7, 0.5, &mountain);
    b.step(world, viewer, 1.0 + i * 0.5, 0.7, 0.5, &mountain);
  }
  check(near(a.snowDepthAt(viewer), b.snowDepthAt(viewer), 1e-12) &&
            near(a.activeEvents().front().center.x, b.activeEvents().front().center.x, 1e-12),
        "weather events are deterministic for the same seed and time");
  check(sampleSiteConditions(world, midAnchor, 0.7, cfg.wind).valid, "climate site sampling works from the world adapter");
}

void testClayDepositsAndProspecting() {
  using namespace sandbox::clay;
  check(ClayTypeCount == 4, "the clay generator covers at least four clay types");
  const ClayDepositType* types = clayTypes();
  bool metaOk = true;
  for (std::size_t i = 0; i < ClayTypeCount; i++) {
    const ClayDepositType& t = types[i];
    const ClayPhysicalParams& p = t.physical;
    metaOk = metaOk && t.id[0] != 0 && t.name[0] != 0 && t.parentRock[0] != 0 && t.depositionalEnvironment[0] != 0 &&
             t.formationSetting[0] != 0 && t.source[0] != 0;
    metaOk = metaOk && t.depthMinM >= 0.0 && t.depthMaxM > t.depthMinM && t.seamThicknessMinM > 0.0 &&
             t.seamThicknessMaxM > t.seamThicknessMinM;
    metaOk = metaOk && t.indicators.vegetation[0] != 0 && t.indicators.slope[0] != 0 && t.indicators.waterTable[0] != 0;
    metaOk = metaOk && p.defaultMoisture > 0.05 && p.defaultMoisture < 0.5 && p.tauYPa > 500.0 &&
             p.shrinkageRate > 0.01 && p.shrinkageRate < 0.30 && p.ironOxideFraction >= 0.0 &&
             p.fluxFraction >= 0.0 && p.safePitKilnTempC >= 850.0 && p.safePitKilnTempC <= 1500.0 &&
             p.maxWallThicknessM > 0.01 && p.maxWallThicknessM < 0.25;
    metaOk = metaOk && t.physical.unfiredColor.r >= 0.0 && t.physical.unfiredColor.r <= 1.0 &&
             t.physical.firedColor.r >= 0.0 && t.physical.firedColor.r <= 1.0;
  }
  check(metaOk, "every clay exposes setting, depth, seam thickness, clues, physical limits and sources");
  check(std::strcmp(types[0].id, "primary_kaolin") == 0 && std::strcmp(types[1].id, "sedimentary_grey_blue") == 0 &&
            std::strcmp(types[2].id, "fireclay_underclay") == 0 && std::strcmp(types[3].id, "red_alluvial_terracotta") == 0,
        "the four researched clay types are primary kaolin, grey-blue sedimentary, fireclay and red alluvial");
  const ColorRgb kaolinShift = firingColorShift(ClayType::PrimaryKaolin);
  const ColorRgb redShift = firingColorShift(ClayType::RedAlluvial);
  check(kaolinShift.r > 0.0 && redShift.r > 0.0 && types[2].physical.safePitKilnTempC > types[3].physical.safePitKilnTempC,
        "firing colours shift toward pale kaolin and red terracotta, with fireclay rated hotter");

  sandbox::AnalyticAdapter world(0);
  const sandbox::PlanetAnchor probe{ 1.0, 0.0, 0.0, 0.0 };
  const sandbox::ChartFrame chart = world.chartOf(probe);
  ClayField field(world, chart, 2027);
  int present[ClayTypeCount] = {}, positive[ClayTypeCount] = {}, negative[ClayTypeCount] = {};
  double minT[ClayTypeCount] = {}, maxT[ClayTypeCount] = {};
  for (std::size_t i = 0; i < ClayTypeCount; i++) { minT[i] = 1e9; maxT[i] = -1e9; }
  for (int ix = -90; ix <= 90; ix++) {
    for (int iz = -90; iz <= 90; iz++) {
      const double x = ix * 4.0, z = iz * 4.0;
      for (std::size_t i = 0; i < ClayTypeCount; i++) {
        const double th = field.thickness(AllClayTypes[i], x, z);
        const double top = field.top_y(AllClayTypes[i], x, z);
        if (!std::isfinite(th) || !std::isfinite(top)) continue;
        if (th > 0.0) { positive[i]++; present[i] += th > types[i].seamThicknessMaxM ? 0 : 1; }
        else negative[i]++;
        minT[i] = std::min(minT[i], th);
        maxT[i] = std::max(maxT[i], th);
      }
    }
  }
  bool allHaveSeams = true;
  for (std::size_t i = 0; i < ClayTypeCount; i++) {
    allHaveSeams = allHaveSeams && positive[i] > 20 && negative[i] > 20 && maxT[i] > 0.2 && minT[i] < 0.0;
    allHaveSeams = allHaveSeams && maxT[i] <= types[i].seamThicknessMaxM + 1e-6;
  }
  check(allHaveSeams, "each clay forms continuous positive lenses and barren negative ground");
  check(present[0] > 0 && present[1] > 0 && present[2] > 0 && present[3] > 0,
        "all four clay types occur deterministically in the sampled chart region");

  const double x0 = 37.5, z0 = -18.25;
  const ClayDepositSample s0 = field.sample(ClayType::SedimentaryGreyBlue, x0, z0);
  check(near(s0.signedThicknessM, field.thickness(ClayType::SedimentaryGreyBlue, x0, z0), 1e-12),
        "sample thickness comes from the continuous signed thickness field");
  check(near(s0.topY, field.top_y(ClayType::SedimentaryGreyBlue, x0, z0), 1e-12),
        "sample top height comes from the continuous top_y field");
  check(s0.topY <= field.groundY(x0, z0) + 1e-6 && s0.bottomY <= s0.topY,
        "the seam top lies below the ground surface and bottom lies below top");
  const ClayDepositSample sx = field.sample(ClayType::SedimentaryGreyBlue, x0 + 0.02, z0);
  check(std::fabs(sx.signedThicknessM - s0.signedThicknessM) < 0.25 && std::fabs(sx.topY - s0.topY) < 0.25,
        "thickness and top_y fields are continuous across a small step");
  ClayField same(world, chart, 2027), other(world, chart, 9999);
  check(near(same.thickness(ClayType::Fireclay, x0, z0), field.thickness(ClayType::Fireclay, x0, z0), 1e-12) &&
            near(same.top_y(ClayType::Fireclay, x0, z0), field.top_y(ClayType::Fireclay, x0, z0), 1e-12),
        "world-gen clay sampling is deterministic for the same seed");
  bool seedDiffers = false;
  for (int i = 0; i < 20 && !seedDiffers; i++)
    seedDiffers = !near(other.thickness(ClayType::RedAlluvial, x0 + i * 33.0, z0),
                        field.thickness(ClayType::RedAlluvial, x0 + i * 33.0, z0), 1e-9);
  check(seedDiffers, "a different world seed gives a different deposit layout");

  const ClayColumnSample col = sampleClayColumn(world, probe, 2027);
  check(col.valid && col.presentCount >= 0 && col.presentCount <= 4,
        "world-gen sampling returns a valid clay column");
  bool columnConsistent = true;
  int counted = 0;
  for (std::size_t i = 0; i < ClayTypeCount; i++) {
    if (col.layers[i].present) {
      counted++;
      columnConsistent = columnConsistent && col.layers[i].thicknessM > 0.0 &&
                         col.layers[i].signedThicknessM == col.layers[i].thicknessM &&
                         col.layers[i].clayFraction > 0.0 && col.layers[i].moisture > 0.0 && col.layers[i].tauYPa > 0.0;
    }
  }
  check(columnConsistent && counted == col.presentCount, "column layers carry geometry and physical parameters");
  ClayDepositSample dominant;
  const bool hasDominant = sampleDominantClay(world, probe, dominant, 2027);
  check(hasDominant == (col.presentCount > 0), "dominant clay lookup matches the sampled column");

  const ClaySurfaceClues clues = sampleSurfaceClues(world, probe, 1.2, 2027);
  check(clues.valid && std::isfinite(clues.slopeDeg) && clues.slopeDeg >= 0.0 &&
            clues.waterTableDepthM >= 0.3 && clues.waterTableDepthM <= 9.1 && clues.wetness >= 0.0 &&
            clues.wetness <= 1.0 && clues.vegetation[0] != 0 && clues.confidence >= 0.0 && clues.confidence <= 1.0,
        "surface clues report readable slope, water table, vegetation and confidence");
  bool scoresOk = true;
  for (double score : clues.scores) scoresOk = scoresOk && score >= 0.0 && score <= 1.0;
  check(scoresOk, "each clay receives a bounded surface clue score");
  const ClaySurfaceClues clues2 = sampleSurfaceClues(world, probe, 1.2, 2027);
  check(near(clues.soilTint.r, clues2.soilTint.r, 1e-12) && clues.likelyType == clues2.likelyType,
        "surface clue prospecting is deterministic");
}

void testHomesteadMasonryMaterials() {
  using namespace sandbox::homestead;
  using namespace sandbox::clay;

  const WallMaterialProps adobe = make_wall_material(WallMaterialKind::Adobe, 0.20f);
  const WallMaterialProps adobeBare = make_wall_material(WallMaterialKind::Adobe, 0.0f);
  const WallMaterialProps hemp = make_wall_material(WallMaterialKind::Hempcrete, 0.0f);
  const WallMaterialProps concrete = make_wall_material(WallMaterialKind::Concrete, 0.60f);
  const WallMaterialProps daub = make_wall_material(WallMaterialKind::WattleAndDaub, 0.0f);
  check(adobe.kind == WallMaterialKind::Adobe && adobe.dry_density_kg_m3 > 1400.0f &&
            adobe.dry_density_kg_m3 < 1800.0f && adobe.load_bearing_factor == 1.0f && adobe.cure_days_full == 6.0f,
        "adobe is a self-supporting sun-dried masonry material");
  check(adobe.conductivity_w_mk < adobeBare.conductivity_w_mk &&
            adobe.rain_erosion_rate < adobeBare.rain_erosion_rate,
        "straw lowers adobe conductivity and rain erosion");
  check(hemp.kind == WallMaterialKind::Hempcrete && hemp.dry_density_kg_m3 > 275.0f &&
            hemp.dry_density_kg_m3 < 460.0f && hemp.conductivity_w_mk > 0.06f &&
            hemp.conductivity_w_mk < 0.13f && hemp.vapor_breathability > 0.8f &&
            hemp.load_bearing_factor == 0.0f && hemp.cure_days_full == 28.0f,
        "hempcrete is an ultralight, breathable, non-load-bearing infill");
  check(near(concrete.dry_density_kg_m3, 2360.0f, 0.5f) &&
            near(concrete.conductivity_w_mk, 1.84f, 0.005f) && concrete.load_bearing_factor > 1.0f &&
            concrete.vapor_breathability < 0.1f && concrete.rain_erosion_rate < 0.01f &&
            concrete.cure_days_full == 28.0f,
        "concrete is a dense, weatherproof hydraulic structural material");
  const WallMaterialProps concreteLean = make_wall_material(WallMaterialKind::Concrete, 0.45f);
  const WallMaterialProps concreteRich = make_wall_material(WallMaterialKind::Concrete, 0.70f);
  check(concreteRich.dry_density_kg_m3 > concreteLean.dry_density_kg_m3 &&
            concreteRich.conductivity_w_mk > concreteLean.conductivity_w_mk &&
            daub.kind == WallMaterialKind::WattleAndDaub && daub.load_bearing_factor > 0.0f,
        "concrete density and conductivity scale with aggregate fraction");

  const float dr = 20.0f;
  const float lossDry = wall_heat_loss_w_m2(adobe, 0.30f, 0.10f, dr);
  const float lossWet = wall_heat_loss_w_m2(adobe, 0.30f, 0.80f, dr);
  const float lossThick = wall_heat_loss_w_m2(adobe, 0.45f, 0.10f, dr);
  const float lossHemp = wall_heat_loss_w_m2(hemp, 0.30f, 0.10f, dr);
  const float lossConcrete = wall_heat_loss_w_m2(concrete, 0.30f, 0.10f, dr);
  check(lossDry > 0.0f && lossWet > lossDry && lossThick < lossDry,
        "wall heat loss rises with moisture and falls with thickness");
  check(lossConcrete > lossDry * 3.0f && lossConcrete > lossHemp * 20.0f,
        "concrete conducts heat much faster than adobe and hempcrete");
  check(wall_heat_capacity_j_m2k(adobe, 0.30f) > wall_heat_capacity_j_m2k(hemp, 0.30f) * 2.5f,
        "adobe stores far more heat per square metre than hempcrete");

  const float lossStateFresh = wall_heat_loss_state_w_m2(make_wall_state(WallMaterialKind::Adobe, 0.2f, 0.30f, 0.5f), dr);
  WallState curedWall = make_wall_state(WallMaterialKind::Adobe, 0.2f, 0.30f, 0.5f);
  curedWall.cure_fraction = 1.0f;
  check(wall_heat_loss_state_w_m2(curedWall, dr) < lossStateFresh,
        "binder cure state changes wall heat loss");

  check(BrickLengthM == 0.5f && BrickWidthM > 0.0f && BrickHeightM > 0.0f && BrickVolumeM3 > 0.0f,
        "every new brick is 0.5 metres long");
  const Brick adobeBrick = make_brick(WallMaterialKind::Adobe, 0.20f, 0.55f);
  const Brick hempBrick = make_brick(WallMaterialKind::Hempcrete, 0.0f, 0.50f);
  const Brick concreteBrick = make_brick(WallMaterialKind::Concrete, 0.60f, 0.55f);
  check(adobeBrick.length_m == 0.5f && hempBrick.length_m == 0.5f && concreteBrick.length_m == 0.5f,
        "adobe, hempcrete and concrete bricks all share the 0.5 m length");
  check(brick_dry_mass_kg(adobeBrick) > brick_dry_mass_kg(hempBrick) * 4.0f &&
            brick_dry_mass_kg(concreteBrick) > brick_dry_mass_kg(adobeBrick),
        "brick masses follow their dry densities");

  Brick adobeCured = adobeBrick;
  advance_brick_cure(adobeCured, 28.0f, 0.0f, 0.5f, 6.0 * 86400.0);
  Brick hempCured = hempBrick;
  advance_brick_cure(hempCured, 16.0f, 0.0f, 0.0f, 28.0 * 86400.0);
  Brick concreteWet = concreteBrick;
  advance_brick_cure(concreteWet, 16.0f, 1.0f, 0.0f, 28.0 * 86400.0);
  check(adobeCured.cure_fraction > 0.9f && adobeCured.moisture < adobeBrick.moisture,
        "adobe sun-dries and hardens over its cure time");
  check(hempCured.cure_fraction > 0.25f && hempCured.cure_fraction < 1.0f,
        "hempcrete carbonates gradually over weeks");
  check(concreteWet.cure_fraction > 0.8f && concreteWet.rain_erosion < 0.05f,
        "concrete hydrates in wet weather and resists rain");

  Brick adobeExposed = make_brick(WallMaterialKind::Adobe, 0.2f, 0.55f);
  Brick adobeSheltered = make_brick(WallMaterialKind::Adobe, 0.2f, 0.55f);
  Brick concreteExposed = make_brick(WallMaterialKind::Concrete, 0.60f, 0.55f);
  advance_brick_cure(adobeExposed, 12.0f, 1.0f, 0.0f, 10.0 * 3600.0);
  advance_brick_cure(adobeSheltered, 12.0f, 1.0f, 1.0f, 10.0 * 3600.0);
  advance_brick_cure(concreteExposed, 12.0f, 1.0f, 0.0f, 10.0 * 3600.0);
  check(adobeExposed.rain_erosion > adobeSheltered.rain_erosion &&
            adobeExposed.rain_erosion > concreteExposed.rain_erosion * 20.0f &&
            adobeExposed.moisture > adobeSheltered.moisture,
        "bare adobe erodes and wets in storms while eaves and concrete resist");

  // Masonry plugs into the existing continuous HeightfieldSlab and F/LMB/RMB molding input.
  const uint64_t id = 77;
  ClayMass slab = make_masonry_lump(id, Vec3{ 10.0f, 2.0f, -4.0f }, 0.020f, WallMaterialKind::Adobe, 0.20f, 0.65f);
  check(slab.masonry && slab.kind == ClayFormKind::HeightfieldSlab && slab.slab.half_extent >= 0.25f &&
            slab.wall_kind == WallMaterialKind::Adobe && near(compute_slab_volume(slab.slab), 0.020, 1e-4),
        "adobe mix starts as a continuous 0.5 m brick-frame slab");
  check(near(masonry_props(slab).conductivity_w_mk, adobe.conductivity_w_mk, 1e-6f),
        "slab material properties follow the clay mix ratio");

  MoldingController ctrl;
  MoldingInput toggle;
  toggle.toggle_mode_pressed = true;
  toggle.pointing_at_clay = true;
  toggle.target_clay_id = id;
  step_molding(ctrl, slab, toggle);
  check(ctrl.active && ctrl.active_clay_id == id, "F enters molding mode on the masonry slab");
  const float volBefore = compute_slab_volume(slab.slab);
  const float heightBefore = slab.slab.h[HeightfieldSlab::kGrid * 32 + 32];
  MoldingInput press;
  press.cursor_board_xz = Vec2{ 0.04f, 0.0f };
  press.tool_radius = 0.03f;
  press.pressure = 0.8f;
  press.lmb_held = true;
  press.dt = 1.0f / 60.0f;
  for (int i = 0; i < 8; i++) step_molding(ctrl, slab, press);
  check(ctrl.action == MoldingAction::PressLocal &&
            std::fabs(compute_slab_volume(slab.slab) - volBefore) < volBefore * 0.03f,
        "holding LMB presses the mix while conserving slab volume");
  press.lmb_held = false;
  press.rmb_held = true;
  press.cursor_board_xz = Vec2{ 0.08f, 0.02f };
  step_molding(ctrl, slab, press);
  check(ctrl.action == MoldingAction::PinchRaise && std::isfinite(slab.slab.moisture) &&
            std::fabs(compute_slab_volume(slab.slab) - volBefore) < volBefore * 0.03f,
        "holding RMB pinches and raises the mix in the same input path");
  (void)heightBefore;

  advance_masonry_cure(slab, 26.0f, 0.0f, 0.5f, 3.0 * 86400.0);
  check(slab.cure_fraction > 0.0f && slab.slab.moisture < 0.65f,
        "shaped masonry slabs dry and cure using moisture and weather");
  Brick cast;
  check(cast_masonry_brick(slab, cast) && cast.length_m == 0.5f &&
            cast.material.kind == WallMaterialKind::Adobe &&
            near(cast.cure_fraction, slab.cure_fraction, 1e-6f),
        "a shaped slab strips into a 0.5 m adobe brick with its cure state");
  ClayMass tooSmall = make_masonry_lump(id + 1, Vec3{}, 0.001f, WallMaterialKind::Hempcrete, 0.0f);
  Brick unused;
  check(!cast_masonry_brick(tooSmall, unused) && tooSmall.wall_kind == WallMaterialKind::Hempcrete,
        "a brick needs enough mix volume before it can be stripped");
  ClayMass hempSlab = make_masonry_lump(id + 2, Vec3{}, 0.012f, WallMaterialKind::Hempcrete, 0.05f, 0.55f);
  Brick hempCast;
  check(cast_masonry_brick(hempSlab, hempCast) && hempCast.length_m == 0.5f &&
            hempCast.material.kind == WallMaterialKind::Hempcrete &&
            hempCast.material.load_bearing_factor == 0.0f,
        "hempcrete mix strips into a 0.5 m non-load-bearing brick");

  // Indoor microclimate: wall thickness, moisture and cure state update room air temperature.
  auto roomFor = [](float start_c) {
    RoomClimate room;
    room.air_temp_c = start_c;
    room.volume_m3 = 48.0f;
    room.wall_area_m2 = 30.0f;
    room.air_changes_per_hour = 0.5f;
    room.heating_w = 300.0f;
    room.wall_mass_share = 0.25f;
    return room;
  };
  WallState adobeDry = make_wall_state(WallMaterialKind::Adobe, 0.20f, 0.30f, 0.15f);
  adobeDry.cure_fraction = 1.0f;
  WallState adobeWet = adobeDry;
  adobeWet.moisture = 0.85f;
  RoomClimate warmRoom = roomFor(18.0f);
  step_indoor_microclimate(warmRoom, adobeDry, 0.0f, 3600.0);
  check(std::isfinite(warmRoom.air_temp_c) && warmRoom.air_temp_c < 18.0f && warmRoom.air_temp_c > 0.0f,
        "a heated room cools toward a temperature between the room and the outside");
  RoomClimate hotRoom = roomFor(18.0f);
  hotRoom.heating_w = 5000.0f;
  step_indoor_microclimate(hotRoom, adobeDry, 0.0f, 3600.0);
  check(hotRoom.air_temp_c > warmRoom.air_temp_c,
        "more heater power raises the room temperature");
  RoomClimate wetRoom = roomFor(18.0f);
  step_indoor_microclimate(wetRoom, adobeWet, 0.0f, 3600.0);
  check(wetRoom.air_temp_c < warmRoom.air_temp_c,
        "a damp wall loses more heat and leaves the room colder");
  WallState adobeFresh = adobeDry;
  adobeFresh.cure_fraction = 0.0f;
  RoomClimate freshRoom = roomFor(18.0f);
  step_indoor_microclimate(freshRoom, adobeFresh, 0.0f, 3600.0);
  check(freshRoom.air_temp_c < warmRoom.air_temp_c,
        "an uncured wall is less insulating than a cured wall at the same moisture");
  WallState thinWall = make_wall_state(WallMaterialKind::Adobe, 0.20f, 0.12f, 0.15f);
  thinWall.cure_fraction = 1.0f;
  RoomClimate thinRoom = roomFor(18.0f);
  step_indoor_microclimate(thinRoom, thinWall, 0.0f, 3600.0);
  check(thinRoom.air_temp_c < warmRoom.air_temp_c,
        "a thin wall loses more heat and gives a colder room than a thick wall");
  WallState hempInsulated = make_wall_state(WallMaterialKind::Hempcrete, 0.0f, 0.30f, 0.15f);
  hempInsulated.cure_fraction = 1.0f;
  WallState concreteWall = make_wall_state(WallMaterialKind::Concrete, 0.60f, 0.30f, 0.15f);
  concreteWall.cure_fraction = 1.0f;
  RoomClimate hempRoom = roomFor(18.0f);
  RoomClimate concreteRoom = roomFor(18.0f);
  step_indoor_microclimate(hempRoom, hempInsulated, 0.0f, 3600.0);
  step_indoor_microclimate(concreteRoom, concreteWall, 0.0f, 3600.0);
  check(hempRoom.air_temp_c > warmRoom.air_temp_c && concreteRoom.air_temp_c < warmRoom.air_temp_c,
        "hempcrete keeps the room warmer and concrete makes it colder than adobe");
  RoomClimate steadyRoom = roomFor(18.0f);
  for (int i = 0; i < 96; i++) step_indoor_microclimate(steadyRoom, adobeDry, 0.0f, 3600.0);
  const float expected = 300.0f / (room_wall_heat_loss_coeff_w_k(steadyRoom, adobeDry) +
                                  room_ventilation_loss_coeff_w_k(steadyRoom));
  check(std::fabs(steadyRoom.air_temp_c - expected) < 0.5f && steadyRoom.air_temp_c > 0.0f,
        "the room approaches the steady temperature set by wall loss and heater power");
  RoomClimate coldRoom = roomFor(10.0f);
  coldRoom.heating_w = 0.0f;
  step_indoor_microclimate(coldRoom, adobeDry, 0.0f, 86400.0 * 365.0);
  check(coldRoom.air_temp_c >= -0.01f && coldRoom.air_temp_c < 0.05f,
        "a long cold step settles at outside temperature without overshoot");
  const float beforeBadDt = coldRoom.air_temp_c;
  step_indoor_microclimate(coldRoom, adobeDry, -20.0f, 0.0);
  step_indoor_microclimate(coldRoom, adobeDry, -20.0f, -5.0);
  check(coldRoom.air_temp_c == beforeBadDt, "zero or negative time does not change room temperature");
}

void testSnowTracks() {
  using namespace sandbox::snow;
  check(near(snow_density_kg_m3(0.0f, 0.0f), 120.0, 1e-4) && near(snow_density_kg_m3(18.0f, 72.0f), 450.0, 1e-4),
        "snow density spans fresh powder (120) to wind-packed crust (450 kg/m3)");

  const float fresh = sink_depth_m(780.0f, 0.025f, 120.0f, 0.45f);
  const float packed = sink_depth_m(780.0f, 0.025f, 450.0f, 0.45f);
  const float board = sink_depth_m(780.0f, 0.35f, 120.0f, 0.45f);
  const float ice = sink_depth_m(780.0f, 0.025f, 917.0f, 0.45f);
  check(fresh > 0.18f && fresh < 0.40f, "a boot plunges mid-shin into fresh powder");
  check(packed > 0.0f && packed < fresh * 0.4f, "wind-packed snow resists the boot and sinks much less");
  check(board < fresh * 0.25f, "a snowboard spreads the load and sinks less than a boot");
  check(ice == 0.0f, "hard ice stops the foot");
  check(sink_depth_m(780.0f, 0.025f, 120.0f, 0.10f) <= 0.10f, "sink clamps to shallow snow depth");
  check(near(surface_height(10.0f, 0.30f, -0.90f), 10.0f, 1e-6),
        "a deep carve never digs below the ground in shallow snow");
  check(near(surface_height(10.0f, 0.30f, 0.05f), 10.35f, 1e-6), "berms raise the snow surface");

  static SnowTrackPatch patch;
  patch.recenter({ 0.0f, 0.0f });
  const float cell = patch.cell_size;
  const Vec2 c{ 0.5f * cell, 0.5f * cell };
  patch.stamp_step(c, { 0.0f, 1.0f }, 0.40f, 0.35f, 0.45f, 0.25f, 0.65f);
  check(patch.sample_delta_h(c) < -0.20f, "a footprint carves a trough near the target sink");
  check(patch.sample_compaction(c) > 0.8f, "the pressed floor becomes compacted");
  check(patch.sample_delta_h({ 10.0f, 10.0f }) == 0.0f, "untouched snow outside the footprint keeps delta_h = 0");
  check(patch.sample_compaction({ 10.0f, 10.0f }) == 0.0f, "untouched powder stays loose");

  double carved = 0.0, berm = 0.0, front_berm = 0.0, rear_berm = 0.0;
  bool finite = true;
  const double area = double(cell) * double(cell);
  for (std::size_t z = 0; z < SnowTrackPatch::kRes; ++z) {
    const float pz = (float(patch.origin_iz) + float(z) + 0.5f) * cell;
    for (std::size_t x = 0; x < SnowTrackPatch::kRes; ++x) {
      const SnowTexel& t = patch.cells[z * SnowTrackPatch::kRes + x];
      if (!std::isfinite(t.delta_h) || !std::isfinite(t.compaction)) finite = false;
      if (t.delta_h < 0.0f) carved += -double(t.delta_h) * area;
      else if (t.delta_h > 0.0f) {
        berm += double(t.delta_h) * area;
        if (pz > c.z) front_berm += double(t.delta_h) * area;
        else rear_berm += double(t.delta_h) * area;
      }
    }
  }
  check(finite, "patch values stay finite");
  check(carved > 0.02 && near(berm, carved * 0.65, carved * 0.02 + 1e-4),
        "berm volume is pack_ratio (0.65) times the carved volume: local volume is conserved");
  check(front_berm > rear_berm * 1.01, "berms lean slightly forward along the movement direction");
  check(near(patch.total_delta_volume_m3(), -carved + berm, 1e-5),
        "total patch volume equals the compacted loss of the footprint");

  const Vec3 n_flat = surface_normal(patch, { -5.0f, -5.0f }, 0.45f);
  const Vec3 n_edge = surface_normal(patch, { c.x + 0.35f, c.z }, 0.45f);
  check(near(n_flat.y, 1.0, 1e-4) && near(std::sqrt(n_edge.x * n_edge.x + n_edge.y * n_edge.y + n_edge.z * n_edge.z), 1.0, 1e-4),
        "surface normals from finite differences are unit length and flat away from tracks");
  check(std::fabs(n_edge.x) > 0.01f, "the trough wall tilts the surface normal");
  const Vec3 n_slope = surface_normal(patch, { 2.0f, 2.0f }, [](Vec2 q) { return 0.6f + 0.10f * q.x; });
  check(n_slope.x < -0.05f, "untouched snow depth slope still tilts the surface normal");

  const SnowShadeParams packedShade = shade_from_compaction(1.0f);
  check(packedShade.roughness_scale < 1.0f && packedShade.glitter_scale < 0.5f && packedShade.blue_bounce > 1.0f,
        "compaction tightens roughness, suppresses glitter and cools the bounce");

  static SnowTrackPatch feel;
  feel.recenter({ 0.0f, 0.0f });
  const ContactSample powder = feel.sample_contact(c, 0.45f, 780.0f, 0.025f, 120.0f);
  feel.stamp_contact(c, { 0.0f, 1.0f }, 0.40f, 0.35f, 0.45f, 780.0f, 0.025f, 120.0f, 0.65f);
  const ContactSample track = feel.sample_contact(c, 0.45f, 780.0f, 0.025f, 120.0f);
  check(powder.drag_factor > 0.7f && powder.speed_scale < 0.85f,
        "untouched deep powder gives strong drag and sink delay");
  check(track.drag_factor < powder.drag_factor * 0.5f && track.speed_scale > powder.speed_scale &&
            track.speed_scale > 1.0f,
        "walking back in a compacted track feels firmer and faster");

  static SnowTrackPatch storm = patch;
  const float dh0 = storm.sample_delta_h(c);
  const float comp0 = storm.sample_compaction(c);
  storm.relax_snowfall(10.0f, 0.05f);
  check(near(storm.sample_delta_h(c), dh0 * std::exp(-0.5f), 1e-5),
        "snowfall relaxes track depth by exp(-snowfall_rate * dt)");
  check(storm.sample_compaction(c) < comp0 && storm.sample_compaction(c) > comp0 * std::exp(-0.08f),
        "compaction fades slower than the depth during snowfall");
  storm.relax_snowfall(-1.0f, 0.05f);
  storm.relax_snowfall(1.0f, -0.05f);
  check(std::isfinite(storm.sample_delta_h(c)), "invalid snowfall steps are ignored");

  static SnowTrackPatch scene;
  scene.recenter({ 0.0f, 0.0f });
  const float world_before = scene.sample_delta_h(c);
  static SnowTrackPatch scroll = scene;
  scroll.stamp_step(c, { 0.0f, 1.0f }, 0.40f, 0.35f, 0.45f, 0.25f, 0.65f);
  const float locked0 = scroll.sample_delta_h(c);
  scroll.recenter({ 2.31f, -1.77f });
  check(near(scroll.sample_delta_h(c), locked0, 1e-5), "whole-texel recentering keeps existing tracks locked in world space");
  check(world_before == 0.0f && scroll.sample_delta_h({ 60.0f, 60.0f }) == 0.0f,
        "new area uncovered after scrolling starts as untouched snow");

  static SnowTrackPatch boardTrack;
  boardTrack.recenter({ 0.0f, 0.0f });
  boardTrack.stamp_sweep({ -2.0f, 0.0f }, { 2.0f, 0.0f }, 0.60f, 0.10f, 0.40f, 0.12f, 0.65f);
  bool continuous = true;
  for (int i = -4; i <= 4; ++i)
    if (boardTrack.sample_delta_h({ 0.5f * float(i), 0.0625f }) > -0.02f) continuous = false;
  check(continuous, "a ski or snowboard sweep leaves a continuous carved groove");
  check(boardTrack.sample_delta_h({ 0.0f, 2.0f }) == 0.0f, "the sweep does not carve far outside the board line");

  static SnowTrackPatch boardFeel;
  boardFeel.recenter({ 0.0f, 0.0f });
  const ContactSample boardPowder =
      boardFeel.sample_contact({ 0.0f, 0.0f }, 0.40f, kRiderWeightN, kSnowboardAreaM2, 120.f);
  boardFeel.stamp_sweep({ -2.0f, 0.0f }, { 2.0f, 0.0f }, kSnowboardHalfLen, kSnowboardHalfWidth, 0.40f, 0.06f,
                        kSnowboardPackRatio);
  const ContactSample boardPacked =
      boardFeel.sample_contact({ 0.0f, 0.0f }, 0.40f, kRiderWeightN, kSnowboardAreaM2, 120.f);
  check(boardPowder.speed_scale > powder.speed_scale + 0.08f && boardPowder.speed_scale < 0.95f,
        "a snowboard spreads the load and glides faster than boots in deep powder");
  check(boardPacked.speed_scale > boardPowder.speed_scale + 0.08f &&
            boardPacked.drag_factor < boardPowder.drag_factor * 0.5f,
        "a compacted snowboard groove is faster and firmer than fresh powder");

  check(float_to_half(0.0f) == 0x0000u && float_to_half(1.0f) == 0x3C00u && float_to_half(-0.5f) == 0xB800u,
        "float_to_half matches reference RG16F encodings");
  std::vector<std::uint16_t> rg(SnowTrackPatch::kRes * SnowTrackPatch::kRes * 2);
  patch.write_rg16f(rg.data());
  bool wrote_negative_depth = false, wrote_compaction = false;
  for (std::size_t i = 0; i < patch.cells.size(); ++i) {
    if (rg[2 * i] & 0x8000u) wrote_negative_depth = true;
    if (rg[2 * i + 1] != 0) wrote_compaction = true;
  }
  check(wrote_negative_depth && wrote_compaction, "RG16F upload buffer carries trough depth in R and compaction in G");

  static SnowTrackPatch big;
  big.recenter({ 0.0f, 0.0f });
  big.cells[0].delta_h = 0.0f;
  big.clear();
  check(big.sample_delta_h({ 0.0f, 0.0f }) == 0.0f && big.total_delta_volume_m3() == 0.0,
        "clear removes all tracks and volume");
  // Huge recenter jump (more than the whole patch) discards the old window cleanly.
  big.recenter({ 1000.0f, 1000.0f });
  check(big.sample_delta_h({ 1000.0f, 1000.0f }) == 0.0f, "a jump beyond the patch width resets the window");
}

void testElevatedRoadBridges() {
  const planet::Chart chart = planet::Chart::of({ 0, 0, 1 });
  auto terrain = [&](const planet::Chart& c, double x, double z) { return planet::height(c.dir(x, z)); };
  auto straight = [&](road::RoadNetwork& net, road::V2 a, road::V2 b, double W, double lift, double maxGrade) {
    const double ha = terrain(net.chart, a.x, a.z) + lift;
    const double hb = terrain(net.chart, b.x, b.z) + lift;
    const int n0 = net.addNode(a, ha);
    const int n1 = net.addNode(b, hb);
    return net.addSegment(n0, n1, a + (b - a) * (1.0 / 3.0), a + (b - a) * (2.0 / 3.0), W, maxGrade, 1.5, 0);
  };

  // A grade-separated crossing: the upper deck is 7 m above the lower road but below the 8 m terrain bridge rule, so
  // only pairwise crossing detection can promote it.
  road::RoadNetwork net;
  net.chart = chart;
  net.body = 0;
  const int lower = straight(net, { -35, 0 }, { 35, 0 }, 4.0, 0.0, 0.10);
  const int upper = straight(net, { 0, -35 }, { 0, 35 }, 3.5, 7.0, 0.0005);
  (void)net.build();
  const road::RoadSegment& up = net.segs[size_t(upper)];
  const road::RoadSegment& lo = net.segs[size_t(lower)];
  const road::Sample& upMid = up.sample[up.sample.size() / 2];
  const road::Sample& loMid = lo.sample[lo.sample.size() / 2];
  check(upMid.h - loMid.h >= road::kMinClearance,
        "the test upper deck clears the lower road by at least the UK headroom");
  check(!up.bridgeSpans.empty() && upMid.mode == road::kSurfaceBridge &&
            static_cast<road::SpanKind>(upMid.mode) == road::SpanKind::Bridge,
        "an elevated crossing promotes the upper span to SpanKind::Bridge");
  bool merged = true;
  for (size_t k = 1; k < up.bridgeSpans.size(); k++)
    if (up.bridgeSpans[k].s0 <= up.bridgeSpans[k - 1].s1 + 1e-6) merged = false;
  check(merged && loMid.mode != road::kSurfaceBridge,
        "bridge intervals merge and the lower road stays on the fill surface");
  const double ht = terrain(chart, 0, 0);
  const double groundH = net.finalLocal(0, 0, false);
  check(std::fabs(groundH - loMid.h) < 0.2 && groundH < upMid.h - 5.0,
        "H_final keeps the lowest road flat under an overpass and ignores the bridge deck");
  const road::SupportInfo under = net.supportLocal(0, 0, ht, loMid.h + 0.4, 0.7);
  const road::SupportInfo onDeck = net.supportLocal(0, 0, ht, upMid.h, 0.7);
  check(std::fabs(under.h - loMid.h) < 0.25 && !under.onBridge &&
            onDeck.onBridge && std::fabs(onDeck.h - upMid.h) < 0.05,
        "layered support picks the lower road under the deck and the deck at deck height");
  check(under.hasCeiling && std::fabs(under.ceiling - (upMid.h - road::kSlabThickness)) < 0.05,
        "the overhead ceiling sits at deck height minus slab thickness");
  check(!onDeck.hasCeiling, "a body standing on the deck has no ceiling from its own deck");

  // Portal gantry: the pier candidate inside the lower road corridor becomes two columns outside its footprint with a
  // crossbeam under the deck underside.
  bool portalOk = false, normalPier = false;
  for (const road::RoadSegment::BridgePier& p : up.piers) {
    if (p.portal) {
      const double beamTop = upMid.h - road::kSlabThickness;
      const road::V2 c1 = p.p + p.axis * p.halfSpan;
      const road::V2 c2 = p.p - p.axis * p.halfSpan;
      const road::Query q1 = lo.nearest(c1.x, c1.z);
      const road::Query q2 = lo.nearest(c2.x, c2.z);
      const double clear = lo.halfWidth + road::kPierShoulderMargin;
      portalOk = p.halfSpan >= clear && std::fabs(p.top - beamTop) < 0.25 &&
                 std::fabs(p.beamBottom - (p.top - road::kPierBeamDepth)) < 0.02 &&
                 std::fabs(q1.w) >= clear - 0.05 && std::fabs(q2.w) >= clear - 0.05 &&
                 p.bottom < p.beamBottom && p.bottom2 < p.beamBottom;
    } else {
      normalPier = p.top < upMid.h && p.bottom < p.top;
    }
  }
  check(portalOk, "a pier inside the lower road footprint becomes a portal gantry outside the traffic corridor");
  check(normalPier || !up.piers.empty(), "bridge spans generate piers down to the solid surface below");

  // No promotion below the clearance threshold.
  road::RoadNetwork low;
  low.chart = chart;
  low.body = 0;
  (void)straight(low, { -35, 0 }, { 35, 0 }, 4.0, 0.0, 0.10);
  const int lowUpper = straight(low, { 0, -35 }, { 0, 35 }, 3.5, 4.4, 0.0005);
  (void)low.build();
  const road::RoadSegment& lu = low.segs[size_t(lowUpper)];
  bool anyBridge = false;
  for (const road::Sample& s : lu.sample) if (s.mode == road::kSurfaceBridge) anyBridge = true;
  check(!anyBridge, "a crossing with less than kMinClearance headroom stays on the fill profile");

  // Three stacked decks: sorted layers select the right support with one generic rule.
  road::RoadNetwork stack;
  stack.chart = chart;
  stack.body = 0;
  (void)straight(stack, { -35, 0 }, { 35, 0 }, 4.0, 0.0, 0.10);
  const int sMid = straight(stack, { -35, -18 }, { 35, 18 }, 3.5, 6.2, 0.0005);
  const int sTop = straight(stack, { 0, -35 }, { 0, 35 }, 3.5, 12.4, 0.0005);
  (void)stack.build();
  const road::RoadSegment& topSeg = stack.segs[size_t(sTop)];
  const road::RoadSegment& midSeg = stack.segs[size_t(sMid)];
  const double topH = topSeg.sample[topSeg.sample.size() / 2].h;
  const double midH = midSeg.sample[midSeg.sample.size() / 2].h;
  const double lowH = stack.segs[0].sample[stack.segs[0].sample.size() / 2].h;
  const road::SupportInfo sLow = stack.supportLocal(0, 0, ht, lowH + 0.3, 0.7);
  const road::SupportInfo sMidInfo = stack.supportLocal(0, 0, ht, midH + 0.3, 0.7);
  const road::SupportInfo sTopInfo = stack.supportLocal(0, 0, ht, topH + 0.3, 0.7);
  check(topH - midH >= 5.3 && midH - lowH >= 5.3 && midSeg.bridgeSpans.size() > 0 && topSeg.bridgeSpans.size() > 0,
        "a three-level stack promotes every upper adjacent deck to bridge");
  check(std::fabs(sLow.h - lowH) < 0.3 && std::fabs(sMidInfo.h - midH) < 0.1 &&
            std::fabs(sTopInfo.h - topH) < 0.1 && !sLow.onBridge && sMidInfo.onBridge && sTopInfo.onBridge,
        "layered support selects low, middle or top deck by body height");
  check(sLow.hasCeiling && std::fabs(sLow.ceiling - (midH - road::kSlabThickness)) < 0.1,
        "under stacked decks the lowest overhead underside is the middle deck");

  // Parapet clamp at |w| = W.
  road::clear();
  road::RoadNetwork& gnet = road::network();
  gnet = net;
  planet::D3 edgeCand = gnet.chart.dir(upMid.nx * (up.halfWidth + 0.4) + upMid.x, upMid.nz * (up.halfWidth + 0.4) + upMid.z);
  planet::D3 clamped;
  const bool clampedOk = road::clampToParapet(edgeCand, upMid.h, 0.7, 0.35, clamped);
  double cx = 0, cz = 0;
  if (clampedOk) gnet.chart.at(clamped, cx, cz);
  check(clampedOk && std::fabs(std::hypot(cx - upMid.x, cz - upMid.z) - (up.halfWidth - 0.35)) < 0.05,
        "lateral motion at a bridge parapet clamps inside |w| = W");
  road::clear();

  // Shallow-angle slip merge: no wide convex pad, a triangular painted gore instead.
  road::RoadNetwork slip;
  slip.chart = chart;
  slip.body = 0;
  const double th = 10.0 * 3.14159265358979323846 / 180.0;
  const road::V2 origin{ 0, 0 };
  const double h0 = terrain(chart, 0, 0);
  const int n0 = slip.addNode(origin, h0);
  const int na = slip.addNode({ 80, 0 }, terrain(chart, 80, 0));
  const int nb = slip.addNode({ 80 * std::cos(th), 80 * std::sin(th) },
                              terrain(chart, 80 * std::cos(th), 80 * std::sin(th)));
  const int sa = slip.addSegment(n0, na, origin + (road::V2{ 80, 0 } - origin) * (1.0 / 3.0),
                                 origin + (road::V2{ 80, 0 } - origin) * (2.0 / 3.0), 3.5, 0.10, 1.5, 0);
  (void)slip.addSegment(n0, nb, origin + (road::V2{ 80 * std::cos(th), 80 * std::sin(th) } - origin) * (1.0 / 3.0),
                        origin + (road::V2{ 80 * std::cos(th), 80 * std::sin(th) } - origin) * (2.0 / 3.0), 3.5, 0.10, 1.5, 0);
  (void)slip.build();
  check(slip.nodes[0].shallowMerge && slip.pads.empty(),
        "a slip merge shallower than 20 degrees skips the wide convex junction pad");
  bool goreOk = slip.gores.size() == 1 && slip.gores[0].seg == sa &&
                std::fabs(road::cross2(slip.gores[0].pts[1] - slip.gores[0].pts[0],
                                       slip.gores[0].pts[2] - slip.gores[0].pts[0])) > 1.0;
  check(goreOk, "the shallow merge leaves a triangular gore zone at the shared node deck height");
  double bb[4] = {};
  (void)slip.gpuSamples(chart, 0.0, bb);
  const std::vector<road::GpuSample> marks = slip.gpuMarks(chart, 0.0);
  bool fillerHeader = false, threeVerts = false;
  int verts = 0;
  for (const road::GpuSample& m : marks) {
    if (std::fabs(m.code + 14.f) < 1e-3f) {
      fillerHeader = std::fabs(m.x - float(road::kFillChevron)) < 1e-3f && int(m.z + 0.5f) == 3;
      verts = 0;
    } else if (std::fabs(m.code + 15.f) < 1e-3f) {
      verts++;
      if (verts == 3) threeVerts = true;
    }
  }
  check(fillerHeader && threeVerts, "the gore carries a MarkFiller chevron record for its asphalt patch");
}

void testPillarsRailTunnelsAndTrains() {
  const planet::Chart chart = planet::Chart::of({ 0, 0, 1 });
  auto terrain = [&](double x, double z) { return planet::height(chart.dir(x, z)); };
  const double h0 = terrain(0, 0);
  auto vline = [](road::V2 a, road::V2 b, double f) { return a + (b - a) * f; };

  // ---- concrete pillar records + radial body collision ----
  road::RoadNetwork bridge;
  bridge.chart = chart;
  bridge.body = 0;
  auto straightRoad = [&](road::RoadNetwork& net, road::V2 a, road::V2 b, double W, double lift, double maxGrade) {
    const int na = net.addNode(a, terrain(a.x, a.z) + lift);
    const int nb = net.addNode(b, terrain(b.x, b.z) + lift);
    return net.addSegment(na, nb, vline(a, b, 1.0 / 3.0), vline(a, b, 2.0 / 3.0), W, maxGrade, 1.5, 0);
  };
  const int lowerRoad = straightRoad(bridge, { -35, 0 }, { 35, 0 }, 4.0, 0.0, 0.10);
  const int upperRoad = straightRoad(bridge, { 0, -35 }, { 0, 35 }, 3.5, 7.0, 0.0005);
  bridge.build();
  check(lowerRoad >= 0 && upperRoad >= 0 && !bridge.pillars.empty(),
        "bridge construction emits concrete pillar records for piers and portal columns");
  int portalColumns = 0;
  for (const road::RoadSegment::BridgePier& p : bridge.segs[size_t(upperRoad)].piers) if (p.portal) portalColumns += 2;
  int portalRecords = 0;
  bool concreteOk = true, verticalOk = true;
  for (const road::Pillar& p : bridge.pillars) {
    if (p.material != 0 || p.radius < 0.4) concreteOk = false;
    if (p.yTop <= p.yBottom) verticalOk = false;
    for (const road::RoadSegment::BridgePier& pr : bridge.segs[size_t(upperRoad)].piers)
      if (pr.portal && (std::hypot(p.cx - (pr.p + pr.axis * pr.halfSpan).x, p.cz - (pr.p + pr.axis * pr.halfSpan).z) < 0.01 ||
                        std::hypot(p.cx - (pr.p - pr.axis * pr.halfSpan).x, p.cz - (pr.p - pr.axis * pr.halfSpan).z) < 0.01))
        portalRecords++;
  }
  check(concreteOk && verticalOk, "every pillar record is a concrete cylinder with a valid vertical span");
  check(portalColumns == 0 || portalRecords >= portalColumns,
        "a portal gantry stores both of its columns as separate vertical cylinders");
  road::clear();
  road::RoadNetwork& gnet = road::network();
  gnet = bridge;
  const road::Pillar& testPillar = gnet.pillars[0];
  const double bodyR = 0.35;
  const double yMid = 0.5 * (testPillar.yBottom + testPillar.yTop);
  const road::V2 start{ testPillar.cx + testPillar.radius + 0.2, testPillar.cz };
  planet::D3 pushed, normal;
  double push = 0;
  const bool hitPillar = road::resolvePillarSphere(gnet.chart.dir(start.x, start.z), yMid - 0.5, yMid + 0.5, bodyR,
                                                   pushed, normal, push);
  double px = 0, pz = 0;
  if (hitPillar) gnet.chart.at(pushed, px, pz);
  check(hitPillar && push > 0.05 && std::hypot(px - testPillar.cx, pz - testPillar.cz) >= testPillar.radius + bodyR - 0.02,
        "a body overlapping a pillar is pushed radially outward to radius + body radius");
  check(planet::dot(normal, gnet.chart.X) > 0.8,
        "pillar impact returns the radial outward normal for velocity cancellation");
  planet::D3 pushed2, normal2;
  double push2 = 0;
  const bool missAbove = road::resolvePillarSphere(gnet.chart.dir(start.x, start.z), testPillar.yTop + 0.5,
                                                    testPillar.yTop + 1.5, bodyR, pushed2, normal2, push2);
  check(!missAbove, "a body whose vertical span clears the pillar top has no contact");
  road::clear();

  // ---- corridor kinds, separate graphs, level crossing and rail geometry limits ----
  road::RoadNetwork rails;
  rails.chart = chart;
  rails.body = 0;
  const int rn0 = rails.addNode({ -30, 0 }, h0);
  const int rn1 = rails.addNode({ 30, 0 }, h0);
  const int railN0 = rails.addRailNode({ 0, -30 }, h0);
  const int railN1 = rails.addRailNode({ 0, 30 }, h0);
  const int badRoadOnRail = rails.addSegment(railN0, railN1, { 0, -10 }, { 0, 10 }, 3.5, 0.10, 1.5, -1,
                                             road::CorridorKind::Road);
  const int badRailOnRoad = rails.addRailSegment(rn0, rn1, { -10, 0 }, { 10, 0 }, false, 0.05);
  check(badRoadOnRail < 0 && badRailOnRoad < 0,
        "road and rail graphs reject automatic node merging unless a CrossingNode is built");
  const int cross = rails.addCrossingNode({ 0, 0 }, h0);
  const int roadSouthN = rails.addNode({ 0, 40 }, h0);
  const int railEastN = rails.addRailNode({ 40, 0 }, h0);
  const int crossRoad = rails.addSegment(cross, roadSouthN, { 0, 13 }, { 0, 27 }, 3.5, 0.10, 1.5, 0);
  const int crossRail = rails.addRailSegment(cross, railEastN, { 13, 0 }, { 27, 0 }, false, 0.03);
  const int crossRailWest = rails.addRailSegment(railN0, cross, { 0, -20 }, { 0, -10 }, false, 0.03);
  check(crossRoad >= 0 && crossRail >= 0 && crossRailWest >= 0 && rails.nodes[size_t(cross)].crossingNode &&
            rails.nodes[size_t(cross)].kind == road::CorridorKind::Road,
        "a CrossingNode accepts both road and rail endpoints at one shared height");
  // tight rail bend rejected; single/double widths and grade clamp accepted
  const int tightA = rails.addRailNode({ 100, 0 }, h0), tightB = rails.addRailNode({ 100, 15 }, h0);
  const int tight = rails.addRailSegment(tightA, tightB, { 102, 2 }, { 102, 12 }, false, 0.03);
  check(tight < 0, "rail placement rejects curves tighter than kRailMinRadius");
  const int straightA = rails.addRailNode({ -120, -20 }, h0), straightB = rails.addRailNode({ -20, -20 }, h0);
  const int railSingle = rails.addRailSegment(straightA, straightB, { -87, -20 }, { -53, -20 }, false, 0.10);
  const int doubleA = rails.addRailNode({ -120, -30 }, h0), doubleB = rails.addRailNode({ -20, -30 }, h0);
  const int railDouble = rails.addRailSegment(doubleA, doubleB, { -87, -30 }, { -53, -30 }, true, 0.10);
  rails.build();
  const road::RoadSegment& singleSeg = rails.segs[size_t(railSingle)];
  const road::RoadSegment& doubleSeg = rails.segs[size_t(railDouble)];
  check(singleSeg.kind == road::CorridorKind::Rail && std::fabs(singleSeg.halfWidth - 2.35) < 1e-6 &&
            singleSeg.trackCount == 1 && doubleSeg.trackCount == 2 && std::fabs(doubleSeg.halfWidth - 4.4) < 1e-6,
        "rail segments carry CorridorKind::Rail with single W 2.35 m and double W 4.4 m");
  check(singleSeg.maxGrade <= road::kRailMaxGrade + 1e-9 && doubleSeg.maxGrade <= road::kRailMaxGrade + 1e-9,
        "rail placement clamps longitudinal grade to kRailMaxGrade (3 percent)");
  bool gradeOk = true;
  for (const road::RoadSegment* sg : { &singleSeg, &doubleSeg })
    for (size_t i = 1; i < sg->sample.size(); i++)
      if (std::fabs(sg->sample[i].h - sg->sample[i - 1].h) / std::max(1e-6, sg->ds) > 0.035) gradeOk = false;
  check(gradeOk, "built rail profiles never exceed the 3.5 percent grade envelope");
  bool crossingMark = false;
  for (const road::Pad& pd : rails.pads)
    if (road::len2(pd.c - rails.nodes[size_t(cross)].p) < 1e-9 && (pd.marks & 32u)) crossingMark = true;
  check(crossingMark, "the level-crossing node pad is flagged for flangeway panels and warning stripes");
  check(!rails.railLinks.empty(), "rail nodes store directed turn-link records between connected rail edges");
  check(std::fabs(road::railTrackOffset(doubleSeg, 0) + 1.9) < 1e-6 && std::fabs(road::railTrackOffset(doubleSeg, 1) - 1.9) < 1e-6,
        "double track offsets the two track centres by +-1.9 m");
  // ROADV emits the rail bed with the special negative kind consumed by road.frag
  road::clear();
  road::network() = rails;
  std::vector<road::Vertex> railMesh;
  road::buildMesh(chart, 0.0, railMesh);
  bool railBaVert = false;
  for (const road::Vertex& v : railMesh)
    if (v.kind < -0.5f && std::isfinite(v.halfWidth) && v.halfWidth > 2.0f) railBaVert = true;
  check(railBaVert, "ROADV carries rail bed vertices with the negative rail kind for road.frag ballast shading");
  road::clear();

  // ---- tunnel classification, intact hill, vault support, portal cutout and tall shell ----
  road::RoadNetwork roadTun;
  roadTun.chart = chart;
  roadTun.body = 0;
  const int rtA = roadTun.addNode({ -10, 0 }, h0 - 8.5);
  const int rtB = roadTun.addNode({ 10, 0 }, h0 - 8.5);
  const int rtSeg = roadTun.addSegment(rtA, rtB, { -3.333, 0 }, { 3.333, 0 }, 3.5, 0.10, 1.5, 0);
  roadTun.build();
  const road::RoadSegment& tunSeg = roadTun.segs[size_t(rtSeg)];
  const road::Sample& tunMid = tunSeg.sample[tunSeg.sample.size() / 2];
  check(tunMid.mode == road::kSurfaceTunnel && static_cast<road::SpanKind>(tunMid.mode) == road::SpanKind::Tunnel,
        "deep overburden classifies the road span as SpanKind::Tunnel");
  const double hillH = roadTun.finalLocal(0, 0, false);
  check(std::fabs(hillH - h0) < 0.8 && hillH > tunMid.h + 5.0,
        "H_final leaves the natural hill intact above a tunnel instead of cutting a trench");
  const road::SupportInfo inTunnel = roadTun.supportLocal(0, 0, h0, tunMid.h + 0.5, 0.7, false);
  check(inTunnel.onTunnel && std::fabs(inTunnel.h - tunMid.h) < 0.05 && inTunnel.hasCeiling &&
            std::fabs(inTunnel.ceiling - (tunMid.h + road::kRoadTunnelClearance)) < 0.05,
        "a body inside a tunnel rides h(s) and sees the vault ceiling at 5.3 m clearance");
  const road::SupportInfo onHill = roadTun.supportLocal(0, 0, h0, h0, 0.7, false);
  check(!onHill.onTunnel && onHill.h > tunMid.h + 5.0,
        "a body on the hillside above the bore is not captured by the tunnel floor");
  // Ground -> Tunnel transition creates an arch mouth cutout mask
  road::RoadNetwork portalNet;
  portalNet.chart = chart;
  portalNet.body = 0;
  const int pn0 = portalNet.addNode({ -60, 0 }, h0);
  const int pn1 = portalNet.addNode({ 60, 0 }, h0 - 8.5);
  const int pseg = portalNet.addSegment(pn0, pn1, { -20, 0 }, { 20, 0 }, 3.5, 0.10, 1.5, 0);
  portalNet.build();
  bool anyTun = false;
  for (const road::Sample& s : portalNet.segs[size_t(pseg)].sample) if (s.mode == road::kSurfaceTunnel) anyTun = true;
  check(anyTun && !portalNet.portalCutouts.empty(),
        "a Ground-to-Tunnel transition records an arch-mouth portal cutout");
  std::vector<std::pair<int64_t, int64_t>> mouthCells;
  check(portalNet.tunnelMouthCells(0.5, mouthCells) && !mouthCells.empty(),
        "portal cutout masks stamp terrain opening cells only around the tunnel mouth");
  // double-track rail needs 6.5 m overburden while a road at the same depth already tunnels
  road::RoadNetwork railShallow;
  railShallow.chart = chart;
  railShallow.body = 0;
  const int rsh0 = railShallow.addRailNode({ -2, 0 }, h0 - 6.3);
  const int rsh1 = railShallow.addRailNode({ 2, 0 }, h0 - 6.3);
  const int rshSeg = railShallow.addRailSegment(rsh0, rsh1, { -0.67, 0 }, { 0.67, 0 }, true, 0.03);
  railShallow.build();
  bool railTunnelled = false;
  for (const road::Sample& s : railShallow.segs[size_t(rshSeg)].sample) if (s.mode == road::kSurfaceTunnel) railTunnelled = true;
  road::RoadNetwork roadShallow;
  roadShallow.chart = chart;
  roadShallow.body = 0;
  const int rshRoad0 = roadShallow.addNode({ -2, 0 }, h0 - 6.3);
  const int rshRoad1 = roadShallow.addNode({ 2, 0 }, h0 - 6.3);
  const int rshRoadSeg = roadShallow.addSegment(rshRoad0, rshRoad1, { -0.67, 0 }, { 0.67, 0 }, 3.5, 0.10, 1.5, 0);
  roadShallow.build();
  bool roadTunnelled = false;
  for (const road::Sample& s : roadShallow.segs[size_t(rshRoadSeg)].sample) if (s.mode == road::kSurfaceTunnel) roadTunnelled = true;
  check(!railTunnelled && roadTunnelled && road::kRailTunnelDepth > road::RoadSegment::kTunnelDepth &&
            std::fabs(road::kTunnelHysteresis - 1.5) < 1e-9,
        "double-track rail needs 6.5 m overburden while a road tunnels at 6.0 m, with a 1.5 m hysteresis band");
  // tunnel side walls at |w| = W and tall vault shell in ROADV
  road::clear();
  road::RoadNetwork& gt = road::network();
  gt = roadTun;
  const road::V2 wallTry = { tunMid.x, tunMid.z + tunSeg.halfWidth + 0.6 };
  planet::D3 clampedT, dirT = gt.chart.dir(wallTry.x, wallTry.z);
  const bool tunClamp = road::clampToParapet(dirT, tunMid.h + 0.5, 0.7, 0.35, clampedT);
  double tcx = 0, tcz = 0;
  if (tunClamp) gt.chart.at(clampedT, tcx, tcz);
  check(tunClamp && std::fabs(std::fabs(tcz - tunMid.z) - (tunSeg.halfWidth - 0.35)) < 0.06,
        "lateral motion inside a tunnel clamps against the side wall at |w| = W");
  std::vector<road::Vertex> tunMesh;
  road::buildMesh(chart, 0.0, tunMesh);
  double shellMaxY = -1e30;
  int shellVerts = 0;
  for (const road::Vertex& v : tunMesh) {
    if (v.kind > 4.5f && v.kind < 5.5f) { shellMaxY = std::max(shellMaxY, double(v.y)); shellVerts++; }
  }
  check(shellVerts > 20 && shellMaxY >= tunMid.h + 5.0,
        "ROADV emits an inward-facing vaulted tunnel bore reaching the 5.3 m+ clearance height");
  road::clear();

  // ---- high-speed train consist, path-following, turn links and Sapsan specs ----
  auto straightRail = [&](road::RoadNetwork& net, road::V2 a, road::V2 b, double ha, double hb) {
    const int no0 = net.addRailNode(a, ha);
    const int no1 = net.addRailNode(b, hb);
    return net.addRailSegment(no0, no1, vline(a, b, 1.0 / 3.0), vline(a, b, 2.0 / 3.0), false, 0.03);
  };
  road::RoadNetwork straight;
  straight.chart = chart;
  straight.body = 0;
  const int trainA = straight.addRailNode({ -100, 0 }, h0);
  const int trainB = straight.addRailNode({ 0, 0 }, h0);
  const int trainC = straight.addRailNode({ 100, 0 }, h0);
  const int sr0 = straight.addRailSegment(trainA, trainB, { -66.667, 0 }, { -33.333, 0 }, false, 0.03);
  const int sr1 = straight.addRailSegment(trainB, trainC, { 33.333, 0 }, { 66.667, 0 }, false, 0.03);
  straight.build();
  const std::vector<road::TrainSpec> sapsan = road::sapsanConsist(3);
  const road::TrainSpec loco = road::sapsanLocomotive(), coach = road::sapsanCoach();
  check(loco.locomotive && loco.mass >= 80000.0 && loco.mass <= 120000.0 && coach.mass >= 35000.0 &&
            coach.mass <= 50000.0 && loco.maxSpeed >= 80.0 && loco.rollingResistance >= 0.002 &&
            loco.rollingResistance <= 0.004 && coach.rollingResistance <= 0.004,
        "Sapsan locomotive/coach specs use realistic masses, rolling resistance and 300+ km/h speed capability");
  road::TrainSystem trains;
  check(trains.adhesion >= 0.25 && trains.adhesion <= 0.35 && sapsan.size() == 4,
        "wheel-rail adhesion is capped in the 0.25-0.35 band and the Sapsan consist chains a locomotive and coaches");
  const int tid = trains.addConsist(straight, sapsan, sr0, 0, 88.0, 1, 70.0);
  check(tid >= 0 && trains.trains.size() == 1 && trains.trains[0].cars.size() == 4,
        "a Sapsan consist spawns on the rail graph with two bogies per carriage");
  road::Train& trn = trains.trains[0];
  const double arc0 = trn.cars[0].pathArc;
  check(std::fabs((arc0 - trn.cars[1].pathArc) -
                      (0.5 * trn.cars[0].spec.carLength + trn.cars[0].spec.couplerGap + 0.5 * trn.cars[1].spec.carLength)) < 0.02 &&
            trn.cars[0].pathArc > trn.cars[1].pathArc && trn.cars[1].pathArc > trn.cars[2].pathArc,
        "coupled carriages chain along arc length s_k = s_0 - k * (carLength + couplerGap)");
  const double bodyMidX = 0.5 * (trn.cars[0].front.x + trn.cars[0].rear.x);
  check(trn.cars[0].front.state == road::TrainMotion::OnTrack && trn.cars[0].rear.state == road::TrainMotion::OnTrack &&
            std::fabs(trn.cars[0].x - bodyMidX) < 0.05 && trn.cars[0].front.seg == sr0 &&
            trn.cars[0].front.trackIndex == 0 && trn.cars[0].front.direction == 1,
        "each bogie is tracked by (segmentId, trackIndex, s, direction) and the body sits at its bogie midpoint");
  trains.setThrottle(tid, 0.6);
  trains.step(straight, 1.0, 1.0);
  check(trn.cars[0].pathArc > arc0 + 60.0 && trn.cars[0].front.seg == sr1 && trn.cars[0].front.state == road::TrainMotion::OnTrack &&
            trn.cars[0].rear.state == road::TrainMotion::OnTrack,
        "the train advances at high speed across a rail node through the stored turn links without jitter or derailment");
  const int brokenBefore = trn.lengthBrokenCouplers;
  check(brokenBefore == 0, "straight high-speed running keeps all couplers intact");

  // ---- grade gravity: heavy train accelerates downhill ----
  road::RoadNetwork slope;
  slope.chart = chart;
  slope.body = 0;
  const int slSeg = straightRail(slope, { -10, 0 }, { 10, 0 }, h0 + 0.3, h0 - 0.3);
  slope.build();
  road::TrainSystem slopeSys;
  const int slTrain = slopeSys.addConsist(slope, { road::sapsanLocomotive() }, slSeg, 0, 10.0, 1, 0.0);
  check(slTrain >= 0, "the gravity test train spawns on the sloped rail");
  if (slTrain >= 0) {
    slopeSys.step(slope, 0.5, 1.0);
    check(slopeSys.trains[0].cars[0].speed > 0.05,
          "grade gravity (-g * dh/ds) accelerates the train downhill with no throttle");
  }

  // ---- Nadal flange climb: high speed on a tight curve derails, low speed stays on track ----
  const double R = 200.0, kArc = 0.5522847498 * R;
  road::RoadNetwork curve;
  curve.chart = chart;
  curve.body = 0;
  const int cA = curve.addRailNode({ 100, -100 }, h0);
  const int cB = curve.addRailNode({ -100, 100 }, h0);
  const int cSeg = curve.addRailSegment(cA, cB, { 100, -100 + kArc }, { -100 + kArc, 100 }, false, 0.03);
  curve.build();
  check(cSeg >= 0, "a 200 m radius curve passes the minimum rail radius check");
  road::TrainSystem fastSys;
  const int fastId = fastSys.addConsist(curve, { road::sapsanLocomotive() }, cSeg, 0, 120.0, 1, 75.0);
  check(fastId >= 0, "fast train spawns on the curved rail");
  if (fastId >= 0) {
    fastSys.step(curve, 0.2, 1.0);
    const road::TrainBogie& fb = fastSys.trains[0].cars[0].front;
    check(fb.state == road::TrainMotion::Derailed, "Nadal ratio L/V above mu_climb detaches the bogie from the rails");
    check(std::hypot(fb.vx, fb.vz) > 5.0 && std::fabs(fb.yawRate) > 1e-4 &&
              !fastSys.scrapes.empty() && fastSys.trains[0].cars[0].bodyFree,
          "derailment seeds the free body with v*tangent, v*kappa yaw rate, a lateral kick and a ballast scrape mark");
  }
  road::TrainSystem slowSys;
  const int slowId = slowSys.addConsist(curve, { road::sapsanLocomotive() }, cSeg, 0, 120.0, 1, 20.0);
  if (slowId >= 0) {
    slowSys.step(curve, 0.3, 1.0);
    check(slowSys.trains[0].cars[0].front.state == road::TrainMotion::OnTrack &&
              slowSys.trains[0].cars[0].rear.state == road::TrainMotion::OnTrack,
          "the same curve at low speed stays inside the flange-climb limit");
  }

  // ---- two-stage bogie detachment, breakable coupler, anisotropic derailed friction ----
  road::RoadNetwork longRail;
  longRail.chart = chart;
  longRail.body = 0;
  const int lrA = longRail.addRailNode({ -100, 0 }, h0);
  const int lrB = longRail.addRailNode({ 0, 0 }, h0);
  const int lrC = longRail.addRailNode({ 100, 0 }, h0);
  const int lr0 = longRail.addRailSegment(lrA, lrB, { -66.667, 0 }, { -33.333, 0 }, false, 0.03);
  (void)longRail.addRailSegment(lrB, lrC, { 33.333, 0 }, { 66.667, 0 }, false, 0.03);
  longRail.build();
  road::TrainSystem couplerSys;
  const int cid = couplerSys.addConsist(longRail, road::sapsanConsist(2), lr0, 0, 80.0, 1, 30.0);
  check(cid >= 0, "coupler test consist spawns");
  if (cid >= 0) {
    road::Train& ct = couplerSys.trains[0];
    couplerSys.applyBogieImpulse(cid, 0, true, couplerSys.flangeImpulseYield * 2.0, 45.0);
    check(ct.cars[0].front.state == road::TrainMotion::Derailed && ct.cars[0].rear.state == road::TrainMotion::OnTrack &&
              ct.cars[0].bodyFree,
          "an external impulse detaches the front bogie while the rear bogie stays guided on the steel rails");
    couplerSys.step(longRail, 0.8, 1.0);
    check(ct.lengthBrokenCouplers >= 1 && !ct.cars[0].coupledNext && !ct.cars[1].coupledPrev && ct.cars[1].handBrake,
          "yaw twist past the drawgear limit snaps the coupler and leaves trailing cars on emergency brake drag");
  }
  road::TrainSystem frictionSys;
  const int fid = frictionSys.addConsist(longRail, { road::sapsanLocomotive() }, lr0, 0, 80.0, 1, 15.0);
  if (fid >= 0) {
    road::Train& ft = frictionSys.trains[0];
    frictionSys.applyBogieImpulse(fid, 0, true, frictionSys.flangeImpulseYield * 2.0, 10.0);
    frictionSys.applyBogieImpulse(fid, 0, false, frictionSys.flangeImpulseYield * 2.0, 10.0);
    frictionSys.step(longRail, 1.0, 1.0);
    const road::TrainBogie& db = ft.cars[0].front;
    const double vLong = db.vx * db.derailTx + db.vz * db.derailTz;
    const double vLat = db.vx * (-db.derailTz) + db.vz * db.derailTx;
    check(db.state == road::TrainMotion::Derailed && std::fabs(vLong) > 5.0 &&
              std::fabs(vLat) < 0.35 * std::fabs(vLong),
          "derailed bogies lose lateral velocity quickly to ballast ploughing but keep longitudinal sliding momentum");
  }
  // blast impulse and loading-gauge / damaged-span structural triggers
  road::TrainSystem blastSys;
  const int blankId = blastSys.addConsist(longRail, { road::sapsanLocomotive() }, lr0, 0, 80.0, 1, 20.0);
  if (blankId >= 0) {
    blastSys.applyBlast(blankId, blastSys.flangeImpulseYield * 1.5, 0.0);
    check(blastSys.trains[0].cars[0].front.state == road::TrainMotion::Derailed &&
              blastSys.trains[0].cars[0].rear.state == road::TrainMotion::Derailed,
          "a blast impulse above the flange yield threshold derails bogies immediately");
  }
  road::RoadNetwork obstacleRail;
  obstacleRail.chart = chart;
  obstacleRail.body = 0;
  const int obA = obstacleRail.addRailNode({ -100, 0 }, h0);
  const int obB = obstacleRail.addRailNode({ 0, 0 }, h0);
  const int obC = obstacleRail.addRailNode({ 100, 0 }, h0);
  const int ob0 = obstacleRail.addRailSegment(obA, obB, { -66.667, 0 }, { -33.333, 0 }, false, 0.03);
  (void)obstacleRail.addRailSegment(obB, obC, { 33.333, 0 }, { 66.667, 0 }, false, 0.03);
  obstacleRail.build();
  road::TrainSystem obstacleSys;
  const int oid = obstacleSys.addConsist(obstacleRail, { road::sapsanLocomotive() }, ob0, 0, 40.0, 1, 20.0);
  if (oid >= 0) {
    const road::RoadSegment& os = obstacleRail.segs[size_t(ob0)];
    const road::Sample& os60 = os.sample[size_t(std::llround(60.0 / os.ds))];
    obstacleSys.obstacles.push_back({ os60.x, os60.z, 0.5, os60.h - 0.5, os60.h + 2.0 });
    obstacleSys.step(obstacleRail, 1.2, 1.0);
    check(obstacleSys.trains[0].cars[0].front.state == road::TrainMotion::Derailed,
          "a rigid body inside the 1.6 m x 4.2 m loading gauge derails the train");
  }
  obstacleRail.damageSpan(ob0, 70.0, 90.0);
  road::TrainSystem damagedSys;
  const int did = damagedSys.addConsist(obstacleRail, { road::sapsanLocomotive() }, ob0, 0, 40.0, 1, 20.0);
  if (did >= 0) {
    damagedSys.step(obstacleRail, 2.0, 1.0);
    check(damagedSys.trains[0].cars[0].front.state == road::TrainMotion::Derailed,
          "a damaged or cut span ahead detaches the bogie instead of letting it ride missing track");
  }

  // ---- in-game rail placement helpers + Sapsan spawn on placed rail ----
  road::RoadNetwork placeNet;
  placeNet.chart = chart;
  placeNet.body = 0;
  const road::V2 ra{ -120, 60 }, rb{ 20, 60 }, rc{ 20, 160 };
  const int roadAtStart = placeNet.addNode(ra, terrain(ra.x, ra.z));  // road node at the same spot must not be snapped
  const int placedRail = placeNet.placeRailSegment(ra, rb, false, road::kRailMaxGrade, 1.5, terrain(ra.x, ra.z),
                                                   terrain(rb.x, rb.z), nullptr, true);
  check(placedRail >= 0 && placeNet.segs[size_t(placedRail)].kind == road::CorridorKind::Rail &&
            placeNet.segs[size_t(placedRail)].trackCount == 1 &&
            placeNet.nodes[size_t(placeNet.segs[size_t(placedRail)].node0)].kind == road::CorridorKind::Rail &&
            placeNet.segs[size_t(placedRail)].node0 != roadAtStart,
        "rail placement creates rail nodes, keeps single track and does not snap to a road node");
  if (placedRail >= 0) {
    const bool doubled = placeNet.setRailDoubleTrack(placedRail, true);
    check(doubled && placeNet.segs[size_t(placedRail)].trackCount == 2 &&
              std::fabs(placeNet.segs[size_t(placedRail)].halfWidth - 4.4) < 1e-6,
          "rail upgrade toggles a segment between single and double track");
    const int curvedRail = placeNet.placeRailCurved(rb, road::V2{ 25, 110 }, rc, false, road::kRailMaxGrade, 1.5,
                                                    terrain(rb.x, rb.z), terrain(rc.x, rc.z), nullptr);
    check(curvedRail >= 0 && placeNet.segs[size_t(curvedRail)].kind == road::CorridorKind::Rail,
          "curved rail placement adds a rail segment that joins the existing rail node");
    road::TrainSystem spawnSys;
    const int sid = spawnSys.addConsist(placeNet, road::sapsanConsist(4), placedRail, 0, 129.0, 1, 0.0);
    check(sid >= 0 && spawnSys.trains[0].cars.size() == 5,
          "a full four-coach Sapsan consist spawns on a placed rail segment");
  }

  // ---- subway profile, deep bores, station caverns, platform support and mesh lights ----
  {
    road::RoadNetwork subNet;
    subNet.chart = chart;
    subNet.body = 0;
    const double hA = terrain(-100, 120) - 12.0, hB = terrain(100, 120) - 12.0;
    const int sn0 = subNet.addRailNode({ -100, 120 }, hA, road::RailProfile::Subway, true, -12.0);
    const int sn1 = subNet.addRailNode({ 100, 120 }, hB, road::RailProfile::Subway, false, -12.0);
    const int subSeg = subNet.addRailSegment(sn0, sn1, { -33.333, 120 }, { 33.333, 120 }, false,
                                             road::kSubwayMaxGrade, false, road::RailProfile::Subway, false);
    subNet.build();
    check(subSeg >= 0 && std::fabs(subNet.nodes[size_t(sn0)].elevationOffset + 12.0) < 0.05,
          "subway RailProfile places a deep rail segment with a stored negative node elevationOffset");
    if (subSeg >= 0) {
      const road::RoadSegment& ssg = subNet.segs[size_t(subSeg)];
      const road::Sample& smid = ssg.sample[ssg.sample.size() / 2];
      const road::Sample& ssta = ssg.sample[std::min(20, int(ssg.sample.size()) - 1)];
      bool allTunnel = true;
      for (const road::Sample& s : ssg.sample) if (s.mode != road::kSurfaceTunnel) allTunnel = false;
      check(allTunnel && ssg.railProfile == road::RailProfile::Subway,
            "a deep subway segment is entirely kSurfaceTunnel with RailProfile::Subway");
      check(ssg.subwayStation && std::fabs(ssg.platformHalfWidth - (ssg.halfWidth + road::kSubwayPlatformWidth)) < 1e-6 &&
                std::fabs(ssg.platformS1 - road::kSubwayPlatformLength) < 1.0,
            "a subterranean StationNode expands the rail into a platform cavern (half width + 3.4 m per side)");
      check(std::fabs(subNet.finalLocal(0, 120, false) - terrain(0, 120)) < 0.8 && smid.h < smid.terrain - 10.0,
            "the terrain surface stays intact above the subway bore (no accidental pits)");
      const double platH = subNet.supportLocal(-80, 124, terrain(-80, 124), ssta.h + road::kSubwayPlatformHeight, 0.7, false).h;
      check(std::fabs(platH - (ssta.h + road::kSubwayPlatformHeight)) < 0.05,
            "a walking body on the station platform rides the deck 1.05 m above the rail head");
      const road::SupportInfo inSub = subNet.supportLocal(0, 120, terrain(0, 120), smid.h + 0.5, 0.7, false);
      check(inSub.onTunnel && std::fabs(inSub.h - smid.h) < 0.05 && inSub.hasCeiling &&
                std::fabs(inSub.ceiling - (smid.h + road::kSubwayBoreCenter + road::kSubwayBoreRadius)) < 0.05,
            "a body inside the subway bore rides h(s) with the circular crown ceiling, not the terrain overhead");
      const double solid = subNet.solidBelowLocal(0, 120, smid.h + 0.5);
      check(std::fabs(solid - smid.h) < 0.05,
            "solidBelowLocal accepts the kSurfaceTunnel floor when bodyY is inside [h(s)-0.5, h(s)+boreHeight]");
      double bx = 0, bz = 123.0, cy = smid.h + road::kSubwayBoreCenter, nx = 0, nz = 0, ny = 0, push = 0;
      const bool clamped = subNet.clampToSubwayBore(bx, bz, cy, 0.8, 1.8, nx, nz, ny, push);
      const double radial = std::hypot(bz - 120.0, cy - (smid.h + road::kSubwayBoreCenter));
      check(clamped && radial <= road::kSubwayBoreRadius - 0.8 + 1e-5,
            "the subway bore clamp pushes a derailed body radially inward against the tube radius");
      bool shaftCut = false;
      for (const road::PortalCutout& pc : subNet.portalCutouts) if (pc.shaft) shaftCut = true;
      check(shaftCut, "a deep station node records an angled stair/escalator shaft opening in the portal cutout mask");
      road::clear();
      road::network() = subNet;
      std::vector<road::Vertex> subMesh;
      road::buildMesh(chart, 0.0, subMesh);
      bool hasLiner = false, hasPlatform = false, hasLight = false, hasSubRail = false;
      for (const road::Vertex& v : subMesh) {
        if (std::fabs(v.kind - 30.f) < 0.5f) hasLiner = true;
        if (std::fabs(v.kind - 31.f) < 0.5f) hasPlatform = true;
        if (std::fabs(v.kind - 32.f) < 0.5f) hasLight = true;
        if (v.kind < -2.5f) hasSubRail = true;
      }
      check(hasLiner && hasPlatform && hasLight && hasSubRail,
            "ROADV emits subway bore liner, platform decks, emissive strip lights and subway rail bed vertices");
      road::clear();
    }
    // tighter subway curve radius: ~100 m arc accepted by Subway, rejected by Mainline
    road::RoadNetwork curveNet;
    curveNet.chart = chart;
    curveNet.body = 0;
    const road::V2 c0{ 400, 400 }, c3{ 500, 500 };
    const int cn0 = curveNet.addRailNode(c0, terrain(c0.x, c0.z), road::RailProfile::Subway);
    const int cn1 = curveNet.addRailNode(c3, terrain(c3.x, c3.z), road::RailProfile::Subway);
    const int mainCurve = curveNet.addRailSegment(cn0, cn1, { 455.23, 400 }, { 500, 444.77 }, false,
                                                  road::kRailMaxGrade, false, road::RailProfile::Mainline);
    const int subCurve = curveNet.addRailSegment(cn0, cn1, { 455.23, 400 }, { 500, 444.77 }, false,
                                                 road::kSubwayMaxGrade, false, road::RailProfile::Subway);
    check(mainCurve < 0 && subCurve >= 0 && curveNet.segs[size_t(subCurve)].maxGrade <= road::kSubwayMaxGrade + 1e-9,
          "Subway accepts a ~100 m radius curve that Mainline rejects and clamps grade to 4.5 percent");
    // subway portal ramp: surface fill opens into a bore and records a portal cutout
    road::RoadNetwork rampNet;
    rampNet.chart = chart;
    rampNet.body = 0;
    const road::V2 r0{ -150, -200 }, r1{ 150, -200 };
    const double rh0 = terrain(r0.x, r0.z), rh1 = terrain(r1.x, r1.z) - 10.0;
    const int rn0 = rampNet.addRailNode(r0, rh0, road::RailProfile::Subway, false, 0.0);
    const int rn1 = rampNet.addRailNode(r1, rh1, road::RailProfile::Subway, false, rh1 - terrain(r1.x, r1.z));
    const int rampSeg = rampNet.addRailSegment(rn0, rn1, { -50, -200 }, { 50, -200 }, false,
                                               road::kSubwayMaxGrade, false, road::RailProfile::Subway, false);
    rampNet.build();
    bool anyFill = false, anyBore = false;
    if (rampSeg >= 0) {
      for (const road::Sample& s : rampNet.segs[size_t(rampSeg)].sample) {
        if (s.mode == road::kSurfaceFill) anyFill = true;
        if (s.mode == road::kSurfaceTunnel) anyBore = true;
      }
    }
    check(rampSeg >= 0 && anyFill && anyBore && !rampNet.portalCutouts.empty(),
          "a subway portal ramp surfaces through a fill transition and records a portal cutout mouth");
  }
}

}  // namespace

int main() {
  testSurfaceProperties();
  testGravityQueriesAndPlanetAnchors();
  testOrientationAndTangentFrame();
  testSixWheelContact();
  testSuspensionDampingAndAntiRoll();
  testVehicleCoreFixes();
  testKinematicAlongLane();
  testRoadTier1LaneFollower();
  testElevatedRoadBridges();
  testPillarsRailTunnelsAndTrains();
  testSteeringRateAckermannAndSpeedSensitivity();
  testGripRollingResistanceAndBrakeClamp();
  testDrivetrainReverseAndAutomaticHysteresis();
  testSleepWakeAndStaticRecord();
  testCurvedPlanetDriveAndMoonGravity();
  testWorldSurfaceQueryAndTunnels();
  testAutomaticWorldGravity();
  testAntiRollFeedsFrictionCircle();
  testDriveSplitNormalization();
  testVehicleFleetParking();
  testSpringDamperPacejkaAndLoadSensitivity();
  testWaterQueriesAndHullBuoyancy();
  testWorldWaterQueryUsesRealSea();
  testWindAndStormRaiseWaves();
  testVesselDemoSpawnsAndDrives();
  testHullPartialSubmersionAndSlamming();
  testBoatPlaningRudderAndHullSpeed();
  testKayakDirectionalDragPaddleAndStability();
  testJetSkiThrustSteeringAirborneAndLean();
  testVesselSleepStaticRecordAndFleet();
  testWoodRaftAndFloatingLogs();
  testLogCabinStacking();
  testCaveCrawlPassages();
  testGlobalWindAndWeatherEvents();
  testClayDepositsAndProspecting();
  testHomesteadMasonryMaterials();
  testSnowTracks();
  std::printf("vehicle_tests: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
