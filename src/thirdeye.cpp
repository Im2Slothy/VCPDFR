#include "thirdeye.h"

#include "eyerules.h"
#include "game.h"
#include "input.h"
#include "lang.h"
#include "mdt.h"
#include "pointer.h"
#include "radio.h"
#include "rawmouse.h"
#include "repair.h"
#include "shiftscreen.h"
#include "ui.h"

#include <cmath>

namespace thirdeye
{
namespace
{
using eyerules::State;

constexpr float kRay = 25.f, kRayCar = 70.f;   // m from the camera the ray goes, on foot and from your car
constexpr float kReach = 10.f, kReachCar = 45.f; // m from you that you can pick someone
constexpr float kLetGo = 14.f, kLetGoCar = 80.f; // ... and that they can get to before the list closes
constexpr float kCone = 3.f;     // degrees off the pointer for the person nearest it, when the ray slips past them
constexpr double kSticky = 0.2;  // s a target stays after the pointer goes off it
constexpr double kSettle = 0.25; // s after the rows changed under the pointer that a click doesn't count
constexpr int kMostRows = 10;    // on screen at once; the wheel moves the rest

constexpr uint32_t kBlockPointer = 8; // VH_BLOCK_MOUSE_POINTER (ViceHook 0.15.0+)
constexpr uint64_t kDisableControl = 0xF863094301664992ull;                // DISABLE_CONTROL_ACTION
constexpr uint32_t kLookLeftRight = 0xA987235Fu, kLookUpDown = 0xD2047988u;

Source g_source;
eyerules::Machine g_machine;

struct Target
{
  Ped who;     // the person; for a car, whoever it's about: at the wheel, your prisoner in it, or its owner beside you
  Vehicle car; // the car you're looking at (none: a person on foot)
  int spot = 0; // evidence on the ground, and nobody
  bool any() const { return spot || who.valid() || car.valid(); }
  Entity anchor() const { return car.valid() ? Entity(car) : Entity(who); }
  bool operator==(const Target& o) const { return who == o.who && car == o.car && spot == o.spot; }
};
Target g_target;
double g_targetAt = -100;

struct Row
{
  std::string label;
  std::function<void()> run;
  bool stays = false; // the list stays up and changes into what comes next
};
std::vector<Row> g_rows;
bool g_questions = false; // the questions are up, in place of the actions
int g_scroll = 0, g_over = -1, g_wheel = 0;
double g_changedAt = -100;
std::string g_name, g_status;
std::vector<std::pair<Ped, std::string>> g_asked; // questions already asked: not offered again
float g_x = 0.5f, g_y = 0.5f;                     // the pointer
float g_listX = 0.5f, g_listY = 0.5f;             // the list's top left corner
float g_pinX = 0.5f, g_pinY = 0.5f;               // where the pointer was when the list stopped following it
eyerules::Rest g_rest;
Target g_other;                                   // someone else under the pointer while the list stays put
double g_otherAt = -100, g_shownAt = -100;
bool g_driving = false;                           // from your car: only what you can do from there

// ---- For the log: did the camera and the mouse behave while a list was up ----
struct Watch
{
  double from = 0;
  bool started = false;
  Vector3 look{};
  float x = 0, y = 0, turned = 0, moved = 0;
  unsigned kept = 0;
} g_watch;

float degreesBetween(const Vector3& a, const Vector3& b)
{
  return std::acos(std::max(-1.f, std::min(1.f, a.x * b.x + a.y * b.y + a.z * b.z))) * 57.2958f;
}

// ---- What you look at ----
// ViceHook 0.32.0+: what a ray hits first, with the person, car or object it was.
struct RayHit
{
  Vector3 pos, normal;
  Entity entity;
};
static_assert(sizeof(RayHit) == 48, "as ViceHook's VhRayHit");
int cast(const Vector3& from, const Vector3& to, const Entity& mine, RayHit* hit)
{
  using Fn = int (*)(const Vector3*, const Vector3*, int, Entity, int, RayHit*);
  static const Fn fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "raycast"));
  return fn ? fn(&from, &to, -1, mine.valid() ? mine : Entity(game::me()), 7, hit) : -1; // all but you or your car, through glass
}

Target aboutCar(const Vehicle& v)
{
  Target t;
  t.car = v;
  t.who = game::driverOf(v);
  if (game::exists(t.who))
    return t;
  t.who = Ped{};
  for (const Ped& p : contacts::custody())
    if (game::exists(p) && game::vehicleOf(p) == v)
      return t.who = p, t;
  return t;
}

// It's still there, and how far from you.
bool stands(const Target& t, float* d)
{
  Vector3 at{};
  if (t.spot)
  {
    if (!g_source.spotPos || !g_source.spotPos(t.spot, &at))
      return false;
    *d = game::dist(at, game::pos(game::me()));
    return true;
  }
  if (!game::exists(t.anchor()))
    return false;
  *d = game::distTo(t.anchor());
  return true;
}

bool usable(const Target& t)
{
  float d = 0.f;
  return t.any() && stands(t, &d) && d <= (g_driving ? kReachCar : kReach);
}

float shape() // the window's height over its width
{
  static float s = 9.f / 16.f;
  RECT r{};
  if (GetClientRect(GetForegroundWindow(), &r) && r.right > 0 && r.bottom > 0)
    s = float(r.bottom) / float(r.right);
  return s;
}

Vector3 along(const Vector3& from, const Vector3& way, float m)
{
  return game::vec(from.x + way.x * m, from.y + way.y * m, from.z + way.z * m);
}

// The way the pointer points into the world. How wide the camera sees is measured: where do points beside its line land?
Vector3 pointed(const Vector3& cam)
{
  const Vector3 f = game::camForward();
  const float flat = std::max(0.01f, std::hypot(f.x, f.y));
  const Vector3 r = game::vec(f.y / flat, -f.x / flat, 0.f);
  const Vector3 u = game::vec(r.y * f.z, -r.x * f.z, r.x * f.y - r.y * f.x);
  static float midX = 0.5f, midY = 0.5f, wide = 0.6f, high = 1.07f; // a step of one beside one ahead, on the screen
  float x0, y0, x1, y1, x2, y2;
  const Vector3 mid = along(cam, f, 10.f);
  if (game::screenPos(mid, &x0, &y0) && game::screenPos(along(mid, r, 1.5f), &x1, &y1) && game::screenPos(along(mid, u, 1.5f), &x2, &y2) &&
      x1 - x0 > 0.02f && y0 - y2 > 0.02f)
    midX = x0, midY = y0, wide = (x1 - x0) / 0.15f, high = (y0 - y2) / 0.15f;
  const Vector3 way = along(along(f, r, (g_x - midX) / wide), u, (midY - g_y) / high);
  const float len = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
  return game::vec(way.x / len, way.y / len, way.z / len);
}

Target look()
{
  if (!g_driving && g_source.spotAt)
  {
    Target t;
    t.spot = g_source.spotAt(g_x, g_y);
    if (t.spot && usable(t))
      return t;
  }
  const Vector3 cam = game::camPos(), way = pointed(cam);
  const Vehicle mine = g_driving ? game::myVehicle() : Vehicle{};
  RayHit hit{};
  int answer = cast(cam, along(cam, way, g_driving ? kRayCar : kRay), mine, &hit);
  if (answer == 1 && hit.entity.valid() && game::isPed(hit.entity) && (hit.entity == game::me() || (g_driving && game::vehicleOf(hit.entity) == mine)))
    answer = 0; // yourself, or who sits in your car
  if (answer == 1 && hit.entity.valid())
  {
    Target t;
    if (game::isPed(hit.entity))
      t.who = hit.entity;
    else if (game::isVehicle(hit.entity))
      t = aboutCar(hit.entity);
    if (usable(t))
      return t;
  }
  // The ray goes past an arm or between two legs, or a car moves: whoever is nearest it, unless something solid is in front.
  Target best;
  float bestOff = 90.f;
  auto off = [&](Vector3 at, float up, float* d) {
    at.z += up;
    *d = std::max(0.1f, game::dist(at, cam));
    return degreesBetween(game::vec((at.x - cam.x) / *d, (at.y - cam.y) / *d, (at.z - cam.z) / *d), way);
  };
  if (g_driving)
  {
    for (const Vehicle& v : game::nearbyVehicles(kReachCar, 24))
    {
      float d;
      const float o = off(game::pos(v), 0.4f, &d);
      if (v != mine && o < bestOff && o < 1.f + std::atan(1.3f / d) * 57.2958f && !(answer == 1 && game::dist(hit.pos, cam) < d - 4.f))
        bestOff = o, best = aboutCar(v);
    }
    return usable(best) ? best : Target{};
  }
  for (const Ped& p : game::nearbyPeds(kReach, 24))
  {
    if (game::inVehicle(p))
      continue;
    for (float up : {0.6f, 0.2f, -0.4f}) // the head, the chest, the knees
    {
      float d;
      const float o = off(game::pos(p), up, &d);
      if (o < bestOff && o < kCone && !(answer == 1 && game::dist(hit.pos, cam) < d - 1.5f))
        bestOff = o, best = Target{}, best.who = p;
    }
  }
  return usable(best) ? best : Target{};
}

// ---- The rows ----
bool staysUp(const std::string& label)
{
  // Orders that lead to the next list: stop them, and it becomes what you can do with someone you stopped.
  for (const char* k : {"Stop", "Pull over", "Hands up", "Drop it! Hands up!", "Stop right there", "Walk back to me", "Stay there",
                        "Get on your knees", "Take by the arm", "Let go", "Follow me", "Stay here"})
    if (label == k)
      return true;
  return false;
}

bool asked(const Ped& p, const std::string& q)
{
  return std::find(g_asked.begin(), g_asked.end(), std::make_pair(p, q)) != g_asked.end();
}

std::vector<Row> questionRows(const Ped& p)
{
  std::vector<Row> out;
  const std::vector<std::string> all = contacts::voiceQuestions(p);
  const bool left = std::any_of(all.begin(), all.end(), [&](const std::string& q) { return !asked(p, q); });
  for (const std::string& q : all)
    if (!left || !asked(p, q)) // (asked everything: you may ask it all again)
      out.push_back({q, [p, q] {
                       if (contacts::voiceAsk(p, q) && !asked(p, q))
                         g_asked.push_back({p, q});
                       if (g_asked.size() > 200)
                         g_asked.erase(g_asked.begin(), g_asked.begin() + 100);
                     }});
  out.push_back({"Go back", [] { g_questions = false, g_scroll = 0; }, true});
  return out;
}

std::vector<Row> actionRows(const Target& t)
{
  std::vector<Row> out;
  if (t.spot)
  {
    for (contacts::ContextAction& a : g_source.spotActions(t.spot))
      out.push_back({a.label, a.run});
    return out;
  }
  const Ped p = t.who;
  bool plate = false;
  if (p.valid())
    for (contacts::ContextAction& a : g_source.actions(p))
    {
      if (g_driving && a.label != "Pull over" && a.label != "Run the plate")
        continue; // the rest is for when you've got out
      plate = plate || a.label == "Run the plate";
      if (a.label == "Ask questions") // in place of these, not in the police menu
        out.push_back({a.label, [] { g_questions = true, g_scroll = 0; }, true});
      else
        out.push_back({a.label, a.run, staysUp(a.label)});
    }
  if (t.car.valid() && !plate)
    out.push_back({"Run the plate", [v = t.car] { contacts::runPlateByRadio(v); }});
  if (t.car.valid() && !g_driving)
  {
    Vehicle beside;
    if (contacts::vehicleToSearch(&beside).valid() && beside == t.car &&
        std::none_of(out.begin(), out.end(), [](const Row& r) { return r.label == "Search the vehicle"; }))
      out.push_back({"Search the vehicle", [] { contacts::searchVehicleHere(); }});
  }
  if (t.car.valid() && !g_driving && g_source.carActions)
    for (contacts::ContextAction& a : g_source.carActions(t.car))
      out.push_back({a.label, a.run});
  if (p.valid() && g_source.hasMore(p) && (!g_driving || contacts::known(p)))
    out.push_back({"More...", [p] { g_source.more(p); }});
  return out;
}

bool sameLabels(const std::vector<Row>& a, const std::vector<Row>& b)
{
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const Row& x, const Row& y) { return x.label == y.label; });
}

void buildRows(double now)
{
  if (g_questions && !(g_target.who.valid() && game::exists(g_target.who)))
    g_questions = false;
  std::vector<Row> next = g_questions ? questionRows(g_target.who) : actionRows(g_target);
  if (!sameLabels(next, g_rows))
    g_changedAt = now;
  g_rows.swap(next);
  g_scroll = std::max(0, std::min(int(g_rows.size()) - kMostRows, g_scroll));
}

void findWords()
{
  g_name.clear(), g_status.clear();
  if (g_target.spot)
  {
    g_name = g_source.spotName(g_target.spot);
    return;
  }
  if (g_target.who.valid() && game::exists(g_target.who))
  {
    g_name = g_source.name(g_target.who);
    if (!game::dead(g_target.who) && contacts::known(g_target.who))
      g_status = contacts::status(g_target.who);
  }
  else if (g_target.car.valid())
    g_name = lang::tr("Vehicle"), g_status = contacts::plateOf(g_target.car);
}

// ---- Where things are: ox_target's own sizes, from its style.css, at 1080 lines ----
constexpr float px(float n) { return n / 1080.f; }
constexpr float kEye = px(24.f), kRowH = px(29.f), kGap = px(3.f), kSize = px(17.f), kHead = px(26.f);
constexpr float kBeside = px(22.f); // from the pointer to the list
float listW()
{
  float widest = getTextWidth(g_name.c_str(), kSize) + getTextWidth(g_status.c_str(), px(14.f)) + px(12.f) * shape();
  for (const Row& r : g_rows)
    widest = std::max(widest, getTextWidth(lang::tr(r.label).c_str(), kSize));
  return std::max(px(200.f) * shape(), widest + px(32.f + 40.f) * shape());
}
int shownRows() { return std::min(kMostRows, int(g_rows.size())); }
float listH() { return float(shownRows()) * (kRowH + kGap); }

// Beside the pointer, its first row level with it; on the other side or higher up where the screen ends.
void placeList()
{
  const float w = listW(), a = shape();
  g_listX = g_x + kBeside * a;
  if (g_listX + w > 0.995f)
    g_listX = std::max(0.005f, g_x - kBeside * 0.6f * a - w);
  g_listY = std::max(kHead + px(6.f), std::min(0.985f - listH(), g_y - kRowH * 0.45f));
}

// Has the pointer left the list, the place it had beside it and the way between them?
bool wentAway()
{
  const float m = px(42.f), a = shape();
  return g_x < std::min(g_listX, g_pinX) - m * a || g_x > std::max(g_listX + listW(), g_pinX) + m * a ||
         g_y < std::min(g_listY - kHead, g_pinY) - m || g_y > std::max(g_listY + listH(), g_pinY) + m;
}

bool cursorHeld() // the launcher pins the cursor (Tequila's F6): ViceHook then counts the mouse's moves for us
{
  RECT c{};
  return GetClipCursor(&c) && c.right - c.left <= 4 && c.bottom - c.top <= 4;
}

void centreCursor()
{
  RECT r{};
  const HWND w = GetForegroundWindow();
  if (!w || cursorHeld() || !GetClientRect(w, &r))
    return;
  POINT mid{r.right / 2, r.bottom / 2};
  if (ClientToScreen(w, &mid))
    SetCursorPos(mid.x, mid.y);
}
} // namespace

void setSource(const Source& source)
{
  g_source = source;
}

bool up()
{
  return g_machine.up();
}

void clear()
{
  g_machine = eyerules::Machine{};
  g_target = g_other = Target{};
  g_rows.clear();
  g_asked.clear();
  g_questions = false;
  pointer::hide();
  rawmouse::release();
}

void tick(double now)
{
  // Without these (an older ViceHook) a kept Alt couldn't be told from one let go.
  if (!g_source.actions || !input::canKeepKeys())
    return;
  VhMouse m{};
  m.size = sizeof(m);
  const bool mouse = getMouseState(&m) != FALSE;

  eyerules::In in;
  in.now = now;
  const bool driving = game::inVehicle(game::me());
  in.allowed = mouse && duty::on() && !game::dead(game::me()) && !ui::isOpen() && !mdt::up() && !shiftscreen::up() && !repair::up() &&
               !input::typing() && !scene::fistfight() && !(g_machine.up() && driving != g_driving); // (got in or out: start again)
  g_driving = driving;
  in.alt = input::keyHeld(VK_LMENU);
  // At the wheel a tap of Alt is the siren's (Leonida Vehicle Control): the eye opens once it's more than a tap.
  static double s_altAt = -1;
  if (!in.alt)
    s_altAt = -1;
  else if (s_altAt < 0)
    s_altAt = now;
  if (driving && now - s_altAt < 0.25)
    in.alt = false;
  in.esc = input::keyHeld(VK_ESCAPE);
  in.left = mouse && (m.buttons & 1), in.right = mouse && (m.buttons & 2);
  if (mouse && g_machine.up())
    g_x = m.x, g_y = m.y;
  in.x = g_x / shape(), in.y = g_y;

  const State before = g_machine.state();
  if (before == State::Looking && in.allowed && in.alt)
  {
    const Target t = look();
    const bool rested = g_rest.step(in.x, in.y, now);
    if (t.any())
    {
      if (!(t == g_target) || now - g_targetAt > kSticky)
      {
        if (!(t == g_target))
          g_questions = false, g_scroll = 0;
        g_shownAt = now;
      }
      g_target = t, g_targetAt = now;
    }
    in.hasTarget = now - g_targetAt <= kSticky && usable(g_target);
    if (in.hasTarget)
    {
      findWords();
      buildRows(now);
      placeList();
      in.hasTarget = !g_rows.empty();
      in.rested = rested && now - g_shownAt > 0.1;
    }
    g_over = -1;
  }
  else if (before == State::Menu)
  {
    // The person got out, or in: the list goes with them.
    float off = 0.f;
    const bool there = stands(g_target, &off) && off < (g_driving ? kLetGoCar : kLetGo);
    if (there && g_target.who.valid() && game::exists(g_target.who))
    {
      const Vehicle v = game::vehicleOf(g_target.who);
      if (v != g_target.car && (game::exists(v) || contacts::known(g_target.who)))
        g_target.car = game::exists(v) ? v : Vehicle{};
    }
    in.targetOk = there;
    if (there && in.allowed)
    {
      buildRows(now);
      findWords();
      if (g_wheel != m.wheel / 120)
        g_scroll = std::max(0, std::min(int(g_rows.size()) - kMostRows, g_scroll - (m.wheel / 120 - g_wheel)));
      const bool across = g_x >= g_listX && g_x < g_listX + listW();
      const int at = eyerules::rowAt(g_y, g_listY, kRowH, kGap, shownRows());
      g_over = at >= 0 && across ? at + g_scroll : -1;
      // Not a row that has only just come under the pointer, nor a question while they still answer the last one.
      const bool can = now - g_changedAt >= kSettle && !(g_questions && radio::asking() && g_over >= 0 && !g_rows[size_t(g_over)].stays);
      in.row = can ? g_over : -1;
      in.rowStays = in.row >= 0 && g_rows[size_t(in.row)].stays;

      // Off the list and on someone else for a moment: the list is theirs.
      in.away = wentAway();
      if (!in.away && !(across && g_y >= g_listY - kHead && g_y < g_listY + listH()))
      {
        const Target t = look();
        if (!t.any() || t == g_target || (t.who.valid() && t.who == g_target.who))
          g_otherAt = now;
        in.away = now - g_otherAt > 0.3;
      }
      else
        g_otherAt = now;
    }
  }
  g_wheel = m.wheel / 120;

  if (g_machine.up() && now - g_watch.from > 0.3)
  {
    const Vector3 f = game::camForward();
    if (!g_watch.started)
      g_watch.started = true, g_watch.look = f, g_watch.x = g_x, g_watch.y = g_y, g_watch.kept = rawmouse::kept();
    g_watch.turned = std::max(g_watch.turned, degreesBetween(f, g_watch.look));
    g_watch.moved = std::max(g_watch.moved, std::max(std::fabs(g_x - g_watch.x), std::fabs(g_y - g_watch.y)));
  }

  const bool was = g_machine.up();
  const eyerules::Out out = g_machine.step(in);
  if (out.started)
  {
    g_target = g_other = Target{};
    g_questions = false, g_scroll = 0, g_over = -1, g_targetAt = -100;
    g_rows.clear();
    centreCursor(); // it starts in the middle of the screen, over whoever you're facing
    g_x = g_y = 0.5f;
    g_rest.reset(now);
    g_watch = Watch{};
    g_watch.from = now;
  }
  if (out.pinned)
  {
    g_pinX = g_x, g_pinY = g_y, g_otherAt = now;
    g_changedAt = -100;
    core::log("third eye: list for %s, %d rows%s", game::ref(g_target.anchor()).c_str(), int(g_rows.size()), g_driving ? ", from your car" : "");
  }
  if (out.clicked >= 0)
  {
    const Row row = g_rows[size_t(out.clicked)]; // a copy: running it may change the list
    core::log("third eye: \"%s\"", row.label.c_str());
    radio::sfx(radio::Sfx::Select);
    row.run();
    g_targetAt = -100;
    if (g_machine.state() == State::Menu)
      buildRows(now), g_over = -1;
    else
      g_questions = false;
  }
  if (out.closed)
    core::log("third eye: list closed (%s)", out.why);
  if (was && !g_machine.up())
  {
    core::log("third eye: off after %.1f s; the pointer went %.0f%% of the screen, the camera turned %.1f degrees, %u mouse moves kept from it",
              now - g_watch.from, g_watch.moved * 100.f, g_watch.turned, rawmouse::kept() - g_watch.kept);
    pointer::hide();
    rawmouse::release();
  }

  // One frame at a time, so whatever happens to VCPDFR the game gets everything back by itself.
  if (g_machine.keepClicks())
  {
    blockGameInput(g_machine.keepCamera() && cursorHeld() ? kBlockPointer : VH_BLOCK_MOUSE);
    blockGameKey(VK_MENU), blockGameKey(VK_LMENU);
  }
  if (g_machine.keepEsc())
    blockGameKey(VK_ESCAPE);
  if (g_machine.keepCamera())
  {
    rawmouse::hold(); // Tequila turns the camera with the mouse's own moves, whatever the game's controls say
    if (game::has(kDisableControl))
      for (uint32_t c : {kLookLeftRight, kLookUpDown})
        vh::invoke<void>(kDisableControl, int32_t(0), c, TRUE);
  }
}

// ---- Drawing ----
namespace
{
void words(const std::string& s, float x, float y, float size, uint32_t c, bool edge)
{
  // (up by a little: Segoe UI's capitals stand low in their line, ui.cpp's kTextUp)
  y -= size * 0.5f + size * 0.229f;
  if (edge)
    drawText(s.c_str(), x + px(1.f) * shape(), y + px(1.5f), size, 0x000000C0, 0);
  drawText(s.c_str(), x, y, size, c, 0);
}

void ring(float cx, float cy, float r, float thick, uint32_t c)
{
  const float a = shape();
  for (int i = 0; i < 14; ++i)
  {
    const float t = 6.2831853f * float(i) / 14.f, u = 6.2831853f * float(i + 1) / 14.f;
    drawLine(cx + std::cos(t) * r * a, cy + std::sin(t) * r, cx + std::cos(u) * r * a, cy + std::sin(u) * r, thick, c);
  }
}

// ox_target's eye (Google's "visibility" icon, 24 by 24): a lens with a round hole, and the pupil in it.
void eye(float cx, float cy, float height, uint32_t c)
{
  const float k = height / 24.f, kx = k * shape();
  auto X = [&](float x) { return cx + (x - 12.f) * kx; };
  auto Y = [&](float y) { return cy + (y - 11.5f) * k; };
  static const float b[4][8] = {{12, 4, 7, 4, 2.73f, 7.11f, 1, 11.5f},
                                {1, 11.5f, 2.73f, 15.89f, 7, 19, 12, 19},
                                {12, 19, 17, 19, 21.27f, 15.89f, 23, 11.5f},
                                {23, 11.5f, 21.27f, 7.11f, 17, 4, 12, 4}};
  std::vector<float> xy;
  for (const auto& s : b)
    for (int i = 0; i < 7; ++i)
    {
      const float t = float(i) / 7.f, u = 1.f - t;
      const float w[4] = {u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t};
      xy.push_back(X(w[0] * s[0] + w[1] * s[2] + w[2] * s[4] + w[3] * s[6]));
      xy.push_back(Y(w[0] * s[1] + w[1] * s[3] + w[2] * s[5] + w[3] * s[7]));
    }
  xy.push_back(X(12.f)), xy.push_back(Y(4.f)); // round to the start, then the hole, joined to it by a seam
  for (int i = 0; i <= 28; ++i)
  {
    const float a = 6.2831853f * float(i) / 28.f;
    xy.push_back(X(12.f + 5.f * std::sin(a))), xy.push_back(Y(11.5f - 5.f * std::cos(a)));
  }
  drawPoly(xy.data(), int(xy.size() / 2), c);
  float pupil[40];
  for (int i = 0; i < 20; ++i)
  {
    const float a = 6.2831853f * float(i) / 20.f;
    pupil[i * 2] = X(12.f + 3.f * std::cos(a)), pupil[i * 2 + 1] = Y(11.5f + 3.f * std::sin(a));
  }
  drawPoly(pupil, 20, c);
}

// A small picture in front of each row, as ox_target's rows have. In a box 14 units wide around CX, CY.
void icon(const std::string& label, float cx, float cy, uint32_t c)
{
  const float a = shape(), th = px(1.7f);
  auto line = [&](float x1, float y1, float x2, float y2) { drawLine(cx + px(x1) * a, cy + px(y1), cx + px(x2) * a, cy + px(y2), th, c); };
  auto box = [&](float x, float y, float w, float h) { drawRect(cx + px(x) * a, cy + px(y), px(w) * a, px(h), c); };
  auto frame = [&](float x, float y, float w, float h) {
    line(x, y, x + w, y), line(x + w, y, x + w, y + h), line(x + w, y + h, x, y + h), line(x, y + h, x, y);
  };
  auto is = [&](std::initializer_list<const char*> l) {
    return std::any_of(l.begin(), l.end(), [&](const char* s) { return label.find(s) != std::string::npos; });
  };
  if (is({"Go back"}))
    line(3, -6, -3, 0), line(-3, 0, 3, 6);
  else if (is({"More..."}))
    box(-6, -1.5f, 3, 3), box(-1.5f, -1.5f, 3, 3), box(3, -1.5f, 3, 3);
  else if (is({"uestion", "Talk", "?"})) // a speech bubble
    frame(-7, -6, 14, 9), line(-3, 3, -4, 7), line(-4, 7, 1, 3);
  else if (is({"ID", "identification", "icense"}))
    frame(-7, -5, 14, 10), box(-5, -2.5f, 3.5f, 5), line(1, -2, 5, -2), line(1, 1.5f, 5, 1.5f);
  else if (is({"plate"}))
    frame(-7, -4, 14, 8), line(-4, 0, 4, 0);
  else if (is({"uff", "Arrest", "custody", "Book"})) // handcuffs
    ring(cx - px(4) * a, cy, px(3.4f), th, c), ring(cx + px(4) * a, cy, px(3.4f), th, c);
  else if (is({"edic", "coroner", "EMS"}))
    box(-1.8f, -6, 3.6f, 12), box(-6, -1.8f, 12, 3.6f);
  else if (is({"Bag the"})) // a bag
    frame(-5, -4, 10, 10), line(-2.5f, -4, -2.5f, -6.5f), line(-2.5f, -6.5f, 2.5f, -6.5f), line(2.5f, -6.5f, 2.5f, -4);
  else if (is({"fingerprint", "residue"}))
    ring(cx, cy, px(6.5f), th, c), ring(cx, cy, px(3.9f), th, c), ring(cx, cy, px(1.4f), th, c);
  else if (is({"Search", "Pat down", "Look"})) // a magnifying glass
    ring(cx - px(1.5f) * a, cy - px(1.5f), px(4.2f), th, c), line(1.7f, 1.7f, 6, 6);
  else if (is({"vehicle", "car", "Pull over", "Order out", "Take out"}))
    line(-7, 3, 7, 3), line(-7, 3, -7, -1), line(7, 3, 7, -1), line(-7, -1, 7, -1), line(-4, -1, -2.5f, -5), line(4, -1, 2.5f, -5),
        line(-2.5f, -5, 2.5f, -5), box(-5.5f, 3, 3, 3), box(2.5f, 3, 3, 3);
  else if (is({"Stop", "Hands up", "Drop it", "Stay"})) // a stop sign
  {
    float xy[16];
    for (int i = 0; i < 8; ++i)
    {
      const float t = 6.2831853f * (float(i) + 0.5f) / 8.f;
      xy[i * 2] = cx + std::cos(t) * px(7.f) * a, xy[i * 2 + 1] = cy + std::sin(t) * px(7.f);
    }
    drawPoly(xy, 8, c);
  }
  else if (is({"itation", "arning", "harges", "test", "Breath"})) // a sheet with lines
    frame(-5, -7, 10, 14), line(-2.5f, -3, 2.5f, -3), line(-2.5f, 0, 2.5f, 0), line(-2.5f, 3, 1, 3);
  else
    line(-3, -5, 3, 0), line(3, 0, -3, 5);
}

void backing(float x, float y, float w, float h, uint32_t rgb, float strength)
{
  // Solid for two thirds, then out to nothing, as in ox_target.
  const float solid = w * 0.66f;
  drawRect(x, y, solid, h, rgb | uint32_t(std::min(255.f, 170.f * strength)));
  constexpr int kSteps = 14;
  for (int i = 0; i < kSteps; ++i)
    drawRect(x + solid + (w - solid) * float(i) / kSteps, y, (w - solid) / kSteps, h,
             rgb | uint32_t(155.f * strength * (1.f - (float(i) + 0.5f) / kSteps)));
}
} // namespace

void draw(double now)
{
  if (!up())
    return;
  const float a = shape();
  const bool menu = g_machine.state() == State::Menu;
  const bool found = menu || (now - g_targetAt <= kSticky && g_target.any() && !g_rows.empty() && !g_machine.quiet());
  if (found)
  {
    // Half faded while it goes along with the pointer; in full once it stays put, so you see when to go for a row.
    const float lit = menu ? 1.f : 0.72f * std::min(1.f, 0.4f + float(now - g_shownAt) * 6.f);
    auto dim = [&](uint32_t c) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 255u) * lit); };
    const float x = g_listX, w = listW(), head = g_listY - px(14.f);
    words(g_name, x + px(10.f) * a, head, kSize, dim(0xFFFFFFFF), true);
    if (!g_status.empty())
      words(g_status, x + px(10.f + 9.f) * a + getTextWidth(g_name.c_str(), kSize), head, px(14.f), dim(0xCFD2DAE0), true);
    const bool waiting = g_questions && radio::asking();
    for (int i = 0; i < shownRows(); ++i)
    {
      const Row& r = g_rows[size_t(i + g_scroll)];
      const bool over = i + g_scroll == g_over;
      const float y = g_listY + float(i) * (kRowH + kGap), in = over ? px(3.f) * a : 0.f, mid = y + kRowH * 0.5f;
      const uint32_t c = dim(waiting && !r.stays ? 0xCFD2DA70 : over ? 0xFFFFFFFF : 0xE4E6EBFF);
      backing(x + in, y, w, kRowH, over ? 0x34363C00u : 0x14141400u, (over ? 1.3f : 1.f) * lit);
      icon(r.label, x + in + px(16.f) * a, mid, c);
      words(lang::tr(r.label), x + in + px(32.f) * a, mid, kSize, c, false);
    }
    if (int(g_rows.size()) > kMostRows)
      words(core::fmt("%d / %d", g_scroll + kMostRows, int(g_rows.size())), x + px(32.f) * a, g_listY + listH() + px(10.f), px(13.f),
            dim(0xCFD2DAC0), true);
  }

  // The eye is the pointer. It has a window of its own, which keeps up with your hand; on the overlay when there's no cursor
  // to follow, or no window for it.
  if (cursorHeld() || !pointer::show(found))
  {
    eye(g_x, g_y, kEye * 1.1f, found ? 0x000000C0 : 0xFFFFFFA0);
    eye(g_x, g_y, kEye, found ? 0xFFFFFFFF : 0x000000E8);
  }
}
} // namespace thirdeye
