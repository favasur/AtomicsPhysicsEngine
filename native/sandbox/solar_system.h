// Real Solar System model around the home planet. All state and orbital elements are double precision in SI units.
// Positions are propagated analytically with Kepler's equation from J2000.0 (JD 2451545.0), never integrated
// frame by frame. The renderer subtracts a double camera position before casting chart-relative coordinates to float.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace sandbox::solar {

// Exact IAU 2012 astronomical unit, metres.
inline constexpr double AU = 149597870700.0;
inline constexpr double DAY = 86400.0;
inline constexpr double PI = 3.14159265358979323846;
inline constexpr double DEG = PI / 180.0;
inline constexpr double JD_J2000 = 2451545.0;
// 2000-01-01 12:00:00 UTC in Unix seconds (the TT/UTC offset is below one minute and not relevant to this model).
inline constexpr double J2000_UNIX_S = 946728000.0;

constexpr double julianDate(double secondsSinceJ2000) { return JD_J2000 + secondsSinceJ2000 / DAY; }
constexpr double secondsSinceJ2000(double julianDate) { return (julianDate - JD_J2000) * DAY; }
constexpr double secondsSinceJ2000FromUnix(double unixSeconds) { return unixSeconds - J2000_UNIX_S; }

struct Vec3d {
  double x = 0, y = 0, z = 0;
};

inline Vec3d operator+(Vec3d a, Vec3d b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec3d operator-(Vec3d a, Vec3d b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec3d operator*(Vec3d a, double s) { return { a.x * s, a.y * s, a.z * s }; }
inline Vec3d operator/(Vec3d a, double s) { return { a.x / s, a.y / s, a.z / s }; }

inline double dot(Vec3d a, Vec3d b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double length(Vec3d a) { return std::sqrt(dot(a, a)); }
inline Vec3d cross(Vec3d a, Vec3d b) {
  return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline Vec3d unit(Vec3d a) {
  const double l = length(a);
  return l > 0.0 ? a / l : Vec3d{};
}

enum class Body : int { Sun = 0, Mercury, Venus, Earth, Moon, Mars, Jupiter, Saturn, Uranus, Neptune, Count };
inline constexpr int BODY_COUNT = static_cast<int>(Body::Count);

struct Elements {
  const char* name = "";
  Body parent = Body::Sun;
  double semiMajorAxisM = 0;       // metres; zero for the Sun
  double eccentricity = 0;
  double inclinationRad = 0;
  double longitudeAscendingNodeRad = 0;  // Omega
  double argumentOfPeriapsisRad = 0;     // omega
  double meanAnomalyJ2000Rad = 0;        // M0
  double radiusM = 0;                    // equatorial radius
  double muM3S2 = 0;                     // G * M
  double axialTiltRad = 0;               // obliquity
  double siderealSpinPeriodS = 0;        // negative for retrograde spin
};

struct BodyState {
  Body body = Body::Sun;
  bool valid = false;
  Vec3d heliocentricM;       // double metres in the J2000 ecliptic frame
  Vec3d parentRelativeM;      // double metres from its parent
  Vec3d velocityMps;          // double metres per second in the J2000 ecliptic frame
  Vec3d spinAxis;             // unit north pole in the J2000 ecliptic frame
  double semiMajorAxisM = 0;
  double orbitalRadiusM = 0;
  double radiusM = 0;
  double muM3S2 = 0;
  double hillRadiusM = 0;     // patched-conic sphere of influence round the parent
  double meanAnomalyRad = 0;
  double eccentricAnomalyRad = 0;
  double trueAnomalyRad = 0;
  double spinAngleRad = 0;
};

// Table and helpers: names, parents, J2000 orbital elements, physical constants.
const Elements& elements(Body body);
int bodyIndex(const char* name);  // -1 when the name is unknown
const char* bodyName(Body body);

// Solve M = E - e sin(E) with Newton-Raphson; six iterations by default.
double solveKepler(double meanAnomalyRad, double eccentricity, int iterations = 6);

// Evaluate one body's parent-relative Kepler ellipse at seconds since J2000. Returns double SI metres and m/s.
// This helper uses the unscaled elements; SolarSystem applies planetScale to the result.
struct OrbitEvaluation {
  Vec3d relativeM;
  Vec3d velocityMps;
  double meanAnomalyRad = 0;
  double eccentricAnomalyRad = 0;
  double trueAnomalyRad = 0;
  double radiusM = 0;
};
OrbitEvaluation evaluateOrbit(Body body, double secondsSinceJ2000);

// Celestial mechanics for the whole system: one scale multiplier for lengths and radii, time in seconds since J2000.
class SolarSystem {
 public:
  // 1.0 = true 1:1 radii and distances. A smaller value keeps the same geometry and speeds travel between worlds.
  void setPlanetScale(double scale);
  double planetScale() const { return scale_; }

  void setTimeSeconds(double secondsSinceJ2000) { timeS_ = secondsSinceJ2000; }
  double timeSeconds() const { return timeS_; }
  void setJulianDate(double jd) { timeS_ = sandbox::solar::secondsSinceJ2000(jd); }
  double julianDate() const { return sandbox::solar::julianDate(timeS_); }

  // Parent-relative and heliocentric state of one body at secondsSinceJ2000.
  BodyState state(Body body, double secondsSinceJ2000) const;
  std::array<BodyState, BODY_COUNT> states(double secondsSinceJ2000) const;
  std::array<BodyState, BODY_COUNT> currentStates() const { return states(timeS_); }

  // Patched conic: inside a body's Hill sphere use that body's gravity, otherwise the Sun's.
  Body dominantBody(Vec3d heliocentricPositionM, double secondsSinceJ2000) const;
  Vec3d gravity(Vec3d heliocentricPositionM, double secondsSinceJ2000, Body* around = nullptr) const;

  // Angular radius seen from an observer in heliocentric double coordinates.
  static double angularRadiusRad(const BodyState& body, Vec3d observerHeliocentricM);
  // Apparent width in pixels for a vertical field of view of 2 * atan(1 / fy) and resY pixels.
  static double angularDiameterPx(const BodyState& body, Vec3d observerHeliocentricM, double fy, double resY);
  // Irradiance relative to Earth at 1 AU, from the heliocentric distance of the body in the table's AU.
  static double irradianceRelative(const Elements& elements, double heliocentricRadiusM);

 private:
  double scale_ = 1.0;
  double timeS_ = 0.0;
};

// 1 / r_AU^2 for a heliocentric distance in metres.
inline double inverseSquareSolarFlux(double heliocentricRadiusM) {
  const double au = heliocentricRadiusM / AU;
  return au > 0.0 ? 1.0 / (au * au) : 0.0;
}

}  // namespace sandbox::solar
