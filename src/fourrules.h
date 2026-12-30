#pragma once

// Four fingers up for Air One: code 4, no more help needed. When you do it by yourself, how the clips run, and how the
// helicopter's lamp answers. Plain logic with no game calls (the game's side of it is codefour.cpp).

#include <cmath>

namespace fourrules
{
// ---- The clips ----
// The arm: the game's greeting to somebody far off, all of it and at its own speed: the weight goes onto one leg, the back
// and the shoulders turn with the arm, the other arm swings, and it all settles again. (Only the arm of it, slowed down,
// looks like a robot's.) The hand goes up at once, stays over the head and comes down again (seconds into the clip).
constexpr float kArmFull = 5.3333f;
constexpr float kArmFrom = 0.2f;  // standing
constexpr float kArmUp = 1.1f;    // up there...
constexpr float kArmDown = 2.5f;  // ... until here
constexpr float kArmLow = 3.0f;   // hanging again, the weight still on its way back
constexpr float kArmTo = 4.7f;    // standing as before
constexpr float kArmRate = 1.f;
// The thumb: folded across the palm, one moment out of the clip that crumples up a piece of paper.
constexpr float kThumbFull = 6.3333f;
constexpr float kThumbAt = 1.82f;
constexpr float kThumbRate = 0.01f;
// What it looks like when it's right: the hand about 20 cm over the head (the bones), the thumb's last joint 4 cm from the
// ring finger (9.5 with the thumb out).
constexpr float kHandOver = 0.05f;
constexpr float kFolded = 0.068f;

constexpr float seconds(float from, float to) { return (to - from) / kArmRate; }

// ---- The answer ----
constexpr double kRead = 0.6;    // it has been up this long: the pilot has seen it
constexpr double kAnswer = 0.7;  // then the words, this much later
constexpr double kLeaves = 3.6;  // and off it goes
constexpr double kWinks = 1.5;   // (how long the lamp's answer takes)
// The lamp on you, this long after the four was seen: twice off and on.
inline bool lit(double since)
{
  return since < 0.0 || !((since >= 0.15 && since < 0.4) || (since >= 0.7 && since < 0.95));
}

// ---- Looking up ----
// How far under the helicopter you look (metres): a head goes back comfortably for something 40 degrees up, not for what's
// straight above. AWAY: along the ground. HIGH: how far up it is.
inline float under(float away, float high)
{
  const float easy = 0.84f * (away > 20.f ? away : 20.f);
  return high > easy ? high - easy : 0.f;
}

// ---- When you do it ----
// By yourself, at the first quiet moment after it's over: you stand there, your hands are empty, and they're up in front
// of you. No button, and it never holds you: walk, aim or do anything else and it's over.
constexpr float kSees = 170.f;   // metres: the crew can make out a hand in the light
constexpr double kCalm = 4.0;    // seconds since the last of the trouble
constexpr double kStands = 1.2;  // you've stood still this long, facing them
constexpr double kTurns = 6.0;   // or this long, facing elsewhere: you turn to them
constexpr float kFront = 60.f;   // degrees to either side that count as facing them
constexpr double kStays = 60.0;  // the helicopter waits for it no longer than this after the trouble
constexpr int kTries = 2;        // you walked off in the middle of it: once more, then it's left

struct Now
{
  bool up = false;      // Air One is with you
  float away = 0.f;     // metres
  bool trouble = false; // somebody runs, shoots or fights
  bool call = false;    // you're on a call
  bool free = false;    // on foot, with your hands and your mouth to yourself
  bool still = false;   // you're not going anywhere
  float side = 0.f;     // degrees from where you look to where they are
};

struct Offer
{
  bool worked = false; // there was something to be over
  bool called = false;
  double calmFrom = 0, stillFrom = 0;
  int tries = 0;

  // TRUE: now.
  bool step(const Now& n, double now)
  {
    if (!n.up)
    {
      *this = Offer{};
      return false;
    }
    if (n.trouble)
    {
      worked = true;
      calmFrom = stillFrom = 0;
      return false;
    }
    // A call without a chase or a fight is over when it's over.
    if (called && !n.call)
    {
      worked = true;
      calmFrom = stillFrom = 0;
    }
    called = n.call;
    if (!worked)
      return false;
    if (calmFrom <= 0)
      calmFrom = now;
    if (now - calmFrom < kCalm || n.away > kSees || !n.free || !n.still || !waits(now))
    {
      stillFrom = 0;
      return false;
    }
    if (stillFrom <= 0)
      stillFrom = now;
    return now - stillFrom >= (std::fabs(n.side) <= kFront ? kStands : kTurns);
  }
  // It isn't sent home yet: cuffing the one who ran comes first.
  bool waits(double now) const { return worked && calmFrom > 0 && now - calmFrom < kStays && tries < kTries; }
  void began() { ++tries, stillFrom = 0; }
  void done() { worked = false, calmFrom = stillFrom = 0, tries = 0; }
};

// ---- Where the helicopter hangs meanwhile: ahead of you, not straight over your head ----
struct Spot
{
  float x, y, z;
};
constexpr float kAhead = 30.f, kHigh = 38.f;
// DX, DY: from you to the helicopter. HEADING: yours, for when it's straight above (or should be where you look).
inline Spot hangs(float dx, float dy, float heading)
{
  float d = std::sqrt(dx * dx + dy * dy);
  if (d < 10.f)
  {
    const float h = heading * 0.01745329f;
    dx = -std::sin(h), dy = std::cos(h), d = 1.f;
  }
  return {dx / d * kAhead, dy / d * kAhead, kHigh};
}
} // namespace fourrules
