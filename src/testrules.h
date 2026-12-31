#pragma once

// The plain rules of the test drive (testdrive.cpp): no game calls (tests in third-eye/tests).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace testrules
{
struct Piece
{
  uint32_t item = 0, slot = 0;
};

inline bool wears(const std::vector<Piece>& worn, uint32_t item)
{
  return std::any_of(worn.begin(), worn.end(), [item](const Piece& p) { return p.item == item; });
}

// How many of the pieces in NOTES are worn.
inline int same(const std::vector<Piece>& notes, const std::vector<Piece>& worn)
{
  return int(std::count_if(notes.begin(), notes.end(), [&](const Piece& p) { return wears(worn, p.item); }));
}

// What's worn and isn't in the notes: to be taken off, once the pieces of the notes are on.
inline std::vector<uint32_t> extra(const std::vector<Piece>& notes, const std::vector<Piece>& worn)
{
  std::vector<uint32_t> out;
  for (const Piece& p : worn)
    if (!wears(notes, p.item))
      out.push_back(p.item);
  return out;
}

// The one you stand at, of COUNT distances: -1, you're at none of them.
inline int stoodAt(const float* away, int count, float reach = 2.2f)
{
  int best = -1;
  for (int i = 0; i < count; ++i)
    if (away[i] <= reach && (best < 0 || away[i] < away[best]))
      best = i;
  return best;
}

// The heights over the car that cars and people are counted from, in metres.
constexpr float kHeights[] = {60.f, 120.f, 200.f, 300.f};
constexpr int kLegs = int(sizeof(kHeights) / sizeof(kHeights[0]));
constexpr double kClimb = 30.0; // seconds it gets to be there at the most
constexpr double kSettle = 4.0; // what was loaded for the last height is let go of by then
constexpr double kLook = 6.0;   // looking straight at the street, counting

inline bool there(float height, float wanted, double secs)
{
  return std::fabs(height - wanted) <= std::max(8.f, wanted * 0.12f) || secs > kClimb;
}

enum class Leg
{
  Climbing,
  Settling,
  Looking,
  Done
};
// Where it is in one height. SECS since it began; ARRIVED: when it got there (-1 not yet), in the same seconds.
inline Leg leg(double secs, double arrived)
{
  if (arrived < 0)
    return Leg::Climbing;
  const double at = secs - arrived;
  return at < kSettle ? Leg::Settling : at < kSettle + kLook ? Leg::Looking : Leg::Done;
}

struct Mean
{
  double sum = 0;
  int n = 0;
  void add(double v)
  {
    sum += v, ++n;
  }
  double value() const
  {
    return n ? sum / n : 0.0;
  }
};
} // namespace testrules
