// A place for a car near you where it fits. The roads near you give the curbs; at each it's looked at who and what is
// there: the people and the cars the game lists round you (their real sizes), then rays across the place where the car would
// stand, for walls, trees, posts, and for anyone the lists leave out (they only reach so far).
//
// Someone walking past doesn't take a place, someone standing there does. The car is only made once they're out of it
// (shiftscreen.cpp waits for that), so it's never made on top of anybody.

#include "parking.h"

#include "core.h"
#include "fleet.h"

#include <cstring>

namespace parking
{
namespace
{
constexpr uint64_t kRay = 0x5CE1AA79C886F927ull;       // START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE
constexpr uint64_t kRayResult = 0xAEF704E212175383ull; // GET_SHAPE_TEST_RESULT
constexpr int kSolid = 1 | 16;                         // the map and objects
constexpr int kBodies = 2 | 4 | 8;                     // vehicles and people
constexpr float kReach = 130.f;
int g_byRay = 0; // found by a ray, and not on the lists
int g_unknown = 0; // places of the last search that aren't loaded
struct Bad
{
  Vector3 at;
  double until;
};
std::vector<Bad> g_bad; // where a car didn't stay put

bool ray(Vector3 a, Vector3 b, int what, Entity* hit = nullptr)
{
  if (!game::has(kRay) || !game::has(kRayResult))
    return false;
  const int h = int(vh::invoke<uint64_t>(kRay, a, b, int32_t(what), Entity{}, int32_t(7)) & 0xFFFFFFFF);
  alignas(16) uint8_t yes[32] = {}, end[32] = {}, normal[32] = {}, ent[32] = {};
  const int st = int(vh::invoke<uint64_t>(kRayResult, int32_t(h), reinterpret_cast<Any>(yes), reinterpret_cast<Any>(end),
                                         reinterpret_cast<Any>(normal), reinterpret_cast<Any>(ent), FALSE) & 0xFF);
  if (hit)
    std::memcpy(hit, ent, sizeof(*hit));
  return st == 2 && yes[0];
}

bool leftOut(const Crowd& c, const Entity& e)
{
  return std::find(c.not_.begin(), c.not_.end(), e) != c.not_.end();
}

// Somebody or a car on the line between the two whom the lists left out.
bool someoneOn(Vector3 a, Vector3 b, const Crowd& c, bool* car, bool* still)
{
  Entity e{};
  if (!ray(a, b, kBodies, &e) || !game::exists(e) || leftOut(c, e))
    return false;
  *car = game::isVehicle(e);
  if (!*car && !game::isPed(e))
    return false;
  *still = game::speed(e) < roomrules::kStill;
  if (std::none_of(c.all.begin(), c.all.end(), [&](const Crowd::One& o) { return o.e == e; }))
    ++g_byRay;
  return true;
}

void count(Room* r, bool car, bool still)
{
  ++(car ? r->cars : r->people);
  if (still)
    ++(car ? r->parked : r->standing);
}

bool inTheWay(const Crowd::One& o, const roomrules::Box& b)
{
  if (std::fabs(o.box.z - b.z) > roomrules::kLevel)
    return false;
  return o.car ? roomrules::gap(b, o.box) < roomrules::kCarGap : roomrules::away(b, o.box.x, o.box.y) < roomrules::kPersonGap;
}
} // namespace

Size sizeOf(uint64_t model)
{
  Vector3 lo, hi;
  Size z;
  if (game::modelBox(model, &lo, &hi) && hi.y - lo.y > 3.f && hi.y - lo.y < 14.f)
    z.half = (hi.y - lo.y) * 0.5f, z.wide = std::max(0.85f, std::min(1.6f, (hi.x - lo.x) * 0.5f));
  return z;
}

Crowd look(std::initializer_list<Entity> leaveOut)
{
  Crowd c;
  c.not_ = leaveOut;
  auto add = [&](const Entity& e, bool car) {
    if (!game::exists(e) || leftOut(c, e) || (!car && game::inVehicle(e)))
      return;
    Crowd::One o;
    o.e = e;
    o.car = car;
    o.still = game::speed(e) < roomrules::kStill;
    Vector3 at = game::pos(e), lo, hi;
    if (car && game::modelBox(e, &lo, &hi))
    {
      o.box.half = (hi.y - lo.y) * 0.5f, o.box.wide = (hi.x - lo.x) * 0.5f;
      at = game::offset(e, (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, 0.f);
    }
    o.box.x = at.x, o.box.y = at.y, o.box.z = at.z;
    o.box.heading = game::heading(e);
    c.all.push_back(o);
  };
  const Ped me = game::me();
  for (const Ped& p : game::nearbyPeds(kReach, 256, true))
    add(p, false);
  for (const Vehicle& v : game::nearbyVehicles(kReach, 256, true))
    add(v, true);
  add(me, false); // (they leave you out, and the car you're in)
  if (game::inVehicle(me))
    add(game::vehicleOf(me), true);
  return c;
}

bool between(Vector3 a, Vector3 b)
{
  return ray(a, b, kSolid);
}

bool objectOn(Vector3 a, Vector3 b, Entity* which)
{
  *which = Entity{};
  return ray(a, b, 16, which) && game::exists(*which);
}

bool someoneAt(Vector3 at, float metres, const Crowd& c)
{
  for (const Crowd::One& o : c.all)
    if (std::fabs(o.box.z - at.z) < roomrules::kLevel &&
        (o.car ? roomrules::away(o.box, at.x, at.y) : std::hypot(o.box.x - at.x, o.box.y - at.y)) < metres)
      return true;
  bool car = false, still = false;
  const Vector3 up = game::vec(at.x, at.y, at.z + 0.75f);
  return someoneOn(game::vec(up.x - metres, up.y, up.z), game::vec(up.x + metres, up.y, up.z), c, &car, &still) ||
         someoneOn(game::vec(up.x, up.y - metres, up.z), game::vec(up.x, up.y + metres, up.z), c, &car, &still);
}

Room room(const Spot& s, const Size& z, const Crowd& c, bool solid)
{
  Room r;
  const roomrules::Box b{s.at.x, s.at.y, s.at.z, s.heading, z.half, z.wide};
  for (const Crowd::One& o : c.all)
    if (inTheWay(o, b))
      count(&r, o.car, o.still);
  if (!solid || !r.fits())
    return r;

  // The ground first, which the rays then follow.
  float fx, fy;
  roomrules::axes(s.heading, &fx, &fy);
  auto at = [&](float along, float side) {
    return game::vec(s.at.x + fx * along + fy * side, s.at.y + fy * along - fx * side, s.at.z);
  };
  const float l = z.half + 0.15f, w = z.wide + 0.15f;
  float g[2][2], middle = 0.f; // [back, front][left, right]
  auto ground = [&](Vector3 p, float* z) {
    p.z += 1.5f;
    return fleet::groundBelow(p, z);
  };
  r.unknown = !ground(s.at, &middle);
  for (int i = 0; i < 2 && !r.unknown; ++i)
    for (int k = 0; k < 2 && !r.unknown; ++k)
      r.unknown = !ground(at(i ? l : -l, k ? w : -w), &g[i][k]);
  if (r.unknown)
    return r;
  if (!roomrules::level(g[1][0], g[1][1], g[0][0], g[0][1], middle))
  {
    r.solid = true;
    return r;
  }
  auto over = [&](float along, float side, float up) {
    Vector3 p = at(along, side);
    const float a = (along / l + 1.f) * 0.5f, k = (side / w + 1.f) * 0.5f;
    p.z = (g[0][0] * (1.f - k) + g[0][1] * k) * (1.f - a) + (g[1][0] * (1.f - k) + g[1][1] * k) * a + up;
    return p;
  };
  auto across = [&](int what, float up, int lengthways, int sideways, auto&& hit) {
    for (int i = 0; i < lengthways; ++i)
    {
      const float side = -w + 2.f * w * float(i) / float(lengthways - 1);
      if (hit(over(-l, side, up), over(l, side, up), what))
        return true;
    }
    for (int i = 0; i < sideways; ++i)
    {
      const float along = -l + 2.f * l * float(i) / float(sideways - 1);
      if (hit(over(along, -w, up), over(along, w, up), what))
        return true;
    }
    return false;
  };
  const auto stops = [](Vector3 a, Vector3 q, int what) { return ray(a, q, what); };
  r.solid = across(kSolid, 0.55f, 7, 7, stops) || across(kSolid, 1.25f, 3, 3, stops);
  if (r.solid)
    return r;
  const auto someone = [&](Vector3 a, Vector3 q, int) {
    bool car = false, still = false;
    if (!someoneOn(a, q, c, &car, &still))
      return false;
    count(&r, car, still);
    return true;
  };
  across(kBodies, 0.75f, 6, 5, someone);
  return r;
}

std::vector<Spot> curbs(Vector3 around, float from, float upto)
{
  std::vector<Spot> nodes, out;
  auto node = [&](Vector3 probe) {
    Vector3 at{};
    float h = 0.f;
    if (fleet::roadAt(probe, &at, &h) && std::fabs(at.z - around.z) < 25.f &&
        std::none_of(nodes.begin(), nodes.end(), [&](const Spot& n) { return game::dist2d(n.at, at) < 3.f; }))
      nodes.push_back({at, h, 0.f});
  };
  if (from <= 0.f)
    node(around);
  for (float d = std::max(from, 12.f); d < upto; d += 22.f)
    for (int i = 0; i < 8; ++i)
    {
      const float a = float(i) * 0.7853982f;
      node(game::vec(around.x + std::cos(a) * d, around.y + std::sin(a) * d, around.z));
    }
  for (const Spot& n : nodes)
    for (float along : {0.f, 8.f, -8.f, 16.f, -16.f})
      for (int way : {1, -1})
      {
        Spot s;
        s.heading = way > 0 ? n.heading : std::fmod(n.heading + 180.f, 360.f);
        float fx, fy;
        roomrules::axes(s.heading, &fx, &fy);
        // Pulled in to the right-hand curb, facing along the road.
        s.at = game::vec(n.at.x + fy * 3.2f + fx * along, n.at.y - fx * 3.2f + fy * along, n.at.z);
        const float d = game::dist2d(s.at, around);
        if (d < from || d >= upto)
          continue;
        s.at.z = fleet::onGround(s.at).z;
        s.cost = (way > 0 ? 0.f : 0.8f) + std::fabs(along) * 0.01f;
        // On another road's node, or round a bend: a junction.
        Vector3 other{};
        float h = 0.f;
        if (along != 0.f && fleet::roadAt(s.at, &other, &h) && game::dist2d(other, s.at) < 9.f)
        {
          const float turn = std::fabs(std::remainder(h - s.heading, 180.f));
          if (turn > 25.f)
            s.cost += 1.5f;
        }
        out.push_back(s);
      }
  return out;
}

namespace
{
bool findNow(Vector3 around, const Size& z, std::initializer_list<Entity> leaveOut, bool unseen, Spot* out)
{
  g_unknown = 0;
  const double now = core::now();
  g_bad.erase(std::remove_if(g_bad.begin(), g_bad.end(), [&](const Bad& b) { return now > b.until; }), g_bad.end());
  const Crowd c = look(leaveOut);
  const float rings[] = {0.f, 35.f, 70.f, 115.f};
  bool found = false;
  float best = 1e9f;
  int looked = 0, full = 0;
  for (int k = 0; k < 3 && (!found || best > 3.f); ++k)
  {
    std::vector<Spot> spots = curbs(around, rings[k], rings[k + 1]);
    for (Spot& s : spots)
    {
      float x = 0.f, y = 0.f;
      s.cost += game::dist2d(s.at, around) * 0.03f;
      if (unseen && game::screenPos(game::vec(s.at.x, s.at.y, s.at.z + 0.8f), &x, &y))
        s.cost += 5.f;
    }
    std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.cost < b.cost; });
    for (const Spot& s : spots)
    {
      if (s.cost >= best)
        break;
      ++looked;
      const Room r = room(s, z, c, true);
      g_unknown += r.unknown;
      if (!r.empty() || std::any_of(g_bad.begin(), g_bad.end(), [&](const Bad& b) { return game::dist2d(b.at, s.at) < 7.f; }))
      {
        ++full;
        continue;
      }
      best = s.cost, *out = s, found = true;
      break;
    }
  }
  core::log("parking: %s: %d place(s) looked at, %d taken (%d not loaded yet), %d people and cars about, %d more seen by rays",
            found ? core::fmt("%.0f m away", game::dist2d(out->at, around)).c_str() : "no room", looked, full, g_unknown, int(c.all.size()), g_byRay);
  g_byRay = 0;
  return found;
}

// Out of everybody's way: nothing touches it, and it doesn't fall.
void hold(const Vehicle& car, bool on)
{
  ENTITY::FREEZE_ENTITY_POSITION(car, on ? TRUE : FALSE);
  ENTITY::SET_ENTITY_COLLISION(car, on ? FALSE : TRUE, on ? FALSE : TRUE, FALSE);
}

enum class Put
{
  Stands,
  Taken, // someone or something got there first
  Moved  // it didn't stay: the place isn't what it looked like
};

Put setDown(const Vehicle& car, const Spot& s)
{
  hold(car, true);
  game::teleport(car, game::vec(s.at.x, s.at.y, s.at.z + 0.6f));
  game::setHeading(car, s.heading);
  int waits = 0;
  bool loaded = false;
  while (waits < 15 && (!loaded || waits < 3)) // (the game may never say so of a car held like this)
  {
    game::waitFrame(100);
    ++waits;
    if (!game::exists(car))
      return Put::Moved;
    loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(car) != FALSE;
  }
  if (!room(s, sizeOf(game::model(car)), look({car}), true).empty())
    return Put::Taken;
  hold(car, false);
  ENTITY::SET_ENTITY_VELOCITY(car, game::vec(0.f, 0.f, 0.f));
  VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(car, FALSE, 0, FALSE);
  const Vector3 from = game::pos(car);
  float off = 0.f, fast = 0.f;
  for (int i = 0; i < 6 && game::exists(car); ++i)
  {
    game::waitFrame(100);
    const Vector3 at = game::pos(car);
    off = std::max(game::dist2d(at, s.at), std::fabs(at.z - from.z)), fast = game::speed(car);
    if (off > 1.5f || fast > 4.f)
    {
      core::log("parking: the car was flung from (%.1f, %.1f, %.1f): %.1f m off after %d ms, %.0f km/h; %s", s.at.x, s.at.y, s.at.z,
                off, (i + 1) * 100, fast * 3.6f, loaded ? "the ground was loaded" : "the ground wasn't said to be loaded");
      hold(car, true);
      return Put::Moved;
    }
  }
  core::log("parking: the car stands at (%.1f, %.1f, %.1f), %.2f m off, %s after %d ms", s.at.x, s.at.y, s.at.z, off,
            loaded ? "loaded" : "not said to be loaded", waits * 100);
  return game::exists(car) ? Put::Stands : Put::Moved;
}
} // namespace

namespace
{
// An empty car that's kept, from MINE to the nearest free curb. No waiting: it's done or it isn't.
bool aside(const Vehicle& v, const roomrules::Box& mine)
{
  const Vector3 here = game::vec(mine.x, mine.y, mine.z);
  g_bad.push_back({here, core::now() + 60.0}); // (not a curb right beside it)
  Spot s;
  if (!findNow(here, sizeOf(game::model(v)), {v}, false, &s))
    return false;
  game::teleport(v, game::vec(s.at.x, s.at.y, s.at.z + 0.4f));
  game::setHeading(v, s.heading);
  ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0.f, 0.f, 0.f));
  VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);
  core::log("parking: %s stood on the car's spot: moved %.0f m to a curb, somebody keeps it", game::ref(v).c_str(), game::dist2d(here, s.at));
  return true;
}
} // namespace

void clear(const roomrules::Box& mine, std::initializer_list<Entity> leaveOut, bool move)
{
  static std::vector<std::pair<Entity, double>> s_stays; // looked at a moment ago: not again, nor in the log again
  const double now = core::now();
  s_stays.erase(std::remove_if(s_stays.begin(), s_stays.end(), [now](const auto& e) { return now >= e.second; }), s_stays.end());
  for (const Crowd::One& o : look(leaveOut).all)
  {
    if (!o.car || std::fabs(o.box.z - mine.z) > roomrules::kLevel || roomrules::gap(o.box, mine) > 0.25f)
      continue;
    Vehicle v = o.e;
    const bool empty = !game::exists(game::driverOf(v));
    if (!empty || game::kept(v))
    {
      if (std::any_of(s_stays.begin(), s_stays.end(), [&](const auto& e) { return e.first == o.e; }) || (empty && move && aside(v, mine)))
        continue;
      s_stays.push_back({o.e, now + 10.0});
      core::log("parking: %s stands on the car's spot and stays: %s", game::ref(v).c_str(), empty ? "somebody keeps it" : "somebody's in it");
      continue;
    }
    core::log("parking: %s stood on the car's spot: taken away", game::ref(v).c_str());
    game::removeVehicle(v);
  }
}

void clearAround(const roomrules::Box& mine, float metres, std::initializer_list<Entity> leaveOut)
{
  constexpr float kBeside = 2.5f;
  static std::vector<std::pair<Entity, double>> s_moved; // not again and again
  const double now = core::now();
  s_moved.erase(std::remove_if(s_moved.begin(), s_moved.end(), [now](const auto& e) { return now >= e.second; }), s_moved.end());
  int gone = 0;
  for (const Crowd::One& o : look(leaveOut).all)
  {
    if (!o.car || std::fabs(o.box.z - mine.z) > roomrules::kLevel)
      continue;
    const float gap = roomrules::gap(o.box, mine);
    Vehicle v = o.e;
    if (gap > metres || game::exists(game::driverOf(v)))
      continue;
    if (!game::kept(v))
      game::removeVehicle(v), ++gone;
    else if (gap < kBeside && std::none_of(s_moved.begin(), s_moved.end(), [&](const auto& e) { return e.first == o.e; }))
    {
      s_moved.push_back({o.e, now + 60.0});
      aside(v, mine);
    }
  }
  if (gone)
    core::log("parking: %d parked car(s) around the car taken away", gone);
}

bool find(Vector3 around, const Size& z, std::initializer_list<Entity> leaveOut, bool unseen, Spot* out, double arrived)
{
  constexpr double kFills = 2.0, kLists = 4.0, kLoads = 10.0; // seconds after you got here
  if (core::now() - arrived >= kLoads)
    return findNow(around, z, leaveOut, unseen, out);
  // The people and the parked cars come some seconds after the street itself.
  while (core::now() - arrived < kFills ||
         (core::now() - arrived < kLists && game::nearbyPeds(kReach, 4, true).empty() && game::nearbyVehicles(kReach, 4, true).size() < 2))
    game::waitFrame(100);
  for (;;)
  {
    if (findNow(around, z, leaveOut, unseen, out))
      return true;
    if (!g_unknown || core::now() - arrived >= kLoads)
      return false;
    game::waitFrame(400);
  }
}

bool bring(const Vehicle& car, double arrived)
{
  const Size z = sizeOf(game::model(car));
  hold(car, true);
  for (int i = 0; i < 4 && game::exists(car); ++i)
  {
    Spot s;
    if (!find(game::pos(game::me()), z, {car}, false, &s, arrived))
      return false;
    const Put p = setDown(car, s);
    if (p == Put::Stands)
      return true;
    g_bad.push_back({s.at, core::now() + 60.0});
    if (p == Put::Moved)
      return false;
    core::log("parking: someone was there first: another place");
  }
  return false;
}
} // namespace parking
