#pragma once

// The air unit's plain rules (airone.cpp): the camera under the helicopter, what a job up there is and when it's done or
// lost. No game calls, so the tests can fly it.

#include "mdtcam.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace airrules
{
using mdtcam::V;
constexpr float kRadians = 0.01745329f;

// ---- The camera ----
enum class View
{
  Day,
  Night,
  Heat,
  Count
};
inline const char* name(View v)
{
  static const char* const k[] = {"DAY", "NIGHT", "HEAT"};
  return k[int(v)];
}
// One button: the heat camera first, it's what finds them.
inline View next(View v) { return v == View::Day ? View::Heat : v == View::Heat ? View::Night : View::Day; }
constexpr float kWide = 52.f, kTight = 5.f;
struct Lens
{
  float yaw = 0.f, pitch = -35.f; // degrees: 0 north, 90 west; down is less than 0
  float fov = kWide, wantFov = kWide;
};
inline V ahead(const Lens& l)
{
  const float y = l.yaw * kRadians, p = l.pitch * kRadians;
  return {-std::sin(y) * std::cos(p), std::cos(y) * std::cos(p), std::sin(p)};
}
inline float wrap(float a)
{
  while (a > 180.f)
    a -= 360.f;
  while (a <= -180.f)
    a += 360.f;
  return a;
}
// The hand turns it: slower the closer it's zoomed.
inline void turn(Lens& l, float x, float y, float dt)
{
  const float k = 95.f * std::max(0.09f, l.fov / kWide) * std::min(dt, 0.1f);
  l.yaw = wrap(l.yaw - x * k);
  l.pitch = std::max(-89.f, std::min(8.f, l.pitch - y * k));
}
// By the mouse's own counts.
inline void nudge(Lens& l, int dx, int dy)
{
  const float k = 0.05f * std::max(0.09f, l.fov / kWide);
  l.yaw = wrap(l.yaw - float(dx) * k);
  l.pitch = std::max(-89.f, std::min(8.f, l.pitch - float(dy) * k));
}
inline void zoom(Lens& l, float notches) { l.wantFov = std::max(kTight, std::min(kWide, l.wantFov * std::pow(0.82f, notches))); }
inline void settle(Lens& l, float dt) { l.fov += (l.wantFov - l.fov) * std::min(1.f, dt * 8.f); }
inline float times(const Lens& l) { return std::tan(kWide * 0.5f * kRadians) / std::tan(l.fov * 0.5f * kRadians); }
// Onto something: it follows by itself, not in one jump.
inline void aim(Lens& l, V from, V at, float dt)
{
  const V d = at - from;
  const float flat = std::sqrt(d.x * d.x + d.y * d.y);
  if (flat < 0.01f && std::fabs(d.z) < 0.01f)
    return;
  const float yaw = std::atan2(-d.x, d.y) / kRadians, pitch = std::atan2(d.z, flat) / kRadians, k = std::min(1.f, dt * 7.f);
  l.yaw = wrap(l.yaw + wrap(yaw - l.yaw) * k);
  l.pitch += (std::max(-89.f, std::min(8.f, pitch)) - l.pitch) * k;
}
// Which way to turn the camera for something it doesn't show.
enum class Where
{
  Ahead,
  Left,
  Right,
  Behind,
  Below
};
inline Where whichWay(V from, const Lens& l, V at)
{
  const V d = at - from;
  const float flat = std::sqrt(d.x * d.x + d.y * d.y), side = flat < 0.01f ? 0.f : wrap(std::atan2(-d.x, d.y) / kRadians - l.yaw);
  if (std::atan2(d.z, flat) / kRadians < l.pitch - 12.f && (std::fabs(side) < 25.f || flat < 25.f))
    return Where::Below;
  return std::fabs(side) > 120.f ? Where::Behind : side > 12.f ? Where::Left : side < -12.f ? Where::Right : Where::Ahead;
}
// How far off the middle of the picture something is, in halves of its height (0 the middle, 1 the edge).
inline float offCentre(float sx, float sy, float aspect) { return std::hypot((sx - 0.5f) * 2.f * aspect, (sy - 0.5f) * 2.f); }
// Seen: in the picture, nothing in between, and big enough to tell what it is.
inline bool sees(float off, bool clear, float metres, const Lens& l) { return clear && off < 0.95f && metres * l.fov / kWide < 230.f; }
// A plate can be read when it's this close, zoomed.
inline bool reads(float off, float metres, const Lens& l) { return off < 0.4f && metres / times(l) < 22.f; }

// ---- The jobs ----
enum class Mission
{
  Chase,   // a car running from units on the ground: keep it in sight until it's over
  Runner,  // somebody hiding
  Missing, // somebody lost: found, and taken home
  Stolen,  // a car by its plate, among others
  Laser,   // somebody shining a laser at you
  Fire,    // smoke somewhere: find it and send the engine
  Count
};
inline const char* title(Mission m)
{
  static const char* const k[] = {"Pursuit: stay on the car", "Suspect hiding", "Missing person", "Stolen car", "Laser at the helicopter", "Smoke reported"};
  return k[int(m)];
}
inline Mission next(const std::vector<Mission>& lately, uint64_t seed)
{
  std::vector<Mission> free;
  for (int i = 0; i < int(Mission::Count); ++i)
  {
    bool had = false;
    for (size_t j = lately.size() > 3 ? lately.size() - 3 : 0; j < lately.size(); ++j)
      had = had || int(lately[j]) == i;
    if (!had)
      free.push_back(Mission(i));
  }
  return free[size_t(seed % free.size())];
}

// Holding something in view: it counts while it is, and is lost after too long out of it.
struct Watch
{
  float held = 0.f, gone = 0.f;
  void step(bool seen, float dt)
  {
    if (seen)
      held += dt, gone = std::max(0.f, gone - dt * 2.f);
    else
      gone += dt;
  }
};
constexpr float kFound = 1.4f;                      // that long on somebody, and you're sure
constexpr float kLost = 22.f;                       // out of the picture that long: gone
inline float chaseFor(uint64_t seed) { return 32.f + float(seed % 30); } // seconds in the picture until the driver gives up on the car

// Round something, a slow circle: where the helicopter holds, from it.
inline V orbit(double now, float radius, float height)
{
  const float a = float(std::fmod(now * 0.10, 6.283185));
  return {std::cos(a) * radius, std::sin(a) * radius, height};
}
} // namespace airrules
