// Who sees a fleeing suspect, and when the map gets a route to them: yours while you're close, a unit's when only a
// unit is. Plain numbers with no game in them, so it can be tried out on its own (used by pursuit.cpp).
#pragma once

#include <cmath>

namespace chaseroute
{
constexpr float kVisual = 140.f; // closer than this you see the suspect
constexpr float kBack = 110.f;   // and once only a unit did, this close before you're the one who does again
constexpr double kHold = 6.0;    // a unit that loses sight for a corner or two still has them

struct Sight
{
  bool mine = false;   // you see them
  bool eyes = false;   // a unit does
  bool remote = false; // it's a unit's sighting that's on your map (until you see them yourself)
  double eyesAt = -100;
};

// D: how far you are from them. TRUE when a unit's sighting goes on your map in place of your own.
inline bool update(Sight& s, float d, bool unitSees, double now)
{
  if (unitSees)
    s.eyesAt = now;
  s.eyes = now - s.eyesAt < kHold;
  s.mine = d < (s.remote ? kBack : kVisual);
  const bool was = s.remote;
  s.remote = !s.mine && (s.eyes || s.remote);
  return s.remote && !was;
}

struct Route
{
  bool on = false;
  float x = 0, y = 0;
  double next = 0;
};
enum class Do
{
  Nothing,
  Set,
  Clear
};

// WANTED: there's someone to be led to, at X, Y. The route follows them, but isn't set again for a few steps.
inline Do step(Route& r, bool wanted, float x, float y, double now)
{
  if (!wanted)
  {
    const bool was = r.on;
    r = Route{};
    return was ? Do::Clear : Do::Nothing;
  }
  if (r.on && (now < r.next || std::hypot(x - r.x, y - r.y) < 40.f))
    return Do::Nothing;
  r.on = true, r.x = x, r.y = y, r.next = now + 3.0;
  return Do::Set;
}
}
