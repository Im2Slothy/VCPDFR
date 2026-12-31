#include "airone.h"

#include "airlight.h"
#include "airrules.h"
#include "cards.h"
#include "dressing.h"
#include "fleet.h"
#include "history.h"
#include "hooks.h"
#include "hud.h"
#include "jobs.h"
#include "mdt.h"
#include "police.h"
#include "radio.h"
#include "rawmouse.h"
#include "shiftstage.h"

#include <ctime>

namespace airone
{
namespace
{
using namespace airrules;
#include "places.inc"
constexpr uint64_t kControlNormal = 0xACD84A9C13C36472ull, kDisableControl = 0xF863094301664992ull;
constexpr uint32_t kLookLeftRight = 0xA987235Fu, kLookUpDown = 0xD2047988u;
constexpr uint64_t kSeeHeat = 0xC9A1158E603136A2ull, kSeeNight = 0x2F40D851A5AE175Eull; // SET_SEETHROUGH, SET_NIGHTVISION
constexpr int kWorldPeds = 0, kWorldCars = 1;

enum class Phase
{
  Off,
  Boarding, // it's being made, and you're put aboard
  Up,
  Down      // out of it, back where you stood
};
Phase g_phase = Phase::Off;
double g_since = 0, g_nextTask = 0, g_nextSeat = 0, g_last = 0;
int g_gen = 0, g_tries = 0;
bool g_making = false, g_rode = false;
Vehicle g_heli;
Ped g_pilot, g_anchor;
Vector3 g_home{};
Vector3 g_stay{}; // where it circles with nothing to do: over the last job, at first over where you got in
float g_homeHeading = 0.f;
double g_outSince = -1, g_loadedAt = -1;

// The camera
int g_cam = -1;
Lens g_lens;
View g_view = View::Day;
Entity g_lock;
double g_lockGone = 0;
bool g_light = true, g_gameHeat = false, g_gameNight = false, g_help = true;
int g_wheel = 0;
double g_handsAt = 0;
bool g_wheelSeen = false;
WORD g_padWas = 0;
double g_padDown = 0;

// The job at hand
enum class Step
{
  None,    // waiting for one
  Going,   // on the way there
  Looking, // it's somewhere below
  Found,   // you have them: send units in
  Closing, // units on their way in
  Done
};
struct Task
{
  Mission kind = Mission::Runner;
  Step step = Step::None;
  std::string place, plate, who;
  Vector3 at{};
  Ped target;
  Vehicle car;
  bool made = false, making = false, bailed = false, ran = false, sent = false;
  Watch watch;
  double since = 0, stepAt = 0, next = 0, sayAt = 0, hintAt = 0;
  int hints = 0;
  uint64_t seed = 0;
  int blip = 0, area = 0, fails = 0;
  float radius = 95.f;
  std::vector<int> fires;
} g_task;
double g_nextMission = 0;
std::vector<Mission> g_lately;
int g_doneCount = 0;

// The car that goes in for you
struct Ground
{
  Vehicle car;
  Ped crew[2];
  bool making = false, on = false, out = false, cuffed = false, seated = false;
  fleet::Drive drive;
  double since = 0, next = 0, cuffedAt = 0, nearAt = 0;
  int helped = 0;
} g_ground;
struct Leaving
{
  Vehicle car;
  std::vector<Ped> people;
  double since = 0;
};
std::vector<Leaving> g_leaving;

struct Glow // something warm in the picture
{
  Entity e;
  bool car = false, clear = false;
};
std::vector<Glow> g_warm;
double g_nextScan = 0;

mdtcam::V v3(Vector3 v) { return {v.x, v.y, v.z}; }

bool flying() { return game::exists(g_heli) && !game::dead(g_heli) && game::exists(g_pilot) && !game::dead(g_pilot); }
bool aboard() { return game::exists(g_heli) && game::myVehicle() == g_heli; }

void pilot(const char* line) { radio::unit("Air One pilot", line); }

// ---- The picture ----
void views(View v)
{
  const bool heat = v == View::Heat, night = v == View::Night;
  if (g_gameHeat != heat && game::has(kSeeHeat))
    vh::invoke<void>(kSeeHeat, heat ? TRUE : FALSE), g_gameHeat = heat;
  if (g_gameNight != night && game::has(kSeeNight))
    vh::invoke<void>(kSeeNight, night ? TRUE : FALSE), g_gameNight = night;
}

void endCamera()
{
  views(View::Day);
  if (g_cam < 0)
    return;
  CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
  CAM::SET_CAM_ACTIVE(g_cam, FALSE);
  CAM::DESTROY_CAM(g_cam, FALSE);
  g_cam = -1;
  rawmouse::release();
}

Vector3 eye()
{
  const Vector3 h = game::pos(g_heli);
  const V f = ahead(g_lens);
  return game::vec(h.x + f.x * 2.2f, h.y + f.y * 2.2f, h.z - 2.6f);
}

void showCamera()
{
  static const bool s_can = [] {
    for (uint64_t h : {0x15B993B9A8320786ull, 0x9EC7FF3778D6A435ull, 0x611B6219061182BEull, 0xF52878E69C20597Eull, 0x77262BD6D89991A6ull,
                       0x1B6BD1B0CCD7EE98ull, 0x2802AEBAB1981F49ull, 0x3AC92C60BBEA0759ull, 0xE391F2AC5DB3E2CBull, 0xF467A691A6ACDFDFull,
                       0xA7D6A859FDAD2D4Aull, 0x311391AF095691A5ull})
      if (!game::has(h))
        return false;
    return true;
  }();
  if (!s_can)
    return;
  static const bool s_radians = [] {
    const float f = CAM::GET_GAMEPLAY_CAM_FOV();
    return f > 0.f && f < 3.2f;
  }();
  const Vector3 at = eye();
  const V f = ahead(g_lens);
  mdtcam::Pose p;
  p.at = v3(at);
  p.fwd = f;
  p.fov = g_lens.fov;
  const V right = mdtcam::unit(mdtcam::cross(f, V{0.f, 0.f, 1.f}));
  p.up = mdtcam::cross(right, f);
  const V r = mdtcam::angles(p);
  const bool fresh = g_cam < 0;
  if (fresh)
    g_cam = CAM::CREATE_CAMERA(0x019286A9u, FALSE); // DEFAULT_SCRIPTED_CAMERA
  if (g_cam < 0)
    return;
  CAM::SET_CAM_COORD(g_cam, at, FALSE);
  CAM::SET_CAM_ROT(g_cam, game::vec(game::degreesToRot(r.x), game::degreesToRot(r.y), game::degreesToRot(r.z)), 2, FALSE);
  CAM::SET_CAM_FOV(g_cam, s_radians ? g_lens.fov * kRadians : g_lens.fov);
  if (fresh)
  {
    CAM::SET_CAM_ACTIVE(g_cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
  }
}

bool clearTo(const Entity& e, float up)
{
  Vector3 at = game::pos(e);
  at.z += up;
  return !game::solidBetween(eye(), at, 1 | 16, e);
}

// In the picture, and nothing in between. (The line is looked along a few times a second.)
bool inView(const Entity& e)
{
  float x, y;
  Vector3 at = game::pos(e);
  if (!game::exists(e) || !game::screenPos(at, &x, &y))
    return false;
  static Entity s_of;
  static double s_at = 0;
  static bool s_clear = false;
  const double now = core::now();
  if (s_of != e || now - s_at > 0.25)
    s_of = e, s_at = now, s_clear = clearTo(e, 0.4f) || clearTo(e, 1.4f);
  return sees(offCentre(x, y, aspect()), s_clear, game::dist(eye(), at), g_lens);
}

void scan(double now)
{
  if (now < g_nextScan)
    return;
  g_nextScan = now + 0.35;
  g_warm.clear();
  static const auto fn = vicehook<int (*)(int, const Vector3*, float, Entity*, int)>("worldGetNear");
  if (!fn)
    return;
  // What the camera looks at on the ground
  const Vector3 e = eye();
  const V f = ahead(g_lens);
  float ground = g_task.at.z ? g_task.at.z : e.z - 80.f;
  const float reach = f.z < -0.05f ? std::min(420.f, (ground - e.z) / f.z) : 300.f;
  const Vector3 at = game::vec(e.x + f.x * reach, e.y + f.y * reach, e.z + f.z * reach);
  static Entity got[256];
  for (int kind : {kWorldPeds, kWorldCars})
  {
    const int n = std::min(fn(kind, &at, 120.f, got, 256), 256);
    int taken = 0;
    for (int i = 0; i < n && taken < 40; ++i)
    {
      const Entity x = got[i];
      float sx, sy;
      if (!game::exists(x) || x == g_heli || x == g_pilot || x == g_anchor || x == game::me() || !game::screenPos(game::pos(x), &sx, &sy))
        continue;
      Glow w;
      w.e = x, w.car = kind == kWorldCars;
      if (!w.car && game::inVehicle(Ped(x)))
        continue;
      w.clear = clearTo(x, 0.6f);
      g_warm.push_back(w);
      ++taken;
    }
  }
}

// ---- Flying ----
void hold(Vector3 at, float radius, float height, double now)
{
  // The pilot follows somebody: out of sight on the ground where you want it, moved along as you go.
  const Vector3 h = game::pos(g_heli);
  const float d = game::dist2d(h, at);
  Vector3 to = at;
  if (d > 260.f)
    to = game::vec(h.x + (at.x - h.x) / d * 260.f, h.y + (at.y - h.y) / d * 260.f, at.z);
  if (game::exists(g_anchor))
    game::teleport(g_anchor, to);
  if (now < g_nextTask)
    return;
  g_nextTask = now + 2.5;
  const V o = d > 200.f ? V{0.f, 0.f, height + 15.f} : orbit(now, radius, height);
  if (game::exists(g_anchor))
    TASK::TASK_HELI_CHASE(g_pilot, g_anchor, game::vec(o.x, o.y, o.z));
}

void flyTick(double now)
{
  if (!flying())
    return;
  Vector3 at = g_stay;
  float radius = 60.f, height = 85.f;
  bool over = false; // right over the one the call is about
  const Entity on = game::exists(g_task.target) ? (game::inVehicle(g_task.target) ? Entity(game::vehicleOf(g_task.target)) : Entity(g_task.target)) : Entity(g_task.car);
  if (g_task.step != Step::None)
  {
    at = g_task.at;
    const bool known = g_task.step >= Step::Found || g_task.kind == Mission::Chase;
    if (known && game::exists(on))
    {
      at = game::pos(on);
      radius = g_task.kind == Mission::Chase && !g_task.bailed ? 30.f : 48.f, height = 75.f;
      over = true;
    }
  }
  // What you've locked the camera on is what it circles. (Not on the way to a call, and not far away from one.)
  if (!over && g_task.step != Step::Going && g_lock.valid() && game::exists(g_lock) && (g_task.step == Step::None || game::dist2d(game::pos(g_lock), g_task.at) < 260.f))
  {
    at = game::pos(g_lock), radius = 48.f, height = 75.f;
    if (g_task.step == Step::None)
      g_stay = at;
  }
  hold(at, radius, height, now);
}

// ---- What there is to do ----
void dropTarget(Task& t)
{
  game::blipRemove(t.blip);
  game::blipRemove(t.area);
  if (t.target.valid())
  {
    game::unclaim(t.target);
    if (game::exists(t.target))
    {
      if (t.kind == Mission::Chase || t.kind == Mission::Stolen)
      {
        if (game::inVehicle(t.target) && game::exists(t.car))
          game::driveWander(t.target, t.car, 13.f, game::drive::kNormal);
        game::release(t.target);
      }
      else
      {
        Ped p = t.target;
        if (game::inSight(p) || !game::removePed(p))
          game::ignoreWorld(t.target, false), game::wander(t.target), game::release(t.target);
      }
    }
  }
  if (t.car.valid())
  {
    game::unclaim(t.car);
    if (game::exists(t.car))
      game::release(t.car);
  }
  if (!t.fires.empty() && fire::burning())
    fire::extinguish();
}

void groundLeaves()
{
  if (!g_ground.car.valid() && !g_ground.crew[0].valid())
  {
    g_ground = Ground{};
    return;
  }
  Leaving l;
  l.car = g_ground.car;
  l.since = core::now();
  for (const Ped& p : g_ground.crew)
    if (p.valid())
      l.people.push_back(p);
  if (g_ground.seated && g_task.target.valid())
    l.people.push_back(g_task.target), g_task.target = Ped{};
  for (size_t i = 0; i < l.people.size(); ++i)
    if (game::exists(l.people[i]) && game::exists(l.car) && !game::inVehicle(l.people[i]))
      game::enterVehicle(l.people[i], l.car, i == 0 ? -1 : i == 1 ? 0 : 1, 1.5f);
  g_leaving.push_back(l);
  g_ground = Ground{};
}

void leavingTick(double now)
{
  static double s_next = 0;
  if (now < s_next)
    return;
  s_next = now + 1.0;
  for (size_t i = 0; i < g_leaving.size();)
  {
    Leaving& l = g_leaving[i];
    const bool far_ = !game::exists(l.car) || game::distTo(l.car) > 260.f || !game::inSight(l.car);
    if (now - l.since > 9.0 && now - l.since < 10.5 && !l.people.empty() && game::exists(l.people[0]) && game::exists(l.car))
    {
      for (size_t n = 0; n < l.people.size(); ++n)
        if (game::exists(l.people[n]) && !game::inVehicle(l.people[n]))
          game::seatIn(l.people[n], l.car, n == 0 ? -1 : n == 1 ? 0 : 1);
      game::siren(l.car, false);
      game::driveWander(l.people[0], l.car, 14.f, game::drive::kNormal);
    }
    if ((now - l.since > 25.0 && far_) || now - l.since > 90.0)
    {
      for (Ped p : l.people)
      {
        game::unclaim(p);
        if (game::exists(p) && !game::removePed(p))
          game::release(p);
      }
      game::unclaim(l.car);
      Vehicle car = l.car;
      if (game::exists(car) && !game::removeVehicle(car))
        game::release(car);
      g_leaving.erase(g_leaving.begin() + std::ptrdiff_t(i));
      continue;
    }
    ++i;
  }
}

void done(bool well, const std::string& line, double now)
{
  core::log("air one: %s is over: %s (%s)", title(g_task.kind), well ? "done" : "lost", line.c_str());
  ui::toast(well ? "Good work up there" : "Lost them", {line}, 9.0);
  if (well)
  {
    static const int kPoints[] = {20, 15, 14, 16, 15, 12};
    jobs::reward(jobrules::Job::Air, kPoints[int(g_task.kind)], title(g_task.kind));
    career::assisted("the units on the ground");
    ++g_doneCount;
    const std::string where = radio::district(g_task.at);
    if (g_task.kind == Mission::Missing)
      history::add(historyrules::Kind::Found, g_task.who, "", where);
    else if (g_task.kind == Mission::Fire)
      history::add(historyrules::Kind::Fire, "", "", where);
    else if (g_task.kind == Mission::Chase)
      history::add(historyrules::Kind::Chase, g_task.who, "", where);
    else
      history::add(historyrules::Kind::Air, g_task.who, "", where);
  }
  else if (g_task.kind == Mission::Chase)
    history::add(historyrules::Kind::Escape, g_task.who, "", radio::district(g_task.at));
  if (g_task.step >= Step::Looking)
    g_stay = g_task.at;
  groundLeaves();
  dropTarget(g_task);
  g_task = Task{};
  g_lock = Entity{};
  g_nextMission = now + core::randFloat(22.f, 45.f);
}

void begin(double now)
{
  Task t;
  t.seed = uint64_t(std::time(nullptr)) * 2654435761ull + uint64_t(core::randInt(1, 1 << 30));
  t.kind = next(g_lately, t.seed >> 7);
  // Somewhere named, not too far: parks for the lost and the smoke.
  const Vector3 here = game::pos(g_heli);
  std::vector<int> fits;
  for (float reach : {1300.f, 2600.f})
    if (fits.empty())
      for (int i = 0; i < int(std::size(kPlaces)); ++i)
      {
        const Place& p = kPlaces[i];
        const float d = game::dist2d(here, game::vec(p.x, p.y, p.z));
        const bool park = p.kind == PlaceKind::Park || p.kind == PlaceKind::Venue || p.kind == PlaceKind::Home;
        if (d > 220.f && d < reach && ((t.kind != Mission::Missing && t.kind != Mission::Fire) || park || reach > 2000.f))
          fits.push_back(i);
      }
  if (fits.empty())
  {
    g_nextMission = now + 20.0;
    return;
  }
  const Place& p = kPlaces[fits[size_t(core::randInt(0, int(fits.size()) - 1))]];
  t.place = p.name, t.at = game::vec(p.x, p.y, p.z);
  t.step = Step::Going;
  t.since = t.stepAt = now;
  g_task = t;
  g_lately.push_back(t.kind);
  g_task.area = game::blipArea(t.at, t.radius);
  g_task.blip = game::blipAdd(t.at, "blip_style_objective_minor", nullptr);
  static const char* const kCalls[] = {
      "Air One, units are behind a car near %s and losing it. Can you take over?",
      "Air One, a suspect ran from officers near %s and is hiding somewhere around there. Have a look with the heat camera.",
      "Air One, an elderly person is missing, last seen near %s. Family says they get confused. Can you search from above?",
      "Air One, a stolen car was seen near %s. We only have the plate.",
      "Air One, a pilot reports somebody with a green laser near %s. See if you can find where it comes from.",
      "Air One, a caller smells smoke near %s but can't see anything. Can you check?"};
  radio::say(core::fmt(kCalls[int(t.kind)], p.name), true);
  core::log("air one: %s near %s, %.0f m off", title(t.kind), p.name, game::dist2d(here, t.at));
}

bool still(int gen) { return gen == g_gen && g_phase == Phase::Up; }

persona::Override somebody(Task& t, bool old)
{
  static const char* const kMen[] = {"Marcus", "Dale", "Ruben", "Curtis", "Tyrell", "Javier", "Wade", "Hector"};
  static const char* const kWomen[] = {"Denise", "Carla", "Yolanda", "Misty", "Rosa", "Tanya", "Brenda", "Lucinda"};
  static const char* const kLasts[] = {"Fuller", "Ortega", "Pruitt", "Salas", "Whitlock", "Barrera", "Nolan", "Crews", "Mena", "Hatcher"};
  persona::Override o;
  const bool woman = (t.seed >> 3) & 1;
  o.first = woman ? kWomen[(t.seed >> 9) % 8] : kMen[(t.seed >> 9) % 8];
  o.last = kLasts[(t.seed >> 14) % 10];
  o.age = old ? 71 + int((t.seed >> 5) % 15) : 19 + int((t.seed >> 5) % 25);
  o.noWarrant = true;
  t.who = o.first + " " + o.last;
  return o;
}

void buildOne(int gen)
{
  if (!still(gen))
    return;
  Task& t = g_task;
  const Mission kind = t.kind;
  const bool woman = (t.seed >> 3) & 1, old = kind == Mission::Missing;
  Vector3 spot{};
  bool ok = false;
  for (int i = 0; i < 12 && !ok; ++i)
  {
    const float a = core::randFloat(0.f, 6.2831853f), r = core::randFloat(20.f, t.radius - 15.f);
    ok = fleet::footSpot(game::vec(t.at.x + std::cos(a) * r, t.at.y + std::sin(a) * r, t.at.z), &spot) && game::dist2d(spot, t.at) < t.radius + 10.f;
  }
  const char* model = old ? (woman ? "a_f_o_aa_genpopretireecasual_mixed_mixed_mid_00" : "a_m_o_aa_genpopretireecasual_mixed_mixed_mid_00")
                          : (woman ? "a_f_y_aa_streetwear_casual_mixed_mid_00" : "a_m_y_aa_streetwear_casual_mixed_mid_00");
  Ped p;
  if (ok)
    p = dressing::make(game::modelKey(model), spot, core::randFloat(0.f, 359.f), dressing::Notes{}, [gen] { return still(gen); });
  if (!still(gen) || g_task.kind != kind)
  {
    if (game::exists(p))
      game::unclaim(p), game::removePed(p);
    return;
  }
  g_task.making = false;
  if (!game::exists(p))
  {
    if (++g_task.fails >= 4)
      g_nextMission = core::now() + 15.0, dropTarget(g_task), g_task = Task{};
    return;
  }
  persona::setOverride(p, somebody(g_task, old));
  persona::identify(p);
  g_task.target = p, g_task.made = true;
  if (old)
    game::wander(p);
  else if (kind == Mission::Runner && game::has(0x716F71EAC14E0161ull))
    TASK::TASK_COWER(p, -1, Entity{}, 0);
  core::log("air one: %s is down there, %.0f m from the middle", g_task.who.c_str(), game::dist2d(spot, g_task.at));
}

// A car of the street's, with its driver.
bool takeCar(bool moving)
{
  static const auto fn = vicehook<int (*)(int, const Vector3*, float, Entity*, int)>("worldGetNear");
  static Entity got[128];
  const int n = fn ? std::min(fn(kWorldCars, &g_task.at, 170.f, got, 128), 128) : 0;
  std::vector<Vehicle> fits;
  for (int i = 0; i < n; ++i)
  {
    const Vehicle v = Vehicle(got[i]);
    if (!game::exists(v) || v == g_heli || game::claimed(v) || fleet::madeHere(v) || game::dead(v))
      continue;
    const Ped d = game::driverOf(v);
    if (!d.valid() || !game::exists(d) || game::claimed(d) || game::isCop(d) || game::storyPed(d) || contacts::known(d) || (moving && game::speed(v) < 2.f))
      continue;
    fits.push_back(v);
  }
  if (fits.empty())
    return false;
  g_task.car = fits[size_t(core::randInt(0, int(fits.size()) - 1))];
  g_task.target = game::driverOf(g_task.car);
  for (const Entity& e : {Entity(g_task.car), Entity(g_task.target)})
    game::keep(e), game::claim(e);
  persona::Override o = somebody(g_task, false);
  if (!persona::male(g_task.target) != (((g_task.seed >> 3) & 1) != 0))
    g_task.seed ^= 8, o = somebody(g_task, false);
  persona::setOverride(g_task.target, o);
  g_task.plate = contacts::plateOf(g_task.car);
  g_task.made = true;
  return true;
}

void step(Step s, double now)
{
  g_task.step = s;
  g_task.stepAt = now;
}

// ---- The units on the ground ----
void buildGround(int gen)
{
  const Entity on = g_task.target.valid() ? Entity(g_task.target) : Entity(g_task.car);
  const Vector3 at = game::exists(on) ? game::pos(on) : g_task.at;
  Vector3 spot{};
  float h = 0.f;
  Ground g;
  if (still(gen) && (fleet::awaySpot(at, 110.f, 240.f, 90.f, &spot, &h) || fleet::roadNear(at, 160.f, &spot, &h)))
  {
    const std::string code = duty::departmentCode(), key = duty::departmentKey();
    g.car = fleet::spawnVehicle(fleet::forDepartment(key, code, duty::department().find("Sheriff") != std::string::npos), spot, h, key, code);
    if (game::exists(g.car))
    {
      game::keep(g.car), game::claim(g.car);
      fleet::holdUntilBuilt(g.car);
      for (int i = 0; i < 2 && still(gen); ++i)
      {
        g.crew[i] = fleet::spawnPed(duty::streetOfficers(code, i == 1), game::vec(spot.x, spot.y, spot.z + 1.f), h);
        if (game::exists(g.crew[i]))
        {
          game::keep(g.crew[i]), game::claim(g.crew[i]), game::ignoreWorld(g.crew[i], true);
          game::seatIn(g.crew[i], g.car, i - 1);
        }
      }
    }
  }
  if (!still(gen))
  {
    for (Ped p : g.crew)
      if (game::exists(p))
        game::unclaim(p), game::removePed(p);
    if (game::exists(g.car))
      game::unclaim(g.car), game::removeVehicle(g.car);
    return;
  }
  g.since = g.nearAt = core::now();
  g.on = game::exists(g.car) && game::exists(g.crew[0]);
  g_ground = g;
  core::log("air one: a unit on the ground: %s", g.on ? core::fmt("%.0f m from them", game::dist2d(spot, at)).c_str() : "couldn't be made");
}

void sendIn(double now)
{
  if (g_task.sent)
    return;
  g_task.sent = true;
  if (g_task.kind == Mission::Fire)
  {
    radio::call("send an engine to my position. I can see it from here.", nullptr);
    radio::later(4.0, [] { radio::unit("Engine 4", "Engine 4, on the way. Keep your light on it for us."); });
    step(Step::Closing, now);
    return;
  }
  radio::call(g_task.kind == Mission::Missing ? "we've found them. Send a unit to walk them home." : "I have them. Units, move in where my light is.", nullptr);
  radio::later(3.5, [] { radio::unit("2 Adam 7", "Copy, Air One. Moving in."); });
  if (!g_ground.on && !g_ground.making)
  {
    g_ground.making = true;
    const int gen = g_gen;
    fleet::inBackground([gen] { buildGround(gen); });
  }
  if (g_task.step != Step::Closing)
    step(Step::Closing, now);
}

// TRUE: they're in the car, or being helped into it.
bool groundTick(double now)
{
  Ground& g = g_ground;
  const Ped t = g_task.target;
  if (!g.on || !game::exists(t) || now < g.next)
    return false;
  g.next = now + 0.8;
  if (!game::exists(g.car) || !game::exists(g.crew[0]) || game::dead(g.crew[0]))
  {
    const int gen = g_gen;
    groundLeaves();
    g_ground.making = true;
    fleet::inBackground([gen] { buildGround(gen); });
    return false;
  }
  const Vector3 at = game::pos(t);
  if (g.cuffed)
  {
    if (!g.seated && (game::inVehicle(t) || now - g.cuffedAt > 11.0))
    {
      if (!game::inVehicle(t))
        game::seatIn(t, g.car, 1);
      g.seated = true;
    }
    return g.seated;
  }
  float best = 1e9f;
  for (const Ped& o : g.crew)
    if (game::exists(o) && !game::dead(o))
      best = std::min(best, game::dist(game::pos(o), at));
  if (!g.out)
  {
    if (fleet::held(g.car))
      return false;
    const float d = game::dist2d(game::pos(g.car), at);
    if (d > 60.f && now - g.nearAt > 40.0 && g.helped < 3)
    {
      ++g.helped, g.nearAt = now;
      fleet::bringClose(g.car, at);
      g.drive.reset();
    }
    const bool stillDriving = g_task.kind == Mission::Chase && !g_task.bailed;
    if (!stillDriving && (d < 24.f || (d < 45.f && game::speed(g.car) < 0.6f && now - g.since > 12.0)))
    {
      g.out = true;
      game::haltVehicle(g.car, g.crew[0]);
      fleet::lightsOnly(g.car);
      for (const Ped& o : g.crew)
        if (game::exists(o))
          game::leaveVehicle(o);
      g.nearAt = now;
      return false;
    }
    game::siren(g.car, true);
    if (stillDriving)
    {
      static double s_task = 0;
      if (now >= s_task)
        s_task = now + 7.0, game::driveChase(g.crew[0], g.car, t);
    }
    else
      g.drive.steer(g.crew[0], g.car, at, d > 90.f ? 24.f : 12.f, game::drive::kRushed, 9.f, now);
    return false;
  }
  // On foot. Some run once more when they hear them.
  if (best < 24.f && !g_task.ran && g_task.kind != Mission::Missing && !game::inVehicle(t))
  {
    g_task.ran = true;
    if ((g_task.seed >> 20) % 100 < 55)
    {
      radio::unit("2 Adam 7", "They're running! Air One, where are they going?");
      game::clearTasks(t, false);
      const Vector3 o = game::pos(g.crew[0]);
      const float d = std::max(1.f, game::dist2d(at, o));
      Vector3 to = game::vec(at.x + (at.x - o.x) / d * 70.f, at.y + (at.y - o.y) / d * 70.f, at.z);
      fleet::footSpot(to, &to);
      game::runTo(t, to);
      g_task.next = now + 13.0;
    }
    else
      g_task.next = now;
  }
  if (g_task.ran && g_task.next > 0 && now >= g_task.next)
  {
    g_task.next = 0;
    game::clearTasks(t, false);
    if (game::exists(g.crew[0]))
      game::handsUp(t, g.crew[0], 30000);
  }
  if (best < 2.6f || (best < 14.f && now - g.nearAt > 45.0) || now - g.nearAt > 80.0)
  {
    g.cuffed = true, g.cuffedAt = now;
    game::clearTasks(t, false);
    if (g_task.kind != Mission::Missing)
      game::cuff(t), game::showCuffs(t, true);
    radio::unit("2 Adam 7", g_task.kind == Mission::Missing ? "We're with them. They're okay, just cold." : "One in custody. Nice eyes, Air One.");
    game::enterVehicle(t, g.car, 1, 1.f);
    return false;
  }
  for (const Ped& o : g.crew)
    if (game::exists(o) && !game::dead(o) && !game::inVehicle(o))
    {
      if (best > 9.f)
        game::runTo(o, at);
      else
        game::moveTo(o, at, 2.f);
    }
  return false;
}

// ---- Each job ----
// Nothing found for a while: the pilot helps, first with the camera, then with where to look.
void hint(Vector3 at, bool seen, double now)
{
  Task& t = g_task;
  if (seen)
    t.hintAt = std::max(t.hintAt, now + 8.0);
  if (t.hintAt <= 0)
    t.hintAt = now + 25.0;
  if (now < t.hintAt || ui::isOpen())
    return;
  t.hintAt = now + 22.0;
  if (t.hints++ == 0 && g_view != View::Heat && t.kind != Mission::Laser)
    return pilot("Nothing yet? Switch to the heat camera. Anything warm shows up white.");
  static const char* const kSay[] = {"Look a bit further ahead of the camera.", "Try more to the left.", "Try more to the right.", "Turn the camera around. They could be behind us.",
                                     "Point the camera further down. Almost right below us."};
  pilot(kSay[int(whichWay(v3(eye()), g_lens, v3(at)))]);
}

void taskTick(double now, float dt)
{
  Task& t = g_task;
  if (t.step == Step::None)
  {
    if (g_nextMission == 0)
      g_nextMission = now + 12.0;
    if (now >= g_nextMission && !ui::isOpen())
      begin(now);
    return;
  }
  const float away = game::dist2d(game::pos(g_heli), t.at);
  if (t.step == Step::Going)
  {
    if (away > 190.f && now - t.stepAt < 120.0)
      return;
    if (now >= t.next && !t.made && !t.making)
    {
      t.next = now + 3.0;
      if (t.kind == Mission::Chase || t.kind == Mission::Stolen)
      {
        if (!takeCar(t.kind == Mission::Chase) && ++t.fails > 5)
        {
          core::log("air one: no car to use around %s", t.place.c_str());
          t.kind = Mission::Runner, t.fails = 0;
          radio::say("Air One, the car is found empty. The driver ran and is hiding close by.", true);
        }
      }
      else if (t.kind == Mission::Fire)
      {
        Vector3 spot = t.at;
        const float a = core::randFloat(0.f, 6.2831853f);
        fleet::footSpot(game::vec(t.at.x + std::cos(a) * 55.f, t.at.y + std::sin(a) * 55.f, t.at.z), &spot);
        fire::ignite(spot, Vehicle{});
        t.at = spot, t.made = true;
        t.fires.push_back(1);
      }
      else
      {
        t.making = true;
        const int gen = g_gen;
        fleet::inBackground([gen] { buildOne(gen); });
      }
    }
    if (!t.made)
      return;
    step(Step::Looking, now);
    switch (t.kind)
    {
    case Mission::Chase:
      game::driveFlee(t.target, t.car, g_anchor, 30.f);
      game::driveWander(t.target, t.car, 27.f, game::drive::kReckless);
      g_lock = t.car, g_lockGone = 0;
      game::blipRemove(t.area);
      pilot("There it is, right below us. Keep the camera on it.");
      break;
    case Mission::Runner: pilot("We're over it. They're down there somewhere. Try the heat camera."); break;
    case Mission::Missing: pilot("This is the area. Look for somebody walking alone."); break;
    case Mission::Stolen:
      pilot("We're there. Zoom in on the cars and read the plates.");
      ui::toast("Look for the plate " + t.plate, {"Zoom in on a car near the middle of the picture and its plate can be read."}, 12.0);
      break;
    case Mission::Laser: pilot("Whoa, that's in my eyes! Follow the beam down."); break;
    case Mission::Fire: pilot("I can smell it from here. The heat camera will show it."); break;
    default: break;
    }
    return;
  }
  if (t.kind == Mission::Fire)
  {
    if (t.step == Step::Looking)
    {
      float x, y;
      t.watch.step(game::screenPos(t.at, &x, &y) && offCentre(x, y, aspect()) < 0.45f, dt);
      if (t.watch.held > kFound)
      {
        step(Step::Found, now);
        game::blipRemove(t.area);
        pilot("Got it. Call it in.");
      }
      else if (hint(t.at, t.watch.held > 0.f, now); now - t.stepAt > 200.0)
        done(false, "It burned itself out before anybody got there.", now);
    }
    else if (t.step == Step::Closing && now - t.stepAt > 26.0)
      done(true, "The engine got there in time. It's out.", now);
    return;
  }
  // Somebody, or a car
  if (!game::exists(t.target) || (!t.bailed && t.car.valid() && !game::exists(t.car)))
    return done(false, "They're gone. Units on the ground lost them too.", now);
  if (game::dead(t.target))
    return done(false, "It ended badly down there. Medics are on the way.", now);
  const bool driving = t.car.valid() && game::inVehicle(t.target);
  const Entity on = driving ? Entity(t.car) : Entity(t.target);
  const bool seen = inView(on);
  float x = 0, y = 0;
  const bool onScreen = game::screenPos(game::pos(on), &x, &y);
  const float off = onScreen ? offCentre(x, y, aspect()) : 9.f;
  switch (t.step)
  {
  case Step::Looking:
    if (t.kind == Mission::Chase)
    {
      t.watch.step(seen, dt);
      t.at = game::pos(on);
      game::blipMove(t.blip, t.at);
      if (now >= t.next)
      {
        t.next = now + 9.0;
        if (!t.bailed)
          game::driveWander(t.target, t.car, core::randFloat(24.f, 32.f), game::drive::kReckless);
      }
      if (now >= t.sayAt && seen && !t.bailed)
      {
        t.sayAt = now + core::randFloat(14.f, 20.f);
        radio::call(core::fmt("I still have it, going %s in %s, %s.", radio::headingWord(game::heading(t.car)), radio::district(t.at).c_str(), core::speed(game::speed(t.car)).c_str()), nullptr);
      }
      if (!g_ground.on && !g_ground.making && now - t.stepAt > 5.0)
      {
        g_ground.making = true;
        const int gen = g_gen;
        fleet::inBackground([gen] { buildGround(gen); });
      }
      groundTick(now);
      if (t.watch.gone > kLost)
        return done(false, t.who + " got away. Out of the picture for too long.", now);
      if (!t.bailed && t.watch.held > chaseFor(t.seed))
      {
        t.bailed = true;
        game::haltVehicle(t.car, t.target);
        pilot("They're stopping. Watch the doors!");
        t.next = now + 2.0;
      }
      if (t.bailed && driving && now >= t.next - 7.0)
        game::leaveVehicle(t.target);
      if (t.bailed && !driving)
      {
        const Vector3 p = game::pos(t.target);
        const float a = core::randFloat(0.f, 6.2831853f);
        Vector3 to = game::vec(p.x + std::cos(a) * 65.f, p.y + std::sin(a) * 65.f, p.z);
        fleet::footSpot(to, &to);
        game::ignoreWorld(t.target, true);
        game::runTo(t.target, to);
        g_lock = t.target, g_lockGone = 0;
        t.watch = Watch{};
        step(Step::Found, now);
        core::notify("They're out and running. Stay on them and send units in.");
      }
      return;
    }
    if (t.kind == Mission::Stolen)
    {
      if (seen && reads(off, game::dist(eye(), game::pos(on)), g_lens))
        t.watch.step(true, dt);
      if (t.watch.held > kFound)
      {
        step(Step::Found, now);
        g_lock = t.car, g_lockGone = 0;
        game::blipRemove(t.area);
        pilot("That's our plate. Send them.");
      }
      else if (game::dist2d(game::pos(t.car), t.at) > 240.f)
        t.at = game::pos(t.car);
      if (now >= t.next && t.step == Step::Looking)
        t.next = now + 15.0, game::driveWander(t.target, t.car, 9.f, game::drive::kNormal); // (slowly round the block)
    }
    else
    {
      if (t.kind == Mission::Laser && now >= t.next)
        t.next = now + 6.0, game::standStill(t.target, 8000);
      t.watch.step(seen && off < (g_view == View::Heat ? 0.3f : 0.2f), dt);
      if (!seen)
        t.watch.held = std::max(0.f, t.watch.held - dt);
      hint(game::pos(on), seen, now);
      if (t.watch.held > kFound)
      {
        step(Step::Found, now);
        g_lock = t.target, g_lockGone = 0;
        game::blipRemove(t.area);
        pilot(t.kind == Mission::Missing ? "That could be them. Send somebody over." : "There! Got them. Call the units in.");
      }
    }
    if (now - t.stepAt > 300.0 && t.step == Step::Looking)
      done(false, "Fuel is getting low and there's nothing to see. Another unit takes the search.", now);
    return;
  case Step::Found:
  case Step::Closing:
  {
    t.at = game::pos(on);
    game::blipMove(t.blip, t.at);
    t.watch.step(seen, dt);
    if (t.watch.gone > kLost && !g_ground.cuffed)
      return done(false, (t.who.empty() ? std::string("They") : t.who) + " slipped away while nobody was looking.", now);
    if (t.kind == Mission::Stolen && t.step == Step::Closing && driving && g_ground.on && !fleet::held(g_ground.car) &&
        game::dist2d(game::pos(g_ground.car), t.at) < 45.f)
    {
      game::haltVehicle(t.car, t.target);
      game::ignoreWorld(t.target, true);
      if (game::speed(t.car) < 0.8f)
        game::leaveVehicle(t.target);
    }
    if (t.sent && groundTick(now))
    {
      const Ped p = t.target;
      if (t.kind != Mission::Missing)
      {
        static const char* const kCharge[] = {"Fleeing and eluding", "Resisting arrest", "", "Grand theft auto", "Pointing a laser at an aircraft", ""};
        persona::conduct(p).extra.push_back(kCharge[int(t.kind)]);
        transport::book(p, "Air One's units");
      }
      return done(true,
                  t.kind == Mission::Missing  ? t.who + " is on the way home. The family is waiting at the door."
                  : t.kind == Mission::Laser  ? t.who + " has some explaining to do. The laser is in an evidence bag."
                  : t.kind == Mission::Stolen ? t.who + " is in custody and the car goes back to its owner."
                                              : t.who + " is in custody. You never lost sight of them.",
                  now);
    }
    if (t.step == Step::Closing && !g_ground.on && !g_ground.making && now - g_ground.since > 8.0 && t.fails < 12)
    {
      ++t.fails; // (no room for a car there a moment ago)
      g_ground.making = true;
      const int gen = g_gen;
      fleet::inBackground([gen] { buildGround(gen); });
    }
    if (t.step == Step::Closing && !g_ground.making && now - t.stepAt > 240.0)
      done(false, "The units couldn't get to them.", now);
    return;
  }
  default: return;
  }
}

// ---- What your hands do ----
void keepFromGame()
{
  blockGameInput(VH_BLOCK_KEYBOARD | VH_BLOCK_MOUSE);
  if (!game::has(kDisableControl))
    return;
  static const std::vector<uint32_t> kKept = [] {
    std::vector<uint32_t> v;
    for (const char* n : {"INPUT_ATTACK", "INPUT_ENTER", "INPUT_JUMP", "INPUT_SPRINT", "INPUT_COVER", "INPUT_RELOAD", "INPUT_CONTEXT", "INPUT_NEXT_CAMERA",
                          "INPUT_SWITCH_CHARACTER", "INPUT_PHONE", "INPUT_AIM", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_HANDBRAKE",
                          "INPUT_VEH_HORN", "INPUT_VEH_EXIT", "INPUT_VEH_CAR_AIM", "INPUT_VEH_HEADLIGHT"})
      v.push_back(core::joaat(n));
    v.push_back(kLookLeftRight), v.push_back(kLookUpDown);
    return v;
  }();
  for (uint32_t c : kKept)
    vh::invoke<void>(kDisableControl, int32_t(0), c, TRUE);
}

void lockOn(double now)
{
  if (g_lock.valid())
  {
    g_lock = Entity{};
    radio::sfx(radio::Sfx::Back);
    return;
  }
  float best = 0.35f;
  for (const Glow& w : g_warm)
  {
    float x, y;
    if (!w.clear || !game::exists(w.e) || !game::screenPos(game::pos(w.e), &x, &y))
      continue;
    const float d = offCentre(x, y, aspect());
    if (d < best)
      best = d, g_lock = w.e;
  }
  g_lockGone = now;
  radio::sfx(g_lock.valid() ? radio::Sfx::Select : radio::Sfx::Back);
}

void goDown(double now)
{
  if (g_task.step != Step::None)
  {
    groundLeaves();
    dropTarget(g_task);
    g_task = Task{};
  }
  endCamera();
  airlight::off();
  ++g_gen, g_making = false; // (one still being made is taken away by its maker)
  g_phase = Phase::Down;
  g_since = now;
  g_outSince = g_loadedAt = -1;
  g_nextTask = 0;
  g_lock = Entity{};
  core::log("air one: going down, %d jobs done", g_doneCount);
}

void hands(double now, float dt)
{
  if (ui::isOpen())
    return;
  // The mouse: its own moves where they can be read (the game's camera then stays still), else what the game makes of it.
  float x = 0.f, y = 0.f;
  int dx = 0, dy = 0;
  if (rawmouse::hold())
    rawmouse::moved(&dx, &dy);
  if (now - g_handsAt > 0.5)
    dx = dy = 0; // (moved while the menu was open)
  g_handsAt = now;
  if (game::has(kControlNormal))
  {
    const float a = vh::invoke<float>(kControlNormal, int32_t(0), kLookLeftRight), b = vh::invoke<float>(kControlNormal, int32_t(0), kLookUpDown);
    x = std::isfinite(a) ? a : 0.f, y = std::isfinite(b) ? b : 0.f;
  }
  static bool s_was[256] = {};
  auto key = [&](int vk) {
    const bool down = input::keyHeld(vk) || (GetAsyncKeyState(vk) & 0x8000) != 0, now_ = down && game::gameFocused();
    const bool hit = now_ && !s_was[vk & 255];
    s_was[vk & 255] = now_;
    return hit;
  };
  bool lock = key('E'), view = key('V'), light = key('L'), send = key('1') || key(VK_RETURN), out = key('F'), help = key('H');
  float notches = 0.f;
  VhMouse m{};
  m.size = sizeof(m);
  if (getMouseState(&m))
  {
    const int w = m.wheel / 120;
    notches = g_wheelSeen ? float(w - g_wheel) : 0.f;
    g_wheel = w, g_wheelSeen = true;
    static bool s_right = false;
    const bool right = (m.buttons & 2) != 0;
    if (right && !s_right)
      lock = true;
    s_right = right;
  }
  VhPad p{};
  if (getPadState(&p))
  {
    const float px = float(p.thumbRX) / 32767.f, py = float(-p.thumbRY) / 32767.f, l = std::sqrt(px * px + py * py);
    if (l > 0.18f)
      x = px * l, y = py * l;
    const WORD hit = WORD(p.buttons & ~g_padWas);
    g_padWas = p.buttons;
    lock = lock || (hit & 0x0200);                                      // RB
    view = view || (hit & 0x8000);                                      // Y
    light = light || (hit & 0x4000);                                    // X
    send = send || (hit & 0x1000);                                      // A
    notches += (float(p.rightTrigger) - float(p.leftTrigger)) / 255.f * dt * 5.f;
    if (!(p.buttons & 0x2000))                                          // B held
      g_padDown = 0;
    else if (g_padDown == 0)
      g_padDown = now;
    else if (now - g_padDown > 0.8)
      out = true, g_padDown = 0;
  }
  if (out)
    return goDown(now);
  if (help)
    g_help = !g_help;
  if (view)
  {
    g_view = next(g_view);
    views(g_view);
    radio::sfx(radio::Sfx::Move);
  }
  if (light)
    g_light = !g_light, radio::sfx(radio::Sfx::Move);
  if (notches != 0.f)
    zoom(g_lens, notches);
  if (send && g_task.step == Step::Found)
    sendIn(now);
  if (lock)
    lockOn(now);
  if (g_lock.valid())
  {
    if (std::fabs(x) + std::fabs(y) > 0.55f || std::abs(dx) + std::abs(dy) > 1400.f * std::max(dt, 0.004f)) // (your hand takes it back)
      g_lock = Entity{};
    else if (!game::exists(g_lock))
      g_lock = Entity{};
    else
    {
      Vector3 at = game::pos(g_lock);
      aim(g_lens, v3(eye()), {at.x, at.y, at.z + 0.3f}, dt);
      if (inView(g_lock))
        g_lockGone = now;
      else if (now - g_lockGone > 4.0)
        g_lock = Entity{}, core::notify("Lost the lock.");
    }
  }
  if (!g_lock.valid())
    turn(g_lens, x, y, dt), nudge(g_lens, dx, dy);
  settle(g_lens, dt);
}

// ---- Up and down ----
void board()
{
  const Ped me = game::me();
  Vector3 spot{};
  float h = 0.f;
  if (g_phase != Phase::Off || g_making)
    return;
  if (!duty::on())
    return core::notify("Go on duty first.");
  if (callouts::active() || pursuit::active() || contacts::custodyCount() > 0 || contacts::stoppedCount() > 0)
    return core::notify("Finish what you're doing first.");
  if (game::inVehicle(me))
    return core::notify("Get out of your car first.");
  if (!fleet::roadNear(game::pos(me), 60.f, &spot, &h))
    return core::notify("Go outside first, near a street.");
  g_home = g_stay = game::pos(me);
  g_homeHeading = game::heading(me);
  g_phase = Phase::Boarding;
  g_since = core::now();
  g_making = true, g_rode = false, g_tries = 0;
  g_nextSeat = g_nextTask = 0;
  g_doneCount = 0;
  g_nextMission = 0;
  g_view = View::Day;
  g_light = g_help = true;
  g_lens = Lens{};
  g_wheelSeen = false;
  const int gen = ++g_gen;
  radio::call("I'm ready for pickup.", [] { radio::unit("Air One pilot", "Air One, coming in over you. Watch your head."); });
  fleet::inBackground([=] {
    const std::string code = duty::departmentCode(), key = duty::departmentKey();
    Vehicle heli;
    Ped flyer, anchor;
    if (gen == g_gen)
      heli = fleet::spawnVehicle({fleet::helicopter()}, game::vec(spot.x, spot.y, spot.z + 90.f), h, key, code);
    if (gen == g_gen && game::exists(heli))
    {
      game::keep(heli), game::claim(heli);
      flyer = fleet::spawnPed({"s_m_x_vc_policehelicopter_00", duty::streetOfficers(code, false).front()}, game::offset(heli, -3.f, 0.f, 0.f), h);
    }
    if (gen == g_gen && game::exists(flyer))
    {
      game::keep(flyer), game::claim(flyer), game::ignoreWorld(flyer, true);
      game::seatIn(flyer, heli, -1);
      game::engine(heli, true);
      game::setInvincible(heli, true), game::setInvincible(flyer, true);
      airlight::fit(heli);
      // Somebody for the pilot to stay over: nobody sees them.
      anchor = fleet::spawnPed(duty::streetOfficers(code, false), spot, h);
      if (game::exists(anchor))
      {
        game::keep(anchor), game::claim(anchor), game::ignoreWorld(anchor, true);
        game::unseen(anchor, true);
        game::setInvincible(anchor, true);
        ENTITY::SET_ENTITY_COLLISION(anchor, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(anchor, TRUE);
        TASK::TASK_HELI_CHASE(flyer, anchor, game::vec(0.f, 0.f, 85.f));
      }
    }
    const bool ok = game::exists(heli) && game::exists(flyer) && game::exists(anchor);
    if (gen != g_gen || !ok)
    {
      for (Ped p : {flyer, anchor})
        if (game::exists(p))
          game::unclaim(p), game::removePed(p);
      if (game::exists(heli))
        game::unclaim(heli), game::removeVehicle(heli);
      if (gen == g_gen)
      {
        g_making = false, g_phase = Phase::Off;
        core::notify("Air One can't come right now. Try again in a moment.");
        core::log("air one: couldn't be made");
      }
      return;
    }
    g_heli = heli, g_pilot = flyer, g_anchor = anchor;
    g_making = false;
    core::log("air one: ready over you");
  });
}

void sit(double now)
{
  if (aboard())
  {
    if (!g_rode)
    {
      g_rode = true;
      g_phase = Phase::Up;
      g_since = now;
      g_lens.yaw = game::heading(g_heli);
      core::log("air one: you're aboard, %.0f m up", game::pos(g_heli).z - g_home.z);
      ui::toast("You're in Air One", {"Move the mouse to look, turn the wheel to zoom.", "E locks on, V is the heat camera, L is the searchlight, 1 sends units in, F goes down."}, 13.0);
    }
    return;
  }
  if (now < g_nextSeat || !flying())
    return;
  g_nextSeat = now + 0.7;
  ++g_tries;
  const Ped me = game::me();
  game::setInvincible(me, true);
  for (int seat : {0, 1, 2})
    if (game::seatFree(g_heli, seat) && game::seatIn(me, g_heli, seat))
      break;
}

void takeAway()
{
  for (Ped p : {g_pilot, g_anchor})
    if (p.valid())
    {
      game::unclaim(p);
      if (game::exists(p))
        game::removePed(p);
    }
  if (g_heli.valid())
  {
    game::unclaim(g_heli);
    if (game::exists(g_heli) && !aboard())
      game::removeVehicle(g_heli);
  }
  g_pilot = g_anchor = Ped{};
  g_heli = Vehicle{};
}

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
      // (The game won't take you out of the seat up there: it's set down where you stood, and you get out.)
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
    takeAway();
    core::log("air one: back where you stood after %.1f s", now - g_outSince);
  }
  if (g_loadedAt > 0 && now - g_loadedAt > 3.0)
  {
    game::setInvincible(me, false);
    g_phase = Phase::Off;
    ++g_gen;
  }
}
} // namespace

bool up()
{
  return g_phase != Phase::Off;
}

bool camera()
{
  return g_phase == Phase::Up && g_cam >= 0;
}

bool below(Vector3* at)
{
  if (g_phase != Phase::Up || !game::exists(g_heli))
    return false;
  *at = g_task.step != Step::None ? g_task.at : g_home;
  return true;
}

bool statusLine(std::string* title_, std::string* where)
{
  if (g_phase == Phase::Off)
    return false;
  *title_ = g_phase != Phase::Up || g_task.step == Step::None ? std::string("Air One") : std::string(title(g_task.kind)) + "  \xC2\xB7  " + g_task.place;
  switch (g_phase == Phase::Up ? g_task.step : Step::Done)
  {
  case Step::None: *where = "In the air, waiting for a call"; break;
  case Step::Going: *where = "On the way, " + core::distance(game::dist2d(game::pos(g_heli), g_task.at)); break;
  case Step::Looking:
    *where = g_task.kind == Mission::Chase    ? "Keep the car in the picture"
             : g_task.kind == Mission::Stolen ? "Find the plate " + g_task.plate
             : g_task.kind == Mission::Fire   ? std::string("Find the fire")
                                              : std::string("Find them with the camera");
    break;
  case Step::Found: *where = g_task.kind == Mission::Fire ? "Call the engine in" : "Send units in, and stay on them"; break;
  case Step::Closing: *where = "Units are moving in: stay on them"; break;
  default: *where = g_phase == Phase::Boarding ? "Coming to pick you up" : "Going down"; break;
  }
  return true;
}

void addRows(ui::Items& items)
{
  if (!jobs::is(jobrules::Job::Air))
    return;
  if (g_phase == Phase::Off)
    items.push_back(ui::colored(ui::action("Board Air One", "The helicopter picks you up here. You work the camera; units on the ground go where you send them.", [] {
                                  ui::close();
                                  board();
                                }), ui::kGreen));
  else if (g_phase == Phase::Up)
    items.push_back(ui::action("Go back down", "You're put down where you were picked up.", [] {
      ui::close();
      goDown(core::now());
    }));
}

void tick(double now)
{
  leavingTick(now);
  if (g_phase == Phase::Off)
  {
    // The first thing a shift in the air unit asks.
    if (jobs::is(jobrules::Job::Air) && !game::inVehicle(game::me()) && callouts::available() && !ui::isOpen() && !mdt::up())
    {
      static double s_from = 0, s_seen = 0;
      if (now - s_seen > 5.0)
        s_from = now;
      s_seen = now;
      if (now - s_from > 3.0 && now - s_from < 60.0)
        prompt::offer("Board Air One", [] { board(); });
    }
    return;
  }
  const float dt = float(std::max(0.0, std::min(0.1, now - g_last)));
  g_last = now;
  if (g_phase == Phase::Down)
    return downTick(now);
  if (!duty::on())
    return goDown(now);
  if (g_making)
    return;
  if (!flying() || (!g_rode && g_tries > 12))
  {
    core::log("air one: %s", flying() ? "you couldn't be seated" : "it's down, or its pilot is gone");
    core::notify("Air One has to put you down.");
    return goDown(now);
  }
  sit(now);
  if (g_phase != Phase::Up)
    return;
  if (!aboard())
    return;
  flyTick(now);
  scan(now);
  hands(now, dt);
  if (g_phase != Phase::Up)
    return;
  if (!ui::isOpen())
    keepFromGame(); // (after they were read: what's switched off reads as nothing)
  showCamera();
  if (g_light)
  {
    const Entity on = g_lock.valid() ? g_lock : Entity{};
    const V f = ahead(g_lens);
    const Vector3 e = eye();
    const float ground = g_task.at.z ? g_task.at.z : g_stay.z, down = (ground - e.z) / std::min(-0.05f, f.z);
    const float reach = f.z < -0.05f && down > 0.f ? std::min(350.f, down) : 200.f;
    // (It goes where the camera looks: a light that only came on with somebody locked looked broken.)
    airlight::aim(g_heli, g_pilot, on, game::vec(e.x + f.x * reach, e.y + f.y * reach, e.z + f.z * reach), now);
  }
  else
    airlight::dark(g_heli, now);
  taskTick(now, dt);
}

void draw(double now)
{
  if (!camera())
    return;
  static const auto text = vicehook<void (*)(const char*, float, float, float, uint32_t, int, int)>("drawTextFont");
  static const auto line = vicehook<void (*)(float, float, float, float, float, uint32_t)>("drawLine");
  const float asp = aspect();
  const uint32_t ink = g_view == View::Night ? 0xB6FFC0FF : 0xF2F5F7FF, soft = (ink & 0xFFFFFF00u) | 0x90;
  auto put = [&](const std::string& s, float x, float y, float size, uint32_t c, int align) {
    if (text)
      text(s.c_str(), x, y, size, c, align, 3);
    else
      drawText(s.c_str(), x, y, size, c, align);
  };
  // The picture itself
  if (g_view == View::Heat)
  {
    const bool real = g_gameHeat && GRAPHICS::GET_USINGSEETHROUGH();
    drawRect(0.f, 0.f, 1.f, 1.f, real ? 0x0A0C1440 : 0x0A0C14B4);
    for (const Glow& w : g_warm)
    {
      if (!w.clear || !game::exists(w.e))
        continue;
      const Vector3 at = game::pos(w.e);
      float x1, y1, x2, y2;
      if (!game::screenPos(game::vec(at.x, at.y, at.z + (w.car ? 0.9f : 0.95f)), &x1, &y1) || !game::screenPos(game::vec(at.x, at.y, at.z - (w.car ? 0.6f : 0.95f)), &x2, &y2))
        continue;
      const float d = std::max(5.f, game::dist(eye(), at));
      const float metre = 1.f / (2.f * d * std::tan(g_lens.fov * 0.5f * kRadians)); // of the screen's height
      const bool engine = w.car && (game::speed(w.e) > 0.5f || game::driverOf(Vehicle(w.e)).valid());
      const float hgt = std::max(0.012f, w.car ? metre * 2.4f : std::max(std::fabs(y2 - y1) * 1.35f, metre * 1.3f)), wid = (w.car ? hgt * 1.15f : std::max(hgt * 0.62f, metre * 0.9f)) / asp;
      cards::picture(w.car ? "heat_car" : "heat_body", (x1 + x2) * 0.5f - wid * 0.5f, (y1 + y2) * 0.5f - hgt * 0.5f, wid, hgt, w.car ? (engine ? 0.85f : 0.3f) : 1.f);
    }
    float fx, fy;
    if (g_task.kind == Mission::Fire && g_task.made && g_task.step != Step::None && game::screenPos(g_task.at, &fx, &fy))
    {
      const float s = 0.05f + 0.01f * float(std::sin(now * 9.0));
      cards::picture("heat_car", fx - s / asp, fy - s, s * 2.f / asp, s * 2.f, 1.f);
    }
  }
  else if (g_view == View::Night)
    drawRect(0.f, 0.f, 1.f, 1.f, g_gameNight ? 0x0E3A1420 : 0x1E6A2C38);
  // Somebody's laser
  if (g_task.kind == Mission::Laser && g_task.step == Step::Looking && game::exists(g_task.target) && line)
  {
    float x, y;
    const Vector3 at = game::pos(g_task.target);
    const bool blink = std::fmod(now * 1.3, 1.0) < 0.72;
    if (blink && game::screenPos(game::vec(at.x, at.y, at.z + 0.4f), &x, &y))
    {
      const float wob = 0.03f * float(std::sin(now * 5.0));
      line(x, y, 0.5f + wob, 1.02f, 0.0022f, 0x5CFF6CB0);
      line(x, y, 0.5f + wob, 1.02f, 0.0075f, 0x5CFF6C30);
    }
  }
  // Frame, cross and what the camera knows
  const float mx = 0.055f / asp * 1.6f, my = 0.12f, len = 0.035f;
  auto corner = [&](float x, float y, float dx, float dy) {
    drawRect(std::min(x, x + dx * len / asp), y, len / asp, 0.002f, soft);
    drawRect(x, std::min(y, y + dy * len), 0.002f / asp, len, soft);
  };
  corner(mx, my, 1.f, 1.f), corner(1.f - mx, my, -1.f, 1.f), corner(mx, 1.f - my, 1.f, -1.f), corner(1.f - mx, 1.f - my, -1.f, -1.f);
  const float gap = 0.012f, arm = 0.022f;
  drawRect(0.5f - (gap + arm) / asp, 0.4992f, arm / asp, 0.0016f, ink), drawRect(0.5f + gap / asp, 0.4992f, arm / asp, 0.0016f, ink);
  drawRect(0.5f - 0.0008f / asp, 0.5f - gap - arm, 0.0016f / asp, arm, ink), drawRect(0.5f - 0.0008f / asp, 0.5f + gap, 0.0016f / asp, arm, ink);
  const Vector3 h = game::pos(g_heli);
  static double s_next = 0;
  static std::string s_where;
  if (now >= s_next)
    s_next = now + 1.0, s_where = radio::district(g_task.step != Step::None ? g_task.at : h);
  const float left = mx + 0.012f, right = 1.f - mx - 0.012f;
  put("AIR ONE", left, my + 0.012f, 0.026f, ink, 0);
  put(s_where, left, my + 0.041f, 0.021f, soft, 0);
  put(name(g_view), right, my + 0.012f, 0.026f, g_view == View::Heat ? 0xFFB454FF : ink, 2);
  put(core::fmt("%.1fx", times(g_lens)), right, my + 0.041f, 0.021f, soft, 2);
  const float north = std::fmod(360.f - g_lens.yaw + 360.f, 360.f);
  put(core::fmt("%03.0f\xC2\xB0", north), left, 1.f - my - 0.036f, 0.022f, ink, 0);
  put(core::fmt("ALT %s", core::distance(std::max(0.f, h.z - (g_task.at.z ? g_task.at.z : g_stay.z))).c_str()), left + 0.055f, 1.f - my - 0.036f, 0.022f, soft, 0);
  if (std::fmod(now, 1.4) < 0.9)
    drawRect(right - 0.012f / asp, 1.f - my - 0.030f, 0.012f / asp, 0.012f, 0xFF3B3BFF);
  put("REC", right - 0.020f / asp, 1.f - my - 0.036f, 0.022f, soft, 2);
  // What it's on
  float best = 0.4f;
  Entity shown = g_lock;
  if (!shown.valid())
    for (const Glow& w : g_warm)
    {
      float x, y;
      if (w.car && w.clear && game::exists(w.e) && game::screenPos(game::pos(w.e), &x, &y) && offCentre(x, y, asp) < best)
        best = offCentre(x, y, asp), shown = w.e;
    }
  float sx, sy;
  if (shown.valid() && game::exists(shown) && game::screenPos(game::pos(shown), &sx, &sy))
  {
    const bool car = !ENTITY::IS_ENTITY_A_PED(shown);
    const float d = std::max(5.f, game::dist(eye(), game::pos(shown)));
    const float s = std::max(0.022f, std::min(0.3f, (car ? 2.9f : 1.3f) / (2.f * d * std::tan(g_lens.fov * 0.5f * kRadians))));
    if (g_lock.valid())
    {
      const uint32_t c = 0xFFC43DFF;
      for (int i = 0; i < 4; ++i)
      {
        const float ex = (i & 1) ? sx + s / asp : sx - s / asp, ey = (i & 2) ? sy + s : sy - s, l = s * 0.45f;
        drawRect((i & 1) ? ex - l / asp : ex, ey, l / asp, 0.0022f, c);
        drawRect(ex, (i & 2) ? ey - l : ey, 0.0022f / asp, l, c);
      }
    }
    std::string about;
    if (car)
    {
      static Entity s_of;
      static std::string s_plate;
      static double s_plateAt = 0;
      if (s_of != shown || now - s_plateAt > 5.0)
        s_of = shown, s_plateAt = now, s_plate = contacts::plateOf(Vehicle(shown));
      const bool can = reads(offCentre(sx, sy, asp), d, g_lens);
      about = core::speed(game::speed(shown)) + "   " + (can ? s_plate : std::string("plate: zoom in"));
      const bool match = can && g_task.kind == Mission::Stolen && s_plate == g_task.plate;
      put(about, sx, sy + s + 0.008f, 0.021f, match ? 0xFF6A5AFF : ink, 1);
    }
    else if (g_lock.valid())
      put(core::distance(d), sx, sy + s + 0.008f, 0.021f, ink, 1);
  }
  // Losing them
  if (g_task.step >= Step::Looking && g_task.watch.gone > 4.f && (g_task.kind == Mission::Chase || g_task.step >= Step::Found) && g_task.kind != Mission::Fire)
  {
    const float leftFor = std::max(0.f, kLost - g_task.watch.gone);
    put(core::fmt("OUT OF VIEW  %.0f", leftFor), 0.5f, 0.40f, 0.03f, 0xFF5A4AFF, 1);
  }
  if (ui::isOpen())
    return;
  const bool pad = input::device() == input::Device::Pad;
  if (g_task.step == Step::Found)
    ui::hintRaw(pad ? "A" : "1", g_task.kind == Mission::Fire ? "Call the engine" : g_task.kind == Mission::Missing ? "Send a unit to them" : "Send units in");
  if (g_help)
  {
    ui::hintRaw(pad ? "RB" : "E", g_lock.valid() ? "Let go" : "Lock on");
    ui::hintRaw(pad ? "Y" : "V", next(g_view) == View::Heat ? "Heat camera" : next(g_view) == View::Night ? "Night vision" : "Normal camera");
    ui::hintRaw(pad ? "X" : "L", "Light");
    ui::hintRaw(pad ? "RT" : "Mouse wheel", "Zoom");
    ui::hintRaw(pad ? "Hold B" : "F", "Go down");
  }
}

void clear()
{
  ++g_gen;
  endCamera();
  if (g_phase != Phase::Off)
  {
    const Ped me = game::me();
    airlight::off();
    if (game::exists(me))
    {
      if (g_phase != Phase::Boarding || aboard())
      {
        game::clearTasks(me, true);
        game::teleport(me, g_home);
      }
      ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
      game::setInvincible(me, false);
    }
  }
  groundLeaves();
  dropTarget(g_task);
  g_task = Task{};
  for (Leaving& l : g_leaving)
  {
    for (Ped p : l.people)
    {
      game::unclaim(p);
      if (game::exists(p))
        game::removePed(p);
    }
    game::unclaim(l.car);
    if (game::exists(l.car))
      game::removeVehicle(l.car);
  }
  g_leaving.clear();
  takeAway();
  g_phase = Phase::Off;
  g_making = false;
  g_lock = Entity{};
  g_warm.clear();
}
} // namespace airone
