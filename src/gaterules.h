#pragma once

// When a station's gate opens and shuts: plain numbers, no game calls (tests in third-eye/tests).

#include <cmath>

namespace gaterules
{
constexpr float kStation = 110.f; // meters from a station that its gates are looked for
constexpr float kReach = 6.5f;    // round the spot ahead of you: a gate's own spot is often its post, at the side
constexpr float kFastest = 14.f;  // meters a second: faster and you're only passing by
constexpr float kOnFoot = 7.f;
constexpr float kAway = 22.f;
constexpr double kLeast = 7.0;    // seconds it stays open at the least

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
