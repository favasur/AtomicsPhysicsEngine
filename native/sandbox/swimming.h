// Realistic swimming and breath stamina. Headless SI physics: no renderer, files or world edits.
//
// A lightweight swimmer model for a first-person game: one phase-locked stroke oscillator picks one of four strokes
// (treading, breaststroke, front crawl, underwater dive), sets arm phase offsets, torso roll, a spine wave and an eye
// height target. Limb segments get smooth submergence, buoyancy along the local planet normal, and anisotropic drag:
// broadside hands and feet push a lot of water on the power stroke, while the edge-on recovery slices forward.
// Breath and stamina drain with submersion and effort; when breath runs out the swimmer drowns. All constants are SI
// and independent of planet size, so the same model works on the 5 m test body or the 600 km home planet.
#pragma once

#include "geology.h"

namespace sandbox {

enum class SwimStroke { Treading = 0, Breaststroke = 1, Crawl = 2, Dive = 3 };

const char* swimStrokeName(SwimStroke stroke);

struct SwimParams {
  // Breath and stamina, in seconds and fractions per second.
  double breathHoldSeconds = 40.0;      // calm full breath under water
  double breathRecoverySeconds = 6.0;   // refill at the surface
  double exertionBreathFactor = 0.7;    // extra breath use at full effort
  double staminaDrainSwimPerS = 0.018;  // steady swimming
  double staminaDrainSprintPerS = 0.11; // extra drain while sprinting or diving hard
  double staminaRecoveryPerS = 0.16;    // rest recovery
  double drowningDamagePerS = 0.12;     // health lost per second once breath is gone
  double lowStaminaSpeedFactor = 0.55;  // speed floor when exhausted
  double sprintEffortThreshold = 0.85;  // effort above this counts as sprint
  // Stroke selection and cadence.
  double treadSpeedMax = 0.15;          // speedCmd below this: treading
  double breaststrokeSpeedMax = 0.60;   // speedCmd below this: breaststroke, else front crawl
  double diveHeadDepthM = 0.35;         // head depth above which the stroke is the underwater dive
  double treadFrequencyHz = 0.55;
  double breaststrokeFrequencyHz = 0.65;
  double crawlFrequencyHz = 1.25;
  double diveFrequencyHz = 0.85;
  // Body, limbs and water.
  double waterDensityKgM3 = 1000.0;
  double broadDragCoefficient = 1.25;   // cupped hand / flat foot (1.1 - 1.4)
  double edgeDragCoefficient = 0.20;    // edge-on recovery slice (0.15 - 0.25)
  double handBladeAreaM2 = 0.015;
  double bodyVolumeM3 = 0.070;
  // First-person eye heights above the water surface (m) when floating on the surface.
  double treadEyeHeightM = 0.12;
  double breaststrokeEyeHeightM = 0.08;
  double crawlEyeHeightM = 0.05;
  double diveEyeHeightM = -0.55;
  double swimUpSpeedMps = 1.25;
  double swimDownSpeedMps = 1.35;
  double swimForwardSpeedMps = 1.25;
  double swimSprintSpeedMps = 2.15;
  double crawlRollRad = 0.48;           // about 27 degrees around the spine
};

const SwimParams& defaultSwimParams();

// 1. Submergence, buoyancy and anisotropic drag for a limb capsule.
// signedDepthM is the water surface height minus the limb midpoint height along the local up normal; radiusM is the
// capsule radius. Smooth in [0, 1] so limbs do not pop across the waterline.
double segmentSubmergence(double signedDepthM, double radiusM);
// F_buoy = rho_w * g * V * submergence * upNormal.
D3 limbBuoyancyN(double waterDensityKgM3, double gravityMps2, double volumeM3, double submergence, const D3& upNormal);
// v_n broadside (blade normal), v_t edge-on (tangent plane). Returns the drag force in N.
D3 anisotropicDragForceN(const D3& relativeVelocityMps, const D3& bladeNormal, double waterDensityKgM3,
                         double submergence, double areaM2, double broadDragCoefficient, double edgeDragCoefficient);

// 2. One phase phi in [0, 2 pi) drives all four strokes.
SwimStroke swimStrokeFor(double speedCmd, double headDepthM, const SwimParams& params = defaultSwimParams());
double swimStrokeFrequencyHz(SwimStroke stroke, const SwimParams& params = defaultSwimParams());
double swimArmPhaseOffset(SwimStroke stroke, bool rightArm);
double advanceSwimPhase(double phase, double frequencyHz, double dt);
// Torso roll around the spine: +-crawlRollRad for front crawl, near zero for the other strokes.
double swimTorsoRollRad(SwimStroke stroke, double phase, const SwimParams& params = defaultSwimParams());
// Delayed spine wave from pelvis (segment 0) to chest and head (segment 4): sin(phi - k * index).
double swimSpineWaveRad(double phase, int segmentIndex, double amplitudeRad = 0.05);
// Power stroke pulse in [0, 1]: low in glide and recovery, high on the pull.
double swimStrokeSurge(SwimStroke stroke, double phase);
// Eye height target and bob (m relative to the water surface) for the current stroke and phase.
double swimEyeTargetM(SwimStroke stroke, const SwimParams& params = defaultSwimParams());
double swimStrokeBobM(SwimStroke stroke, double phase);

// 3. Breath stamina while swimming or diving.
struct SwimBreathState {
  double breath = 1.0;   // lung air, 1: full, 0: empty
  double stamina = 1.0;  // exertion, 1: rested, 0: exhausted
};

struct SwimBreathResult {
  bool outOfBreath = false;
  double drowningDamage = 0.0;  // health to subtract this step
  double speedFactor = 1.0;     // multiplier for swimming speed from stamina
};

// headSubmergenceM: how far the eyes are below the water surface (<= 0.02: breathing air). effort: 0 idle, about 0.5
// steady swim, 1.3 sprint or hard dive.
SwimBreathResult stepSwimBreath(SwimBreathState& state, const SwimParams& params, double dt, double headSubmergenceM,
                                double effort);

}  // namespace sandbox
