// The station spots: where your officer stands and where your car is parked on the start of shift screen, one of each for
// every station. VCPDFR comes with some (stationspots.inc). The page in Settings takes you to a station and saves where you
// stand, or where your car does, into mods\vcpdfr\station_spots.txt; what's in there goes first.
#include "stationspots.h"

#include "fleet.h"
#include "parking.h"
#include "police.h"
#include "shiftscreen.h"

#include <fstream>

namespace stationspots
{
namespace
{
using spotrules::Spot;
using spotrules::Spots;

const char* const kBuiltIn[] = {
#include "stationspots.inc"
    ""};

std::vector<Spots> g_own, g_all; // yours; the built-in ones with yours over them
bool g_loaded = false;
int g_station = -1; // the one on the page

std::wstring path()
{
  return core::dataDir() + L"\\station_spots.txt";
}

// Leonard County's station went by another name until 2026-12-30.
std::string renamed(std::string line)
{
  static const std::string s_old = "|Leonard County Sheriff (Waning Sands)|";
  const size_t at = line.find(s_old);
  if (at != std::string::npos)
    line.replace(at, s_old.size(), "|Leonard County Sheriff's Office|");
  return line;
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  g_own.clear(), g_all.clear();
  for (const char* l : kBuiltIn)
    spotrules::read(l, &g_all);
  std::ifstream in(path().c_str());
  for (std::string line; std::getline(in, line);)
  {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    line = renamed(line);
    if (spotrules::read(line, &g_own))
      spotrules::read(line, &g_all);
  }
  // The Highway Patrol and Lummox County share a building: one's spots do for both until the other has its own.
  const std::string hq[] = {"Leonida Highway Patrol", "Lummox County Sheriff (Highway Patrol HQ)"};
  for (int i = 0; i < 2; ++i)
  {
    auto named = [](const std::string& n) { return std::find_if(g_all.begin(), g_all.end(), [&](const Spots& s) { return s.station == n; }); };
    const auto other = named(hq[1 - i]);
    if (other == g_all.end())
      continue;
    const Spots theirs = *other;
    auto mine = named(hq[i]);
    if (mine == g_all.end())
      g_all.push_back({hq[i], {}, {}}), mine = g_all.end() - 1;
    if (!mine->car.set)
      mine->car = theirs.car;
    if (!mine->officer.set)
      mine->officer = theirs.officer;
  }
  core::log("station spots: %d station(s), %d of them yours", int(g_all.size()), int(g_own.size()));
}

bool save()
{
  std::ofstream out(path().c_str(), std::ios::trunc);
  out << "# Where your officer and your car stand on the start of shift screen. Made with Settings > Station spots.\n";
  for (const Spots& s : g_own)
    out << spotrules::write(s);
  out.close();
  g_loaded = false;
  if (out.fail())
    core::log("station spots: station_spots.txt couldn't be written");
  return !out.fail();
}

Spots& own(const std::string& station)
{
  for (Spots& s : g_own)
    if (s.station == station)
      return s;
  g_own.push_back({});
  g_own.back().station = station;
  return g_own.back();
}

// How many stations have both.
int done()
{
  int n = 0;
  for (int i = 0; i < duty::stationCount(); ++i)
  {
    const Spots& s = of(duty::stationAt(i, nullptr));
    n += s.car.set && s.officer.set ? 1 : 0;
  }
  return n;
}

// You're at the station on the page?
bool here(const std::string& station, Vector3 at)
{
  Vector3 there{};
  duty::stationAt(g_station, &there);
  if (game::dist2d(at, there) <= spotrules::kFarthest)
    return true;
  core::notify("You're %s from %s. Go there first.", core::distance(game::dist2d(at, there)).c_str(), station.c_str());
  return false;
}

void saveCar()
{
  const std::string station = duty::stationAt(g_station, nullptr);
  const Ped me = game::me();
  const bool driving = game::inVehicle(me); // on foot: it goes where you stand, pointing where you do
  const Entity what = driving ? Entity(game::vehicleOf(me)) : Entity(me);
  Vector3 at = game::pos(what);
  if (!here(station, at))
    return;
  if (game::speed(what) > 0.5f)
    return core::notify("Stand still first.");
  if (!driving)
    at.z -= 1.f;
  at = fleet::onGround(at);
  const Vector3 cam = game::camPos();
  Spot s;
  s.set = true, s.x = at.x, s.y = at.y, s.z = at.z, s.heading = game::heading(what);
  s.look = spotrules::offNose(at.x, at.y, s.heading, cam.x, cam.y);
  own(station).car = s;
  if (!save())
    return core::notify("It couldn't be saved (see vcpdfr.log).");
  core::log("station spots: %s: the car at %.2f, %.2f, %.2f, heading %.1f, seen from %.0f off its nose%s", station.c_str(), s.x, s.y, s.z,
            s.heading, s.look, driving ? "" : " (saved on foot)");
  // On foot: one of their cars, right there, with you in it. Not quite right? Drive it into place and save it again.
  if (!driving)
  {
    parking::clear({at.x, at.y, at.z, s.heading, 2.9f, 1.15f}, {me});
    const Vehicle car = fleet::previewAt(duty::stationCode(g_station), game::vec(at.x, at.y, at.z + 0.5f), s.heading);
    if (game::exists(car))
      game::seatIn(me, car, -1);
    return core::notify("Saved: the car parks here. Not quite right? Drive it into place and save it again.");
  }
  core::notify("Saved: the car parks here. You'll see it from where you're looking now.");
}

void saveOfficer()
{
  const std::string station = duty::stationAt(g_station, nullptr);
  const Ped me = game::me();
  if (game::inVehicle(me))
    return core::notify("Get out of your vehicle first.");
  Vector3 at = game::pos(me);
  if (!here(station, at))
    return;
  at = fleet::onGround(game::vec(at.x, at.y, at.z - 1.f));
  Spot s;
  s.set = true, s.x = at.x, s.y = at.y, s.z = at.z, s.heading = game::heading(me);
  own(station).officer = s;
  if (!save())
    return core::notify("It couldn't be saved (see vcpdfr.log).");
  core::log("station spots: %s: the officer at %.2f, %.2f, %.2f, heading %.1f", station.c_str(), s.x, s.y, s.z, s.heading);
  core::notify("Saved: your officer stands here, looking the way you do now.");
}

// To that station, in your car when you're in one.
void go()
{
  const std::string station = duty::stationAt(g_station, nullptr);
  const Ped me = game::me();
  const Vehicle car = game::inVehicle(me) && game::driverOf(game::vehicleOf(me)) == me ? game::vehicleOf(me) : Vehicle{};
  if (game::inVehicle(me))
    game::clearTasks(me, true);
  if (!duty::goToStationAt(g_station))
    return core::notify("Couldn't reach %s.", station.c_str());
  if (game::exists(car) && parking::bring(car, core::now()))
    game::seatIn(me, car, -1);
}

std::string mark(bool set)
{
  return set ? "Saved" : "Not yet";
}
} // namespace

const Spots& of(const std::string& station)
{
  static const Spots s_none;
  load();
  for (const Spots& s : g_all)
    if (s.station == station)
      return s;
  return s_none;
}

void reload()
{
  g_loaded = false;
}

void openPage()
{
  g_station = duty::nearestStation();
  ui::push({"Station spots", [](ui::Items& items) {
              const int n = duty::stationCount();
              if (n <= 0)
                return;
              g_station = std::max(0, std::min(n - 1, g_station));
              const std::string station = duty::stationAt(g_station, nullptr);
              const Spots s = of(station);
              ui::Item it = ui::action("Station", core::fmt("%d of %d stations have both spots.", done(), n), [] { go(); });
              it.value = [station] { return "< " + station + " >"; };
              it.adjust = [n](int by) { g_station = (g_station + by + n) % n; };
              items.push_back(std::move(it));
              items.push_back(ui::action("Take me there", "In a car, it comes along.", [] { go(); }));
              it = ui::action("The car parks here", "Stand where it should be: their car appears there, with you in it. Drive it into place and "
                              "pick this again to correct it.", [] { saveCar(); });
              it.value = [on = s.car.set] { return mark(on); };
              items.push_back(std::move(it));
              it = ui::action("The officer stands here", "Stand where your officer should, a few steps in front of a light. They look the way you do.",
                              [] { saveOfficer(); });
              it.value = [on = s.officer.set] { return mark(on); };
              items.push_back(std::move(it));
              if (!duty::on() && shiftscreen::usable())
                items.push_back(ui::action("Show me", "Opens the start of shift screen at this station.", [station] {
                  shiftscreen::open(station);
                }));
              if (std::any_of(g_own.begin(), g_own.end(), [&](const Spots& o) { return o.station == station; }))
                items.push_back(ui::action("Forget what I saved here", "Back to the spots that come with VCPDFR, or a place it finds by itself.", [station] {
                  g_own.erase(std::remove_if(g_own.begin(), g_own.end(), [&](const Spots& o) { return o.station == station; }), g_own.end());
                  save();
                }));
            }});
}
} // namespace stationspots
