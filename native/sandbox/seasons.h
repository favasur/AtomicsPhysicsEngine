// Seasons, calendar and local air temperature for a planet. Independent of planet radius and moon size.
// Planet-centered coordinates have +Z as the spin axis: n.z is sin(latitude). All values are double precision.
// The calendar uses the real Gregorian day, month and leap-year rules through C++20 <chrono>.
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>

namespace sandbox::seasons {

constexpr double PI = 3.14159265358979323846;
constexpr double DEG = PI / 180.0;

constexpr double OBLIQUITY_DEG = 23.5;
constexpr double OBLIQUITY_RAD = 0.4101524;  // 23.5 degrees
constexpr double SECONDS_PER_DAY = 86400.0;
constexpr double THERMAL_LAG_DAYS = 36.0;     // 30 to 45 days after the solstice
constexpr double THERMAL_LAG_RAD = 2.0 * PI * THERMAL_LAG_DAYS / 365.25;

constexpr double T_EQUATOR_C = 28.0;
constexpr double T_LATITUDE_C = 42.0;
constexpr double T_SEASON_C = 16.0;
constexpr double LAPSE_C_PER_M = 0.0065;
constexpr double DIURNAL_C = 5.5;
constexpr double DIURNAL_LAG_RAD = 0.6;       // peak heat in the afternoon
constexpr double CLOUD_COOL_C = 3.0;
constexpr double RAIN_COOL_C = 2.5;
constexpr double SNOW_TEMP_C = 0.5;
constexpr double FREEZE_TEMP_C = 0.0;

inline double wrapTurn(double radians) {
  double t = std::fmod(radians, 2.0 * PI);
  return t < 0.0 ? t + 2.0 * PI : t;
}

// UTC Unix timestamp in double seconds from a Gregorian calendar date and time.
inline double utcFromCivil(int y, unsigned m, unsigned d, int hour = 0, int minute = 0, double second = 0.0) {
  using namespace std::chrono;
  const sys_days sd = sys_days(year_month_day(year(y), month(m), day(d)));
  return duration<double>(sd.time_since_epoch()).count() + hour * 3600.0 + minute * 60.0 + second;
}

// Gregorian calendar fields for a UTC Unix timestamp in double seconds.
struct UtcCalendar {
  int year = 1970, month = 1, day = 1;
  int hour = 0, minute = 0, second = 0;
  int dayOfYear = 0;   // 0 on January 1
  int daysInYear = 365;
  double secondsOfDay = 0.0;
};

inline UtcCalendar utcCalendar(double utcSeconds) {
  using namespace std::chrono;
  if (!std::isfinite(utcSeconds)) utcSeconds = 0.0;
  const double dayIndex = std::floor(utcSeconds / SECONDS_PER_DAY);
  double secOfDay = utcSeconds - dayIndex * SECONDS_PER_DAY;
  if (secOfDay < 0.0) secOfDay = 0.0;
  if (secOfDay >= SECONDS_PER_DAY) secOfDay = std::nextafter(SECONDS_PER_DAY, 0.0);
  const sys_days sd{ days{ static_cast<int64_t>(dayIndex) } };
  const year_month_day ymd = year_month_day(sd);
  const year_month_day jan1(ymd.year(), month(1), day(1));
  UtcCalendar c;
  c.year = int(ymd.year());
  c.month = unsigned(ymd.month());
  c.day = unsigned(ymd.day());
  c.secondsOfDay = secOfDay;
  c.dayOfYear = int((sd - sys_days{ jan1 }).count());
  c.daysInYear = ymd.year().is_leap() ? 366 : 365;
  c.hour = int(secOfDay / 3600.0);
  const int rem = int(secOfDay - c.hour * 3600.0);
  c.minute = rem / 60;
  c.second = rem % 60;
  return c;
}

// Year angle in radians on [0, 2*pi): 0 at the March equinox, pi/2 at the June solstice.
inline double yearAngle(double utcSeconds) {
  using namespace std::chrono;
  const UtcCalendar c = utcCalendar(utcSeconds);
  const sys_days jan1 = sys_days(year_month_day(year(c.year), month(1), day(1)));
  const sys_days vernal = sys_days(year_month_day(year(c.year), month(3), day(20)));
  const double days = double(c.daysInYear);
  const double fYear = (double(c.dayOfYear) + c.secondsOfDay / SECONDS_PER_DAY) / days;
  const double fVernal = double((vernal - jan1).count()) / days;
  return wrapTurn(2.0 * PI * (fYear - fVernal));
}

// Seasonal solar declination, between -obliquity and +obliquity.
inline double solarDeclination(double yearAngleRad) {
  return std::asin(std::clamp(std::sin(OBLIQUITY_RAD) * std::sin(yearAngleRad), -1.0, 1.0));
}

inline double thermalLagRad(int daysInYear = 365) {
  return 2.0 * PI * THERMAL_LAG_DAYS / double(daysInYear > 0 ? daysInYear : 365);
}

// UTC time of day in seconds on [0, 86400).
inline double utcSecondsOfDay(double utcSeconds) {
  double s = std::fmod(utcSeconds, SECONDS_PER_DAY);
  return s < 0.0 ? s + SECONDS_PER_DAY : s;
}

// Local solar hour on [0, 24): UTC hour plus longitude (east positive, 15 degrees per hour).
inline double localSolarHour(double utcSeconds, double longitudeDeg) {
  double h = std::fmod(utcSecondsOfDay(utcSeconds) / 3600.0 + longitudeDeg / 15.0, 24.0);
  return h < 0.0 ? h + 24.0 : h;
}

// Sun direction in the spin-axis frame from hour angle H and declination delta.
inline void sunVectorSpin(double hourAngleRad, double declinationRad, double out[3]) {
  const double cd = std::cos(declinationRad), sd = std::sin(declinationRad);
  out[0] = cd * std::cos(hourAngleRad);
  out[1] = cd * std::sin(hourAngleRad);
  out[2] = sd;
}

inline void sunVectorSpin(double hourAngleRad, double declinationRad, double& x, double& y, double& z) {
  double out[3];
  sunVectorSpin(hourAngleRad, declinationRad, out);
  x = out[0];
  y = out[1];
  z = out[2];
}

// Sun angle used by the renderer: 0 at sunrise, pi/2 at noon, pi at sunset, 3*pi/2 at midnight.
inline double sunAngleFromUtc(double utcSeconds, double longitudeDeg) {
  return wrapTurn(localSolarHour(utcSeconds, longitudeDeg) / 24.0 * 2.0 * PI - PI * 0.5);
}

// Hour angle H in the spin-axis frame, where 0 is local noon.
inline double hourAngleFromUtc(double utcSeconds, double longitudeDeg = 0.0) {
  return wrapTurn(localSolarHour(utcSeconds, longitudeDeg) / 24.0 * 2.0 * PI - PI);
}

// Sea-level air temperature in Celsius from sin(latitude), year angle and hour angle.
inline double seaLevelTemperatureC(double sinLatitude, double yearAngleRad, double hourAngleRad, double cloudCover = 0.0,
                                   double rain = 0.0) {
  const double s = std::clamp(sinLatitude, -1.0, 1.0), theta = yearAngleRad;
  const double base = T_EQUATOR_C - T_LATITUDE_C * s * s + T_SEASON_C * s * std::sin(theta - THERMAL_LAG_RAD);
  const double diurnal = DIURNAL_C * std::cos(hourAngleRad - DIURNAL_LAG_RAD);
  const double weather = -CLOUD_COOL_C * std::clamp(cloudCover, 0.0, 1.0) - RAIN_COOL_C * std::clamp(rain, 0.0, 1.0);
  return base + diurnal + weather;
}

// Air temperature in Celsius: latitude, season, altitude lapse, diurnal swing and weather.
inline double airTemperatureAtLatitudeC(double sinLatitude, double heightMeters, double yearAngleRad, double hourAngleRad,
                                        double cloudCover = 0.0, double rain = 0.0) {
  return seaLevelTemperatureC(sinLatitude, yearAngleRad, hourAngleRad, cloudCover, rain) - LAPSE_C_PER_M * heightMeters;
}

// Direction n in spin-axis coordinates: n.z is sin(latitude). Time t is a UTC Unix timestamp in seconds.
inline double airTemperatureC(double nx, double ny, double nz, double heightMeters, double utcSeconds, double hourAngleRad,
                              double cloudCover = 0.0, double rain = 0.0) {
  const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
  const double sinLat = len > 0.0 ? nz / len : 0.0;
  return airTemperatureAtLatitudeC(sinLat, heightMeters, yearAngle(utcSeconds), hourAngleRad, cloudCover, rain);
}

// Convenience overload using UTC and longitude for the local solar hour angle.
inline double airTemperatureAtTime(double nx, double ny, double nz, double heightMeters, double utcSeconds,
                                   double longitudeDeg = 0.0, double cloudCover = 0.0, double rain = 0.0) {
  return airTemperatureC(nx, ny, nz, heightMeters, utcSeconds, hourAngleFromUtc(utcSeconds, longitudeDeg), cloudCover, rain);
}

// 0 = full winter dormancy, 1 = warm growing weather.
inline double seasonalWarmth(double airTempC) { return std::clamp((airTempC + 2.0) / 14.0, 0.0, 1.0); }

// Share of precipitation that falls as snow: 0 = all rain, 1 = all snow. The half-way point is SNOW_TEMP_C.
inline double snowFraction(double airTempC) { return std::clamp((SNOW_TEMP_C + 1.0 - airTempC) / 2.0, 0.0, 1.0); }

// OS clock in UTC as Unix seconds. This is not local wall time, so daylight saving changes do not jump the planet.
inline double systemUtcSeconds() {
  using namespace std::chrono;
  return duration<double>(system_clock::now().time_since_epoch()).count();
}

// System time-zone offset in seconds at this moment, read from the platform time-zone database with no network call.
inline double systemTimeZoneOffsetSeconds() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  if (localtime_s(&local, &now) != 0) return 0.0;
  const std::time_t localAsUtc = _mkgmtime(&local);
  if (localAsUtc == -1) return 0.0;
  return double(localAsUtc - now);
#else
  if (!localtime_r(&now, &local)) return 0.0;
  return double(local.tm_gmtoff);
#endif
}

}  // namespace sandbox::seasons
