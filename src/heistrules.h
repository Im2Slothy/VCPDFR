#pragma once

// Bank robberies: how one goes, who the crews are, and talking to somebody with hostages over the phone (heist.cpp). No game
// calls: the tests talk to thousands of them.

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace heistrules
{
inline uint64_t mix(uint64_t x)
{
  x ^= x >> 30, x *= 0xBF58476D1CE4E5B9ull;
  x ^= x >> 27, x *= 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
inline int roll(uint64_t seed, int salt, int n) { return int(mix(seed + 0x9E3779B97F4A7C15ull * uint64_t(salt + 1)) % uint64_t(n)); }

enum class Kind
{
  Bank,  // a crew with a car outside
  Truck, // an armored truck stopped on the street
  Loner, // one desperate person in a store, and people in there
  Count
};

// ---- The crews ----
struct Crew
{
  const char *name, *way, *hello;
};
const Crew kCrews[] = {
    {"the Sunday Men", "Always polite, always in a hurry. They hold the door for people.", "Good afternoon, officer. We'd all like to go home, so let's be sensible."},
    {"the Low Tide crew", "They come by the hour of the tide, nobody knows why.", "You've got about ten minutes before I get nervous. You don't want that."},
    {"the Gator Boys", "Loud, sloppy, and lucky so far.", "Back it up! Back it UP! I see you out there!"},
};
constexpr int kCrewCount = int(sizeof(kCrews) / sizeof(kCrews[0])), kMembers = 4;
struct Member
{
  std::string first, last;
  bool woman = false, in = false; // IN: locked up (or dead)
};
struct Gang
{
  int crew = 0, wave = 0, jobs = 0, away = 0; // WAVE: a new lot under the old name; AWAY: robberies they got away with
  Member who[kMembers];
  int freeOnes() const
  {
    int n = 0;
    for (const Member& m : who)
      n += m.in ? 0 : 1;
    return n;
  }
};
inline Gang gang(int crew, int wave)
{
  static const char* const kMen[] = {"Dusty", "Ramiro", "Clay", "Terrence", "Nico", "Boyd", "Alonzo", "Kirk", "Manny", "Virgil", "Sonny", "Dex"};
  static const char* const kWomen[] = {"Jolene", "Pilar", "Crystal", "Nadia", "Roxanne", "Dolores", "Kayla", "Trish"};
  static const char* const kLasts[] = {"Maddox", "Quiroga", "Tully", "Beaumont", "Ybarra", "Skaggs", "Dupree", "Cantu", "Rusk", "Landry", "Acosta", "Pike", "Hoyt", "Valdes", "Crane", "Moody"};
  Gang g;
  g.crew = crew, g.wave = wave;
  const uint64_t seed = mix(uint64_t(crew) * 977u + uint64_t(wave) * 31337u + 5u);
  for (int i = 0; i < kMembers; ++i)
  {
    Member& m = g.who[i];
    m.woman = roll(seed, i, 10) < 3;
    m.first = m.woman ? kWomen[(roll(seed, 10, 8) + i) % 8] : kMen[(roll(seed, 11, 12) + i) % 12];
    m.last = kLasts[(roll(seed, 12, 16) + i * 3) % 16];
  }
  return g;
}

struct Plan
{
  Kind kind = Kind::Bank;
  uint64_t seed = 0;
  int crew = -1;      // -1: nobody you'll hear of again
  int robbers = 3, hostages = 0;
  bool holdsUp = false; // they stay inside when they see you; else they make a run for the car
  double inside = 80;   // seconds from when you're close until they come out by themselves
};
inline Plan plan(Kind kind, uint64_t seed, int crew, int freeOnes)
{
  Plan p;
  p.kind = kind, p.seed = seed;
  p.crew = kind == Kind::Bank ? crew : -1;
  p.robbers = kind == Kind::Loner ? 1 : p.crew >= 0 ? std::max(2, std::min(3, freeOnes)) : 2 + roll(seed, 1, 2);
  p.holdsUp = kind == Kind::Loner || (kind == Kind::Bank && roll(seed, 2, 100) < 45);
  p.hostages = kind == Kind::Truck ? 0 : kind == Kind::Loner ? 1 + roll(seed, 3, 2) : 2 + roll(seed, 3, 3);
  p.inside = 55.0 + roll(seed, 4, 60);
  return p;
}

// ---- On the phone ----
enum class Say
{
  HowIsEveryone,
  Listen,
  Offer, // what they ask for, against somebody coming out
  Stall,
  ComeOut,
  Threaten,
  Count
};
inline const char* label(Say s)
{
  static const char* const k[] = {"Is anybody hurt?", "Let them talk", "Give them what they ask for", "\"I'm working on it\"", "\"It's time to come out\"", "\"We're coming in\""};
  return k[int(s)];
}
inline const char* yours(Say s)
{
  static const char* const k[] = {"Before anything else: is anybody in there hurt?", "I'm listening. Tell me what's going on.", "I can do that for you. But I need something back. Let somebody walk out.",
                                  "I'm working on it. These things take a minute.", "It's over in there, and nobody's been hurt. Walk out with me. I'll make sure they hold their fire.",
                                  "You have one minute. Then we come through that door."};
  return k[int(s)];
}
enum class After
{
  Talks,
  Releases, // somebody comes out
  Surrender,
  BreaksOut
};
struct Talk
{
  uint64_t seed = 0;
  int calm = 45, trust = 20; // 0 to 100
  int hostages = 2, asked = 0, turns = 0, listened = 0;
  bool loner = false, given = false, over = false;
};
struct Answer
{
  After after = After::Talks;
  std::string text;
};
inline Talk call(const Plan& p)
{
  Talk t;
  t.seed = p.seed, t.hostages = p.hostages, t.loner = p.kind == Kind::Loner;
  t.calm = (t.loner ? 34 : 42) + roll(p.seed, 5, 14);
  t.trust = 14 + roll(p.seed, 6, 12);
  return t;
}
inline const char* wants(const Talk& t)
{
  static const char* const kCrew[] = {"A car. Full tank, no games.", "Get those units off the street. All of them.", "Water. It's ninety degrees in here and the air's off.", "I want a lawyer on this phone.", "Pizza. I'm serious. Everybody in here is starving."};
  static const char* const kLoner[] = {"My daughter. I want to talk to my daughter.", "Somebody has to feed my dog. He's been alone since this morning.", "Water. And turn those lights off my face.", "I want somebody to write down what they did to me. On paper.", "A cigarette. I quit six years ago. I want a cigarette."};
  return (t.loner ? kLoner : kCrew)[(roll(t.seed, 7, 5) + t.asked) % 5];
}
inline const char* story(const Talk& t)
{
  static const char* const kCrew[] = {"This was supposed to take four minutes. Four! Somebody in here hit a button.", "One of mine wants to run for it. I'm the only one keeping a lid on this.", "You think I like this? I've got a kid at home who thinks I sell boats."};
  static const char* const kLoner[] = {"They shut my power off. In July. I asked for one more week. One week!", "I worked there eleven years. Eleven. They told me by text message.",
                                       "The hospital wants nineteen thousand dollars. For one night. I didn't know what else to do.", "I didn't even want the money when I got in here. I just couldn't stop."};
  return t.loner ? kLoner[(roll(t.seed, 8, 4) + t.listened) % 4] : kCrew[(roll(t.seed, 8, 3) + t.listened) % 3];
}
inline Answer say(Talk& t, Say s)
{
  Answer a;
  if (t.over)
    return a;
  ++t.turns;
  auto change = [&](int calm, int trust) {
    t.calm = std::max(0, std::min(100, t.calm + calm)), t.trust = std::max(0, std::min(100, t.trust + trust));
  };
  const int luck = roll(t.seed, 100 + t.turns, 15) - 7;
  switch (s)
  {
  case Say::HowIsEveryone:
    if (t.asked == 0 && t.turns <= 2)
      change(6, 9), a.text = t.hostages > 1 ? "Everybody's fine. Scared, but fine. At least you asked." : "They're okay. I'm not here to hurt anybody. At least you asked.";
    else
      change(-1, 1), a.text = "I told you. They're fine.";
    break;
  case Say::Listen:
    ++t.listened;
    if (t.listened <= 3)
      change(13 + luck / 2, 11), a.text = story(t);
    else
      change(-6, 0), a.text = "I'm done telling you my life. What are you going to do?";
    break;
  case Say::Offer:
  {
    const bool willing = t.trust + luck >= 24;
    a.text = std::string(wants(t));
    if (willing)
    {
      change(9, 13);
      ++t.asked;
      t.given = true;
      if (t.hostages > 0)
        --t.hostages, a.after = After::Releases, a.text = "Okay. Okay. You kept your word. Somebody's coming out. Don't do anything stupid.";
      else
        a.text = "Fine. Thank you. I mean it.";
    }
    else
      change(-2, 5), a.text = "First you show me something. " + a.text;
    break;
  }
  case Say::Stall:
    change(t.trust >= 45 ? -3 : -11, -5);
    a.text = t.turns % 2 ? "You said that already. You people always say that." : "Hurry up. It's getting hot in here.";
    break;
  case Say::ComeOut:
  {
    const int ready = t.calm + t.trust + luck + (t.loner ? 12 : 0) + (t.hostages == 0 ? 14 : 0);
    if (ready >= 134)
      t.over = true, a.after = After::Surrender, a.text = t.loner ? "I'm so tired. Okay. I'm putting it down. Tell them I'm putting it down." : "All right. We're done. We're coming out, hands first. Nobody shoots.";
    else
      change(ready >= 95 ? -2 : -9, ready >= 95 ? 3 : -3), a.text = ready >= 95 ? "I'm thinking about it. Don't rush me." : "Come out? So you can put me on the ground? No.";
    break;
  }
  case Say::Threaten:
    if (!t.loner && t.calm + luck >= 56)
      t.over = true, a.after = After::Surrender, a.text = "Hold on. Hold on! Nobody signed up for that. We're coming out!";
    else
      change(-26, -20), a.text = "You do that and it's on you! You hear me? On YOU!";
    break;
  default: break;
  }
  if (!t.over && (t.calm <= 0 || (t.calm < 12 && t.turns > 3)))
    t.over = true, a.after = After::BreaksOut, a.text = t.loner ? "I can't do this. I can't do this!" : "That's it. We're leaving. Get out of the way!";
  return a;
}
inline const char* mood(const Talk& t)
{
  const int m = t.calm + t.trust;
  return t.calm < 22 ? "About to snap" : m < 60 ? "On edge" : m < 90 ? "Talking to you" : m < 120 ? "Calming down" : "Nearly ready to come out";
}
// Left alone on the line: worse, slowly.
inline After wait(Talk& t)
{
  t.calm = std::max(0, t.calm - 5);
  if (t.calm < 10)
  {
    t.over = true;
    return After::BreaksOut;
  }
  return After::Talks;
}

// They come out and see you there. SURPRISED: no siren, and you were waiting.
enum class Meet
{
  GivesUp,
  Runs,
  Fights
};
inline Meet meets(uint64_t seed, int who, bool surprised, int units)
{
  const int r = roll(seed, 40 + who, 100) + (surprised ? -22 : 0) - std::min(4, units) * 6;
  return r < 26 ? Meet::GivesUp : r < 66 ? Meet::Runs : Meet::Fights;
}
} // namespace heistrules
