// Evidence. Where somebody fires, dies or drops a gun, and where a call's story left something, a numbered marker stands on
// the ground. Bag what's there (the third eye, or the button when you stand over it), send the bags to the lab from the
// laptop, and what comes back can lead to somebody: a case with bags behind it is dropped less often (court.cpp).
// The fingerprint scanner tells you who somebody is without ID, when the state has their prints; and everyone you scan or
// arrest is on file from then on, which can match what the lab already had.
// Impounding: the tow truck (tow.cpp), with a reason and a list of what was in the car.
// vcpdfr.ini: evidence = 0 turns the markers off.
#include "evidence.h"

#include "evidencerules.h"
#include "hud.h"
#include "lang.h"
#include "radio.h"
#include "ui.h"

#include <cmath>
#include <set>

namespace evidence
{
namespace
{
using evidencerules::Bag;
using evidencerules::Kind;
using evidencerules::Stage;

constexpr size_t kMostMarks = 12;
constexpr float kReach = 2.4f;       // m from it to bag it
constexpr double kKeep = 20 * 60.0;  // s a marker stands
constexpr double kBagging = 3.0;     // s on your knee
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
};
std::vector<Mark> g_marks;
std::vector<Bag> g_bags;
std::vector<std::pair<int, Ped>> g_whose; // bag number, who it leads to
std::set<std::string> g_taken;            // names whose prints were taken this session
std::vector<Ped> g_bled;
int g_nextId = 1, g_nextBag = 1, g_news = 0;
int g_bagging = 0; // the marker you're kneeling over
double g_bagUntil = 0;
bool g_loaded = false, g_on = true;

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
  std::string name, line;
  uint32_t color = 0;
} g_scan;

float shape()
{
  RECT r{};
  static float s = 9.f / 16.f;
  if (GetClientRect(GetForegroundWindow(), &r) && r.right > 0 && r.bottom > 0)
    s = float(r.bottom) / float(r.right);
  return s;
}

Vector3 ground(Vector3 at)
{
  Vector3 hit{};
  if (game::solidAt(game::vec(at.x, at.y, at.z + 1.f), game::vec(at.x, at.y, at.z - 4.f), 1, Entity{}, &hit))
    return hit;
  at.z -= 0.95f; // (someone's own place is their hips)
  return at;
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
    g_marks.erase(g_marks.begin());
  Mark m;
  m.id = g_nextId++;
  m.kind = kind;
  m.at = ground(at);
  m.by = by;
  if (by.valid() && game::exists(by))
    m.owner = persona::realName(by);
  m.made = core::now();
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
  const char* what = b.kind == Kind::Casings ? "Shell casings with their prints" : b.kind == Kind::Weapon ? "A firearm with their prints" : nullptr;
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

int bag(Kind kind, const std::string& what, const std::string& where, const std::string& owner, const Ped& whose)
{
  Bag b;
  b.number = g_nextBag++;
  b.kind = kind, b.what = what, b.where = where, b.owner = owner;
  if (kind == Kind::Seized)
    b.stage = Stage::Back, b.matched = true;
  g_bags.push_back(b);
  if (g_bags.size() > 40)
    g_bags.erase(g_bags.begin());
  if (whose.valid())
    g_whose.push_back({b.number, whose});
  if (g_whose.size() > 40)
    g_whose.erase(g_whose.begin());
  core::log("evidence: bag %d: %s", b.number, what.c_str());
  return b.number;
}

// Everything the state now has their prints for gets matched.
void enrol(const std::string& name)
{
  if (name.empty())
    return;
  g_taken.insert(name);
  const std::vector<int> hits = evidencerules::enrol(g_bags, name);
  if (hits.empty())
    return;
  std::vector<std::string> lines;
  for (const Bag& b : g_bags)
    if (std::find(hits.begin(), hits.end(), b.number) != hits.end())
      lines.push_back(bagName(b)), holdAgainst(b);
  ++g_news;
  ui::toast("Evidence match: " + name, lines, 10.0);
  core::log("evidence: %d bag(s) match %s", int(hits.size()), name.c_str());
}

void sendToLab()
{
  int n = 0;
  const double now = core::now();
  for (Bag& b : g_bags)
    if (b.stage == Stage::Bagged)
      b.stage = Stage::AtLab, b.due = now + core::randFloat(60.f, 110.f) + 6.0 * n++;
  if (!n)
    return core::notify("There's nothing to send to the lab.");
  radio::call("I'm sending evidence to the lab.", [n] {
    radio::say(core::fmt(n == 1 ? "Copy %s, the lab has your evidence." : "Copy %s, the lab has all of it.", radio::callsignSpoken().c_str()));
  });
  core::log("evidence: %d bag(s) to the lab", n);
}

void labTick(double now)
{
  for (Bag& b : g_bags)
  {
    if (b.stage != Stage::AtLab || now < b.due)
      continue;
    const auto who = std::find_if(g_whose.begin(), g_whose.end(), [&](const std::pair<int, Ped>& w) { return w.first == b.number; });
    evidencerules::finish(b, stateHas(who == g_whose.end() ? Ped{} : who->second, b.owner));
    if (b.matched)
      holdAgainst(b);
    ++g_news;
    ui::toast("Lab: " + bagName(b), {evidencerules::report(b)}, 9.0);
    core::log("evidence: bag %d is back: %s", b.number, b.matched ? "a match" : "no match");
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
    add(Kind::Blood, game::vec(at.x + 0.7f, at.y + 0.5f, at.z + 0.6f), p);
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
        bag(was.kind, cases::takeTrace(), place, was.owner, was.by); // (your notes show what it is)
      else
      {
        const std::string what = was.kind == Kind::Casings ? evidencerules::casings(was.shots) : was.kind == Kind::Weapon ? "A handgun, unloaded" : "A blood sample";
        const int n = bag(was.kind, what, place, was.owner, was.by);
        ui::toast(core::fmt(lang::tr("Evidence bag %d").c_str(), n), {what, "Send it to the lab from the laptop: Evidence."}, 6.0);
      }
    }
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
  }
  // Standing over one: the button bags it (the third eye does from further off).
  if (!g_bagging && !game::inVehicle(game::me()))
  {
    const Mark* closest = nullptr;
    float best = 1.7f;
    for (const Mark& m : g_marks)
    {
      Vector3 me = game::pos(game::me());
      me.z = m.at.z;
      const float d = game::dist(me, m.at);
      if (d < best)
        best = d, closest = &m;
    }
    if (closest)
      prompt::offer("Bag the evidence", [id = closest->id] { collect(id); });
  }

  static double s_next = 0;
  if (now < s_next)
    return;
  s_next = now + 0.5;
  if (g_on)
    traceTick(), bloodTick();
  labTick(now);
  lotTick(now);
  const Vector3 cam = game::camPos();
  for (Mark& m : g_marks)
  {
    const Vector3 top = game::vec(m.at.x, m.at.y, m.at.z + 0.25f);
    m.seen = game::dist(cam, top) < 30.f && !game::solidBetween(cam, top, 1 | 2, Entity{});
  }
  g_marks.erase(std::remove_if(g_marks.begin(), g_marks.end(),
                               [&](const Mark& m) {
                                 return m.id != g_bagging && (now - m.made > kKeep || game::dist(m.at, cam) > 300.f);
                               }),
                g_marks.end());
}

void clear()
{
  if (g_bagging && !game::inVehicle(game::me()))
    game::clearTasks(game::me(), false);
  g_marks.clear(), g_bags.clear(), g_whose.clear(), g_bled.clear(), g_lot.clear();
  g_scan = Scan{};
  g_bagging = g_news = 0;
  g_nextBag = 1;
  g_loaded = false;
}

void shot(const Ped& by)
{
  if (!g_on)
    return;
  const double now = core::now();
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

void seized(const Ped& from, const std::vector<std::string>& things, const char* where)
{
  std::string what;
  for (const std::string& t : things)
    if (chargelist::facts(t) != 0) // (their wallet and keys are theirs)
      what += (what.empty() ? "" : ", ") + lang::tr(t);
  if (what.empty())
    return;
  const std::string owner = from.valid() ? persona::realName(from) : std::string();
  for (const Bag& b : g_bags)
    if (b.kind == Kind::Seized && b.owner == owner && b.what == what)
      return; // searched twice
  bag(Kind::Seized, what, where, owner, from);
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

void collect(int id)
{
  const Mark* m = find(id);
  if (!m || g_bagging)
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

void scan(const Ped& p)
{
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
  why.ownerArrested = owner.valid() && contacts::inCustody(owner);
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
    seized(owner, r.trunk, "the impounded car");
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

int backing(const std::string& name)
{
  return evidencerules::backing(g_bags, name);
}

int news()
{
  return g_news;
}

void open()
{
  g_news = 0;
  ui::push({"Evidence", [](ui::Items& items) {
              const double now = core::now();
              const int waiting = int(std::count_if(g_bags.begin(), g_bags.end(), [](const Bag& b) { return b.stage == Stage::Bagged; }));
              if (waiting)
                items.push_back(ui::colored(ui::action("Send everything to the lab", "Prints and DNA. It takes a minute or two, and you're told what they find.",
                                                       [] { sendToLab(); }),
                                            ui::kAmber));
              items.push_back(ui::section("Evidence bags"));
              if (g_bags.empty())
                items.push_back(ui::info("No evidence yet", [] { return std::string(); },
                                         "Look for the numbered yellow markers at a scene and bag what's there. What you find in a search is added by itself."));
              for (auto it = g_bags.rbegin(); it != g_bags.rend(); ++it)
              {
                const Bag& b = *it;
                const std::string state = b.kind == Kind::Seized ? "Seized"
                                          : b.stage == Stage::Bagged ? "Bagged"
                                          : b.stage == Stage::AtLab  ? core::fmt(lang::tr("At the lab, %d s").c_str(), std::max(1, int(b.due - now)))
                                          : b.matched                ? "Match"
                                                                     : "No match";
                const std::string about = b.stage == Stage::Back     ? evidencerules::report(b)
                                          : b.stage == Stage::AtLab ? std::string("The lab is working on it.")
                                                                    : "Found in " + b.where + ". Not sent to the lab yet.";
                items.push_back(ui::colored(ui::info(bagName(b), [state] { return state; }, about),
                                            b.stage != Stage::Back ? 0u : b.matched ? ui::kGreen : ui::kAmber));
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
}

// The scanner: a small black handset with a screen, a finger on its glass, and what came back.
void scanner(double now)
{
  const float a = shape(), h = 0.30f, w = 0.34f * a, x = 0.5f - w * 0.5f, t = float(now - g_scan.from);
  const float in = std::min(1.f, t / 0.18f), y = 0.60f + (1.f - in) * 0.05f;
  auto rect = [&](float px, float py, float pw, float ph, uint32_t c) { drawRect(x + px * a, y + py, pw * a, ph, c); };
  auto text = [&](const std::string& s, float px, float py, float size, uint32_t c, int align) {
    drawText(s.c_str(), x + px * a, y + py - size * 0.729f, size, c, align);
  };
  drawRect(x, y, w, h, 0x0B0D11F4);
  rect(0.012f, 0.012f, 0.316f, 0.034f, 0x171B22FF);
  text("LeoScan ID", 0.022f, 0.029f, 0.0165f, 0xC9D1DBFF, 0);
  rect(0.300f, 0.024f, 0.010f, 0.010f, g_scan.read ? g_scan.color : (int(t * 6.f) & 1 ? 0x3FA9F5FF : 0x1B4A6BFF));
  rect(0.012f, 0.052f, 0.316f, 0.236f, 0x10202BFF);
  // The print: ridges round a centre a little below the middle, drawn as far as the scanner has read.
  const float cx = 0.085f, cy = 0.172f, read = g_scan.read ? 1.f : std::min(1.f, t / float(kReading));
  const float bottom = 0.066f + 0.208f * read;
  const uint32_t ink = g_scan.read ? g_scan.color : 0x5FD0F0FF;
  for (int ring = 1; ring <= 8; ++ring)
  {
    const float rx = 0.0068f * float(ring), ry = 0.0108f * float(ring);
    for (int i = 0; i < 26; ++i)
    {
      if ((i * 7 + ring * 5) % 13 == 0)
        continue; // a break in the ridge
      const float u = 6.2831853f * float(i) / 26.f, v = 6.2831853f * float(i + 1) / 26.f;
      const float wob = 0.0012f * std::sin(float(ring) * 1.7f);
      const float x0 = cx + std::cos(u) * rx + wob, y0 = cy + std::sin(u) * ry * (std::sin(u) > 0.f ? 1.1f : 0.92f);
      const float x1 = cx + std::cos(v) * rx + wob, y1 = cy + std::sin(v) * ry * (std::sin(v) > 0.f ? 1.1f : 0.92f);
      if (y0 < bottom && y1 < bottom)
        drawLine(x + x0 * a, y + y0, x + x1 * a, y + y1, 0.0021f, ink);
    }
  }
  if (!g_scan.read)
  {
    rect(0.022f, bottom, 0.126f, 0.0028f, 0xBFF1FFFF);
    text(lang::tr("Reading"), 0.165f, 0.140f, 0.022f, 0xFFFFFFFF, 0);
    text(lang::tr("Hold still..."), 0.165f, 0.172f, 0.0165f, 0x9FB4C2FF, 0);
    return;
  }
  // The name over two lines when it's long, then what there is on them.
  const std::string who = g_scan.name.empty() ? lang::tr("No match") : g_scan.name;
  const size_t gap = who.find(' ');
  text(who.substr(0, gap), 0.165f, 0.096f, 0.0235f, 0xFFFFFFFF, 0);
  if (gap != std::string::npos)
    text(who.substr(gap + 1), 0.165f, 0.126f, 0.0235f, 0xFFFFFFFF, 0);
  std::string line, all = lang::tr(g_scan.line) + " ";
  float ly = 0.166f;
  std::string word;
  for (char c : all)
  {
    if (c != ' ')
    {
      word += c;
      continue;
    }
    if (!line.empty() && getTextWidth((line + " " + word).c_str(), 0.0165f) > 0.155f * a)
      text(line, 0.165f, ly, 0.0165f, g_scan.color, 0), ly += 0.022f, line.clear();
    line += (line.empty() ? "" : " ") + word;
    word.clear();
  }
  text(line, 0.165f, ly, 0.0165f, g_scan.color, 0);
}
} // namespace

void draw(double now)
{
  if (!duty::on() || ui::isOpen())
    return;
  for (size_t i = 0; i < g_marks.size(); ++i)
    if (g_marks[i].id != g_bagging)
      marker(g_marks[i], int(i) + 1);
  if (g_scan.until != 0)
    scanner(now);
}
} // namespace evidence
