#pragma once

// The circle on the map to look for someone in: they were last seen somewhere in it, never at its middle. Each new report
// makes it smaller. Plain logic with no game calls. Metres, and seconds on the game's clock.

#include <algorithm>
#include <cmath>

namespace searcharea
{
constexpr int kReports = 4; // the last report puts the caller on their tail: after it they're marked (on calls)

struct Area
{
  bool on = false, car = false;
  float wide = 1.f; // times the usual size (someone who just got away from you may be anywhere)
  float x = 0, y = 0, z = 0, radius = 0;
  float seenX = 0, seenY = 0; // where they were seen, for the way they've gone since
  double at = 0;              // the last report
  int reports = 0;
};

inline float radiusFor(bool car, int reports)
{
  const float full = car ? 170.f : 85.f;
  return full * (reports <= 1 ? 1.f : reports == 2 ? 0.75f : 0.55f);
}

// A report of them at X, Y. R1 and R2 are random, 0..1.
inline void report(Area& a, float x, float y, float z, bool car, double now, float r1, float r2)
{
  a.on = true, a.car = car;
  ++a.reports;
  a.radius = radiusFor(car, a.reports) * a.wide;
  const float off = a.radius * (0.25f + 0.35f * std::max(0.f, std::min(1.f, r1))), dir = r2 * 6.2831853f;
  a.x = x + std::cos(dir) * off, a.y = y + std::sin(dir) * off, a.z = z;
  a.seenX = x, a.seenY = y, a.at = now;
}

inline bool inside(const Area& a, float x, float y)
{
  return std::hypot(x - a.x, y - a.y) <= a.radius;
}

// Time for the next report: sooner when they've left the circle.
inline bool due(const Area& a, float x, float y, double now)
{
  if (!a.on)
    return false;
  const double wait = !inside(a, x, y) ? (a.car ? 25.0 : 30.0) : a.car ? 45.0 : 70.0;
  return now - a.at >= wait;
}

// Close enough, and in view: you've found them.
inline float foundAt(bool car)
{
  return car ? 45.f : 28.f;
}

// They've moved far enough since the last report to say which way.
inline bool moved(const Area& a, float x, float y)
{
  return std::hypot(x - a.seenX, y - a.seenY) > 25.f;
}
} // namespace searcharea
