#pragma once

// "Copy my car": the stopped car makes every move your patrol car makes, at the same moment. Where a perfect copy would
// be is worked out every frame (your moves since it began, laid out from where it stood), and it is given your speed,
// your slide and your turn, with a little more or less to stay on that spot. Before that it pulls out in front of you and
// lines up with your car: started from beside your line, it would drive beside the road all the way. Nothing of the game
// in here (mimic.cpp asks the game), so it can be tried without it.

#include "roomrules.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace mimicrules
{
constexpr float kBrakes = 8.f;    // m/s2: how late it brakes for what is in its way
constexpr float kCarGap = 0.25f;  // metres left to a car or a wall
constexpr float kManGap = 0.8f;   // and to somebody on foot
constexpr float kLost = 4.f;      // further than this off its spot it copies on from where it is
constexpr float kTightest = 5.5f; // metres: the tightest turn when it pulls out
constexpr float kPullOut = 3.8f;  // m/s when it does

inline float wrap(float d)
{
  d = std::fmod(d, 360.f);
  return d > 180.f ? d - 360.f : d < -180.f ? d + 360.f : d;
}

struct Pose
{
  float x = 0.f, y = 0.f, heading = 0.f; // degrees, 0 north, 90 west
};
// How a car moves, seen from its own seat: m/s forward and to its right, degrees a second to the left.
struct Moves
{
  float ahead = 0.f, side = 0.f, turn = 0.f;
};
struct State
{
  bool begun = false;
  Pose you, they;        // where both stood when it began (or when it had to begin again)
  float pushing = 0.f;   // seconds it has been driven at something that doesn't give
  float stuckFor = 0.f;  // seconds it still leaves that be
  int stuckWay = 0;      // the way it was going then
  int again = 0;         // how often it began again
  // Lined up with you (after pulling out): it comes back onto your line after a corner, once you drive straight.
  bool lined = false;
  float room = 8.f;      // metres between the middles of the two cars it needs in front of you
  float straight = 0.f;  // seconds you've been driving straight
  float aim = 0.f;       // degrees to the left it is steered to get back in line
};
struct Order
{
  Moves go;
  float off = 0.f, turnOff = 0.f; // metres and degrees from a perfect copy
  bool held = false;              // something is in its way
  bool stands = true;             // nothing to do: the brakes hold it
  bool slows = false;             // pulling out: it brakes
};

inline float limit(float v, float most) { return std::max(-most, std::min(most, v)); }

// Another car, with the way it moves (m/s); somebody on foot: a point.
struct Other
{
  roomrules::Box box;
  float vx = 0.f, vy = 0.f;
};

// How far the car gets along a way before it would touch something. NEXT(metres): where it is then. SPEED: how fast it
// gets there. MAN: it's a person.
template <typename Next>
inline float freeAlong(const Pose& p, float half, float wide, float speed, bool back, const std::vector<Other>& cars,
                       const std::vector<Pose>& people, float upTo, Next next, bool* man)
{
  constexpr float kStep = 0.4f;
  roomrules::Box now;
  now.x = p.x, now.y = p.y, now.heading = p.heading, now.half = half, now.wide = wide;
  for (float gone = 0.f; gone < upTo; gone += kStep)
  {
    const Pose q = next(gone + kStep);
    float fx, fy;
    roomrules::axes(q.heading, &fx, &fy);
    roomrules::Box b = now;
    b.x = q.x, b.y = q.y, b.heading = q.heading;
    const float t = (gone + kStep) / speed, s = back ? -1.f : 1.f;
    auto toward = [&](float x, float y) { return ((x - p.x) * fx + (y - p.y) * fy) * s > 0.f; };
    for (const Other& o : cars)
    {
      roomrules::Box c = o.box;
      const float before = roomrules::gap(now, c);
      c.x += o.vx * t, c.y += o.vy * t;
      // (Something it stands right beside already is only in the way when it would get nearer still.)
      if (toward(c.x, c.y) && roomrules::gap(b, c) < std::min(kCarGap, before - 0.02f))
        return gone;
    }
    for (const Pose& c : people)
      if (toward(c.x, c.y) && roomrules::away(b, c.x, c.y) < std::max(0.05f, std::min(kManGap, roomrules::away(now, c.x, c.y) - 0.02f)))
      {
        if (man)
          *man = true;
        return gone;
      }
  }
  return upTo;
}

// The same along the arc it is on. GO: how it moves.
inline float freeWay(const Pose& p, float half, float wide, const Moves& go, const std::vector<Other>& cars,
                     const std::vector<Pose>& people, float upTo, bool* man = nullptr)
{
  const float speed = std::max(0.5f, std::fabs(go.ahead)), s = go.ahead < 0.f ? -1.f : 1.f, turn = limit(go.turn / speed, 25.f);
  Pose q = p;
  float at = 0.f;
  return freeAlong(p, half, wide, speed, s < 0.f, cars, people, upTo, [&](float to) {
    float fx, fy;
    roomrules::axes(q.heading, &fx, &fy);
    q.x += fx * s * (to - at), q.y += fy * s * (to - at), q.heading += turn * (to - at);
    at = to;
    return q;
  }, man);
}

// How far ahead there is any need to look at this speed.
inline float lookOut(float speed) { return 2.f + speed * speed / (2.f * kBrakes) + std::fabs(speed) * 0.15f; }

// What it has to do to be at WANT, a spot that moves like M (seen from WANT's own seat). FAST: how fast that is.
inline Moves follow(const Pose& want, const Moves& m, const Pose& they, float fast, float* off, float* turnOff)
{
  const float ex = want.x - they.x, ey = want.y - they.y;
  *turnOff = wrap(want.heading - they.heading);
  *off = std::hypot(ex, ey);
  const float a = *turnOff * 0.01745329f, c = std::cos(a), n = std::sin(a);
  Moves go;
  go.ahead = m.ahead * c + m.side * n;
  go.side = m.side * c - m.ahead * n;
  go.turn = m.turn + limit(*turnOff * 5.f, 60.f * std::min(1.f, fast / 1.5f));
  if (*off > kLost)
    return go;
  // Back onto its spot: quickly, but never sideways or on the spot while you stand.
  float fx, fy;
  roomrules::axes(they.heading, &fx, &fy);
  const float back = ex * fx + ey * fy, over = ex * fy - ey * fx;
  if (fast > 0.1f || std::fabs(back) > 0.06f)
    go.ahead += limit(back * 5.f, 0.6f + fast * 0.35f);
  go.side += limit(over * 4.f, fast * 0.3f);
  return go;
}

// It brakes as late as it can for what is FREE metres on. TRUE: it has to.
inline bool brakeFor(Moves* go, float free)
{
  const float most = free <= 0.05f ? 0.f : std::sqrt(2.f * kBrakes * free);
  if (std::fabs(go->ahead) <= most)
    return false;
  const float k = most / std::fabs(go->ahead);
  go->ahead *= k, go->side *= k, go->turn *= k;
  return true;
}

// Where somebody is, seen from another car: metres ahead and to its right.
inline void seenFrom(const Pose& car, const Pose& p, float* ahead, float* right)
{
  float fx, fy;
  roomrules::axes(car.heading, &fx, &fy);
  const float dx = p.x - car.x, dy = p.y - car.y;
  *ahead = dx * fx + dy * fy, *right = dx * fy - dy * fx;
}

// ---- Pulling out in front of you ----
// The way onto your line: straight on until it is past your bumper, then over in one smooth curve, as short as a car can.
struct Line
{
  Pose you;                // your car when this way was worked out
  float from = 0.f;        // where they were, seen from it: metres ahead,
  float right = 0.f;       // to its right,
  float slope = 0.f;       // and to its right for every metre ahead
  float first = 0.f;       // metres straight on
  float over = 0.f;        // metres of the curve
  float at = 0.f;          // how far along they are
  float speed = 0.f, waits = 0.f, stuck = 0.f;
  float past = 6.f;        // metres between the middles of the two cars before it may come over
  bool on = false;
  float length() const { return first + over; }
  float side(float x, float* lean) const
  {
    if (x <= first)
      return *lean = slope, right + slope * x;
    const float r = right + slope * first, t = std::min(1.f, (x - first) / over);
    *lean = r * (6.f * t * t - 6.f * t) / over + slope * (3.f * t * t - 4.f * t + 1.f);
    return r * (2.f * t * t * t - 3.f * t * t + 1.f) + over * slope * (t * t * t - 2.f * t * t + t);
  }
  Pose pose(float x) const
  {
    float lean, fx, fy;
    const float r = side(std::min(x, length()), &lean);
    roomrules::axes(you.heading, &fx, &fy);
    return {you.x + fx * (from + x) + fy * r, you.y + fy * (from + x) - fx * r, you.heading - std::atan(lean) * 57.29578f};
  }
};

// They're in front of you and face about the way you do: they can line up.
inline bool canLine(const Pose& you, const Pose& they)
{
  float ahead, right;
  seenFrom(you, they, &ahead, &right);
  return std::fabs(wrap(they.heading - you.heading)) < 55.f && ahead > 2.5f && ahead < 40.f && std::fabs(right) < 12.f;
}

inline void wayOver(Line& l, const Pose& you, const Pose& they)
{
  l.you = you, l.at = 0.f, l.on = true;
  seenFrom(you, they, &l.from, &l.right);
  l.slope = -std::tan(limit(wrap(they.heading - you.heading), 55.f) * 0.01745329f);
  l.first = std::fabs(l.right) < 0.2f ? 0.f : std::max(0.f, l.past - l.from);
  const float r = l.right + l.slope * l.first;
  if (std::fabs(l.right) < 0.12f && std::fabs(l.slope) < 0.02f)
  {
    l.first = 0.f, l.over = 0.02f; // in line already
    return;
  }
  for (l.over = 4.f; l.over < 32.f; l.over += 0.5f)
    if (std::max(std::fabs(6.f * r / l.over + 4.f * l.slope), std::fabs(6.f * r / l.over + 2.f * l.slope)) / l.over < 1.f / kTightest)
      break;
}

enum class Over
{
  Coming,
  Waits,  // for traffic, or something in its way
  There,
  Stuck,  // it can't get there
};

// FREE: metres of free way along it. Call it every frame until it's There or Stuck.
inline Over lineUp(Line& l, State& s, const Pose& you, const Moves& yours, const Pose& they, const Moves& theirs, float free, float dt, Order* o)
{
  // You moved off your old line meanwhile: another way, onto the new one.
  float ahead, right;
  seenFrom(l.you, you, &ahead, &right);
  if (!l.on || std::fabs(right) > 0.25f || std::fabs(wrap(you.heading - l.you.heading)) > 1.5f)
    wayOver(l, you, they);
  const float rest = l.length() - l.at, extra = std::max(0.f, yours.ahead);
  if (rest < 0.04f)
  {
    // From here on it copies you, exactly in line and facing exactly your way.
    seenFrom(you, they, &ahead, &right);
    float fx, fy;
    roomrules::axes(you.heading, &fx, &fy);
    s.begun = s.lined = true, s.you = you, s.they = {you.x + fx * ahead, you.y + fy * ahead, you.heading};
    s.straight = s.aim = s.pushing = s.stuckFor = 0.f;
    return Over::There;
  }
  // It lets traffic go by before it pulls out (six seconds at most).
  const bool blocked = free < std::min(rest, 1.f), waits = l.at < 0.2f && free < rest && l.waits < 6.f;
  if (blocked || waits)
  {
    l.waits += dt, l.speed = 0.f;
    o->held = true, o->stands = true;
    return l.waits > 9.f ? Over::Stuck : Over::Waits;
  }
  const float want = std::min(kPullOut, std::sqrt(2.f * 2.2f * rest) + 0.15f) + extra, was = l.speed;
  l.speed = std::max(l.speed - 6.f * dt, std::min(want, l.speed + 3.f * dt));
  l.speed = std::min(l.speed, std::sqrt(2.f * kBrakes * free));
  float lean, next;
  l.side(l.at, &lean);
  const float step = l.speed * dt / std::sqrt(1.f + lean * lean);
  l.side(l.at + 0.1f, &next);
  Moves m;
  m.ahead = l.speed;
  m.turn = (std::atan(lean) - std::atan(next)) * 57.29578f / 0.1f * step / dt;
  o->go = follow(l.pose(l.at), m, they, l.speed, &o->off, &o->turnOff);
  o->stands = false;
  o->slows = l.speed < was - 0.01f || rest < 2.f;
  l.at = std::min(l.length(), l.at + step);
  l.stuck = l.speed > 0.8f && theirs.ahead < l.speed * 0.2f ? l.stuck + dt : 0.f;
  if (o->off > kLost)
    l.on = false; // knocked off it: another way from where it is
  return l.stuck > 1.2f ? Over::Stuck : Over::Coming;
}

// ---- Copying ----
// YOU, YOURS: where your car is and how it moves. THEY, THEIRS: the other one. FREE: metres of free way the way you go.
// DT: seconds since last time.
inline Order step(State& s, const Pose& you, const Moves& yours, const Pose& they, const Moves& theirs, float free, float dt)
{
  Order o;
  auto begin = [&](float heading) { s.you = you, s.they = they, s.they.heading = heading; };
  if (!s.begun)
    s.begun = true, begin(s.lined ? you.heading : they.heading);
  const float fast = std::hypot(yours.ahead, yours.side);
  // Your way since then, laid out from where it stood.
  float along, across, gx, gy;
  seenFrom(s.you, you, &along, &across);
  roomrules::axes(s.they.heading, &gx, &gy);
  Pose want = {s.they.x + gx * along + gy * across, s.they.y + gy * along - gx * across, s.they.heading + you.heading - s.you.heading};
  const float faces = want.heading;
  float shift = 0.f; // m/s to the left it comes back onto your line, and
  float more = 0.f;  // m/s faster than you, to get back in front
  if (s.lined)
  {
    // After a corner it is beside your line. Once you've driven straight for a second it is steered back in front of you.
    s.straight = std::fabs(yours.turn) < 7.f && yours.ahead > 2.f ? s.straight + dt : 0.f;
    float ahead, right, to = 0.f;
    seenFrom(you, want, &ahead, &right);
    if (s.straight > 1.f && std::fabs(right) + std::fabs(ahead) < 60.f)
    {
      if (ahead > s.room - 0.5f)
        to = limit(right * 6.f, 8.f) * std::min(1.f, 9.f / yours.ahead);
      if (std::fabs(right) > 0.5f && ahead < s.room + 0.5f)
        more = std::min(2.5f, yours.ahead * 0.35f);
    }
    s.aim += limit(to - s.aim, 14.f * dt);
    shift = yours.ahead > 0.5f ? yours.ahead * std::tan(s.aim * 0.01745329f) : 0.f;
    float fx, fy;
    roomrules::axes(faces, &fx, &fy);
    const float dx = (fx * more - fy * shift) * dt, dy = (fy * more + fx * shift) * dt;
    s.they.x += dx, s.they.y += dy, want.x += dx, want.y += dy;
    if (shift != 0.f)
      want.heading += s.aim;
  }
  // Your speed, seen from the seat of the perfect copy.
  const float a = (want.heading - faces) * 0.01745329f, c = std::cos(a), n = std::sin(a), side = yours.side - shift, ahead = yours.ahead + more;
  Moves m;
  m.ahead = ahead * c - side * n, m.side = side * c + ahead * n, m.turn = yours.turn;
  Moves go = follow(want, m, they, fast, &o.off, &o.turnOff);
  const int way = go.ahead > 0.f ? 1 : -1;
  // (What it still has to turn it turns.)
  const float on = s.lined || std::fabs(o.turnOff) < 60.f ? faces : they.heading;
  if (o.off > kLost)
    ++s.again, begin(on);
  o.held = brakeFor(&go, free);
  // A wall, a post, a kerb too high: it's driven at it and doesn't move. It leaves that be until you go the other way.
  if (s.stuckFor > 0.f)
  {
    s.stuckFor = s.stuckWay == way || std::fabs(yours.ahead) < 0.3f ? s.stuckFor - dt : 0.f;
    if (s.stuckFor > 0.f)
      go = Moves{}, o.held = std::fabs(yours.ahead) > 0.3f;
  }
  else if (std::fabs(go.ahead) > 0.8f && theirs.ahead * float(way) < std::fabs(go.ahead) * 0.2f)
  {
    if ((s.pushing += dt) > 0.45f)
      s.pushing = 0.f, s.stuckFor = 1.2f, s.stuckWay = way;
  }
  else
    s.pushing = 0.f;
  if (o.held) // no catching up afterwards: it copies on from here
    begin(on);
  o.go = go;
  o.stands = std::fabs(go.ahead) < 0.06f && std::fabs(go.side) < 0.06f && std::fabs(go.turn) < 1.f;
  return o;
}

// How far over the front wheels are for a car that moves like this, -1 (right) .. 1 (left).
inline float wheels(const Moves& m)
{
  const float v = std::fabs(m.ahead) < 0.8f ? (m.ahead < 0.f ? -0.8f : 0.8f) : m.ahead;
  return limit(std::atan(2.8f * m.turn * 0.01745329f / v) / 0.6f, 1.f);
}

// Whether the car turns as it is told to: found out while it drives. MUL is what the asked turn (radians a second, to
// the left) is multiplied by.
struct Spin
{
  float mul = 1.f, asked = 0.f, got = 0.f, time = 0.f;
  bool sure = false;
  int tries = 0;
  // TRUE: something about it was found out just now.
  bool learn(float ask, float turned, float dt)
  {
    if (sure || std::fabs(ask) < 0.2f)
      return false;
    asked += std::fabs(ask) * dt, got += (ask > 0.f ? turned : -turned) * dt, time += dt;
    if (time < 0.6f)
      return false;
    const float part = got / asked;
    asked = got = time = 0.f;
    if (part > 0.35f || tries >= 3)
      return sure = true;
    ++tries;
    mul = part < -0.35f ? -mul : tries == 1 ? 57.29578f : tries == 2 ? -1.f : 1.f;
    return true;
  }
};
} // namespace mimicrules
