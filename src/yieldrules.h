#pragma once

// What a driver does when you come up with your lights or siren on: cars ahead of you pull over to the right and stop,
// whoever comes the other way slows down, and crossing traffic waits. Plain logic with no game calls (street.cpp).

#include <algorithm>
#include <cmath>

namespace yieldrules
{
enum class Do
{
  Nothing,
  Aside, // over to the right, and stop there
  Slow,  // the other way: off the gas
  Wait   // crossing: stands until you're through
};

// How a car lies to you. ALONG: metres ahead of you; ACROSS: to your right; SAME: 1 the way you're facing, -1 against you.
struct Seen
{
  float along = 0.f, across = 0.f, same = 1.f;
};

// How far ahead they notice you, at SPEED (m/s): further with the siren.
inline float reach(float speed, bool siren)
{
  return std::min(75.f, (siren ? 38.f : 28.f) + std::max(0.f, speed) * 1.6f);
}

inline Do wants(const Seen& s, float speed, bool siren)
{
  if (s.along < 2.f || s.along > reach(speed, siren))
    return Do::Nothing;
  const float side = std::fabs(s.across);
  if (s.same > 0.5f)
    return side < 9.f ? Do::Aside : Do::Nothing;
  if (s.same < -0.5f)
    return side < 3.f ? Do::Aside : side < 12.f ? Do::Slow : Do::Nothing; // (head on, when you're on their side)
  // Crossing: whoever is in your way already clears it, the others wait.
  return side > 5.f && side < 32.f && s.along > 6.f ? Do::Wait : Do::Nothing;
}

constexpr float kOver = 2.4f;     // metres to the right
constexpr double kLongest = 14.0; // nobody stands there for longer
constexpr double kStuck = 12.0;   // you've stood still for this long: you aren't going anywhere

// Through with it: you're past, off the road, or it's been long enough.
inline bool over(const Seen& s, float speed, bool siren, bool lights, double since)
{
  return !lights || since > kLongest || s.along < -6.f || s.along > reach(speed, siren) + 25.f || std::fabs(s.across) > 40.f;
}

// The way over: how fast, OVER being the metres to the right it has made and OWN its speed.
inline float pace(float over, float own)
{
  return over > kOver - 0.5f ? 0.f : std::max(3.5f, std::min(own, 9.f));
}
} // namespace yieldrules
