// People sent somewhere on foot stay on foot (onfoot.h).
#include "onfoot.h"

#include "core.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace onfoot
{
namespace
{
constexpr uint64_t kGoThere = 0x8705C177A43BB734ull;   // TASK_GO_TO_COORD_ANY_MEANS
constexpr uint64_t kGettingIn = 0xA8DDB87144F9D4D4ull; // IS_PED_GETTING_INTO_A_VEHICLE
constexpr float kLeg = 8.f;                            // officers walked up to 11 m like this without a look at a car
constexpr double kOnLegs = 120.0;                      // for this long after they went for one
constexpr int kEnough = 4;                             // times they went for one: this way doesn't work for them

struct Walker
{
  Ped ped;
  Vector3 to{};
  float pace = 1.f;
  bool on = false;
  double until = 0, next = 0, legAt = 0, legsUntil = 0;
  Vector3 leg{};
  int cars = 0;
};
std::vector<Walker> g_walkers;
double g_next = 0;

Walker* find(const Ped& p)
{
  for (Walker& w : g_walkers)
    if (w.ped == p)
      return &w;
  return nullptr;
}

void send(Walker& w, double now)
{
  const Vector3 from = game::pos(w.ped);
  const float d = game::dist2d(from, w.to);
  w.leg = w.to;
  if (now < w.legsUntil && d > kLeg + 1.f)
    w.leg = game::vec(from.x + (w.to.x - from.x) / d * kLeg, from.y + (w.to.y - from.y) / d * kLeg,
                      from.z + (w.to.z - from.z) / d * kLeg);
  w.legAt = now;
  TASK::TASK_GO_TO_COORD_ANY_MEANS(w.ped, w.leg, w.pace, Entity{}, FALSE, 0, -1.0f);
}
} // namespace

bool gettingIn(const Ped& p)
{
  return game::exists(p) && game::has(kGettingIn) && (vh::invoke<uint64_t>(kGettingIn, p) & 0xFF) != 0;
}

bool go(const Ped& p, Vector3 at, float pace)
{
  if (!game::exists(p) || !game::has(kGoThere))
    return false;
  const double now = core::now();
  // (You go where you like, and someone sitting in a car is not on foot.)
  if (p == game::me() || game::inVehicle(p))
  {
    TASK::TASK_GO_TO_COORD_ANY_MEANS(p, at, pace, Entity{}, FALSE, 0, -1.0f);
    return true;
  }
  Walker* w = find(p);
  if (!w)
  {
    g_walkers.push_back({});
    w = &g_walkers.back();
    w->ped = p;
  }
  if (now >= w->legsUntil)
    w->cars = 0;
  else if (w->cars >= kEnough)
    return false;
  w->to = at;
  w->pace = pace;
  w->on = true;
  w->until = now + 15.0 + game::dist2d(game::pos(p), at);
  send(*w, now);
  return true;
}

void forget(const Ped& p)
{
  if (Walker* w = find(p))
    w->on = false;
}

void tick(double now)
{
  if (now < g_next || g_walkers.empty())
    return;
  g_next = now + 0.05;
  for (size_t i = 0; i < g_walkers.size();)
  {
    Walker& w = g_walkers[i];
    if (!game::exists(w.ped) || game::dead(w.ped) || (!w.on && now >= w.legsUntil))
    {
      g_walkers.erase(g_walkers.begin() + long(i));
      continue;
    }
    ++i;
    if (!w.on)
      continue;
    const bool inside = game::inVehicle(w.ped);
    if (inside || gettingIn(w.ped))
    {
      if (now < w.next)
        continue;
      // (Asked nicely the first time; still at it: at once.)
      const bool again = now - w.next < 1.0;
      w.next = now + (inside ? 1.5 : 0.4);
      if (!again || inside)
      {
        ++w.cars;
        core::log("on foot: %s %s to get %.0f m further: stopped, they walk", game::ref(w.ped).c_str(),
                  inside ? "sat down in a car" : "went for a car", game::dist2d(game::pos(w.ped), w.to));
      }
      w.legsUntil = now + kOnLegs;
      if (inside)
        TASK::TASK_LEAVE_ANY_VEHICLE(w.ped, 0, 0);
      else if (again)
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(w.ped, FALSE, FALSE);
      else
        TASK::CLEAR_PED_TASKS(w.ped, FALSE, FALSE);
      w.legAt = 0; // (on their way again as soon as they've let go of it)
      w.until = std::max(w.until, now + 20.0);
      if (w.cars >= kEnough)
        w.on = inside; // (whoever sent them has another way)
      continue;
    }
    const Vector3 at = game::pos(w.ped);
    if (game::dist2d(at, w.to) < 1.2f || now >= w.until)
    {
      w.on = false;
      continue;
    }
    if (now < w.legsUntil && now >= w.next && (w.legAt == 0 || game::dist2d(at, w.leg) < 1.5f || now - w.legAt > 7.0))
      send(w, now);
  }
}

void clear()
{
  g_walkers.clear();
  g_next = 0;
}
} // namespace onfoot
