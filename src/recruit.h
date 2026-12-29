#pragma once

// Backup that is there already: which of the game's own police cars joins you when you call for a unit, and when one
// is made out of sight instead (backup.cpp). The one that would really be there first comes; a real one is let off a
// few seconds, since it's there anyway. No game calls here, so it can be tested outside the game.

#include <algorithm>
#include <cmath>
#include <vector>

namespace recruit
{
// One of the game's police cars on patrol.
struct Local
{
  float away = 0.f;      // m as the crow flies to where it's needed
  float height = 0.f;    // m above or below that place
  float off = 0.f;       // degrees between the way it faces and the way there
  int officers = 1;
  bool standing = false; // parked, or waiting somewhere
  float ahead = 0.f;     // a chase by car: m along the way the suspect drives (negative: behind them)
};

struct Need
{
  bool code3 = false;
  bool chase = false;       // after a suspect in a car
  float suspectSpeed = 0.f; // m/s, of that car
  int people = 0;           // to be seen to where you are: with two or more, a lone officer is second choice
};

constexpr float kWinding = 1.35f; // road for every metre as the crow flies
constexpr float kMadeAway = 140.f; // where made units come in, about the middle of it
constexpr float kNever = 1e6f;

inline float pace(const Need& n) { return n.code3 ? 15.f : 10.f; } // m/s through town, stops and corners included

// The furthest off one is looked for at all.
inline float farthest(const Need& n) { return n.chase ? 350.f : n.code3 ? 400.f : 280.f; }

inline float roadTo(const Local& l)
{
  // Well above or below: on a bridge or a flyover, and the way down is a long one.
  const float h = std::fabs(l.height);
  return l.away * kWinding + (h > 8.f ? 120.f + h : 0.f);
}

// Seconds until it's there: told, turned round, driven. A chase: until it is behind the suspect.
inline float seconds(const Local& l, const Need& n)
{
  const float told = 3.f + (l.standing ? 3.f : 0.f);
  if (n.chase)
  {
    if (l.ahead > 0.f) // they drive towards it: it waits for them to come by
      return told + roadTo(l) / std::max(8.f, n.suspectSpeed);
    const float gain = 32.f - n.suspectSpeed; // what it wins on them every second
    return gain < 4.f ? kNever : told + roadTo(l) / gain;
  }
  return told + (l.off > 110.f ? 7.f : l.off > 60.f ? 3.f : 0.f) + roadTo(l) / pace(n);
}

// The same for a unit made out of sight (its car is built first).
inline float madeSeconds(const Need& n)
{
  return n.chase ? 12.f : 4.f + kMadeAway * kWinding / pace(n);
}

inline float grace(const Need& n) { return n.chase ? 10.f : n.code3 ? 15.f : 10.f; }

// Seconds, with a lone officer counted as a little later than two.
inline float score(const Local& l, const Need& n)
{
  return seconds(l, n) + (l.officers >= 2 ? 0.f : n.people >= 2 ? 12.f : 3.f);
}

inline bool worthIt(const Local& l, const Need& n)
{
  return l.officers > 0 && l.away <= farthest(n) && score(l, n) <= madeSeconds(n) + grace(n);
}

// The best first, WANT at most: their places in ALL. Whoever is still missing is made.
inline std::vector<int> choose(const std::vector<Local>& all, const Need& n, int want)
{
  std::vector<int> out;
  for (int i = 0; i < int(all.size()); ++i)
    if (worthIt(all[size_t(i)], n))
      out.push_back(i);
  std::stable_sort(out.begin(), out.end(),
                   [&](int a, int b) { return score(all[size_t(a)], n) < score(all[size_t(b)], n); });
  if (int(out.size()) > std::max(0, want))
    out.resize(size_t(std::max(0, want)));
  return out;
}

// One on its way that isn't getting nearer. TRUE: a unit is made in its place once that has gone on too long. FALSE: it
// is close by and is helped along out of your sight, once, as made units are.
inline bool giveUp(float away, int helped) { return away > 130.f || helped >= 1; }
// Seconds without getting nearer: a car on patrol may have to turn round first, and waits at lights on Code 2.
inline bool tooLong(double idle, bool code3) { return idle > (code3 ? 20.0 : 30.0); }

// ---- Looking further than the game's list ----
// The game tells which vehicles are near a person, about 60 m round them. Asked for you alone that is not even the
// next corner; asked for one driver after the other it reaches as far as there's traffic.
struct Dot
{
  float x = 0.f, y = 0.f;
};

inline float apart(Dot a, Dot b) { return std::hypot(a.x - b.x, a.y - b.y); }

// Whose list to ask for next: the driver furthest from every place LOOKED from, at least GAP from all of them and
// within WITHIN of CENTRE. -1 when nobody would add anything.
inline int nextLook(const std::vector<Dot>& drivers, const std::vector<Dot>& looked, Dot centre, float within, float gap)
{
  int best = -1;
  float bestD = gap;
  for (int i = 0; i < int(drivers.size()); ++i)
  {
    if (apart(drivers[size_t(i)], centre) > within)
      continue;
    float d = 1e9f;
    for (const Dot& l : looked)
      d = std::min(d, apart(drivers[size_t(i)], l));
    if (d >= bestD)
      bestD = d, best = i;
  }
  return best;
}
} // namespace recruit
