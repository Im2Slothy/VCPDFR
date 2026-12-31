// Air One's searchlight (airlight.h, lamprules.h).
//
// It's the game's own: the police helicopter has a slot for a lamp under its nose (its police kits have one in it, a
// helicopter made without a kit has none), and with the lamp on it there is a "Searchlight" among the weapons of its front
// seats. The game's missions light somebody up in these steps, for a pilot who is chasing them (TASK_HELI_CHASE):
//   1. SET_CURRENT_PED_VEHICLE_WEAPON(pilot, Searchlight)
//   2. 0x656F4E4D7BF52DB0(helicopter, on, for its crew, false)
//   3. SET_MOUNTED_WEAPON_TARGET(pilot, person, vehicle, place), one of the three, again and again: only a pilot with the
//      chase in hand takes it, and every new chase task forgets it
// and 0xA7EA74E43F9AD851(helicopter, seat, Searchlight, place, on, at once, false) turns the lamp to a place by itself.
// VCPDFR does the same, looks where the lamp really points (the turn of its bone), and turns it by that last call when the
// pilot doesn't.
//
// vcpdfr.ini: air_one_light = 1 (0: no light).
#include "airlight.h"

#include "core.h"
#include "fleet.h"
#include "fourrules.h"
#include "lamprules.h"
#include "police.h"

namespace airlight
{
namespace
{
constexpr uint64_t kHasLamp = 0xE92BFD6718D9FDC2ull;  // (vehicle): a searchlight is among its weapons
constexpr uint64_t kSwitch = 0x656F4E4D7BF52DB0ull;   // (vehicle, on, its crew may use it, false)
constexpr uint64_t kEquip = 0x3D3C62558A3AA67Cull;    // SET_CURRENT_PED_VEHICLE_WEAPON(ped, weapon)
constexpr uint64_t kEquipped = 0x32C7CD23EFE8A7D4ull; // GET_CURRENT_PED_VEHICLE_WEAPON(ped, out weapon)
constexpr uint64_t kTarget = 0xD392D44633276DE6ull;   // SET_MOUNTED_WEAPON_TARGET(ped, ped, vehicle, place)
constexpr uint64_t kTurn = 0xA7EA74E43F9AD851ull;     // (vehicle, seat, weapon, place, on, at once, false)
constexpr uint64_t kBoneIndex = 0x3893EDB145357016ull; // GET_ENTITY_BONE_INDEX_BY_NAME
constexpr uint64_t kBonePos = 0xCB97E35A7D305AF1ull;  // GET_WORLD_POSITION_OF_ENTITY_BONE
constexpr uint64_t kBoneTurn = 0x8D09B8C0C54C5889ull; // the bone's turn in degrees (entity, bone, false, order 2)
constexpr uint32_t kWeapon = 0x9F8BDBF9u;             // "Searchlight"
constexpr uint32_t kSlot = 0xA3F3538Au;               // the part slot "Searchlight"
const uint32_t kLamp = core::joaat("cmn_searchlight_heli_01"); // the lamp of the game's police helicopters
constexpr int kPilotSeat = -1;
constexpr int kTries = 24; // twice a second for the first ten, then every four seconds: about a minute
const char* const kAxisNames[] = {"ahead", "back", "up", "down", "right", "left"};

struct State
{
  Vehicle heli;
  double madeAt = 0, nextTry = 0, nextEquip = 0;
  int tries = 0, equips = 0;
  bool mounted = false, saidNone = false, inHand = false;
  // Lit, and on whom.
  bool lit = false;
  Ped on;               // the last one it was on
  double leftAt = 0;    // they stopped being somebody it should be on (0: they haven't)
  double endedAt = 0;   // they stopped running
  double switchAt = 0;
  lamprules::Point point = lamprules::Point::Nothing;
  lamprules::Follow follow;
  double lookAt = 0, saidAt = 0;
  bool turned = false;  // VCPDFR turns it, not the pilot
  int says = 0;
};
State g;
int g_enabled = -1;

// Somebody shows the crew a sign.
struct Hail
{
  Ped who;
  double until = 0, seenAt = 0;
  bool on = false, said = false;
};
Hail g_hail;

bool yes(uint64_t r)
{
  return (r & 0xFF) != 0;
}

bool enabled()
{
  if (g_enabled < 0)
  {
    core::Ini ini;
    ini.load(core::iniPath());
    g_enabled = ini.geti("air_one_light", 1) != 0;
    for (uint64_t id : {kHasLamp, kSwitch, kEquip, kTarget, kTurn})
      if (g_enabled && !game::has(id))
      {
        g_enabled = 0;
        core::log("air light: this version of the game has no %016llX: no searchlight", (unsigned long long)id);
      }
  }
  return g_enabled == 1;
}

bool hasLamp(const Vehicle& heli)
{
  return yes(vh::invoke<uint64_t>(kHasLamp, heli));
}

void turn(const Vehicle& heli, bool on)
{
  vh::invoke<void>(kSwitch, heli, BOOL(on ? TRUE : FALSE), BOOL(on ? TRUE : FALSE), BOOL(FALSE));
}

void pointAt(const Vehicle& heli, Vector3 at, bool atOnce)
{
  vh::invoke<void>(kTurn, heli, kPilotSeat, kWeapon, at, BOOL(TRUE), BOOL(atOnce ? TRUE : FALSE), BOOL(FALSE));
}

void known(const Vehicle& heli, double now)
{
  if (g.heli == heli)
    return;
  g = State{};
  g.heli = heli;
  g.madeAt = now;
}

// The lamp on it, its weapon known to the game, and in the pilot's hands. A part goes on a few frames after it's asked for,
// so this looks again twice a second. FALSE: there's no lamp (yet).
bool ready(const Ped& pilot, double now)
{
  if (!g.mounted)
  {
    if (now < g.nextTry || g.tries > kTries)
      return false;
    g.nextTry = now + (g.tries < 10 ? 0.5 : 4.0);
    g.mounted = hasLamp(g.heli);
    if (g.mounted)
      core::log("air light: the searchlight is on the helicopter, %.1f s after it was made (%d tries)", now - g.madeAt, g.tries);
    else if (++g.tries > kTries)
      core::log("air light: no searchlight on this helicopter after %d tries (its slot holds %08X): no light", kTries,
                fleet::partOn(g.heli, kSlot));
    else if (fleet::partOn(g.heli, kSlot) == kLamp)
      turn(g.heli, false); // (its list of weapons is only made when something asks for one)
    else
      fleet::fitPart(g.heli, kLamp, g.tries % 3 != 0); // (now and then the mod shop's way, which waits for the model)
    if (!g.mounted)
      return false;
  }
  if (now >= g.nextEquip)
  {
    alignas(16) uint32_t have[4] = {};
    const bool inHand = game::has(kEquipped) &&
                        yes(vh::invoke<uint64_t>(kEquipped, pilot, reinterpret_cast<Any>(have))) && have[0] == kWeapon;
    if (!inHand)
    {
      const bool took = yes(vh::invoke<uint64_t>(kEquip, pilot, kWeapon));
      if (++g.equips <= 3 || took != g.inHand)
        core::log("air light: the pilot %s the searchlight (held %08X before)", took ? "takes" : "doesn't take", have[0]);
      g.inHand = took;
    }
    else
      g.inHand = true;
    g.nextEquip = now + 1.0;
  }
  return true;
}

// Where the lamp really points against where they are, four times a second.
void check(Vector3 at, double now)
{
  if (now < g.lookAt || !game::has(kBoneIndex) || !game::has(kBonePos) || !game::has(kBoneTurn))
    return;
  g.lookAt = now + 0.25;
  const int bone = vh::invoke<int>(kBoneIndex, g.heli, core::joaat("searchlight_light"));
  if (bone < 0)
  {
    if (!g.saidNone)
      core::log("air light: the lamp's bone can't be found: VCPDFR turns it as well as the pilot");
    g.saidNone = g.turned = true;
    return;
  }
  const Vector3 from = vh::invoke<Vector3>(kBonePos, g.heli, bone);
  const Vector3 rot = vh::invoke<Vector3>(kBoneTurn, g.heli, bone, BOOL(FALSE), 2);
  g.follow.look(rot.x, rot.y, rot.z, {at.x - from.x, at.y - from.y, at.z - from.z});
  if (!g.follow.sure())
    return;
  if (!g.follow.follows() && !g.turned)
  {
    g.turned = true;
    core::log("air light: the lamp doesn't follow them (%.0f degrees off, turn %.0f %.0f %.0f): VCPDFR turns it",
              g.follow.off[g.follow.best()], rot.x, rot.y, rot.z);
    g.follow = lamprules::Follow{};
    g.saidAt = now;
  }
  else if (g.says < 40 && (g.saidAt <= 0 || now - g.saidAt > 15.0))
  {
    ++g.says;
    g.saidAt = now;
    core::log("air light: %.0f degrees off them (its %s, %s), lamp %.0f m from them, bone %d", g.follow.off[g.follow.best()],
              kAxisNames[g.follow.best()], g.turned ? "turned by VCPDFR" : "by the pilot", game::dist(from, at), bone);
  }
}

void out(const char* why)
{
  if (!g.lit)
    return;
  g.lit = false;
  g.switchAt = 0;
  g.point = lamprules::Point::Nothing;
  g.on = Ped{};
  if (game::exists(g.heli))
    turn(g.heli, false);
  core::log("air light: off (%s)", why);
}
} // namespace

void fit(const Vehicle& heli)
{
  if (!enabled() || !game::exists(heli))
    return;
  known(heli, core::now());
  if (!hasLamp(heli) && fleet::partOn(heli, kSlot) != kLamp)
    fleet::fitPart(heli, kLamp, true);
}

void off()
{
  if (g_hail.on && game::exists(g.heli))
    turn(g.heli, false);
  g_hail = Hail{};
  out("the helicopter leaves");
}

void hail(const Ped& who, double seconds)
{
  g_hail = Hail{};
  g_hail.who = who;
  g_hail.until = core::now() + seconds;
}

void seen()
{
  g_hail.seenAt = core::now();
}

void tick(const Vehicle& heli, const Ped& pilot, const Ped& runner, bool searching, Vector3 seen, double now)
{
  if (!enabled())
    return;
  known(heli, now);
  if (!ready(pilot, now))
    return;

  if (now < g_hail.until && game::exists(g_hail.who))
  {
    const bool lit = fourrules::lit(g_hail.seenAt > 0 ? now - g_hail.seenAt : -1.0);
    const Vector3 at = game::pos(g_hail.who);
    if (!g_hail.said)
      core::log("air light: on the officer who signals, %.0f m from the helicopter", game::dist(game::pos(heli), at));
    if (lit != g_hail.on || !g_hail.said)
      turn(heli, lit);
    g_hail.on = lit;
    g_hail.said = true;
    vh::invoke<void>(kTarget, pilot, g_hail.who, Vehicle{}, game::vec(0.f, 0.f, 0.f));
    if (lit)
      pointAt(heli, at, false);
    return;
  }
  if (g_hail.said) // over: what it did before goes on
  {
    if (g_hail.on && !g.lit)
      turn(heli, false);
    g.switchAt = 0;
    g_hail = Hail{};
  }

  const Vector3 me = game::pos(heli);
  lamprules::Now n;
  n.runner = runner.valid() && game::exists(runner);
  n.searching = n.runner && searching;
  if (n.runner)
  {
    n.away = game::dist(me, n.searching ? seen : game::pos(runner));
    g.on = runner;
    g.endedAt = now;
  }
  else if (g.on.valid() && game::exists(g.on) && !game::inVehicle(g.on) &&
           (game::dead(g.on) || contacts::inCustody(g.on) || contacts::isStopped(g.on)))
  {
    n.caught = true;
    n.caughtAway = game::dist(me, game::pos(g.on));
    n.caughtFor = now - g.endedAt;
  }
  lamprules::Point point = lamprules::point(n, g.lit);
  if (point == lamprules::Point::Nothing)
  {
    // (A moment's patience: between giving up and being held they're nobody's for a frame or two.)
    if (g.lit && g.leftAt <= 0)
      g.leftAt = now;
    if (g.lit && now - g.leftAt > 1.5)
      out(n.runner ? "too far from them" : "nobody to light up");
    return;
  }
  g.leftAt = 0;

  // One of the three: who they are, what they drive, or a place.
  Ped who;
  Vehicle car;
  Vector3 place = game::vec(0.f, 0.f, 0.f), at{};
  if (point == lamprules::Point::Search)
  {
    const lamprules::XY to = lamprules::sweep({me.x, me.y}, {seen.x, seen.y}, now);
    place = at = game::vec(to.x, to.y, seen.z);
  }
  else
  {
    if (game::inVehicle(g.on))
      car = game::vehicleOf(g.on);
    else
      who = g.on;
    at = game::pos(car.valid() ? Entity(car) : Entity(who));
  }
  if (point != g.point)
  {
    core::log("air light: %s, %.0f m from the helicopter",
              point == lamprules::Point::Search   ? "sweeps the ground where they were last seen"
              : point == lamprules::Point::Caught ? "stays on the one who was caught"
              : car.valid()                       ? "on the suspect's car"
                                                  : "on the suspect",
              game::dist(me, at));
    g.point = point;
    g.follow = lamprules::Follow{};
  }
  if (!g.lit || now >= g.switchAt)
  {
    turn(heli, true);
    if (!g.lit)
      pointAt(heli, at, true);
    g.lit = true;
    g.switchAt = now + 2.0;
  }
  vh::invoke<void>(kTarget, pilot, who, car, place);
  if (g.turned)
    pointAt(heli, at, false);
  check(at, now);
}

void aim(const Vehicle& heli, const Ped& pilot, const Entity& on, Vector3 at, double now)
{
  if (!enabled())
    return;
  known(heli, now);
  if (!ready(pilot, now))
    return;
  Ped who;
  Vehicle car;
  Vector3 place = at;
  if (on.valid() && game::exists(on))
  {
    if (ENTITY::IS_ENTITY_A_PED(on))
      who = Ped(on);
    else
      car = Vehicle(on);
    at = game::pos(on), place = game::vec(0.f, 0.f, 0.f);
  }
  const bool first = !g.lit;
  if (first || now >= g.switchAt)
  {
    turn(heli, true);
    g.lit = true;
    g.switchAt = now + 2.0;
  }
  if (first)
    core::log("air light: on, where the camera looks, %.0f m from the helicopter", game::dist(game::pos(heli), at));
  vh::invoke<void>(kTarget, pilot, who, car, place);
  pointAt(heli, at, first);
}

// (Again and again: switched off just once it stayed on, most likely because the pilot has it in hand.)
void dark(const Vehicle& heli, double now)
{
  if (!enabled() || !game::exists(heli))
    return;
  known(heli, now);
  if (g.lit)
    out("switched off");
  if (!g.mounted || now < g.switchAt)
    return;
  g.switchAt = now + 0.2;
  turn(heli, false);
}

void reload()
{
  g_enabled = -1;
}
} // namespace airlight
