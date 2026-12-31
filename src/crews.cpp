// Three crews work the city: the Valets steal cars, the Pharmacy sells fake pills, the Blue Hour brings things in by boat. You
// get closer to them by what you do anyway: people in cuffs who talk, and tips about a meeting you can watch from a distance
// and take a picture of. With enough on them you pick how to do it, and go and get them all: the big day.
#include "crews.h"
#include "unfinished.h"

#include "affairs.h"
#include "airone.h"
#include "crewrules.h"
#include "detective.h"
#include "dressing.h"
#include "evidence.h"
#include "fleet.h"
#include "heist.h"
#include "history.h"
#include "hud.h"
#include "input.h"
#include "jobs.h"
#include "mdt.h"
#include "phone.h"
#include "places.inc"
#include "radio.h"
#include "shiftcard.h"
#include "spots.inc"
#include "storm.h"
#include "training.h"

#include <ctime>
#include <cstring>

namespace crews
{
bool enabled = true;

namespace
{
using namespace crewrules;
Crew g_crews[kCrews];
bool g_loaded = false, g_listed = false;
std::vector<std::pair<Ped, bool>> g_asked; // who you've asked, and whether they had something

constexpr uint32_t kSmoking = 0x53C5566Fu, kWaiting = 0xC6315488u; // (the game's scenario table)

std::wstring path() { return core::dataDir() + L"crews.txt"; }
bool g_unread = false; // it's there but couldn't be read: it isn't written over
void save()
{
  if (!g_unread)
    core::writeText(path(), write(g_crews));
}
void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(core::iniPath());
  enabled = unfinished::on && ini.geti("street_crews", 1) != 0;
  std::string text;
  g_unread = !core::readText(path(), &text);
  read(text, g_crews);
}

struct Spot
{
  std::string name;
  Vector3 at{};
};
// Where a crew could be: one of its named places when one is in reach, else a dock, a building site or behind a store.
bool findSpot(int crew, float lo, float hi, Spot* out)
{
  static const char* const kOwn[kCrews][6] = {{"Janjak's Garage", "Hog Stars Garage", "Nova Auto Junkyard", "Chatfield Storage & Logistics", "June Warehouse", nullptr},
                                              {"La Cascara Motel", "Manatee Motel", "Port Gellhorn Motel", "La Perle Trap House", "Parlor Apartments", nullptr},
                                              {"Brooks Boatworks", "Fishing Shacks", "Kingfishers Fishing Shacks", "Palmer Fishing Warehouse", "June Warehouse", nullptr}};
  const Vector3 here = game::pos(game::me());
  std::vector<Spot> fits;
  for (const auto& p : kPlaces)
    for (const char* const* n = kOwn[crew]; *n; ++n)
      if (std::strcmp(p.name, *n) == 0)
        if (const float d = game::dist2d(game::vec(p.x, p.y, p.z), here); d > lo && d < hi * 1.6f)
          fits.push_back({p.name, game::vec(p.x, p.y, p.z)});
  if (fits.empty() || core::chance(0.35f))
    for (const MapSpot& m : kSpots)
      if (crew == 2 ? m.kind == SpotKind::Dock : m.kind == SpotKind::Site || m.kind == SpotKind::Dumpster || (crew == 1 && m.kind == SpotKind::Trailer))
        if (const float d = game::dist2d(game::vec(m.x, m.y, m.z), here); d > lo && d < hi)
          fits.push_back({"", game::vec(m.x, m.y, m.z)});
  if (fits.empty())
    return false;
  *out = fits[size_t(core::randInt(0, int(fits.size()) - 1))];
  if (out->name.empty())
    out->name = std::string(crew == 2 ? "the docks in " : crew == 1 ? "a back lot in " : "a yard in ") + radio::district(out->at);
  return true;
}

uint64_t look(bool woman, int salt)
{
  static const char* const kM[] = {"a_m_x_aa_genpop_casual_mixed_mid_00", "a_m_y_aa_streetwear_casual_mixed_mid_00", "a_m_x_aa_genpoptowners_casual_mixed_low_00"};
  static const char* const kF[] = {"a_f_x_aa_genpop_casual_mixed_mid_00", "a_f_y_aa_streetwear_casual_mixed_mid_00", "a_f_x_aa_genpoptowners_casual_mixed_low_00"};
  return game::modelKey((woman ? kF : kM)[size_t(std::abs(salt)) % 3]);
}

std::string nameOf(int crew, int i) { return g_crews[crew].who[i].first + " " + g_crews[crew].who[i].last; }

void dress(const Ped& p, int crew, int i, bool wanted)
{
  const Person& m = g_crews[crew].who[i];
  persona::Override o;
  o.first = m.first, o.last = m.last, o.priors = 2 + i, o.attitude = i == kBoss ? 0 : 1 + i % 2, o.contraband = 1;
  if (wanted)
    o.warrant = info(crew).charge;
  else
    o.noWarrant = true;
  persona::setOverride(p, o);
}

void letGo(Ped& p)
{
  if (p.valid())
  {
    game::unclaim(p);
    if (game::exists(p) && !contacts::known(p) && !pursuit::involves(p) && !game::dead(p) && (game::inSight(p) || !game::removePed(p)))
      game::ignoreWorld(p, false), game::wander(p), game::release(p);
  }
  p = Ped{};
}

// What you learned, on screen; a name comes with it when there's one left to learn.
void learned(int crew, Lead l, const std::string& title, std::vector<std::string> lines)
{
  Crew& c = g_crews[crew];
  const bool was = ready(c);
  add(c, l);
  if (l != Lead::Spooked)
    shiftcard::lead();
  if (l == Lead::Picture || l == Lead::Talk)
    if (const int n = nextName(c); n >= 0)
      c.who[n].known = true, lines.push_back(core::fmt("%s: %s. Now you have a name.", info(crew).roles[n], nameOf(crew, n).c_str()));
  if (ready(c) && !was)
  {
    lines.push_back("That's enough for a warrant. Pick your day: Crews, on the MDT.");
    radio::later(12.0, [crew] { radio::say(core::fmt("%s, the judge signed. %s are yours when you're ready.", radio::callsignSpoken().c_str(), info(crew).name)); });
  }
  else
    lines.push_back(core::fmt("What you have on %s: %d%%.", info(crew).name, c.lead));
  ui::toast(title, lines, 11.0);
  core::log("crews: %s: %s, %d%%", info(crew).name, title.c_str(), c.lead);
  save();
}

// ---- A tip: they meet somebody ----
struct Tip
{
  int crew = -1, member = -1, blip = 0, gen = 0;
  Spot spot;
  Ped one, two;
  bool making = false, made = false, meeting = false, shot = false, told = false, gone = false;
  Watch w;
  double from = 0, meetAt = 0, goneAt = 0, last = 0, listed = 0;
} g_tip;
double g_tipAt = 0, g_askedAround = -1e9;

void dropTip()
{
  game::blipRemove(g_tip.blip);
  letGo(g_tip.one), letGo(g_tip.two);
  const int gen = g_tip.gen + 1;
  g_tip = Tip{};
  g_tip.gen = gen;
}

bool quietNow()
{
  return !callouts::active() && !callouts::pending() && !pursuit::active() && contacts::stoppedCount() == 0 && contacts::custodyCount() == 0 && !airone::up() && !training::underWay() &&
         !affairs::hearing() && !affairs::relieved() && !scene::gunfight() && storm::now() != 2;
}

bool startTip(int crew, double now, bool asked = false)
{
  Crew& c = g_crews[crew];
  std::vector<int> can;
  for (int i = 0; i < kBoss; ++i)
    if (!c.who[i].in)
      can.push_back(i);
  Spot s;
  if (c.rest > 0 || ready(c) || can.empty() || !findSpot(crew, 220.f, 1900.f, &s))
    return false;
  dropTip();
  g_tip.crew = crew, g_tip.member = can[size_t(core::randInt(0, int(can.size()) - 1))], g_tip.spot = s, g_tip.from = now, g_tip.last = now;
  g_tip.blip = game::blipAdd(s.at, "blip_style_objective_minor", nullptr);
  game::blipColour(g_tip.blip, {"color_purple", "color_yellow"});
  radio::sfx(radio::Sfx::Alert);
  radio::say(core::fmt("%s, a tip came in. %s are meeting somebody at %s. Watch them, don't wave at them.", radio::callsignSpoken().c_str(), info(crew).name, s.name.c_str()));
  const bool route = asked || !detective::open(); // (a detective's route to a scene stays)
  ui::toast(std::string("A tip about ") + info(crew).name, {core::fmt(route ? "At %s, %s. The route is set." : "At %s, %s. It's on your map.", s.name.c_str(), core::distance(game::dist2d(s.at, game::pos(game::me()))).c_str()),
                                                            "Park a little way off, lights out, and watch."}, 11.0);
  if (route)
    game::setWaypoint(s.at);
  core::log("crews: tip: %s at %s", info(crew).name, s.name.c_str());
  return true;
}

void makeTip()
{
  g_tip.making = true;
  const int gen = g_tip.gen, crew = g_tip.crew, member = g_tip.member;
  const Vector3 at = g_tip.spot.at;
  const bool woman = g_crews[crew].who[member].woman;
  fleet::inBackground([=] {
    const auto going = [gen] { return gen == g_tip.gen; };
    Vector3 spot = at;
    if (!fleet::footSpot(at, &spot) || game::dist2d(spot, at) > 45.f)
      spot = at;
    Ped one = dressing::make(look(woman, member), spot, 90.f, dressing::Notes{}, going);
    Ped two = game::exists(one) && going() ? dressing::make(look(!woman, member + 1), game::vec(spot.x + 1.5f, spot.y + 0.3f, spot.z), 270.f, dressing::Notes{}, going) : Ped{};
    if (!going() || !game::exists(one) || !game::exists(two))
    {
      for (Ped p : {one, two})
        if (game::exists(p))
          game::unclaim(p), game::removePed(p);
      if (going())
        core::notify("Dispatch: nobody turned up. The tip is closed."), dropTip();
      return;
    }
    dress(one, crew, member, false);
    persona::Override o;
    o.contraband = 1, o.attitude = 1, o.noWarrant = true;
    persona::setOverride(two, o);
    game::turnToFace(one, two), game::turnToFace(two, one);
    radio::later(2.0, [one, two] {
      if (game::exists(one) && !contacts::known(one))
        game::scenario(one, kSmoking);
      if (game::exists(two) && !contacts::known(two))
        game::scenario(two, kWaiting);
    });
    g_tip.one = one, g_tip.two = two, g_tip.made = true;
  });
}

void takePicture()
{
  if (!g_tip.meeting || g_tip.shot)
    return;
  g_tip.shot = true;
  if (!game::inVehicle(game::me()))
    phone::use(game::me(), phone::Use::Film), radio::later(2.5, [] { phone::use(game::me(), phone::Use::None); });
  radio::sfx(radio::Sfx::Select);
  const int crew = g_tip.crew, member = g_tip.member;
  g_crews[crew].who[member].known = true;
  for (const Ped& p : {g_tip.one, g_tip.two})
    persona::conduct(p).found.push_back("A photograph of them handing it over"), persona::conduct(p).extra.push_back(info(crew).charge);
  learned(crew, Lead::Picture, "You have the picture", {core::fmt("%s, handing over a bag. Let them walk, or take them now.", nameOf(crew, member).c_str())});
}

void tipTick(double now)
{
  Tip& t = g_tip;
  if (t.crew < 0)
  {
    if (now < g_tipAt || !enabled || !quietNow())
      return;
    g_tipAt = now + 60.0;
    const int from = core::randInt(0, kCrews - 1);
    for (int n = 0; n < kCrews; ++n)
      if (startTip((from + n) % kCrews, now))
      {
        g_tipAt = now + (jobs::now() == jobrules::Job::Detective ? 600.0 : 900.0) + core::randInt(0, 300);
        return;
      }
    return;
  }
  const double dt = std::max(0.0, std::min(1.0, now - t.last));
  t.last = now;
  const Ped me = game::me();
  const float far_ = game::dist2d(game::pos(me), t.spot.at);
  if (!t.made)
  {
    if (now - t.from > 660.0)
      return core::notify("The meeting is over. Somebody else will know where the next one is."), dropTip();
    if (far_ < 185.f && !t.making)
      makeTip();
    return;
  }
  const Ped one = t.one;
  if (contacts::inCustody(one) || (game::exists(one) && game::dead(one)))
  {
    const int crew = t.crew, member = t.member;
    g_crews[crew].who[member].in = g_crews[crew].who[member].known = true;
    if (contacts::inCustody(one))
      learned(crew, Lead::Member, nameOf(crew, member) + " is in custody", {core::fmt("%s of %s.", info(crew).roles[member], info(crew).name)});
    save();
    jobs::reward(jobs::now(), 8, "one of a crew");
    return dropTip();
  }
  if (!game::exists(one) || pursuit::lost(one) || (far_ > 420.f && !pursuit::involves(one)))
    return dropTip();
  if (contacts::isStopped(one) || pursuit::involves(one))
    return;
  if (t.gone)
  {
    if (now - t.goneAt > 45.0)
      dropTip();
    return;
  }
  const Vehicle car = game::vehicleOf(me);
  const bool lights = game::exists(car) && game::sirenOn(car);
  const float d = game::distTo(one);
  const bool sees = d < kFar && game::clearLos(me, one);
  const See s = watch(t.w, dt, d, sees, duty::lowProfile(), lights);
  if (s == See::Gone)
  {
    t.gone = true, t.goneAt = now;
    game::blipRemove(t.blip);
    for (const Ped& p : {t.one, t.two})
      if (game::exists(p) && !contacts::known(p))
        game::clearTasks(p, false), game::fleeFrom(p, game::pos(me));
    if (!t.shot)
      learned(t.crew, Lead::Spooked, "They saw you", {"They're running. You can still catch one."});
    return;
  }
  if (!t.told && sees)
  {
    t.told = true;
    ui::toast("That's them", {"Keep your distance and keep them in sight. Wait for the bag."}, 7.0);
  }
  if (t.told && !t.meeting && now - t.listed > 4.0)
    t.listed = now, hud::todo(info(t.crew).name, t.w.heat > 0.35f ? "Too close!" : core::fmt("%d%%", std::min(100, int(t.w.looked / kWatch * 100.0))), {t.w.heat > 0.35f ? "They're looking at you: back off" : sees ? "Watch them, wait for the bag" : "You can't see them from here"}, 5.0);
  if (s == See::Meeting && !t.meeting)
  {
    t.meeting = true, t.meetAt = now;
    game::clearTasks(t.one, false), game::clearTasks(t.two, false);
    game::turnToFace(t.one, t.two), game::turnToFace(t.two, t.one);
    radio::sfx(radio::Sfx::Plate);
    core::log("crews: the bag changes hands, %.0f m off, heat %.2f", d, t.w.heat);
  }
  if (t.meeting && (now - t.meetAt > kPicture || (t.shot && now - t.meetAt > 8.0)))
  {
    if (!t.shot)
      core::notify("Too late for a picture. They're leaving.");
    t.gone = true, t.goneAt = now;
    game::blipRemove(t.blip);
    for (const Ped& p : {t.one, t.two})
      if (game::exists(p) && !contacts::known(p))
        game::ignoreWorld(p, false), game::wander(p);
  }
}

// ---- The big day ----
enum class Stage
{
  None,
  Making,
  Waiting, // they're in there, and you haven't said go
  Going
};
struct Body
{
  Ped ped;
  int who = -1;
  bool met = false, caught = false, dead = false;
  double at = 0; // when it's their turn
};
struct Raid
{
  Stage stage = Stage::None;
  int crew = -1;
  Way way = Way::Units;
  Spot spot;
  uint64_t seed = 0;
  std::vector<Body> people;
  bool loud = false, sent = false, bagged = false, told = false;
  double since = 0, wentAt = 0;
} g_raid;
int g_day = -1, g_raidGen = 0; // the crew whose day it is
Way g_way = Way::Units;
Spot g_den;

void build(int gen)
{
  const auto going = [gen] { return gen == g_raidGen && g_raid.stage == Stage::Making; };
  if (!going())
    return;
  const int crew = g_raid.crew;
  const Vector3 at = g_raid.spot.at;
  Vector3 mid = at;
  if (!fleet::footSpot(at, &mid) || game::dist2d(mid, at) > 60.f)
    mid = at;
  std::vector<Body> made;
  std::vector<int> who = {kBoss};
  for (int i = 0; i < kBoss; ++i)
    if (!g_crews[crew].who[i].in && who.size() < 4)
      who.push_back(i);
  for (size_t n = 0; n < who.size() && going(); ++n)
  {
    const int i = who[n];
    const float a = float(n) * 1.7f, r = 1.6f + 0.8f * float(n);
    Ped p = dressing::make(look(g_crews[crew].who[i].woman, i + crew), game::vec(mid.x + std::cos(a) * r, mid.y + std::sin(a) * r, mid.z), a * 57.3f + 180.f, dressing::Notes{}, going);
    if (!game::exists(p))
      continue;
    dress(p, crew, i, true);
    if (meets(g_raid.seed, i, g_raid.way, false) == Meet::Fights)
    {
      persona::Override o;
      const Person& m = g_crews[crew].who[i];
      o.first = m.first, o.last = m.last, o.warrant = info(crew).charge, o.priors = 4, o.attitude = 2, o.armed = 1, o.contraband = 1;
      persona::setOverride(p, o);
    }
    persona::conduct(p).extra.push_back(info(crew).charge);
    Body b;
    b.ped = p, b.who = i;
    made.push_back(b);
  }
  if (!going())
  {
    for (Body& b : made)
      game::unclaim(b.ped), game::removePed(b.ped);
    return;
  }
  g_raid.people = made;
  if (made.empty())
  {
    core::notify("Dispatch: the place is empty. They were never here.");
    return callouts::finish("Nothing found");
  }
  static const uint32_t kPose[] = {kSmoking, 0xA98783F1u /* on the phone */, kWaiting, 0x240964F6u /* arms crossed */};
  for (size_t n = 0; n < made.size(); ++n)
    game::scenario(made[n].ped, kPose[n % 4]);
  g_raid.stage = Stage::Waiting;
  g_raid.since = core::now();
  core::log("crews: the big day: %d of them at %s", int(made.size()), g_raid.spot.name.c_str());
}

void go()
{
  if (g_raid.stage != Stage::Waiting)
    return;
  g_raid.stage = Stage::Going, g_raid.wentAt = core::now();
  radio::call("All units, go. Go, go, go.", nullptr, true);
  radio::youSay("Police! Nobody move!", nullptr, true);
  for (size_t n = 0; n < g_raid.people.size(); ++n)
  {
    Body& b = g_raid.people[n];
    b.at = core::now() + 0.7 + 0.5 * double(n);
    if (game::exists(b.ped))
      callouts::addSuspect(b.ped);
  }
  core::log("crews: go, %s%s", wayName(g_raid.way), g_raid.loud ? ", and they heard you" : "");
}

void meet(Body& b)
{
  b.met = true;
  const Ped p = b.ped;
  const Meet m = meets(g_raid.seed, b.who, g_raid.way, g_raid.loud);
  game::clearTasks(p, false);
  if (m == Meet::GivesUp)
  {
    game::ignoreWorld(p, true);
    contacts::disarm(p);
    contacts::stop(p, false, true);
    game::handsUp(p, game::me(), 60000);
    contacts::hold(p, 60.0);
    radio::react(p, radio::Line::Surrender);
  }
  else if (m == Meet::Runs)
    game::ignoreWorld(p, false), pursuit::start(p, info(g_raid.crew).charge, g_raid.way != Way::Quiet);
  else
  {
    game::ignoreWorld(p, false);
    persona::conduct(p).fought = true;
    persona::conduct(p).extra.push_back("Assault with a firearm on a police officer");
    game::setAccuracy(p, 16);
    game::armBasic(p);
    game::fight(p, game::me());
  }
}
} // namespace

bool can(int)
{
  load();
  return g_day >= 0 && !airone::up() && g_raid.stage == Stage::None;
}

bool pick(int, Vector3* at, float* heading)
{
  if (g_day < 0)
    return false;
  *at = g_den.at, *heading = 0.f;
  return true;
}

bool approach(int)
{
  callouts::Info i;
  if (g_day < 0 || !callouts::info(&i))
    return false;
  ++g_raidGen;
  g_raid = Raid{};
  g_raid.crew = g_day, g_raid.way = g_way, g_raid.spot = g_den;
  g_raid.seed = mix(uint64_t(std::time(nullptr)) * 7919ull + uint64_t(core::randInt(1, 1 << 30)));
  g_raid.stage = Stage::Making;
  g_day = -1;
  dropTip();
  const int gen = g_raidGen;
  fleet::inBackground([gen] { build(gen); });
  return true;
}

void onScene(int) {}

void run(int)
{
  if (g_raid.stage == Stage::None || g_raid.stage == Stage::Making)
    return;
  const double now = core::now();
  const Ped me = game::me();
  const float d = game::dist2d(game::pos(me), g_raid.spot.at);
  const Vehicle car = game::vehicleOf(me);
  if (g_raid.stage == Stage::Waiting)
  {
    if (!g_raid.sent && d < 700.f)
    {
      g_raid.sent = true;
      if (g_raid.way == Way::Units)
        backup::request(backup::Type::Patrol2), backup::request(backup::Type::Patrol2);
      else if (g_raid.way == Way::Swat)
        backup::request(backup::Type::Swat);
    }
    if (d < 230.f && game::exists(car) && game::sirenOn(car) && !g_raid.loud)
      g_raid.loud = true, core::notify("They'll have heard your siren.");
    if (!g_raid.told && d < 150.f)
    {
      g_raid.told = true;
      hud::todo(info(g_raid.crew).name, "", {"Siren off, get close", "Wait for your people", "Then give the word"}, 14.0);
    }
    if (d < 65.f && !ui::isOpen())
      prompt::offer("Give the word: go!", [] { go(); });
    bool near_ = false;
    for (const Body& b : g_raid.people)
      near_ |= game::exists(b.ped) && (game::distTo(b.ped) < 9.f || contacts::known(b.ped) || game::dead(b.ped));
    if (near_ || (g_raid.loud && d < 60.f)) // (they've seen you: it's now)
      go();
    return;
  }
  for (Body& b : g_raid.people)
  {
    if (!game::exists(b.ped))
      continue;
    if (game::dead(b.ped))
    {
      b.dead = true;
      continue;
    }
    if (contacts::inCustody(b.ped))
    {
      if (!b.caught && !g_raid.bagged)
        g_raid.bagged = true, evidence::seized(b.ped, {info(g_raid.crew).stash}, "at the place they met");
      b.caught = true;
      continue;
    }
    if (!b.met && now > b.at && !contacts::isStopped(b.ped))
      meet(b);
  }
}

void ended(int, const char* outcome)
{
  ++g_raidGen;
  const Raid r = g_raid;
  g_raid = Raid{};
  if (r.stage == Stage::None)
    return;
  Outcome o;
  std::string free_;
  for (Body b : r.people)
  {
    const bool there = game::exists(b.ped);
    b.caught = b.caught || (there && contacts::inCustody(b.ped));
    b.dead = b.dead || (there && game::dead(b.ped));
    ++o.all;
    if (b.caught || b.dead)
      ++o.taken, o.boss |= b.who == kBoss, g_crews[r.crew].who[b.who].in = true;
    g_crews[r.crew].who[b.who].known |= r.stage == Stage::Going;
    letGo(b.ped);
  }
  core::log("crews: the big day is over (%s): %d of %d, %s", outcome, o.taken, o.all, o.boss ? "with the boss" : "without the boss");
  if (r.stage != Stage::Going) // (you never went in: another day)
    return save();
  const std::string boss = nameOf(r.crew, kBoss), name = info(r.crew).name;
  o.points = points(o);
  std::vector<std::string> lines = {core::fmt("%d of %d are off the street.", o.taken, o.all)};
  if (o.boss)
    lines.push_back(boss + ", the one at the top, is one of them."), lines.push_back("That's the end of them, for now.");
  else
    lines.push_back(boss + " got away. You know them by now: it won't take as long the next time.");
  if (career::enabled())
    career::award(o.points), lines.push_back(core::fmt("%d points for your career.", o.points));
  after(g_crews[r.crew], o);
  if (o.boss)
    history::add(historyrules::Kind::Boss, boss, name, r.spot.name);
  jobs::reward(jobs::now(), o.boss ? 40 : 12, "the big day");
  save();
  ui::toast("The big day: " + name, lines, 14.0);
}

void shiftStarted()
{
  if (!unfinished::on)
    return;
  load();
  for (int c = 0; c < kCrews; ++c)
    if (shift(g_crews[c], c))
      core::log("crews: %s are back, under somebody new", info(c).name);
  save();
}

void tick(double now)
{
  if (!unfinished::on)
    return;
  static double s_next = 0;
  if (now < s_next)
    return;
  s_next = now + 0.2;
  if (!duty::on())
  {
    if (g_tip.crew >= 0)
      dropTip();
    g_tipAt = now + 360.0 + core::randInt(0, 240);
    return;
  }
  load();
  if (!g_listed)
  {
    g_listed = true;
    callouts::addScripted("crewraid", "The big day", "Your warrant for a street crew. They're all in one place, and they don't know yet.", "", 2, 0, kFirst, "built-in");
  }
  tipTick(now);
}

void draw(double)
{
  const Tip& t = g_tip;
  if (t.crew < 0 || !t.made || t.gone || ui::isOpen() || mdt::up() || !game::exists(t.one) || contacts::known(t.one))
    return;
  if (t.meeting && !t.shot && game::distTo(t.one) < kFar)
    prompt::offer("Take the picture!", [] { takePicture(); });
  if (!t.told || t.shot)
    return;
  float x, y;
  const Vector3 at = game::pos(t.one);
  if (game::screenPos(game::vec(at.x, at.y, at.z + 1.15f), &x, &y))
    hud::marker(x, y, t.meeting ? "NOW" : info(t.crew).name, core::distance(game::distTo(t.one)));
}

void clear()
{
  if (g_raid.stage != Stage::None)
    ended(0, "cleared");
  dropTip();
  g_asked.clear();
  g_day = -1;
}

// ---- Asking ----
bool worthAsking(const Ped& p)
{
  load();
  if (!enabled || std::any_of(g_asked.begin(), g_asked.end(), [&](const std::pair<Ped, bool>& a) { return a.first == p; }))
    return false;
  const int c = crewFor(persona::charges(p));
  return c >= 0 && g_crews[c].rest == 0 && !ready(g_crews[c]);
}

std::string answer(const Ped& p)
{
  const uint64_t seed = mix(p.a ^ mix(p.b));
  const int c = crewFor(persona::charges(p)), n = roll(seed, 5, 3);
  if (c < 0 || !tells(persona::of(p).attitude, questions::silent(p), seed))
  {
    static const char* const k[] = {"Nobody. I'm self-employed.", "You think I'm stupid? They know where my mom lives.", "Ask me again when I'm not in handcuffs."};
    return k[n];
  }
  static const char* const k[kCrews][3] = {{"The Valets. I only drive them. I don't ask where they go.", "There's a guy with a box of keys. That's all I know, okay?", "They pay two hundred a car. The Valets. You didn't hear it from me."},
                                           {"The Pharmacy. That's what everybody calls it. It's a motel, a different one each week.", "I just run bags for them. It's all fake, man, even the bags.", "They've got a press. It's loud. That's how you'd find them."},
                                           {"It comes in by boat. The Blue Hour, they call themselves. I only carry it up the beach.", "Whoever's got the tide table, that's the one you want.", "They come in without lights. I've never even seen their faces."}};
  return k[c][n];
}

void asked(const Ped& p)
{
  const int c = crewFor(persona::charges(p));
  const bool told = c >= 0 && tells(persona::of(p).attitude, questions::silent(p), mix(p.a ^ mix(p.b)));
  g_asked.push_back({p, told});
  if (told)
    learned(c, Lead::Talk, "Somebody talked", {std::string("They work for ") + info(c).name + "."});
}

// ---- The page ----
int badge()
{
  load();
  return enabled ? int(std::count_if(std::begin(g_crews), std::end(g_crews), [](const Crew& c) { return ready(c); })) : 0;
}

namespace
{
void openDay(int crew)
{
  ui::push({"The big day", [crew](ui::Items& items) {
              items.push_back(ui::info(info(crew).name, [] { return std::string("All of them, in one place"); }, "Pick how you do it. The place goes on your map."));
              for (Way w : {Way::Units, Way::Swat, Way::Quiet})
                items.push_back(ui::colored(ui::action(wayName(w), wayText(w), [crew, w] {
                                              if (!duty::on())
                                                return core::notify("Go on duty first.");
                                              if (callouts::active() || callouts::pending())
                                                return core::notify("You already have a call. End it first (Code 4).");
                                              if (!findSpot(crew, 350.f, 2600.f, &g_den) && !findSpot(crew, 120.f, 6000.f, &g_den))
                                                return core::notify("They're too far out of town. Try again closer to the city.");
                                              g_day = crew, g_way = w;
                                              callouts::requestCall("crewraid");
                                              callouts::accept();
                                              if (!callouts::active())
                                                g_day = -1; // (no way there: you've been told)
                                            }), ui::kGreen));
            }});
}

void openCrew(int crew)
{
  ui::push({info(crew).name, [crew](ui::Items& items) {
              const Crew& c = g_crews[crew];
              const float part = float(c.lead) / float(kReady);
              if (c.rest > 0)
                items.push_back(ui::colored(ui::info("Off the street", [] { return std::string(); }, "Their boss is locked up. Somebody will want the job."), ui::kGreen));
              else
              {
                ui::Item bar = ui::info("What you have on them", [part] { return core::fmt("%d%%", int(part * 100.f)); }, info(crew).way);
                bar.bar = [part] { return part; };
                items.push_back(bar);
                if (ready(c))
                  items.push_back(ui::colored(ui::link("The big day", "You have the warrant. Go and get all of them.", [crew] { openDay(crew); }), ui::kGreen));
                else if (g_tip.crew == crew)
                {
                  const Vector3 at = g_tip.spot.at;
                  items.push_back(ui::colored(ui::action("Route to the meeting", core::fmt("At %s. Park a little way off, lights out.", g_tip.spot.name.c_str()), [at] {
                                                game::setWaypoint(at);
                                                core::notify("The route is set.");
                                              }), ui::kGreen));
                }
                else
                  items.push_back(ui::action("Ask around", "Somebody always knows where they meet next.", [crew] {
                    const double now = core::now();
                    if (!duty::on())
                      return core::notify("Go on duty first.");
                    if (now - g_askedAround < 60.0)
                      return core::notify("Give people a minute. They've only just stopped talking about the last time.");
                    if (!quietNow())
                      return core::notify("Finish what you're doing first.");
                    if (!startTip(crew, now, true))
                      return core::notify("Nobody around here knows anything. Try closer to the city.");
                    g_askedAround = now;
                    ui::close();
                  }));
              }
              items.push_back(ui::section("Who they are"));
              for (int i = kBoss; i >= 0; --i)
              {
                const Person& p = c.who[i];
                const std::string state = p.in ? "Locked up" : p.known ? "Out there" : "";
                items.push_back(ui::colored(ui::info(std::string(info(crew).roles[i]) + ": " + (p.known || p.in ? nameOf(crew, i) : "nobody you know yet"), [state] { return state; }), p.in ? ui::kGrey : p.known ? ui::kAmber : 0u));
              }
              items.push_back(ui::section(""));
              items.push_back(ui::info("What people say", [] { return std::string(); }, info(crew).line));
            }});
}
} // namespace

void rows(ui::Items& items)
{
  load();
  if (!enabled)
    return;
  for (int c = 0; c < kCrews; ++c)
  {
    const Crew& w = g_crews[c];
    ui::Item it = ui::link(info(c).name, info(c).way, [c] { openCrew(c); });
    const std::string value = w.rest > 0 ? "Off the street" : ready(w) ? "Ready: pick your day" : g_tip.crew == c ? core::fmt("A tip, %d%%", w.lead) : core::fmt("%d%%", w.lead);
    it.value = [value] { return value; };
    items.push_back(ui::colored(it, ready(w) ? ui::kGreen : g_tip.crew == c ? ui::kAmber : 0u));
  }
}

void open()
{
  load();
  ui::push({"Crews", [](ui::Items& items) {
              if (enabled)
              {
                items.push_back(ui::section("On the street"));
                rows(items);
              }
              heist::crewRows(items);
            }});
}

void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("street_crews", enabled ? 1 : 0);
  ini.save(core::iniPath());
}
} // namespace crews
