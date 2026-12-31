// Every shift with career mode on has one goal, and a report card when it's over: what you did, how well it holds up, and what
// the sergeant thinks of it. A goal pays more the more of them in a row you've met. Nothing here can cost you anything.
#include "shiftcard.h"
#include "unfinished.h"

#include "api.h"
#include "crews.h"
#include "police.h"
#include "radio.h"
#include "shiftrules.h"
#include "training.h"

#include <ctime>

namespace shiftcard
{
namespace
{
using namespace shiftrules;
Book g_book;
bool g_loaded = false, g_on = false, g_told = false, g_met = false, g_swapped = false;
Goal g_goal = Goal::Stops;
Did g_did;
double g_since = 0;
std::vector<std::string> g_lines;

bool g_unread = false; // it's there but couldn't be read: it isn't written over
std::wstring path() { return core::dataDir() + L"shifts.txt"; }
void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  std::string text;
  g_unread = !core::readText(path(), &text);
  g_book = read(text);
}

Around around()
{
  Around a;
  a.wanted = criminals::wanted() > 0, a.crews = crews::enabled;
  a.shifts = int(g_book.cards.size());
  return a;
}
uint64_t seed(int salt) { return heistrules::mix(uint64_t(std::time(nullptr)) * 131ull + uint64_t(salt)); }

// What the duty record counts by itself is taken from there.
const Did& did()
{
  const duty::Stats& s = duty::shift();
  g_did.stops = s.stops, g_did.calls = s.callouts, g_did.pursuits = s.pursuits, g_did.warnings = s.warnings;
  return g_did;
}
bool live() { return g_on && unfinished::on && career::enabled(); }
} // namespace

void started()
{
  load();
  g_did = Did{};
  g_on = true, g_told = g_met = g_swapped = false;
  g_lines.clear();
  g_since = core::now();
  g_goal = pick(seed(1), around(), g_book.last);
  if (live())
    core::log("shift: today's goal: %s", info(g_goal).title);
}

void tick(double now)
{
  static double s_next = 0;
  if (!live() || now < s_next)
    return;
  s_next = now + 1.0;
  if (!g_told && now - g_since > 45.0 && !training::underWay() && !callouts::pending() && !callouts::active() && !pursuit::active() && !ui::isOpen())
  {
    g_told = true;
    ui::toast(std::string("Today: ") + info(g_goal).title, {info(g_goal).text, core::fmt("Worth %d points for your career.", goalPays(g_book.streak))}, 8.0);
  }
  if (g_met || did().count(g_goal) < info(g_goal).need)
    return;
  g_met = g_told = true;
  const int points = goalPays(g_book.streak);
  career::award(points);
  std::vector<std::string> l = {info(g_goal).title, core::fmt("%d points for your career.", points)};
  if (g_book.streak > 0)
    l.push_back(core::fmt("%d shifts in a row.", g_book.streak + 1));
  ui::toast("Today's goal: done", l, 8.0);
  core::log("shift: the goal is met, %d points", points);
  api::emit("vcpdfr.career.goal", core::fmt("{\"goal\":%s,\"points\":%d}", api::json(info(g_goal).title).c_str(), points));
}

void ended(bool counted, int minutes)
{
  g_lines.clear();
  if (!live())
  {
    g_on = false;
    return;
  }
  g_on = false;
  if (!counted)
    return;
  Card c;
  c.when = (long long)std::time(nullptr), c.minutes = minutes, c.goal = int(g_goal), c.met = g_met, c.did = did();
  c.score = overall(c.did), c.points = pays(c.did);
  close(g_book, c);
  if (!g_unread)
    core::writeText(path(), write(g_book));
  career::award(c.points);
  g_lines.push_back(c.score < 0 ? std::string("Report card: a quiet one") : c.points > 0 ? core::fmt("Report card: %c, %d points", grade(c.score), c.points) : core::fmt("Report card: %c", grade(c.score)));
  g_lines.push_back(std::string("Goal: ") + info(g_goal).title + (c.met ? g_book.streak > 1 ? core::fmt(", done. %d in a row.", g_book.streak) : std::string(", done.") : std::string(", not this time.")));
  g_lines.push_back("Sergeant: \"" + remark(c.did, seed(2)) + "\"");
  core::log("shift: report card %d, %d points, goal %s", c.score, c.points, c.met ? "met" : "not met");
}

std::vector<std::string> lines() { return g_lines; }

void booked(bool proven) { ++g_did.arrests, g_did.proven += proven ? 1 : 0; }
void rights() { ++g_did.rights; }
void ticket(bool backed) { ++g_did.tickets, g_did.held += backed ? 1 : 0; }
void bagged() { ++g_did.bags; }
void bolo() { ++g_did.bolos; }
void lead() { ++g_did.leads; }
void complaint() { ++g_did.complaints; }

bool goal(std::string* what, int* have, int* need)
{
  if (!live())
    return false;
  load();
  const GoalInfo& k = info(g_goal);
  *what = k.title, *need = k.need, *have = g_met ? k.need : std::min(k.need, did().count(g_goal));
  return true;
}

void goalRow(ui::Items& items)
{
  load();
  if (!live())
    return;
  const GoalInfo& k = info(g_goal);
  const int n = std::min(k.need, did().count(g_goal));
  const std::string value = g_met ? std::string("Done") : core::fmt("%d of %d", n, k.need);
  const float part = g_met ? 1.f : float(n) / float(k.need);
  ui::Item it = ui::link(std::string("Today: ") + k.title, k.text, [] {
    ui::push({"Today's goal", [](ui::Items& page) {
                const GoalInfo& g = info(g_goal);
                page.push_back(ui::colored(ui::info(g.title, [] { return g_met ? std::string("Done") : core::fmt("%d of %d", std::min(info(g_goal).need, did().count(g_goal)), info(g_goal).need); }, g.text), g_met ? ui::kGreen : 0u));
                page.push_back(ui::info("Worth", [] { return core::fmt("%d points", goalPays(g_book.streak)); }, "More for every shift in a row you make it."));
                page.push_back(ui::info("In a row", [] { return core::fmt("%d, best %d", g_book.streak, g_book.best); }));
                if (!g_met && !g_swapped)
                  page.push_back(ui::action("Give me another one", "Once a shift.", [] {
                    g_swapped = g_told = true;
                    g_goal = pick(seed(3), around(), int(g_goal));
                  }));
              }});
  });
  it.value = [value] { return value; };
  it.bar = [part] { return part; };
  items.push_back(ui::colored(it, g_met ? ui::kGreen : 0u));
}

void cardsRow(ui::Items& items)
{
  if (!unfinished::on)
    return;
  load();
  ui::Item it = ui::link("Report cards", "How your last shifts went.", [] {
    ui::push({"Report cards", [](ui::Items& page) {
                if (g_book.cards.empty())
                  page.push_back(ui::info("None yet", [] { return std::string(); }, "You get one at the end of every shift of ten minutes or more."));
                for (size_t n = g_book.cards.size(); n-- > 0;)
                {
                  const Card c = g_book.cards[n];
                  const std::time_t t = std::time_t(c.when);
                  char day[32] = "";
                  std::tm tm{};
                  if (localtime_s(&tm, &t) == 0)
                    std::strftime(day, sizeof day, "%b %d, %H:%M", &tm);
                  ui::Item row = ui::link(day, core::fmt("%d minutes. Goal: %s%s", c.minutes, info(Goal(c.goal)).title, c.met ? ", done." : "."), [c] {
                    ui::push({"Report card", [c](ui::Items& one) {
                                for (const Mark& m : marks(c.did))
                                {
                                  const std::string how = std::string(1, grade(m.score)) + "  \xC2\xB7  " + m.how;
                                  one.push_back(ui::colored(ui::info(m.what, [how] { return how; }), m.score >= 75 ? ui::kGreen : m.score >= 55 ? ui::kAmber : ui::kRed));
                                }
                                one.push_back(ui::info(std::string("Goal: ") + info(Goal(c.goal)).title, [c] { return std::string(c.met ? "Done" : "Not done"); }));
                                one.push_back(ui::info("Points", [c] { return std::to_string(c.points + (c.met ? kGoalPays : 0)); }, "For the card and the goal, before what a row of them adds."));
                              }});
                  });
                  const std::string value = c.score < 0 ? "Quiet" : std::string(1, grade(c.score));
                  row.value = [value] { return value; };
                  page.push_back(ui::colored(row, c.score >= 75 ? ui::kGreen : c.score >= 55 ? ui::kAmber : c.score < 0 ? 0u : ui::kRed));
                }
              }});
  });
  const std::string value = g_book.cards.empty() ? "None yet" : g_book.cards.back().score < 0 ? "Quiet" : std::string("Last: ") + grade(g_book.cards.back().score);
  it.value = [value] { return value; };
  items.push_back(it);
}
} // namespace shiftcard
