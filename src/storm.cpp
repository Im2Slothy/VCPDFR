// A hurricane over Vice City, in three parts. While it's on its way you warn three streets and get people out; overhead, only
// its own scenes and real emergencies come in; and when it's gone you look at what's left of the streets you warned. Now and
// then one comes by itself (the paper says so the shift before); the menu starts one too.
// Weather, wind, sea and lightning are the game's own (VISE's storm_director has them for this build). All of it is given back.
#include "storm.h"
#include "unfinished.h"

#include "affairs.h"
#include "airone.h"

#include "fleet.h"
#include "game.h"
#include "history.h"
#include "hud.h"
#include "jobs.h"
#include "police.h"
#include "radio.h"
#include "spots.inc"
#include "stormrules.h"
#include "training.h"

#include <set>

namespace storm
{
bool enabled = true;

namespace
{
using namespace stormrules;
constexpr uint64_t kSetWeather = 0x5E2192A205C1C357ull, kWind = 0x23FB56602FF3D27Dull, kFlash = 0xAEF05F7FC9624A4Dull, kSea = 0x077EC09603F21411ull, kNextSky = 0x09D5557CAEFDE2C9ull,
                   kClearOverride = 0x9001C33C7F5C670Eull, kClearPersist = 0xECE1B51627A201A3ull, kFrozen = 0x247EEB5028B53208ull, kAddTime = 0x88FE2CC95483DAE3ull;

struct Street
{
  Vector3 at{};
  int blip = 0;
  bool warned = false, looked = false;
};
struct State
{
  Phase phase = Phase::None;
  double in = 0; // s of this part
  int which = 0, shifts = 0;
  Tally tally;
  std::vector<Street> streets;
  std::set<std::string> had;
} g;
bool g_loaded = false, g_skyOn = false, g_due = false;
double g_last = 0, g_next = 0, g_save = 0, g_flashAt = 0, g_listAt = 0, g_wait = 0, g_speakAt = 0, g_startAt = 0;
uint32_t g_was = 0; // the sky it took over from
double g_since = 0; // when it did
int g_sea = -1, g_clockLeft = 0;
float g_clockPart = 0;

std::wstring path() { return core::dataDir() + L"storm.ini"; }
std::string title() { return std::string("Hurricane ") + name(g.which); }

void save()
{
  core::Ini ini;
  ini.load(path());
  ini.seti("phase", int(g.phase)), ini.seti("in", int(g.in)), ini.seti("which", g.which), ini.seti("shifts", g.shifts);
  ini.seti("good", g.tally.good), ini.seti("bad", g.tally.bad), ini.seti("streets", g.tally.streets), ini.seti("looked", g.tally.looked);
  std::string at, had;
  for (const Street& s : g.streets)
    at += core::fmt("%.1f,%.1f,%.1f,%d;", s.at.x, s.at.y, s.at.z, (s.warned ? 1 : 0) + (s.looked ? 2 : 0));
  for (const std::string& s : g.had)
    had += s + " ";
  ini.set("where", at), ini.set("had", had);
  ini.save(path());
}

// ---- The sky ----
void skyOff()
{
  if (!g_skyOn)
    return;
  g_skyOn = false, g_sea = -1;
  for (uint64_t id : {kClearOverride, kClearPersist})
    if (game::has(id))
      vh::invoke<void>(id);
  if (game::has(kFrozen))
    vh::invoke<void>(kFrozen, FALSE);
  if (game::has(kWind))
    vh::invoke<void>(kWind, -1.f);
  if (game::has(kSea))
    vh::invoke<void>(kSea, -1, FALSE);
  core::log("storm: the weather is the game's again");
}

void skyTick(double now)
{
  if (!game::has(kSetWeather))
    return;
  if (!g_skyOn)
  {
    g_skyOn = true, g_since = now;
    g_was = game::has(kNextSky) ? uint32_t(vh::invoke<uint64_t>(kNextSky)) : 0;
    core::log("storm: takes over the sky (it was %08X), strength %.2f", g_was, strength(g.phase, g.in));
  }
  const Sky s = sky(strength(g.phase, g.in));
  const float over = float(std::min(1.0, (now - g_since) / 30.0)); // (from whatever it was)
  if (over < 1.f && g_was != 0)
    vh::invoke<void>(kSetWeather, g_was, core::joaat(kSkies[s.mix > 0.5f ? s.to : s.from]), over, TRUE);
  else
    vh::invoke<void>(kSetWeather, core::joaat(kSkies[s.from]), core::joaat(kSkies[s.to]), s.mix, TRUE);
  if (game::has(kWind))
    vh::invoke<void>(kWind, s.wind * over);
  if (s.sea != g_sea && game::has(kSea))
    g_sea = s.sea, vh::invoke<void>(kSea, s.sea, TRUE);
  if (s.flash > 0.f && now > g_flashAt && game::has(kFlash))
  {
    if (g_flashAt != 0)
      vh::invoke<void>(kFlash);
    g_flashAt = now + double(s.flash * core::randFloat(0.6f, 1.8f));
  }
}

// The hours go by while you watch, instead of jumping.
void clockTick(float dt)
{
  if (g_clockLeft <= 0 || !game::has(kAddTime))
    return;
  g_clockPart += dt * 55.f;
  const int go = std::min(g_clockLeft, int(g_clockPart));
  if (go <= 0)
    return;
  g_clockPart -= float(go), g_clockLeft -= go;
  vh::invoke<void>(kAddTime, 0, go, 0);
}

// ---- The streets ----
void dropBlips()
{
  for (Street& s : g.streets)
    game::blipRemove(s.blip);
}

void pickStreets()
{
  dropBlips();
  g.streets.clear();
  const Vector3 here = game::pos(game::me());
  std::vector<Vector3> all;
  for (const MapSpot& m : kSpots)
    if (m.kind == SpotKind::Porch || m.kind == SpotKind::Lawn || m.kind == SpotKind::Yard || m.kind == SpotKind::Trailer)
      if (const float d = game::dist2d(game::vec(m.x, m.y, m.z), here); d > 180.f && d < 1800.f)
        all.push_back(game::vec(m.x, m.y, m.z));
  for (int tries = 0; tries < 80 && int(g.streets.size()) < kStreets && !all.empty(); ++tries)
  {
    const Vector3 at = all[size_t(core::randInt(0, int(all.size()) - 1))];
    if (std::all_of(g.streets.begin(), g.streets.end(), [&](const Street& s) { return game::dist2d(s.at, at) > 250.f; }))
      g.streets.push_back({at});
  }
}

int streetsLeft()
{
  return int(std::count_if(g.streets.begin(), g.streets.end(), [](const Street& s) { return g.phase == Phase::Watch ? !s.warned : !s.looked; }));
}

void list(double now, double seconds)
{
  g_listAt = now;
  std::vector<std::string> lines;
  const int left = streetsLeft();
  if (g.phase == Phase::Watch)
  {
    if (left > 0)
      lines.push_back(core::fmt("Warn the streets on your map: %d left", left)), lines.push_back("Drive in with your lights on");
    lines.push_back("Take calls: get people out");
  }
  else if (g.phase == Phase::Night)
    lines = {"Stay on the road, take what comes in"};
  else
  {
    if (left > 0)
      lines.push_back(core::fmt("Look at the streets you know: %d left", left));
    lines.push_back("Take calls: help them clean up");
  }
  const int min = std::max(1, int((lasts(g.phase) - g.in) / 60.0 + 0.9));
  hud::todo(title(), g.phase == Phase::After ? std::string("Gone") : core::fmt("%d min", min), lines, seconds);
}

void streetTick(double now)
{
  if (g.phase != Phase::Watch && g.phase != Phase::After)
    return dropBlips();
  const Ped me = game::me();
  const Vector3 here = game::pos(me);
  const Vehicle car = game::vehicleOf(me);
  for (Street& s : g.streets)
  {
    const bool open = g.phase == Phase::Watch ? !s.warned : !s.looked;
    if (!open)
    {
      game::blipRemove(s.blip);
      continue;
    }
    if (!s.blip)
      s.blip = game::blipAdd(s.at, "blip_style_objective_minor", nullptr), game::blipColour(s.blip, {"color_blue"});
    if (game::dist2d(here, s.at) > 60.f || now < g_speakAt || radio::asking() || callouts::pending())
      continue;
    if (g.phase == Phase::Watch)
    {
      if (!game::exists(car) || car != game::myVehicle() || !game::sirenOn(car))
        continue;
      static const char* const kSay[] = {"This is the police. A hurricane is on its way. Leave now. Take your papers, your medicine and your pets.",
                                         "This is the police. This street is being evacuated. The shelter is at the high school. Do not wait for the water.",
                                         "This is the police. If you can hear this, it's time to go. We can't come and get you later."};
      radio::youSay(kSay[g.tally.streets % 3], nullptr, true);
      s.warned = true, ++g.tally.streets;
      jobs::reward(jobrules::Job::Patrol, 3, "A street warned");
      if (streetsLeft() == 0)
        radio::later(9.0, [] { radio::say(core::fmt("%s, that's the last street on the list. Good work.", radio::callsignSpoken().c_str())); });
    }
    else
    {
      static const char* const kIn[] = {"Two roofs are gone. Nobody was under them.", "There's a couch in a tree. Everybody who sat on it is at the shelter, and fine.", "The water was up to the windows here. The street was empty."};
      static const char* const kOut[] = {"Somebody has painted ALL OK on a door. It took them all night to be able to.", "People are carrying their furniture out to dry. One of them waves.", "They stayed here. They've all got a story, and nobody's in a hurry to tell it."};
      ui::toast("After the storm", {(s.warned ? kIn : kOut)[g.tally.looked % 3]}, 8.0);
      s.looked = true, ++g.tally.looked;
      jobs::reward(jobrules::Job::Patrol, 2, "A street looked after");
    }
    g_speakAt = now + 12.0;
    game::blipRemove(s.blip);
    save();
    list(now, 10.0);
  }
}

// ---- One part after the other ----
void enter(Phase p, double now)
{
  g.phase = p, g.in = 0;
  dropBlips();
  const std::string cs = radio::callsignSpoken();
  radio::sfx(radio::Sfx::Alert);
  switch (p)
  {
  case Phase::Watch:
    g.tally = Tally{}, g.had.clear(), g.shifts = 0;
    pickStreets();
    radio::say(core::fmt("All units. %s makes landfall tonight. Evacuate the streets by the water. %s, your list is on your map.", title().c_str(), cs.c_str()), true);
    ui::toast(title(), {"It's on its way. Get people out while there's time."}, 10.0);
    break;
  case Phase::Night:
    g_clockLeft = CLOCK::GET_CLOCK_HOURS() >= 20 || CLOCK::GET_CLOCK_HOURS() < 3 ? 0 : minutesTo(CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(), 21);
    radio::say(core::fmt("All units, %s is overhead. Emergencies only. Watch the roads, and watch each other.", title().c_str()), true);
    ui::toast(title(), {"It's here. Only emergencies come in now."}, 10.0);
    break;
  case Phase::After:
    g_clockLeft = minutesTo(CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(), 7);
    radio::say(core::fmt("All units, %s has passed. Check your streets. People will need a hand.", title().c_str()), true);
    ui::toast("The morning after", {title() + " is gone. See what's left."}, 10.0);
    break;
  default: break;
  }
  g_clockPart = 0;
  core::log("storm: %s, part %d", name(g.which), int(p));
  list(now, 14.0);
  save();
}

void finish()
{
  const int pts = points(g.tally);
  history::add(historyrules::Kind::Storm, title(), summary(g.tally), "");
  if (career::enabled())
    career::award(pts);
  std::vector<std::string> lines = {core::fmt("Calls that went well: %d. Streets warned: %d of %d.", g.tally.good, g.tally.streets, kStreets)};
  if (career::enabled())
    lines.push_back(core::fmt("%d points for your career.", pts));
  lines.push_back("It'll be in the paper.");
  ui::toast(title() + " is over", lines, 12.0);
  core::log("storm: over: good %d, bad %d, streets %d, looked %d, %d points", g.tally.good, g.tally.bad, g.tally.streets, g.tally.looked, pts);
  dropBlips();
  g.phase = Phase::None, g.in = 0, g.shifts = 0, ++g.which;
  skyOff();
  save();
}

void startNow()
{
  if (!duty::on())
    return core::notify("Go on duty first.");
  enter(Phase::Watch, core::now());
}

void callOff()
{
  core::log("storm: called off by you");
  dropBlips();
  g.phase = Phase::None, g.in = 0, g.shifts = 0, g_clockLeft = 0, ++g.which;
  skyOff();
  save();
  core::notify("The storm turned away.");
}
} // namespace

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini set;
  set.load(core::iniPath());
  enabled = unfinished::on && set.geti("hurricanes", 1) != 0;
  core::Ini ini;
  ini.load(path());
  g.phase = Phase(std::max(0, std::min(4, ini.geti("phase", 0))));
  g.in = std::max(0, ini.geti("in", 0)), g.which = std::max(0, ini.geti("which", core::randInt(0, kNames - 1))), g.shifts = std::max(0, ini.geti("shifts", 0));
  g.tally.good = ini.geti("good", 0), g.tally.bad = ini.geti("bad", 0), g.tally.streets = ini.geti("streets", 0), g.tally.looked = ini.geti("looked", 0);
  const std::string at = ini.get("where"), had = ini.get("had");
  for (size_t i = 0; i < at.size();)
  {
    const size_t end = std::min(at.size(), at.find(';', i));
    Street s;
    int bits = 0;
    if (std::sscanf(at.substr(i, end - i).c_str(), "%f,%f,%f,%d", &s.at.x, &s.at.y, &s.at.z, &bits) == 4 && g.streets.size() < size_t(kStreets))
      s.warned = bits & 1, s.looked = (bits & 2) != 0, g.streets.push_back(s);
    i = end + 1;
  }
  std::string word;
  for (char c : had + " ")
    if (c != ' ')
      word += c;
    else if (!word.empty())
      g.had.insert(word), word.clear();
}

void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("hurricanes", enabled ? 1 : 0);
  ini.save(core::iniPath());
}

void shiftStarted()
{
  if (!unfinished::on)
    return;
  load();
  ++g.shifts;
  g_due = true, g_startAt = core::now() + 150.0;
  save();
}

int now() { return duty::on() ? scenes(g.phase) : 0; }
float pace() { return g.phase == Phase::Night ? 0.45f : g.phase == Phase::Watch || g.phase == Phase::After ? 0.6f : 1.f; }
bool had(const std::string& scene) { return g.had.count(scene) > 0; }
void played(const std::string& scene, const std::string& how)
{
  g.had.insert(scene);
  (how == "bad" ? g.tally.bad : g.tally.good) += how == "ok" ? 0 : 1;
  save();
}

std::string line()
{
  return g.phase == Phase::Watch ? title() + ": on its way" : g.phase == Phase::Night ? title() + ": overhead" : g.phase == Phase::After ? title() + ": gone" : std::string();
}

void tick(double now)
{
  if (!unfinished::on)
    return;
  const double dt = std::max(0.0, std::min(0.5, now - g_last));
  g_last = now;
  if (!duty::on())
  {
    if (g_skyOn)
      clear();
    return;
  }
  load();
  clockTick(float(dt));
  const bool part = g.phase == Phase::Watch || g.phase == Phase::Night || g.phase == Phase::After;
  if (part)
    g.in += dt;
  if (now < g_next)
    return;
  g_next = now + 0.25;
  const bool free = !callouts::active() && !callouts::pending() && !pursuit::active() && contacts::stoppedCount() == 0 && !affairs::hearing() && !affairs::relieved() && !airone::up() &&
                    !scene::gunfight() && !game::dead(game::me()) && !training::underWay();
  if (!part)
  {
    // One that was announced comes a little into this shift; or a new one is announced.
    if (!g_due || now < g_startAt || !free)
      return;
    g_due = false;
    if (g.phase == Phase::Coming)
      return enabled ? enter(Phase::Watch, now) : void(g.phase = Phase::None);
    if (enabled && forms(g.shifts, core::randInt(0, 99)))
    {
      g.phase = Phase::Coming;
      history::add(historyrules::Kind::StormComing, title(), "", "");
      ui::toast("Weather warning", {title() + " is out at sea. It could be here on your next shift."}, 10.0);
      core::log("storm: %s is announced", name(g.which));
      save();
    }
    return;
  }
  skyTick(now);
  streetTick(now);
  if (now - g_save > 20.0)
    g_save = now, save();
  if (now - g_listAt > 150.0 && free && !ui::isOpen())
    list(now, 10.0);
  if (g.in < lasts(g.phase))
    return void(g_wait = 0);
  if (g_wait == 0)
    g_wait = now;
  if (!free && now - g_wait < 420.0) // (what you're in the middle of comes first)
    return;
  g_wait = 0;
  if (g.phase == Phase::After)
    return finish();
  enter(next(g.phase), now);
}

void clear()
{
  dropBlips();
  skyOff();
  g_clockLeft = 0, g_due = false;
}

void rows(ui::Items& items)
{
  load();
  if (const std::string now_ = line(); !now_.empty())
  {
    const int min = std::max(1, int((lasts(g.phase) - g.in) / 60.0 + 0.9)), left = streetsLeft();
    items.push_back(ui::colored(ui::info(now_, [min] { return core::fmt("%d min", min); },
                                         g.phase == Phase::Night ? std::string("Only emergencies come in.") : core::fmt("%d of the streets on your map are left.", left)), ui::kAmber));
    items.push_back(ui::action("Call the storm off", "It turns away, and the sky clears.", [] { callOff(); }));
    return;
  }
  if (g.phase == Phase::Coming)
    items.push_back(ui::colored(ui::info(title(), [] { return std::string("Next shift"); }, "It's out at sea."), ui::kAmber));
  items.push_back(ui::action("Start a hurricane", "On its way, overhead, and the morning after: about half an hour. They also come by themselves now and then.", [] {
    ui::close();
    startNow();
  }));
}
} // namespace storm
