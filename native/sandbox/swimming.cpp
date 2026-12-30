#include "swimming.h"

#include <algorithm>
#include <cmath>

namespace sandbox {
namespace {

constexpr double Pi = 3.14159265358979323846;

double clampFinite(double v, double lo, double hi, double fallback) {
  if (!std::isfinite(v)) return fallback;
  return std::clamp(v, lo, hi);
}

double softClamp(double v, double lo, double hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

}  // namespace

const char* swimStrokeName(SwimStroke stroke) {
  switch (stroke) {
    case SwimStroke::Treading: return "treading";
    case SwimStroke::Breaststroke: return "breaststroke";
    case SwimStroke::Crawl: return "front crawl";
    case SwimStroke::Dive: return "underwater dive";
  }
  return "treading";
}

const SwimParams& defaultSwimParams() {
  static const SwimParams p;
  return p;
}

double segmentSubmergence(double signedDepthM, double radiusM) {
  const double r = std::max(std::fabs(radiusM), 1e-4);
  const double d = std::isfinite(signedDepthM) ? signedDepthM : -r;
  return std::clamp((d + r) / (2.0 * r), 0.0, 1.0);
}

D3 limbBuoyancyN(double waterDensityKgM3, double gravityMps2, double volumeM3, double submergence,
                 const D3& upNormal) {
  const double k = std::max(waterDensityKgM3, 0.0) * std::max(gravityMps2, 0.0) * std::max(volumeM3, 0.0) *
                   std::clamp(submergence, 0.0, 1.0);
  if (!(k > 0.0) || !std::isfinite(k)) return D3{};
  const double l = std::sqrt(dot3(upNormal, upNormal));
  if (!(l > 1e-12)) return D3{};
  return D3{ upNormal.x / l * k, upNormal.y / l * k, upNormal.z / l * k };
}

D3 anisotropicDragForceN(const D3& relativeVelocityMps, const D3& bladeNormal, double waterDensityKgM3,
                         double submergence, double areaM2, double broadDragCoefficient, double edgeDragCoefficient) {
  const double rho = std::max(waterDensityKgM3, 0.0), area = std::max(areaM2, 0.0);
  const double sub = std::clamp(submergence, 0.0, 1.0);
  const double cB = std::max(broadDragCoefficient, 0.0), cE = std::max(edgeDragCoefficient, 0.0);
  if (!(rho > 0.0) || !(area > 0.0) || !(sub > 0.0)) return D3{};
  double nx = bladeNormal.x, ny = bladeNormal.y, nz = bladeNormal.z;
  const double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
  if (!(nl > 1e-12)) return D3{};
  nx /= nl;
  ny /= nl;
  nz /= nl;
  const double vn = relativeVelocityMps.x * nx + relativeVelocityMps.y * ny + relativeVelocityMps.z * nz;
  const D3 vBroad{ nx * vn, ny * vn, nz * vn };
  const D3 vEdge{ relativeVelocityMps.x - vBroad.x, relativeVelocityMps.y - vBroad.y, relativeVelocityMps.z - vBroad.z };
  const double speedBroad = std::sqrt(dot3(vBroad, vBroad));
  const double speedEdge = std::sqrt(dot3(vEdge, vEdge));
  const double k = 0.5 * rho * sub * area;
  const double fB = k * cB * speedBroad, fE = k * cE * speedEdge;
  return D3{ -(fB * vBroad.x + fE * vEdge.x), -(fB * vBroad.y + fE * vEdge.y), -(fB * vBroad.z + fE * vEdge.z) };
}

SwimStroke swimStrokeFor(double speedCmd, double headDepthM, const SwimParams& params) {
  const double v = clampFinite(speedCmd, 0.0, 1.0, 0.0);
  const double depth = std::isfinite(headDepthM) ? headDepthM : 0.0;
  if (depth > params.diveHeadDepthM) return SwimStroke::Dive;
  if (v < params.treadSpeedMax) return SwimStroke::Treading;
  if (v < params.breaststrokeSpeedMax) return SwimStroke::Breaststroke;
  return SwimStroke::Crawl;
}

double swimStrokeFrequencyHz(SwimStroke stroke, const SwimParams& params) {
  switch (stroke) {
    case SwimStroke::Treading: return std::max(params.treadFrequencyHz, 0.01);
    case SwimStroke::Breaststroke: return std::max(params.breaststrokeFrequencyHz, 0.01);
    case SwimStroke::Crawl: return std::max(params.crawlFrequencyHz, 0.01);
    case SwimStroke::Dive: return std::max(params.diveFrequencyHz, 0.01);
  }
  return std::max(params.treadFrequencyHz, 0.01);
}

double swimArmPhaseOffset(SwimStroke stroke, bool rightArm) {
  switch (stroke) {
    case SwimStroke::Treading: return rightArm ? Pi : 0.0;  // horizontal figure-8 scull, opposite phase
    case SwimStroke::Breaststroke: return 0.0;               // symmetric pull and glide
    case SwimStroke::Crawl: return rightArm ? Pi : 0.0;      // alternating catch and recovery
    case SwimStroke::Dive: return 0.0;                       // swept pull or tucked glide together
  }
  return 0.0;
}

double advanceSwimPhase(double phase, double frequencyHz, double dt) {
  if (!(dt > 0.0) || !std::isfinite(dt)) {
    if (!std::isfinite(phase)) return 0.0;
    return std::fmod(std::fmod(phase, 2.0 * Pi) + 2.0 * Pi, 2.0 * Pi);
  }
  const double f = std::isfinite(frequencyHz) ? std::max(frequencyHz, 0.0) : 0.0;
  double p = (std::isfinite(phase) ? phase : 0.0) + 2.0 * Pi * f * dt;
  p = std::fmod(p, 2.0 * Pi);
  return p < 0.0 ? p + 2.0 * Pi : p;
}

double swimTorsoRollRad(SwimStroke stroke, double phase, const SwimParams& params) {
  const double p = std::isfinite(phase) ? phase : 0.0;
  switch (stroke) {
    case SwimStroke::Treading: return 0.04 * std::sin(p);   // near upright
    case SwimStroke::Breaststroke: return 0.02 * std::sin(p);
    case SwimStroke::Crawl: return params.crawlRollRad * std::sin(p);  // +-25 to +-35 deg with the pull
    case SwimStroke::Dive: return 0.0;                      // pitch follows aim, no roll
  }
  return 0.0;
}

double swimSpineWaveRad(double phase, int segmentIndex, double amplitudeRad) {
  const double p = std::isfinite(phase) ? phase : 0.0;
  const double k = std::clamp(double(segmentIndex), 0.0, 8.0);
  return amplitudeRad * std::sin(p - 0.55 * k);
}

double swimStrokeSurge(SwimStroke stroke, double phase) {
  const double p = std::isfinite(phase) ? phase : 0.0;
  switch (stroke) {
    case SwimStroke::Treading: return 0.25 + 0.15 * std::sin(2.0 * p);
    case SwimStroke::Breaststroke: return 0.15 + 0.85 * std::max(0.0, std::sin(p));  // pull and glide
    case SwimStroke::Crawl: return 0.20 + 0.80 * std::max(0.0, std::sin(2.0 * p));   // two pulls per cycle
    case SwimStroke::Dive: return 0.25 + 0.65 * std::max(0.0, std::sin(p));          // swept pull
  }
  return 0.25;
}

double swimEyeTargetM(SwimStroke stroke, const SwimParams& params) {
  switch (stroke) {
    case SwimStroke::Treading: return params.treadEyeHeightM;
    case SwimStroke::Breaststroke: return params.breaststrokeEyeHeightM;
    case SwimStroke::Crawl: return params.crawlEyeHeightM;
    case SwimStroke::Dive: return params.diveEyeHeightM;
  }
  return params.treadEyeHeightM;
}

double swimStrokeBobM(SwimStroke stroke, double phase) {
  const double p = std::isfinite(phase) ? phase : 0.0;
  switch (stroke) {
    case SwimStroke::Treading: return 0.018 * std::sin(p);
    case SwimStroke::Breaststroke: return 0.025 * std::sin(p);
    case SwimStroke::Crawl: return 0.035 * std::sin(2.0 * p + 0.6);
    case SwimStroke::Dive: return 0.010 * std::sin(p);
  }
  return 0.0;
}

SwimBreathResult stepSwimBreath(SwimBreathState& state, const SwimParams& params, double dt, double headSubmergenceM,
                                double effort) {
  SwimBreathResult out;
  if (!(dt > 0.0) || !std::isfinite(dt)) {
    out.speedFactor = params.lowStaminaSpeedFactor + (1.0 - params.lowStaminaSpeedFactor) *
                                                         std::clamp(state.stamina, 0.0, 1.0);
    return out;
  }
  const double e = std::clamp(std::isfinite(effort) ? effort : 0.0, 0.0, 2.0);
  const double under = std::isfinite(headSubmergenceM) ? headSubmergenceM : 0.0;
  if (under > 0.02) {
    const double rate = 1.0 / std::max(params.breathHoldSeconds, 1.0) * (1.0 + params.exertionBreathFactor * e);
    state.breath = std::max(0.0, state.breath - rate * dt);
  } else {
    state.breath = std::min(1.0, state.breath + dt / std::max(params.breathRecoverySeconds, 0.1));
  }
  if (e > 0.02) {
    double drain = params.staminaDrainSwimPerS * e;
    if (e > params.sprintEffortThreshold) drain += params.staminaDrainSprintPerS;
    state.stamina = std::max(0.0, state.stamina - drain * dt);
  } else {
    state.stamina = std::min(1.0, state.stamina + params.staminaRecoveryPerS * dt);
  }
  state.breath = softClamp(state.breath, 0.0, 1.0);
  state.stamina = softClamp(state.stamina, 0.0, 1.0);
  if (state.breath <= 0.0 && under > 0.02) {
    out.outOfBreath = true;
    out.drowningDamage = std::max(params.drowningDamagePerS, 0.0) * dt;
  }
  out.speedFactor = params.lowStaminaSpeedFactor + (1.0 - params.lowStaminaSpeedFactor) * state.stamina;
  return out;
}

}  // namespace sandbox
