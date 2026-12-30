#pragma once

// Air One's searchlight: what it points at, and whether it really does. Plain logic with no game calls (the game's side of
// it is airlight.cpp).

#include <algorithm>
#include <cmath>

namespace lamprules
{
constexpr float kLightFrom = 190.f; // metres: it goes on once the helicopter is this near...
constexpr float kLightTo = 230.f;   // ... and stays on up to here
constexpr double kStay = 90.0;      // seconds it stays on somebody who has been caught

enum class Point
{
  Nothing,
  Suspect, // somebody running, on foot or in a car
  Search,  // nobody knows where they are: it sweeps the ground (never onto them: that would give them away)
  Caught   // on the ground or in cuffs, until the helicopter leaves
};

struct Now
{
  bool runner = false;    // somebody is running...
  bool searching = false; // ... and out of everybody's sight
  float away = 0.f;       // metres from the helicopter to them, or to where they were last seen
  bool caught = false;    // the one it was on has been caught, and is on foot
  float caughtAway = 0.f;
  double caughtFor = 0;
};

inline Point point(const Now& n, bool lit)
{
  const float reach = lit ? kLightTo : kLightFrom;
  if (n.runner)
    return n.away > reach ? Point::Nothing : n.searching ? Point::Search : Point::Suspect;
  // (Only somebody it was on already: it never picks out a person you're just talking to.)
  return lit && n.caught && n.caughtFor < kStay && n.caughtAway < reach ? Point::Caught : Point::Nothing;
}

struct XY
{
  float x, y;
};

// Where on the ground it looks while it searches: from under the helicopter towards the place they were last seen, at most
// 45 m out, swinging 22 m each way in a pattern that doesn't repeat for a long while.
inline XY sweep(XY heli, XY seen, double t)
{
  const float dx = seen.x - heli.x, dy = seen.y - heli.y, d = std::sqrt(dx * dx + dy * dy);
  const float out = d > 0.01f ? std::min(45.f, d * 0.5f) / d : 0.f;
  return {heli.x + dx * out + 22.f * float(std::sin(t * 0.8)), heli.y + dy * out + 22.f * float(std::sin(t * 0.53 + 1.0))};
}

struct Way
{
  float x, y, z;
};

inline float degrees(Way a, Way b)
{
  const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z), lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
  if (la < 1e-4f || lb < 1e-4f)
    return 180.f;
  const float c = (a.x * b.x + a.y * b.y + a.z * b.z) / (la * lb);
  return std::acos(std::max(-1.f, std::min(1.f, c))) * 57.29578f;
}

// Whether the lamp points where it should: its bone's turn (degrees, the game's order 2: pitch, roll, heading) against the
// way to them, a few times a second. Which of the bone's axes the light comes out of isn't known beforehand, so all six are
// followed and the best one counts: over a couple of seconds of somebody on the move only the right one stays close.
struct Follow
{
  static constexpr int kAxes = 6;
  static constexpr int kEnough = 8;     // looks before it says anything
  static constexpr float kFine = 20.f;  // degrees
  float off[kAxes] = {};
  int looks = 0;

  void look(float pitch, float roll, float heading, Way to)
  {
    const float r = 0.01745329f, sx = std::sin(pitch * r), cx = std::cos(pitch * r), sy = std::sin(roll * r),
                cy = std::cos(roll * r), sz = std::sin(heading * r), cz = std::cos(heading * r);
    const Way right{cz * cy - sz * sx * sy, sz * cy + cz * sx * sy, -cx * sy};
    const Way ahead{-sz * cx, cz * cx, sx};
    const Way up{cz * sy + sz * sx * cy, sz * sy - cz * sx * cy, cx * cy};
    const Way ways[kAxes] = {ahead, {-ahead.x, -ahead.y, -ahead.z}, up, {-up.x, -up.y, -up.z}, right,
                             {-right.x, -right.y, -right.z}};
    for (int i = 0; i < kAxes; ++i)
    {
      const float d = degrees(ways[i], to);
      off[i] = looks == 0 ? d : off[i] + (d - off[i]) * 0.25f;
    }
    ++looks;
  }
  int best() const { return int(std::min_element(off, off + kAxes) - off); }
  bool sure() const { return looks >= kEnough; }
  bool follows() const { return off[best()] <= kFine; }
};
} // namespace lamprules
