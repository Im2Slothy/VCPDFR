#pragma once

// What counts toward the career, and for how much: plain logic with no game calls (career.cpp and court.cpp do the game side).

#include "chargelist.h"

#include <algorithm>
#include <string>
#include <vector>

namespace careerpay
{
constexpr double kShiftCounts = 600.0; // s on duty before a shift counts

// The first start with an older career: what it had done is everything on the record less what casual shifts did.
inline int own(int total, int casual)
{
  return std::max(0, total - std::max(0, casual));
}

// Small things earn points so many times in a while; after that they count, but earn nothing. It runs on from one shift to
// the next, so a new shift doesn't start it over.
constexpr double kWhile = 45.0 * 60.0;
constexpr size_t kStops = 10, kPapers = 8; // stops; tickets and warnings together
struct Allowance
{
  std::vector<double> at;
  bool take(double now, size_t most)
  {
    at.erase(std::remove_if(at.begin(), at.end(), [now](double t) { return now - t >= kWhile; }), at.end());
    if (at.size() >= most)
      return false;
    at.push_back(now);
    return true;
  }
};

// An arrest: worth all its points with something behind it, part of them until a conviction when there's only your word,
// and it's no arrest at all with no charge or nothing behind any of them. No proof looked at: all of it.
constexpr int kArrest = 10, kOnYourWord = 4;
struct Arrest
{
  bool counts = true;
  int later = 0; // points that wait for a conviction
};
inline Arrest arrest(const std::vector<std::string>& charges, const std::vector<chargelist::Proof>& proof)
{
  if (charges.empty() || charges.front().rfind("No charges", 0) == 0)
    return {false, 0};
  if (proof.empty())
    return {};
  const auto any = [&](chargelist::Proof p) { return std::find(proof.begin(), proof.end(), p) != proof.end(); };
  if (any(chargelist::Proof::Sure))
    return {};
  return any(chargelist::Proof::Word) ? Arrest{true, kArrest - kOnYourWord} : Arrest{false, 0};
}

// The shift that something happened in, counted or not yet.
inline int thisShift(int done, bool counted)
{
  return done + (counted ? 0 : 1);
}
} // namespace careerpay
