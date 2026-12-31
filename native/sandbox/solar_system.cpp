#include "solar_system.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace sandbox::solar {
namespace {

inline double wrapTwoPi(double x) {
  const double t = std::fmod(x, 2.0 * PI);
  return t < 0.0 ? t + 2.0 * PI : t;
}

inline Vec3d rotateOrbit(Vec3d v, double omega, double inclination, double node) {
  // Rotate the orbital plane vector around Z by omega, then X by inclination, then Z by ascending node.
  const double cw = std::cos(omega), sw = std::sin(omega);
  const double x1 = v.x * cw - v.y * sw, y1 = v.x * sw + v.y * cw, z1 = v.z;
  const double ci = std::cos(inclination), si = std::sin(inclination);
  const double x2 = x1, y2 = y1 * ci - z1 * si, z2 = y1 * si + z1 * ci;
  const double cO = std::cos(node), sO = std::sin(node);
  return { x2 * cO - y2 * sO, x2 * sO + y2 * cO, z2 };
}

const std::array<Elements, BODY_COUNT>& table() {
  static const std::array<Elements, BODY_COUNT> t = { {
      // name, parent, a (m), e, i, Omega, omega, M0, radius, mu, tilt, spin
      { "Sun", Body::Sun, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 696340000.0, 1.3271244e20, 7.25 * DEG, 2192832.0 },
      { "Mercury", Body::Sun, 0.387098 * AU, 0.205630, 7.005 * DEG, 48.331 * DEG, 29.124 * DEG,
        174.796 * DEG, 2439700.0, 2.2032e13, 0.034 * DEG, 5067000.0 },
      { "Venus", Body::Sun, 0.723332 * AU, 0.006772, 3.395 * DEG, 76.680 * DEG, 54.884 * DEG,
        50.115 * DEG, 6051800.0, 3.24859e14, 177.36 * DEG, -20996797.8 },
      { "Earth", Body::Sun, 1.000000 * AU, 0.016709, 0.0, 0.0, 102.937 * DEG,
        357.529 * DEG, 6378137.0, 3.986004418e14, 23.4392811 * DEG, 86164.0905 },
      { "Moon", Body::Earth, 384400000.0, 0.054900, 5.145 * DEG, 125.08 * DEG, 318.15 * DEG,
        135.27 * DEG, 1737400.0, 4.9048695e12, 6.68 * DEG, 2360591.5 },
      { "Mars", Body::Sun, 1.523679 * AU, 0.093400, 1.850 * DEG, 49.558 * DEG, 286.502 * DEG,
        19.373 * DEG, 3396200.0, 4.282837e13, 25.19 * DEG, 88642.6848 },
      { "Jupiter", Body::Sun, 5.2044 * AU, 0.0489, 1.303 * DEG, 100.464 * DEG, 273.867 * DEG,
        20.020 * DEG, 71492000.0, 1.26686534e17, 3.13 * DEG, 35729.4 },
      { "Saturn", Body::Sun, 9.5826 * AU, 0.0565, 2.485 * DEG, 113.665 * DEG, 339.392 * DEG,
        317.020 * DEG, 60268000.0, 3.7931187e16, 26.73 * DEG, 38362.4 },
      { "Uranus", Body::Sun, 19.1913 * AU, 0.0472, 0.773 * DEG, 74.006 * DEG, 96.998 * DEG,
        142.238 * DEG, 25559000.0, 5.793939e15, 97.77 * DEG, -62064.0 },
      { "Neptune", Body::Sun, 30.07 * AU, 0.0086, 1.770 * DEG, 131.784 * DEG, 276.336 * DEG,
        256.228 * DEG, 24764000.0, 6.836529e15, 28.32 * DEG, 57996.0 },
  } };
  return t;
}

}  // namespace

const Elements& elements(Body body) {
  const int i = static_cast<int>(body);
  if (i < 0 || i >= BODY_COUNT) return table()[0];
  return table()[static_cast<std::size_t>(i)];
}

int bodyIndex(const char* name) {
  if (!name) return -1;
  for (int i = 0; i < BODY_COUNT; ++i)
    if (std::string(table()[static_cast<std::size_t>(i)].name) == name) return i;
  return -1;
}

const char* bodyName(Body body) { return elements(body).name; }

double solveKepler(double meanAnomalyRad, double eccentricity, int iterations) {
  const double e = std::clamp(eccentricity, 0.0, 0.95);
  const double m = wrapTwoPi(meanAnomalyRad);
  double E = e < 0.8 ? m : PI;
  const int n = std::max(1, iterations);
  for (int i = 0; i < n; ++i) {
    const double f = E - e * std::sin(E) - m;
    const double fp = 1.0 - e * std::cos(E);
    if (std::fabs(fp) < 1e-14) break;
    E -= f / fp;
  }
  return E;
}

OrbitEvaluation evaluateOrbit(Body body, double secondsSinceJ2000) {
  OrbitEvaluation out;
  const Elements& el = elements(body);
  const int pi = static_cast<int>(el.parent);
  if (static_cast<int>(body) == static_cast<int>(Body::Sun) || el.semiMajorAxisM <= 0.0) return out;
  const double a = el.semiMajorAxisM;
  const double e = std::clamp(el.eccentricity, 0.0, 0.95);
  const double muParent = elements(el.parent).muM3S2 + el.muM3S2;  // G * (M_parent + M_body)
  const double n = std::sqrt(muParent / (a * a * a));  // mean motion, rad/s
  out.meanAnomalyRad = wrapTwoPi(el.meanAnomalyJ2000Rad + n * secondsSinceJ2000);
  out.eccentricAnomalyRad = solveKepler(out.meanAnomalyRad, e, 6);
  const double E = out.eccentricAnomalyRad;
  const double cosE = std::cos(E), sinE = std::sin(E);
  const double sqrt1me2 = std::sqrt(std::max(0.0, 1.0 - e * e));
  out.radiusM = a * (1.0 - e * cosE);
  out.trueAnomalyRad = std::atan2(sqrt1me2 * sinE, cosE - e);

  const Vec3d orb{ a * (cosE - e), a * sqrt1me2 * sinE, 0.0 };
  out.relativeM = rotateOrbit(orb, el.argumentOfPeriapsisRad, el.inclinationRad, el.longitudeAscendingNodeRad);

  const double Edot = n / (1.0 - e * cosE);
  const Vec3d velOrb{ -a * sinE * Edot, a * sqrt1me2 * cosE * Edot, 0.0 };
  out.velocityMps = rotateOrbit(velOrb, el.argumentOfPeriapsisRad, el.inclinationRad, el.longitudeAscendingNodeRad);
  (void)pi;
  return out;
}

void SolarSystem::setPlanetScale(double scale) {
  if (!std::isfinite(scale) || scale <= 0.0) scale = 1.0;
  scale_ = scale;
}

BodyState SolarSystem::state(Body body, double secondsSinceJ2000) const {
  BodyState out;
  out.body = body;
  const Elements& el = elements(body);
  out.semiMajorAxisM = el.semiMajorAxisM * scale_;
  out.radiusM = el.radiusM * scale_;
  out.muM3S2 = el.muM3S2;
  out.spinAxis = unit({ 0.0, std::sin(el.axialTiltRad), std::cos(el.axialTiltRad) });
  const double spinPeriod = std::fabs(el.siderealSpinPeriodS) > 1e-9 ? el.siderealSpinPeriodS : 1.0;
  out.spinAngleRad = wrapTwoPi(2.0 * PI * secondsSinceJ2000 / spinPeriod);

  if (body == Body::Sun) {
    out.valid = true;
    return out;
  }
  const OrbitEvaluation orb = evaluateOrbit(body, secondsSinceJ2000);
  out.parentRelativeM = orb.relativeM * scale_;
  out.orbitalRadiusM = orb.radiusM * scale_;
  out.meanAnomalyRad = orb.meanAnomalyRad;
  out.eccentricAnomalyRad = orb.eccentricAnomalyRad;
  out.trueAnomalyRad = orb.trueAnomalyRad;
  out.velocityMps = orb.velocityMps * scale_;

  if (el.parent == Body::Sun) {
    out.heliocentricM = out.parentRelativeM;
    out.velocityMps = orb.velocityMps * scale_;
  } else {
    const BodyState parent = state(el.parent, secondsSinceJ2000);
    out.heliocentricM = parent.heliocentricM + out.parentRelativeM;
    out.velocityMps = parent.velocityMps + orb.velocityMps * scale_;
  }
  const double parentMu = elements(el.parent).muM3S2;
  if (parentMu > 0.0) {
    const double massRatio = el.muM3S2 / (3.0 * parentMu);
    out.hillRadiusM = el.semiMajorAxisM * (1.0 - el.eccentricity) * std::cbrt(massRatio) * scale_;
  }
  out.valid = true;
  return out;
}

std::array<BodyState, BODY_COUNT> SolarSystem::states(double secondsSinceJ2000) const {
  std::array<BodyState, BODY_COUNT> out;
  for (int i = 0; i < BODY_COUNT; ++i) out[static_cast<std::size_t>(i)] = state(static_cast<Body>(i), secondsSinceJ2000);
  return out;
}

Body SolarSystem::dominantBody(Vec3d heliocentricPositionM, double secondsSinceJ2000) const {
  // The Moon's Hill sphere is inside Earth's, so check it first, then Earth, then the other planets.
  const Body order[] = { Body::Moon, Body::Earth, Body::Mercury, Body::Venus, Body::Mars,
                         Body::Jupiter, Body::Saturn, Body::Uranus, Body::Neptune };
  for (Body b : order) {
    const BodyState s = state(b, secondsSinceJ2000);
    if (!s.valid || s.hillRadiusM <= 0.0) continue;
    if (length(heliocentricPositionM - s.heliocentricM) <= s.hillRadiusM) return b;
  }
  return Body::Sun;
}

Vec3d SolarSystem::gravity(Vec3d heliocentricPositionM, double secondsSinceJ2000, Body* around) const {
  const Body b = dominantBody(heliocentricPositionM, secondsSinceJ2000);
  if (around) *around = b;
  const BodyState s = state(b, secondsSinceJ2000);
  const Vec3d r = s.heliocentricM - heliocentricPositionM;
  const double d2 = dot(r, r);
  if (d2 <= 0.0) return {};
  const double inv = 1.0 / (d2 * std::sqrt(d2));
  return r * (s.muM3S2 * inv);
}

double SolarSystem::angularRadiusRad(const BodyState& body, Vec3d observerHeliocentricM) {
  const double dist = length(body.heliocentricM - observerHeliocentricM);
  if (!(dist > body.radiusM) || body.radiusM <= 0.0) return 0.0;
  return std::asin(std::clamp(body.radiusM / dist, 0.0, 1.0));
}

double SolarSystem::angularDiameterPx(const BodyState& body, Vec3d observerHeliocentricM, double fy, double resY) {
  if (!(fy > 0.0) || !(resY > 0.0)) return 0.0;
  const double angular = 2.0 * angularRadiusRad(body, observerHeliocentricM);
  // One pixel is about 2 / (fy * resY) radians near the view centre.
  return angular * fy * resY * 0.5;
}

double SolarSystem::irradianceRelative(const Elements& el, double heliocentricRadiusM) {
  (void)el;
  return inverseSquareSolarFlux(heliocentricRadiusM);
}

}  // namespace sandbox::solar
