#pragma once

// Whether a car fits somewhere: boxes on the ground, seen from above, and what stands in them. Plain numbers with no game
// calls (parking.cpp asks the game), so it can be tried without the game.

#include <algorithm>
#include <cmath>

namespace roomrules
{
constexpr float kCarGap = 0.45f;    // metres left between two cars
constexpr float kPersonGap = 0.55f; // and between a car and a person's middle
constexpr float kStill = 0.4f;      // slower than this (m/s) they won't be out of the way in a moment
constexpr float kLevel = 3.f;       // further up or down than this is another storey, or a bridge

struct Box
{
  float x = 0.f, y = 0.f, z = 0.f, heading = 0.f; // the middle; degrees, 0 north, 90 west
  float half = 2.6f, wide = 1.05f;                // half its length, half its width
};

inline void axes(float heading, float* fx, float* fy)
{
  const float a = heading * 0.01745329f;
  *fx = -std::sin(a), *fy = std::cos(a); // (its right is fy, -fx)
}

// How far apart two boxes are at least; below 0 they overlap.
inline float gap(const Box& a, const Box& b)
{
  float f[2][2];
  axes(a.heading, &f[0][0], &f[0][1]);
  axes(b.heading, &f[1][0], &f[1][1]);
  const float dx = b.x - a.x, dy = b.y - a.y;
  float most = -1e9f;
  for (int i = 0; i < 4; ++i)
  {
    const float* w = f[i / 2];
    const float ux = i % 2 ? w[1] : w[0], uy = i % 2 ? -w[0] : w[1];
    auto reach = [&](const Box& q, const float* d) {
      return q.half * std::fabs(d[0] * ux + d[1] * uy) + q.wide * std::fabs(d[1] * ux - d[0] * uy);
    };
    most = std::max(most, std::fabs(dx * ux + dy * uy) - reach(a, f[0]) - reach(b, f[1]));
  }
  return most;
}

// How far a point is from a box; 0 inside it.
inline float away(const Box& b, float x, float y)
{
  float fx, fy;
  axes(b.heading, &fx, &fy);
  const float dx = x - b.x, dy = y - b.y;
  const float l = std::max(0.f, std::fabs(dx * fx + dy * fy) - b.half), w = std::max(0.f, std::fabs(dx * fy - dy * fx) - b.wide);
  return std::sqrt(l * l + w * w);
}

// How far a point is from the line between two others.
inline float offLine(float x, float y, float ax, float ay, float bx, float by)
{
  const float dx = bx - ax, dy = by - ay, n = dx * dx + dy * dy;
  const float t = n > 0.f ? std::max(0.f, std::min(1.f, ((x - ax) * dx + (y - ay) * dy) / n)) : 0.f;
  return std::hypot(x - ax - dx * t, y - ay - dy * t);
}

// The ground under the four corners and the middle: a car stands on it without hanging over a step or a ditch.
inline bool level(float frontLeft, float frontRight, float backLeft, float backRight, float middle)
{
  const float front = (frontLeft + frontRight) * 0.5f, back = (backLeft + backRight) * 0.5f;
  return std::fabs(frontLeft - frontRight) < 0.45f && std::fabs(backLeft - backRight) < 0.45f &&
         std::fabs(front - back) < 1.7f && std::fabs((front + back) * 0.5f - middle) < 0.35f;
}

struct Room
{
  int people = 0, standing = 0; // in the way: all of them, and those who aren't walking on
  int cars = 0, parked = 0;
  bool solid = false;           // a wall, a tree, a post, a step
  bool unknown = false;         // the ground there isn't loaded: nobody can tell what's there
  bool fits() const { return !solid && !unknown && !standing && !parked; } // or will in a moment
  bool empty() const { return !solid && !unknown && !people && !cars; }
};
} // namespace roomrules
