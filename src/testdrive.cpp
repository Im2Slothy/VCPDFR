#include "testdrive.h"

#include "doorlist.h"
#include "fleet.h"
#include "gates.h"
#include "mdt.h"
#include "pedlook.h"
#include "police.h"
#include "shiftstage.h"
#include "testrules.h"

namespace testdrive
{
namespace
{
using testrules::Leg;
using testrules::Piece;

// ---- ViceHook's calls that aren't in the header VCPDFR is built with ----
template <class Fn>
Fn hook(const char* name)
{
  const HMODULE h = GetModuleHandleA("ViceHook.dll");
  return h ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(h, name))) : nullptr;
}
struct WornKey // VhWornKey (0.29.2)
{
  uint32_t item, category;
  uint8_t key[12];
  uint32_t hasKey;
};
struct BodyControl // VhBodyControl (0.28.1)
{
  uint32_t id;
  float value;
};
constexpr int kPeds = 0, kVehicles = 1; // VH_WORLD_*

enum class Phase
{
  Off,
  Inside, // 1: into a motel room, a shop and a station
  Meet,   // 2: somebody to remember
  Away,   //    gone, and three like them being made
  Pick,   //    which one was it?
  Board,  // 3: the helicopter and the car it follows are being made
  Ride,
  High,   // 4: counting from four heights
  Down,   // back to the ground
  Answers
};

struct Stop
{
  const char* what; // "motel"
  const char* place;
  Vector3 at;
  bool station;
};
const Stop kStops[] = {{"motel", "Sunrise Motel", {-947.4f, -930.3f, 3.2f}, false},
                       {"shop", "247 - Downtown", {-896.9f, 105.8f, 12.8f}, false},
                       {"police station", "Vice City Police Department", {-1252.6f, -1412.4f, 0.f}, true}};
constexpr int kStopCount = int(std::size(kStops));

struct Seen // what one place turned out to be
{
  bool reached = false, in = false, ready = false, made = false, left = false;
  int room = 0, rooms = 0, people = 0, doors = 0;
  int stayed = -1; // -1 not known, 0 gone, 1 still there
};

Phase g_phase = Phase::Off;
int g_gen = 0;
double g_since = 0; // the phase's beginning
bool g_making = false, g_travel = false;

// 1
Seen g_seen[kStopCount];
int g_stop = 0, g_raw = -1;
double g_nextLook = 0, g_inSince = -1;
Ped g_guest;
Vector3 g_guestAt{};
int g_blip = 0;

// 2
uint64_t g_model = 0;
std::vector<WornKey> g_notes;
std::vector<BodyControl> g_body;
uint32_t g_outfit = 0;
Ped g_met, g_row[3];
int g_true = -1, g_likeNotes = 0, g_likeOutfit = -1, g_picked = -2; // (-2 not asked, -1 nobody)
bool g_lookAlike = false; // one of the others came out the same

// 3 and 4
Vehicle g_heli, g_car;
Ped g_pilot, g_driver;
Vector3 g_home{};
float g_homeHeading = 0.f;
bool g_carGoes = false, g_rode = false;
int g_seat = -9, g_fell = 0, g_tries = 0;
double g_nextTask = 0, g_nextSeat = 0, g_rodeFor = 0, g_outSince = -1, g_loadedAt = -1;
testrules::Mean g_apart, g_height;
struct Count
{
  testrules::Mean cars, people, fps;
  float height = 0.f;
  bool done = false, shot = false;
};
Count g_counts[testrules::kLegs];
int g_leg = 0, g_frames = 0;
double g_legAt = 0, g_arrivedAt = -1, g_nextCount = 0, g_framesSince = 0;
int g_cam = -1;

// ---- Small things ----
int settingInt(const char* name, int def)
{
  core::Ini ini;
  return ini.load(core::iniPath()) ? ini.geti(name, def) : def;
}

// A height: in feet all the way up, not in tenths of a mile.
std::string tall(float metres)
{
  return core::metric() ? core::fmt("%.0f m", metres) : core::fmt("%.0f ft", std::round(metres * 0.328084f) * 10.f);
}

int theKey()
{
  static const int s_key = [] {
    core::Ini ini;
    const int vk = ini.load(core::iniPath()) ? input::parseKey(ini.get("test_drive_key", "PAGEDOWN")) : 0;
    return vk > 0 ? vk : VK_NEXT;
  }();
  return s_key;
}

std::vector<Piece> worn(const Ped& p)
{
  static const auto fn = hook<int (*)(Ped, WornKey*, int)>("pedWornKeys");
  WornKey got[96];
  std::vector<Piece> out;
  const int n = fn && game::exists(p) ? std::min(fn(p, got, int(std::size(got))), int(std::size(got))) : 0;
  for (int i = 0; i < n; ++i)
    out.push_back({got[i].item, got[i].category});
  return out;
}

std::vector<Piece> notes()
{
  std::vector<Piece> out;
  for (const WornKey& k : g_notes)
    out.push_back({k.item, k.category});
  return out;
}

// The game's own picture, without VCPDFR's drawing, to look at afterwards.
void shot(const char* name)
{
  static const auto fn = hook<int (*)(const char*, BOOL)>("captureScreen");
  const std::wstring dir = core::dataDir() + L"testdrive";
  CreateDirectoryW(dir.c_str(), nullptr);
  SYSTEMTIME t;
  GetLocalTime(&t);
  const std::string path = core::toUtf8(dir) + core::fmt("\\%02d%02d%02d-%s.png", t.wHour, t.wMinute, t.wSecond, name);
  const int id = fn ? fn(path.c_str(), FALSE) : 0;
  core::log("test drive: picture %s%s", path.c_str(), id ? "" : " (refused)");
}

void go(Phase p, double now)
{
  g_phase = p;
  g_since = now;
}

float towards(Vector3 from, Vector3 to)
{
  return std::atan2(-(to.x - from.x), to.y - from.y) * 57.29578f;
}

void drop(Ped& p)
{
  if (game::exists(p))
  {
    game::unclaim(p);
    game::removePed(p);
  }
  p = Ped{};
}

void dropCar(Vehicle& v)
{
  if (game::exists(v) && v != game::myVehicle())
    game::removeVehicle(v);
  else if (game::exists(v))
    game::release(v); // (you're still in it: the game's from here on)
  v = Vehicle{};
}

// Somebody ordinary: the kind of person who walks round here.
void learnModel()
{
  std::vector<uint64_t> found;
  for (const Ped& p : game::nearbyPeds(120.f, 48, true))
    if (game::isHuman(p) && !game::isCop(p) && !game::isPlayer(p) && !game::dead(p) && !game::storyPed(p) &&
        !game::storyModel(game::model(p)))
      found.push_back(game::model(p));
  if (!found.empty())
    g_model = found[size_t(core::randInt(0, int(found.size()) - 1))];
}

// (on the builder: waits)
Ped makePerson(uint64_t model, Vector3 at, float heading)
{
  Ped p;
  if (!model || !game::loadModel(model, 5000))
    return p;
  game::createPed(model, at, heading, &p);
  game::releaseModel(model);
  if (!game::exists(p))
    return Ped{};
  game::keep(p);
  game::claim(p);
  game::ignoreWorld(p, true);
  game::standStill(p, -1);
  return p;
}

uint64_t someModel()
{
  return g_model ? g_model : game::modelKey("s_m_x_vb_policeambient_00");
}

void waitDressed(const Ped& p, int gen)
{
  for (int i = 0; i < 80 && gen == g_gen && game::exists(p) && worn(p).empty(); ++i)
    WAIT(50);
}

// ---- 1: inside ----
int roomOf(const Entity& e)
{
  if (!game::has(0xA89B909E4BE89767ull) || !game::has(0xA6086093FE83E4CEull) || !game::exists(e))
    return 0;
  const int id = INTERIOR::GET_INTERIOR_FROM_ENTITY(e);
  return id && INTERIOR::IS_VALID_INTERIOR(id) ? id : 0;
}

std::string describe(int id, Vector3* at = nullptr)
{
  alignas(16) float where[4] = {0, 0, 0, 0};
  alignas(16) uint64_t name[2] = {0, 0};
  if (game::has(0xC3D4FD797BAE1782ull))
    INTERIOR::GET_INTERIOR_LOCATION_AND_NAMEHASH(id, Any(reinterpret_cast<uintptr_t>(where)), Any(reinterpret_cast<uintptr_t>(name)));
  if (at)
    *at = game::vec(where[0], where[1], where[2]);
  const bool ready = game::has(0x2BA240376BEA9F2Dull) && INTERIOR::IS_INTERIOR_READY(id);
  return core::fmt("room %d (%016llX) at %.1f, %.1f, %.1f, %s", id, (unsigned long long)name[0], where[0], where[1], where[2],
                   ready ? "loaded" : "not loaded");
}

// Every room the game knows round the place, five metres apart, and the doors there.
void survey(Vector3 middle)
{
  Seen& s = g_seen[g_stop];
  std::vector<int> rooms;
  float nearest = 1e9f;
  Vector3 door{};
  if (game::has(0xA3B96F8F322C9361ull))
    for (int ix = -6; ix <= 6; ++ix)
      for (int iy = -6; iy <= 6; ++iy)
      {
        const Vector3 at = game::vec(middle.x + float(ix) * 5.f, middle.y + float(iy) * 5.f, middle.z + 1.f);
        const int id = INTERIOR::GET_INTERIOR_AT_COORDS(at);
        if (!id || !INTERIOR::IS_VALID_INTERIOR(id))
          continue;
        const float away = game::dist2d(at, middle);
        if (away < nearest)
          nearest = away, door = at;
        if (std::find(rooms.begin(), rooms.end(), id) == rooms.end())
          rooms.push_back(id);
      }
  s.rooms = int(rooms.size());
  const std::vector<doorlist::Door> doors = gates::doorsAround(middle, 35.f);
  s.doors = int(doors.size());
  core::log("test drive: %s: %d room(s) within 30 m, %d door(s) within 35 m", kStops[g_stop].place, s.rooms, s.doors);
  for (int id : rooms)
    core::log("test drive:   %s", describe(id).c_str());
  for (size_t i = 0; i < doors.size() && i < 24; ++i)
    core::log("test drive:   door %016llX flags %08X at %.1f, %.1f, %.1f", (unsigned long long)doors[i].id, doors[i].flags, doors[i].x,
              doors[i].y, doors[i].z);
  if (!rooms.empty())
    g_blip = game::blipAdd(door, "blip_style_friendly", nullptr);
}

void leaveStop()
{
  const Seen& s = g_seen[g_stop];
  if (s.reached)
    core::log("test drive: ANSWER inside %s: %s, %d room(s) found, somebody left there: %s", kStops[g_stop].what,
              s.in ? "you were in" : "you didn't get in", s.rooms, s.stayed < 0 ? "not tried" : s.stayed ? "stayed" : "gone");
  drop(g_guest);
  if (g_blip)
    game::blipRemove(g_blip);
  g_blip = 0;
  g_inSince = -1;
  g_raw = -1;
}

void beginStop(int i, double now)
{
  g_stop = i;
  g_travel = true;
  go(Phase::Inside, now);
  core::notify("Test drive: taking you to %s.", kStops[i].place);
}

void travel(double now)
{
  g_travel = false;
  const Stop& to = kStops[g_stop];
  bool ok = false;
  if (to.station)
  {
    for (int i = 0; i < duty::stationCount() && !ok; ++i)
      if (duty::stationAt(i, nullptr) == to.place)
        ok = duty::goToStationAt(i);
  }
  else
    ok = duty::goToPlace(to.place, to.at);
  g_seen[g_stop].reached = ok;
  g_nextLook = core::now() + 3.0; // (the place loads)
  g_since = core::now();
  if (!ok)
    core::notify("%s couldn't be reached. %s goes on.", to.place, input::keyName(theKey()).c_str());
  (void)now;
}

void putGuest()
{
  const Ped me = game::me();
  Vector3 spot = game::pos(me);
  for (const auto& o : {std::pair<float, float>{0.f, 2.2f}, {2.f, 0.6f}, {-2.f, 0.6f}, {0.f, -2.2f}})
  {
    const Vector3 at = game::offset(me, o.first, o.second, 0.f);
    if (!game::solidBetween(game::pos(me), at, 1 | 2 | 16, me))
    {
      spot = at;
      break;
    }
  }
  float z = 0.f;
  spot.z = fleet::groundBelow(spot, &z) ? z : spot.z - 1.f;
  const float h = towards(spot, game::pos(me));
  const int gen = g_gen, stop = g_stop;
  g_making = true;
  g_seen[g_stop].made = true;
  fleet::inBackground([=] {
    Ped p = gen == g_gen ? makePerson(someModel(), spot, h) : Ped{};
    if (gen != g_gen || stop != g_stop || g_phase != Phase::Inside)
    {
      drop(p);
      if (gen == g_gen)
        g_making = false;
      return;
    }
    g_making = false;
    g_guest = p;
    g_guestAt = game::exists(p) ? game::pos(p) : spot;
    core::log("test drive: somebody %s in there, in %s", game::exists(p) ? "stands" : "couldn't be made", describe(roomOf(p)).c_str());
  });
}

void insideTick(double now)
{
  if (g_travel)
  {
    if (now - g_since > 0.3) // (the notice is on screen first)
      travel(now);
    return;
  }
  Seen& s = g_seen[g_stop];
  if (!s.reached || now < g_nextLook)
    return;
  g_nextLook = now + 0.5;
  static int s_surveyed = -1;
  static int s_surveyGen = -1;
  if (s_surveyed != g_stop || s_surveyGen != g_gen)
  {
    s_surveyed = g_stop, s_surveyGen = g_gen;
    learnModel();
    survey(kStops[g_stop].station ? game::pos(game::me()) : kStops[g_stop].at);
  }
  const Ped me = game::me();
  const int id = roomOf(me);
  if (id != g_raw)
  {
    g_raw = id;
    g_inSince = id ? now : -1;
    if (id)
      core::log("test drive: you're in %s, at %.1f, %.1f, %.1f", describe(id).c_str(), game::pos(me).x, game::pos(me).y, game::pos(me).z);
    else
      core::log("test drive: you're outside, at %.1f, %.1f, %.1f", game::pos(me).x, game::pos(me).y, game::pos(me).z);
  }
  if (id)
  {
    if (!s.in)
      shot(core::fmt("1-inside-%d", g_stop + 1).c_str());
    s.in = true, s.room = id;
    s.ready = game::has(0x2BA240376BEA9F2Dull) && INTERIOR::IS_INTERIOR_READY(id);
    int people = 0;
    for (const Ped& p : game::nearbyPeds(30.f, 24, true))
      people += p != g_guest && roomOf(p) == id ? 1 : 0;
    if (people > s.people)
      core::log("test drive: %d other people in this room", people);
    s.people = std::max(s.people, people);
    if (!s.made && !g_making && now - g_inSince > 2.0)
      putGuest();
  }
  if (!s.made || g_making || s.stayed >= 0)
    return;
  const bool there = game::exists(g_guest);
  const float away = game::dist(game::pos(me), g_guestAt);
  if (!there)
  {
    s.stayed = 0;
    core::log("test drive: whoever stood in there is gone, with you %.0f m away", away);
  }
  else if (!s.left && away > 40.f)
  {
    s.left = true;
    core::log("test drive: you're %.0f m away, they're still there", away);
  }
  else if (s.left && away < 9.f)
  {
    const Vector3 at = game::pos(g_guest);
    s.stayed = game::dist(at, g_guestAt) < 3.f ? 1 : 0;
    core::log("test drive: back with them: %.1f m from where they stood (%.1f lower), %s", game::dist(at, g_guestAt), g_guestAt.z - at.z,
              describe(roomOf(g_guest)).c_str());
  }
}

// ---- 2: the same person ----
void dropPeople()
{
  drop(g_met);
  for (Ped& p : g_row)
    drop(p);
  pedlook::dropOutfit(g_outfit);
}

void beginMeet(double now)
{
  go(Phase::Meet, now);
  learnModel();
  dropPeople();
  g_notes.clear(), g_body.clear();
  g_true = -1, g_likeNotes = 0, g_likeOutfit = -1, g_picked = -2, g_lookAlike = false;
  const Ped me = game::me();
  Vector3 at = game::offset(me, 0.f, 2.4f, 0.f);
  float z = 0.f;
  at.z = fleet::groundBelow(at, &z) ? z : at.z - 1.f;
  const float h = towards(at, game::pos(me));
  const int gen = g_gen;
  g_making = true;
  fleet::inBackground([=] {
    Ped p = gen == g_gen ? makePerson(someModel(), at, h) : Ped{};
    waitDressed(p, gen);
    if (gen != g_gen)
      return drop(p);
    g_making = false;
    g_met = p;
    if (!game::exists(p))
      return core::log("test drive: nobody could be made to meet");
    static const auto keys = hook<int (*)(Ped, WornKey*, int)>("pedWornKeys");
    static const auto body = hook<int (*)(Ped, BodyControl*, int)>("pedBody");
    WornKey got[96];
    BodyControl shape[160];
    const int n = keys ? std::min(keys(p, got, 96), 96) : 0, m = body ? std::min(body(p, shape, 160), 160) : 0;
    g_notes.assign(got, got + std::max(0, n));
    g_body.assign(shape, shape + std::max(0, m));
    g_outfit = pedlook::keepOutfit(p);
    int withKey = 0;
    std::string raw;
    for (const WornKey& k : g_notes)
      withKey += k.hasKey ? 1 : 0, raw += core::fmt(" %08X/%08X%s", k.item, k.category, k.hasKey ? "" : "!");
    core::log("test drive: met model %016llX, %d pieces (%d can be asked for by key), %d body controls, outfit %u:%s",
              (unsigned long long)game::model(p), int(g_notes.size()), withKey, int(g_body.size()), g_outfit, raw.c_str());
  });
}

// Made again from what was written down alone, as it would have to be the next day (on the builder: waits).
int dressFromNotes(const Ped& p, int gen)
{
  static const auto equip = hook<BOOL (*)(Ped, const uint8_t*)>("pedWornEquip");
  static const auto takeOff = hook<BOOL (*)(Ped, uint32_t)>("pedWornRemove");
  static const auto shape = hook<BOOL (*)(Ped, uint32_t, float)>("pedBodySet");
  const std::vector<Piece> want = notes();
  const double t0 = core::now();
  int put = 0, refused = 0, off = 0, stuck = 0, shaped = 0, row = 0;
  // What's in a piece's place comes off first. (On 2026-12-30 pieces were put on beside the old ones: after 23 the game took
  // nothing more for that person, not even the whole kept outfit.)
  for (int round = 0; round < 2; ++round)
  {
    row = 0;
    for (const WornKey& k : g_notes)
    {
      if (gen != g_gen || !game::exists(p) || core::now() - t0 > 30.0 || row >= 4)
        break;
      const std::vector<Piece> now = worn(p);
      if (!k.hasKey || !equip || testrules::wears(now, k.item))
        continue;
      for (const Piece& w : now)
        if (w.slot == k.category && takeOff && !testrules::wears(want, w.item))
          takeOff(p, w.item) ? ++off : ++stuck;
      if (equip(p, k.key))
        ++put, row = 0;
      else if (++refused, ++row == 1)
        core::log("test drive: %08X/%08X refused, with %d put on and %d worn", k.item, k.category, put, int(worn(p).size()));
    }
    if (gen != g_gen || !game::exists(p))
      break;
    for (uint32_t item : testrules::extra(want, worn(p)))
      if (takeOff)
        takeOff(p, item) ? ++off : ++stuck;
    if (testrules::same(want, worn(p)) == int(want.size()))
      break;
    WAIT(1500); // (the second round: once what's on has loaded)
  }
  if (gen == g_gen && game::exists(p) && shape)
    for (const BodyControl& b : g_body)
      shaped += shape(p, b.id, b.value) ? 1 : 0;
  const std::vector<Piece> has = worn(p);
  const int like = testrules::same(want, has);
  core::log("test drive: from the notes: %d of %d pieces the same, %d too many (%d put on, %d refused, %d taken off, %d not), "
            "%d of %d body controls, %.1f s", like, int(want.size()), int(testrules::extra(want, has).size()), put, refused, off, stuck,
            shaped, int(g_body.size()), core::now() - t0);
  return like;
}

// Room for three in a row, 3.2 m from you: ahead when there is, else to a side or behind. (Beside the station's door they once
// stood behind the wall.) FALSE: nowhere. TURN: how far round, in degrees.
bool roomForThree(Vector3* spots)
{
  const Ped me = game::me();
  const Vector3 eye = game::offset(me, 0.f, 0.f, 0.3f);
  for (int turn : {0, 90, 270, 180, 45, 315, 135, 225})
  {
    const float a = float(turn) * 0.01745329f;
    bool free = true;
    for (int i = 0; i < 3 && free; ++i)
    {
      const float side = float(i - 1) * 1.5f;
      const float x = side * std::cos(a) + 3.2f * std::sin(a), y = 3.2f * std::cos(a) - side * std::sin(a);
      spots[i] = game::offset(me, x, y, 0.f);
      free = !game::solidBetween(eye, game::offset(me, x * 1.15f, y * 1.15f, 0.3f), 1 | 2 | 16, me);
      float z = 0.f;
      free = free && fleet::groundBelow(spots[i], &z) && std::fabs(z - (game::pos(me).z - 1.f)) < 0.8f;
      spots[i].z = z;
    }
    if (free)
    {
      core::log("test drive: room for three, %d degrees round from where you face", turn);
      return true;
    }
  }
  return false;
}

void beginLineUp(double now)
{
  Vector3 spots[3];
  if (!roomForThree(spots))
    return core::notify("There's no room for three people here. Go somewhere open, then press %s again.", input::keyName(theKey()).c_str());
  shot("2-first");
  go(Phase::Away, now);
  const Ped me = game::me();
  const uint64_t model = game::exists(g_met) ? game::model(g_met) : someModel();
  drop(g_met);
  float turn[3];
  for (int i = 0; i < 3; ++i)
    turn[i] = towards(spots[i], game::pos(me));
  g_true = core::randInt(0, 2);
  Vector3 behind = game::offset(me, 0.f, -4.f, 0.f);
  float under = 0.f;
  behind.z = fleet::groundBelow(behind, &under) ? under : behind.z - 1.f;
  const int gen = g_gen;
  g_making = true;
  fleet::inBackground([=] {
    Ped made[3];
    for (int i = 0; i < 3 && gen == g_gen; ++i)
    {
      made[i] = makePerson(model, spots[i], turn[i]);
      if (game::exists(made[i]))
        game::unseen(made[i], true);
      waitDressed(made[i], gen);
    }
    const std::vector<Piece> want = notes();
    for (int i = 0; i < 3 && gen == g_gen; ++i)
    {
      const int by = testrules::same(want, worn(made[i]));
      core::log("test drive: number %d as the game made them: %d of %d pieces the same%s", i + 1, by, int(want.size()),
                i == g_true ? " (this one is changed into the person you met)" : "");
      if (i != g_true && !want.empty() && by == int(want.size()))
        g_lookAlike = true;
    }
    // The kept outfit on the one in the row, the notes on somebody else you don't see: each way on a person nothing was tried on.
    if (gen == g_gen && game::exists(made[g_true]))
    {
      pedlook::wearOutfit(made[g_true], g_outfit);
      WAIT(500);
      g_likeOutfit = testrules::same(want, worn(made[g_true]));
      core::log("test drive: with the outfit the game kept: %d of %d pieces the same, %d too many", g_likeOutfit, int(want.size()),
                int(testrules::extra(want, worn(made[g_true])).size()));
    }
    if (gen == g_gen)
    {
      Ped spare = makePerson(model, behind, 0.f);
      if (game::exists(spare))
        game::unseen(spare, true);
      waitDressed(spare, gen);
      g_likeNotes = gen == g_gen && game::exists(spare) ? dressFromNotes(spare, gen) : 0;
      if (gen == g_gen && game::exists(spare) && game::exists(made[g_true]) && g_likeNotes > g_likeOutfit)
      {
        // The notes did better: that's who you get to see.
        core::log("test drive: the one from the notes stands in the row");
        game::teleport(spare, spots[g_true]);
        game::setHeading(spare, turn[g_true]);
        std::swap(spare, made[g_true]);
      }
      drop(spare);
    }
    if (gen != g_gen)
    {
      for (Ped& p : made)
        drop(p);
      return;
    }
    for (int i = 0; i < 3; ++i)
    {
      g_row[i] = made[i];
      if (game::exists(made[i]))
        game::unseen(made[i], false);
    }
    g_making = false;
  });
}

int nearestInRow()
{
  float away[3];
  for (int i = 0; i < 3; ++i)
    away[i] = game::exists(g_row[i]) ? game::distTo(g_row[i]) : 1e9f;
  return testrules::stoodAt(away, 3);
}

void picked()
{
  g_picked = nearestInRow();
  shot("2-picked"); // (you're looking at them now)
  const bool right = g_picked == g_true;
  core::log("test drive: ANSWER same person: you picked %d, it was %d: %s; %d of %d pieces from the notes%s%s", g_picked + 1, g_true + 1,
            right ? "right" : "wrong", g_likeNotes, int(g_notes.size()),
            g_likeOutfit < 0 ? "" : core::fmt(", %d with the kept outfit", g_likeOutfit).c_str(),
            g_lookAlike ? " (another one looked the same)" : "");
  core::notify(right ? "Right, that's who you met." : "No, it was number %d from the left.", g_true + 1);
}

// ---- 3 and 4: the helicopter ----
void endCamera()
{
  if (g_cam < 0)
    return;
  CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
  CAM::SET_CAM_ACTIVE(g_cam, FALSE);
  CAM::DESTROY_CAM(g_cam, FALSE);
  g_cam = -1;
}

// From under the helicopter, at the car.
void lookDown()
{
  static const bool s_can = [] {
    for (uint64_t h : {0x15B993B9A8320786ull, 0x9EC7FF3778D6A435ull, 0x611B6219061182BEull, 0xF52878E69C20597Eull, 0x77262BD6D89991A6ull,
                       0x1B6BD1B0CCD7EE98ull, 0x2802AEBAB1981F49ull, 0x3AC92C60BBEA0759ull, 0xE391F2AC5DB3E2CBull, 0xF467A691A6ACDFDFull,
                       0xA7D6A859FDAD2D4Aull, 0x311391AF095691A5ull})
      if (!game::has(h))
        return false;
    return true;
  }();
  if (!s_can || !game::exists(g_heli) || !game::exists(g_car))
    return;
  static const bool s_radians = [] {
    const float f = CAM::GET_GAMEPLAY_CAM_FOV();
    return f > 0.f && f < 3.2f;
  }();
  const Vector3 h = game::pos(g_heli), c = game::pos(g_car);
  const mdtcam::V to{c.x, c.y, c.z}, from = mdtcam::V{h.x, h.y, h.z - 2.5f};
  const mdtcam::V at = from + mdtcam::unit(to - from) * 2.f;
  const mdtcam::Pose p = shiftstage::look(at, to, 38.f, 0.5f, 16.f / 9.f);
  const bool fresh = g_cam < 0;
  if (fresh)
    g_cam = CAM::CREATE_CAMERA(0x019286A9u, FALSE); // DEFAULT_SCRIPTED_CAMERA
  if (g_cam < 0)
    return;
  const mdtcam::V r = mdtcam::angles(p);
  CAM::SET_CAM_COORD(g_cam, game::vec(p.at.x, p.at.y, p.at.z), FALSE);
  CAM::SET_CAM_ROT(g_cam, game::vec(game::degreesToRot(r.x), game::degreesToRot(r.y), game::degreesToRot(r.z)), 2, FALSE);
  CAM::SET_CAM_FOV(g_cam, s_radians ? p.fov * 0.01745329f : p.fov);
  if (fresh)
  {
    CAM::SET_CAM_ACTIVE(g_cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
  }
}

void beginBoard(double now)
{
  Vector3 spot{};
  float h = 0.f;
  const Ped me = game::me();
  if (roomOf(me) || !fleet::roadNear(game::pos(me), 60.f, &spot, &h))
    return g_phase == Phase::Off ? core::notify("Go outside first, near a street. Then start this test again.")
                                 : core::notify("Go outside first, near a street. Then press %s again.", input::keyName(theKey()).c_str());
  dropPeople();
  go(Phase::Board, now);
  g_home = game::pos(me);
  g_homeHeading = game::heading(me);
  g_carGoes = g_rode = false;
  g_seat = -9, g_fell = g_tries = 0;
  g_nextTask = g_nextSeat = g_rodeFor = 0;
  g_apart = g_height = {};
  for (Count& c : g_counts)
    c = Count{};
  const int gen = g_gen;
  g_making = true;
  core::log("test drive: helicopter: from %.1f, %.1f, %.1f", g_home.x, g_home.y, g_home.z);
  fleet::inBackground([=] {
    if (gen != g_gen)
      return;
    const std::string code = duty::departmentCode(), key = duty::departmentKey();
    std::vector<fleet::Model> models = fleet::forDepartment(key, code, duty::department().find("Sheriff") != std::string::npos);
    Vehicle car = fleet::spawnVehicle(models, spot, h, key, code);
    Ped driver, pilot;
    Vehicle heli;
    if (game::exists(car))
    {
      game::keep(car);
      fleet::holdUntilBuilt(car);
      driver = fleet::spawnPed(duty::streetOfficers(code, false), game::vec(spot.x, spot.y, spot.z + 1.f), h);
    }
    if (gen == g_gen && game::exists(driver))
    {
      game::keep(driver), game::claim(driver), game::ignoreWorld(driver, true);
      game::seatIn(driver, car, -1);
      heli = fleet::spawnVehicle({fleet::helicopter()}, game::vec(spot.x, spot.y, spot.z + 90.f), h, key, code); // (as backup makes it)
    }
    if (gen == g_gen && game::exists(heli))
    {
      game::keep(heli);
      pilot = fleet::spawnPed({"s_m_x_vc_policehelicopter_00", duty::streetOfficers(code, false).front()}, game::offset(heli, -3.f, 0.f, 0.f), h);
      if (game::exists(pilot) && game::exists(heli))
      {
        game::keep(pilot), game::claim(pilot), game::ignoreWorld(pilot, true);
        game::seatIn(pilot, heli, -1);
        game::engine(heli, true);
        game::setInvincible(heli, true);
        game::setInvincible(pilot, true);
        TASK::TASK_HELI_CHASE(pilot, driver, game::vec(-15.f, -15.f, 80.f));
      }
    }
    if (gen != g_gen)
    {
      drop(pilot), drop(driver);
      dropCar(heli), dropCar(car);
      return;
    }
    g_car = car, g_driver = driver, g_heli = heli, g_pilot = pilot;
    g_making = false;
    core::log("test drive: car %s, driver %s, helicopter %s, pilot %s, %d passenger seats", game::exists(car) ? "made" : "missing",
              game::exists(driver) ? "made" : "missing", game::exists(heli) ? "made" : "missing", game::exists(pilot) ? "made" : "missing",
              game::passengerSeats(heli));
  });
}

bool flying()
{
  return game::exists(g_heli) && !game::dead(g_heli) && game::exists(g_pilot) && !game::dead(g_pilot);
}

bool aboard()
{
  return game::exists(g_heli) && game::myVehicle() == g_heli;
}

void beginDown(double now)
{
  endCamera();
  go(Phase::Down, now);
  g_outSince = g_loadedAt = -1;
  g_nextTask = 0;
}

void answers(double now);

// The car drives, the helicopter stays over it.
void fly(double now, float height)
{
  if (!g_carGoes && game::exists(g_car) && !fleet::held(g_car) && !fleet::building(g_car))
  {
    g_carGoes = true;
    game::setInvincible(g_car, true);
    game::driveWander(g_driver, g_car, 12.f, game::drive::kNormal);
  }
  if (now >= g_nextTask && flying() && game::exists(g_driver))
  {
    g_nextTask = now + 5.0;
    TASK::TASK_HELI_CHASE(g_pilot, g_driver, game::vec(-15.f, -15.f, height));
  }
}

// In your seat; out of it in the air you're put back.
void sit(double now)
{
  if (input::canKeepKeys())
    blockGameKey('F'); // (the game's way out)
  if (aboard())
  {
    if (!g_rode)
    {
      g_rode = true;
      for (int seat = 0; seat < 4 && g_seat == -9; ++seat)
        if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(g_heli, seat) == game::me())
          g_seat = seat;
      core::log("test drive: you're in the helicopter, seat %d, %.0f m up", g_seat, game::pos(g_heli).z - g_home.z);
    }
    return;
  }
  if (now < g_nextSeat || !flying())
    return;
  g_nextSeat = now + 0.7;
  ++g_tries;
  if (g_rode)
    ++g_fell, core::log("test drive: you were out of the helicopter: put back");
  const Ped me = game::me();
  game::setInvincible(me, true);
  for (int seat : {0, 1, 2})
    if (game::seatFree(g_heli, seat) && game::seatIn(me, g_heli, seat))
    {
      g_seat = seat;
      break;
    }
}

void rideTick(double now)
{
  static double s_last = 0;
  fly(now, 80.f);
  sit(now);
  if (!flying() || (!g_rode && g_tries > 8))
  {
    core::log("test drive: ANSWER helicopter: %s", flying() ? "you couldn't be seated" : "it's down or its pilot is gone");
    return beginDown(now);
  }
  if (aboard())
  {
    const double dt = now - s_last;
    g_rodeFor += dt > 0 && dt < 0.5 ? dt : 0;
    const Vector3 h = game::pos(g_heli), c = game::exists(g_car) ? game::pos(g_car) : h;
    g_apart.add(game::dist2d(h, c));
    g_height.add(h.z - c.z);
    static int s_shot = -1;
    if (g_rodeFor > 6.0 && s_shot != g_gen)
      s_shot = g_gen, shot("3-aboard");
  }
  s_last = now;
}

void beginLeg(int i, double now)
{
  endCamera();
  g_leg = i;
  g_legAt = now;
  g_arrivedAt = -1;
  g_nextTask = 0;
  g_nextCount = 0;
}

void count(Count& c)
{
  static const auto fn = hook<int (*)(int, const Vector3*, float, Entity*, int)>("worldGetNear");
  if (!fn || !game::exists(g_car))
    return;
  const Vector3 at = game::pos(g_car);
  static Entity got[512];
  for (int kind : {kVehicles, kPeds})
  {
    const int n = std::min(fn(kind, &at, 120.f, got, 512), 512);
    int counted = 0;
    for (int i = 0; i < n; ++i)
      counted += got[i] != g_car && got[i] != g_heli && got[i] != g_pilot && got[i] != g_driver && got[i] != game::me() &&
                         (kind == kVehicles || !game::inVehicle(got[i])) // (on foot: drivers go with their cars)
                     ? 1 : 0;
    if (n >= 0)
      (kind == kVehicles ? c.cars : c.people).add(counted);
  }
}

void highTick(double now)
{
  const float want = testrules::kHeights[g_leg];
  fly(now, want);
  sit(now);
  if (!flying() || !game::exists(g_car))
  {
    core::log("test drive: high up: stopped, %s", flying() ? "the car is gone" : "the helicopter is down");
    return beginDown(now);
  }
  Count& c = g_counts[g_leg];
  const float height = game::pos(g_heli).z - game::pos(g_car).z;
  if (g_arrivedAt < 0 && testrules::there(height, want, now - g_legAt))
    g_arrivedAt = now - g_legAt;
  switch (testrules::leg(now - g_legAt, g_arrivedAt))
  {
  case Leg::Climbing:
    break;
  case Leg::Settling:
    g_frames = 0, g_framesSince = now;
    break;
  case Leg::Looking:
    lookDown();
    ++g_frames;
    if (now >= g_nextCount)
    {
      g_nextCount = now + 1.0;
      count(c);
    }
    if (!c.shot && now - g_legAt - g_arrivedAt > testrules::kSettle + 3.0)
      c.shot = true, shot(core::fmt("4-from-%.0fm", want).c_str());
    break;
  case Leg::Done:
    c.done = true;
    c.height = height;
    if (now > g_framesSince)
      c.fps.add(g_frames / (now - g_framesSince));
    core::log("test drive: ANSWER from %.0f m (asked for %.0f): %.0f cars and %.0f people on foot within 120 m of the car, %.0f frames a second", height,
              want, c.cars.value(), c.people.value(), c.fps.value());
    if (g_leg + 1 < testrules::kLegs)
      beginLeg(g_leg + 1, now);
    else
      beginDown(now);
    break;
  }
}

// Back where you stood: held there until the street has loaded, then let go.
void downTick(double now)
{
  const Ped me = game::me();
  if (aboard() || game::inVehicle(me) || g_outSince < 0)
  {
    if (now < g_nextTask)
      return;
    g_nextTask = now + 0.25;
    if (now - g_since > 6.0 && aboard())
    {
      // The game won't take you out of the seat in the air: the helicopter comes down to where you stood, and you get out.
      static int s_told = -1;
      if (s_told != g_gen)
        s_told = g_gen, core::log("test drive: still in the seat after 6 s: the helicopter is set down instead");
      g_nextTask = now + 4.0;
      game::teleport(g_heli, game::vec(g_home.x, g_home.y, g_home.z + 1.f));
      game::engine(g_heli, false);
      return game::leaveVehicle(me);
    }
    game::clearTasks(me, true);
    game::teleport(me, game::vec(g_home.x, g_home.y, g_home.z - 0.4f));
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    if (!game::inVehicle(me))
    {
      g_outSince = now;
      game::setHeading(me, g_homeHeading);
      core::log("test drive: out of the helicopter, back where you stood");
    }
    return;
  }
  float z = 0.f;
  STREAMING::REQUEST_COLLISION_AT_COORD(g_home);
  if (g_loadedAt < 0 && now - g_outSince > 1.5 &&
      ((fleet::groundBelow(game::vec(g_home.x, g_home.y, g_home.z + 0.5f), &z) && std::fabs(g_home.z - 1.f - z) < 1.5f) || now - g_outSince > 10.0))
  {
    g_loadedAt = now;
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    drop(g_pilot), drop(g_driver);
    dropCar(g_heli), dropCar(g_car);
    core::log("test drive: let go after %.1f s, ground at %.1f (you stood at %.1f)", now - g_outSince, z, g_home.z);
  }
  if (g_loadedAt > 0 && now - g_loadedAt > 3.0)
  {
    game::setInvincible(me, false);
    answers(now);
  }
}

// ---- What came of it ----
std::vector<std::string> results()
{
  std::vector<std::string> out;
  std::string in;
  for (int i = 0; i < kStopCount; ++i)
    in += core::fmt("%s%s: %s", i ? ", " : "", kStops[i].what,
                    !g_seen[i].reached ? "not tried" : !g_seen[i].in ? "no" : g_seen[i].stayed == 1 ? "yes, they stayed"
                                                                          : g_seen[i].stayed == 0 ? "yes, but they were gone" : "yes");
  out.push_back("1. Inside: " + in);
  out.push_back(g_picked == -2 ? std::string("2. Same person: not tried")
                               : core::fmt("2. Same person: %s, %d of %d pieces kept, %d from notes", g_picked == g_true ? "you knew them" : "not known again",
                                           std::max(0, g_likeOutfit), int(g_notes.size()), g_likeNotes));
  out.push_back(!g_rode ? std::string("3. Helicopter: no ride")
                        : core::fmt("3. Helicopter: %.0f s aboard, %s up, %s from the car, out of your seat %d time(s)", g_rodeFor,
                                    core::distance(float(g_height.value())).c_str(), core::distance(float(g_apart.value())).c_str(), g_fell));
  std::string high;
  for (const Count& c : g_counts)
    if (c.done)
      high += core::fmt("%s%s: %.0f cars, %.0f on foot", high.empty() ? "" : "; ", tall(c.height).c_str(), c.cars.value(), c.people.value());
  out.push_back("4. High up: " + (high.empty() ? std::string("not tried") : high));
  return out;
}

void answers(double now)
{
  go(Phase::Answers, now);
  core::log("test drive: ---- done ----");
  for (const std::string& s : results())
    core::log("test drive: %s", s.c_str());
}

void stop(const char* why)
{
  if (g_phase == Phase::Off)
    return;
  if (g_phase == Phase::Inside)
    leaveStop();
  core::log("test drive: stopped (%s)", why);
  clear();
}

void start(int test)
{
  if (duty::on())
    return core::notify("Go off duty first, then start the test drive.");
  if (game::inVehicle(game::me()))
    return core::notify("Get out of the car first, then start the test drive.");
  stop("started again");
  ++g_gen;
  const double now = core::now();
  g_raw = -1;
  core::log("test drive: started at test %d", test);
  if (test == 1)
  {
    for (Seen& s : g_seen)
      s = Seen{};
    beginStop(0, now);
  }
  else if (test == 2)
    beginMeet(now);
  else
    beginBoard(now);
}

void next(double now)
{
  switch (g_phase)
  {
  case Phase::Off:
  {
    // (Twice: it takes you across town, and a key is hit by accident.)
    static double s_asked = -100;
    if (now - s_asked < 6.0)
      s_asked = -100, start(1);
    else
      s_asked = now, core::notify("Press %s once more to start the test drive.", input::keyName(theKey()).c_str());
    break;
  }
  case Phase::Inside:
    if (g_travel || g_making)
      break;
    leaveStop();
    if (g_stop + 1 < kStopCount)
      beginStop(g_stop + 1, now);
    else
      beginMeet(now);
    break;
  case Phase::Meet:
    if (g_making)
      break;
    if (game::exists(g_met) && !g_notes.empty())
      beginLineUp(now);
    else
      beginMeet(now); // (nobody came: again)
    break;
  case Phase::Pick:
    if (g_picked == -2)
      picked();
    beginBoard(now); // (indoors it says so, and the next press tries again)
    break;
  case Phase::Ride:
    if (g_rode)
    {
      core::log("test drive: ANSWER helicopter: %.0f s aboard in seat %d, %.0f m up, %.0f m from the car, out of the seat %d time(s)", g_rodeFor,
                g_seat, g_height.value(), g_apart.value(), g_fell);
      go(Phase::High, now);
      beginLeg(0, now);
    }
    break;
  case Phase::High:
    if (g_leg + 1 < testrules::kLegs)
      beginLeg(g_leg + 1, now);
    else
      beginDown(now);
    break;
  case Phase::Answers:
    clear();
    break;
  case Phase::Away:
  case Phase::Board:
  case Phase::Down:
    break;
  }
}

// The card at the top of the screen: which test, what to do, what it sees, and the key.
void draw()
{
  using ui::kAmber;
  using ui::kGreen;
  using ui::kGrey;
  using ui::kWhite;
  std::vector<std::pair<std::string, uint32_t>> l;
  const std::string key = input::keyName(theKey());
  std::string does;
  switch (g_phase)
  {
  case Phase::Off:
    return;
  case Phase::Inside:
  {
    const Seen& s = g_seen[g_stop];
    l.push_back({core::fmt("TEST 1 OF 4: GOING INSIDE (%d of %d, the %s)", g_stop + 1, kStopCount, kStops[g_stop].what), ui::kBlue});
    if (g_travel)
      l.push_back({"On the way there...", kWhite});
    else if (!s.reached)
      l.push_back({"This place couldn't be reached.", kAmber});
    else if (!s.in)
    {
      l.push_back({"Try to walk in. If every door is shut, just go on.", kWhite});
      l.push_back({s.rooms ? "The game has a room here: it's on your map." : "The game shows no room right here.", kGrey});
    }
    else if (g_making || !s.made)
      l.push_back({"You're inside.", kGreen});
    else if (s.stayed == 1)
      l.push_back({"They're still here. That's a yes.", kGreen});
    else if (s.stayed == 0)
      l.push_back({"They're gone. Good to know.", kAmber});
    else if (!s.left)
      l.push_back({core::fmt("Somebody is standing here now. Walk out, and %s away.", core::distance(42.f).c_str()), kWhite});
    else
      l.push_back({"Far enough. Go back in and see if they're still there.", kWhite});
    does = g_stop + 1 < kStopCount ? "next place" : "test 2";
    break;
  }
  case Phase::Meet:
    l.push_back({"TEST 2 OF 4: THE SAME PERSON", ui::kBlue});
    l.push_back({g_making ? "Somebody is coming..." : game::exists(g_met) ? "Take a good look at the person in front of you." : "Nobody came.", kWhite});
    does = game::exists(g_met) ? "I'd know them again" : "try again";
    break;
  case Phase::Away:
    l.push_back({"TEST 2 OF 4: THE SAME PERSON", ui::kBlue});
    l.push_back({"They're gone. Three people are getting ready, up to a minute. Stay here.", kWhite});
    break;
  case Phase::Pick:
    l.push_back({"TEST 2 OF 4: THE SAME PERSON", ui::kBlue});
    if (g_picked == -2)
    {
      l.push_back({"They're close by, look around. Which one did you meet? Walk right up to them.", kWhite});
      does = nearestInRow() < 0 ? "none of them" : "this one";
    }
    else
    {
      l.push_back({"Go outside, near a street, for the helicopter.", kWhite});
      does = "test 3";
    }
    break;
  case Phase::Board:
    l.push_back({"TEST 3 OF 4: THE HELICOPTER", ui::kBlue});
    l.push_back({"Air One is on its way. You'll be in it in a moment.", kWhite});
    break;
  case Phase::Ride:
    l.push_back({"TEST 3 OF 4: THE HELICOPTER", ui::kBlue});
    l.push_back({"Look around. Can you see the patrol car below you?", kWhite});
    if (aboard() && game::exists(g_car))
      l.push_back({core::fmt("%s up, %s from the car", core::distance(game::pos(g_heli).z - game::pos(g_car).z).c_str(),
                             core::distance(game::dist2d(game::pos(g_heli), game::pos(g_car))).c_str()), kGrey});
    does = "test 4";
    break;
  case Phase::High:
    l.push_back({core::fmt("TEST 4 OF 4: HIGH UP (%d of %d, %s)", g_leg + 1, testrules::kLegs, tall(testrules::kHeights[g_leg]).c_str()), ui::kBlue});
    l.push_back({"The view turns down by itself. Are cars and people still there?", kWhite});
    if (g_counts[g_leg].cars.n)
      l.push_back({core::fmt("%.0f cars, %.0f people on foot", g_counts[g_leg].cars.value(), g_counts[g_leg].people.value()), kGrey});
    does = "skip this height";
    break;
  case Phase::Down:
    l.push_back({"Setting you down where you stood...", kWhite});
    break;
  case Phase::Answers:
    l.push_back({"TEST DRIVE DONE. Thank you!", kGreen});
    for (const std::string& s : results())
      l.push_back({s, kWhite});
    does = "close";
    break;
  }
  if (!does.empty())
    l.push_back({key + ": " + does, kAmber});
  ui::panel(-1.f, 0.05f, 0.30f, l, 0.018f);
}
} // namespace

bool enabled()
{
  static const bool s_on = settingInt("test_drive", 0) != 0;
  return s_on;
}

bool on()
{
  return g_phase != Phase::Off;
}

void addRows(ui::Items& items)
{
  if (!enabled())
    return;
  items.push_back(ui::link("Test drive", "Four things to try in the game before the detective work is built.", [] {
    ui::push({"Test drive", [](ui::Items& rows) {
                auto row = [&rows](const char* name, const char* desc, int test) {
                  rows.push_back(ui::action(name, desc, [test] {
                    ui::close();
                    start(test);
                  }));
                };
                row("Start", "All four, one after the other.", 1);
                row("Start at 2: the same person", "Somebody you meet comes back, beside two others.", 2);
                row("Start at 3: the helicopter", "You ride along, then look down from higher and higher.", 3);
                if (on())
                  rows.push_back(ui::action("Stop", "", [] {
                    ui::close();
                    stop("from the menu");
                  }));
              }});
  }));
}

void tick(double now)
{
  if (!enabled())
    return;
  if (!mdt::up() && input::keyPressed(theKey()) && !ui::isOpen()) // (on the laptop Page Down turns its pages)
    next(now);
  if (g_phase == Phase::Off)
    return;
  if (game::dead(game::me()))
    return stop("you died");
  if (g_phase != Phase::Down && g_phase != Phase::Answers && duty::on())
    return stop("you went on duty");
  switch (g_phase)
  {
  case Phase::Inside:
    insideTick(now);
    break;
  case Phase::Away:
    if (!g_making)
      go(Phase::Pick, now), core::log("test drive: three to choose from, the one you met is number %d", g_true + 1);
    break;
  case Phase::Pick:
  {
    const int i = g_picked == -2 ? nearestInRow() : -1;
    float x = 0.f, y = 0.f;
    if (i >= 0)
    {
      Vector3 head = game::pos(g_row[i]);
      head.z += 1.05f;
      if (game::screenPos(head, &x, &y))
        ui::worldMarker(x, y, "This one?");
    }
    break;
  }
  case Phase::Board:
    if (g_making)
      break;
    if (!flying() || !game::exists(g_car))
    {
      core::log("test drive: ANSWER helicopter: it couldn't be made");
      core::notify("The helicopter couldn't be made.");
      drop(g_pilot), drop(g_driver);
      dropCar(g_heli), dropCar(g_car);
      answers(now);
    }
    else if (fly(now, 80.f); now - g_since > 3.0)
      go(Phase::Ride, now);
    break;
  case Phase::Ride:
    rideTick(now);
    break;
  case Phase::High:
    highTick(now);
    break;
  case Phase::Down:
    downTick(now);
    break;
  default:
    break;
  }
  draw();
}

void clear()
{
  ++g_gen; // (whatever is being made now is taken apart by its own job)
  if (g_phase == Phase::Off)
    return;
  const bool up = g_phase == Phase::Ride || g_phase == Phase::High || g_phase == Phase::Down;
  g_phase = Phase::Off;
  g_making = g_travel = false;
  endCamera();
  const Ped me = game::me();
  if (up && game::exists(me))
  {
    if (game::inVehicle(me))
      game::clearTasks(me, true);
    if (g_loadedAt < 0)
      game::teleport(me, game::vec(g_home.x, g_home.y, g_home.z - 0.4f));
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    game::setInvincible(me, false);
  }
  drop(g_guest);
  dropPeople();
  drop(g_pilot), drop(g_driver);
  dropCar(g_heli), dropCar(g_car);
  if (g_blip)
    game::blipRemove(g_blip);
  g_blip = 0;
}
} // namespace testdrive
