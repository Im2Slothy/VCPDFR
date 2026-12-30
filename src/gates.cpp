// Station gates that open by themselves. On duty, in a police car close to a station, the gate or garage door you drive up
// to opens, and shuts again once you're through and away. On foot you still open it as the game has it, but a gate your
// car opened before opens for you too.
//
// The game keeps every door of the world, gates and garage doors too, in one list, and opens them by a number. The nearest
// one is found with VISE's own _DOOR_FIND_NEAREST, which only reads that list (Vodka and Tequila have it; without it nothing
// happens here). The rest are the game's calls, as VISE's notes on doors found them to work in this build
// (docs/re-deep/world-doors-1.0.2.1.md): a locked door ignores being opened, so it is unlocked first, the way the game's
// own scripts do it. A door that is locked for good stays shut. It isn't locked again afterwards: that call hasn't been
// tried in the game by anyone yet.
// vcpdfr.ini: station_gates = 0 turns it off.
#include "gates.h"

#include "gaterules.h"
#include "police.h"

#include <vector>

namespace gates
{
bool enabled = true;

namespace
{
constexpr uint64_t kNearest = 0x564953454452464Eull;    // VISE::_DOOR_FIND_NEAREST (x, y, z, within) -> door
constexpr uint64_t kLocked = 0x3ADEA79DDF95AD81ull;     // _IS_LOCKED_DOOR (door)
constexpr uint64_t kRequest = 0x395269F19E3F424Eull;    // _REQUEST_SET_DOOR_FLAGS (door, true, mask, value, 0): 1, 0 unlocks
constexpr uint64_t kSetOpen = 0xD86113579EC79365ull;    // _SET_DOOR_OPEN_RATIO (door, 0 to 1, false, 2)
constexpr uint64_t kOpenRatio = 0x568293CB26F4DBBCull;  // _GET_DOOR_OPEN_RATIO (door)

struct Gate
{
  uint64_t door = 0;
  Vector3 at{};      // where you were heading when it opened
  double since = 0;  // it was told to open
  bool open = false, told = false;
};
std::vector<Gate> g_gates; // of this shift
bool g_loaded = false;
double g_next = 0;

bool possible()
{
  static int s_can = -1;
  if (s_can < 0)
  {
    s_can = game::has(kNearest) && game::has(kLocked) && game::has(kRequest) && game::has(kSetOpen) && game::has(kOpenRatio);
    core::log(s_can ? "gates: station gates open by themselves" : "gates: this launcher can't find doors: station gates stay as they are");
  }
  return s_can != 0;
}

float ratio(uint64_t door)
{
  return std::fabs(vh::invoke<float>(kOpenRatio, door));
}

void set(uint64_t door, float open)
{
  vh::invoke<void>(kSetOpen, door, open, int32_t(0), int32_t(2));
}

bool atStation(Vector3 at, std::string* which)
{
  for (int i = 0; i < duty::stationCount(); ++i)
  {
    Vector3 there{};
    *which = duty::stationAt(i, &there);
    if (game::dist2d(at, there) < gaterules::kStation)
      return true;
  }
  return false;
}

void openIt(uint64_t door, Vector3 at, const std::string& station, double now)
{
  Gate* g = nullptr;
  for (Gate& e : g_gates)
    if (e.door == door)
      g = &e;
  if (!g)
  {
    if (g_gates.size() >= 24)
      return;
    g_gates.push_back({});
    g = &g_gates.back();
    g->door = door;
  }
  g->at = at;
  if (g->open)
    return;
  const float was = ratio(door);
  if (was > 0.5f)
    return; // somebody opened it: it's not ours to shut
  const bool locked = vh::invoke<int32_t>(kLocked, door) != 0;
  if (locked)
    vh::invoke<void>(kRequest, door, int32_t(1), int32_t(1), int32_t(0), int32_t(0));
  set(door, 1.f);
  g->open = true, g->told = false, g->since = now;
  core::log("gates: %016llX at %s, %.1f, %.1f, %.1f opens%s (it was %.2f open)", (unsigned long long)door, station.c_str(), at.x, at.y, at.z,
            locked ? ", unlocked first" : "", was);
}
} // namespace

void tick(double now)
{
  if (!g_loaded)
    reload();
  if (now < g_next)
    return;
  g_next = now + 0.25;
  if (!enabled && g_gates.empty())
    return;
  if (!duty::on())
    return g_gates.empty() ? void() : clear();
  if (!possible())
    return;
  const Ped me = game::me();
  const Vector3 here = game::pos(me);
  // What it opened: did it, and are you away from it?
  for (Gate& g : g_gates)
  {
    if (!g.open)
      continue;
    if (!g.told && now - g.since > 4.0)
    {
      g.told = true;
      core::log("gates: %016llX is %.2f open after 4 s", (unsigned long long)g.door, ratio(g.door));
    }
    if (gaterules::shut(game::dist2d(here, g.at), now - g.since))
    {
      set(g.door, 0.f);
      g.open = false;
      core::log("gates: %016llX shuts behind you", (unsigned long long)g.door);
    }
  }
  if (!enabled || game::dead(me))
    return;
  const Vehicle car = game::myVehicle();
  if (game::exists(car))
  {
    std::string station;
    const float speed = game::speed(car);
    if (!lightbar::policeCar(car) || speed > gaterules::kFastest || !atStation(here, &station))
      return;
    const float ahead = gaterules::ahead(speed);
    const Vector3 at = game::offset(car, 0.f, ahead, 0.f);
    const uint64_t door = vh::invoke<uint64_t>(kNearest, at.x, at.y, at.z, gaterules::kReach);
    if (door)
      openIt(door, at, station, now);
    return;
  }
  for (size_t i = 0; i < g_gates.size(); ++i)
    if (game::dist2d(here, g_gates[i].at) < gaterules::kOnFoot)
      openIt(g_gates[i].door, g_gates[i].at, "the station", now);
}

void clear()
{
  for (const Gate& g : g_gates)
    if (g.open && possible())
      set(g.door, 0.f);
  g_gates.clear();
}

void reload()
{
  core::Ini ini;
  ini.load(core::iniPath());
  enabled = ini.geti("station_gates", 1) != 0;
  g_loaded = true;
}

void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("station_gates", enabled ? 1 : 0);
  ini.save(core::iniPath());
  g_loaded = true;
}
} // namespace gates
