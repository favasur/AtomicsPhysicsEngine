// CTest target for the double-precision Solar System model.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "solar_system.h"

namespace {

int failures = 0;
int checks = 0;

void check(bool ok, const char* what) {
  ++checks;
  if (!ok) {
    ++failures;
    std::printf("FAIL: %s\n", what);
  }
}

bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

}  // namespace

int main() {
  using namespace sandbox::solar;
  check(AU == 149597870700.0, "IAU 2012 AU is exact");
  check(JD_J2000 == 2451545.0, "J2000 epoch is JD 2451545.0");
  check(near(secondsSinceJ2000(julianDate(1234.5)), 1234.5, 1e-5), "Julian date round trip");
  check(near(julianDate(0.0), 2451545.0, 0.0), "t=0 is J2000");
  check(near(secondsSinceJ2000FromUnix(J2000_UNIX_S), 0.0, 0.0), "Unix J2000 conversion");

  const Elements& sun = elements(Body::Sun);
  check(sun.muM3S2 == 1.3271244e20 && near(sun.radiusM, 696340000.0, 0.0), "Sun constants");
  const Elements& earth = elements(Body::Earth);
  check(earth.semiMajorAxisM == AU && earth.eccentricity == 0.016709, "Earth elements");
  check(earth.muM3S2 == 3.986004418e14 && near(earth.radiusM, 6378137.0, 0.0), "Earth radius and mu");
  check(near(earth.axialTiltRad, 23.4392811 * DEG, 1e-15), "Earth axial tilt");
  check(near(earth.siderealSpinPeriodS, 86164.0905, 0.0), "Earth sidereal day");
  check(bodyIndex("Neptune") == static_cast<int>(Body::Neptune), "body lookup by name");
  check(bodyIndex("Pluto") == -1, "unknown body name");
  check(BODY_COUNT == 10, "ten bodies in the table");
  for (int i = 0; i < BODY_COUNT; ++i) {
    const Elements& el = elements(static_cast<Body>(i));
    check(el.name && el.name[0] && el.muM3S2 > 0.0 && el.radiusM > 0.0 && std::isfinite(el.eccentricity),
          "every body has finite physical constants");
  }

  // Kepler solver residual over a sweep of anomalies and eccentricities.
  double worstResidual = 0.0;
  for (double e : { 0.0, 0.016709, 0.0549, 0.0934, 0.20563 }) {
    for (int k = -12; k <= 12; ++k) {
      const double m = k * 0.5235987755982988;
      const double E = solveKepler(m, e, 6);
      const double mm = std::fmod(std::fmod(m, 2.0 * PI) + 2.0 * PI, 2.0 * PI);
      double EE = std::fmod(std::fmod(E, 2.0 * PI) + 2.0 * PI, 2.0 * PI);
      double r = std::fabs(EE - e * std::sin(EE) - mm);
      if (r > PI) r = std::fabs(r - 2.0 * PI);
      worstResidual = std::max(worstResidual, r);
    }
  }
  check(worstResidual < 1e-12, "Kepler equation converges to double precision");

  SolarSystem sys;
  check(sys.planetScale() == 1.0, "true 1:1 scale is the default");
  const auto states = sys.states(0.0);
  for (const BodyState& s : states)
    check(s.valid && std::isfinite(s.heliocentricM.x) && std::isfinite(s.heliocentricM.y) &&
              std::isfinite(s.heliocentricM.z) && std::isfinite(s.velocityMps.x),
          "all J2000 states are finite and valid");

  const BodyState& e0 = states[static_cast<int>(Body::Earth)];
  const double earthAU = length(e0.heliocentricM) / AU;
  check(earthAU > 0.98 && earthAU < 1.02, "Earth is near 1 AU at J2000");
  check(earthAU < 1.0, "Earth is near perihelion at J2000");
  const BodyState& n0 = states[static_cast<int>(Body::Neptune)];
  const double neptuneAU = length(n0.heliocentricM) / AU;
  check(neptuneAU > 29.8 && neptuneAU < 30.4, "Neptune is near 30 AU at J2000");
  const BodyState& merc = states[static_cast<int>(Body::Mercury)];
  check(length(merc.heliocentricM) / AU > 0.30 && length(merc.heliocentricM) / AU < 0.48,
        "Mercury stays on its eccentric orbit");

  const BodyState& moon = states[static_cast<int>(Body::Moon)];
  const double moonDist = length(moon.parentRelativeM);
  check(elements(Body::Moon).semiMajorAxisM == 384400000.0, "Moon semi-major axis is 384,400 km");
  check(moonDist > 366000000.0 && moonDist < 405000000.0, "Moon distance stays near 384,400 km");
  check(near(length(moon.heliocentricM - e0.heliocentricM), moonDist, 0.01), "Moon is anchored to Earth");
  const double hillEarth = e0.hillRadiusM;
  check(hillEarth > 1.3e9 && hillEarth < 1.6e9, "Earth Hill sphere is about 1.5 million km");
  const double hillMoon = moon.hillRadiusM;
  check(hillMoon > 5.0e7 && hillMoon < 8.0e7, "Moon Hill sphere is about 60,000 km");

  // Orbital periods from mean motion: Earth about a year, Neptune about 165 years, Moon about 27.3 days.
  auto period = [](Body b) {
    const Elements& el = elements(b);
    return 2.0 * PI * std::sqrt(el.semiMajorAxisM * el.semiMajorAxisM * el.semiMajorAxisM /
                                (elements(el.parent).muM3S2 + el.muM3S2)) / DAY;
  };
  check(period(Body::Earth) > 365.0 && period(Body::Earth) < 366.0, "Earth period is one year");
  check(period(Body::Neptune) > 164.0 * 365.0 && period(Body::Neptune) < 166.0 * 365.0, "Neptune period");
  check(period(Body::Moon) > 27.0 && period(Body::Moon) < 27.6, "Moon sidereal period");

  // Propagation is analytic and periodic: after one period a body returns, and a day changes smoothly.
  const double earthPeriodS = period(Body::Earth) * DAY;
  const BodyState eLater = sys.state(Body::Earth, earthPeriodS);
  const double driftM = length(eLater.heliocentricM - e0.heliocentricM);
  check(driftM < 2.0e5, "Earth returns to the same place after one period");
  const BodyState eDay = sys.state(Body::Earth, DAY);
  check(length(eDay.heliocentricM - e0.heliocentricM) > 1.0e9, "Earth moves about 2.5 million km per day");

  // Double camera subtraction keeps metre precision at 30 AU before converting to float.
  const Vec3d camA = n0.heliocentricM + Vec3d{ 1000.0, 0.0, 0.0 };
  const Vec3d camB = camA + Vec3d{ 1.0, 0.0, 0.0 };
  const Vec3d relA = n0.heliocentricM - camA, relB = n0.heliocentricM - camB;
  const float fxA = static_cast<float>(relA.x), fxB = static_cast<float>(relB.x);
  const float fdx = static_cast<float>(relA.x - relB.x);
  check(near(fdx, 1.0, 1e-5), "1 m camera shift stays exact in double difference");
  check(near(fxA - fxB, 1.0, 1e-3), "relative float coordinates keep metre resolution beside Neptune");
  const float rawA = static_cast<float>(n0.heliocentricM.x);
  check(std::fabs(static_cast<double>(rawA) - n0.heliocentricM.x) > 1000.0,
        "raw heliocentric float loses kilometre precision at 30 AU");

  // Patched conic gravity: Earth's surface gives 9.8 m/s^2 toward Earth, Moon's gives 1.62 toward Moon.
  const BodyState earthNow = sys.state(Body::Earth, 0.0);
  const Vec3d surface = earthNow.heliocentricM + Vec3d{ earthNow.radiusM, 0.0, 0.0 };
  Body around = Body::Sun;
  const Vec3d gEarth = sys.gravity(surface, 0.0, &around);
  check(around == Body::Earth, "surface of Earth is inside Earth Hill sphere");
  check(near(length(gEarth), 9.82, 0.05), "Earth surface gravity is 9.8 m/s^2");
  check(gEarth.x < 0.0, "Earth gravity pulls toward Earth centre");
  const Vec3d moonSurface = moon.heliocentricM + Vec3d{ moon.radiusM, 0.0, 0.0 };
  const Vec3d gMoon = sys.gravity(moonSurface, 0.0, &around);
  check(around == Body::Moon, "lunar surface is inside Moon Hill sphere");
  check(near(length(gMoon), 1.62, 0.05), "Moon surface gravity is 1.62 m/s^2");
  const Vec3d deepSpace = { 10.0 * AU, 0.0, 0.0 };
  const Vec3d gSun = sys.gravity(deepSpace, 0.0, &around);
  check(around == Body::Sun && length(gSun) > 0.0, "deep space uses solar gravity");

  // Angular size and inverse-square irradiance.
  const double earthRadiusRad = SolarSystem::angularRadiusRad(earthNow, earthNow.heliocentricM + Vec3d{ 384400000.0, 0.0, 0.0 });
  check(near(earthRadiusRad, 6378137.0 / 384400000.0, 1e-5), "Earth angular radius seen from the Moon");
  const double earthPx = SolarSystem::angularDiameterPx(earthNow, earthNow.heliocentricM + Vec3d{ 384400000.0, 0.0, 0.0 }, 1.0, 1080.0);
  check(earthPx > 16.0 && earthPx < 20.0, "Earth angular diameter in pixels from the Moon");
  check(near(inverseSquareSolarFlux(AU), 1.0, 1e-15), "1 AU flux is 1");
  check(near(inverseSquareSolarFlux(30.07 * AU), 1.0 / (30.07 * 30.07), 1e-15), "Neptune flux uses inverse square");
  check(SolarSystem::irradianceRelative(elements(Body::Earth), AU) == 1.0, "irradiance helper");

  // Scale multiplier: shrinks distances and radii together, preserving angles.
  SolarSystem scaled;
  scaled.setPlanetScale(0.001);
  const BodyState sEarth = scaled.state(Body::Earth, 0.0);
  check(near(length(sEarth.heliocentricM), length(e0.heliocentricM) * 0.001, 1.0), "planetScale scales distances");
  check(near(sEarth.radiusM, e0.radiusM * 0.001, 1e-9), "planetScale scales radii");
  check(near(SolarSystem::angularRadiusRad(sEarth, { 0.0, 0.0, 0.0 }),
             SolarSystem::angularRadiusRad(e0, { 0.0, 0.0, 0.0 }), 1e-12),
        "planetScale preserves angular size");
  scaled.setPlanetScale(-1.0);
  check(scaled.planetScale() == 1.0, "invalid scale falls back to 1");

  // Spin axis and rotation.
  const BodyState uranus = sys.state(Body::Uranus, 0.0);
  check(uranus.spinAxis.y > 0.99, "Uranus spins nearly sideways");
  const BodyState venus = sys.state(Body::Venus, 0.0);
  check(venus.spinAxis.z < 0.0, "Venus has retrograde tilt");
  const BodyState earthHalfDay = sys.state(Body::Earth, 43082.04525);
  check(near(std::fmod(earthHalfDay.spinAngleRad, 2.0 * PI), PI, 1e-6), "Earth turns 180 degrees in half a sidereal day");

  std::printf("solar_system tests: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
