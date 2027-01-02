// Evidence. Where somebody fires, dies or drops a gun, and where a call's story left something, a numbered marker stands on
// the ground. Bag what's there (the third eye, or the button when you stand over it), dust an empty car for prints, test
// hands for gunshot residue; then analyze it on the laptop, where each bag has its sheet. What matches somebody stands
// behind the case against them, which is dropped less often (court.cpp).
// How it works follows noobsystems' "evidences" for FiveM (GPL-3.0-or-later, github.com/noobsystems/evidences): what is
// left behind and by what, the sheet and its analysis, and the scanner that only knows who is on file. Written anew here.
// The fingerprint scanner tells you who somebody is without ID, when the state has their prints; and everyone you scan or
// arrest is on file from then on, which can match what the lab already had.
// In career mode evidence that leads to somebody earns points, and so does a conviction it stood behind. The scanner comes
// with the rank of Officer and the lab on your laptop with Senior Officer: until then the county lab does it, slower.
// Impounding: the tow truck (tow.cpp), with a reason and a list of what was in the car.
// Your bags are kept in mods\vcpdfr\evidence.txt: they're there again on your next shift.
// You find it yourself: by day by looking, in the dark with your light on it. Whoever is hurt and runs leaves drops of blood
// you can follow; rain washes blood away, and leaves the rest.
// vcpdfr.ini: evidence = 0 turns the markers off, evidence_search = 0 shows them at once.
#include "evidence.h"
#include "unfinished.h"

#include "api.h"
#include "cards.h"
#include "evidencerules.h"
#include "handset.h"
#include "hud.h"
#include "lang.h"
#include "mdt.h"
#include "mdtcard.h"
#include "phone.h"
#include "radio.h"
#include "shiftcard.h"
#include "ui.h"

#include <cmath>
#include <set>

namespace evidence
{
bool search = true;
void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("evidence_search", search ? 1 : 0);
  ini.save(core::iniPath());
}

namespace
{
using handset::rounded;
using handset::shape;
using evidencerules::Bag;
using evidencerules::Kind;
using evidencerules::Stage;

constexpr size_t kMostMarks = 12;
constexpr float kReach = 2.4f;       // m from it to bag it
constexpr double kKeep = 20 * 60.0;  // s a marker stands
constexpr double kBagging = 3.0;     // s on your knee
constexpr double kAnalysis = 4.0;    // s an analysis takes
constexpr double kCounty = 180.0;    // ... at the county lab
constexpr double kReading = 2.6, kShown = 7.0; // s the scanner reads, and shows what it found

struct Mark
{
  int id = 0;
  Kind kind = Kind::Trace;
  Vector3 at{};
  Ped by;            // whose it is (none: nobody's)
  std::string owner; // ... by name
  int shots = 0;
  double made = 0, lastShot = 0;
  bool seen = false; // nothing solid between it and you
  bool found = false;
  double foundAt = 0, nearFor = 0; // when, and how long you've been around it
  bool covered = false;            // a roof over it
  double wet = 0;                  // s of heavy rain on it
};
std::vector<Mark> g_marks;

// ---- Blood trails ----
struct Drop
{
  Vector3 at{};
  int trail = 0;
  double made = 0, wet = 0, litUntil = 0;
  bool covered = false, seen = false, last = false; // LAST: here they got into a car
};
std::vector<Drop> g_drops; // in the order they fell
struct Hurt
{
  Ped p;
  int most = 0; // their health when they were last whole
  int trail = 0;
  double since = -1e9;
  Vector3 last{};
};
std::vector<Hurt> g_hurt;
std::set<int> g_told; // trails you know which way they go
int g_nextTrail = 1;
constexpr size_t kMostDrops = 90;
bool g_washWarned = false, g_washTold = false;
double g_dryFrom = 0, g_hintAt = -1e9;
std::vector<Bag> g_bags;
std::vector<std::pair<int, Ped>> g_whose; // bag number, who it leads to
std::set<std::string> g_taken;            // names whose prints were taken this session
std::vector<Ped> g_bled;
int g_nextId = 1, g_nextBag = 1, g_news = 0;
std::vector<std::pair<Ped, double>> g_fired; // who fired, and when last
struct Dusted
{
  Vehicle car;
  double at = 0;
};
std::vector<Dusted> g_dusted; // cars you've taken prints from
Vehicle g_dusting;            // ... and the one you're at
int g_bagging = 0; // the marker you're kneeling over
double g_bagUntil = 0;
bool g_loaded = false, g_on = true;
bool g_bagsRead = false, g_unreadable = false, g_changed = false; // evidence.txt

struct Impounded
{
  Vehicle car;
  std::string plate, owner, reason, inside;
  bool towing = false, in = false;
  double asked = 0;
};
std::vector<Impounded> g_lot;

struct Scan
{
  Ped who;
  double from = 0, until = 0;
  bool read = false, hit = false;
  std::string name, born, line;
  uint32_t color = 0;
} g_scan;

std::wstring path()
{
  return core::dataDir() + L"evidence.txt";
}

void loadBags()
{
  if (g_bagsRead)
    return;
  g_bagsRead = true;
  std::string text;
  g_unreadable = !core::readText(path(), &text);
  if (g_unreadable)
    return core::log("evidence: evidence.txt could not be read: it's left as it is");
  std::vector<std::string> prints;
  g_bags = evidencerules::read(text, &prints, core::now());
  g_taken.insert(prints.begin(), prints.end());
  for (const Bag& b : g_bags)
    g_nextBag = std::max(g_nextBag, b.number + 1);
  if (!g_bags.empty())
    core::log("evidence: %d bag(s) from before", int(g_bags.size()));
}

void saveBags()
{
  g_changed = false;
  if (!g_bagsRead || g_unreadable)
    return;
  std::vector<std::string> prints;
  for (const std::string& name : g_taken)
    if (std::any_of(g_bags.begin(), g_bags.end(), [&](const Bag& b) { return b.owner == name; }))
      prints.push_back(name);
  if (!core::writeText(path(), evidencerules::write(g_bags, prints, core::now())))
    core::log("evidence: could not save evidence.txt");
}

Vector3 ground(Vector3 at)
{
  Vector3 hit{};
  if (game::solidAt(game::vec(at.x, at.y, at.z + 1.f), game::vec(at.x, at.y, at.z - 4.f), 1, Entity{}, &hit))
    return hit;
  at.z -= 0.95f; // (someone's own place is their hips)
  return at;
}

bool roofed(Vector3 at)
{
  return game::solidBetween(game::vec(at.x, at.y, at.z + 0.6f), game::vec(at.x, at.y, at.z + 14.f), 1, Entity{});
}

Mark* find(int id)
{
  for (Mark& m : g_marks)
    if (m.id == id)
      return &m;
  return nullptr;
}

Mark& add(Kind kind, Vector3 at, const Ped& by)
{
  if (g_marks.size() >= kMostMarks)
    g_marks.erase(g_marks.begin() + (g_marks.front().id == g_bagging ? 1 : 0));
  Mark m;
  m.id = g_nextId++;
  m.kind = kind;
  m.at = ground(at);
  m.by = by;
  if (by.valid() && game::exists(by))
    m.owner = persona::realName(by);
  m.made = core::now();
  m.found = !search;
  if (evidencerules::isBlood(kind))
    m.covered = roofed(m.at);
  g_marks.push_back(m);
  core::log("evidence: %s left by %s, %.0f m from you", evidencerules::named(kind), by.valid() ? game::ref(by).c_str() : "nobody",
            game::dist(m.at, game::pos(game::me())));
  return g_marks.back();
}

bool stateHas(const Ped& p, const std::string& name)
{
  if (g_taken.count(name))
    return true;
  if (!p.valid() || !game::exists(p))
    return false;
  const persona::Record r = persona::of(p);
  return evidencerules::onFile(r.priorArrests, !r.warrant.empty(), false);
}

// What a match says about them, for a charge (chargelist::facts reads the words).
void holdAgainst(const Bag& b)
{
  const auto who = std::find_if(g_whose.begin(), g_whose.end(), [&](const std::pair<int, Ped>& w) { return w.first == b.number; });
  if (who == g_whose.end() || !game::exists(who->second) || persona::realName(who->second) != b.owner)
    return;
  const char* what = b.kind == Kind::Casings ? "Shell casings with their prints" : b.kind == Kind::Weapon ? "A firearm with their prints" : b.kind == Kind::Prints ? "Their prints on the car" : nullptr;
  if (!what)
    return;
  std::vector<std::string>& found = persona::conduct(who->second).found;
  if (std::find(found.begin(), found.end(), what) == found.end())
    found.push_back(what);
}

std::string bagName(const Bag& b)
{
  return core::fmt(lang::tr("Bag %d: %s").c_str(), b.number, lang::tr(b.what).c_str());
}

std::string clock()
{
  SYSTEMTIME t;
  GetLocalTime(&t);
  return core::fmt("%d:%02d %s", t.wHour % 12 ? t.wHour % 12 : 12, t.wMinute, t.wHour < 12 ? "AM" : "PM");
}

std::string bornAs(const Ped& p)
{
  const persona::Record r = persona::of(p);
  return core::fmt("%02d/%02d/%d, ", r.month, r.day, r.year) + lang::tr(persona::male(p) ? "male" : "female");
}

// The career's points for a bag that has led to somebody.
int credit(int number)
{
  g_changed = true;
  return career::evidence(evidencerules::count(g_bags, number), 1);
}

std::string points(int n)
{
  return core::fmt(lang::tr("+%d career points").c_str(), n);
}

int bag(Kind kind, const std::string& what, const std::string& where, const std::string& note, const std::string& owner, const Ped& whose)
{
  loadBags();
  Bag b;
  b.number = g_nextBag++;
  b.kind = kind, b.what = what, b.where = where, b.owner = owner;
  b.when = clock(), b.note = note;
  b.theirs = whose.valid();
  if (whose.valid() && game::exists(whose))
    b.born = bornAs(whose);
  if (kind == Kind::Seized || kind == Kind::Residue || kind == Kind::Breath)
    b.stage = Stage::Back, b.matched = true;
  g_bags.push_back(b);
  shiftcard::bagged();
  if (g_bags.size() > evidencerules::kBags)
    g_bags.erase(g_bags.begin());
  if (whose.valid())
    g_whose.push_back({b.number, whose});
  if (g_whose.size() > 40)
    g_whose.erase(g_whose.begin());
  core::log("evidence: bag %d: %s", b.number, what.c_str());
  api::emit("vcpdfr.evidence.bagged", core::fmt("{\"bag\":%d,\"what\":%s,\"district\":%s,\"from\":%s}", b.number, api::json(what).c_str(), api::json(where).c_str(), api::json(owner).c_str()));
  credit(b.number); // (what needs no lab)
  return b.number;
}

// Everything the state now has their prints for gets matched.
void enrol(const std::string& name)
{
  if (name.empty())
    return;
  loadBags();
  g_changed = g_taken.insert(name).second || g_changed;
  const std::vector<int> hits = evidencerules::enrol(g_bags, name);
  if (hits.empty())
    return;
  std::vector<std::string> lines;
  for (const Bag& b : g_bags)
    if (std::find(hits.begin(), hits.end(), b.number) != hits.end())
      lines.push_back(bagName(b)), holdAgainst(b);
  int earned = 0;
  for (const int n : hits)
    earned += credit(n);
  if (earned)
    lines.push_back(points(earned));
  ++g_news;
  ui::toast("Evidence match: " + name, lines, 10.0);
  core::log("evidence: %d bag(s) match %s", int(hits.size()), name.c_str());
}

Bag* bagOf(int number)
{
  for (Bag& b : g_bags)
    if (b.number == number)
      return &b;
  return nullptr;
}

void analyze(Bag& b, double wait = 0)
{
  if (b.stage != Stage::Bagged)
    return;
  b.stage = Stage::Working;
  g_changed = true;
  b.began = core::now() + wait;
  b.county = !career::unlocked(careerrules::Kit::Lab);
  b.due = b.began + (b.county ? kCounty : kAnalysis);
}

void analyzeAll()
{
  double wait = 0;
  for (Bag& b : g_bags)
    if (b.stage == Stage::Bagged)
      analyze(b, wait), wait += 1.5;
}

void analysisTick(double now)
{
  for (Bag& b : g_bags)
  {
    if (b.stage != Stage::Working || now < b.due)
      continue;
    const auto who = std::find_if(g_whose.begin(), g_whose.end(), [&](const std::pair<int, Ped>& w) { return w.first == b.number; });
    evidencerules::finish(b, stateHas(who == g_whose.end() ? Ped{} : who->second, b.owner));
    if (b.matched)
      holdAgainst(b);
    const int earned = credit(b.number);
    if (!ui::isOpen() || b.county) // (you see your own lab's on the sheet)
    {
      ++g_news;
      std::vector<std::string> lines = {evidencerules::report(b)};
      if (earned)
        lines.push_back(points(earned));
      ui::toast(bagName(b), lines, 8.0);
    }
    core::log("evidence: bag %d analyzed: %s", b.number, b.matched ? "a match" : "no match");
    return; // one at a time
  }
}

// What the call's story left at the scene: a marker for each thing you haven't found.
void traceTick()
{
  Vector3 scene{};
  Ped whose;
  const int left = cases::traces(&scene, &whose);
  int have = int(std::count_if(g_marks.begin(), g_marks.end(), [](const Mark& m) { return m.kind == Kind::Trace; }));
  if (left == 0 && have > 0)
    g_marks.erase(std::remove_if(g_marks.begin(), g_marks.end(), [](const Mark& m) { return m.kind == Kind::Trace && m.id != g_bagging; }),
                  g_marks.end());
  if (left == 0 || game::dist2d(scene, game::pos(game::me())) > 45.f)
    return;
  for (; have < left; ++have)
  {
    const float a = core::randFloat(0.f, 6.28f), d = core::randFloat(1.5f, 4.5f);
    add(Kind::Trace, game::vec(scene.x + std::cos(a) * d, scene.y + std::sin(a) * d, scene.z), whose);
  }
}

void bloodTick()
{
  for (const Ped& p : game::casualties(game::pos(game::me()), 40.f))
  {
    if (!game::exists(p) || !game::dead(p) || !game::isHuman(p) || game::inVehicle(p) || std::find(g_bled.begin(), g_bled.end(), p) != g_bled.end())
      continue;
    g_bled.push_back(p);
    if (g_bled.size() > 40)
      g_bled.erase(g_bled.begin());
    const Vector3 at = game::pos(p);
    // Hurt here and died here: one pool, not two.
    const auto same = std::find_if(g_marks.begin(), g_marks.end(), [&](const Mark& m) { return m.kind == Kind::Wound && m.by == p && game::dist2d(m.at, at) < 4.f; });
    if (same != g_marks.end())
    {
      same->kind = Kind::Blood;
      continue;
    }
    add(Kind::Blood, game::vec(at.x + 0.7f, at.y + 0.5f, at.z + 0.6f), p);
  }
}

// Who is hurt, and what they leave behind while they run.
void woundTick(double now)
{
  for (const Ped& p : game::nearbyPeds(70.f, 24))
  {
    if (!game::exists(p) || game::dead(p) || !game::isHuman(p) || game::isCop(p))
      continue;
    const int health = game::health(p);
    auto h = std::find_if(g_hurt.begin(), g_hurt.end(), [&](const Hurt& x) { return x.p == p; });
    if (h == g_hurt.end())
    {
      Hurt n;
      n.p = p, n.most = health;
      g_hurt.push_back(n);
      continue;
    }
    if (health > h->most)
      h->most = health; // (treated)
    if (!evidencerules::wounded(h->most, health, game::fullHealth(p)))
      continue;
    h->most = health;
    const bool fresh = now - h->since > evidencerules::kBleeds;
    h->since = now;
    if (game::inVehicle(p))
      continue;
    const Vector3 at = game::pos(p);
    if (fresh)
      h->trail = unfinished::on ? g_nextTrail++ : 0, h->last = at;
    if (std::none_of(g_marks.begin(), g_marks.end(), [&](const Mark& m) { return evidencerules::isBlood(m.kind) && m.by == p && game::dist2d(m.at, at) < 8.f; }))
      add(Kind::Wound, at, p);
  }
  for (Hurt& h : g_hurt)
  {
    if (!h.trail || !game::exists(h.p) || game::dead(h.p) || now - h.since > evidencerules::kBleeds)
      continue;
    if (game::inVehicle(h.p))
    {
      for (Drop& d : g_drops)
        d.last = d.last && d.trail != h.trail;
      for (auto d = g_drops.rbegin(); d != g_drops.rend(); ++d)
        if (d->trail == h.trail)
        {
          d->last = true;
          break;
        }
      h.trail = 0; // (hurt again, it's a new one)
      h.since = -1e9;
      continue;
    }
    const Vector3 at = game::pos(h.p);
    float d = game::dist(at, h.last);
    if (d > 16.f) // moved by the game, or a gap: from here again
    {
      h.last = at;
      continue;
    }
    const float step = evidencerules::spacing(now - h.since);
    for (; d >= step; d = game::dist(at, h.last))
    {
      const float t = step / d;
      h.last = game::vec(h.last.x + (at.x - h.last.x) * t, h.last.y + (at.y - h.last.y) * t, h.last.z + (at.z - h.last.z) * t);
      Drop n;
      n.at = ground(h.last), n.trail = h.trail, n.made = now, n.covered = roofed(n.at);
      if (g_drops.size() >= kMostDrops)
        g_drops.erase(g_drops.begin());
      g_drops.push_back(n);
    }
  }
  g_hurt.erase(std::remove_if(g_hurt.begin(), g_hurt.end(), [now](const Hurt& h) { return !game::exists(h.p) || (now - h.since > evidencerules::kBleeds && game::distTo(h.p) > 90.f); }), g_hurt.end());
}

// Rain takes the blood that lies outside. Casings and the rest stay.
void rainTick(double now, double passed)
{
  if (!unfinished::on)
    return;
  const float rain = game::rain();
  if (rain < 0.05f)
  {
    if (g_dryFrom == 0)
      g_dryFrom = now;
    if (now - g_dryFrom > 60.0)
      g_washWarned = g_washTold = false;
    return;
  }
  g_dryFrom = 0;
  bool out = false, lost = false; // some of what you've found
  for (size_t i = 0; i < g_marks.size();)
  {
    Mark& m = g_marks[i];
    if (!evidencerules::isBlood(m.kind) || m.covered || m.id == g_bagging)
    {
      ++i;
      continue;
    }
    m.wet += double(rain) * passed;
    if (evidencerules::washed(m.wet, false) < 1.f)
    {
      out |= m.found, ++i;
      continue;
    }
    core::log("evidence: the rain washed blood away");
    lost |= m.found;
    g_marks.erase(g_marks.begin() + std::ptrdiff_t(i));
  }
  for (Drop& d : g_drops)
    if (!d.covered)
      d.wet += double(rain) * passed;
  g_drops.erase(std::remove_if(g_drops.begin(), g_drops.end(), [](const Drop& d) { return evidencerules::washed(d.wet, true) >= 1.f; }), g_drops.end());
  if (lost && !g_washTold)
    g_washTold = true, core::notify("The rain has washed blood away that you hadn't bagged.");
  else if (out && !g_washWarned)
    g_washWarned = true, core::notify("It's raining: blood that lies outside won't last. Bag it first.");
}

// What you find by looking.
void searchTick(double now, double passed)
{
  const Ped me = game::me();
  if (game::inVehicle(me) || game::dead(me) || !callouts::hostiles().empty())
    return;
  const Vector3 mine = game::pos(me), cam = game::camPos(), dir = game::camForward(), front = game::offset(me, 0.f, 1.f, 0.f);
  evidencerules::Look l;
  l.me[0] = mine.x, l.me[1] = mine.y, l.me[2] = mine.z - 0.95f;
  l.cam[0] = cam.x, l.cam[1] = cam.y, l.cam[2] = cam.z;
  l.dir[0] = dir.x, l.dir[1] = dir.y, l.dir[2] = dir.z;
  l.face[0] = front.x - mine.x, l.face[1] = front.y - mine.y;
  l.light = evidencerules::Light(weaponparts::lit(&l.aiming));
  l.dark = game::dark();
  auto sees = [&](Vector3 p) {
    const float at[3] = {p.x, p.y, p.z};
    if (!evidencerules::spots(l, at))
      return false;
    return !game::solidBetween(cam, game::vec(p.x, p.y, p.z + 0.2f), 1 | 2, Entity{});
  };
  for (Mark& m : g_marks)
  {
    if (m.found || game::dist(m.at, mine) > 25.f)
      continue;
    m.nearFor += passed;
    if (!sees(m.at) && m.nearFor < evidencerules::kShowsItself)
    {
      if (m.nearFor > 4.0 && now - g_hintAt > 600.0)
      {
        g_hintAt = now;
        core::notify(l.dark && l.light == evidencerules::Light::None ? "Something may be lying around here. It's dark: use your flashlight." : "Something may be lying around here. Have a look at the ground.");
      }
      continue;
    }
    m.found = m.seen = true, m.foundAt = now, g_hintAt = now;
    radio::sfx(radio::Sfx::Select);
    core::notify("%s", lang::tr(evidencerules::sight(m.kind, now - std::max(m.made, m.lastShot))).c_str());
    core::log("evidence: you find %s (%s)", evidencerules::named(m.kind), m.nearFor >= evidencerules::kShowsItself ? "by itself" : l.dark ? "in the dark" : "by day");
    return; // one at a time
  }
  for (size_t i = 0; i < g_drops.size(); ++i)
  {
    Drop& d = g_drops[i];
    if (game::dist(d.at, mine) > 20.f || (search && !sees(d.at)))
      continue;
    const bool fresh = d.litUntil == 0;
    d.litUntil = now + 20.0;
    if (!fresh)
      continue;
    d.seen = true;
    if (d.last)
      core::notify("The blood stops here. They got into a car.");
    else if (g_told.insert(d.trail).second)
    {
      const Drop* on = nullptr; // a few drops further on
      int n = 0;
      for (size_t j = i + 1; j < g_drops.size() && n < 4; ++j)
        if (g_drops[j].trail == d.trail)
          on = &g_drops[j], ++n;
      radio::sfx(radio::Sfx::Select);
      if (on)
        core::notify("Drops of blood, leading %s.", lang::tr(evidencerules::toward(on->at.x - d.at.x, on->at.y - d.at.y)).c_str());
      else
        core::notify("Drops of blood.");
      core::log("evidence: you find a blood trail (%s)", on ? "with a direction" : "its end");
    }
  }
}

void lotTick(double now)
{
  for (Impounded& c : g_lot)
  {
    if (c.in)
      continue;
    const bool theirs = tow::busy() && tow::target() == c.car;
    if (theirs)
      c.towing = true;
    else if (c.towing && !game::exists(c.car))
    {
      c.in = true;
      core::notify("%s is at the impound lot.", c.plate.empty() ? "The vehicle" : c.plate.c_str());
    }
    else if (now - c.asked > 40.0 && !tow::busy())
      c.towing = false; // no truck came, or it gave up: ask again
  }
  g_lot.erase(std::remove_if(g_lot.begin(), g_lot.end(),
                             [now](const Impounded& c) { return !c.in && !c.towing && now - c.asked > 60.0; }),
              g_lot.end());
}

// The car's prints: whoever you know was at the wheel, else its owner's.
void dusted(const Vehicle& v)
{
  g_dusted.push_back({v, core::now()});
  if (g_dusted.size() > 20)
    g_dusted.erase(g_dusted.begin());
  const Ped p = contacts::ownerOf(v);
  const std::string plate = contacts::plateOf(v), owner = p.valid() ? persona::realName(p) : persona::vehicle(v, Ped{}).owner;
  const int n = bag(Kind::Prints, "Fingerprints", radio::district(game::pos(v)),
                    plate.empty() ? lang::tr("on the driver's door") : core::fmt(lang::tr("on the driver's door, plate %s").c_str(), plate.c_str()), owner, p);
  ui::toast(core::fmt(lang::tr("Evidence bag %d").c_str(), n), {"Fingerprints", "Analyze it on the laptop, under Evidence."}, 6.0);
}

void finishScan()
{
  g_scan.read = true;
  const Ped p = g_scan.who;
  const persona::Record r = persona::of(p);
  const std::string name = persona::realName(p);
  const bool held = contacts::inCustody(p);
  g_scan.hit = persona::identified(p) || stateHas(p, name);
  if (g_scan.hit || held)
  {
    contacts::fingerprinted(p); // you know who they are now, and it's on the police computer
    g_scan.name = name;
    g_scan.born = bornAs(p);
  }
  g_scan.color = !g_scan.hit ? ui::kAmber : r.warrant.empty() ? ui::kGreen : ui::kRed;
  g_scan.line = !g_scan.hit         ? (held ? "Not on file until now" : "Not on file. Ask for ID.")
                : !r.warrant.empty() ? "WANTED: " + r.warrant
                : r.priorArrests     ? core::fmt(lang::tr("No warrants. Arrested before: %d").c_str(), r.priorArrests)
                                     : std::string("No warrants");
  radio::sfx(radio::Sfx::Select);
  core::log("scanner: %s: %s%s", name.c_str(), g_scan.hit ? "on file" : "not on file", r.warrant.empty() ? "" : ", wanted");
  enrol(name);
}
} // namespace

void tick(double now)
{
  if (!g_loaded)
  {
    g_loaded = true;
    core::Ini ini;
    ini.load(core::iniPath());
    g_on = ini.geti("evidence", 1) != 0;
    search = ini.geti("evidence_search", 1) != 0;
  }
  if (!duty::on())
  {
    if (!g_marks.empty() || !g_bags.empty() || g_scan.until != 0)
      clear();
    return;
  }
  if (g_bagging && now >= g_bagUntil)
  {
    const int id = g_bagging;
    g_bagging = 0;
    if (!game::inVehicle(game::me()))
      game::clearTasks(game::me(), false);
    if (const Mark* m = find(id))
    {
      const Mark was = *m;
      g_marks.erase(g_marks.begin() + (m - g_marks.data()));
      const std::string place = radio::district(was.at);
      if (was.kind == Kind::Trace)
        bag(was.kind, cases::takeTrace(), place, "at the scene", was.owner, was.by); // (your notes show what it is)
      else
      {
        const std::string what = was.kind == Kind::Casings ? evidencerules::casings(was.shots) : was.kind == Kind::Weapon ? "A handgun, unloaded" : was.kind == Kind::Wound ? "Blood from somebody who was hurt" : "A blood sample";
        const int n = bag(was.kind, what, place, "on the ground", was.owner, was.by);
        ui::toast(core::fmt(lang::tr("Evidence bag %d").c_str(), n), {what, "Analyze it on the laptop, under Evidence."}, 6.0);
      }
    }
  }
  if (g_dusting.valid() && now >= g_bagUntil)
  {
    const Vehicle v = g_dusting;
    g_dusting = Vehicle{};
    if (!game::inVehicle(game::me()))
      game::clearTasks(game::me(), false);
    if (game::exists(v))
      dusted(v);
  }
  if (g_scan.until != 0)
  {
    if (!g_scan.read && (!game::exists(g_scan.who) || game::dead(g_scan.who) || game::distTo(g_scan.who) > 5.f))
    {
      g_scan = Scan{};
      core::notify("The scanner lost their finger. Stay close to them.");
    }
    else if (!g_scan.read && now - g_scan.from >= kReading)
      finishScan();
    else if (g_scan.read && now >= g_scan.until)
      g_scan = Scan{};
    if (g_scan.until == 0)
      phone::use(game::me(), phone::Use::None);
  }
  // Standing over one: the button bags it (the third eye does from further off).
  if (!g_bagging && !game::inVehicle(game::me()))
  {
    const Mark* closest = nullptr;
    float best = 1.7f;
    for (const Mark& m : g_marks)
    {
      if (!m.found)
        continue;
      Vector3 me = game::pos(game::me());
      me.z = m.at.z;
      const float d = game::dist(me, m.at);
      if (d < best)
        best = d, closest = &m;
    }
    if (closest)
      prompt::offer("Bag the evidence", [id = closest->id] { collect(id); });
  }

  static double s_next = 0, s_look = 0, s_looked = 0, s_was = 0;
  if (g_on && now >= s_look)
  {
    searchTick(now, std::min(1.0, now - s_looked));
    s_look = now + 0.2, s_looked = now;
  }
  if (now < s_next)
    return;
  s_next = now + 0.5;
  loadBags();
  if (g_on)
    traceTick(), woundTick(now), bloodTick(), rainTick(now, std::min(2.0, now - s_was));
  s_was = now;
  analysisTick(now);
  if (g_changed)
    saveBags();
  lotTick(now);
  const Vector3 cam = game::camPos();
  for (Mark& m : g_marks)
  {
    const Vector3 top = game::vec(m.at.x, m.at.y, m.at.z + 0.25f);
    m.found |= !search;
    m.seen = m.found && game::dist(cam, top) < 30.f && !game::solidBetween(cam, top, 1 | 2, Entity{});
  }
  g_marks.erase(std::remove_if(g_marks.begin(), g_marks.end(),
                               [&](const Mark& m) {
                                 return m.id != g_bagging && (now - m.made > kKeep || game::dist(m.at, cam) > 300.f);
                               }),
                g_marks.end());
  for (Drop& d : g_drops)
    if (now < d.litUntil)
      d.seen = game::dist(cam, d.at) < 22.f && !game::solidBetween(cam, game::vec(d.at.x, d.at.y, d.at.z + 0.2f), 1 | 2, Entity{});
  g_drops.erase(std::remove_if(g_drops.begin(), g_drops.end(), [&](const Drop& d) { return now - d.made > kKeep || game::dist(d.at, cam) > 400.f; }), g_drops.end());
}

void clear()
{
  if (!g_bags.empty())
    saveBags(); // (they're back on your next shift)
  if ((g_bagging || g_dusting.valid()) && !game::inVehicle(game::me()))
    game::clearTasks(game::me(), false);
  if (g_scan.until != 0)
    phone::drop(game::me());
  g_dusting = Vehicle{};
  g_dusted.clear(), g_fired.clear();
  g_drops.clear(), g_hurt.clear(), g_told.clear();
  g_washWarned = g_washTold = false, g_dryFrom = 0, g_hintAt = -1e9;
  g_marks.clear(), g_bags.clear(), g_whose.clear(), g_bled.clear(), g_lot.clear();
  g_scan = Scan{};
  g_bagging = g_news = 0;
  g_nextBag = 1;
  g_loaded = g_bagsRead = false;
}

void shot(const Ped& by)
{
  if (!g_on)
    return;
  const double now = core::now();
  const auto who = std::find_if(g_fired.begin(), g_fired.end(), [&](const std::pair<Ped, double>& f) { return f.first == by; });
  if (who != g_fired.end())
    who->second = now;
  else
    g_fired.push_back({by, now});
  if (g_fired.size() > 40)
    g_fired.erase(g_fired.begin());
  const Vector3 at = game::pos(by);
  for (Mark& m : g_marks)
    if (m.kind == Kind::Casings && m.by == by && game::dist2d(m.at, at) < 6.f)
    {
      if (now - m.lastShot > 0.12)
        ++m.shots, m.lastShot = now;
      return;
    }
  Mark& m = add(Kind::Casings, game::offset(by, 0.6f, 0.f, 0.f), by);
  m.shots = 1, m.lastShot = now;
}

void dropped(const Ped& by)
{
  if (g_on)
    add(Kind::Weapon, game::offset(by, 0.f, 0.6f, 0.f), by);
}

namespace
{
void seizedFrom(const Ped& from, const std::string& owner, const std::vector<std::string>& things, const char* where)
{
  std::string what;
  for (const std::string& t : things)
    if (chargelist::facts(t) != 0) // (their wallet and keys are theirs)
      what += (what.empty() ? "" : ", ") + lang::tr(t);
  if (what.empty())
    return;
  for (const Bag& b : g_bags)
    if (b.kind == Kind::Seized && b.owner == owner && b.what == what)
      return; // searched twice
  bag(Kind::Seized, what, radio::district(game::pos(game::me())), where, owner, from);
}
} // namespace

void seized(const Ped& from, const std::vector<std::string>& things, const char* where)
{
  seizedFrom(from, from.valid() ? persona::realName(from) : std::string(), things, where);
}

void seized(const std::string& owner, const std::vector<std::string>& things, const char* where)
{
  seizedFrom(Ped{}, owner, things, where);
}

void handedIn(const Ped& from, const std::string& what, const std::string& where)
{
  if (!duty::on())
    return;
  const std::string owner = from.valid() && game::exists(from) ? persona::realName(from) : std::string();
  for (const Bag& b : g_bags)
    if (b.kind == Kind::Seized && b.owner == owner && b.what == what)
      return; // that has been bagged
  bag(Kind::Seized, what, radio::district(game::pos(game::me())), where, owner, owner.empty() ? Ped{} : from);
}

void breathTest(const Ped& p, float bac)
{
  const std::string name = persona::realName(p);
  for (const Bag& b : g_bags)
    if (b.kind == Kind::Breath && b.owner == name)
      return; // tested before
  bag(Kind::Breath, core::fmt("Breath test: BAC %.3f", bac), radio::district(game::pos(p)), "at the roadside", name, p);
}

void swab(const Ped& p)
{
  if (!game::exists(p) || game::dead(p))
    return;
  if (game::inVehicle(game::me()))
    return core::notify("Get out of your car first.");
  if (game::distTo(p) > 3.f)
    return core::notify("Walk up to %s first.", persona::name(p).c_str());
  const auto f = std::find_if(g_fired.begin(), g_fired.end(), [&](const std::pair<Ped, double>& x) { return x.first == p; });
  const bool found = f != g_fired.end() && evidencerules::residue(f->second, core::now());
  core::log("evidence: residue test on %s: %s", game::ref(p).c_str(), found ? "positive" : "negative");
  if (!found)
    return ui::toast("Gunshot residue: negative", {"Nothing on their hands."}, 6.0);
  const std::string name = persona::realName(p);
  std::vector<std::string>& on = persona::conduct(p).found;
  if (std::find(on.begin(), on.end(), "Gunshot residue on their hands") == on.end())
  {
    on.push_back("Gunshot residue on their hands");
    bag(Kind::Residue, "Gunshot residue", radio::district(game::pos(p)), "on their hands", name, p);
  }
  ui::toast("Gunshot residue: positive", {"They fired a gun not long ago. It's in your evidence."}, 8.0);
}

bool dustable(const Vehicle& v)
{
  return tow::allowed(v) && !g_dusting.valid() && !g_bagging && std::none_of(g_dusted.begin(), g_dusted.end(), [&](const Dusted& d) { return d.car == v; });
}

void dust(const Vehicle& v)
{
  if (!dustable(v) || game::inVehicle(game::me()))
    return;
  if (game::distTo(v) > 4.f)
    return core::notify("Walk up to it first.");
  game::scenario(game::me(), game::scene::kKneelInspectGround);
  g_dusting = v;
  g_bagUntil = core::now() + kBagging;
}

int at(float x, float y, float reach)
{
  int best = 0;
  float off = 0.035f;
  for (const Mark& m : g_marks)
  {
    float sx, sy;
    if (!m.seen || game::dist(m.at, game::pos(game::me())) > reach || !game::screenPos(game::vec(m.at.x, m.at.y, m.at.z + 0.13f), &sx, &sy))
      continue;
    const float d = std::hypot((sx - x) / shape(), sy - y);
    if (d < off)
      off = d, best = m.id;
  }
  return best;
}

bool where(int id, Vector3* pos)
{
  const Mark* m = find(id);
  if (m)
    *pos = m->at;
  return m != nullptr;
}

std::string name(int id)
{
  const Mark* m = find(id);
  return m ? lang::tr(evidencerules::named(m->kind)) : std::string();
}

int practice(Vector3 at)
{
  Mark& m = add(Kind::Casings, at, Ped{});
  m.shots = 1;
  return m.id;
}

bool lies(int id)
{
  return find(id) != nullptr;
}

void collect(int id)
{
  const Mark* m = find(id);
  if (!m || !m->found || g_bagging || g_dusting.valid())
    return;
  if (game::inVehicle(game::me()))
    return core::notify("Get out of your car first.");
  if (!callouts::hostiles().empty())
    return core::notify("Not now: the scene isn't safe yet.");
  Vector3 me = game::pos(game::me());
  me.z = m->at.z;
  if (game::dist(me, m->at) > kReach)
    return core::notify("Walk up to it first.");
  game::scenario(game::me(), game::scene::kKneelInspectGround);
  g_bagging = id;
  g_bagUntil = core::now() + kBagging;
}

void booked(const std::string& name)
{
  enrol(name);
}

void scan(const Ped& p)
{
  if (!career::unlocked(careerrules::Kit::Scanner))
    return core::notify("Fingerprint scanner: %s", career::unlockText(careerrules::Kit::Scanner).c_str());
  if (g_scan.until != 0 && !g_scan.read)
    return;
  if (!game::exists(p) || game::dead(p))
    return;
  if (game::inVehicle(game::me()))
    return core::notify("Get out of your car first.");
  if (game::distTo(p) > 3.f)
    return core::notify("Walk up to %s first.", persona::name(p).c_str());
  g_scan = Scan{};
  g_scan.who = p;
  g_scan.from = core::now();
  g_scan.until = g_scan.from + kReading + kShown;
  phone::use(game::me(), phone::Use::Read); // a handset in your hand, and you look at it
  radio::sfx(radio::Sfx::Open);
}

bool scanning()
{
  return g_scan.until != 0;
}

bool impoundable(const Vehicle& v)
{
  return !tow::busy() && tow::allowed(v) && std::none_of(g_lot.begin(), g_lot.end(), [&](const Impounded& c) { return c.car == v; });
}

void impound(const Vehicle& v)
{
  if (!impoundable(v))
    return core::notify(tow::busy() ? "A tow truck is already on its way." : "That vehicle can't be impounded.");
  const Ped owner = contacts::ownerOf(v);
  const persona::VehicleRecord r = persona::vehicle(v, owner);
  Impounded c;
  c.car = v;
  c.plate = contacts::plateOf(v);
  evidencerules::Car why;
  std::string value, about;
  bool flagged = false;
  why.run = records::car(v, &value, &about, &flagged) || platereader::known(v, &value, &about, &flagged);
  why.stolen = why.run && r.stolen;
  why.ownerArrested = contacts::suspectsCar(v) || (owner.valid() && contacts::inCustody(owner));
  why.unregistered = r.registration != "Valid";
  why.uninsured = r.insurance != "Insured";
  why.evidence = r.contraband;
  c.reason = evidencerules::reason(why);
  c.owner = why.run ? r.owner : std::string();
  // Everything in a car that's towed is written down, and what shouldn't be there is seized.
  for (const std::string& t : r.trunk)
    c.inside += (c.inside.empty() ? "" : ", ") + lang::tr(t);
  if (r.contraband)
  {
    if (owner.valid())
    {
      persona::conduct(owner).contrabandFound = true;
      for (const std::string& t : r.trunk)
        persona::conduct(owner).found.push_back(t);
    }
    seized(owner, r.trunk, "in the impounded car");
  }
  c.asked = core::now();
  g_lot.push_back(c);
  if (g_lot.size() > 20)
    g_lot.erase(g_lot.begin());
  ui::toast("Impound: " + (c.plate.empty() ? std::string("no plate") : c.plate),
            {c.reason, c.inside.empty() ? std::string("Nothing in it.") : "In it: " + c.inside}, 8.0);
  core::log("impound: %s, %s", c.plate.c_str(), c.reason.c_str());
  tow::call(v);
}

void closed(const std::string& name)
{
  loadBags();
  for (Bag& b : g_bags)
    if (b.matched && b.owner == name)
      b.closed = g_changed = true;
  if (g_changed)
    saveBags();
}

int backing(const std::string& name)
{
  return evidencerules::backing(g_bags, name);
}

std::string linked(const std::string& name)
{
  std::vector<int> n;
  for (const Bag& b : g_bags)
    if (b.stage == Stage::Back && b.matched && b.owner == name)
      n.push_back(b.number);
  if (n.empty())
    return "";
  std::string list;
  for (const int i : n)
    list += (list.empty() ? "" : ", ") + std::to_string(i);
  return core::fmt(lang::tr(n.size() == 1 ? "Bag %s" : "Bags %s").c_str(), list.c_str());
}

int news()
{
  return g_news;
}

// One bag's sheet: what it is, where and when, then its analysis.
std::string capital(std::string s)
{
  if (!s.empty())
    s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
  return s;
}

// What the MDT shows for it: its label, how far it is, and what came of it.
std::shared_ptr<const mdt::Card> cardOf(const Bag& b, const std::string& state)
{
  auto c = std::make_shared<mdt::Card>();
  c->kind = mdt::Card::Kind::Bag, c->number = b.number, c->state = state;
  c->item = b.what, c->where = b.where, c->when = b.when, c->found = capital(lang::tr(b.note)), c->caseNumber = evidencerules::caseNumber(b.where);
  if (!evidencerules::analyzed(b.kind))
    c->steps = {"Collected", "On file"}, c->done = 2;
  else
    c->steps = {"Collected", b.county ? "County lab" : "Lab", "Result"}, c->done = b.stage == Stage::Back ? 3 : 1;
  if (b.stage == Stage::Bagged)
  {
    const bool lab = career::unlocked(careerrules::Kit::Lab);
    c->result = "Not analyzed yet";
    c->about = lab ? "Compares it with everybody the state has on file." : "The county lab takes a few minutes.";
    c->next = lab ? "Start the analysis" : "Send it to the county lab";
  }
  else if (b.stage == Stage::Working)
  {
    c->progress = float((core::now() - b.began) / std::max(0.1, b.due - b.began));
    c->result = b.county ? "At the county lab" : evidencerules::isBlood(b.kind) ? "Matching DNA..." : "Matching fingerprints...";
  }
  else
  {
    c->good = b.matched && !b.owner.empty();
    c->result = !c->good ? lang::tr("No match") : b.kind == Kind::Seized || b.kind == Kind::Breath || b.kind == Kind::Residue ? b.owner : core::fmt(lang::tr("Match: %s").c_str(), b.owner.c_str());
    c->about = evidencerules::report(b);
    c->next = c->good ? "Open their page" : "";
  }
  return c;
}

// The button under it on the MDT.
void press(int number)
{
  Bag* b = bagOf(number);
  if (!b)
    return;
  if (b->stage == Stage::Bagged)
    analyze(*b);
  else if (b->stage == Stage::Back && b->matched && !b->owner.empty())
    mdt::openPerson(b->owner);
}

void openSheet(int number)
{
  ui::push({core::fmt(lang::tr("Bag %d").c_str(), number), [number](ui::Items& items) {
              const Bag* b = bagOf(number);
              if (!b)
                return;
              auto line = [&](const char* label, const std::string& value) {
                items.push_back(ui::info(label, [value] { return value; }));
              };
              line("Evidence", lang::tr(b->what));
              line("Scene", b->where);
              line("Collected", b->when);
              line("Where it was", lang::tr(b->note));
              items.push_back(ui::section("Analysis"));
              if (b->stage == Stage::Bagged)
              {
                const bool lab = career::unlocked(careerrules::Kit::Lab);
                items.push_back(ui::action(lab ? "Start the analysis" : "Send it to the county lab",
                                           lab ? "Compares it with everybody the state has on file."
                                               : "The result comes back in a few minutes. Make Senior Officer to analyze it yourself.",
                                           [number] {
                                             if (Bag* mine = bagOf(number))
                                               analyze(*mine);
                                           }));
              }
              else if (b->stage == Stage::Working)
              {
                const float done = float((core::now() - b->began) / (b->due - b->began));
                ui::Item bar = ui::info(b->county ? "At the county lab" : evidencerules::isBlood(b->kind) ? "Matching DNA..." : "Matching fingerprints...",
                                        [done] { return core::fmt("%d%%", int(std::max(0.f, std::min(1.f, done)) * 100.f)); });
                bar.bar = [done] { return done; };
                items.push_back(bar);
              }
              else if (b->matched && !b->owner.empty())
              {
                const std::string who = b->owner, born = b->born;
                items.push_back(ui::colored(ui::info(b->kind == Kind::Seized ? "Taken from" : b->kind == Kind::Breath ? "Blown by" : "Match", [who] { return who; }, evidencerules::report(*b)), ui::kGreen));
                if (!born.empty())
                  line("Born", born);
              }
              else
                items.push_back(ui::colored(ui::info("No match", [] { return std::string(); }, evidencerules::report(*b)), ui::kAmber));
            }});
}

void open()
{
  g_news = 0;
  ui::push({"Evidence", [](ui::Items& items) {
              if (std::count_if(g_bags.begin(), g_bags.end(), [](const Bag& b) { return b.stage == Stage::Bagged; }) > 1)
                items.push_back(ui::colored(ui::action(career::unlocked(careerrules::Kit::Lab) ? "Analyze everything" : "Send everything to the county lab", "Prints and DNA, compared with everybody the state has on file.", [] { analyzeAll(); }), ui::kAmber));
              items.push_back(ui::section("Evidence bags"));
              if (g_bags.empty())
                items.push_back(ui::info("No evidence yet", [] { return std::string(); },
                                         "Bag what's at the numbered yellow markers of a scene, dust empty cars for prints, test hands for residue. What you find in a search is added by itself."));
              for (auto it = g_bags.rbegin(); it != g_bags.rend(); ++it)
              {
                const Bag& b = *it;
                const std::string state = b.kind == Kind::Seized     ? "Seized"
                                          : b.kind == Kind::Breath    ? "On file"
                                          : b.stage == Stage::Bagged  ? "Not analyzed"
                                          : b.stage == Stage::Working ? (b.county ? "County lab" : "Analyzing")
                                          : b.matched                 ? "Match"
                                                                      : "No match";
                const std::string about = b.stage == Stage::Back ? evidencerules::report(b) : core::fmt(lang::tr("Found in %s at %s.").c_str(), b.where.c_str(), b.when.c_str());
                ui::Item row = ui::info(bagName(b), [state] { return state; }, about);
                row.select = [n = b.number] { mdt::up() ? press(n) : openSheet(n); };
                row.card = cardOf(b, state);
                items.push_back(ui::colored(row, b.stage != Stage::Back ? 0u : b.matched ? ui::kGreen : ui::kAmber));
              }
              items.push_back(ui::section("Impounded"));
              if (g_lot.empty())
                items.push_back(ui::info("No vehicles", [] { return std::string(); }, "Look at an empty car with the third eye, or pick it under Commands: Impound the vehicle."));
              for (auto it = g_lot.rbegin(); it != g_lot.rend(); ++it)
              {
                const Impounded& c = *it;
                const std::string state = c.in ? "In the lot" : "Waiting for the truck";
                items.push_back(ui::info(c.plate.empty() ? "No plate" : c.plate, [state] { return state; },
                                         c.reason + "." + (c.owner.empty() ? "" : " Owner: " + c.owner + ".") +
                                             (c.inside.empty() ? " Nothing in it." : " In it: " + c.inside + ".")));
              }
            }});
}

// ---- Drawing ----
namespace
{
void quad(float x0, float x1, float y0, float x2, float x3, float y1, uint32_t c)
{
  const float xy[] = {x0, y0, x1, y0, x3, y1, x2, y1};
  drawPoly(xy, 4, c);
}

// A folded yellow marker with a number, standing on the ground.
void marker(const Mark& m, int number)
{
  float x, y, tx, ty;
  if (!m.seen || !game::screenPos(m.at, &x, &y) || !game::screenPos(game::vec(m.at.x, m.at.y, m.at.z + 0.24f), &tx, &ty))
    return;
  const float h = std::max(0.014f, std::min(0.11f, std::fabs(y - ty))), w = h * 0.86f * shape(), top = y - h;
  quad(x - w * 0.36f, x + w * 0.36f, top - h * 0.03f, x - w * 0.6f, x + w * 0.6f, y + h * 0.05f, 0x00000090);
  quad(x - w * 0.3f, x + w * 0.3f, top, x - w * 0.54f, x + w * 0.54f, y, 0xFFC61AFF);
  quad(x - w * 0.3f, x + w * 0.3f, top, x - w * 0.33f, x + w * 0.33f, top + h * 0.12f, 0xD99E00FF);
  const float size = h * 0.72f;
  drawText(std::to_string(number).c_str(), x, y - h * 0.44f - size * 0.729f, size, 0x15120AFF, 1);
  if (const double t = core::now() - m.foundAt; m.foundAt > 0 && t < 0.9) // a glint, the moment you find it
  {
    const float s = h * 1.5f * float(std::sin(t / 0.9 * 3.14159)), sx = s * shape(), gx = x + w * 0.3f, thin = s * 0.07f;
    const float across[] = {gx - sx, top, gx, top - thin, gx + sx, top, gx, top + thin}, up[] = {gx, top - s, gx + thin * shape(), top, gx, top + s, gx - thin * shape(), top};
    drawPoly(across, 4, 0xFFFFFFE0), drawPoly(up, 4, 0xFFFFFFE0);
  }
}

// A drop of blood, flat on the ground, with a smaller one beside it. The rain thins it.
void drop(const Drop& d, double now)
{
  float x, y, ux, uy;
  if (!d.seen || now >= d.litUntil || !game::screenPos(d.at, &x, &y) || !game::screenPos(game::vec(d.at.x, d.at.y, d.at.z + 0.2f), &ux, &uy))
    return;
  const Vector3 cam = game::camPos();
  const float away = std::max(0.5f, game::dist(cam, d.at)), high = std::max(0.f, std::min(1.f, (cam.z - d.at.z) / away));
  const float metre = std::fabs(y - uy) / 0.2f / std::max(0.2f, std::sqrt(1.f - high * high)); // on the screen, that far off
  const float left = (1.f - evidencerules::washed(d.wet, true)) * float(std::min(1.0, (d.litUntil - now) / 2.0));
  const uint32_t c = 0x6E0D0D00u | uint32_t(std::max(0.f, std::min(1.f, left)) * 215.f);
  const unsigned odd = unsigned(std::fabs(d.at.x * 31.f + d.at.y * 17.f));
  for (int k = 0; k < 2; ++k)
  {
    const float r = metre * (k ? 0.035f : 0.075f), cx = x + (k ? metre * 0.13f * (odd % 2 ? 1.f : -1.f) * shape() : 0.f), cy = y + (k ? metre * 0.09f * high : 0.f);
    float xy[16];
    for (int i = 0; i < 8; ++i)
    {
      const float a = float(i) * 0.785398f, wob = 1.f + 0.18f * float((odd >> i) % 3) - 0.18f;
      xy[i * 2] = cx + std::cos(a) * r * wob * shape(), xy[i * 2 + 1] = cy + std::sin(a) * r * wob * std::max(0.16f, high);
    }
    drawPoly(xy, 8, c);
  }
}

// The scanner: a black handset, upright, with a green screen: the print and a bar going over it, then who it is.
void scanner(double now)
{
  constexpr uint32_t kGreen = 0x39E07FFF, kDim = 0x7FA892FF, kText = 0xEAF6EFFF;
  const float a = shape(), h = 0.36f, wide = 0.205f, w = wide * a, x = 0.5f + 0.09f, t = float(now - g_scan.from);
  const float in = std::min(1.f, t / 0.2f), y = 0.55f + (1.f - in) * (1.f - in) * 0.08f, mid = x + w * 0.5f;
  auto text = [&](const std::string& s, float px, float py, float size, uint32_t c, int align) { drawText(s.c_str(), px, y + py - size * 0.729f, size, c, align); };
  // As big as fits, no bigger than SIZE.
  auto fit = [&](const std::string& s, float size, float room) {
    const float got = getTextWidth(s.c_str(), size);
    return got > room ? size * room / got : size;
  };
  rounded(x - 0.004f * a, y - 0.004f, w + 0.008f * a, h + 0.008f, 0.021f, 0x2A2E33FF);
  rounded(x, y, w, h, 0.018f, 0x0A0C0EFF);
  drawRect(x + 0.010f * a, y + 0.030f, w - 0.020f * a, h - 0.062f, 0x06120CFF);
  rounded(mid - 0.018f * a, y + 0.0125f, 0.036f * a, 0.005f, 0.0025f, 0x2A2E33FF); // the speaker
  rounded(mid - 0.011f * a, y + h - 0.0255f, 0.022f * a, 0.018f, 0.006f, 0x1A1E22FF); // the button
  text(lang::tr("SCANNER"), x + 0.018f * a, 0.046f, 0.0150f, kGreen, 0);
  text(clock(), x + w - 0.018f * a, 0.046f, 0.0150f, kDim, 2);
  drawRect(x + 0.018f * a, y + 0.0585f, w - 0.036f * a, 0.0010f, 0x1F4A33FF);
  if (!g_scan.read)
  {
    const float pw = 0.118f, ph = 0.1475f, px = mid - pw * 0.5f * a, py = y + 0.082f;
    cards::picture("print-read", px, py, pw * a, ph, 0.55f);
    const float at = py + ph * (0.5f - 0.5f * std::cos(t * 4.2f));
    for (int i = 0; i < 5; ++i) // the bar, soft at its edges
      drawRect(px - 0.008f * a, at - 0.0022f * float(5 - i), (pw + 0.016f) * a, 0.0044f * float(5 - i), 0x39E07F00u | uint32_t(26 + i * 14));
    text(lang::tr("Reading"), mid, 0.262f, 0.0185f, kText, 1);
    text(lang::tr("Hold still..."), mid, 0.286f, 0.0150f, kDim, 1);
    return;
  }
  const char* art = g_scan.color == ui::kRed ? "print-wanted" : g_scan.color == ui::kAmber ? "print-none" : "print-read";
  cards::picture(art, mid - 0.030f * a, y + 0.074f, 0.060f * a, 0.075f, 1.f);
  const float room = w - 0.036f * a;
  const std::string head = lang::tr(g_scan.name.empty() || !g_scan.hit ? "NO MATCH" : "MATCH");
  text(head, mid, 0.172f, 0.0150f, g_scan.color, 1);
  float ly = 0.200f;
  if (!g_scan.name.empty())
  {
    text(g_scan.name, mid, ly, fit(g_scan.name, 0.0225f, room), kText, 1);
    text(g_scan.born, mid, ly + 0.024f, fit(g_scan.born, 0.0150f, room), kDim, 1);
    ly += 0.052f;
  }
  // What there is on them, over as many lines as it takes.
  std::string row, word;
  for (char c : lang::tr(g_scan.line) + " ")
  {
    if (c != ' ')
    {
      word += c;
      continue;
    }
    if (!row.empty() && getTextWidth((row + " " + word).c_str(), 0.0165f) > room)
      text(row, mid, ly, 0.0165f, g_scan.color, 1), ly += 0.021f, row.clear();
    row += (row.empty() ? "" : " ") + word;
    word.clear();
  }
  text(row, mid, ly, 0.0165f, g_scan.color, 1);
}
} // namespace

void draw(double now)
{
  if (!duty::on() || ui::isOpen())
    return;
  int shown = 0;
  for (auto d = g_drops.rbegin(); d != g_drops.rend() && shown < 24; ++d)
    if (d->seen && now < d->litUntil)
      ++shown, drop(*d, now);
  int number = 0;
  for (const Mark& m : g_marks)
    if (m.found && ++number && m.id != g_bagging)
      marker(m, number);
  if (g_scan.until != 0)
    scanner(now);
}
} // namespace evidence
