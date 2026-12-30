#pragma once

// A driver on the way to the side of the road, from the moment they're told until they stand clear of the lanes: look for
// a place (pullrules.h), drive there by the game's own route, take over for the last stretch (over at an angle, straight
// again), stop, look where the car stands, and move over again if it's still in a lane. No game calls: pullover.cpp
// carries the orders out.

#include "pathdrive.h"
#include "pullrules.h"

namespace pullride
{
using namespace pullrules;

enum class Do
{
  Nothing,
  Cruise,  // drive on as they do, at SPEED
  Route,   // by the game's route to X, Y, Z
  Steer,   // straight at X, Y, Z
  Brake,
  Ready,   // a place is found; waits for go()
  Parked,  // stands, and that's it
  NoPlace
};
struct Cmd
{
  Do what = Do::Nothing;
  float x = 0.f, y = 0.f, z = 0.f, speed = 0.f;
};
struct Ride
{
  enum Phase
  {
    Off,
    Looking,
    Waiting, // found, not told to go yet
    Road,
    In,
    Settle
  } phase = Off;
  Search search;
  Slot slot;
  Stand stand; // how it stood the last time it was looked at
  Size size;
  std::vector<pathdrive::Point> way;
  pathdrive::State state;
  pathdrive::Order order;
  bool strict = false, hold = false, routed = false, judged = false;
  float pace = 8.f, limit = 260.f, first = 0.f, left = 0.f, bestLeft = 0.f;
  int tries = 0;
  double began = 0, since = 0, stoodSince = 0, stillSince = 0;
  const char* news = nullptr; // something worth a line in the log
};
constexpr int kTries = 3;
constexpr float kNear = 45.f;     // moving over again: no further than this
constexpr double kLongest = 45.0; // then they stop where they are (not on the way to a better place: that may be far)

// Standing cars beside the way in aren't traffic to wait behind: only those that are really on it.
inline std::vector<pathdrive::Body> onTheWay(const Ride& r, const std::vector<pathdrive::Body>& all)
{
  std::vector<pathdrive::Body> some;
  for (const pathdrive::Body& b : all)
  {
    bool on = b.person || b.speed > 0.4f;
    roomrules::Box o;
    o.x = b.x, o.y = b.y, o.heading = headingOf(b.fx, b.fy), o.half = b.half, o.wide = 0.95f;
    for (size_t i = 1; !on && i + 1 < r.way.size(); ++i)
    {
      const auto &a = r.way[i - 1], &c = r.way[i + 1];
      if (std::hypot(r.way[i].x - b.x, r.way[i].y - b.y) > b.half + r.size.half + 2.f)
        continue;
      roomrules::Box q;
      q.x = r.way[i].x, q.y = r.way[i].y, q.heading = headingOf(c.x - a.x, c.y - a.y), q.half = r.size.half, q.wide = r.size.wide;
      on = roomrules::gap(q, o) < 0.12f;
    }
    if (on)
      some.push_back(b);
  }
  return some;
}

inline void look(Ride& r, const pathdrive::Car& c, double now)
{
  Ask a;
  a.from = {c.x, c.y, c.z}, a.fx = c.fx, a.fy = c.fy, a.speed = c.speed;
  a.size = r.size, a.strict = r.strict, a.first = r.first, a.limit = r.limit;
  if (r.judged && !r.strict)
    a.better = r.stand.clear + 0.4f;
  if (r.strict)
    a.grade = r.stand.grade, a.clear = r.stand.clear;
  r.search.begin(a);
  r.phase = Ride::Looking;
  r.since = now;
}
// HOLD: only look, and go once go() is called (they have to be told first).
inline void begin(Ride& r, const pathdrive::Car& c, const Size& size, bool strict, bool hold, float pace, float first, float limit,
                  const Stand* now_, double now)
{
  r = Ride{};
  r.size = size, r.strict = strict, r.hold = hold, r.pace = pace, r.first = first, r.limit = limit;
  if (now_)
    r.stand = *now_;
  r.began = now;
  look(r, c, now);
}
inline void go(Ride& r, double now)
{
  r.hold = false;
  if (r.phase == Ride::Waiting)
    r.phase = Ride::Road, r.since = r.stoodSince = now, r.routed = false, r.bestLeft = 1e9f;
}
inline bool busy(const Ride& r) { return r.phase != Ride::Off && r.phase != Ride::Waiting; }

inline Cmd step(Ride& r, World& w, const pathdrive::Car& c, const std::vector<pathdrive::Body>& bodies, double now, float dt)
{
  Cmd o;
  auto again = [&](const char* why) {
    r.news = why;
    ++r.tries;
    r.first = 0.f;
    r.hold = false;
    look(r, c, now);
  };
  auto late = [&] { return !r.strict && now - r.began > kLongest; };
  auto settle = [&] { r.phase = Ride::Settle, r.since = now, r.stillSince = now, o.what = Do::Brake; };
  switch (r.phase)
  {
  case Ride::Off:
  case Ride::Waiting:
    return o;
  case Ride::Looking:
    if (!r.search.step(w))
    {
      if (!r.hold)
        o.what = r.tries ? Do::Brake : Do::Cruise, o.speed = std::max(4.f, r.pace);
      return o;
    }
    if (!r.search.found)
    {
      const bool had = r.tries > 0;
      r.phase = Ride::Off;
      r.news = "nowhere to go";
      o.what = had ? Do::Parked : Do::NoPlace;
      return o;
    }
    r.slot = r.search.best;
    r.news = "a place";
    r.phase = Ride::Waiting;
    if (r.hold)
    {
      o.what = Do::Ready;
      return o;
    }
    go(r, now);
    break;
  default: break;
  }

  if (r.phase == Ride::Road)
  {
    const Slot& s = r.slot;
    const float ox = c.x - s.at.x, oy = c.y - s.at.y;
    const float before = -(ox * s.dx + oy * s.dy), right = ox * s.dy - oy * s.dx, off = std::hypot(ox, oy);
    r.left = off;
    r.bestLeft = std::min(r.bestLeft, off);
    if (c.speed > 1.f)
      r.stoodSince = now;
    const bool stands = now - r.stoodSince > 5.0;
    const float over = std::fabs(right);
    // The last stretch: near enough, on the road that leads to it, and straight from here.
    const float take = std::max(std::max(stands ? 60.f : 24.f, 1.6f * c.speed + 4.5f * over + 12.f), c.speed * c.speed / 5.f + 4.5f * over + 6.f);
    std::vector<P> in;
    if (before <= std::min(take, std::max(22.f, s.straight + 4.f)) && wayIn(s, {c.x, c.y, c.z}, c.fx, c.fy, &in))
    {
      r.way.clear();
      for (const P& p : in)
        r.way.push_back({p.x, p.y, p.z});
      r.state = pathdrive::State{};
      r.phase = Ride::In;
      r.since = r.stoodSince = now;
    }
    else if (off < 5.f && c.speed < 1.f) // (a lot: any way round)
    {
      settle();
      return o;
    }
    else if (r.tries < kTries && ((before < 4.f && off < 16.f && c.fx * s.dx + c.fy * s.dy > 0.6f) || off > r.bestLeft + 70.f))
    {
      again("drove past the place");
      o.what = Do::Cruise, o.speed = 5.f;
      return o;
    }
    else if (now - r.since > (r.strict ? 30.0 + double(s.along) / 3.0 : 10.0 + double(s.along) / 4.0) || (!r.strict && now - r.stoodSince > 7.0) || late())
    {
      // (Behind others at a light: over to the right from where they are.)
      if (r.tries < kTries && !late())
        r.limit = r.strict ? r.limit : kNear, again(c.speed < 1.f ? "held up on the way" : "takes too long");
      else
        settle();
      return o;
    }
    else
    {
      if (!r.routed)
      {
        r.routed = true;
        o.what = Do::Route;
        // Beside the place, in their lane, and a little on: they shouldn't slow down for the end of the route.
        const float on = s.turn ? 3.f : 16.f, q = s.laneX;
        o.x = s.at.x + s.dx * on + s.dy * q, o.y = s.at.y + s.dy * on - s.dx * q, o.z = s.at.z;
        o.speed = r.pace;
      }
      return o;
    }
  }
  if (r.phase == Ride::In)
  {
    pathdrive::Want want;
    want.top = std::min(r.pace, 9.f);
    want.gap = kTail;
    want.grip = 1.8f;
    want.lead = 5.f;
    const pathdrive::Point& e = r.way.back();
    r.order = pathdrive::plan(r.state, r.way, 1, e.x, e.y, e.z, c, onTheWay(r, bodies), want, dt);
    if (c.speed > 0.5f || (r.order.on && r.order.speed < 0.5f && r.order.left > 1.f && now - r.since < 20.0))
      r.stoodSince = now;
    r.left = std::hypot(c.x - r.slot.at.x, c.y - r.slot.at.y);
    if (!r.order.on)
    {
      if (r.tries < kTries)
      {
        again("off the way in");
        o.what = Do::Brake;
      }
      else
        settle();
      return o;
    }
    if (r.order.left > 4.f && now - r.stoodSince > 5.0 && r.tries < kTries && !late())
    {
      again("held up on the way in");
      o.what = Do::Brake;
      return o;
    }
    if (r.order.left < 0.5f || now - r.stoodSince > 5.0 || now - r.since > 40.0)
    {
      settle();
      return o;
    }
    o.what = r.order.speed < 0.5f ? Do::Brake : Do::Steer;
    o.x = r.order.x, o.y = r.order.y, o.z = r.order.z, o.speed = r.order.speed;
    return o;
  }
  if (r.phase == Ride::Settle)
  {
    o.what = Do::Brake;
    if (c.speed > 0.25f && now - r.since < 8.0)
    {
      r.stillSince = now;
      return o;
    }
    if (now - r.stillSince < 0.6)
      return o;
    r.stand = judge(w, {c.x, c.y, c.z}, c.fx, c.fy, r.size);
    r.judged = true;
    if (r.tries < kTries && now - r.began < (r.strict ? 150.0 : kLongest) && !settled(r.stand))
    {
      r.limit = kNear;
      const bool strict = r.strict;
      r.strict = false; // (anywhere that is off the lane)
      again("still in the lane");
      r.strict = strict;
      return o;
    }
    r.phase = Ride::Off;
    r.news = "parked";
    o.what = Do::Parked;
  }
  return o;
}
} // namespace pullride
