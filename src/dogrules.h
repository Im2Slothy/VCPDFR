// A police dog's moves as numbers: into a car and out of it, the way round a car for its nose, how fast it follows you.
// Plain logic with no game calls (dogs.cpp and k9partner.cpp do the game side).
#pragma once

#include <algorithm>
#include <cmath>

namespace dogrules
{
// To the right of something, ahead of it and up from it in metres; turned from the way it faces in degrees
// (anticlockwise).
struct Pose
{
  float x = 0.f, y = 0.f, z = 0.f, yaw = 0.f;
};

inline float turn(float degrees)
{
  while (degrees > 180.f)
    degrees -= 360.f;
  while (degrees < -180.f)
    degrees += 360.f;
  return degrees;
}
inline float ease(float k)
{
  k = std::max(0.f, std::min(1.f, k));
  return k * k * (3.f - 2.f * k);
}
inline Pose mix(const Pose& a, const Pose& b, float k)
{
  return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, turn(a.yaw + turn(b.yaw - a.yaw) * k)};
}

// ---- Into a car and out of it ----
// Read off the game's own clips of a big dog and a car (ambient@scenarios@...@dog@x-large@jump_into_car@stand_enter and
// @stand_exit): seconds into them. The dog is moved along with what its legs do.
constexpr float kInFrom = 1.7f;   // (before that it only walks up)
constexpr float kInLeaps = 2.1f, kInLands = 2.55f;
constexpr float kInTurns = 2.8f, kInSits = 5.f, kInFull = 6.467f;
constexpr float kOutFrom = 0.5f, kOutTurned = 1.9f;
constexpr float kOutLeaps = 2.2f, kOutLands = 2.6f, kOutOver = 3.2f, kOutFull = 3.667f;
constexpr float kArc = 0.18f; // how much higher than a straight line it jumps

// SIDE: 1 the car's right, -1 its left. From where the dog stands, by the place outside the door, to its seat.
inline Pose hopIn(const Pose& from, const Pose& outside, const Pose& seat, float side, float t)
{
  const float in = 90.f * side; // facing into the car
  const Pose there{outside.x, outside.y, outside.z, in}, landed{seat.x, seat.y, seat.z, in};
  if (t < kInLeaps)
    return mix(from, there, ease((t - kInFrom) / (kInLeaps - kInFrom)));
  if (t < kInLands)
  {
    const float k = (t - kInLeaps) / (kInLands - kInLeaps);
    Pose p = mix(there, landed, k);
    p.z += kArc * 4.f * k * (1.f - k);
    return p;
  }
  return mix(landed, seat, ease((t - kInTurns) / (kInSits - kInTurns)));
}

inline Pose hopOut(const Pose& seat, const Pose& outside, float side, float t)
{
  const float out = -90.f * side;
  const Pose turned{seat.x, seat.y, seat.z, out}, there{outside.x, outside.y, outside.z, out};
  if (t < kOutLeaps)
    return mix(seat, turned, ease((t - kOutFrom) / (kOutTurned - kOutFrom)));
  if (t < kOutLands)
  {
    const float k = (t - kOutLeaps) / (kOutLands - kOutLeaps);
    Pose p = mix(turned, there, k);
    p.z += kArc * 4.f * k * (1.f - k);
    return p;
  }
  return there;
}

// ---- Round a car ----
// Ten places clockwise from the middle of the front: the dog's nose goes down at six of them, the others are its corners.
constexpr int kRound = 10;
struct Place
{
  float x, y;
  bool nose;
};
inline Place place(int i, float left, float right, float rear, float front)
{
  constexpr float kOff = 0.6f;
  const float l = left - kOff, r = right + kOff, b = rear - kOff, f = front + kOff;
  const float door = rear + (front - rear) * 0.58f, back = rear + (front - rear) * 0.36f, mid = 0.5f * (left + right);
  const Place k[kRound] = {{mid, f, true}, {r, f, false},  {r, door, true}, {r, back, true}, {r, b, false},
                           {mid, b, true}, {l, b, false}, {l, back, true}, {l, door, true}, {l, f, false}};
  return k[((i % kRound) + kRound) % kRound];
}
inline int closest(float x, float y, float left, float right, float rear, float front)
{
  int best = 0;
  float least = 1e9f;
  for (int i = 0; i < kRound; ++i)
  {
    const Place p = place(i, left, right, rear, front);
    const float d = std::hypot(p.x - x, p.y - y);
    if (d < least)
      least = d, best = i;
  }
  return best;
}
// Which of the six it alerts at (never the first one or two): the same car, the same place.
inline int stash(unsigned seed)
{
  return 2 + int(seed % 4u);
}

// ---- At your side ----
// How fast it comes after you (1 walks, 2 trots, 3 runs).
inline float pace(float away, float yours)
{
  return away > 9.f || yours > 4.2f ? 3.f : away > 3.5f || yours > 1.9f ? 2.f : 1.f;
}

// Its seat in a car (1 rear left, 2 rear right, 0 beside the driver, 3 the floor in the back): -1 there's none for it.
struct Seats
{
  bool rear = false;                               // it has seats in the back
  bool rightFree = false, leftFree = false, frontFree = false;
};
inline int seatFor(const Seats& s, int now)
{
  if (s.rear)
  {
    if ((now == 2 && s.rightFree) || (now == 1 && s.leftFree))
      return now; // (it stays where it sits)
    return s.rightFree ? 2 : s.leftFree ? 1 : 3;
  }
  return s.frontFree ? 0 : -1;
}
} // namespace dogrules
