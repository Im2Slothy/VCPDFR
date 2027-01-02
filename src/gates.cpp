// Station gates that open by themselves. On duty, in a police car close to a station, the gate or garage door you drive up
// to opens, and shuts again once you're through and away. On foot you still open it as the game has it, but a gate your
// car opened before opens for you too.
//
// The game keeps every door of the world, gates and garage doors too, in one list, and opens them by a number. That list
// is read here (doorlist.h). The gate is the door that rays from the car's front hit; when they go between the bars, the
// door nearest to the way ahead. The rest are the game's calls, as VISE's notes on doors found them to work in this build
// (docs/re-deep/world-doors-1.0.2.1.md): a locked door ignores being opened, so it is unlocked first, the way the game's
// own scripts do it. A door that is locked for good stays shut. It isn't locked again afterwards: that call hasn't been
// tried in the game by anyone yet.
// vcpdfr.ini: station_gates = 0 turns it off.
#include "gaterules.h" // (first: its "far" is a word Windows takes)
#include "gates.h"

#include "doorlist.h"
#include "parking.h"
#include "police.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace gates
{
bool enabled = true;

namespace
{
constexpr uint64_t kLocked = 0x3ADEA79DDF95AD81ull;     // _IS_LOCKED_DOOR (door)
constexpr uint64_t kRequest = 0x395269F19E3F424Eull;    // _REQUEST_SET_DOOR_FLAGS (door, true, mask, value, 0): 1, 0 unlocks
constexpr uint64_t kSetOpen = 0xD86113579EC79365ull;    // _SET_DOOR_OPEN_RATIO (door, 0 to 1, false, 2)
constexpr uint64_t kOpenRatio = 0x568293CB26F4DBBCull;  // _GET_DOOR_OPEN_RATIO (door)

struct Gate
{
  uint64_t door = 0;
  Vector3 at{};      // where it was when it opened
  double since = 0;  // it was told to open
  int again = 0;     // ... and again: a lock may take a moment to come off
  bool open = false, told = false;
};
std::vector<Gate> g_gates; // of this shift
bool g_loaded = false;
double g_next = 0;

// Where the game is in memory; 0: it can't be told, or it's another build than the one the door list is known for.
uint64_t image()
{
  static uint64_t s_at = 1;
  if (s_at != 1)
    return s_at;
  s_at = 0;
  using Get = void* (*)(size_t*);
  const Get get = reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "getGameImage")));
  size_t size = 0;
  const uint64_t at = get ? reinterpret_cast<uint64_t>(get(&size)) : 0;
  int32_t pe = 0;
  uint32_t stamp = 0;
  if (!at || !core::readable(at, 0x1000))
    return s_at;
  std::memcpy(&pe, reinterpret_cast<const void*>(at + 0x3C), 4);
  if (pe > 0 && pe < 0xF00)
    std::memcpy(&stamp, reinterpret_cast<const void*>(at + uint64_t(pe) + 8), 4);
  constexpr uint32_t kBuild = 1794606036; // 1.0.2.1
  if (stamp == kBuild && size > doorlist::kObjects + 8)
    s_at = at;
  else
    core::log("gates: game build %u, %llX bytes: its doors aren't known", stamp, (unsigned long long)size);
  return s_at;
}

bool possible()
{
  static int s_can = -1;
  if (s_can < 0)
  {
    s_can = image() && game::has(kLocked) && game::has(kRequest) && game::has(kSetOpen) && game::has(kOpenRatio);
    core::log(s_can ? "gates: station gates open by themselves" : "gates: the doors can't be reached here: station gates stay as they are");
  }
  return s_can != 0;
}

std::vector<doorlist::Door> doorsNear(Vector3 at, float within)
{
  const HANDLE self = GetCurrentProcess();
  return doorlist::near_(image(), at.x, at.y, at.z, within, [self](uint64_t from, void* to, size_t n) {
    SIZE_T got = 0; // (read through the system: a bad address fails, it doesn't fault)
    return ReadProcessMemory(self, reinterpret_cast<const void*>(from), to, n, &got) && got == n;
  });
}

// The gate in front of the car, REACH meters ahead at the most. 0: none. At the PRISON one the game keeps locked for good is
// asked to open too: a deputy with a prisoner has no other way in.
uint64_t gateAhead(const Vehicle& car, float reach, bool prison, Vector3* at)
{
  const std::vector<doorlist::Door> doors = doorsNear(game::pos(car), reach + 12.f);
  if (doors.empty())
    return 0;
  const doorlist::Door* best = nullptr;
  const char* how = "in front";
  for (float up : {0.35f, -0.25f, 0.9f})
    for (float side : {0.f, 0.7f, -0.7f})
    {
      Entity hit{};
      if (best || !parking::objectOn(game::offset(car, side, 1.f, up), game::offset(car, side * 1.6f, reach, up), &hit))
        continue;
      const Vector3 p = game::pos(hit);
      for (const doorlist::Door& d : doors)
        if (std::fabs(d.x - p.x) + std::fabs(d.y - p.y) + std::fabs(d.z - p.z) < 0.6f)
          best = &d;
    }
  if (!best)
  {
    how = "by the way";
    const Vector3 a = game::pos(car), b = game::offset(car, 0.f, 1.f, 0.f);
    const float fx = b.x - a.x, fy = b.y - a.y;
    float off = prison ? gaterules::kWide : gaterules::kReach;
    for (const doorlist::Door& d : doors)
    {
      const float o = gaterules::offTheWay((d.x - a.x) * fx + (d.y - a.y) * fy, (d.x - a.x) * fy - (d.y - a.y) * fx, reach);
      if (o < off && std::fabs(d.z - a.z) < 5.f)
        off = o, best = &d;
    }
  }
  // What there is to choose from, once for each place: the log tells why a gate stays shut.
  static std::vector<uint64_t> s_told;
  for (const doorlist::Door& d : doors)
    if (s_told.size() < 60 && std::find(s_told.begin(), s_told.end(), d.id) == s_told.end())
    {
      s_told.push_back(d.id);
      core::log("gates: door %016llX at %.1f, %.1f, %.1f, %.0f m from the car, flags %08X, %.2f open", (unsigned long long)d.id, d.x, d.y, d.z,
                game::dist2d(game::pos(car), game::vec(d.x, d.y, d.z)), d.flags, std::fabs(vh::invoke<float>(kOpenRatio, d.id)));
    }
  if (!best || (best->flags == doorlist::kForGood && !prison))
  {
    static uint64_t s_never = 0;
    if (best && s_never != best->id)
      core::log("gates: %016llX is locked for good", (unsigned long long)best->id);
    s_never = best ? best->id : s_never;
    return 0;
  }
  static uint64_t s_last = 0;
  if (s_last != best->id)
    core::log("gates: %016llX is %s", (unsigned long long)best->id, how);
  s_last = best->id;
  *at = game::vec(best->x, best->y, best->z);
  return best->id;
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
    if (game::dist2d(at, there) < gaterules::around(*which))
      return true;
  }
  return false;
}

// A yard with guards in it, a station of ours or not: looked at every second and a half.
bool guarded(Vector3 at, double now)
{
  static double s_next = 0;
  static bool s_is = false;
  static Vector3 s_told{};
  if (now < s_next)
    return s_is;
  s_next = now + 1.5;
  int n = 0;
  for (const Ped& p : game::nearbyPeds(gaterules::kGuarded, 40))
    n += game::isCop(p) && !game::isPlayer(p) && !game::claimed(p) && !game::dead(p) && !game::inVehicle(p);
  s_is = n >= gaterules::kGuards;
  if (s_is && game::dist2d(at, s_told) > 150.f)
  {
    s_told = at;
    core::log("gates: %d officers on foot at %.1f, %.1f, %.1f: its gates open too", n, at.x, at.y, at.z);
  }
  return s_is;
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
  g->open = true, g->told = false, g->since = now, g->again = 0;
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
    if (!g.told && now - g.since > 0.6 * (g.again + 1) && g.again < 4 && ratio(g.door) < 0.02f)
    {
      if (vh::invoke<int32_t>(kLocked, g.door) != 0)
        vh::invoke<void>(kRequest, g.door, int32_t(1), int32_t(1), int32_t(0), int32_t(0));
      set(g.door, 1.f);
      ++g.again;
    }
    if (!g.told && now - g.since > 4.0)
    {
      g.told = true;
      core::log("gates: %016llX is %.2f open after 4 s (told %d times)%s", (unsigned long long)g.door, ratio(g.door), g.again + 1,
                vh::invoke<int32_t>(kLocked, g.door) ? ", still locked" : "");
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
    if (!lightbar::policeCar(car) || speed > gaterules::kFastest)
      return;
    const bool ours = atStation(here, &station);
    if (!ours && !guarded(here, now))
      return;
    if (!ours)
      station = "a guarded yard";
    Vector3 at{};
    if (const uint64_t door = gateAhead(car, gaterules::ahead(speed), !ours || gaterules::prison(station), &at))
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

std::vector<doorlist::Door> doorsAround(Vector3 at, float within)
{
  return image() ? doorsNear(at, within) : std::vector<doorlist::Door>();
}
} // namespace gates
