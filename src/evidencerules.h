#pragma once

// Evidence, prints and impounds: what is plain logic about them, with no game calls (tests in third-eye/tests).

#include <algorithm>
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
  Breath   // a breath test over the limit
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
  const std::string found = b.kind == Kind::Blood ? "DNA" : b.kind == Kind::Casings ? "A print on a casing" : "Prints";
  if (b.owner.empty())
    return "Nothing on it that can be used.";
  if (!b.matched)
    return found + ", but nobody on file. If you scan the fingerprints of whoever it belongs to, it will match.";
  return found + (b.kind == Kind::Blood ? " from " : " of ") + b.owner + ".";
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
    return b.matched && b.owner == name && b.kind != Kind::Blood;
  }));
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
  case Kind::Trace: return 5;
  case Kind::Prints:
  case Kind::Residue:
  case Kind::Breath: return 3;
  case Kind::Seized: return 2;
  default: return 0;
  }
}
// Marks bag NUMBER as counted and returns its points. THEIRS: somebody you had to do with, not only a name on a car.
inline int count(std::vector<Bag>& bags, int number, bool theirs)
{
  const auto it = std::find_if(bags.begin(), bags.end(), [&](const Bag& b) { return b.number == number; });
  if (it == bags.end() || it->counted || !it->matched || !theirs || worth(it->kind) == 0)
    return 0;
  if (std::count_if(bags.begin(), bags.end(), [&](const Bag& b) { return b.counted && b.owner == it->owner; }) >= kPerPerson)
    return 0;
  it->counted = true;
  return worth(it->kind);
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
