// Career: rank from your record, specialist certifications with real effects, commendations, disciplinary hearings for
// misconduct, and transfers between departments. Kept in mods\vcpdfr\career.ini. Career mode is chosen when going on
// duty: with it off there are no ranks, perks, hearings or transfers, and the shift doesn't count toward your career.
// Equipment and special units (the plate reader, spikes, the K9...) open up with your record, cars with your rank:
// careerrules.h and carranks.h have the lists. What counts, and what it earns, is in careerpay.h.
// vcpdfr.ini: career_discipline=0 turns misconduct and hearings off, career_unlocks=0 opens everything from the start.
// What's held against you and what the board does about it is affairs.cpp's; who saw it and films it, witness.cpp's.
#include "jobs.h"
#include "storm.h"
#include "crews.h"
#include "shiftcard.h"
#include "training.h"
#include "affairs.h"
#include "carranks.h"
#include "fleet.h"
#include "police.h"
#include "radio.h"
#include "careerpay.h"
#include "careerrules.h"
#include "witness.h"

#include <ctime>

namespace career
{
namespace
{
using careerrules::Cert;
using careerrules::Kit;

struct State
{
  int bolo = 0, assists = 0, evidence = 0, bonus = 0, penalty = 0, rankSeen = -1;
  int certs = 0, awards = 0; // bits
  int kit = -1;              // bits: what's been unlocked (-1: a career from before there was anything to unlock)
  int transferShift = -100;
  long long transferAt = 0;
  duty::Stats own;  // done with career mode on (duty::career() is everything you've ever done)
  int unpaid = 0;   // points held back
  std::string department, transferTo;
} g;
bool g_loaded = false, g_unlocks = true;
bool g_unreadable = false; // the file is there but couldn't be read: never written over
bool g_older = false;      // ... or it's from before the career kept its own count: copied before the first change
bool g_mode = true;       // career mode: your choice when going on duty

careerpay::Allowance g_stops, g_papers; // what small things still earn
double g_onDuty = 0;      // s of this shift
bool g_shiftCounted = false;
std::vector<std::pair<Ped, double>> g_threats; // hostile or armed lately: force against them is justified
std::vector<std::pair<Ped, int>> g_judged;     // 1 injury counted, 2 death counted
std::vector<Ped> g_clean;                        // seen unhurt on this shift
std::vector<std::pair<Ped, double>> g_fresh;   // hurt just now, and when: looked at again before it counts

struct Figure
{
  const char* key;
  int duty::Stats::*stat;
};
// In career.ini as own_arrests, and as casual_arrests what's left out of the career: an older version goes by that.
const Figure kFigures[] = {{"arrests", &duty::Stats::arrests},   {"citations", &duty::Stats::citations},
                           {"warnings", &duty::Stats::warnings}, {"callouts", &duty::Stats::callouts},
                           {"stops", &duty::Stats::stops},       {"pursuits", &duty::Stats::pursuits},
                           {"shifts", &duty::Stats::shifts}};

long long wall()
{
  return (long long)std::time(nullptr);
}

std::wstring path()
{
  return core::dataDir() + L"career.ini";
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(core::iniPath());
  g_unlocks = ini.geti("career_unlocks", 1) != 0;
  core::Ini c;
  c.load(path());
  g_unreadable = c.unread;
  if (g_unreadable)
    core::log("career: career.ini could not be read: it's left as it is, and nothing of this game is kept in it");
  g.bolo = c.geti("bolo", 0), g.assists = c.geti("assists", 0);
  g.evidence = c.geti("evidence", 0);
  g.bonus = c.geti("bonus", 0), g.penalty = c.geti("penalty", 0);
  g.rankSeen = c.geti("rank_seen", -1);
  g.certs = c.geti("certs", 0), g.awards = c.geti("awards", 0);
  g.kit = c.geti("unlocked", -1);
  g.transferShift = c.geti("transfer_shift", -100);
  g.transferAt = std::atoll(c.get("transfer_at", "0").c_str());
  g.department = c.get("department"), g.transferTo = c.get("transfer_to");
  g_mode = c.geti("mode", 1) != 0;
  g.unpaid = std::max(0, c.geti("unpaid", 0));
  g_older = c.geti("version", 1) < 2;
  for (const Figure& f : kFigures)
    g.own.*(f.stat) = g_older ? careerpay::own(ini.geti(std::string("career_") + f.key, 0), c.geti(std::string("casual_") + f.key, 0))
                              : std::max(0, c.geti(std::string("own_") + f.key, 0));
  if (g_older)
    core::log("career: an older file: %d arrests, %d calls, %d shifts are the career's own", g.own.arrests, g.own.callouts, g.own.shifts);
  affairs::load(ini, c);
}

void save()
{
  if (g_unreadable)
    return;
  if (g_older)
  {
    // Once, as it was. (There already: that's the one to keep.)
    CopyFileW(path().c_str(), (core::dataDir() + L"career-before-2.ini").c_str(), TRUE);
    g_older = false;
  }
  core::Ini c;
  c.load(path());
  c.seti("bolo", g.bolo), c.seti("assists", g.assists);
  c.seti("evidence", g.evidence);
  c.seti("bonus", g.bonus), c.seti("penalty", g.penalty);
  c.seti("rank_seen", g.rankSeen);
  c.seti("certs", g.certs), c.seti("awards", g.awards), c.seti("unlocked", g.kit);
  c.seti("transfer_shift", g.transferShift);
  c.set("transfer_at", std::to_string(g.transferAt));
  c.set("department", g.department), c.set("transfer_to", g.transferTo);
  c.seti("mode", g_mode ? 1 : 0);
  c.seti("version", 2), c.seti("unpaid", g.unpaid);
  for (const Figure& f : kFigures)
  {
    // (vcpdfr.ini started over: at least what the career has.)
    int& all = duty::career().*(f.stat);
    all = std::max(all, g.own.*(f.stat));
    c.seti(std::string("own_") + f.key, g.own.*(f.stat));
    c.seti(std::string("casual_") + f.key, all - g.own.*(f.stat));
  }
  affairs::save(c);
  c.save(path());
}

int awardCount()
{
  int n = 0;
  for (int i = 0; i < careerrules::kAwards; ++i)
    n += (g.awards >> i) & 1;
  return n;
}

careerrules::Sheet sheet()
{
  const duty::Stats& s = g.own;
  careerrules::Sheet out;
  out.arrests = s.arrests, out.citations = s.citations, out.warnings = s.warnings, out.callouts = s.callouts;
  out.stops = s.stops, out.pursuits = s.pursuits, out.shifts = s.shifts;
  out.bolo = g.bolo, out.assists = g.assists, out.commendations = awardCount();
  out.evidence = g.evidence;
  out.bonus = g.bonus, out.penalty = g.penalty, out.unpaid = g.unpaid;
  return out;
}

int rankNow()
{
  const careerrules::Sheet s = sheet();
  return std::min(careerrules::rankFor(careerrules::xp(s), s.shifts), affairs::topRank());
}

struct RankedCar
{
  std::string name;
  int rank;
};
// The marked cars of a department (its key) and the rank each takes.
std::vector<RankedCar> carsOf(const std::string& key)
{
  std::vector<std::string> names;
  for (const fleet::Model& m : fleet::agencyModels(key))
    names.push_back(m.name);
  const std::vector<int> need = carranks::needed(names);
  std::vector<RankedCar> out;
  for (size_t i = 0; i < names.size(); ++i)
    out.push_back({names[i], need[i]});
  return out;
}

// The equipment that opens with the ranks FROM to TO.
std::string gearFrom(int from, int to)
{
  std::string out;
  for (int i = 0; i < int(Kit::Count); ++i)
  {
    const careerrules::Issue& k = careerrules::issue(Kit(i));
    if (!careerrules::isUndercover(Kit(i)) && careerrules::byRank(Kit(i)) && k.rank >= from && k.rank <= to)
      out += (out.empty() ? "" : ", ") + std::string(k.name);
  }
  return out;
}

// What opens with the ranks FROM to TO: your department's cars and the undercover ones.
std::string carsFrom(int from, int to)
{
  std::string out;
  const auto add = [&](const std::string& name, int rank) {
    if (rank >= from && rank <= to)
      out += (out.empty() ? "" : ", ") + name;
  };
  for (const RankedCar& c : carsOf(duty::departmentKey()))
    add(c.name, c.rank);
  for (int i = 0; i < careerrules::kUndercover; ++i)
    add(careerrules::issue(careerrules::undercover(i)).name, careerrules::issue(careerrules::undercover(i)).rank);
  return out;
}

void progress()
{
  const careerrules::Sheet s = sheet();
  const bool first = g.rankSeen < 0; // a career from before this: what's already earned is taken as read
  bool changed = false;
  for (int i = 0; i < careerrules::kAwards; ++i)
  {
    const careerrules::Award& a = careerrules::award(i);
    if ((g.awards >> i) & 1 || s.*(a.stat) < a.need)
      continue;
    g.awards |= 1 << i;
    changed = true;
    if (!first)
      ui::toast("Commendation", {a.title}, 8.0);
  }
  // What the record has opened. A career from before there was anything to unlock: what it earned is there already.
  const bool before = g.kit < 0;
  if (before)
    g.kit = 0, changed = true;
  std::vector<std::string> opened; // (several at once, from a record made before there was that much to unlock: one toast)
  std::string gives;
  for (int i = 0; i < int(Kit::Count); ++i)
  {
    if (careerrules::byRank(Kit(i)) || (g.kit >> i) & 1 || !careerrules::reached(Kit(i), s, 0))
      continue; // (what goes by your rank: below)
    g.kit |= 1 << i;
    changed = true;
    const careerrules::Issue& k = careerrules::issue(Kit(i));
    core::log("career: unlocked: %s%s", k.name, before ? " (already earned)" : "");
    if (before || !g_unlocks)
      continue;
    opened.push_back(k.name);
    gives = k.gives;
  }
  if (opened.size() == 1)
  {
    ui::toast("Unlocked: " + opened[0], {gives}, 9.0);
  }
  else if (!opened.empty())
  {
    opened.push_back("See My shift in the police menu.");
    ui::toast("Unlocked", opened, 10.0);
  }
  const int r = rankNow();
  if (first)
    g.rankSeen = r, changed = true;
  else if (r > g.rankSeen)
  {
    std::vector<std::string> lines = {std::string("You've made ") + careerrules::rank(r).name + "."};
    if (const std::string cars = carsFrom(g.rankSeen + 1, r); g_unlocks && !cars.empty())
      lines.push_back(core::fmt("You can now drive: %s.", cars.c_str()));
    if (const std::string gear = gearFrom(g.rankSeen + 1, r); g_unlocks && !gear.empty())
      lines.push_back(core::fmt("Unlocked: %s.", gear.c_str()));
    g.rankSeen = r;
    changed = true;
    ui::toast("Promotion", lines, 10.0);
    radio::say(core::fmt("%s, congratulations on making %s.", radio::callsignSpoken().c_str(), careerrules::rank(r).name));
  }
  if (changed)
    save();
}

bool threat(const Ped& p)
{
  for (const auto& t : g_threats)
    if (t.first == p)
      return true;
  return false;
}

// Force that nothing justified: someone you hurt or killed who hadn't been hostile or armed.
void watchForce(double now)
{
  // Just come on duty (or back from a gap): who's hurt already isn't this shift's doing.
  static double s_last = -100;
  const bool priming = now - s_last > 5.0;
  s_last = now;
  std::vector<Ped> hostile = callouts::hostiles();
  for (const auto& list : {pursuit::fighters(), scene::attackers(), scene::brawlers(), dispatch::hostiles()})
    hostile.insert(hostile.end(), list.begin(), list.end());
  std::vector<Ped> around = game::nearbyPeds(70.f, 48);
  for (const Ped& p : around)
    if (game::armed(p))
      hostile.push_back(p);
  for (const Ped& p : hostile)
  {
    bool had = false;
    for (auto& t : g_threats)
      if (t.first == p)
        t.second = now, had = true;
    if (!had)
      g_threats.push_back({p, now});
  }
  g_threats.erase(std::remove_if(g_threats.begin(), g_threats.end(),
                                 [now](const std::pair<Ped, double>& t) { return now - t.second > 60.0; }),
                  g_threats.end());
  for (const Ped& p : game::casualties(game::pos(game::me()), 70.f))
    around.push_back(p);
  const Vehicle car = game::myVehicle();
  if (priming)
    g_clean.clear();
  for (const Ped& p : around)
  {
    if (!game::exists(p) || !game::isHuman(p) || game::isPlayer(p) || game::isCop(p) || game::storyPed(p))
      continue;
    const bool byCar = game::exists(car) && game::damagedBy(p, car);
    if (!byCar && !game::damagedBy(p, game::me()))
    {
      // Seen unhurt on this shift: if you hurt them now, it is this shift's doing.
      if (!game::dead(p) && std::find(g_clean.begin(), g_clean.end(), p) == g_clean.end())
      {
        g_clean.push_back(p);
        if (g_clean.size() > 400)
          g_clean.erase(g_clean.begin());
      }
      continue;
    }
    int* judged = nullptr;
    for (auto& j : g_judged)
      if (j.first == p)
        judged = &j.second;
    const bool dead = game::dead(p);
    const int level = dead ? 2 : 1;
    const bool custody = contacts::inCustody(p);
    const bool justified = !custody && threat(p);
    const bool involved =
        !witness::saw(p) && // (somebody who saw it and stayed isn't one of your suspects)
        (contacts::known(p) || pursuit::involves(p) || pursuit::lost(p) || !callouts::reasonFor(p).empty());
    double hurtFor = 0;
    if (!dead && !(judged && *judged >= level))
    {
      auto f = std::find_if(g_fresh.begin(), g_fresh.end(), [&](const auto& e) { return e.first == p; });
      if (f == g_fresh.end())
      {
        if (g_fresh.size() > 100)
          g_fresh.erase(g_fresh.begin());
        g_fresh.push_back({p, now});
      }
      else
        hurtFor = now - f->second;
    }
    using careerrules::Finding;
    const Finding found = careerrules::judge(dead, judged ? *judged : 0, justified, involved, hurtFor);
    if (found == Finding::Nothing || found == Finding::Wait)
      continue;
    if (judged)
      *judged = level;
    else
      g_judged.push_back({p, level});
    if (g_judged.size() > 200)
      g_judged.erase(g_judged.begin());
    if (found == Finding::Settled)
      continue;
    // (The mark of your car or your blows stays on someone: one first seen already marked was hurt before.)
    if (priming || std::find(g_clean.begin(), g_clean.end(), p) == g_clean.end())
      continue;
    using iarules::Kind;
    witness::happened(p, dead ? custody ? Kind::Prisoner : byCar ? Kind::RunOver : Kind::Killed : byCar ? Kind::Struck : Kind::Hurt);
  }
}

void requestTransfer(const std::string& to)
{
  if (g.transferAt != 0)
    return core::notify("A transfer request is already being looked at.");
  if (rankNow() < 1)
    return core::notify("Probationary officers can't transfer yet. Make Officer first.");
  if (affairs::caseOpen())
    return core::notify("Not while a disciplinary case is open.");
  if (affairs::probation() > 0)
    return core::notify("Not while you're on probation.");
  if (sheet().shifts - g.transferShift < 2)
    return core::notify("Serve two shifts before asking to move again.");
  if (to == g.department)
    return core::notify("That's your department already.");
  g.transferTo = to;
  g.transferAt = wall() + core::randInt(90, 200);
  core::notify("Transfer request to %s filed.", to.c_str());
  save();
}
} // namespace

void tick(double now)
{
  static double s_watch = 0, s_slow = 0;
  if (!duty::on() || now < s_watch)
    return;
  s_watch = now + 0.25;
  load();
  static double s_last = 0;
  g_onDuty += std::max(0.0, std::min(1.0, now - s_last));
  s_last = now;
  if (!g_shiftCounted && g_onDuty >= careerpay::kShiftCounts)
  {
    g_shiftCounted = true;
    duty::countShift();
    core::log("career: ten minutes on duty: this shift counts%s", g_mode ? "" : " (career mode off: not toward the career)");
  }
  if (!g_mode)
    return;
  if (affairs::on())
    watchForce(now);
  affairs::tick(now);
  shiftcard::tick(now);
  if (now < s_slow)
    return;
  s_slow = now + 3.0;
  if (g.department.empty() && !affairs::relieved()) // (they've just let you go: the next one takes you on)
    g.department = duty::department(), save();
  progress();
  if (g.transferAt != 0 && wall() >= g.transferAt)
  {
    g.transferAt = 0;
    if (careerrules::transferApproved(rankNow(), affairs::reprimands(), core::randFloat(0.f, 1.f)))
    {
      g.department = g.transferTo;
      g.transferShift = thisShift();
      ui::toast("Transfer approved", {"From your next shift you're with " + g.department + "."}, 10.0);
    }
    else
      ui::toast("Transfer refused", {"Try again later. A clean record helps."}, 8.0);
    g.transferTo.clear();
    save();
  }
}

bool enabled()
{
  load();
  return g_mode;
}

void modeRow(ui::Items& items, std::function<void()> changed)
{
  load();
  items.push_back(ui::toggle("Career mode", &g_mode,
                             "On: ranks, certifications, hearings and transfers, and equipment and units that you unlock; this "
                             "shift counts toward them. Off: just play, with everything open; nothing this shift counts.",
                             [changed] {
                               save();
                               if (changed)
                                 changed();
                             }));
}

void shiftStarted()
{
  load();
  g_onDuty = 0;
  g_shiftCounted = false;
  affairs::shiftStarted();
  storm::shiftStarted();
  crews::shiftStarted();
  shiftcard::started();
  // (Who is hurt is looked at afresh. What's been reported stays reported.)
  g_judged.clear();
  g_clean.clear();
  g_fresh.clear();
  if (g_older)
    save();
}

void shiftEnded()
{
  load();
  shiftcard::ended(g_shiftCounted && !affairs::relieved(), int(g_onDuty / 60.0));
  affairs::shiftEnded();
}

std::string shiftLine()
{
  if (!enabled())
    return "Career mode off";
  return "Rank: " + rankName() + (g_shiftCounted ? "" : ". Under ten minutes: not a shift on your record.");
}

void boloArrest(const std::string& name, bool pays)
{
  load();
  if (!g_mode || !pays)
    return core::notify("BOLO closed: %s is in custody.", name.c_str());
  ++g.bolo;
  shiftcard::bolo();
  core::notify("BOLO closed: %s is in custody. Good work.", name.c_str());
  save();
}

void assisted(const std::string& unit)
{
  load();
  if (!g_mode)
    return;
  ++g.assists;
  core::notify("Assist logged: you backed up %s.", unit.c_str());
  save();
}

void counted(int duty::Stats::*what)
{
  load();
  if (!g_mode)
    return;
  ++(g.own.*what);
  // Small things earn only so much in a while.
  const double now = core::now();
  if (what == &duty::Stats::stops && !g_stops.take(now, careerpay::kStops))
    g.unpaid += careerrules::kPerStop;
  const bool ticket = what == &duty::Stats::citations;
  if ((ticket || what == &duty::Stats::warnings) && !g_papers.take(now, careerpay::kPapers))
    g.unpaid += ticket ? careerrules::kPerCitation : careerrules::kPerWarning;
  save();
}

void award(int points)
{
  load();
  if (!g_mode || points <= 0)
    return;
  g.bonus += points;
  save();
}

std::vector<Kit> giftable()
{
  std::vector<Kit> out;
  if (g_mode && g_unlocks)
    for (Kit k : {Kit::PlateReader, Kit::Spikes, Kit::Scanner, Kit::K9, Kit::Pit, Kit::Swat, Kit::Air})
      if (!unlocked(k) && affairs::withheld(k) == 0)
        out.push_back(k);
  return out;
}

void gift(Kit k)
{
  load();
  g.kit = std::max(0, g.kit) | 1 << int(k);
  core::log("career: %s, a present", careerrules::issue(k).name);
  save();
}

void ticketThrownOut()
{
  load();
  if (!g_mode)
    return;
  g.unpaid += careerrules::kPerCitation;
  save();
}

int convicted(int owed, int evidence)
{
  load();
  const int late = std::min(std::max(0, owed), g.unpaid);
  g.unpaid -= late;
  g.bonus += std::max(0, evidence);
  if (late + evidence > 0)
    core::log("career: a conviction: %d points of the arrest, %d for evidence", late, evidence);
  save();
  return late + std::max(0, evidence);
}

void booked(const std::vector<std::string>& charges, const std::vector<chargelist::Proof>& proof, const std::string& who)
{
  load();
  if (g_mode)
  {
    const careerpay::Arrest a = careerpay::arrest(charges, proof);
    if (a.counts)
      ++g.own.arrests, g.unpaid += a.later, shiftcard::booked(a.later == 0);
    else
      core::notify("Nothing backs up a charge against %s: this arrest doesn't count toward your career.", who.c_str());
    core::log("career: arrest of %s: %s, %d points wait for a conviction", who.c_str(), a.counts ? "counts" : "doesn't count", a.later);
    save();
  }
  // They may or may not complain about it.
  if (affairs::on() && (charges.empty() || charges.front().rfind("No charges", 0) == 0) && core::chance(0.5f))
    affairs::file(affairs::make(iarules::Kind::NoCharges, game::pos(game::me()), who), core::randFloat(60.f, 200.f));
}

void bogusCharges(const std::string& what, bool serious)
{
  if (!affairs::on())
    return;
  const bool reported = serious || core::chance(0.4f);
  core::log("career: charged someone with %s with nothing behind it: %s", what.c_str(), reported ? "reported" : "not reported");
  if (!reported)
    return;
  iarules::Allegation a = affairs::make(iarules::Kind::Bogus, game::pos(game::me()), "the judge", "a judge found nothing behind your charge of " + what);
  a.evidence = iarules::Evidence::Judge;
  a.points = serious ? 2 : 1;
  a.where.clear();
  affairs::file(a, core::randFloat(60.f, 200.f));
}

bool unlocked(Kit k)
{
  load();
  if (g_mode && affairs::withheld(k) > 0)
    return false;
  if (!g_mode || !g_unlocks)
    return true;
  // The job brings its own gear: a detective drives unmarked, whoever works the helicopter has it.
  if ((careerrules::isUndercover(k) && jobs::now() == jobrules::Job::Detective) || (k == Kit::Air && jobs::now() == jobrules::Job::Air))
    return true;
  if (g.kit >= 0 && ((g.kit >> int(k)) & 1)) // (what goes by rank is only in there when it was given to you)
    return true;
  return careerrules::reached(k, sheet(), careerrules::byRank(k) ? rankNow() : 0);
}

int carRank(const std::string& key, const std::string& name)
{
  for (const RankedCar& c : carsOf(key))
    if (c.name == name)
      return c.rank;
  return 0;
}

bool holdsRank(int need)
{
  load();
  return need <= 0 || !g_mode || !g_unlocks || rankNow() >= need;
}

bool mayDrive(uint64_t model)
{
  const std::string key = duty::departmentKey();
  for (const fleet::Model& m : fleet::agencyModels(key))
    if (m.key == model)
      return holdsRank(carRank(key, m.name));
  return true;
}

std::string unlockText(Kit k)
{
  if (const int left = affairs::withheld(k))
    return left == 1 ? std::string("withheld by the board for one more shift.") : core::fmt("withheld by the board for %d more shifts.", left);
  const careerrules::Issue& i = careerrules::issue(k);
  if (i.rank >= 0 && !careerrules::isUndercover(k))
    return core::fmt("unlocks when you make %s.", careerrules::rank(i.rank).name);
  if (i.rank >= 0)
    return core::fmt("that car takes the rank of %s.", careerrules::rank(i.rank).name);
  return core::fmt("unlocks at %d %s, you have %d.", i.need, i.unit, sheet().*(i.stat));
}

std::string progress(Kit k)
{
  if (affairs::withheld(k) > 0)
    return "Withheld";
  const careerrules::Issue& i = careerrules::issue(k);
  if (i.rank >= 0)
    return careerrules::rank(i.rank).name;
  return core::fmt("%d of %d %s", sheet().*(i.stat), i.need, i.unit);
}

bool standing(std::string* rank, std::string* next, float* part)
{
  load();
  if (!g_mode)
    return false;
  const careerrules::Sheet s = sheet();
  const int points = careerrules::xp(s), r = rankNow();
  *rank = careerrules::rank(r).name;
  *part = 1.f;
  *next = "The top rank";
  if (affairs::hold() > 0)
  {
    *next = affairs::hold() == 1 ? std::string("No promotion for 1 more shift") : core::fmt("No promotion for %d more shifts", affairs::hold());
    *part = 0.f;
    return true;
  }
  if (r + 1 >= careerrules::kRanks)
    return true;
  const careerrules::Rank &from = careerrules::rank(r), &to = careerrules::rank(r + 1);
  if (points < to.xp)
  {
    *next = core::fmt("%d of %d points to %s", points, to.xp, to.name);
    *part = float(points - from.xp) / float(to.xp - from.xp);
  }
  else
  {
    *next = core::fmt("%d of %d shifts to %s", s.shifts, to.shifts, to.name);
    *part = float(s.shifts) / float(to.shifts);
  }
  *part = std::max(0.f, std::min(1.f, *part));
  return true;
}

namespace
{
std::string upperFirst(std::string s)
{
  if (!s.empty())
    s[0] = char(toupper(static_cast<unsigned char>(s[0])));
  return s;
}
} // namespace

void lockedRows(ui::Items& items, std::initializer_list<Kit> kits)
{
  for (Kit k : kits)
  {
    if (unlocked(k))
      continue;
    const careerrules::Issue& i = careerrules::issue(k);
    if (affairs::withheld(k) > 0)
    {
      items.push_back(ui::colored(ui::info(i.name, [] { return std::string("Withheld"); },
                                           upperFirst(unlockText(k)) + " Your file is under Discipline on the MDT."),
                                  ui::kRed));
      continue;
    }
    if (i.rank >= 0)
    {
      items.push_back(ui::colored(ui::info(i.name, [i] { return std::string(careerrules::rank(i.rank).name); },
                                           core::fmt("Locked in career mode until you make %s. ", careerrules::rank(i.rank).name) + i.gives),
                                  ui::kGrey));
      continue;
    }
    const std::string value = core::fmt("%d of %d %s", sheet().*(i.stat), i.need, i.unit);
    items.push_back(ui::colored(ui::info(i.name, [value] { return value; },
                                         core::fmt("Locked in career mode until you have %d %s on your record. ", i.need, i.unit) + i.gives),
                                ui::kGrey));
  }
}

bool refused(Kit k)
{
  if (unlocked(k))
    return false;
  core::notify("%s: %s", careerrules::issue(k).name, unlockText(k).c_str());
  radio::say(core::fmt("%s, negative. You're not cleared to call for that yet.", radio::callsignSpoken().c_str()), true);
  return true;
}

void recovered()
{
  load();
  if (!g_mode)
    return;
  g.bonus += 10;
  save();
}

int evidence(int points, int finds)
{
  load();
  if (!g_mode || points <= 0)
    return 0;
  g.bonus += points;
  g.evidence += finds;
  core::log("career: %d points for evidence", points);
  save();
  return points;
}

bool has(Cert c)
{
  load();
  return g_mode && ((g.certs >> int(c)) & 1) && affairs::withheld(c) == 0;
}

int pursuitUnits()
{
  return has(Cert::Pursuit) ? 3 : 2;
}

float surrenderBonus()
{
  return has(Cert::Negotiator) ? 0.15f : 0.f;
}

int swatAccuracy()
{
  return has(Cert::Tactical) ? 85 : 70;
}

bool investigator()
{
  return has(Cert::Investigator);
}

std::string rankName()
{
  load();
  return careerrules::rank(rankNow()).name;
}

std::string homeDepartment()
{
  load();
  return g_mode ? g.department : std::string();
}

int suspendedSeconds()
{
  load();
  return g_mode ? affairs::suspendedSeconds() : 0;
}

// ---- What the board does (affairs.h) ----
void store()
{
  if (g_loaded) // (not while it's being read)
    save();
}

int rankIndex()
{
  return rankNow();
}

int shiftsDone()
{
  return sheet().shifts;
}

int thisShift()
{
  return careerpay::thisShift(shiftsDone(), g_shiftCounted);
}

bool earned(Kit k)
{
  if (careerrules::byRank(k))
    return !g_unlocks || careerrules::reached(k, sheet(), rankNow());
  return !g_unlocks || (g.kit >= 0 && ((g.kit >> int(k)) & 1));
}

bool certified(Cert c)
{
  return (g.certs >> int(c)) & 1;
}

void sanctioned(int points)
{
  const int before = g.rankSeen;
  g.penalty += points;
  g.rankSeen = rankNow();
  core::log("career: %d points off, rank %d, was %d", points, g.rankSeen, before);
}

// It starts over with what you've done so far left out of it. (The file as it was is kept beside it.)
void dismissed()
{
  const std::wstring kept = core::dataDir() + L"career-" + std::to_wstring(wall()) + L".ini";
  const bool copied = CopyFileW(path().c_str(), kept.c_str(), FALSE) != 0;
  core::log("career: dismissed: it starts over (the old file is %s)", copied ? "kept as career-<time>.ini" : "not kept: it couldn't be copied");
  State fresh;
  court::newCareer();
  fresh.kit = 0;
  fresh.rankSeen = 0;
  g = fresh;
}

namespace
{
void text(ui::Items& items, const std::string& name, const std::string& value, const std::string& desc, uint32_t color = 0u)
{
  items.push_back(ui::colored(ui::info(name, [value] { return value; }, desc), color));
}

int openKits(int* all)
{
  int n = 0;
  *all = int(Kit::Count);
  for (int i = 0; i < *all; ++i)
    n += unlocked(Kit(i)) ? 1 : 0;
  return n;
}

void openGear()
{
  ui::push({"Gear and cars", [](ui::Items& items) {
              // What's still to come first, what you have under it.
              std::vector<Kit> have, locked;
              const auto kit = [&](Kit one) { (unlocked(one) ? have : locked).push_back(one); };
              for (int i = 0; i < int(Kit::Undercover); ++i)
              {
                kit(Kit(i));
                if (Kit(i) == Kit::K9)
                  kit(Kit::K9Partner);
              }
              kit(Kit::Scanner), kit(Kit::Lab);
              for (int i = 0; i < careerrules::kUndercover; ++i)
                kit(careerrules::undercover(i));
              if (!locked.empty())
              {
                items.push_back(ui::section("Still to come"));
                for (Kit k : locked)
                  lockedRows(items, {k});
              }
              const int r = rankNow();
              if (const std::vector<RankedCar> cars = carsOf(duty::keyFor(g.department)); !g.department.empty() && !cars.empty())
              {
                items.push_back(ui::section("Department cars"));
                for (const RankedCar& c : cars)
                  if (r >= c.rank)
                    text(items, c.name, "Unlocked", "Pick it when you go on duty.", ui::kGreen);
                  else
                    text(items, c.name, careerrules::rank(c.rank).name, core::fmt("Locked in career mode until you make %s.", careerrules::rank(c.rank).name), ui::kGrey);
              }
              if (!have.empty())
              {
                items.push_back(ui::section("Yours"));
                for (Kit k : have)
                  text(items, careerrules::issue(k).name, "Unlocked", careerrules::issue(k).gives, ui::kGreen);
              }
            }});
}

int coursesOpen()
{
  int n = 0;
  for (int i = 0; i < int(Cert::Count); ++i)
    n += !((g.certs >> i) & 1) && careerrules::eligible(Cert(i), sheet(), rankNow()) ? 1 : 0;
  return n;
}

void openCourses()
{
  ui::push({"Courses and commendations", [](ui::Items& items) {
              const careerrules::Sheet s = sheet();
              const int r = rankNow();
              items.push_back(ui::section("Certifications"));
              for (int i = 0; i < int(Cert::Count); ++i)
              {
                const careerrules::Course& c = careerrules::course(Cert(i));
                if ((g.certs >> i) & 1)
                  text(items, c.name, has(Cert(i)) ? "Certified" : "Withheld", c.gives, has(Cert(i)) ? ui::kGreen : ui::kRed);
                else if (careerrules::eligible(Cert(i), s, r))
                  items.push_back(ui::action(std::string("Take the course: ") + c.name, c.gives, [i] {
                    g.certs |= 1 << i;
                    g.bonus += 40;
                    core::notify("You're certified: %s.", careerrules::course(Cert(i)).name);
                    save();
                  }));
                else
                  text(items, c.name, "Locked",
                       core::fmt("%s Needs %s, %d arrests, %d calls, %d pursuits.", c.gives, careerrules::rank(c.rank).name, c.arrests, c.callouts, c.pursuits));
              }
              items.push_back(ui::section("Commendations"));
              if (awardCount() == 0)
                text(items, "None yet", "", "They're awarded for what you do on the street.");
              for (int i = 0; i < careerrules::kAwards; ++i)
                if ((g.awards >> i) & 1)
                  text(items, careerrules::award(i).title, "", "", ui::kGreen);
              jobs::rows(items);
              items.push_back(ui::section("Record"));
              text(items, "Points", std::to_string(careerrules::xp(s)),
                   core::fmt("BOLO arrests %d. Assists %d. Good evidence %d. Reprimands %d.", s.bolo, s.assists, s.evidence, affairs::reprimands()));
            }});
}

void transferRows(ui::Items& items)
{
              text(items, "Department", g.department.empty() ? std::string("-") : duty::shortName(g.department), "Where the go-on-duty page starts you.");
              if (g.transferAt != 0)
                return text(items, "Request pending", duty::shortName(g.transferTo), "The answer comes while you're on duty.", ui::kAmber);
              static int s_dept = 0;
              std::vector<std::string> names, labels;
              for (const auto& d : duty::departmentList())
                names.push_back(d.first), labels.push_back(duty::shortName(d.first));
              if (names.empty())
                return;
              s_dept = std::max(0, std::min(int(names.size()) - 1, s_dept));
              items.push_back(ui::choice("Move to", labels, &s_dept, "Where you'd like to move."));
              const std::string to = names[size_t(s_dept)];
              items.push_back(ui::action("Request the transfer", "Needs the rank of Officer and a clean enough file.",
                                         [to] { requestTransfer(to); }));
}

void openTransfer() { ui::push({"Transfer", transferRows}); }
} // namespace

void openMove(std::function<void()> changed)
{
  load();
  ui::push({kMoveTitle, [changed](ui::Items& items) {
              transferRows(items);
              items.push_back(ui::section("Or"));
              items.push_back(ui::action("Turn career mode off", "Work at any station you like. Nothing this shift counts toward your career, and it "
                                         "waits for you as it is.", [changed] {
                g_mode = false;
                save();
                ui::pop();
                if (changed)
                  changed();
              }));
              items.push_back(ui::action("Stay where I am", "Back to your shift.", [] { ui::pop(); }));
            }});
}

// Where you stand and what's next. Everything else is one step further.
void open()
{
  load();
  ui::push({"Career", [](ui::Items& items) {
              if (!duty::on())
                modeRow(items, {});
              if (!g_mode)
              {
                if (duty::on())
                  text(items, "Career mode is off", "", "You can turn it on the next time you go on duty.");
                return;
              }
              std::string rank, next;
              float part = 0.f;
              standing(&rank, &next, &part);
              ui::Item it = ui::info(rank, [next] { return next; }, "What moves you up: arrests that hold up, and calls you finish.");
              it.bar = [part] { return part; };
              items.push_back(ui::colored(it, ui::kBlue));
              shiftcard::goalRow(items);
              training::rows(items);
              affairs::rows(items);
              shiftcard::cardsRow(items);
              if (g_unlocks)
              {
                int all = 0;
                const int n = openKits(&all);
                ui::Item gear = ui::link("Gear and cars", "What you have, and what opens it up.", [] { openGear(); });
                gear.value = [n, all] { return core::fmt("%d of %d", n, all); };
                items.push_back(gear);
              }
              ui::Item courses = ui::link("Courses and commendations", "Certifications to take, awards, and how good you are at each job.", [] { openCourses(); });
              const int open_ = coursesOpen();
              courses.value = [open_] { return open_ == 0 ? std::string() : open_ == 1 ? std::string("1 to take") : core::fmt("%d to take", open_); };
              items.push_back(ui::colored(courses, open_ > 0 ? ui::kAmber : 0u));
              ui::Item move = ui::link("Transfer", "Ask for another department.", [] { openTransfer(); });
              const std::string where = g.transferAt != 0 ? std::string("Pending") : g.department.empty() ? std::string() : duty::shortName(g.department);
              move.value = [where] { return where; };
              items.push_back(move);
            }});
}
} // namespace career
