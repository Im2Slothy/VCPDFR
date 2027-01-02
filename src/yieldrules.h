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

// ---- Past a stop ----
// A car coming up behind the one you pulled over (or your parked cruiser) in the same lane: round it when there's room on
// the left, else it waits a car's length back. Left to the game they squeeze by and push it.
constexpr float kPassSide = 3.5f; // metres to the left of where they drove
constexpr float kPassGap = 9.f;   // ... begun at least this far before it, or they'd cut across its corner
constexpr float kPassOn = 8.f;    // ... and back in this far past it

enum class Past
{
  No,   // not in the way
  Ease, // in the next lane, or still a way off: slowly
  Round,
  Hold
};

// ALONG, ACROSS: where the stopped car lies, as the coming one sees it. ROOM: the way round on the left is free.
inline Past past(float along, float across, float speed, bool room)
{
  if (along <= 0.f || along > 14.f + speed * 2.f || std::fabs(across) > 5.f)
    return Past::No;
  if (std::fabs(across) > 2.3f)
    return Past::Ease;
  if (room && along > kPassGap)
    return Past::Round;
  return along < 10.f + speed * 0.8f ? Past::Hold : Past::Ease;
}

// In the lane beside it: kept in that lane until they're past, this far from the stopped car's middle. (Somebody who wants
// the lane the stop is in, for an exit, steers right into it otherwise.) ALIGNED: they drive the way it's parked.
constexpr float kBesideGap = 3.6f;
inline bool beside(float along, float across, float speed, bool aligned)
{
  return aligned && along > 0.f && along < 12.f + speed * 1.2f && std::fabs(across) > 2.3f && std::fabs(across) <= 4.8f;
}

// Something at ALONG, ACROSS (as the coming car sees it, moving its way at SPEED, below 0: against it) is in the way round
// that ends TO metres on. A person needs more room than a car's side.
inline bool blocksRound(float along, float across, float speed, float to, bool person)
{
  const float front = speed < -1.f ? to + 45.f : to + 4.f; // (coming the other way: they're here before you're back in)
  const float behind = speed > 2.f ? -18.f : -5.f;         // (overtaking already)
  return along > behind && along < front && across < (person ? -0.9f : -1.4f) && across > -kPassSide - (person ? 1.8f : 2.2f);
}

// The way over: how fast, OVER being the metres to the right it has made and OWN its speed.
inline float pace(float over, float own)
{
  return over > kOver - 0.5f ? 0.f : std::max(3.5f, std::min(own, 9.f));
}
} // namespace yieldrules
