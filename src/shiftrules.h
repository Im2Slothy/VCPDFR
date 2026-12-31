// Today's goal and the report card at the end of a shift: what they ask, what they're worth and what the sergeant says about
// it. Nothing of the game in here (third-eye/tests/career_test.cpp).
#pragma once

#include "heistrules.h"

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

namespace shiftrules
{
// ---- Today's goal ----
enum class Goal
{
  Stops,
  Calls,
  Solid,
  Tickets,
  Rights,
  Evidence,
  Wanted,
  Crew,
  Count
};
struct GoalInfo
{
  const char *title, *text;
  int need;
};
inline const GoalInfo& info(Goal g)
{
  static const GoalInfo k[int(Goal::Count)] = {
      {"Be seen out there", "Stop four people or cars.", 4},
      {"Answer the radio", "Finish three calls.", 3},
      {"Make one stick", "Book somebody with proof behind a charge.", 1},
      {"Paper that holds", "Write two tickets with something behind them.", 2},
      {"By the book", "Read two people their rights.", 2},
      {"Look down", "Bag three pieces of evidence.", 3},
      {"An old friend", "Bring in somebody with a BOLO out.", 1},
      {"Listen", "Find out something new about a street crew.", 1}};
  return k[std::max(0, std::min(int(Goal::Count) - 1, int(g)))];
}
struct Around // what there is to do
{
  bool wanted = false, crews = false;
  int shifts = 0; // done before this one
};
inline bool fits(Goal g, const Around& a)
{
  switch (g)
  {
  case Goal::Wanted: return a.wanted && a.shifts >= 1;
  case Goal::Crew: return a.crews && a.shifts >= 2;
  case Goal::Evidence: return a.shifts >= 1;
  default: return true;
  }
}
// Not the same as LAST (-1: there was none).
inline Goal pick(uint64_t seed, const Around& a, int last)
{
  if (a.shifts == 0 && last < 0)
    return Goal::Stops;
  std::vector<Goal> can;
  for (int i = 0; i < int(Goal::Count); ++i)
    if (i != last && fits(Goal(i), a))
      can.push_back(Goal(i));
  return can[size_t(heistrules::roll(seed, 3, int(can.size())))];
}
constexpr int kGoalPays = 25, kStreakPays = 5, kStreakMost = 4;
inline int goalPays(int streak) { return kGoalPays + kStreakPays * std::max(0, std::min(kStreakMost, streak)); } // STREAK: met before this one

// ---- The report card ----
struct Did
{
  int stops = 0, calls = 0, pursuits = 0;
  int arrests = 0, proven = 0; // PROVEN: with something behind a charge
  int rights = 0;
  int tickets = 0, held = 0, warnings = 0; // HELD: with something behind it
  int bags = 0, bolos = 0, leads = 0, complaints = 0;
  int count(Goal g) const
  {
    switch (g)
    {
    case Goal::Stops: return stops;
    case Goal::Calls: return calls;
    case Goal::Solid: return proven;
    case Goal::Tickets: return held;
    case Goal::Rights: return rights;
    case Goal::Evidence: return bags;
    case Goal::Wanted: return bolos;
    case Goal::Crew: return leads;
    default: return 0;
    }
  }
  int work() const { return calls * 3 + arrests * 3 + pursuits * 2 + stops + tickets + warnings + bags + bolos * 2 + leads * 2; }
};
struct Mark
{
  const char* what;
  int score; // 0..100
  std::string how;
};
inline std::vector<Mark> marks(const Did& d)
{
  std::vector<Mark> m;
  const auto of = [](int part, int all) { return std::to_string(part) + " of " + std::to_string(all); };
  if (d.work() > 0)
    m.push_back({"Work", std::min(100, 50 + 4 * d.work()), std::to_string(d.calls) + (d.calls == 1 ? " call, " : " calls, ") + std::to_string(d.stops) + (d.stops == 1 ? " stop" : " stops")});
  if (d.arrests > 0)
  {
    m.push_back({"Proof", 40 + 60 * std::min(d.proven, d.arrests) / d.arrests, of(std::min(d.proven, d.arrests), d.arrests) + " arrests"});
    m.push_back({"Rights read", 40 + 60 * std::min(d.rights, d.arrests) / d.arrests, of(std::min(d.rights, d.arrests), d.arrests) + " arrests"});
  }
  if (d.tickets > 0)
    m.push_back({"Tickets", 40 + 60 * std::min(d.held, d.tickets) / d.tickets, of(std::min(d.held, d.tickets), d.tickets) + " hold up"});
  if (d.complaints > 0)
    m.push_back({"Conduct", std::max(0, 50 - 25 * (d.complaints - 1)), std::to_string(d.complaints) + (d.complaints == 1 ? " complaint" : " complaints")});
  return m;
}
inline char grade(int score) { return score >= 90 ? 'A' : score >= 75 ? 'B' : score >= 55 ? 'C' : 'D'; }
inline int overall(const Did& d) // -1: nothing to go by
{
  const std::vector<Mark> m = marks(d);
  if (m.empty())
    return -1;
  int sum = 0;
  for (const Mark& one : m)
    sum += one.score;
  return sum / int(m.size());
}
inline int pays(const Did& d)
{
  const int s = overall(d);
  if (s < 0)
    return 0;
  const char g = grade(s);
  const int full = g == 'A' ? 30 : g == 'B' ? 18 : g == 'C' ? 8 : 0;
  return d.work() >= 6 ? full : full / 2;
}
// What the sergeant has to say: about the weakest thing when there is one, else about the work.
inline std::string remark(const Did& d, uint64_t seed)
{
  const std::vector<Mark> m = marks(d);
  const auto one = [&](std::initializer_list<const char*> l) { return std::string(*(l.begin() + heistrules::roll(seed, 9, int(l.size())))); };
  if (m.empty())
    return one({"Quiet one. I'll take it.", "Nothing happened? Write that down, nobody will believe it."});
  const Mark* low = &m.front();
  for (const Mark& x : m)
    if (x.score < low->score)
      low = &x;
  const std::string w = low->what;
  if (low->score < 75)
  {
    if (w == "Conduct")
      return one({"My phone rang about you today. I don't like it when it does that.", "Somebody filed a complaint. Let's not make it a habit."});
    if (w == "Proof")
      return one({"Your word is good with me. A judge wants more.", "Bag it, film it, write it down. Then cuff them."});
    if (w == "Rights read")
      return one({"You forgot the rights. A lawyer won't.", "The card with their rights on it? Use it."});
    if (w == "Tickets")
      return one({"Half those tickets won't see the month out. Write what you saw.", "Don't write what you think. Write what the plate says."});
    return one({"Slow start. There's a city out there.", "Short one today. More tomorrow."});
  }
  if (overall(d) >= 90)
    return one({"That's how it's done. Go home, you've earned it.", "I read your reports twice. For fun.", "Keep this up and you'll have my chair."});
  return one({"Solid work. See you tomorrow.", "Good shift. Get some sleep.", "No complaints from me. That's a compliment."});
}

// ---- The last twenty ----
constexpr size_t kKept = 20;
struct Card
{
  long long when = 0;
  int minutes = 0, score = -1, points = 0, goal = 0;
  bool met = false;
  Did did;
};
struct Book
{
  int streak = 0, best = 0, last = -1; // LAST: the goal before this one
  std::vector<Card> cards;             // newest last
};
inline void close(Book& b, const Card& c) // a shift that counted is over
{
  b.streak = c.met ? b.streak + 1 : 0;
  b.best = std::max(b.best, b.streak);
  b.last = c.goal;
  b.cards.push_back(c);
  if (b.cards.size() > kKept)
    b.cards.erase(b.cards.begin(), b.cards.end() - std::ptrdiff_t(kKept));
}
inline std::string write(const Book& b)
{
  std::ostringstream o;
  o << "streak " << b.streak << " " << b.best << " " << b.last << "\n";
  for (const Card& c : b.cards)
  {
    const Did& d = c.did;
    o << "card " << c.when << " " << c.minutes << " " << c.score << " " << c.points << " " << c.goal << " " << (c.met ? 1 : 0);
    for (int v : {d.stops, d.calls, d.pursuits, d.arrests, d.proven, d.rights, d.tickets, d.held, d.warnings, d.bags, d.bolos, d.leads, d.complaints})
      o << " " << v;
    o << "\n";
  }
  return o.str();
}
inline Book read(const std::string& text)
{
  Book b;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line))
  {
    std::istringstream l(line);
    std::string what;
    l >> what;
    if (what == "streak")
    {
      int s = 0, best = 0, last = -1;
      if (l >> s >> best >> last)
        b.streak = std::max(0, s), b.best = std::max(b.streak, best), b.last = last >= 0 && last < int(Goal::Count) ? last : -1;
    }
    else if (what == "card")
    {
      Card c;
      Did& d = c.did;
      int met = 0;
      if (!(l >> c.when >> c.minutes >> c.score >> c.points >> c.goal >> met))
        continue;
      bool whole = c.goal >= 0 && c.goal < int(Goal::Count);
      for (int* v : {&d.stops, &d.calls, &d.pursuits, &d.arrests, &d.proven, &d.rights, &d.tickets, &d.held, &d.warnings, &d.bags, &d.bolos, &d.leads, &d.complaints})
        whole = whole && bool(l >> *v) && *v >= 0;
      c.met = met != 0;
      if (whole)
        b.cards.push_back(c);
    }
  }
  if (b.cards.size() > kKept)
    b.cards.erase(b.cards.begin(), b.cards.end() - std::ptrdiff_t(kKept));
  return b;
}
} // namespace shiftrules
