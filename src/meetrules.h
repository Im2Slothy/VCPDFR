#pragma once

// Someone who remembers you comes over: what they make of what you did to them, what they do about it, and how a talk with
// them goes. Plain logic with no game calls (the game's side of it is meeting.cpp, who remembers what is townrules.h).

#include "townrules.h"

#include <algorithm>

namespace meetrules
{
using townrules::Memory;

// What they come for.
enum class Act
{
  Thanks,  // a kind word
  Tip,     // ...and something you can use
  Grumble, // a remark, and on they go
  Argue,   // in your face: talk them down, or it gets worse
  Film,    // follow you around and film you
  Shove,   // looking for a fight: little time to talk
  Ambush   // a gun
};

struct Who
{
  Memory kind = Memory::Helped;
  int temper = 50;       // 0 mild .. 99 hot, their own for good
  bool deserved = false; // they'd run or fought you: you had your reasons
  int times = 0;         // how often they've come at you before
};

// How sore they are, 0..100 and a bit.
inline int grudge(const Who& w)
{
  int g = 0;
  switch (w.kind)
  {
  case Memory::Helped:
  case Memory::Warned: return 0;
  case Memory::Cited: g = 18; break;
  case Memory::Kept: g = 26; break;
  case Memory::Gunpoint: g = 42; break;
  case Memory::Cuffed: g = 46; break;
  case Memory::KinJailed: g = 48; break;
  case Memory::Hurt: g = 66; break;
  case Memory::KinKilled: g = 88; break;
  }
  g += (w.temper - 50) * 3 / 10 + std::min(3, w.times) * 5 - (w.deserved ? 18 : 0);
  return std::max(5, g);
}

// What went on lately, so that it isn't one fight after the other.
struct Lately
{
  double sinceGun = 1e9, sinceFight = 1e9; // seconds since someone came with a gun, or with their fists
  int officers = 0;                        // of yours, close by
  bool onFoot = true;                      // you are
  bool hostile = true;                     // vcpdfr.ini grudges: 0 nobody gets violent
  bool guns = true;                        // ...1: no guns
};
constexpr double kGunAgain = 2700.0, kFightAgain = 900.0;

// R: 0..1, the roll of the dice.
inline Act plan(const Who& w, const Lately& l, float r)
{
  if (w.kind == Memory::Helped)
    return r < 0.6f ? Act::Tip : Act::Thanks;
  if (w.kind == Memory::Warned)
    return r < 0.35f ? Act::Tip : Act::Thanks;
  const int g = grudge(w);
  const bool fight = l.hostile && l.onFoot && w.kind != Memory::Cited && l.sinceFight >= kFightAgain && l.sinceGun >= kFightAgain;
  // (A gun only for blood: theirs, or someone's who was close to them.)
  const bool gun = fight && l.guns && (w.kind == Memory::Hurt || w.kind == Memory::KinKilled) && l.sinceGun >= kGunAgain && l.officers == 0;
  if (g >= 70)
    return gun && r < 0.45f ? Act::Ambush : fight && r < 0.8f ? Act::Shove : r < 0.92f ? Act::Argue : Act::Film;
  if (g >= 45)
    return fight && r < 0.3f ? Act::Shove : r < 0.85f ? Act::Argue : Act::Film;
  if (g >= 24)
    return r < 0.6f ? Act::Argue : r < 0.85f ? Act::Film : Act::Grumble;
  return r < 0.35f ? Act::Argue : r < 0.45f ? Act::Film : Act::Grumble;
}

// ---- The talk ----
enum class Say
{
  Listen,  // "Hear them out"
  Explain, // "Explain yourself"
  Back     // "Tell them to back off"
};
enum class Turn
{
  On,      // still at it
  Settled, // cooled down: that was that
  Leaves,  // goes off, no friend of yours
  Swings   // had enough: comes for you
};

struct Talk
{
  float heat = 50.f; // 100: they swing; 20: settled
  int temper = 50, sore = 40;
  bool deserved = false, violent = true; // (violent FALSE: they'd never swing)
  int listened = 0, explained = 0, ordered = 0;
  bool aimed = false;
  double away = 0; // for how long you've been out of reach
  double heard = 0; // for so long yet what you said keeps them from getting hotter
};
constexpr double kHeard = 12.0;

inline Talk begin(const Who& w, Act act, bool hostile)
{
  Talk t;
  t.temper = w.temper, t.sore = grudge(w), t.deserved = w.deserved;
  // A mild one, or one with little to be sore about, walks off where another would swing.
  t.violent = hostile && (act == Act::Shove || act == Act::Ambush || t.sore + t.temper >= 90);
  t.heat = act == Act::Shove ? 74.f : act == Act::Ambush ? 84.f : act == Act::Film ? 42.f
                                                                                  : 40.f + float(std::min(t.sore, 80)) * 0.3f;
  return t;
}

inline float held(float v)
{
  return std::max(0.f, std::min(100.f, v));
}

inline Turn stands(const Talk& t)
{
  if (t.heat >= 100.f)
    return t.violent ? Turn::Swings : Turn::Leaves;
  return t.heat <= 20.f ? Turn::Settled : Turn::On;
}

// DT seconds go by with you D metres off (OFFICERS of yours close by).
inline Turn wait(Talk& t, float dt, float d, int officers)
{
  if (d > 9.f)
  {
    // You walk away from it: they shout after you, and that's it (the hot ones a while longer).
    t.away += dt;
    t.heat = held(t.heat - 1.5f * dt);
    if (t.away > 6.0 + t.temper * 0.08)
      return Turn::Leaves;
    return t.heat <= 20.f ? Turn::Leaves : Turn::On;
  }
  t.away = 0;
  if (t.heard > 0)
  {
    t.heard -= dt;
    return stands(t);
  }
  // Nobody answers them: hotter by the second. Another uniform beside you slows that down.
  t.heat = held(t.heat + dt * (0.5f + float(t.temper) * 0.012f) * (officers > 0 ? 0.4f : 1.f));
  return stands(t);
}

// R: 0..1. What you say to them helps the first time, less the second, and then not.
inline Turn say(Talk& t, Say what, int officers, float r)
{
  switch (what)
  {
  case Say::Listen:
  {
    static constexpr float kHelps[] = {-24.f, -14.f, -5.f, 2.f};
    const bool first = t.listened == 0;
    t.heat = held(t.heat + kHelps[std::min(3, t.listened++)] * (t.temper > 75 ? 0.7f : 1.f));
    if (first && t.explained > 0)
      t.heat = held(t.heat - 14.f); // (the other way round counts as much)
    t.heard = kHeard;
    // You've told them, and heard all of it: only the hottest have anything left to fight about.
    if (t.explained > 0 && t.listened >= 2 && !(t.temper >= 85 && t.sore >= 80))
      t.heat = std::min(t.heat, 18.f);
    break;
  }
  case Say::Explain:
  {
    // Having heard them out first counts for a lot; excuses for what you had no reason for don't.
    const float well = (t.deserved ? 24.f : 12.f) + (t.listened > 0 ? 14.f : 0.f) - (t.sore >= 80 ? 10.f : 0.f);
    t.heat = held(t.heat - (t.explained++ == 0 ? well : -4.f));
    t.heard = kHeard;
    if (t.listened >= 2 && !(t.temper >= 85 && t.sore >= 80))
      t.heat = std::min(t.heat, 18.f);
    break;
  }
  case Say::Back:
  {
    // An order: most take it, a hot one takes it as a challenge.
    const float yields = 0.85f - float(t.temper) * 0.006f - (t.sore >= 70 ? 0.2f : 0.f) + (officers > 0 ? 0.25f : 0.f) -
                         float(t.ordered) * 0.05f;
    ++t.ordered;
    if (r < yields)
      return Turn::Leaves;
    t.heat = held(t.heat + 14.f);
    break;
  }
  }
  return stands(t);
}

// Your gun or taser comes up at someone with nothing in their hands.
inline Turn aimedAt(Talk& t)
{
  if (t.aimed)
    return stands(t);
  t.aimed = true;
  if (t.temper < 55)
    return Turn::Leaves;
  t.heat = held(t.heat + 12.f);
  return stands(t);
}

// ---- With a gun on them ----
// They stand there with a hand in their jacket and shout, for this long, before it comes out.
inline double warning(int temper)
{
  return 6.5 - double(std::max(0, std::min(99, temper))) * 0.025; // 4 to 6.5 s
}
// Your gun is on them before theirs is out: the chance that they leave it there.
inline float gaveUpFor(int temper, bool out)
{
  return (out ? 0.10f : 0.55f) - float(temper) * (out ? 0.0006f : 0.003f);
}
// In a fist fight, looked at every three seconds: they've had enough (hurt), and whether they put their hands up or run.
inline bool hadEnough(int temper, int blows, float r)
{
  return blows > 0 && r < 0.12f + 0.08f * float(std::min(4, blows)) - float(temper) * 0.0012f;
}
} // namespace meetrules
