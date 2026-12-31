#include "heist.h"
#include "unfinished.h"

#include "airone.h"
#include "dressing.h"
#include "evidence.h"
#include "fleet.h"
#include "heistrules.h"
#include "history.h"
#include "hud.h"
#include "jobs.h"
#include "police.h"
#include "radio.h"

#include <ctime>
#include <sstream>

namespace heist
{
bool enabled = true;

void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("robberies", enabled ? 1 : 0);
  ini.save(core::iniPath());
}

namespace
{
using namespace heistrules;
#include "places.inc"

// ---- The crews, kept between sessions ----
Gang g_gangs[kCrewCount];
bool g_loaded = false, g_unread = false, g_listed = false;
double g_lastJob = -1e9;

std::wstring path() { return core::dataDir() + L"heists.txt"; }

void save()
{
  if (g_unread)
    return;
  std::string s;
  for (const Gang& g : g_gangs)
    s += core::fmt("crew %d %d %d %d %d%d%d%d\n", g.crew, g.wave, g.jobs, g.away, int(g.who[0].in), int(g.who[1].in), int(g.who[2].in), int(g.who[3].in));
  core::writeText(path(), s);
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  for (int i = 0; i < kCrewCount; ++i)
    g_gangs[i] = gang(i, 0);
  std::string text;
  g_unread = !core::readText(path(), &text);
  std::istringstream in(text);
  std::string what, bits;
  for (int crew, wave, jobs_, away; in >> what >> crew >> wave >> jobs_ >> away >> bits;)
    if (what == "crew" && crew >= 0 && crew < kCrewCount && wave >= 0 && wave < 100000 && bits.size() == size_t(kMembers))
    {
      Gang g = gang(crew, wave);
      g.jobs = std::max(0, jobs_), g.away = std::max(0, away);
      for (int i = 0; i < kMembers; ++i)
        g.who[i].in = bits[size_t(i)] == '1';
      g_gangs[crew] = g;
    }
}

// ---- The robbery at hand ----
enum class Stage
{
  None,
  Making,
  Inside, // they're in there, and don't know you (or do)
  Standoff,
  Out // on the street
};
struct Robber
{
  Ped ped;
  int member = -1;
  bool out = false, caught = false, dead = false, met = false, going = false;
  Meet will = Meet::Runs;
  double next = 0;
};
struct Job
{
  Stage stage = Stage::None;
  Plan plan;
  int script = 0;
  std::string place;
  Vector3 at{}, door{}, curb{};
  float curbHeading = 0.f;
  Vehicle car, truck;
  std::vector<Robber> robbers;
  std::vector<Ped> hostages;
  int freed = 0, hurt = 0, money = 0;
  bool loud = false, surprised = false, left = false, recovered = false, chased = false, told = false, surrendering = false, swat = false;
  double since = 0, stageAt = 0, waitedFrom = 0, lineAt = 0, outAt = 0, nextOut = 0, swatAt = 0;
  Talk talk;
} g;
int g_place = -1;
int g_gen = 0;

Vector3 placeAt(int i) { return game::vec(kPlaces[i].x, kPlaces[i].y, kPlaces[i].z); }

Kind kindOf(int script) { return Kind(std::max(0, std::min(int(Kind::Count) - 1, script - kFirst))); }

const char* charge()
{
  return g.plan.kind == Kind::Loner ? "Armed robbery" : g.plan.kind == Kind::Truck ? "Armed robbery of an armored truck" : "Bank robbery";
}

void stage(Stage s)
{
  static const char* const k[] = {"none", "making", "inside", "standoff", "out"};
  g.stage = s;
  g.stageAt = core::now();
  core::log("heist: %s", k[int(s)]);
}

// Whoever just came out of the door: they come up over half a second instead of from one frame to the next.
struct Fade
{
  Ped p;
  double from = 0;
};
std::vector<Fade> g_fades;

void put(const Ped& p, bool out) // out of the door, or not there yet
{
  if (!game::exists(p))
    return;
  if (out)
    ENTITY::SET_ENTITY_ALPHA(p, 0, FALSE), g_fades.push_back({p, core::now()});
  game::hide(p, !out);
}

void fadeTick(double now, bool all)
{
  for (size_t i = 0; i < g_fades.size();)
  {
    const Fade f = g_fades[i];
    const float t = all ? 1.f : float((now - f.from) / 0.5);
    if (game::exists(f.p))
      ENTITY::SET_ENTITY_ALPHA(f.p, std::max(0, std::min(255, int(t * 255.f))), FALSE);
    if (t >= 1.f || !game::exists(f.p))
      g_fades.erase(g_fades.begin() + std::ptrdiff_t(i));
    else
      ++i;
  }
}

bool still(int gen) { return gen == g_gen && g.stage == Stage::Making; }

uint64_t streetModel(bool woman, int salt)
{
  static const char* const kM[] = {"a_m_x_aa_genpop_casual_mixed_mid_00", "a_m_x_aa_daywear_casual_mixed_mid_00", "a_m_x_aa_genpoptowners_casual_mixed_low_00", "a_m_y_aa_streetwear_casual_mixed_mid_00"};
  static const char* const kF[] = {"a_f_x_aa_genpop_casual_mixed_mid_00", "a_f_x_aa_daywear_casual_mixed_mid_00", "a_f_x_aa_genpoptowners_casual_mixed_low_00", "a_f_y_aa_streetwear_casual_mixed_mid_00"};
  return game::modelKey((woman ? kF : kM)[roll(g.plan.seed, 60 + salt, 4)]);
}

void build(int gen)
{
  if (!still(gen))
    return;
  const Plan p = g.plan;
  const auto going = [gen] { return still(gen); };
  const auto car = [&](const char* name, Vector3 at, float h) {
    Vehicle v = fleet::spawnVehicle({{game::modelKey(name), {}, name}}, at, h, "");
    if (game::exists(v))
      game::keep(v), game::claim(v);
    return v;
  };
  Vehicle away, truck;
  std::vector<Robber> robbers;
  std::vector<Ped> hostages;
  Vector3 door = g.at, curb = g.at;
  float h = 0.f;
  if (p.kind == Kind::Truck)
  {
    if (fleet::roadAt(g.at, &curb, &h))
      truck = car("stockade", curb, h);
    const float r = h * 0.01745329f;
    curb = game::vec(curb.x + std::sin(r) * 11.f, curb.y - std::cos(r) * 11.f, curb.z); // (behind it)
    door = game::exists(truck) ? game::offset(truck, 2.6f, -3.5f, 0.f) : curb;
  }
  else
  {
    if (!fleet::footSpot(g.at, &door) || game::dist2d(door, g.at) > 60.f)
      door = g.at;
    Vector3 node;
    if (!fleet::curbNear(door, &curb) || game::dist2d(curb, door) > 70.f)
      curb = door, curb.x += 6.f;
    if (!fleet::roadAt(curb, &node, &h))
      h = 0.f;
  }
  if (going() && p.kind != Kind::Loner)
  {
    static const char* const kCars[] = {"granger", "baller2", "tailgater2", "burrito", "speedo", "buffalo"};
    away = car(kCars[roll(p.seed, 9, 6)], curb, h);
    if (!game::exists(away) && going())
      away = car("granger", curb, h);
  }
  const Gang* gang_ = p.crew >= 0 ? &g_gangs[p.crew] : nullptr;
  std::vector<int> members;
  if (gang_)
    for (int i = 0; i < kMembers; ++i)
      if (!gang_->who[i].in)
        members.push_back(i);
  for (int i = 0; i < p.robbers && going(); ++i)
  {
    Robber r;
    persona::Override o;
    bool woman = roll(p.seed, 20 + i, 10) < 3;
    if (gang_ && i < int(members.size()))
    {
      r.member = members[size_t(i)];
      const Member& m = gang_->who[r.member];
      woman = m.woman, o.first = m.first, o.last = m.last;
      if (gang_->away > 0)
        o.warrant = "Bank robbery";
    }
    o.armed = 1, o.priors = 1 + roll(p.seed, 30 + i, 5), o.attitude = p.kind == Kind::Loner ? 1 : 2;
    if (o.warrant.empty())
      o.noWarrant = true;
    const Vector3 spot = game::vec(door.x + float(i) * 0.9f, door.y + float(i % 2) * 0.7f, door.z);
    const uint64_t mask = game::modelKey(woman ? "m_rob_bank_f_00" : i % 2 ? "ie_smgrb_robbers_m_00" : "m_rob_bank_m_00");
    Ped ped;
    if (p.kind != Kind::Loner)
      ped = dressing::make(mask, spot, h + 90.f, dressing::Notes{}, going);
    if (!game::exists(ped) && going())
      ped = dressing::make(streetModel(woman, i), spot, h + 90.f, dressing::Notes{}, going);
    if (!game::exists(ped))
      continue;
    persona::setOverride(ped, o);
    const bool wheel = i == 0 && game::exists(away);
    if (wheel)
      game::seatIn(ped, away, -1);
    else if (p.kind != Kind::Truck)
      put(ped, false);
    r.ped = ped;
    r.out = wheel || p.kind == Kind::Truck;
    r.will = meets(p.seed, i, false, 0);
    robbers.push_back(r);
  }
  const int people = p.kind == Kind::Truck ? 2 : p.hostages;
  for (int i = 0; i < people && going(); ++i)
  {
    const bool woman = roll(p.seed, 70 + i, 2) == 1;
    const uint64_t model = p.kind == Kind::Truck ? game::modelKey(woman ? "s_f_x_aa_securityguardbank_00" : "s_m_x_aa_securityguardbank_00")
                           : p.kind == Kind::Bank && i == 0 ? game::modelKey(woman ? "s_f_x_aa_banktellermid_00" : "s_m_x_aa_banktellermid_00")
                           : p.kind == Kind::Loner && i == 0 ? game::modelKey(woman ? "s_f_x_aa_shopkeeperconveniencestorefranchise_00" : "s_m_x_aa_shopkeeperconveniencestorefranchise_00")
                                                             : streetModel(woman, 10 + i);
    const Vector3 spot = p.kind == Kind::Truck && game::exists(truck) ? game::offset(truck, 2.4f, 2.f + float(i) * 1.6f, 0.f) : game::vec(door.x - 0.8f - float(i) * 0.7f, door.y + 0.5f, door.z);
    Ped ped = dressing::make(model, spot, h + 90.f, dressing::Notes{}, going);
    if (!game::exists(ped) && going())
      ped = dressing::make(streetModel(woman, 10 + i), spot, h + 90.f, dressing::Notes{}, going);
    if (!game::exists(ped))
      continue;
    if (p.kind != Kind::Truck)
      put(ped, false);
    else if (!robbers.empty())
      game::handsUp(ped, robbers[0].ped, 90000);
    hostages.push_back(ped);
  }
  if (!going())
  {
    for (Robber& r : robbers)
      game::unclaim(r.ped), game::removePed(r.ped);
    for (Ped& p2 : hostages)
      game::unclaim(p2), game::removePed(p2);
    for (Vehicle v : {away, truck})
      if (game::exists(v))
        game::unclaim(v), game::removeVehicle(v);
    return;
  }
  g.car = away, g.truck = truck, g.robbers = robbers, g.hostages = hostages, g.door = door, g.curb = curb, g.curbHeading = h;
  g.since = core::now();
  g.plan.hostages = p.kind == Kind::Truck ? 0 : int(hostages.size());
  g.talk = call(g.plan);
  core::log("heist: made: %d robbers, %d others, car %s, %.0f m from you, %s", int(robbers.size()), int(hostages.size()), game::exists(away) ? "yes" : "no",
            game::distTo(robbers.empty() ? game::me() : robbers[0].ped), p.holdsUp ? "they'll stay inside" : core::fmt("out in %.0f s", p.inside).c_str());
  if (robbers.empty())
  {
    core::notify("Dispatch: false alarm, the bank called back. Disregard.");
    return callouts::finish("Nothing found");
  }
  stage(Stage::Inside);
}

// ---- Out on the street ----
int units()
{
  int n = 0;
  for (const Ped& o : backup::officers())
    n += game::dist(game::pos(o), g.door) < 70.f ? 1 : 0;
  return n;
}

void giveUp(Robber& r)
{
  const Ped p = r.ped;
  r.met = true, r.going = false;
  game::ignoreWorld(p, true);
  contacts::disarm(p);
  game::clearTasks(p, false);
  contacts::stop(p, false, true);
  game::handsUp(p, game::me(), 60000);
  contacts::hold(p, 60.0);
  radio::react(p, radio::Line::Surrender);
}

void fightBack(Robber& r)
{
  r.met = true, r.going = false;
  game::ignoreWorld(r.ped, false);
  persona::conduct(r.ped).fought = true;
  persona::conduct(r.ped).extra.push_back("Assault with a firearm on a police officer");
  game::setAccuracy(r.ped, 18);
  game::armBasic(r.ped);
  game::fight(r.ped, game::me());
}

void comeOut(bool forced)
{
  if (g.stage == Stage::Out)
    return;
  stage(Stage::Out);
  g.outAt = core::now();
  g.surprised = !g.loud && !forced && g.waitedFrom > 0 && core::now() - g.waitedFrom > 5.0;
  const int with = units();
  for (size_t i = 0; i < g.robbers.size(); ++i)
  {
    Robber& r = g.robbers[i];
    if (!game::exists(r.ped))
      continue;
    if (!r.out)
      put(r.ped, true), r.out = true;
    r.will = meets(g.plan.seed, int(i), g.surprised, with);
    std::vector<std::string>& extra = persona::conduct(r.ped).extra;
    extra.push_back(charge());
    game::ignoreWorld(r.ped, true);
    game::clearTasks(r.ped, false);
    if (!(i == 0 && game::exists(g.car)))
      game::armBasic(r.ped);
    callouts::addSuspect(r.ped);
    if (game::exists(g.car) && !game::inVehicle(r.ped))
      game::enterVehicle(r.ped, g.car, int(i) - 1, 3.f), r.going = true;
    r.next = core::now() + 1.0;
  }
  // The people inside run the other way.
  for (const Ped& h : g.hostages)
    if (game::exists(h) && g.plan.kind != Kind::Truck)
      put(h, true), game::clearTasks(h, false), game::flee(h, g.robbers[0].ped);
  if (game::dist2d(game::pos(game::me()), g.door) < 200.f)
    core::notify(g.surprised ? "Here they come. They haven't seen you." : g.plan.kind == Kind::Truck ? "They've seen you!" : "They're coming out!");
  radio::say(core::fmt("All units, suspects are leaving %s.", g.place.empty() ? "the scene" : g.place.c_str()), true);
}

void surrenderAll(double now)
{
  // One after the other, hands first.
  if (now < g.nextOut)
    return;
  g.nextOut = now + 3.0;
  for (Robber& r : g.robbers)
    if (game::exists(r.ped) && !r.met && !r.dead)
    {
      if (!r.out)
        put(r.ped, true), r.out = true;
      if (game::inVehicle(r.ped))
        game::leaveVehicle(r.ped);
      persona::conduct(r.ped).extra.push_back(charge());
      callouts::addSuspect(r.ped);
      giveUp(r);
      return;
    }
  for (const Ped& h : g.hostages)
    if (game::exists(h) && !game::visible(h))
      put(h, true), game::wander(h), ++g.freed;
  g.surrendering = false;
  stage(Stage::Out);
  g.left = true; // (nobody is going anywhere)
}

void outTick(double now)
{
  const Ped me = game::me();
  const Vector3 here = game::pos(me);
  const bool carThere = game::exists(g.car) && !game::dead(g.car);
  Robber* wheel = !g.robbers.empty() && carThere ? &g.robbers[0] : nullptr;
  bool everyoneIn = true;
  for (size_t i = 0; i < g.robbers.size(); ++i)
  {
    Robber& r = g.robbers[i];
    if (!game::exists(r.ped))
      continue;
    if (game::dead(r.ped))
    {
      r.dead = true;
      continue;
    }
    if (contacts::inCustody(r.ped))
    {
      if (!r.caught)
      {
        r.caught = true;
        if (!g.recovered)
        {
          g.recovered = true;
          evidence::seized(r.ped, {core::fmt("$%d in cash with red dye on it, stolen", g.money)}, "in a bag they carried");
        }
      }
      continue;
    }
    if (contacts::isStopped(r.ped) || pursuit::involves(r.ped) || now < r.next)
      continue;
    r.next = now + 0.5;
    const bool inCar = game::inVehicle(r.ped);
    const float d = game::dist(game::pos(r.ped), here);
    // You're there as they come out.
    if (!r.met && !inCar && d < 38.f && !airone::up() && game::clearLos(me, r.ped) && now - g.outAt > 1.2)
    {
      if (r.will == Meet::GivesUp)
      {
        giveUp(r);
        continue;
      }
      if (r.will == Meet::Fights)
      {
        fightBack(r);
        continue;
      }
      r.met = true;
    }
    if (r.met && r.will == Meet::Fights)
      continue;
    if (!inCar && carThere && !g.left && wheel && !wheel->caught && !wheel->dead && !contacts::isStopped(wheel->ped))
    {
      everyoneIn = false;
      if (!r.going || now - g.outAt > 8.0)
        r.going = true, r.next = now + 4.0, game::enterVehicle(r.ped, g.car, int(i) - 1, 3.f);
    }
    else if (!inCar)
      pursuit::start(r.ped, charge()); // the car is gone, or nobody drives it: on foot
    else if (!wheel || (int(i) > 0 && !g.left && (wheel->caught || wheel->dead || contacts::isStopped(wheel->ped))))
      game::leaveVehicle(r.ped), r.next = now + 2.5;
    else if (g.left && int(i) > 0 && wheel)
    {
      // In the back while the driver runs from you: once that's over they're out as well.
      if (pursuit::lost(wheel->ped))
      {
        Ped p = r.ped;
        if (!game::inSight(p))
          game::unclaim(p), game::removePed(p);
      }
      else if (!pursuit::involves(wheel->ped) && game::speed(g.car) < 1.5f)
      {
        game::leaveVehicle(r.ped);
        r.next = now + 2.5;
      }
    }
  }
  if (wheel && !g.left && !wheel->caught && !wheel->dead && game::exists(wheel->ped) && !contacts::isStopped(wheel->ped) && !pursuit::involves(wheel->ped))
  {
    const bool stood = now - g.outAt > (g.surprised ? 16.0 : 11.0);
    if ((everyoneIn && now - g.outAt > 1.5) || stood)
    {
      g.left = true;
      if (!game::inVehicle(wheel->ped))
        return;
      if (game::dist2d(here, g.door) < 600.f || airone::up())
        g.chased = true, pursuit::start(wheel->ped, charge());
      else
        game::driveWander(wheel->ped, g.car, 26.f, game::drive::kReckless);
    }
  }
  if (g.left && !g.chased && wheel && !wheel->caught && !wheel->dead && game::inVehicle(wheel->ped) && !contacts::isStopped(wheel->ped) && game::distTo(wheel->ped) < 160.f && game::inSight(wheel->ped))
    g.chased = true, pursuit::start(wheel->ped, charge()); // (you caught up with them)
  if (g.left && !g.chased && wheel && !pursuit::active() && game::inVehicle(wheel->ped) && game::distTo(wheel->ped) > 420.f && !game::inSight(wheel->ped) && !wheel->caught)
    callouts::finish("Suspects escaped");
}

// Some of a crew are in: what's left of it. WHO: the last one taken.
std::string shrink(int crew, const std::string& who, const std::string& where)
{
  Gang& gg = g_gangs[crew];
  const char* const name = kCrews[crew].name;
  const int out = gg.freeOnes();
  if (out >= 2)
    return {};
  Gang next = gang(crew, gg.wave + 1); // (in a while somebody else goes by the name)
  std::string line;
  if (out == 0)
  {
    line = core::fmt("That was the last of %s.", name);
    history::add(historyrules::Kind::Crew, who, name, where);
    jobs::reward(jobrules::Job::Detective, 40, "the last of a crew");
  }
  else
  {
    // One alone robs no banks: they find others.
    line = core::fmt("%s: one left. They'll need new friends first.", name);
    line[0] = char(std::toupper(static_cast<unsigned char>(line[0])));
    for (const Member& m : gg.who)
      if (!m.in)
        next.who[0] = m;
    next.jobs = gg.jobs, next.away = gg.away;
  }
  gg = next;
  return line;
}

// ---- A tip about one who got away ----
struct Lead
{
  int crew = -1, member = -1, place = -1, blip = 0;
  Ped ped;
  bool making = false, seen = false;
  double from = 0;
} g_lead;
double g_leadAt = 0;
int g_leadGen = 0;

void dropLead()
{
  game::blipRemove(g_lead.blip);
  Ped p = g_lead.ped;
  if (p.valid())
  {
    game::unclaim(p);
    if (game::exists(p) && !contacts::known(p) && !pursuit::involves(p) && !game::dead(p) && (game::inSight(p) || !game::removePed(p)))
      game::ignoreWorld(p, false), game::release(p);
  }
  g_lead = Lead{};
  ++g_leadGen;
}

void startLead(double now)
{
  g_leadAt = now + 60.0;
  if (!enabled || airone::up() || callouts::active() || callouts::pending() || pursuit::active() || contacts::custodyCount() > 0 || contacts::stoppedCount() > 0 || g.stage != Stage::None)
    return;
  int crew = -1, member = -1, place = -1;
  const int from = core::randInt(0, kCrewCount - 1);
  for (int n = 0; n < kCrewCount && crew < 0; ++n)
    if (const Gang& c = g_gangs[(from + n) % kCrewCount]; c.away > 0 && c.freeOnes() > 0)
      crew = (from + n) % kCrewCount;
  if (crew < 0)
    return;
  const int first = core::randInt(0, kMembers - 1);
  for (int n = 0; n < kMembers && member < 0; ++n)
    if (!g_gangs[crew].who[(first + n) % kMembers].in)
      member = (first + n) % kMembers;
  const Vector3 here = game::pos(game::me());
  std::vector<int> fits;
  for (int i = 0; i < int(std::size(kPlaces)); ++i)
  {
    const PlaceKind k = kPlaces[i].kind;
    const float d = game::dist2d(placeAt(i), here);
    if ((k == PlaceKind::Bar || k == PlaceKind::Food || k == PlaceKind::Park || k == PlaceKind::Gym) && d > 260.f && d < 1600.f)
      fits.push_back(i);
  }
  if (fits.empty())
    return;
  place = fits[size_t(core::randInt(0, int(fits.size()) - 1))];
  g_lead = Lead{};
  g_lead.crew = crew, g_lead.member = member, g_lead.place = place, g_lead.from = now;
  g_leadAt = now + 1500.0;
  const Member& m = g_gangs[crew].who[member];
  const std::string who = m.first + " " + m.last;
  g_lead.blip = game::blipAdd(placeAt(place), "blip_style_objective_minor", nullptr);
  game::blipColour(g_lead.blip, {"color_yellow", "color_orange"});
  radio::sfx(radio::Sfx::Alert);
  radio::say(core::fmt("%s, a tip came in. Somebody at %s looks like %s, wanted for a bank robbery.", radio::callsignSpoken().c_str(), kPlaces[place].name, who.c_str()));
  ui::toast("A tip about " + who, {core::fmt("One of %s, who got away from a robbery.", kCrews[crew].name), core::fmt("Seen at %s, %s. It's on your map.", kPlaces[place].name, core::distance(game::dist2d(placeAt(place), here)).c_str())}, 10.0);
  core::log("heist: tip: %s at %s", who.c_str(), kPlaces[place].name);
}

void leadTick(double now)
{
  if (g_lead.crew < 0)
  {
    if (now >= g_leadAt)
      startLead(now);
    return;
  }
  Lead& l = g_lead;
  const Vector3 here = game::pos(game::me()), at = placeAt(l.place);
  const Member m = g_gangs[l.crew].who[l.member];
  const float d = game::dist2d(here, at);
  if (!l.ped.valid())
  {
    if (now - l.from > 600.0)
    {
      core::notify("Dispatch: %s was gone by now. The tip is closed.", m.first.c_str());
      return dropLead();
    }
    if (d > 170.f || l.making || airone::up())
      return;
    l.making = true;
    const int gen = g_leadGen, crew = l.crew;
    fleet::inBackground([gen, at, m, crew] {
      const auto going = [gen] { return gen == g_leadGen; };
      Vector3 spot = at;
      if (!fleet::footSpot(at, &spot) || game::dist2d(spot, at) > 50.f)
        spot = at;
      static const char* const kM[] = {"a_m_x_aa_genpop_casual_mixed_mid_00", "a_m_x_aa_daywear_casual_mixed_mid_00"};
      static const char* const kF[] = {"a_f_x_aa_genpop_casual_mixed_mid_00", "a_f_x_aa_daywear_casual_mixed_mid_00"};
      Ped p = dressing::make(game::modelKey((m.woman ? kF : kM)[m.last.size() % 2]), spot, float(m.first.size() * 37 % 360), dressing::Notes{}, going);
      if (!game::exists(p))
      {
        if (going())
          core::notify("Dispatch: the caller lost sight of them. The tip is closed."), dropLead();
        return;
      }
      if (!going())
      {
        game::unclaim(p), game::removePed(p);
        return;
      }
      persona::Override o;
      o.first = m.first, o.last = m.last, o.warrant = "Bank robbery", o.priors = 3, o.attitude = 1;
      persona::setOverride(p, o);
      persona::conduct(p).extra.push_back("Bank robbery");
      g_lead.ped = p;
    });
    return;
  }
  const Ped p = l.ped;
  const bool there = game::exists(p);
  if (there)
    game::blipMove(l.blip, game::pos(p));
  if (there && (contacts::inCustody(p) || game::dead(p)))
  {
    const std::string who = m.first + " " + m.last;
    g_gangs[l.crew].who[l.member].in = true;
    std::vector<std::string> lines = {core::fmt("One of %s. A warrant was out for them.", kCrews[l.crew].name)};
    const std::string left = shrink(l.crew, who, kPlaces[l.place].name);
    if (!left.empty())
      lines.push_back(left);
    save();
    jobs::reward(jobrules::Job::Detective, 10, "a robber who got away");
    ui::toast(who + (game::dead(p) ? " is dead" : " is in custody"), lines, 10.0);
    return dropLead();
  }
  if (!there || pursuit::lost(p) || (d > 500.f && !pursuit::involves(p)))
  {
    core::notify("%s got away again.", m.first.c_str());
    return dropLead();
  }
  // Some of them know a police officer when they see one.
  if (!l.seen && !contacts::isStopped(p) && !pursuit::involves(p) && game::distTo(p) < 14.f && !duty::lowProfile() && game::clearLos(p, game::me()))
  {
    l.seen = true;
    if (core::chance(0.5f))
      pursuit::start(p, "Wanted for a bank robbery");
  }
}

// ---- The phone ----
void hostageOut()
{
  for (const Ped& h : g.hostages)
    if (game::exists(h) && !game::visible(h))
    {
      put(h, true);
      ++g.freed;
      game::clearTasks(h, false);
      Vector3 to = game::pos(game::me());
      fleet::footSpot(game::vec(to.x + 3.f, to.y + 3.f, to.z), &to);
      game::runTo(h, to);
      const Ped p = h;
      radio::later(9.0, [p] {
        if (!game::exists(p) || game::dead(p))
          return;
        radio::pedSay(p, "Thank you. Thank you. The others are still in there.", true);
        game::ignoreWorld(p, false);
        game::wander(p);
      });
      return;
    }
}

void after(After a)
{
  switch (a)
  {
  case After::Releases:
    radio::later(3.0, [] {
      if (g.stage == Stage::Standoff)
        hostageOut();
    });
    break;
  case After::Surrender:
    ui::close();
    g.surrendering = true, g.nextOut = core::now() + 5.0;
    core::notify("They're coming out. Hold your fire.");
    break;
  case After::BreaksOut:
    ui::close();
    core::notify("They're breaking out!");
    radio::later(2.0, [] {
      if (g.stage == Stage::Standoff)
        g.loud = true, comeOut(true);
    });
    break;
  default: break;
  }
}

void sayIt(Say s)
{
  if (radio::asking() || g.stage != Stage::Standoff || g.talk.over)
    return;
  const Answer a = say(g.talk, s);
  g.lineAt = core::now() + 14.0;
  core::log("heist: phone: %s: calm %d, trust %d, %d inside, %d", label(s), g.talk.calm, g.talk.trust, g.talk.hostages, int(a.after));
  const int gen = g_gen;
  radio::youSay(yours(s), [a, gen] {
    if (gen != g_gen || g.stage != Stage::Standoff)
      return;
    radio::unit("On the phone", a.text);
    after(a.after);
  });
}

void sendSwat()
{
  if (g.stage != Stage::Standoff || g.swat)
    return;
  g.swat = true;
  g.swatAt = core::now() + 8.0;
  g.talk.over = true;
  ui::close();
  radio::call("Entry team, you have the green light. Go, go, go.", nullptr);
}

void openPhone()
{
  ui::push({"On the phone", [](ui::Items& items) {
              if (g.stage != Stage::Standoff)
                return;
              items.push_back(ui::info("How they sound", [] { return std::string(mood(g.talk)); }, "Listen first. Nobody comes out for somebody they don't trust."));
              items.push_back(ui::info("Still inside", [] { return g.talk.hostages == 1 ? std::string("1 person") : core::fmt("%d people", g.talk.hostages); }));
              for (int i = 0; i < int(Say::Count); ++i)
              {
                const Say s = Say(i);
                const std::string what = s == Say::Offer ? std::string("They want: ") + wants(g.talk) : std::string(yours(s));
                items.push_back(ui::action(label(s), what, [s] { sayIt(s); }));
              }
              if (units() >= 3)
                items.push_back(ui::colored(ui::action("Send the officers in", "The units at the door go in. It's quick, and it can go wrong.", [] { sendSwat(); }), ui::kRed));
            }});
}

void swatTick(double now)
{
  if (!g.swat || now < g.swatAt)
    return;
  g.swat = false;
  // The angrier they were, the worse it goes for the people in there.
  const bool bad = roll(g.plan.seed, 90, 100) > 35 + g.talk.calm;
  if (bad && g.talk.hostages > 0)
    ++g.hurt;
  int taken = 0;
  for (size_t i = 0; i < g.robbers.size(); ++i)
  {
    Robber& r = g.robbers[i];
    if (!game::exists(r.ped) || game::dead(r.ped) || r.met)
      continue;
    persona::conduct(r.ped).extra.push_back(charge());
    if (!r.out)
      put(r.ped, true), r.out = true;
    callouts::addSuspect(r.ped);
    if (roll(g.plan.seed, 91 + int(i), 100) < 72)
      giveUp(r), ++taken;
    else
      fightBack(r);
  }
  for (const Ped& h : g.hostages)
    if (game::exists(h) && !game::visible(h))
      put(h, true), ++g.freed, game::clearTasks(h, false), game::flee(h, g.robbers[0].ped);
  if (g.hurt)
    core::notify("One of the people inside is hurt. Medics are on the way."), backup::request(backup::Type::Ems);
  core::log("heist: entry: %d give up, %d hurt", taken, g.hurt);
  stage(Stage::Out);
  g.outAt = now, g.left = true;
}
} // namespace

// ---- What dispatch asks (api.cpp) ----
bool can(int script)
{
  load();
  if (!enabled || airone::up() || core::now() - g_lastJob < 720.0 || g.stage != Stage::None)
    return false;
  const Kind k = kindOf(script);
  if (k == Kind::Truck)
    return true;
  const Vector3 here = game::pos(game::me());
  std::vector<int> fits;
  for (int i = 0; i < int(std::size(kPlaces)); ++i)
  {
    const bool right = k == Kind::Bank ? kPlaces[i].kind == PlaceKind::Bank : kPlaces[i].kind == PlaceKind::Store || kPlaces[i].kind == PlaceKind::Gas;
    const float d = game::dist2d(placeAt(i), here);
    if (right && d > 260.f && d < (k == Kind::Bank ? 2600.f : 1500.f))
      fits.push_back(i);
  }
  g_place = fits.empty() ? -1 : fits[size_t(core::randInt(0, int(fits.size()) - 1))];
  return g_place >= 0;
}

bool pick(int script, Vector3* at, float* heading)
{
  if (kindOf(script) == Kind::Truck || g_place < 0)
    return false; // (a street, as for any call)
  *at = placeAt(g_place), *heading = 0.f;
  return true;
}

bool approach(int script)
{
  callouts::Info i;
  if (!callouts::info(&i))
    return false;
  const Kind k = kindOf(script);
  const uint64_t seed = mix(uint64_t(std::time(nullptr)) * 7919ull + uint64_t(core::randInt(1, 1 << 30)));
  // A crew with enough of them left; now and then somebody nobody knows.
  int crew = -1;
  if (k == Kind::Bank && roll(seed, 50, 100) < 75)
  {
    const int from = roll(seed, 51, kCrewCount);
    for (int n = 0; n < kCrewCount && crew < 0; ++n)
      if (g_gangs[(from + n) % kCrewCount].freeOnes() >= 2)
        crew = (from + n) % kCrewCount;
  }
  ++g_gen;
  g = Job{};
  g.script = script;
  g.plan = plan(k, seed, crew, crew >= 0 ? g_gangs[crew].freeOnes() : 3);
  g.at = i.scene;
  g.place = k != Kind::Truck && g_place >= 0 ? kPlaces[g_place].name : "";
  g.money = 6000 + roll(seed, 52, 90) * 500;
  g_lastJob = core::now();
  stage(Stage::Making);
  core::log("heist: %s at %s, crew %d, seed %016llX", charge(), g.place.c_str(), crew, (unsigned long long)seed);
  const int gen = g_gen;
  fleet::inBackground([gen] { build(gen); });
  return true;
}

void onScene(int)
{
  if (g.plan.crew >= 0 && g_gangs[g.plan.crew].jobs > 0)
    radio::later(5.0, [] {
      if (g.stage != Stage::None && g.plan.crew >= 0)
        radio::say(core::fmt("Be advised, this looks like %s. %s", kCrews[g.plan.crew].name, kCrews[g.plan.crew].way), true);
    });
}

void run(int)
{
  if (g.stage == Stage::None || g.stage == Stage::Making)
    return;
  const double now = core::now();
  fadeTick(now, false);
  const Vector3 here = game::pos(game::me());
  const float d = game::dist2d(here, g.door);
  if (d < 220.f && game::exists(game::myVehicle()) && game::sirenOn(game::myVehicle()))
  {
    if (!g.loud && g.stage == Stage::Inside)
      core::log("heist: they hear your siren, %.0f m off", d);
    g.loud = true;
  }
  if (d < 75.f && game::speed(game::me()) < 3.f)
  {
    if (g.waitedFrom == 0)
      g.waitedFrom = now;
  }
  else if (d > 110.f)
    g.waitedFrom = 0;
  switch (g.stage)
  {
  case Stage::Inside:
    if (!g.told && d < 170.f)
    {
      g.told = true;
      if (g.plan.kind != Kind::Truck)
        core::notify(g.loud ? "They'll have heard your siren." : "Silent alarm: they don't know you're coming. Siren off, and watch the door.");
    }
    if (g.plan.kind == Kind::Truck)
    {
      if (d < 65.f || now - g.since > g.plan.inside)
        comeOut(false);
    }
    else if (g.plan.holdsUp)
    {
      if ((d < 55.f && now - g.since > 8.0) || (g.loud && d < 120.f))
      {
        stage(Stage::Standoff);
        g.lineAt = now + 20.0;
        ui::toast("They're staying inside",
                  {core::fmt("%d %s with them. Call the number inside, and take your time.", g.talk.hostages, g.talk.hostages == 1 ? "person is" : "people are"),
                   "Units you call for take the door."}, 11.0);
        if (g.plan.crew >= 0)
          radio::later(6.0, [] {
            if (g.stage == Stage::Standoff && g.talk.turns == 0)
              radio::unit("On the phone", kCrews[g.plan.crew].hello);
          });
      }
    }
    else if (now - g.since > g.plan.inside || (g.loud && d < 130.f && now - g.since > 6.0))
      comeOut(false);
    break;
  case Stage::Standoff:
    if (g.surrendering)
      return surrenderAll(now);
    swatTick(now);
    if (g.stage != Stage::Standoff)
      return;
    if (d < 95.f && !ui::isOpen() && !g.talk.over && !radio::asking())
      prompt::offer("Call the number inside", [] { openPhone(); });
    if (now > g.lineAt && !g.talk.over)
    {
      g.lineAt = now + 22.0;
      if (wait(g.talk) == After::BreaksOut)
        after(After::BreaksOut);
    }
    break;
  case Stage::Out: outTick(now); break;
  default: break;
  }
}

std::string dollars(int n) // 48000: "48,000"
{
  std::string s = std::to_string(n);
  for (int i = int(s.size()) - 3; i > 0; i -= 3)
    s.insert(size_t(i), ",");
  return s;
}

void ended(int, const char* outcome)
{
  if (g.stage == Stage::None)
  {
    ++g_gen;
    return;
  }
  fadeTick(core::now(), true);
  const bool played = g.stage == Stage::Out && std::string(outcome) != "cleared";
  int caught = 0, dead = 0, all = int(g.robbers.size());
  for (Robber& r : g.robbers)
  {
    const bool exists = game::exists(r.ped);
    r.caught = r.caught || (exists && contacts::inCustody(r.ped));
    r.dead = r.dead || (exists && game::dead(r.ped));
    caught += r.caught ? 1 : 0, dead += r.dead && !r.caught ? 1 : 0;
    if (g.plan.crew >= 0 && r.member >= 0 && (r.caught || r.dead))
      g_gangs[g.plan.crew].who[r.member].in = true;
  }
  core::log("heist: over (%s): %d caught, %d dead of %d, %d walked out, %d hurt", outcome, caught, dead, all, g.freed, g.hurt);
  if (played && all > 0)
  {
    const bool won = caught + dead == all;
    const char* where = g.place.empty() ? "the armored truck" : g.place.c_str();
    std::vector<std::string> lines = {won ? "Nobody who robbed it got away." : core::fmt("%d of %d got away.", all - caught - dead, all)};
    if (g.plan.hostages > 0)
      lines.push_back(g.hurt ? "One of the people inside was hurt." : "Everybody who was inside goes home tonight.");
    if (g.recovered)
      lines.push_back(core::fmt("$%s is back.", dollars(g.money).c_str()));
    if (g.plan.crew >= 0)
    {
      ++g_gangs[g.plan.crew].jobs;
      if (!won)
        ++g_gangs[g.plan.crew].away;
      std::string who;
      for (const Robber& r : g.robbers)
        if (r.member >= 0)
          who = g_gangs[g.plan.crew].who[r.member].first + " " + g_gangs[g.plan.crew].who[r.member].last;
      const std::string left = shrink(g.plan.crew, who, where);
      if (!left.empty())
        lines.push_back(left);
    }
    history::add(won ? historyrules::Kind::Bank : historyrules::Kind::BankLost, "", "", where);
    jobs::reward(jobrules::Job::Detective, won ? 14 : 4, "a robbery");
    save();
    ui::toast("After the robbery", lines, 12.0);
  }
  // Whoever isn't yours goes back to the world, or was never seen.
  const auto letGo = [](Ped p) {
    if (!p.valid())
      return;
    game::unclaim(p);
    if (!game::exists(p) || contacts::known(p) || pursuit::involves(p) || game::dead(p))
      return;
    if (!game::visible(p) || !game::inSight(p))
    {
      if (game::removePed(p))
        return;
    }
    game::ignoreWorld(p, false);
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    game::release(p);
  };
  for (const Robber& r : g.robbers)
    letGo(r.ped);
  for (const Ped& h : g.hostages)
    letGo(h);
  for (Vehicle v : {g.car, g.truck})
    if (v.valid())
    {
      game::unclaim(v);
      if (game::exists(v) && (game::inSight(v) || game::driverOf(v).valid() || !game::removeVehicle(v)))
        game::release(v);
    }
  g = Job{};
  ++g_gen;
}

void tick(double now)
{
  static bool s_read = false;
  if (!s_read)
  {
    s_read = true;
    core::Ini ini;
    ini.load(core::iniPath());
    enabled = unfinished::on && ini.getf("robberies", 1.f) != 0.f;
  }
  if (!unfinished::on)
    return;
  if (!duty::on())
  {
    g_leadAt = now + 420.0 + core::randInt(0, 240);
    if (g_lead.crew >= 0)
      dropLead();
    return;
  }
  if (g_listed)
    return leadTick(now);
  g_listed = true;
  load();
  callouts::addScripted("bankrobbery", "Bank robbery|Silent alarm at a bank", "A teller hit the silent alarm. Several people with their faces covered.|Silent alarm. The camera shows people with bags at the counter.",
                        "", 3, 9, kFirst + int(Kind::Bank), "built-in");
  callouts::addScripted("armoredtruck", "Armored truck robbery", "An armored truck is stopped in the road. The crew is standing outside with their hands up.", "", 3, 5, kFirst + int(Kind::Truck), "built-in");
  callouts::addScripted("hostage", "Hold-up, people inside", "Somebody with a gun is in the store and won't come out. There are people in there with them.", "", 3, 6, kFirst + int(Kind::Loner), "built-in");
}

void clear()
{
  if (g.stage != Stage::None)
    ended(g.script, "cleared");
  ++g_gen;
  dropLead();
}

void asked() { g_lastJob = -1e9; }

void crewRows(ui::Items& items)
{
  load();
              for (const Gang& c : g_gangs)
              {
                std::string name = kCrews[c.crew].name;
                name[0] = char(std::toupper(static_cast<unsigned char>(name[0])));
                const std::string count = c.jobs == 0 ? std::string("Not seen yet") : core::fmt("%d robberies, away with %d", c.jobs, c.away);
                items.push_back(ui::section(name));
                items.push_back(ui::info(count, [] { return std::string(); }, kCrews[c.crew].way));
                if (c.jobs > 0)
                  for (const Member& m : c.who)
                  {
                    const bool in = m.in;
                    items.push_back(ui::colored(ui::info(m.first + " " + m.last, [in] { return std::string(in ? "Locked up" : "Still out there"); }), in ? ui::kGrey : ui::kAmber));
                  }
              }
}
} // namespace heist
