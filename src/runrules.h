#pragma once
// What somebody you've stopped does when it dawns on them how this ends: go along with it, stall, drive off, get out and
// run (at once, or when you look away), swing at you or, very rarely, go for a gun. How much they have to lose decides how
// likely it is. No game calls in here: contacts.cpp fills in the facts and does what comes out.
//
// The odds are for the whole stop, however you do it: every moment (their name is run, the warrant comes back, "step
// out", the search, the cuffs) uses up its part, so somebody ordered out at once is as likely to run in the end as
// somebody taken through every step.
#include <algorithm>
#include <cctype>
#include <string>

namespace runrules
{
enum class Moment
{
  NameRun,      // you read their name to dispatch
  UnitsArrive,  // more police pull up
  WarrantHeard, // dispatch answers, and they can hear it
  StepOut,      // told to get out of the car
  Search,       // you're about to search them or their car
  Cuffs         // you reach for the cuffs
};

enum class Do
{
  Comply,
  DriveOff,
  BoltNow,  // out and gone
  BoltSoon, // goes along with it, and runs when you look away, step back or reach for them
  Swing,
  Gun
};

struct Facts
{
  int warrant = 0; // 0 none, 1 petty, 2 serious
  bool stolenCar = false, drugs = false, weapon = false, gun = false, drunk = false;
  int priors = 0;
  int attitude = 0; // 0 calm, 1 nervous, 2 hostile
  int nerve = 50;   // 0..99, low folds or bolts
  bool seated = false, driver = false, engineOff = false;
  bool unitsNear = false; // other police within a few steps of them
  bool handsUp = false;   // you told them to put their hands up
  bool aimed = false;     // your gun is on them
  int talked = 0;         // questions you asked them first
  bool passenger = false; // not the one you stopped
};

inline const char* name(Moment m)
{
  switch (m)
  {
  case Moment::NameRun: return "their name is run";
  case Moment::UnitsArrive: return "more units arrive";
  case Moment::WarrantHeard: return "they hear about the warrant";
  case Moment::StepOut: return "told to step out";
  case Moment::Search: return "about to be searched";
  case Moment::Cuffs: return "the cuffs";
  }
  return "?";
}

inline const char* name(Do d)
{
  switch (d)
  {
  case Do::Comply: return "goes along with it";
  case Do::DriveOff: return "drives off";
  case Do::BoltNow: return "runs at once";
  case Do::BoltSoon: return "waits for a chance to run";
  case Do::Swing: return "swings";
  case Do::Gun: return "goes for a gun";
  }
  return "?";
}

inline bool has(const std::string& text, const char* word)
{
  std::string low;
  for (char c : text)
    low += char(std::tolower(static_cast<unsigned char>(c)));
  return low.find(word) != std::string::npos;
}

// How bad a warrant is, from its words.
inline int warrantLevel(const std::string& w)
{
  if (w.empty())
    return 0;
  for (const char* bad : {"murder", "homicide", "manslaughter", "robbery", "assault", "battery", "burglary", "theft auto", "stolen",
                          "kidnap", "weapon", "firearm", "traffick", "intent", "escape", "felony", "arson", "shoot", "hit and run",
                          "evading", "carjack", "attempted"})
    if (has(w, bad))
      return 2;
  return 1;
}

inline bool isGun(const std::string& item)
{
  for (const char* g : {"pistol", "revolver", "shotgun", "9mm", "ghost gun", "rifle", "firearm"})
    if (has(item, g))
      return true;
  return false;
}

inline bool hiding(const Facts& f)
{
  return f.warrant > 0 || f.stolenCar || f.drugs || f.weapon || f.drunk;
}

// The odds for the whole stop, 0..1.
inline float total(const Facts& f)
{
  float t = f.warrant == 2 ? 0.25f : f.warrant == 1 ? 0.08f : 0.f;
  if (f.stolenCar)
    t += 0.18f;
  if (f.weapon)
    t += 0.07f;
  else if (f.drugs)
    t += 0.06f;
  if (f.drunk && (f.driver || f.stolenCar))
    t += 0.05f;
  if (t > 0.f)
  {
    if (f.priors >= 2)
      t += 0.03f; // (knows what's coming)
    t *= f.attitude == 2 ? 1.25f : f.attitude == 1 ? 1.1f : 0.9f;
    if (f.nerve < 25)
      t *= 1.15f;
  }
  else // nothing to lose: a rare panicker
    t = f.attitude == 1 && f.nerve < 15 ? 0.02f : 0.003f;
  if (f.passenger)
    t *= 0.5f; // nobody is asking them anything yet
  if (f.unitsNear)
    t *= 0.4f;
  if (f.engineOff)
    t *= 0.85f;
  if (f.handsUp)
    t *= 0.5f;
  if (f.aimed)
    t *= 0.25f;
  if (f.talked > 0)
    t *= 1.f - 0.08f * float(std::min(f.talked, 4)); // spoken to first
  return std::min(t, 0.45f);
}

// How much of it has been used up once this moment is past.
inline float reached(Moment m)
{
  switch (m)
  {
  case Moment::NameRun: return 0.12f;
  case Moment::UnitsArrive: return 0.16f;
  case Moment::WarrantHeard: return 0.38f;
  case Moment::StepOut: return 0.74f;
  case Moment::Search: return 0.86f;
  case Moment::Cuffs: return 1.f;
  }
  return 1.f;
}

// The odds at this moment, for somebody still here. USED: how much was used up before (moves on).
inline float odds(const Facts& f, Moment m, float& used)
{
  const float to = reached(m);
  if (to <= used)
    return 0.f;
  const float t = total(f);
  const float p = t * (to - used) / std::max(0.2f, 1.f - t * used);
  used = to;
  return p;
}

// What they do, now that they won't go along with it. LAST: what the one before them did (never the same twice in a
// row). ROLL: 0..1.
inline Do pick(const Facts& f, Moment m, Do last, float roll)
{
  struct Way
  {
    Do what;
    float weight;
  } ways[] = {{Do::DriveOff, 0.f}, {Do::BoltNow, 0.f}, {Do::BoltSoon, 0.f}, {Do::Swing, 0.f}, {Do::Gun, 0.f}};
  float &drive = ways[0].weight, &now = ways[1].weight, &soon = ways[2].weight, &swing = ways[3].weight, &gun = ways[4].weight;
  const bool wheel = f.seated && f.driver && !f.engineOff;
  if (f.passenger)
    now = 60.f, soon = 40.f;
  else if (f.seated)
  {
    drive = wheel ? (m == Moment::StepOut ? 34.f : 60.f) : 0.f;
    now = m == Moment::StepOut ? 24.f : 30.f;
    soon = m == Moment::StepOut ? 34.f : 0.f; // (only somebody who's getting out anyway)
    swing = m == Moment::StepOut ? 8.f : 0.f;
  }
  else
  {
    now = m == Moment::Cuffs ? 60.f : 40.f;
    soon = m == Moment::Cuffs ? 0.f : 45.f;
    swing = m == Moment::Cuffs ? 34.f : 12.f;
  }
  if (f.attitude == 2)
    swing *= 2.f;
  if (f.gun && !f.passenger)
    gun = f.attitude == 2 ? 8.f : f.warrant == 2 ? 5.f : 2.f;
  float sum = 0.f;
  for (Way& w : ways)
  {
    if (w.what == last)
      w.weight = 0.f;
    sum += w.weight;
  }
  if (sum <= 0.f)
    return Do::Comply;
  float at = roll * sum;
  for (const Way& w : ways)
  {
    if (w.weight <= 0.f)
      continue;
    at -= w.weight;
    if (at < 0.f)
      return w.what;
  }
  for (int i = 4; i >= 0; --i)
    if (ways[i].weight > 0.f)
      return ways[i].what;
  return Do::Comply;
}

// Told to get out, they stay put and argue first (0..1): once, then they do as they're told or something else.
inline float stalls(const Facts& f)
{
  const bool h = hiding(f);
  float s = f.attitude == 2 ? 0.12f + float(f.nerve) / 400.f : f.attitude == 1 ? (h ? 0.14f : 0.03f) : h ? 0.05f : 0.f;
  if (f.unitsNear)
    s *= 0.6f;
  if (f.aimed)
    s *= 0.2f;
  return s;
}

// Somebody waiting for their chance to run: is this it? SINCE: seconds since they've been on their feet. OFF: degrees
// between where you look and them. DIST: metres from you.
inline bool chance(float since, float off, float dist, bool youSeated, bool unitsNear)
{
  if (since < 1.5f)
    return false;
  if (youSeated || dist > 6.f)
    return true;
  if (off > 75.f && dist > 1.2f)
    return true;
  return since > (unitsNear ? 25.f : 14.f);
}
} // namespace runrules
