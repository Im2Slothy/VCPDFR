#pragma once

// Someone in cuffs held by the arm: where they belong beside the officer and how they walk there. Plain logic with no game
// calls (the game's side of it is escort.cpp).
//
// They stand 0.40 m to the left and 0.54 ahead, facing the same way: an arm's length, so the officer's arm is held out (it was
// folded up between the two of them at 0.46 m), there's room for the hands cuffed behind their back, and nobody's legs meet. The hand keeps
// the pose it has; it is they who are moved, a few centimetres, until their arm is in it.

#include "cuffing.h"

#include <algorithm>
#include <cmath>

namespace holding
{
using cuffing::At;

struct Spot
{
  float x, y; // metres to the officer's right, and ahead
  const char* name;
};
// The first one is where they belong; the others are for when something solid is in the way there.
constexpr Spot kSpots[] = {{-0.40f, 0.54f, "beside them"},
                           {-0.05f, 0.72f, "in front"},
                           {-0.58f, 0.02f, "close on the left"},
                           {0.58f, 0.02f, "close on the right"},
                           {-0.10f, -0.66f, "behind"}};
constexpr int kSpotCount = 5;

constexpr float kReach = 2.6f;      // from further off nobody is taken by the arm
constexpr float kGlide = 1.5f;      // how fast they come over to their place (m/s)
constexpr float kSwing = 320.f;     // the officer turns round: they come round after them (degrees a second)
constexpr float kWalkClip = 1.51f, kRunClip = 2.8f; // the speed the clips were made for
constexpr float kMostFix = 0.18f;   // their arm is brought into the hand by moving them at most this far
// From the middle of the hand (between the knuckle and the tip of the middle finger and the tip of the thumb) to the middle
// of an arm it's closed round, as the officer faces. (Measured on the game's own bodies, a woman's and a man's arm, standing
// and walking: the thumb on the outside, the palm behind it, the fingers round the inside.)
constexpr float kGripRight = 0.f, kGripAhead = 0.037f, kGripDown = 0.03f;

enum class Gait
{
  Stand,
  Walk,
  Run
};
struct Pace
{
  Gait gait;
  float rate; // of the clip
};

inline float within(float v, float lo, float hi)
{
  return std::max(lo, std::min(hi, v));
}

// Which clip at which speed, for how fast they're moving over the ground. (NOW: what they do already, so that it doesn't go
// to and fro between two.)
inline Pace paceFor(float speed, Gait now)
{
  if (speed < (now == Gait::Stand ? 0.35f : 0.2f))
    return {Gait::Stand, 1.f};
  if (speed < (now == Gait::Run ? 2.1f : 2.5f))
    return {Gait::Walk, within(speed / kWalkClip, 0.6f, 1.65f)};
  return {Gait::Run, within(speed / kRunClip, 0.75f, 1.6f)};
}

// A clip that's playing is only begun again for another speed when that is worth it.
inline bool worthIt(float playing, float wanted)
{
  return std::fabs(wanted - playing) > 0.15f * std::max(playing, 0.5f);
}

// Which part of their upper arm the hand goes round (0 the shoulder, 1 the elbow): the part level with it, so that a tall
// one is held lower down and a short one higher up. SHOULDER and ELBOW: their heights, HAND: the hand's.
inline float partOf(float shoulder, float elbow, float hand)
{
  if (shoulder - elbow < 0.1f) // (bent over, or on the ground)
    return 0.5f;
  return within((shoulder - hand) / (shoulder - elbow), 0.12f, 0.85f);
}

// Their arm kept in the hand: they go wherever it goes, every frame, so that it doesn't slide through them with every step the
// two take.
struct Fit
{
  float x = 0.f, y = 0.f; // how far they've been moved for it (right, ahead)
  float off = 0.f;        // how far their arm is from where the hand closes (without the jitter), for the log
  float worst = 0.f;      // the furthest it has been lately
  int looks = 0;
};
constexpr float kCatchUp = 0.06f; // seconds behind the hand
constexpr float kPull = 0.9f;     // no faster than this (m/s)

// From the middle of the hand to the middle of their arm at that height, as it is now.
inline void bring(Fit& f, float right, float ahead, float dt)
{
  const float ex = right - kGripRight, ey = ahead - kGripAhead, e = std::hypot(ex, ey);
  f.off += (e - f.off) * (f.looks == 0 ? 1.f : std::min(1.f, dt * 3.f));
  f.worst = std::max(f.worst, e);
  ++f.looks;
  const float k = std::min(0.25f, dt / kCatchUp), step = std::min(e * k, kPull * dt); // (what is seen is a frame or two old: no more than that)
  if (e < 1e-4f)
    return;
  f.x = within(f.x - ex / e * step, -kMostFix, kMostFix);
  f.y = within(f.y - ey / e * step, -kMostFix, kMostFix);
}

// From where they are over to a place beside the officer, in DT seconds: round the officer, never through them.
inline At toward(At at, float x, float y, float dt)
{
  constexpr float kDeg = 57.29578f;
  const float r = std::hypot(at.x, at.y), a = std::atan2(at.x, at.y) * kDeg;
  const float r1 = std::hypot(x, y), a1 = std::atan2(x, y) * kDeg;
  const float da = cuffing::turn(a1 - a);
  const float wantR = std::fabs(da) > 45.f ? 0.8f : r1; // (first closer, and round)
  const float left = std::fabs(da) / kDeg * std::max(r, 0.3f) + std::fabs(wantR - r);
  if (left > 1e-4f)
  {
    const float k = std::min(1.f, std::min(kGlide, 0.15f + 6.f * left) * dt / left);
    const float a2 = (a + da * k) / kDeg, r2 = r + (wantR - r) * k;
    at.x = std::sin(a2) * r2, at.y = std::cos(a2) * r2;
  }
  const float turned = std::min(std::fabs(at.yaw), std::min(260.f, 20.f + 6.f * std::fabs(at.yaw)) * dt);
  at.yaw -= at.yaw < 0 ? -turned : turned;
  return at;
}

// The way they face follows the way the officer faces.
inline float follow(float way, float officer, float dt)
{
  const float off = cuffing::turn(officer - way);
  return way + within(off, -kSwing * dt, kSwing * dt);
}

// Their place as seen from the officer while they're still coming round after them (LAG degrees behind).
inline At behind(At at, float lag)
{
  const float a = lag * 0.01745329f, c = std::cos(a), s = std::sin(a);
  return {at.x * c - at.y * s, at.x * s + at.y * c, at.yaw + lag};
}

inline bool there(const At& at, float x, float y)
{
  return std::hypot(at.x - x, at.y - y) < 0.12f && std::fabs(at.yaw) < 20.f;
}
}
