// The street crews: who's in them, what brings you closer to them, and how the big day goes. Nothing of the game in here
// (third-eye/tests/career_test.cpp).
#pragma once

#include "heistrules.h"

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

namespace crewrules
{
using heistrules::Meet;
using heistrules::mix;
using heistrules::roll;
constexpr int kCrews = 3, kPeople = 5; // the last one is the boss
constexpr int kBoss = kPeople - 1;
struct CrewInfo
{
  const char *name, *way, *charge, *stash, *line;
  const char* roles[kPeople];
};
inline const CrewInfo& info(int c)
{
  static const CrewInfo k[kCrews] = {
      {"The Valets", "They park cars outside clubs and restaurants. Some of those cars come back. The rest are in a container by the morning.", "Grand theft auto", "nine sets of car keys, stolen",
       "They never break a window. They've always got the key.", {"Lookout", "Driver", "Key maker", "Bookkeeper", "Boss"}},
      {"The Pharmacy", "Pills pressed in motel rooms, sold as the real thing. They move every few days, and leave the towels.", "Selling drugs", "a pill press and four thousand counterfeit pills",
       "They're polite. They have a loyalty card.", {"Runner", "Cook", "Lookout", "Bookkeeper", "Boss"}},
      {"The Blue Hour", "Boats without lights, in the hour before the sun's up. What's in them is never the same twice.", "Smuggling", "six sealed crates without papers, smuggled",
       "They know the tide better than the coast guard does.", {"Deckhand", "Skipper", "Loader", "Bookkeeper", "Boss"}}};
  return k[(c % kCrews + kCrews) % kCrews];
}
struct Person
{
  std::string first, last;
  bool woman = false, known = false, in = false; // KNOWN: you have a name; IN: locked up
};
struct Crew
{
  int wave = 0, lead = 0, rest = 0, tries = 0; // LEAD 0..100; REST: shifts till they're back under somebody new
  Person who[kPeople];
  int freeOnes() const // without the boss
  {
    int n = 0;
    for (int i = 0; i < kBoss; ++i)
      n += who[i].in ? 0 : 1;
    return n;
  }
};
inline Crew make(int c, int wave)
{
  static const char* const kMen[] = {"Rudy", "Cassius", "Lyle", "Teo", "Marlon", "Vince", "Osmar", "Gage", "Desmond", "Pablo"};
  static const char* const kWomen[] = {"Ivette", "Shawna", "Marisol", "Bridget", "Yesenia", "Tamara", "Odessa", "Renee"};
  static const char* const kLasts[] = {"Barrow", "Montes", "Fusco", "Whitfield", "Pena", "Lockhart", "Duarte", "Sims", "Kowalski", "Ferrer", "Gaines", "Trask", "Belmonte", "Rivas"};
  Crew g;
  g.wave = wave;
  const uint64_t seed = mix(uint64_t(c) * 1319u + uint64_t(wave) * 7907u + 41u);
  for (int i = 0; i < kPeople; ++i)
  {
    Person& p = g.who[i];
    p.woman = roll(seed, i, 10) < 4;
    p.first = p.woman ? kWomen[(roll(seed, 10, 8) + i) % 8] : kMen[(roll(seed, 11, 10) + i) % 10];
    p.last = kLasts[(roll(seed, 12, 14) + i * 3) % 14];
  }
  return g;
}

// ---- What brings you closer ----
enum class Lead
{
  Picture, // you photographed a meeting
  Member,  // one of them is in custody
  Talk,    // somebody in cuffs told you something
  Spooked  // they saw you: at least you know the place
};
constexpr int kReady = 100;
inline int worth(Lead l) { return l == Lead::Picture ? 26 : l == Lead::Member ? 22 : l == Lead::Talk ? 12 : 4; }
inline void add(Crew& c, Lead l) { c.lead = std::min(kReady, c.lead + worth(l)); }
inline bool ready(const Crew& c) { return c.rest == 0 && c.lead >= kReady; }
// The name you learn next: from the street up, the boss only at the end. -1: none.
inline int nextName(const Crew& c)
{
  for (int i = 0; i < kBoss; ++i)
    if (!c.who[i].known && !c.who[i].in)
      return i;
  return c.who[kBoss].known || c.lead < 75 ? -1 : kBoss;
}

// Somebody in cuffs, asked who they work for. FITS: what they did is that crew's kind of thing.
struct Answer
{
  bool tells = false;
  int crew = 0;
};
inline int crewFor(const std::vector<std::string>& charges) // -1: nobody's
{
  for (const std::string& s : charges)
  {
    const auto has = [&](const char* w) { return s.find(w) != std::string::npos; };
    if (has("tolen vehicle") || has("theft auto") || has("tolen car") || has("Carjacking"))
      return 0;
    if (has("drug") || has("Drug") || has("narcotic") || has("ontrolled substance") || has("ontraband"))
      return 1;
    if (has("muggl") || has("firearm") || has("Firearm") || has("weapon"))
      return 2;
  }
  return -1;
}
inline bool tells(int attitude, bool silent, uint64_t seed) { return !silent && roll(seed, 77, 100) < (attitude == 2 ? 20 : attitude == 1 ? 65 : 45); }

// ---- Watching them ----
constexpr float kNear = 28.f, kFar = 130.f; // m: closer they notice you, further off there's nothing to see
constexpr double kWatch = 22.0, kPicture = 20.0;
struct Watch
{
  double looked = 0; // s with them in view, from a good place
  float heat = 0;    // how much they've noticed you: 1 and they're gone
};
enum class See
{
  Nothing,
  Watching,
  Meeting, // they're handing it over: now
  Gone
};
// DT s at D m, in view or not; QUIET: an unmarked car, or on foot without lights; LOUD: a siren or a light bar on.
inline See watch(Watch& w, double dt, float d, bool sees, bool quiet, bool loud)
{
  float up = 0.f;
  if (loud && d < 220.f)
    up = 0.5f;
  else if (d < kNear * (quiet ? 0.55f : 1.f))
    up = 0.35f;
  else if (d < kNear * (quiet ? 1.f : 1.7f))
    up = 0.06f;
  w.heat = std::max(0.f, w.heat + (up > 0.f ? up : -0.04f) * float(dt));
  if (w.heat >= 1.f)
    return See::Gone;
  if (!sees || d > kFar)
    return See::Nothing;
  w.looked += dt;
  return w.looked >= kWatch ? See::Meeting : See::Watching;
}

// ---- The big day ----
enum class Way
{
  Units, // officers on every side
  Swat,  // the door goes in
  Quiet  // only you
};
inline const char* wayName(Way w) { return w == Way::Units ? "Officers on every side" : w == Way::Swat ? "SWAT at the door" : "Just us, quietly"; }
inline const char* wayText(Way w)
{
  return w == Way::Units ? "Two units with you. Most of them give up, and whoever runs has a long way to go."
         : w == Way::Swat ? "Nobody gets far. But the ones with a gun will have it in their hand."
                          : "They won't see it coming. If somebody runs, it's you who runs after them.";
}
// What one of them does when you say go. LOUD: they heard you coming.
inline Meet meets(uint64_t seed, int who, Way w, bool loud)
{
  int gives = w == Way::Units ? 56 : w == Way::Swat ? 58 : 50, runs = w == Way::Units ? 34 : w == Way::Swat ? 16 : 40;
  if (loud)
    gives -= 24, runs += 14;
  if (who == kBoss)
    gives -= 16, runs += 16;
  const int r = roll(seed, 40 + who, 100);
  return r < gives ? Meet::GivesUp : r < gives + runs ? Meet::Runs : Meet::Fights;
}
constexpr int kRest = 4; // shifts
struct Outcome
{
  bool boss = false;
  int taken = 0, all = 0, points = 0;
};
inline void after(Crew& c, const Outcome& o)
{
  ++c.tries;
  c.lead = o.boss ? 0 : 55; // (they've moved. You know them by now)
  if (o.boss)
    c.rest = kRest;
}
inline int points(const Outcome& o) { return (o.boss ? 40 : 10) + 5 * o.taken; }
// Another shift has begun. TRUE: somebody new goes by the name.
inline bool shift(Crew& c, int which)
{
  if (c.rest == 0 || --c.rest > 0)
    return false;
  c = make(which, c.wave + 1);
  return true;
}

inline std::string write(const Crew (&all)[kCrews])
{
  std::string s;
  for (int c = 0; c < kCrews; ++c)
  {
    s += "crew " + std::to_string(c) + " " + std::to_string(all[c].wave) + " " + std::to_string(all[c].lead) + " " + std::to_string(all[c].rest) + " " + std::to_string(all[c].tries) + " ";
    for (const Person& p : all[c].who)
      s += char('0' + (p.known ? 1 : 0) + (p.in ? 2 : 0));
    s += "\n";
  }
  return s;
}
inline void read(const std::string& text, Crew (&all)[kCrews])
{
  for (int c = 0; c < kCrews; ++c)
    all[c] = make(c, 0);
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line))
  {
    std::istringstream l(line);
    std::string what, bits;
    int c = -1, wave = 0, lead = 0, rest = 0, tries = 0;
    if (!(l >> what >> c >> wave >> lead >> rest >> tries >> bits) || what != "crew" || c < 0 || c >= kCrews || wave < 0 || bits.size() != size_t(kPeople))
      continue;
    all[c] = make(c, wave);
    all[c].lead = std::max(0, std::min(kReady, lead)), all[c].rest = std::max(0, std::min(kRest, rest)), all[c].tries = std::max(0, tries);
    for (int i = 0; i < kPeople; ++i)
    {
      const int b = bits[size_t(i)] - '0';
      all[c].who[i].known = (b & 1) != 0, all[c].who[i].in = (b & 2) != 0;
    }
  }
}
} // namespace crewrules
