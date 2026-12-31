#pragma once

// Evidence, prints and impounds: what is plain logic about them, with no game calls (tests in third-eye/tests).

#include "rapsheet.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace evidencerules
{
enum class Kind
{
  Casings, // where somebody fired
  Weapon,  // dropped when they gave up
  Blood,   // where somebody died
  Trace,   // something the call's own story left at the scene
  Prints,  // dusted off a car
  Residue, // gunshot residue, off somebody's hands: whose it is needs no lab
  Seized,  // taken off somebody or out of their car: whose it is needs no lab
  Breath,  // a breath test over the limit
  Wound    // where somebody was hurt and got away on their feet
};
enum class Stage
{
  Bagged,
  Working, // being analyzed
  Back
};

struct Bag
{
  int number = 0;
  Kind kind = Kind::Trace;
  std::string what;  // "4 shell casings"
  std::string where; // "Ocean Drive"
  std::string when;  // "9:41 PM"
  std::string note;  // "on the ground", "on the driver's door, plate QWE 4RT"
  std::string born;  // the owner's date of birth and sex, for the match
  std::string owner; // who it really leads to ("" nobody): only told once it's matched
  Stage stage = Stage::Bagged;
  double began = 0, due = 0; // the analysis
  bool county = false;       // done by the county lab: you don't have your own yet
  bool matched = false, counted = false; // counted: it has had its points
  bool theirs = false; // its owner is somebody you had to do with, not only a name on a car
  bool closed = false; // the case it stood behind has been heard: it's done its work
};

// Whose prints and DNA the state has: anyone arrested before or wanted, and everyone you've taken them from.
inline bool onFile(int priorArrests, bool wanted, bool taken)
{
  return priorArrests > 0 || wanted || taken;
}

inline std::string casings(int shots)
{
  return shots <= 1 ? "1 shell casing" : std::to_string(shots) + " shell casings";
}

inline const char* named(Kind k)
{
  switch (k)
  {
  case Kind::Casings: return "Shell casings";
  case Kind::Weapon: return "Dropped weapon";
  case Kind::Blood: return "Blood";
  case Kind::Trace: return "Something left behind";
  case Kind::Prints: return "Fingerprints";
  case Kind::Residue: return "Gunshot residue";
  case Kind::Breath: return "Breath test";
  case Kind::Wound: return "Blood";
  default: return "Seized property";
  }
}

// Does it go to the lab, or is it plain whose it is?
inline bool analyzed(Kind k)
{
  return k != Kind::Residue && k != Kind::Seized && k != Kind::Breath;
}

// The case it belongs to: everything from one place has the same number.
inline std::string caseNumber(const std::string& where)
{
  unsigned h = 2166136261u;
  for (char c : where)
    h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
  return "26-" + std::to_string(10000 + h % 90000);
}

inline bool isBlood(Kind k) { return k == Kind::Blood || k == Kind::Wound; }

// How long residue stays on somebody's hands.
inline bool residue(double lastShot, double now)
{
  return lastShot > 0 && now - lastShot < 15 * 60.0;
}

// What the analysis says.
inline std::string report(const Bag& b)
{
  if (b.kind == Kind::Seized)
    return b.owner.empty() ? std::string("Seized.") : "Taken from " + b.owner + ".";
  if (b.kind == Kind::Residue)
    return b.owner + " fired a gun not long ago.";
  if (b.kind == Kind::Breath)
    return b.owner + " blew this. The legal limit is 0.08.";
  const std::string found = isBlood(b.kind) ? "DNA" : b.kind == Kind::Casings ? "A print on a casing" : "Prints";
  if (b.owner.empty())
    return "Nothing on it that can be used.";
  if (!b.matched)
    return found + ", but nobody on file. If you scan the fingerprints of whoever it belongs to, it will match.";
  return found + (isBlood(b.kind) ? " from " : " of ") + b.owner + ".";
}

// The analysis is done. onFile: the state already has the owner's prints.
inline void finish(Bag& b, bool ownerOnFile)
{
  b.stage = Stage::Back;
  b.matched = !b.owner.empty() && ownerOnFile;
}

// NAME's prints were taken: what was analyzed without a match gets one. Returns the numbers of those bags.
inline std::vector<int> enrol(std::vector<Bag>& bags, const std::string& name)
{
  std::vector<int> out;
  for (Bag& b : bags)
    if (b.stage == Stage::Back && !b.matched && !b.owner.empty() && b.owner == name)
      b.matched = true, out.push_back(b.number);
  return out;
}

// How many bags stand behind a case against NAME. (A dead person's blood says who died, not who did it.)
inline int backing(const std::vector<Bag>& bags, const std::string& name)
{
  return int(std::count_if(bags.begin(), bags.end(), [&](const Bag& b) {
    return b.matched && !b.closed && b.owner == name && b.kind != Kind::Blood;
  }));
}

// ---- Looking for it ----
enum class Light
{
  None,
  Gun,  // on the gun you're aiming
  Torch // in your hand
};
struct Look
{
  float me[3] = {}, cam[3] = {}, dir[3] = {}; // you (on the ground), the camera and the way it looks
  float face[2] = {};                         // the way your body faces
  Light light = Light::None;
  bool aiming = false, dark = false;
};
// Would you see something lying AT? Up close always; by day what you look at; in the dark only what your light is on.
inline bool spots(const Look& l, const float at[3])
{
  const float mx = at[0] - l.me[0], my = at[1] - l.me[1], flat = std::hypot(mx, my);
  if (std::fabs(at[2] - l.me[2]) > 5.f)
    return false;
  if (flat < (l.dark ? 1.8f : 2.4f))
    return true;
  const float c[3] = {at[0] - l.cam[0], at[1] - l.cam[1], at[2] - l.cam[2]};
  const float away = std::max(0.01f, std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]));
  const float ahead = (c[0] * l.dir[0] + c[1] * l.dir[1] + c[2] * l.dir[2]) / away; // cosine
  if (!l.dark && flat < 9.f && ahead > 0.85f)
    return true;
  if (l.light == Light::None)
    return false;
  if (l.aiming || l.light == Light::Gun)
    return flat < 16.f && ahead > 0.955f; // 17 degrees
  return flat < 10.f && (mx * l.face[0] + my * l.face[1]) / flat > 0.87f; // held loosely: it lights what's before you
}
constexpr double kShowsItself = 150.0; // s you've looked around near it

// What you see at first sight.
inline const char* sight(Kind k, double age)
{
  switch (k)
  {
  case Kind::Casings: return age < 180.0 ? "Shell casings, still warm." : "Shell casings, cold by now.";
  case Kind::Weapon: return "A gun, lying on the ground.";
  case Kind::Blood: return "A pool of blood.";
  case Kind::Wound: return "Blood. Somebody was hurt here and got away.";
  default: return "Something doesn't belong here. Bag it.";
  }
}

// ---- Blood ----
constexpr double kBleeds = 100.0; // s, less and less
// Hurt enough to bleed: an eighth of all they have, since they were last whole.
inline bool wounded(int most, int now, int full) { return full > 0 && now > 0 && (most - now) * 8 >= full; }
// Metres to the next drop, SINCE seconds after the wound.
inline float spacing(double since) { return 1.6f + 3.4f * float(std::max(0.0, std::min(1.0, since / kBleeds))); }
// How far the rain has washed it away (1: gone), after WET seconds of the heaviest rain.
inline float washed(double wet, bool drop) { return float(std::max(0.0, std::min(1.0, wet / (drop ? 75.0 : 210.0)))); }
// Which way something lies.
inline const char* toward(float x, float y)
{
  static const char* const k[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
  float a = std::atan2(x, y) * 57.29578f + 22.5f;
  if (a < 0)
    a += 360.f;
  return k[int(a / 45.f) % 8];
}

// ---- What it does for your career ----
constexpr int kPerPerson = 3; // bags that earn points, for each person they lead to
constexpr int kVerdict = 10;  // a conviction your evidence stood behind
// Points for a bag that leads to somebody you had to do with. (Blood says who died: nothing to be earned there.)
inline int worth(Kind k)
{
  switch (k)
  {
  case Kind::Casings:
  case Kind::Weapon:
  case Kind::Wound:
  case Kind::Trace: return 5;
  case Kind::Prints:
  case Kind::Residue:
  case Kind::Breath: return 3;
  case Kind::Seized: return 2;
  default: return 0;
  }
}
// Marks bag NUMBER as counted and returns its points.
inline int count(std::vector<Bag>& bags, int number)
{
  const auto it = std::find_if(bags.begin(), bags.end(), [&](const Bag& b) { return b.number == number; });
  if (it == bags.end() || it->counted || !it->matched || !it->theirs || worth(it->kind) == 0)
    return 0;
  if (std::count_if(bags.begin(), bags.end(), [&](const Bag& b) { return b.counted && b.owner == it->owner; }) >= kPerPerson)
    return 0;
  it->counted = true;
  return worth(it->kind);
}

// ---- What's kept between games (evidence.txt) ----
constexpr size_t kBags = 40;
// PRINTS: whose prints and DNA the state has by now (of these owners).
inline std::string write(const std::vector<Bag>& bags, const std::vector<std::string>& prints, double now)
{
  std::string out;
  for (const Bag& b : bags)
  {
    if (b.closed)
      continue;
    out += "B|1"; // (the layout)
    for (const int v : {b.number, int(b.kind), int(b.stage), b.stage == Stage::Working ? std::max(0, int(b.due - now)) : 0, int(b.county),
                        int(b.matched), int(b.counted), int(b.theirs)})
      out += "|" + std::to_string(v);
    for (const std::string* s : {&b.what, &b.where, &b.when, &b.note, &b.born, &b.owner})
      out += "|" + rapsheet::clean(*s);
    out += "\n";
  }
  for (const std::string& p : prints)
    out += "T|" + rapsheet::clean(p) + "\n";
  return out;
}

// Lines it can't make sense of are skipped.
inline std::vector<Bag> read(const std::string& text, std::vector<std::string>* prints, double now)
{
  std::vector<Bag> out;
  for (std::string line : rapsheet::split(text, '\n'))
  {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    const std::vector<std::string> f = rapsheet::split(line, '|');
    const auto num = [&f](size_t i) { return std::atoi(f[i].c_str()); };
    if (f[0] == "T" && f.size() == 2 && !f[1].empty())
      prints->push_back(f[1]);
    if (f[0] != "B" || f.size() != 16 || f[1] != "1" || num(2) < 1 || num(3) < 0 || num(3) > int(Kind::Wound) || num(4) < 0 ||
        num(4) > int(Stage::Back))
      continue;
    Bag b;
    b.number = num(2), b.kind = Kind(num(3)), b.stage = Stage(num(4));
    b.county = num(6) != 0, b.matched = num(7) != 0, b.counted = num(8) != 0, b.theirs = num(9) != 0;
    if (b.stage == Stage::Working)
      b.began = now, b.due = now + std::max(0, std::min(num(5), 3600));
    b.what = f[10], b.where = f[11], b.when = f[12], b.note = f[13], b.born = f[14], b.owner = f[15];
    out.push_back(b);
  }
  if (out.size() > kBags)
    out.erase(out.begin(), out.end() - kBags);
  return out;
}

// The chance (in 100) that a prosecutor drops the case, with that much behind it: each bag takes a third off, three at most.
inline int dropChance(int chance, int bags)
{
  for (int i = 0; i < std::min(bags, 3); ++i)
    chance = chance * 2 / 3;
  return chance;
}

// Why a car is impounded, from what you know about it: the first that holds.
struct Car
{
  bool stolen = false, evidence = false, ownerArrested = false, run = false, unregistered = false, uninsured = false;
};
inline const char* reason(const Car& c)
{
  return c.stolen                   ? "Stolen: held for its owner"
         : c.evidence               ? "Held as evidence"
         : c.ownerArrested          ? "Driver arrested"
         : c.run && c.unregistered  ? "Not registered"
         : c.run && c.uninsured     ? "Not insured"
                                    : "Left where it can't stay";
}
} // namespace evidencerules
