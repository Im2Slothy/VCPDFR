// The field sobriety test and the breathalyzer: where the two stand, when what happens in the game's clips, where there's
// room for it, and what the driver gets wrong. Plain numbers and geometry, no game calls.
//
// The numbers were read off the game's own clips (scripted@non_interactive_events@vehicle@police_pulled_over@sobriety_test@
// walk_and_turn, one_leg_stand, breathalyzer_sober_g), made for an officer and a driver who lean on their car at both ends:
// only the middle of the driver's half is used here, on their feet. Places are seen from the driver.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "cuffing.h"

namespace sobrietyrules
{
using cuffing::At;

// ---- The officer's side of it ----
constexpr At kInFront = {-0.05f, 1.00f, 180.f}; // where they stand for all of it, facing the driver

// Ten places a second from FROM on; before and after it they stand still.
struct Path
{
  float from;
  const At* at;
  int count;
};
constexpr At kBackPath[] = {
    {-0.05f, 1.00f, 180.f}, {-0.05f, 1.01f, 180.f}, {-0.04f, 1.02f, 181.f}, {-0.04f, 1.04f, 181.f}, {-0.04f, 1.07f, 182.f},
    {-0.03f, 1.10f, 183.f}, {-0.03f, 1.13f, 184.f}, {-0.02f, 1.16f, 185.f}, {-0.02f, 1.19f, 186.f}, {-0.02f, 1.22f, 187.f},
    {-0.01f, 1.24f, 188.f}, {-0.01f, 1.26f, 188.f}, {-0.01f, 1.27f, 188.f}};
constexpr At kSidePath[] = {
    {-0.05f, 1.00f, 180.f}, {-0.04f, 1.00f, 179.f}, {-0.01f, 1.00f, 177.f}, {0.02f, 1.00f, 172.f}, {0.07f, 0.99f, 167.f},
    {0.13f, 0.99f, 161.f},  {0.19f, 0.98f, 154.f},  {0.26f, 0.98f, 147.f},  {0.33f, 0.97f, 139.f}, {0.40f, 0.97f, 131.f},
    {0.47f, 0.96f, 124.f},  {0.53f, 0.95f, 117.f},  {0.59f, 0.95f, 110.f},  {0.64f, 0.94f, 105.f}, {0.69f, 0.94f, 100.f},
    {0.71f, 0.94f, 97.f},   {0.73f, 0.94f, 96.f}};
constexpr Path kStand = {0.f, &kInFront, 1};
constexpr Path kStepBack = {3.1f, kBackPath, int(sizeof(kBackPath) / sizeof(At))};   // (the walk)
constexpr Path kStepAside = {2.7f, kSidePath, int(sizeof(kSidePath) / sizeof(At))};  // (one leg: shown from the side)

inline At along(const Path& p, float t)
{
  const float k = std::max(0.f, (t - p.from) * 10.f);
  const int i = int(k);
  if (i >= p.count - 1)
    return p.at[p.count - 1];
  const float f = k - float(i);
  const At &a = p.at[i], &b = p.at[i + 1];
  return {a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, cuffing::turn(a.yaw + cuffing::turn(b.yaw - a.yaw) * f)};
}

// ---- The clips, in seconds of theirs ----
constexpr float kWalkFull = 28.333f, kLegFull = 23.333f, kBreathFull = 18.667f;
// The breathalyzer: out of the belt, held up to their mouth, read, put back.
constexpr float kBreathFrom = 0.8f, kBreathTo = 17.2f, kDeviceOut = 1.5f, kDeviceIn = 16.6f, kBreathRead = 13.6f;
constexpr float kBlowFrom = 3.7f, kBlowTo = 11.7f;
// The eyes: the same raised hand with a pen in it, played slower, and moved from side to side.
constexpr float kEyesFrom = 3.4f, kEyesTo = 11.5f, kEyesRate = 0.6f, kPenOut = 3.8f, kPenIn = 11.3f;
constexpr float kHeldFrom = 5.f, kHeldTo = 11.2f; // the hand is up all that time
constexpr float kFollowFrom = 4.2f, kFollowTo = 11.4f;
// Told how to walk, then they walk: nine steps, a turn, nine steps back.
constexpr float kTellFrom = 1.6f, kTellTo = 8.f, kWalkFrom = 7.7f, kWalkTo = 24.9f, kTurnAt = 16.f;
// Shown how to stand on one leg, then they do.
constexpr float kShowFrom = 2.3f, kShowTo = 9.9f, kLegFrom = 9.7f, kLegTo = 19.4f, kLegUp = 11.f, kLegAgain = 10.f;
// Where the walk goes, from where they stood: to their left, half a metre ahead of them.
constexpr At kLineEnd = {-2.5f, 0.55f, 90.f};

// How far the officer turns for the pen to go from side to side: twice there and back, and still at both ends.
inline float sweep(float t)
{
  if (t <= kHeldFrom || t >= kHeldTo)
    return 0.f;
  return 14.f * std::sin(6.2831853f * 2.f * (t - kHeldFrom) / (kHeldTo - kHeldFrom));
}

// ---- What they get wrong ----
// The clues officers count: six in the eyes, eight in the walk, four on one leg.
struct Clues
{
  int eyes = 0, walk = 0, leg = 0;
  bool walked = true; // (no room for the walk: it isn't counted)
};
constexpr int kEyesMost = 6, kWalkMost = 8, kLegMost = 4;
constexpr int kEyesFail = 4, kWalkFail = 2, kLegFail = 2;

enum class Result
{
  None,
  Passed,
  Unclear,
  Failed,
  Refused
};

inline uint64_t next(uint64_t& s)
{
  s += 0x9E3779B97F4A7C15ull;
  uint64_t z = s;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
inline int roll(uint64_t& s, int lo, int hi)
{
  return lo + int(next(s) % uint64_t(hi - lo + 1));
}

// Always the same for the same person: asking again changes nothing. Over the limit they always fail; sober, they never do.
inline Clues clues(float bac, bool nervous, uint64_t seed, bool walked)
{
  uint64_t s = seed ^ 0x50BE12ull;
  Clues c;
  c.walked = walked;
  const int slip = roll(s, 0, 99), slip2 = roll(s, 0, 99);
  if (bac < 0.02f)
  {
    c.walk = nervous && slip < 40 ? 1 : 0; // (nerves)
    c.leg = nervous && slip2 < 25 ? 1 : 0;
  }
  else if (bac < 0.05f)
  {
    c.eyes = roll(s, 0, 1) * 2;
    c.walk = roll(s, 0, 1);
    c.leg = slip2 < 30 ? 1 : 0;
  }
  else if (bac < 0.08f)
  {
    c.eyes = roll(s, 1, 2) * 2;
    c.walk = roll(s, 1, 2);
    c.leg = roll(s, 0, 2);
  }
  else if (bac < 0.12f)
  {
    c.eyes = roll(s, 4, 6);
    c.walk = roll(s, 2, 4);
    c.leg = roll(s, 2, 3);
  }
  else
  {
    c.eyes = kEyesMost;
    c.walk = roll(s, bac < 0.17f ? 3 : 5, bac < 0.17f ? 6 : kWalkMost);
    c.leg = roll(s, bac < 0.17f ? 2 : 3, kLegMost);
  }
  if (!walked)
    c.walk = 0;
  return c;
}

inline Result verdict(const Clues& c)
{
  const int failed = (c.eyes >= kEyesFail ? 1 : 0) + (c.walked && c.walk >= kWalkFail ? 1 : 0) + (c.leg >= kLegFail ? 1 : 0);
  return failed >= 2 ? Result::Failed : failed == 1 ? Result::Unclear : Result::Passed;
}

// Whether they go along with it (attitude: 0 calm, 1 nervous, 2 hostile). They may say no; that stands.
inline bool refuses(int attitude, float bac, uint64_t seed)
{
  uint64_t s = seed ^ 0x4EF05Eull;
  const bool drunk = bac >= 0.08f;
  const int odds = attitude >= 2 ? (drunk ? 45 : 30) : attitude == 1 ? (drunk ? 12 : 3) : (drunk ? 5 : 0);
  return roll(s, 0, 99) < odds;
}

// How drunk they look on their feet, as the game counts it (0 not at all, 1 the most).
inline float sway(float bac)
{
  return bac < 0.08f ? 0.f : bac < 0.12f ? 0.5f : bac < 0.17f ? 0.75f : 1.f;
}

// When in the walk they lose the line (0: they don't), and when the foot comes down.
inline float losesLineAt(const Clues& c, uint64_t seed)
{
  uint64_t s = seed ^ 0x11E0FFull;
  const float k = float(roll(s, 0, 100)) / 100.f;
  return !c.walked || c.walk < kWalkFail ? 0.f : c.walk >= 5 ? 10.2f + k : 11.6f + 2.4f * k;
}
inline float footDownAt(const Clues& c, uint64_t seed)
{
  uint64_t s = seed ^ 0xF007ull;
  return c.leg < kLegFail ? 0.f : kLegUp + 1.2f + 1.4f * float(roll(s, 0, 100)) / 100.f;
}

// ---- Room for it ----
// Places on the map: x east, y north, yaw the heading.
struct Box // a car: AT its middle and heading, and how far it reaches in its own directions
{
  At at;
  float x0, x1, y0, y1;
};
struct Road // the nearest one: a line through AT, and how far from it the car they were stopped in stands
{
  bool known = false;
  At at;
  float car = 0.f;
};

inline float fromRoad(const Road& r, float x, float y)
{
  const float a = r.at.yaw * 0.01745329f; // (heading 0 is north: along (-sin, cos))
  return std::fabs((x - r.at.x) * std::cos(a) + (y - r.at.y) * std::sin(a));
}

inline bool inside(const Box& b, float x, float y, float margin)
{
  const At p = cuffing::into(b.at, {x, y, 0.f});
  return p.x > b.x0 - margin && p.x < b.x1 + margin && p.y > b.y0 - margin && p.y < b.y1 + margin;
}

// The ground the two need, seen from the driver: a strip to their left for the walk, else only where they stand.
struct Strip
{
  float x0, x1, y0, y1;
};
constexpr Strip kLine = {-3.0f, 0.9f, -0.2f, 1.7f}, kSpot = {-0.5f, 0.9f, -0.2f, 1.5f};

inline bool clear(const At& driver, const Strip& s, const std::vector<Box>& cars)
{
  const int nx = std::max(2, int(std::ceil((s.x1 - s.x0) / 0.5f)) + 1), ny = std::max(2, int(std::ceil((s.y1 - s.y0) / 0.5f)) + 1);
  for (int i = 0; i < nx; ++i)
    for (int j = 0; j < ny; ++j)
    {
      const At p = cuffing::onto(driver, {s.x0 + (s.x1 - s.x0) * float(i) / float(nx - 1), s.y0 + (s.y1 - s.y0) * float(j) / float(ny - 1), 0.f});
      for (const Box& b : cars)
        if (inside(b, p.x, p.y, 0.25f))
          return false;
    }
  return true;
}

struct Place
{
  At at;     // where the driver stands, and faces
  bool line; // there's room for the walk
  float cost;
};

// Places to do it, the best first: near where they are now, off the road (no nearer to its middle than their car, which is
// how the side away from the traffic wins), the line along the road. THEIRS: the car they were stopped in (or null).
inline std::vector<Place> places(const At& now, const Box* theirs, const std::vector<Box>& cars, const Road& road)
{
  std::vector<At> spots = {now};
  for (int i = 0; i < 8; ++i)
    for (const float off : {1.5f, 3.f})
      spots.push_back(cuffing::onto(now, {off * std::cos(float(i) * 0.7853982f), off * std::sin(float(i) * 0.7853982f), 0.f}));
  if (theirs)
  {
    const Box& b = *theirs;
    for (const float side : {b.x1 + 1.f, b.x1 + 2.f, b.x0 - 1.f})
      for (const float y : {b.y0 + 0.5f, 0.f, b.y1 - 0.5f})
        spots.push_back(cuffing::onto(b.at, {side, y, 0.f}));
    for (const float x : {-1.2f, 0.f, 1.2f, 2.4f})
      spots.push_back(cuffing::onto(b.at, {x, b.y0 - 1.3f, 0.f}));
  }
  std::vector<Place> out;
  for (const bool line : {true, false})
  {
    for (const At& s : spots)
      for (int k = 0; k < 16; ++k)
      {
        const At d = {s.x, s.y, cuffing::turn((theirs ? theirs->at.yaw : road.known ? road.at.yaw : now.yaw) + 22.5f * float(k))};
        const Strip& strip = line ? kLine : kSpot;
        if (!clear(d, strip, cars))
          continue;
        float cost = 0.3f * std::hypot(d.x - now.x, d.y - now.y);
        if (road.known)
        {
          const float limit = road.car > 0.f ? road.car + 0.8f : 6.f;
          for (const float x : {strip.x0, 0.f, strip.x1})
            for (const float y : {0.f, 1.2f})
            {
              const At p = cuffing::onto(d, {x, y, 0.f});
              cost += 0.4f * std::max(0.f, limit - fromRoad(road, p.x, p.y));
            }
          cost += 0.6f * std::fabs(std::cos((d.yaw - road.at.yaw) * 0.01745329f)); // (the line runs to their side)
        }
        else
          cost += 0.1f * std::fabs(cuffing::turn(d.yaw - now.yaw)) / 90.f;
        out.push_back({d, line, cost});
      }
    if (!out.empty())
      break; // (only without the walk when there's no room for it anywhere)
  }
  std::stable_sort(out.begin(), out.end(), [](const Place& a, const Place& b) { return a.cost < b.cost; });
  return out;
}
} // namespace sobrietyrules
