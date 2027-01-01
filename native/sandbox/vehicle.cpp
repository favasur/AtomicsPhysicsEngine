#include "vehicle.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "geology.h"
#include "interior.h"
#include "raycast.h"

namespace sandbox::vehicle {
namespace {

PlanetAnchor anchorOfPoint(Vec3 p, double radius) {
  const double r = lengthOf(p);
  if (!(r > 1e-12) || !std::isfinite(r)) return PlanetAnchor{};
  return PlanetAnchor{ p.x / r, p.y / r, p.z / r, r - radius };
}

Vec3 anchorDirection(const PlanetAnchor& a) {
  const Vec3 n{ a.nx, a.ny, a.nz };
  const double l = lengthOf(n);
  return l > 1e-12 ? n / l : Vec3{ 0, 0, 1 };
}

double finiteOr(double v, double fallback) { return std::isfinite(v) ? v : fallback; }

}  // namespace

SurfaceProperties surfacePropertiesFor(Material material, const SurfaceConditions& conditions) {
  SurfaceProperties p;
  switch (material) {
    case Material::Sand: p = { 0.55, 0.65, 0.050 }; break;
    case Material::Dirt: p = { 0.65, 0.25, 0.030 }; break;
    case Material::Gravel: p = { 0.72, 0.12, 0.025 }; break;
    case Material::StoneShard: p = { 0.90, 0.0, 0.012 }; break;
    case Material::Wood: p = { 0.55, 0.0, 0.020 }; break;
    case Material::Water: p = { 0.25, 0.80, 0.120 }; break;
    case Material::CopperOre:
    case Material::TinOre:
    case Material::IronOre: p = { 0.85, 0.0, 0.015 }; break;
    case Material::Lava: p = { 0.10, 0.50, 0.080 }; break;
    default: p = { 0.80, 0.0, 0.015 }; break;
  }
  const double wet = std::clamp(conditions.wetness, 0.0, 1.0);
  const double snow = std::clamp(conditions.snow, 0.0, 1.0);
  const double ice = std::clamp(conditions.ice, 0.0, 1.0);
  p.friction *= (1.0 - 0.28 * wet) * (1.0 - 0.38 * snow) * (1.0 - 0.65 * ice);
  p.friction = std::clamp(p.friction, 0.04, 2.0);
  p.sink = std::clamp(p.sink + 0.15 * snow + 0.05 * ice, 0.0, 1.0);
  p.rollingResistance += 0.02 * snow + 0.01 * ice;
  return p;
}

double pacejkaMagicFormula(double slip, double peakForce, double B, double C, double E,
                           double horizontalOffset, double verticalOffset) {
  const double D = std::max(0.0, finiteOr(peakForce, 0.0));
  const double x = finiteOr(slip, 0.0) + horizontalOffset;
  const double b = std::max(1e-6, std::fabs(B));
  const double c = std::max(1e-6, std::fabs(C));
  const double e = std::clamp(finiteOr(E, 0.0), -10.0, 10.0);
  const double u = b * x;
  const double shaped = u - e * (u - std::atan(u));
  return D * std::sin(c * std::atan(shaped)) + verticalOffset;
}

double tirePeakForce(double baseFriction, double normalForce, double nominalLoadN, double loadSensitivity) {
  const double mu = std::clamp(finiteOr(baseFriction, 0.0), 0.0, 2.0);
  const double fz = std::max(0.0, finiteOr(normalForce, 0.0));
  if (!(fz > 0.0)) return 0.0;
  double loadFactor = 1.0;
  if (nominalLoadN > 0.0 && std::isfinite(nominalLoadN)) {
    const double sensitivity = std::clamp(finiteOr(loadSensitivity, 0.0), 0.0, 0.75);
    const double loadRatio = fz / nominalLoadN;
    loadFactor = std::clamp(1.0 - sensitivity * std::max(0.0, loadRatio - 1.0), 0.35, 1.0);
  }
  return mu * loadFactor * fz;
}

WorldSurfaceQuery::WorldSurfaceQuery(const WorldAdapter& world, const EditStore* store,
                                     const std::vector<ExcavationRecord>* extraTunnels)
    : world_(world), store_(store), extraTunnels_(extraTunnels) {}

double WorldSurfaceQuery::planetRadius() const { return world_.radius(); }

double WorldSurfaceQuery::localGravityMps2(const PlanetAnchor& anchor) const {
  return gravityAt(world_, anchor, gravityDepth);
}

bool WorldSurfaceQuery::castRay(const PlanetAnchor& origin, const Vec3& directionPlanet, double maxDistance,
                                SurfaceHit& hit) const {
  hit = SurfaceHit{};
  const double radius = world_.radius();
  if (!(radius > 0.0) || !std::isfinite(radius) || !(maxDistance > 0.0) || !std::isfinite(maxDistance)) return false;
  const Vec3 dir = normalized(directionPlanet);
  if (lengthOf(dir) < 1e-12) return false;

  // Live heightfield ray through the world adapter's own ground query.
  const double d[3] = { dir.x, dir.y, dir.z };
  const RayHit ground = raycastGround(world_, origin, d, maxDistance);
  if (ground.hit && ground.distance <= maxDistance) {
    hit.hit = true;
    hit.distance = ground.distance;
    hit.height = ground.anchor.height;
    hit.normal = normalized(Vec3{ ground.normal[0], ground.normal[1], ground.normal[2] });
    if (lengthOf(hit.normal) < 1e-9) hit.normal = anchorDirection(ground.anchor);
    hit.material = materialForRock(groundRockAt(world_, PlanetAnchor{ ground.anchor.nx, ground.anchor.ny, ground.anchor.nz, 0.0 }));
  }

  // Tunnel floors: tunnel nodes are planet-anchored double spheres with a constant floor height over sea.
  std::vector<ExcavationRecord> nodes;
  if (store_ != nullptr) nodes = store_->tunnelNodes(world_);
  if (extraTunnels_ != nullptr) nodes.insert(nodes.end(), extraTunnels_->begin(), extraTunnels_->end());
  if (!nodes.empty()) {
    double p0[3] = {};
    world_.planetPoint(origin, p0[0], p0[1], p0[2]);
    const Vec3 p0v{ p0[0], p0[1], p0[2] };
    for (const ExcavationRecord& node : nodes) {
      if (node.kind != static_cast<uint8_t>(ExcavationKind::Tunnel)) continue;
      if (!(node.radius > 0.0) || !std::isfinite(node.radius) || !std::isfinite(node.height)) continue;
      const Vec3 nn = normalized(Vec3{ node.nx, node.ny, node.nz });
      if (lengthOf(nn) < 1e-9) continue;
      const double floorHeight = node.height - node.radius;
      const double denom = dot(dir, nn);
      if (std::fabs(denom) < 1e-9) continue;
      const double t = (radius + floorHeight - dot(p0v, nn)) / denom;
      if (!(t >= 0.0) || t > maxDistance) continue;
      const Vec3 p = p0v + dir * t;
      const double r = lengthOf(p);
      if (!(r > 1e-9)) continue;
      const Vec3 nPrime = p / r;
      const PlanetAnchor flat{ nPrime.x, nPrime.y, nPrime.z, 0.0 };
      const PlanetAnchor nodeFlat{ nn.x, nn.y, nn.z, 0.0 };
      if (world_.distanceMeters(flat, nodeFlat) > node.radius * 1.05) continue;
      if (hit.hit && hit.distance <= t + 1e-9) continue;
      hit.hit = true;
      hit.distance = t;
      hit.height = floorHeight;
      hit.normal = nPrime;
      hit.material = materialForRock(groundRockAt(world_, flat));
    }
  }

  if (!hit.hit) return false;
  const SurfaceProperties p = surfacePropertiesFor(hit.material, conditions);
  hit.friction = p.friction;
  hit.sink = p.sink;
  hit.rollingResistance = p.rollingResistance;
  return true;
}

double gravityAt(const WorldAdapter& world, const PlanetAnchor& anchor, double depth) {
  if (depth > 0.0 && std::isfinite(depth)) {
    const D3 n = normalized(D3{ anchor.nx, anchor.ny, anchor.nz });
    const InteriorSample sample = PlanetaryInterior::cached(world).sampleInterior(n, depth);
    if (std::isfinite(sample.gravityMps2) && sample.gravityMps2 > 0.0) return sample.gravityMps2;
  }
  const double g = world.surfaceGravityMps2(anchor);
  return (std::isfinite(g) && g > 0.0) ? g : StandardGravityMps2;
}

Vec3 gravityVectorPlanet(const WorldAdapter& world, const PlanetAnchor& anchor, double depth) {
  return anchorDirection(anchor) * (-gravityAt(world, anchor, depth));
}

VehicleSpec makePassengerCarSpec() {
  VehicleSpec spec;
  ChassisSpec& c = spec.chassis;
  c.massKg = 1500.0;
  c.Ixx = 2200.0; c.Iyy = 2800.0; c.Izz = 1500.0;
  c.comLocal = { 0.0, 0.0, -0.25 };
  c.dragCdA = 0.70;
  c.downforceCdA = 0.15;
  c.airDensity = 1.225;
  c.antiRollK = 12000.0;
  c.maxSteerAngle = 0.55;
  c.minSteerAngle = 0.08;
  c.steerRate = 2.4;
  c.steerReturnRate = 3.4;
  c.speedSteerGain = 0.012;

  auto wheel = [](double x, double y, bool steerable) {
    WheelSpec w;
    w.hardpointLocal = { x, y, 0.0 };
    w.radius = 0.35;
    w.restLen = 0.55;
    w.travel = 0.20;
    w.springK = 26000.0;
    w.damperBump = 2200.0;
    w.damperRebound = 3300.0;
    w.wheelInertiaKgM2 = 12.0;
    w.steerable = steerable;
    return w;
  };
  // Wheel order FL, FR, RL, RR. +x forward, +y right.
  spec.wheels = { wheel(1.30, -0.80, true), wheel(1.30, 0.80, true), wheel(-1.30, -0.80, false),
                  wheel(-1.30, 0.80, false) };

  DrivetrainSpec& d = spec.drivetrain;
  d.torqueCurve = { { 800.0, 160.0 }, { 2000.0, 260.0 }, { 4000.0, 240.0 }, { 5800.0, 190.0 }, { 6500.0, 150.0 } };
  d.idleRpm = 800.0;
  d.redlineRpm = 6500.0;
  d.gearRatios = { -3.20, 3.20, 2.00, 1.40, 1.00, 0.78 };
  d.finalDriveRatio = 3.70;
  d.driveSplit = { 0.0, 0.0, 0.5, 0.5 };       // rear-wheel drive
  d.brakeTorque = { 1300.0, 1300.0, 900.0, 900.0 };
  d.handbrakeTorque = { 0.0, 0.0, 1800.0, 1800.0 };
  d.engineBrakeTorque = 40.0;
  d.engineInertiaKgM2 = 0.22;
  d.drivetrainEfficiency = 0.9;
  d.shiftDelay = 0.35;
  d.upshiftRpm = 5200.0;
  d.downshiftRpm = 2600.0;
  return spec;
}

Vehicle::Vehicle(const VehicleSpec& spec) { setSpec(spec); }

void Vehicle::setSpec(const VehicleSpec& spec) {
  spec_ = spec;
  std::sort(spec_.drivetrain.torqueCurve.begin(), spec_.drivetrain.torqueCurve.end(),
            [](const EngineTorquePoint& a, const EngineTorquePoint& b) { return a.rpm < b.rpm; });
  rebuildContactStorage();
  engineRpm_ = std::max(1.0, spec_.drivetrain.idleRpm);
  gear_ = forwardGearCount() > 0.0 ? 1 : (spec_.drivetrain.gearRatios.empty() ? 1 : 0);
}

void Vehicle::rebuildContactStorage() {
  const size_t n = spec_.wheels.size();
  contacts_.assign(n, WheelContact{});
  wheelSteerAngles_.assign(n, 0.0);
  wheelAngularSpeed_.assign(n, 0.0);
  prevCompression_.assign(n, 0.0);
  prevCompressionValid_.assign(n, 0);
  relaxedSlipLong_.assign(n, 0.0);
  relaxedSlipLat_.assign(n, 0.0);
}

void Vehicle::reset(const PlanetAnchor& anchor, const Quat& orientation, uint64_t id, int body) {
  state_ = ChassisState{};
  state_.anchor = anchor;
  state_.anchor.nx = finiteOr(anchor.nx, 0.0);
  state_.anchor.ny = finiteOr(anchor.ny, 0.0);
  state_.anchor.nz = finiteOr(anchor.nz, 1.0);
  const Vec3 n = anchorDirection(state_.anchor);
  state_.anchor.nx = n.x; state_.anchor.ny = n.y; state_.anchor.nz = n.z;
  state_.anchor.height = finiteOr(anchor.height, 0.0);
  state_.orientation = normalized(orientation);
  lastForces_ = VehicleForces{};
  rebuildContactStorage();
  steerAngle_ = 0.0;
  engineRpm_ = std::max(1.0, spec_.drivetrain.idleRpm);
  gear_ = forwardGearCount() > 0.0 ? 1 : (spec_.drivetrain.gearRatios.empty() ? 1 : 0);
  shiftTimer_ = 0.0;
  accumulator_ = 0.0;
  asleep_ = false;
  sleepTimer_ = 0.0;
  id_ = id;
  body_ = body;
  parkedRecord_ = VehicleStaticRecord{};
}

void Vehicle::setFixedStep(double seconds) {
  if (!(std::isfinite(seconds) && seconds > 0.0)) return;
  fixedStep_ = std::clamp(seconds, 1.0 / 240.0, 1.0 / 120.0);
  accumulator_ = 0.0;
}

double Vehicle::forwardGearCount() const {
  if (spec_.drivetrain.gearRatios.empty()) return 1.0;
  return double(std::max(0, int(spec_.drivetrain.gearRatios.size()) - 1));
}

double Vehicle::gearRatio() const {
  const auto& g = spec_.drivetrain.gearRatios;
  if (g.empty()) return gear_ == 0 ? 0.0 : 1.0;
  if (gear_ == 0) return 0.0;
  const int idx = gear_ < 0 ? 0 : std::min(gear_, int(g.size()) - 1);
  return g[size_t(idx)];
}

double Vehicle::engineTorqueAt(double rpm) const {
  const auto& curve = spec_.drivetrain.torqueCurve;
  if (curve.empty()) return 180.0;
  if (rpm <= curve.front().rpm) return curve.front().torqueNm;
  if (rpm >= curve.back().rpm) return curve.back().torqueNm;
  for (size_t i = 1; i < curve.size(); i++) {
    if (rpm > curve[i].rpm) continue;
    const EngineTorquePoint& a = curve[i - 1];
    const EngineTorquePoint& b = curve[i];
    const double span = b.rpm - a.rpm;
    const double f = span > 1e-9 ? (rpm - a.rpm) / span : 0.0;
    return a.torqueNm + (b.torqueNm - a.torqueNm) * f;
  }
  return curve.back().torqueNm;
}

bool Vehicle::inputActive(const VehicleControlInput& control) const {
  return std::fabs(control.throttle) > 0.02 || std::fabs(control.brake) > 0.02 ||
         std::fabs(control.steer) > 0.02 || std::fabs(control.handbrake) > 0.02 || control.gearRequest != 0;
}

void Vehicle::updateSteering(const VehicleControlInput& control, double dt) {
  const double raw = std::clamp(finiteOr(control.steer, 0.0), -1.0, 1.0);
  const double forwardSpeed = std::fabs(state_.velocityLocal.x);
  const double gain = std::max(0.0, spec_.chassis.speedSteerGain);
  const double speedScale = 1.0 / (1.0 + gain * forwardSpeed * forwardSpeed);
  const double maxAngle = std::max(std::max(0.01, spec_.chassis.minSteerAngle), spec_.chassis.maxSteerAngle * speedScale);
  const double target = raw * maxAngle;
  const bool towardCentre = std::fabs(target) <= std::fabs(steerAngle_) || target * steerAngle_ < 0.0;
  const double rate = std::max(0.0, towardCentre ? spec_.chassis.steerReturnRate : spec_.chassis.steerRate);
  const double limit = rate * dt;
  const double delta = std::clamp(target - steerAngle_, -limit, limit);
  steerAngle_ += delta;
  if (std::fabs(steerAngle_) < 1e-7 && std::fabs(raw) < 1e-6) steerAngle_ = 0.0;
}

void Vehicle::updateGear(const VehicleControlInput& control, double forwardSpeed, double dt) {
  const int forwardCount = std::max(0, int(spec_.drivetrain.gearRatios.empty() ? 2 : spec_.drivetrain.gearRatios.size()) - 1);
  const double delay = std::max(0.0, spec_.drivetrain.shiftDelay);
  if (control.gearRequest < 0) {
    if (gear_ != -1) { gear_ = -1; shiftTimer_ = delay; }
    return;
  }
  if (control.gearRequest > 0) {
    const int g = std::clamp(control.gearRequest, 1, std::max(1, forwardCount));
    if (gear_ != g) { gear_ = g; shiftTimer_ = delay; }
    return;
  }
  if (shiftTimer_ > 0.0) {
    shiftTimer_ = std::max(0.0, shiftTimer_ - dt);
    return;
  }
  if (forwardCount <= 0) { gear_ = 0; return; }
  if (gear_ < 0) {
    if (forwardSpeed > 0.2) { gear_ = 1; shiftTimer_ = delay; }
    return;
  }
  if (gear_ == 0) { gear_ = 1; shiftTimer_ = delay; return; }
  double up = spec_.drivetrain.upshiftRpm > 0.0 ? spec_.drivetrain.upshiftRpm : 0.82 * spec_.drivetrain.redlineRpm;
  double down = spec_.drivetrain.downshiftRpm > 0.0 ? spec_.drivetrain.downshiftRpm : 0.55 * spec_.drivetrain.redlineRpm;
  if (up <= down) up = down + 200.0;
  if (gear_ < forwardCount && engineRpm_ >= up) { gear_++; shiftTimer_ = delay; }
  else if (gear_ > 1 && engineRpm_ <= down) { gear_--; shiftTimer_ = delay; }
}

bool Vehicle::wake() {
  const bool wasAsleep = asleep_;
  asleep_ = false;
  sleepTimer_ = 0.0;
  parkedRecord_.valid = false;
  return wasAsleep;
}

void Vehicle::bump(const Vec3& impulsePlanet, const Vec3& pointOffsetPlanet) {
  wake();
  const double mass = std::max(0.1, spec_.chassis.massKg);
  const Quat q = normalized(state_.orientation);
  state_.velocityLocal += rotate(conjugate(q), impulsePlanet / mass);
  const Vec3 angularImpulsePlanet = cross(pointOffsetPlanet, impulsePlanet);
  const Vec3 angularImpulseBody = rotate(conjugate(q), angularImpulsePlanet);
  state_.angularVelocityLocal.x += angularImpulseBody.x / std::max(1e-6, spec_.chassis.Ixx);
  state_.angularVelocityLocal.y += angularImpulseBody.y / std::max(1e-6, spec_.chassis.Iyy);
  state_.angularVelocityLocal.z += angularImpulseBody.z / std::max(1e-6, spec_.chassis.Izz);
}

VehicleForces Vehicle::step(const VehicleControlInput& control, const VehicleSurfaceQuery& surface, double gravityMps2,
                            double frameDt) {
  if (!(frameDt > 0.0) || !std::isfinite(frameDt)) return lastForces_;
  if (inputActive(control)) wake();
  if (asleep_) {
    accumulator_ = 0.0;
    return VehicleForces{};
  }
  accumulator_ += std::min(frameDt, 0.25);
  bool ran = false;
  VehicleForces forces = lastForces_;
  int guard = 0;
  while (accumulator_ + 1e-12 >= fixedStep_ && guard++ < 10000) {
    forces = substep(control, surface, gravityMps2, fixedStep_);
    accumulator_ -= fixedStep_;
    ran = true;
    if (asleep_) { accumulator_ = 0.0; break; }
  }
  if (ran) lastForces_ = forces;
  return lastForces_;
}

VehicleForces Vehicle::step(const VehicleControlInput& control, const VehicleSurfaceQuery& surface, double frameDt) {
  if (!(frameDt > 0.0) || !std::isfinite(frameDt)) return lastForces_;
  if (inputActive(control)) wake();
  if (asleep_) {
    accumulator_ = 0.0;
    return VehicleForces{};
  }
  accumulator_ += std::min(frameDt, 0.25);
  bool ran = false;
  VehicleForces forces = lastForces_;
  int guard = 0;
  while (accumulator_ + 1e-12 >= fixedStep_ && guard++ < 10000) {
    forces = substep(control, surface, surface.localGravityMps2(state_.anchor), fixedStep_);
    accumulator_ -= fixedStep_;
    ran = true;
    if (asleep_) { accumulator_ = 0.0; break; }
  }
  if (ran) lastForces_ = forces;
  return lastForces_;
}

VehicleForces Vehicle::substep(const VehicleControlInput& control, const VehicleSurfaceQuery& surface, double dt) {
  return substep(control, surface, surface.localGravityMps2(state_.anchor), dt);
}

VehicleForces Vehicle::substep(const VehicleControlInput& control, const VehicleSurfaceQuery& surface,
                               double gravityMps2, double dt) {
  if (!(dt > 0.0) || !std::isfinite(dt)) return VehicleForces{};
  if (inputActive(control)) wake();
  if (asleep_) return VehicleForces{};
  if (spec_.wheels.empty()) return VehicleForces{};

  VehicleControlInput in = control;
  in.throttle = std::clamp(finiteOr(in.throttle, 0.0), 0.0, 1.0);
  in.brake = std::clamp(finiteOr(in.brake, 0.0), 0.0, 1.0);
  in.steer = std::clamp(finiteOr(in.steer, 0.0), -1.0, 1.0);
  in.handbrake = std::clamp(finiteOr(in.handbrake, 0.0), 0.0, 1.0);

  if (contacts_.size() != spec_.wheels.size()) rebuildContactStorage();
  updateSteering(in, dt);

  const Quat q = normalized(state_.orientation);
  state_.orientation = q;
  Vec3 n = anchorDirection(state_.anchor);
  state_.anchor.nx = n.x; state_.anchor.ny = n.y; state_.anchor.nz = n.z;
  const double radius = surface.planetRadius();
  if (!(radius > 0.0) || !std::isfinite(radius)) return VehicleForces{};
  const double mass = std::max(0.1, spec_.chassis.massKg);
  const double g = (std::isfinite(gravityMps2) && gravityMps2 > 0.0) ? gravityMps2 : StandardGravityMps2;

  Vec3 comPos = n * (radius + state_.anchor.height);
  const Vec3 bodyForward = rotate(q, Vec3{ 1, 0, 0 });
  const Vec3 bodyUp = rotate(q, Vec3{ 0, 0, 1 });
  const Vec3 worldVelocity = rotate(q, state_.velocityLocal);
  const Vec3 worldOmega = rotate(q, state_.angularVelocityLocal);

  // Steering geometry: Ackermann inner wheel turns sharper than the outer wheel.
  double wheelbase = 2.6, track = 1.6;
  double frontSum = 0, rearSum = 0;
  int frontCount = 0, rearCount = 0;
  double leftTrack = 0, rightTrack = 0;
  for (const WheelSpec& w : spec_.wheels) {
    if (w.steerable) {
      frontSum += w.hardpointLocal.x; frontCount++;
      if (w.hardpointLocal.y < 0) leftTrack = std::max(leftTrack, -w.hardpointLocal.y);
      else rightTrack = std::max(rightTrack, w.hardpointLocal.y);
    } else {
      rearSum += w.hardpointLocal.x; rearCount++;
    }
  }
  if (frontCount > 0 && rearCount > 0) wheelbase = std::max(0.5, std::fabs(frontSum / frontCount - rearSum / rearCount));
  if (leftTrack + rightTrack > 0.1) track = leftTrack + rightTrack;
  const double baseSteer = steerAngle_;
  for (size_t i = 0; i < spec_.wheels.size(); i++) {
    const WheelSpec& w = spec_.wheels[i];
    if (!w.steerable || std::fabs(baseSteer) < 1e-6) {
      wheelSteerAngles_[i] = 0.0;
      continue;
    }
    const double absBase = std::min(std::fabs(baseSteer), 1.2);
    const double turnRadius = wheelbase / std::tan(absBase);
    const double halfTrack = 0.5 * track;
    const bool inner = baseSteer > 0.0 ? (w.hardpointLocal.y < 0.0) : (w.hardpointLocal.y > 0.0);
    const double arm = inner ? std::max(0.25, turnRadius - halfTrack) : (turnRadius + halfTrack);
    const double angle = std::atan(wheelbase / arm);
    wheelSteerAngles_[i] = std::copysign(angle, baseSteer);
  }

  const double airDensity = std::max(0.0, spec_.chassis.airDensity);
  const double speed = lengthOf(worldVelocity);
  Vec3 totalForce = n * (-mass * g);
  if (speed > 1e-6) totalForce += worldVelocity * (-0.5 * airDensity * spec_.chassis.dragCdA * speed);
  if (speed > 1e-6 && spec_.chassis.downforceCdA > 0.0)
    totalForce += bodyUp * (-0.5 * airDensity * spec_.chassis.downforceCdA * speed * speed);
  Vec3 totalTorque{};

  const size_t nWheels = spec_.wheels.size();
  std::vector<SurfaceHit> hits(nWheels);
  std::vector<double> comp(nWheels, 0.0), compSpeed(nWheels, 0.0), springN(nWheels, 0.0);
  std::vector<double> tireLong(nWheels, 0.0);
  std::vector<Vec3> hardpointOffsets(nWheels), contactPoints(nWheels), contactNormals(nWheels);

  // 1-2. Suspension ray cast and spring-damper normal load per wheel.
  for (size_t i = 0; i < nWheels; i++) {
    const WheelSpec& w = spec_.wheels[i];
    const Vec3 hardpointCom = w.hardpointLocal - spec_.chassis.comLocal;
    hardpointOffsets[i] = rotate(q, hardpointCom);
    const Vec3 hardpointWorld = comPos + hardpointOffsets[i];
    const PlanetAnchor origin = anchorOfPoint(hardpointWorld, radius);
    const Vec3 down = -bodyUp;
    SurfaceHit hit;
    const bool got = surface.castRay(origin, down, w.restLen + 0.05, hit) && hit.hit &&
                     std::isfinite(hit.distance) && hit.distance >= 0.0 && hit.distance <= w.restLen + 1e-6;
    WheelContact& wc = contacts_[i];
    wc = WheelContact{};
    if (!got) {
      const double prev = prevCompressionValid_[i] ? prevCompression_[i] : 0.0;
      compSpeed[i] = (0.0 - prev) / dt;
      prevCompression_[i] = 0.0;
      prevCompressionValid_[i] = 1;
      wc.grounded = false;
      wc.compressionSpeed = compSpeed[i];
      wc.contactPointPlanet = hardpointWorld + down * w.restLen;
      wc.contactNormalPlanet = n;
      continue;
    }
    hits[i] = hit;
    const double x = std::clamp(w.restLen - hit.distance, 0.0, w.travel);
    const double prev = prevCompressionValid_[i] ? prevCompression_[i] : x;
    const double vc = (x - prev) / dt;
    prevCompression_[i] = x;
    prevCompressionValid_[i] = 1;
    comp[i] = x;
    compSpeed[i] = vc;
    const double damper = vc >= 0.0 ? w.damperBump : w.damperRebound;
    const Vec3 normal = lengthOf(hit.normal) > 1e-9 ? normalized(hit.normal) : n;
    // A steep wall hit cannot push along the chassis up axis; scale the suspension load by the support cosine.
    const double support = std::max(0.0, dot(bodyUp, normal));
    const double bumpStart = w.travel * std::clamp(finiteOr(w.bumpStopStart, 0.85), 0.0, 1.0);
    const double bumpX = std::max(0.0, x - bumpStart);
    const double bumpForce = std::max(0.0, w.bumpStopK) * bumpX +
                             (bumpX > 0.0 ? std::max(0.0, w.bumpStopDamp) * vc : 0.0);
    const double fn = std::max(0.0, w.springK * x + damper * vc + bumpForce) * support;
    springN[i] = fn;
    contactNormals[i] = normal;
    contactPoints[i] = hardpointWorld + down * hit.distance;
    wc.grounded = true;
    wc.compression = x;
    wc.compressionSpeed = vc;
    wc.normalForce = fn;
    wc.contactPointPlanet = contactPoints[i];
    wc.contactNormalPlanet = normal;
    wc.steerAngle = wheelSteerAngles_[i];
  }

  // 3. Anti-roll bar between left/right wheel pairs: up on the compressed side, down on the unloaded side.
  std::vector<char> paired(nWheels, 0);
  for (size_t i = 0; i < nWheels; i++) {
    if (paired[i]) continue;
    for (size_t j = i + 1; j < nWheels; j++) {
      if (paired[j]) continue;
      const WheelSpec& a = spec_.wheels[i];
      const WheelSpec& b = spec_.wheels[j];
      if (std::fabs(a.hardpointLocal.x - b.hardpointLocal.x) > 0.25) continue;
      if (a.hardpointLocal.y * b.hardpointLocal.y >= 0.0) continue;
      paired[i] = paired[j] = 1;
      if (!contacts_[i].grounded || !contacts_[j].grounded) break;
      double transfer = spec_.chassis.antiRollK * (comp[i] - comp[j]);
      // Clamp the transfer to the load available on the unloading wheel so normal force never goes negative.
      if (transfer > 0.0) transfer = std::min(transfer, std::max(0.0, springN[j]));
      else transfer = std::max(transfer, -std::max(0.0, springN[i]));
      if (std::fabs(transfer) > 0.0) {
        // Feed the transferred load into the contact patch so both support and the friction circle use it.
        springN[i] = std::max(0.0, springN[i] + transfer);
        springN[j] = std::max(0.0, springN[j] - transfer);
        contacts_[i].normalForce = springN[i];
        contacts_[j].normalForce = springN[j];
      }
      break;
    }
  }

  // 4. Coupled tyre grip inside the friction circle, with sink and rolling resistance.
  for (size_t i = 0; i < nWheels; i++) {
    if (!contacts_[i].grounded || !(springN[i] > 0.0)) continue;
    const WheelSpec& w = spec_.wheels[i];
    const Vec3 nS = contactNormals[i];
    const double steer = wheelSteerAngles_[i];
    // Positive steer turns left, which is toward -right in our +forward/+right/+up body frame.
    Vec3 wheelForward = rotate(q, Vec3{ std::cos(steer), -std::sin(steer), 0.0 });
    wheelForward = wheelForward - nS * dot(wheelForward, nS);
    if (lengthOf(wheelForward) < 1e-9) wheelForward = bodyForward - nS * dot(bodyForward, nS);
    wheelForward = normalized(wheelForward);
    const Vec3 wheelLateral = normalized(cross(nS, wheelForward));
    const Vec3 rContact = contactPoints[i] - comPos;
    const Vec3 vContact = worldVelocity + cross(worldOmega, rContact);
    const double vLong = dot(vContact, wheelForward);
    const double vLat = dot(vContact, wheelLateral);
    const double denom = std::max(std::fabs(vLong), 1.2);
    const double slipRatio = (wheelAngularSpeed_[i] * w.radius - vLong) / denom;
    const double tanAlpha = vLat / denom;
    // Low-speed tyre relaxation: blend slip toward the steady slip over roughly one relaxation length.
    const double targetLong = std::clamp(slipRatio, -4.0, 4.0);
    const double targetLat = std::clamp(-tanAlpha, -4.0, 4.0);
    const double relaxSpeed = std::max(std::hypot(vLong, vLat), std::fabs(wheelAngularSpeed_[i] * w.radius));
    const double relaxAlpha = std::clamp(dt * relaxSpeed / TyreRelaxationLengthM, 0.0, 1.0);
    relaxedSlipLong_[i] += (targetLong - relaxedSlipLong_[i]) * relaxAlpha;
    relaxedSlipLat_[i] += (targetLat - relaxedSlipLat_[i]) * relaxAlpha;
    const double kappa = relaxedSlipLong_[i];
    const double lateralSlip = relaxedSlipLat_[i];
    const TireSpec& tire = w.tire;
    const double nominalLoad = tire.nominalLoadN > 0.0 ? tire.nominalLoadN : std::max(1.0, mass * g / double(nWheels));
    const double peakFriction = tirePeakForce(hits[i].friction, springN[i], nominalLoad, tire.loadSensitivity);
    double flong = pacejkaMagicFormula(kappa, peakFriction, tire.pacejkaBLong, tire.pacejkaCLong,
                                       tire.pacejkaELong, tire.pacejkaSh, tire.pacejkaSv);
    double flat = pacejkaMagicFormula(lateralSlip, peakFriction, tire.pacejkaBLat, tire.pacejkaCLat,
                                      tire.pacejkaELat, tire.pacejkaSh, tire.pacejkaSv);
    // Combined-slip ellipse: (Fx / Dx)^2 + (Fy / Dy)^2 <= 1.
    const double ellipseScale = peakFriction > 1e-12
                                    ? std::hypot(flong / peakFriction, flat / peakFriction)
                                    : 0.0;
    if (ellipseScale > 1.0) {
      flong /= ellipseScale;
      flat /= ellipseScale;
    }
    const double rrCoef = std::max(0.0, hits[i].rollingResistance) + 0.30 * std::clamp(hits[i].sink, 0.0, 1.0);
    const double rollForce = -std::clamp(vLong / 0.5, -1.0, 1.0) * rrCoef * springN[i];
    double totalLong = flong + rollForce;
    double totalLat = flat;
    const double totalMag = std::hypot(totalLong, totalLat);
    if (totalMag > peakFriction && totalMag > 1e-12) {
      totalLong *= peakFriction / totalMag;
      totalLat *= peakFriction / totalMag;
    }
    tireLong[i] = flong;
    const Vec3 wheelForce = nS * springN[i] + wheelForward * totalLong + wheelLateral * totalLat;
    totalForce += wheelForce;
    totalTorque += cross(rContact, wheelForce);

    WheelContact& wc = contacts_[i];
    wc.slipRatio = slipRatio;
    wc.slipAngle = std::atan2(vLat, std::max(std::fabs(vLong), 1.2));
    wc.longitudinalForce = totalLong;
    wc.lateralForce = totalLat;
    wc.rollingResistance = std::fabs(rollForce);
  }

  // 5. Drivetrain: wheel drive torque against wheel reaction and brakes, engine RPM, axle speed and gear.
  const double ratio = gearRatio();
  const double finalDrive = spec_.drivetrain.finalDriveRatio;
  const double rpmNow = std::clamp(engineRpm_, std::max(1.0, spec_.drivetrain.idleRpm), std::max(1.0, spec_.drivetrain.redlineRpm));
  const double throttle = in.throttle;
  const double engineTorque = engineTorqueAt(rpmNow) * throttle;
  const double efficiency = std::clamp(spec_.drivetrain.drivetrainEfficiency, 0.05, 1.0);
  double requestedSplitSum = 0.0;
  for (size_t i = 0; i < nWheels; i++) {
    requestedSplitSum += i < spec_.drivetrain.driveSplit.size()
                             ? std::clamp(spec_.drivetrain.driveSplit[i], 0.0, 1.0)
                             : 0.0;
  }
  double drivenSplitSum = 0.0, drivenOmegaSum = 0.0, reactionTorque = 0.0;
  for (size_t i = 0; i < nWheels; i++) {
    const WheelSpec& w = spec_.wheels[i];
    const double requestedSplit = i < spec_.drivetrain.driveSplit.size()
                                      ? std::clamp(spec_.drivetrain.driveSplit[i], 0.0, 1.0)
                                      : 0.0;
    // Normalize shares so AWD with {1,1,1,1} or a 6x6 with {1,1,1,1,1,1} does not multiply engine torque.
    const double split = requestedSplitSum > 1e-9 ? requestedSplit / requestedSplitSum : 0.0;
    const double driveTorque = engineTorque * ratio * finalDrive * split * efficiency;
    const double inertia = std::max(0.05, w.wheelInertiaKgM2);
    double omega = wheelAngularSpeed_[i] + (driveTorque - tireLong[i] * w.radius) / inertia * dt;
    double brakeN = 0.0;
    if (i < spec_.drivetrain.brakeTorque.size()) brakeN = in.brake * std::max(0.0, spec_.drivetrain.brakeTorque[i]);
    double handN = 0.0;
    if (!spec_.drivetrain.handbrakeTorque.empty()) {
      if (i < spec_.drivetrain.handbrakeTorque.size()) handN = in.handbrake * std::max(0.0, spec_.drivetrain.handbrakeTorque[i]);
    } else if (!w.steerable) {
      handN = in.handbrake * 1200.0;
    }
    const double brakeTotal = brakeN + handN;
    if (brakeTotal > 0.0) {
      const double dOmega = brakeTotal / inertia * dt;
      if (std::fabs(omega) <= dOmega) omega = 0.0;
      else omega -= std::copysign(dOmega, omega);
    }
    wheelAngularSpeed_[i] = std::clamp(omega, -300.0, 300.0);
    if (split > 0.0) {
      drivenSplitSum += split;
      drivenOmegaSum += wheelAngularSpeed_[i] * split;
      reactionTorque += tireLong[i] * w.radius * split;
    }
    contacts_[i].wheelAngularSpeed = wheelAngularSpeed_[i];
  }

  const double idle = std::max(1.0, spec_.drivetrain.idleRpm);
  const double redline = std::max(idle + 1.0, spec_.drivetrain.redlineRpm);
  const double targetOmega = drivenSplitSum > 1e-9 ? (drivenOmegaSum / drivenSplitSum) * ratio * finalDrive : 0.0;
  const double reflectedReaction = std::fabs(ratio * finalDrive) > 1e-6 ? reactionTorque / (ratio * finalDrive) : 0.0;
  const double engineBrake = (1.0 - throttle) * spec_.drivetrain.engineBrakeTorque * (rpmNow / redline);
  double omegaEngine = engineRpm_ * 2.0 * 3.14159265358979323846 / 60.0;
  omegaEngine += (engineTorque - reflectedReaction - engineBrake) / std::max(0.02, spec_.drivetrain.engineInertiaKgM2) * dt;
  if (gear_ != 0 && drivenSplitSum > 1e-9) {
    const double blend = std::clamp(dt * 6.0, 0.0, 1.0);
    omegaEngine += (targetOmega - omegaEngine) * blend;
  }
  double rpm = omegaEngine * 60.0 / (2.0 * 3.14159265358979323846);
  engineRpm_ = std::clamp(rpm, idle, redline);

  // Static friction hold below 1.5 m/s: cancel tangential creep when the tyres have enough grip.
  const Vec3 horizontalVelocity = worldVelocity - n * dot(worldVelocity, n);
  const bool noPedals = in.throttle < 0.05 && in.brake < 0.05 && in.handbrake < 0.05;
  if (noPedals && lengthOf(horizontalVelocity) < LowSpeedTyreMps) {
    double staticCapacity = 0.0;
    for (size_t i = 0; i < nWheels; i++) {
      if (!contacts_[i].grounded || !(springN[i] > 0.0)) continue;
      staticCapacity += std::clamp(hits[i].friction, 0.0, 2.0) * springN[i];
    }
    if (staticCapacity > 0.0) {
      const Vec3 horizontalForce = totalForce - n * dot(totalForce, n);
      const Vec3 required = -(horizontalVelocity * (mass / dt) + horizontalForce);
      const double requiredMag = lengthOf(required);
      if (requiredMag > 1e-12) {
        const bool fullHold = requiredMag <= staticCapacity;
        totalForce += fullHold ? required : required * (staticCapacity / requiredMag);
        if (fullHold) {
          std::fill(wheelAngularSpeed_.begin(), wheelAngularSpeed_.end(), 0.0);
          for (WheelContact& c : contacts_) c.wheelAngularSpeed = 0.0;
        }
      }
    }
  }

  // Integrate the rigid chassis in body-local linear and angular coordinates.
  const Vec3 forceBody = rotate(conjugate(q), totalForce);
  const Vec3 torqueBody = rotate(conjugate(q), totalTorque);
  const Vec3 oldOmega = state_.angularVelocityLocal;
  const Vec3 omegaDot{
    (torqueBody.x - (spec_.chassis.Izz - spec_.chassis.Iyy) * oldOmega.y * oldOmega.z) / std::max(1e-6, spec_.chassis.Ixx),
    (torqueBody.y - (spec_.chassis.Ixx - spec_.chassis.Izz) * oldOmega.z * oldOmega.x) / std::max(1e-6, spec_.chassis.Iyy),
    (torqueBody.z - (spec_.chassis.Iyy - spec_.chassis.Ixx) * oldOmega.x * oldOmega.y) / std::max(1e-6, spec_.chassis.Izz)
  };
  const Vec3 newOmega = oldOmega + omegaDot * dt;
  const Vec3 newVelocity = state_.velocityLocal + forceBody * (dt / mass);
  const Vec3 omegaMid = (oldOmega + newOmega) * 0.5;
  const Quat omegaQ{ 0.0, omegaMid.x, omegaMid.y, omegaMid.z };
  const Quat qDot = multiply(q, omegaQ);
  const Quat newQ = normalized(Quat{ q.w + 0.5 * qDot.w * dt, q.x + 0.5 * qDot.x * dt,
                                     q.y + 0.5 * qDot.y * dt, q.z + 0.5 * qDot.z * dt });
  const Vec3 newWorldVelocity = rotate(newQ, newVelocity);
  const Vec3 newPos = comPos + newWorldVelocity * dt;
  const double newRadius = lengthOf(newPos);
  if (newRadius > 1e-9) {
    const Vec3 newN = newPos / newRadius;
    state_.anchor.nx = newN.x;
    state_.anchor.ny = newN.y;
    state_.anchor.nz = newN.z;
    state_.anchor.height = newRadius - radius;
  }
  state_.orientation = newQ;
  state_.velocityLocal = newVelocity;
  state_.angularVelocityLocal = newOmega;

  updateGear(in, state_.velocityLocal.x, dt);

  // Local tangent frame output: +forward (body forward projected), +right, +up (radial n).
  const TangentFrame frame = tangentFrame(state_.anchor, state_.orientation);
  lastForces_.forcePlanet = totalForce;
  lastForces_.torquePlanet = totalTorque;
  lastForces_.forceLocal = Vec3{ dot(totalForce, frame.forward), dot(totalForce, frame.right), dot(totalForce, frame.up) };
  lastForces_.torqueLocal = Vec3{ dot(totalTorque, frame.forward), dot(totalTorque, frame.right), dot(totalTorque, frame.up) };

  // Parked, settled vehicles sleep and leave the live physics slots until input or a bump wakes them.
  bool allGrounded = !contacts_.empty();
  for (const WheelContact& c : contacts_) if (!c.grounded) allGrounded = false;
  const bool quiet = !inputActive(in) && lengthOf(state_.velocityLocal) < spec_.chassis.sleepSpeed &&
                     lengthOf(state_.angularVelocityLocal) < spec_.chassis.sleepAngularSpeed && allGrounded;
  if (quiet) sleepTimer_ += dt;
  else sleepTimer_ = 0.0;
  const double delay = spec_.chassis.sleepDelay > 0.0 ? spec_.chassis.sleepDelay : 1.0;
  if (quiet && sleepTimer_ >= delay) {
    asleep_ = true;
    state_.velocityLocal = Vec3{};
    state_.angularVelocityLocal = Vec3{};
    std::fill(wheelAngularSpeed_.begin(), wheelAngularSpeed_.end(), 0.0);
    for (WheelContact& c : contacts_) c.wheelAngularSpeed = 0.0;
    parkedRecord_ = VehicleStaticRecord{ id_, uint8_t(std::clamp(body_, 0, 255)), state_.anchor, state_.orientation, true };
    lastForces_ = VehicleForces{};
    return lastForces_;
  }
  return lastForces_;
}

bool VehicleFleet::hasLive(const Vehicle* vehicle) const {
  return std::find(live_.begin(), live_.end(), vehicle) != live_.end();
}

void VehicleFleet::removeLive(const Vehicle* vehicle) {
  live_.erase(std::remove(live_.begin(), live_.end(), vehicle), live_.end());
}

void VehicleFleet::updateRecord(const Vehicle& vehicle) {
  const VehicleStaticRecord& record = vehicle.parkedRecord();
  for (VehicleStaticRecord& existing : parked_) {
    if (existing.id == record.id) { existing = record; return; }
  }
  parked_.push_back(record);
}

bool VehicleFleet::add(Vehicle& vehicle) {
  for (Vehicle* existing : vehicles_) {
    if (existing == &vehicle) return true;
    if (vehicle.id() != 0 && existing->id() == vehicle.id()) return false;
  }
  if (!vehicle.asleep() && live_.size() >= MaxLiveSlots) return false;
  vehicles_.push_back(&vehicle);
  if (vehicle.asleep()) {
    if (vehicle.parkedRecord().valid) updateRecord(vehicle);
  } else {
    live_.push_back(&vehicle);
  }
  return true;
}

bool VehicleFleet::remove(uint64_t id) {
  for (auto it = vehicles_.begin(); it != vehicles_.end(); ++it) {
    if ((*it)->id() != id) continue;
    Vehicle* vehicle = *it;
    removeLive(vehicle);
    parked_.erase(std::remove_if(parked_.begin(), parked_.end(),
                                 [id](const VehicleStaticRecord& r) { return r.id == id; }),
                  parked_.end());
    vehicles_.erase(it);
    return true;
  }
  return false;
}

size_t VehicleFleet::sync() {
  for (Vehicle* vehicle : vehicles_) {
    if (vehicle->asleep()) {
      removeLive(vehicle);
      if (vehicle->parkedRecord().valid) updateRecord(*vehicle);
    } else if (!hasLive(vehicle) && live_.size() < MaxLiveSlots) {
      live_.push_back(vehicle);
    }
  }
  parked_.erase(std::remove_if(parked_.begin(), parked_.end(),
                               [this](const VehicleStaticRecord& r) {
                                 for (Vehicle* vehicle : vehicles_) {
                                   if (vehicle->id() == r.id && vehicle->asleep() && vehicle->parkedRecord().valid)
                                     return false;
                                 }
                                 return true;
                               }),
                parked_.end());
  return live_.size();
}

Vehicle* VehicleFleet::find(uint64_t id) const {
  for (Vehicle* vehicle : vehicles_) if (vehicle->id() == id) return vehicle;
  return nullptr;
}

Vehicle* VehicleFleet::enter(uint64_t id) {
  Vehicle* vehicle = find(id);
  if (vehicle == nullptr) return nullptr;
  if (!vehicle->asleep()) {
    if (hasLive(vehicle)) return vehicle;
    if (live_.size() >= MaxLiveSlots) return nullptr;
    live_.push_back(vehicle);
    return vehicle;
  }
  if (live_.size() >= MaxLiveSlots) return nullptr;
  vehicle->enter();
  parked_.erase(std::remove_if(parked_.begin(), parked_.end(),
                               [id](const VehicleStaticRecord& r) { return r.id == id; }),
                parked_.end());
  live_.push_back(vehicle);
  return vehicle;
}

Vehicle* VehicleFleet::bump(uint64_t id, const Vec3& impulsePlanet, const Vec3& pointOffsetPlanet) {
  Vehicle* vehicle = find(id);
  if (vehicle == nullptr) return nullptr;
  if (!hasLive(vehicle) && live_.size() >= MaxLiveSlots) return nullptr;
  vehicle->bump(impulsePlanet, pointOffsetPlanet);
  parked_.erase(std::remove_if(parked_.begin(), parked_.end(),
                               [id](const VehicleStaticRecord& r) { return r.id == id; }),
                parked_.end());
  if (!hasLive(vehicle)) live_.push_back(vehicle);
  return vehicle;
}

double stepKinematicAlongLane(Vehicle& vehicle, const VehicleSurfaceQuery& surface, double& sMeters, double speedMps,
                              double dt, LanePoseFn sampleLane, void* userData) {
  if (sampleLane == nullptr || !std::isfinite(sMeters) || !std::isfinite(speedMps) || !std::isfinite(dt) || !(dt > 0.0))
    return sMeters;
  const double radius = surface.planetRadius();
  if (!(radius > 0.0) || !std::isfinite(radius)) return sMeters;
  const double nextS = sMeters + speedMps * dt;
  const LanePose pose = sampleLane(nextS, userData);
  if (!std::isfinite(pose.pointPlanetM.x) || !std::isfinite(pose.pointPlanetM.y) ||
      !std::isfinite(pose.pointPlanetM.z))
    return sMeters;
  const double r = lengthOf(pose.pointPlanetM);
  if (!(r > 1e-9) || !std::isfinite(r)) return sMeters;
  Vec3 up = pose.upPlanet;
  if (!(lengthOf(up) > 1e-9) || !std::isfinite(lengthOf(up))) up = pose.pointPlanetM / r;
  up = normalized(up);
  Vec3 forward = pose.tangentPlanet;
  forward = forward - up * dot(forward, up);
  if (!(lengthOf(forward) > 1e-9) || !std::isfinite(lengthOf(forward))) {
    const Vec3 hint = std::fabs(up.x) < 0.8 ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 };
    forward = hint - up * dot(hint, up);
  }
  forward = normalized(forward);
  vehicle.wake();
  vehicle.state_.anchor = anchorOfPoint(pose.pointPlanetM, radius);
  vehicle.state_.orientation = orientationFromUpForward(up, forward);
  vehicle.state_.velocityLocal = Vec3{ speedMps, 0.0, 0.0 };
  vehicle.state_.angularVelocityLocal = {};
  vehicle.lastForces_ = VehicleForces{};
  vehicle.accumulator_ = 0.0;
  vehicle.sleepTimer_ = 0.0;
  for (size_t i = 0; i < vehicle.contacts_.size() && i < vehicle.spec_.wheels.size(); i++) {
    vehicle.contacts_[i] = WheelContact{};
    vehicle.contacts_[i].contactNormalPlanet = up;
    vehicle.wheelAngularSpeed_[i] = vehicle.spec_.wheels[i].radius > 1e-9
                                        ? speedMps / vehicle.spec_.wheels[i].radius
                                        : 0.0;
    vehicle.contacts_[i].wheelAngularSpeed = vehicle.wheelAngularSpeed_[i];
    vehicle.relaxedSlipLong_[i] = 0.0;
    vehicle.relaxedSlipLat_[i] = 0.0;
  }
  sMeters = nextS;
  return sMeters;
}

}  // namespace sandbox::vehicle
