// Court: what happens after booking. Everyone you book (or a transport takes to jail) goes before a judge a few
// minutes later, and you hear how it went: charges dropped, a plea deal, a fine, probation, jail or prison, by
// how serious the charges are and the person's record. The cases are on the police computer, and kept in
// mods\vcpdfr\court.txt: one that's still to be heard is heard the next time you play. The verdict goes on the person's
// file (criminals.cpp), and whoever isn't sent to jail for it is free again.
#include "detective.h"
#include "history.h"
#include "courtfile.h"
#include "evidence.h"
#include "evidencerules.h"
#include "api.h"
#include "careerpay.h"
#include "police.h"

#include <algorithm>
#include <cctype>

namespace court
{
namespace
{
using courtfile::Case;
std::vector<Case> g_cases;
int g_convictions = 0;
bool g_loaded = false, g_unreadable = false;
double g_saveAt = 0;

std::wstring path()
{
  return core::dataDir() + L"court.txt";
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  std::string text;
  g_unreadable = !core::readText(path(), &text);
  if (g_unreadable)
    return core::log("court: court.txt could not be read: it's left as it is");
  g_cases = courtfile::read(text, core::now(), 60.0);
  const int left = int(std::count_if(g_cases.begin(), g_cases.end(), [](const Case& c) { return !c.decided; }));
  if (!g_cases.empty())
    core::log("court: %d case(s) on file, %d still to be heard", int(g_cases.size()), left);
}

// What stands behind each now goes with it: the bags may be gone by the hearing.
void save()
{
  g_saveAt = core::now() + 30.0;
  if (g_unreadable)
    return;
  for (Case& c : g_cases)
    if (!c.decided)
      c.bags = std::max(c.bags, evidence::backing(c.name));
  if (!core::writeText(path(), courtfile::write(g_cases, core::now())))
    core::log("court: could not save court.txt");
}

std::string lower(std::string s)
{
  for (char& c : s)
    c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// Whether they walk out of the courthouse: nothing left of the case, or a fine or probation.
bool walksOut(const Case& c)
{
  return !c.convicted || c.outcome.rfind("Fined", 0) == 0 || c.outcome.find("probation") != std::string::npos;
}

// How serious a charge is (points; 1 a minor offence, 10 the worst).
int weight(const std::string& charge)
{
  const std::string c = lower(charge);
  struct Rule
  {
    const char* word;
    int points;
  };
  static const Rule rules[] = {
      {"manslaughter", 8}, {"convicted felon", 5}, {"aggravated", 5}, {"arson", 5}, {"stalking", 3}, {"fraud", 3},
      {"paraphernalia", 1}, {"open container", 1}, {"careless", 1}, {"false name", 1}, {"loitering", 1},
      {"attempted murder", 9}, {"murder", 10}, {"homicide", 10}, {"kidnap", 9},       {"armed robbery", 7},
      {"robbery", 6},     {"carjack", 6},    {"shots", 6},            {"shooting", 6},     {"assault on a police", 5},
      {"battery on a law", 5}, {"discharging a firearm", 6}, {"controlled substance", 4},
      {"burglary", 4},    {"break-in", 4},   {"felony evading", 4},   {"stolen vehicle", 4}, {"grand theft", 4},
      {"trafficking", 5}, {"drug deal", 4},  {"weapon", 3},           {"brandish", 3},     {"assault", 3},
      {"firearm", 3},
      {"battery", 3},     {"domestic", 3},   {"dui", 3},              {"warrant", 3},      {"hit and run", 4},
      {"contraband", 2},  {"possession", 2}, {"resisting", 2},        {"vandalism", 2},    {"trespass", 1},
      {"shoplift", 1},    {"disorderly", 1}, {"license", 1},          {"drunk", 1},        {"panhandl", 1},
  };
  for (const Rule& r : rules)
    if (c.find(r.word) != std::string::npos)
      return r.points;
  return 2;
}

std::string months(int m)
{
  if (m >= 24 && m % 12 == 0)
    return core::fmt("%d years", m / 12);
  return core::fmt("%d month%s", m, m == 1 ? "" : "s");
}

void decide(Case& c)
{
  c.decided = true;
  // In career mode the judge looks at what there is behind each charge you added.
  const chargelist::Heard heard =
      chargelist::hear(c.charges, c.proof, career::investigator(), [] { return core::randFloat(0.f, 1.f); });
  if (!heard.out.empty())
    core::log("court: %s: thrown out: %s (%d with nothing behind them)", c.name.c_str(), chargelist::names(heard.out).c_str(),
              int(heard.bogus.size()));
  if (!heard.bogus.empty() && c.career)
    career::bogusCharges(chargelist::names(heard.bogus), severity(heard.bogus) >= 5);
  if (heard.stand.empty())
  {
    c.outcome = "Case thrown out";
    c.detail = "The judge found no evidence for " + chargelist::names(heard.out) + ".";
    return;
  }
  const std::string thrownOut = heard.out.empty() ? std::string() : " Thrown out, no evidence: " + chargelist::names(heard.out) + ".";
  int total = 0, worst = 0;
  for (const std::string& ch : heard.stand)
  {
    const int w = weight(ch);
    total += w;
    worst = std::max(worst, w);
  }
  // Most cases end in a plea; a thin case (one minor charge) may be dropped; a record makes it worse.
  const int score = worst + (total - worst) / 2 + std::min(c.priors, 4);
  int dropChance = heard.stand.size() == 1 && worst <= 2 ? 25 : worst <= 3 ? 8 : 3;
  // Drunk driving: the field test alone is an officer's word, a breath test is a number, and the two together hold.
  if (worst <= 3)
    for (const std::string& ch : heard.stand)
      if (ch.rfind("DUI (", 0) == 0)
      {
        const bool number = ch.find("BAC") != std::string::npos, field = ch.find("field") != std::string::npos;
        dropChance = number && field ? 2 : number ? std::min(dropChance, 8) : std::max(dropChance, 20);
        core::log("court: %s: drunk driving, breath test %d, field test %d: dropped in %d%% of cases", c.name.c_str(), number ? 1 : 0,
                  field ? 1 : 0, dropChance);
        break;
      }
  if (career::investigator())
    dropChance /= 2;
  const int bags = std::max(c.bags, evidence::backing(c.name));
  dropChance = evidencerules::dropChance(dropChance, bags);
  if (core::randInt(0, 99) < dropChance)
  {
    c.outcome = "Charges dropped";
    c.detail = core::chance(0.5f) ? "The prosecutor declined to file: not enough evidence."
                                  : "Dismissed at the first hearing.";
    return;
  }
  c.convicted = true;
  ++g_convictions;
  const bool plea = core::chance(0.7f);
  if (score <= 2)
    c.outcome = core::fmt("Fined $%d", core::randInt(2, 10) * 100);
  else if (score <= 4)
    c.outcome = core::chance(0.5f) ? core::fmt("%d months probation and a $%d fine", core::randInt(6, 18),
                                               core::randInt(3, 15) * 100)
                                   : core::fmt("%d days in county jail", core::randInt(10, 90));
  else if (score <= 7)
    c.outcome = core::fmt("%s in county jail", months(core::randInt(3, 12)).c_str());
  else if (score <= 10)
    c.outcome = core::fmt("%s in state prison", months(core::randInt(18, 60)).c_str());
  else
    c.outcome = core::fmt("%d years in state prison", core::randInt(6, 25));
  if (c.priors >= 3 && score >= 5)
    c.outcome += " (habitual offender)";
  c.detail = plea ? "Pleaded guilty" + std::string(heard.stand.size() > 1 ? " to the main charge, the rest dropped." : ".")
                  : "Found guilty at trial.";
  if (bags > 0)
    c.detail += " Your evidence backed it up.";
  if (c.career)
    if (const int earned = career::convicted(c.owed, bags > 0 ? evidencerules::kVerdict : 0))
      c.detail += core::fmt(" +%d career points.", earned);
  c.detail += thrownOut;
}
} // namespace

int severity(const std::vector<std::string>& charges)
{
  int worst = 1;
  for (const std::string& c : charges)
    worst = std::max(worst, weight(c));
  return std::min(worst, 10);
}

void file(const std::string& name, const std::vector<std::string>& charges, int priors,
          std::vector<chargelist::Proof> proof)
{
  evidence::booked(name); // (their prints are taken at the station, charged or not)
  // Nothing to answer for: released at the station, no case.
  if (charges.empty() || (charges.size() == 1 && charges[0].rfind("No charges", 0) == 0))
    return;
  if (detective::booked(name)) // (the prosecutor has it)
    return;
  load();
  Case c;
  c.name = name;
  c.charges = charges;
  c.proof = std::move(proof);
  c.priors = priors;
  c.career = career::enabled();
  c.owed = c.career ? careerpay::arrest(c.charges, c.proof).later : 0;
  c.hearingAt = core::now() + core::randFloat(150.f, 360.f);
  g_cases.push_back(c);
  courtfile::prune(g_cases);
  save();
  core::log("court: case filed against %s, %d charge(s), %d prior(s)", name.c_str(), int(charges.size()), priors);
}

void tick(double now)
{
  static double next = 0;
  if (now < next)
    return;
  next = now + 2.0;
  load();
  if (now >= g_saveAt && std::any_of(g_cases.begin(), g_cases.end(), [](const Case& c) { return !c.decided; }))
    save(); // (how long they still wait, and what's behind them by now)
  // Not in the middle of a chase or with the menu open: the verdict waits until you can read it.
  if (pursuit::active() || ui::isOpen())
    return;
  for (Case& c : g_cases)
    if (!c.decided && now >= c.hearingAt)
    {
      decide(c);
      evidence::closed(c.name);
      criminals::verdict(c.name, c.outcome, walksOut(c));
      if (c.convicted && !walksOut(c) && history::knows(c.name)) // (the paper has written about them: how it ended)
        history::add(historyrules::Kind::Convicted, c.name, c.outcome, "");
      save();
      core::log("court: %s: %s. %s", c.name.c_str(), c.outcome.c_str(), c.detail.c_str());
      api::emit("vcpdfr.court.verdict", core::fmt("{\"name\":%s,\"outcome\":%s,\"detail\":%s}",
                                                 api::json(c.name).c_str(), api::json(c.outcome).c_str(),
                                                 api::json(c.detail).c_str()));
      ui::toast("Court: " + c.name, {c.outcome + ".", c.detail}, 9.0);
      break; // one at a time
    }
}

void newCareer()
{
  load();
  for (Case& c : g_cases)
    if (!c.decided)
      c.career = false, c.owed = 0;
  save();
}

int convictions()
{
  return g_convictions;
}

void open()
{
  load();
  ui::push({"Court cases", [](ui::Items& items) {
              if (g_cases.empty())
              {
                items.push_back(ui::info("No cases yet", [] { return std::string(); },
                                         "Book someone at the station (or have a transport take them) and their case "
                                         "comes up a few minutes later."));
                return;
              }
              for (auto it = g_cases.rbegin(); it != g_cases.rend(); ++it)
              {
                const Case& c = *it;
                std::string list;
                for (const std::string& ch : c.charges)
                  list += (list.empty() ? "" : "; ") + ch;
                const double at = c.hearingAt;
                const bool decided = c.decided;
                const std::string outcome = c.outcome;
                items.push_back(ui::colored(
                    ui::info(c.name,
                             [decided, outcome, at] {
                               if (decided)
                                 return outcome;
                               const int s = std::max(0, int(at - core::now()));
                               return core::fmt("hearing in %d:%02d", s / 60, s % 60);
                             },
                             (decided ? c.detail + " " : std::string("Awaiting the hearing. ")) + "Charges: " + list +
                                 (c.priors ? core::fmt(". %d prior arrest%s.", c.priors, c.priors == 1 ? "" : "s")
                                           : std::string("."))),
                    !decided ? 0u : c.convicted ? ui::kGreen : ui::kAmber));
              }
            }});
}
} // namespace court
