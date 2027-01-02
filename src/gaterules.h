#pragma once

// When a station's gate opens and shuts: plain numbers, no game calls (tests in third-eye/tests).

#include <cmath>
#include <string>

namespace gaterules
{
constexpr float kStation = 110.f; // meters from a station that its gates are looked for
constexpr float kPrison = 260.f;  // ... and from the one at the State Prison: its outer gate is some 110 m out, behind a yard
constexpr float kReach = 6.5f;    // round the spot ahead of you: a gate's own spot is often its post, at the side
constexpr float kWide = 10.f;     // ... at the prison, whose gates slide and are two lanes wide
constexpr float kFastest = 14.f;  // meters a second: faster and you're only passing by
constexpr float kOnFoot = 7.f;
constexpr float kAway = 22.f;
constexpr double kLeast = 7.0;    // seconds it stays open at the least

// Somewhere else that is guarded: this many officers on foot, posted there by the game, this near to you. (The prison by
// Hamlet has no station of ours near it, but its guards stand in the yard.)
constexpr int kGuards = 2;
constexpr float kGuarded = 70.f;

inline bool prison(const std::string& station)
{
  return station.find("Prison") != std::string::npos;
}

// How far from STATION its gates are looked for.
inline float around(const std::string& station)
{
  return prison(station) ? kPrison : kStation;
}

// How far a door is from the middle of the way ahead: ALONG it from the car, ASIDE of it. For when nothing solid is felt in
// front (a gate of thin bars).
inline float offTheWay(float along, float aside, float ahead)
{
  const float over = along < 2.f ? 2.f - along : along > ahead ? along - ahead : 0.f;
  return std::sqrt(over * over + aside * aside);
}

// How far ahead of the car to look: further when you come in faster, a gate takes a few seconds.
inline float ahead(float speed)
{
  const float far = 8.f + speed * 1.2f;
  return far > 20.f ? 20.f : far;
}

inline bool shut(float distance, double open)
{
  return distance > kAway && open > kLeast;
}
} // namespace gaterules
