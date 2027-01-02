#pragma once

// The picture behind the start-of-shift screen: where the car and the officer stand, and the two cameras, one for the
// clothes and one for the car. Plain numbers with no game calls (shiftscreen.cpp does the game side), so it can be tried
// without the game.
//
// The car is parked along a road; the officer stands beside its front door, on the pavement when there's room (side 1),
// else on the road (side -1). The cameras look at them from ahead of the car on that side, so going from one to the other
// is a short step back. The choices take the left of the window: whoever is looked at is in the middle of what's left.

#include "mdtcam.h"

namespace shiftstage
{
using mdtcam::Pose;
using mdtcam::V;

constexpr float kRad = 0.01745329f;
constexpr float kPanel = 0.60f;      // the choices' width, in window heights
constexpr float kBeside = 1.85f;     // the officer, from the middle of the car
constexpr float kForward = 1.05f;    // and ahead of it
constexpr float kOfficerFov = 35.f, kCarFov = 44.f;
constexpr float kOfficerAway = 3.75f;
constexpr float kOrbit = 50.f;       // degrees either way round the car
constexpr float kRound = 120.f;      // the same while you pick its parts: round to the back

constexpr float kClear = 8.f;        // this far round the car nothing else is parked: the camera goes round in there

struct Stage
{
  V car;               // the middle of the car, on the ground
  float heading = 0.f; // of the car, degrees: 0 north, 90 west
  int side = 1;        // 1 its right, -1 its left
  float officerZ = 0.f; // the ground under the officer
  float first = 0.f;    // where the camera stands before you turn it, degrees round the car from the usual place
  bool apart = false;   // the officer has a spot of their own (stationspots.h), away from the car:
  V stand;              // there, on the ground
  float face = 0.f;     // and looks this way, at the camera
};
struct Size
{
  float half = 2.6f, wide = 1.05f, tall = 1.65f; // the car's: half its length, half its width, its height
};

inline V ahead(const Stage& s)
{
  return {-std::sin(s.heading * kRad), std::cos(s.heading * kRad), 0.f};
}
inline V right(const Stage& s)
{
  return {std::cos(s.heading * kRad), std::sin(s.heading * kRad), 0.f};
}

// Where the officer's feet are.
inline V officer(const Stage& s)
{
  if (s.apart)
    return s.stand;
  V p = s.car + ahead(s) * kForward + right(s) * (kBeside * float(s.side));
  p.z = s.officerZ;
  return p;
}

// The heading somebody at FROM needs to look at TO.
inline float headingTo(V from, V to)
{
  const float h = std::atan2(-(to.x - from.x), to.y - from.y) / kRad;
  return h < 0.f ? h + 360.f : h;
}

// How much of the window's width the choices take, and the middle of the rest.
inline float panel(float aspect)
{
  return std::min(0.46f, kPanel / std::max(0.5f, aspect));
}
inline float middle(float aspect)
{
  return (panel(aspect) + 0.985f) * 0.5f;
}

// Turned round the upright axis, degrees, counterclockwise from above.
inline V turned(V d, float degrees)
{
  const float c = std::cos(degrees * kRad), s = std::sin(degrees * kRad);
  return {d.x * c - d.y * s, d.x * s + d.y * c, d.z};
}

// From AT, with TARGET at X across the window (0..1) and halfway down it.
inline Pose look(V at, V target, float fov, float x, float aspect)
{
  Pose p;
  p.at = at;
  p.fov = fov;
  const V d = target - at;
  const float flat = std::sqrt(d.x * d.x + d.y * d.y), half = std::tan(fov * 0.5f * kRad);
  // What's looked at is right of the middle, so the camera looks past it on the left. The tilt is as seen along the
  // middle of the picture: off to the side the same height is a little further away.
  const float off = std::atan((x - 0.5f) * 2.f * half * aspect);
  const float tilt = std::atan2(d.z, flat * std::cos(off));
  const V level = turned(mdtcam::unit(V{d.x, d.y, 0.f}), off / kRad);
  p.fwd = mdtcam::unit(V{level.x * std::cos(tilt), level.y * std::cos(tilt), std::sin(tilt)});
  const V r = mdtcam::unit(mdtcam::cross(p.fwd, V{0.f, 0.f, 1.f}));
  p.up = mdtcam::cross(r, p.fwd);
  return p;
}

// What of the officer it looks at: all of them, their head, chest or legs.
struct Close
{
  float away, up, at; // m: how far off the camera is, how high, and what height it looks at
};
constexpr Close kClose[] = {{kOfficerAway, 1.18f, 0.93f}, {1.45f, 1.66f, 1.60f}, {2.15f, 1.38f, 1.24f}, {2.35f, 0.92f, 0.48f}};

// The officer from head to boots, the car behind them.
inline Pose officerView(const Stage& s, float aspect, int close = 0)
{
  const Close& c = kClose[close];
  const V o = officer(s);
  const V way = s.apart ? V{-std::sin(s.face * kRad), std::cos(s.face * kRad), 0.f}
                        : mdtcam::unit(ahead(s) * 0.86f + right(s) * (0.51f * float(s.side)));
  V at = o + way * c.away;
  at.z = o.z + c.up;
  return look(at, o + V{0.f, 0.f, c.at}, kOfficerFov, middle(aspect), aspect);
}

inline void box(const Stage& s, const Size& z, V out[8])
{
  const V f = ahead(s) * z.half, r = right(s) * z.wide, up{0.f, 0.f, z.tall};
  out[0] = s.car + f + r, out[1] = s.car + f - r, out[2] = s.car - f - r, out[3] = s.car - f + r;
  for (int i = 0; i < 4; ++i)
    out[i + 4] = out[i] + up;
}

// How far round the car the camera goes to look at it from FROMNOSE degrees off its nose, + on the officer's side.
constexpr float kFirst = 36.87f; // (where it looks from to begin with)
inline float orbitFor(const Stage& s, float fromNose)
{
  return (kFirst - fromNose) * float(s.side) - s.first;
}

// The whole car and the officer beside it: as close as shows all of both. ORBIT: degrees round the car. ALONE: only the
// car has to be in the picture.
inline Pose carView(const Stage& s, const Size& z, float aspect, float orbit = 0.f, bool alone = false)
{
  alone = alone || s.apart;
  const V way = turned(mdtcam::unit(ahead(s) * 0.80f + right(s) * (0.60f * float(s.side))), orbit + s.first);
  const V o = officer(s);
  V seen[10];
  box(s, z, seen);
  seen[8] = alone ? s.car : o, seen[9] = alone ? s.car : o + V{0.f, 0.f, 1.9f};
  const V target = s.car + V{0.f, 0.f, 0.80f};
  const float left = panel(aspect) + 0.030f, end = 0.968f;
  auto from = [&](float d, float x) {
    V at = s.car + way * d;
    at.z = s.car.z + 1.45f;
    return look(at, target, kCarFov, x, aspect);
  };
  auto span = [&](const Pose& q, float* lo, float* hi, float* top, float* bottom) {
    *lo = *top = 9.f, *hi = *bottom = -9.f;
    for (const V& c : seen)
    {
      float x = 0.f, y = 0.f;
      if (!mdtcam::project(q, c, aspect, &x, &y))
        return false;
      *lo = std::min(*lo, x), *hi = std::max(*hi, x), *top = std::min(*top, y), *bottom = std::max(*bottom, y);
    }
    return true;
  };
  Pose p;
  for (float d = 5.0f; d < 16.f; d += 0.2f)
  {
    float lo, hi, top, bottom, x = (left + end) * 0.5f;
    p = from(d, x);
    for (int i = 0; i < 3 && span(p, &lo, &hi, &top, &bottom); ++i) // both of them in the middle, not the car alone
      p = from(d, x += (left + end - lo - hi) * 0.5f);
    if (span(p, &lo, &hi, &top, &bottom) && lo > left && hi < end && top > 0.05f && bottom < 0.92f)
      break;
  }
  return p;
}

// Seen from LOOK degrees off its nose to begin with (+ on its right).
inline void seenFrom(Stage* s, float look)
{
  s->side = look >= 0.f ? 1 : -1;
  s->first = 0.f;
  s->first = orbitFor(*s, std::fabs(look));
}

// What has to be in plain sight, from where: the officer from the first camera, the car and the officer from the second.
struct Sight
{
  V from, to;
};
constexpr int kSights = 8;
inline void sights(const Stage& s, float aspect, Sight out[kSights])
{
  const V o = officer(s), a = officerView(s, aspect).at, b = carView(s, Size{}, aspect).at;
  const V f = ahead(s) * 2.4f;
  int n = 0;
  for (float up : {0.45f, 1.15f, 1.70f})
    out[n++] = {o + V{0.f, 0.f, up}, a};
  out[n++] = {o + V{0.f, 0.f, 1.30f}, b};
  out[n++] = {s.car + f + V{0.f, 0.f, 0.9f}, b};
  out[n++] = {s.car + V{0.f, 0.f, 1.7f}, b};
  out[n++] = {s.car - f + V{0.f, 0.f, 1.2f}, b};
  out[n++] = {a, b};
}

// How good a place is. CLEAR: how many of the sights are; the pavement before the road, near before far, and nowhere
// with a car already standing on it if there's another.
inline float worth(int clear, int side, bool taken, float metres)
{
  return float(clear) + (side > 0 ? 0.6f : 0.f) - (taken ? 6.f : 0.f) - std::min(metres, 120.f) * 0.012f;
}
} // namespace shiftstage
