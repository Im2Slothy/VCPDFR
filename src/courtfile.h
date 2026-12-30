#pragma once

// The court's cases as they're kept between games (court.txt). Plain logic with no game calls (court.cpp does the rest).

#include "chargelist.h"
#include "rapsheet.h"

#include <algorithm>
#include <string>
#include <vector>

namespace courtfile
{
constexpr size_t kCases = 30;

struct Case
{
  std::string name;
  std::vector<std::string> charges;
  std::vector<chargelist::Proof> proof; // career mode: what backs each up (empty: nobody looks)
  int priors = 0;
  double hearingAt = 0; // on the game's clock; in the file it's the seconds left
  bool decided = false;
  std::string outcome; // "Sentenced to 18 months in state prison"
  std::string detail;  // the plea, which charges stuck
  bool convicted = false;
  bool career = false; // filed with career mode on: it's worth points
  int owed = 0;        // points of the arrest that wait for a conviction
  int bags = 0;        // evidence that stood behind it when it was last looked at
};

// Too many: the oldest one already heard goes (a pending one would vanish without a verdict).
inline void prune(std::vector<Case>& cases)
{
  while (cases.size() > kCases)
  {
    const auto old = std::find_if(cases.begin(), cases.end(), [](const Case& c) { return c.decided; });
    cases.erase(old != cases.end() ? old : cases.begin());
  }
}

inline std::string write(const std::vector<Case>& cases, double now)
{
  std::string out;
  for (const Case& c : cases)
  {
    const auto n = [&out](int v) { out += "|" + std::to_string(v); };
    out += "C|1"; // (the layout)
    n(c.decided ? 0 : std::max(0, int(c.hearingAt - now)));
    n(c.decided), n(c.convicted), n(c.career), n(c.owed), n(c.priors), n(c.bags);
    for (const std::string* s : {&c.name, &c.outcome, &c.detail})
      out += "|" + rapsheet::clean(*s);
    out += "\n";
    for (size_t i = 0; i < c.charges.size(); ++i)
    {
      out += "G";
      n(i < c.proof.size() ? int(c.proof[i]) : -1);
      out += "|" + rapsheet::clean(c.charges[i]) + "\n";
    }
  }
  return out;
}

// Lines it can't make sense of are skipped. A pending case is heard SOONEST seconds from now at the earliest.
inline std::vector<Case> read(const std::string& text, double now, double soonest)
{
  std::vector<Case> out;
  bool open = false;
  for (std::string line : rapsheet::split(text, '\n'))
  {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    const std::vector<std::string> f = rapsheet::split(line, '|');
    const auto num = [&f](size_t i) { return std::atoi(f[i].c_str()); };
    if (f[0] == "C")
    {
      open = f.size() == 12 && f[1] == "1";
      if (!open)
        continue;
      Case c;
      c.hearingAt = now + std::max(soonest, double(std::min(num(2), 3600)));
      c.decided = num(3) != 0, c.convicted = num(4) != 0, c.career = num(5) != 0;
      c.owed = std::max(0, num(6)), c.priors = num(7), c.bags = std::max(0, num(8));
      c.name = f[9], c.outcome = f[10], c.detail = f[11];
      out.push_back(c);
    }
    else if (f[0] == "G" && f.size() == 3 && open)
    {
      Case& c = out.back();
      c.charges.push_back(f[2]);
      const int p = num(1);
      if (p >= 0 && p <= int(chargelist::Proof::None) && c.proof.size() + 1 == c.charges.size())
        c.proof.push_back(chargelist::Proof(p));
    }
  }
  prune(out);
  return out;
}
} // namespace courtfile
