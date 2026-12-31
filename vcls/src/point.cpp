#include "point.h"
#include "config.h"
#include "draw.h"
#include "input.h"

#include <algorithm>
#include <cmath>

namespace point
{
namespace
{
using control::Fn;

constexpr double kHold = 0.4;  // seconds its key is held to have it just that long
constexpr float kSpeed = 1.0f; // window heights a second with the stick all the way over
constexpr int kNotch = 120;    // of the wheel

bool g_on = false, g_byKey = false;
double g_since = 0, g_last = 0;
float g_x = 0, g_y = 0; // in fractions of the window
bool g_placed = false;
Fn g_over = Fn::None, g_from = Fn::None; // under it; what the press that goes on began on
bool g_down = false, g_enter = false;
// The mouse's own cursor. The game's layer holds it still while the mouse turns the camera: then the pointer goes by the
// camera's controls, until the cursor has moved and been away from the middle for a few frames.
bool g_free = false, g_seen = false, g_moved = false, g_wait = false;
int g_away = 0;
float g_mouseX = 0, g_mouseY = 0;
int g_wheel = 0;

bool lever(Fn f)
{
  return f == Fn::Off || f == Fn::Lights || f == Fn::LightsSiren;
}

const hud::Area* at(const std::vector<hud::Area>& areas, float x, float y)
{
  for (const hud::Area& a : areas)
    if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h)
      return &a;
  return nullptr;
}

// Where it stands on a key when it didn't get there by itself: clear of what is written on it.
void spot(const hud::Area& a, float* x, float* y)
{
  *x = a.x + a.w * 0.66f, *y = a.y + a.h * 0.62f;
}

void put(const hud::Area& a)
{
  spot(a, &g_x, &g_y);
}

// To the next key that way: the nearest one, and rather one straight ahead.
void step(const std::vector<hud::Area>& areas, int right, int down)
{
  const float wide = draw::wide(1.f);
  const hud::Area* best = nullptr;
  float least = 1e9f;
  for (const hud::Area& a : areas)
  {
    float x, y;
    spot(a, &x, &y);
    const float dx = (x - g_x) / wide, dy = y - g_y;
    const float ahead = right ? dx * float(right) : dy * float(down), aside = std::fabs(right ? dy : dx);
    if (a.fn == g_over || ahead < 0.006f)
      continue;
    const float cost = ahead + 2.5f * aside;
    if (cost < least)
      least = cost, best = &a;
  }
  if (best)
    put(*best), g_over = best->fn;
}

void said(const char* by)
{
  static const char* last = nullptr;
  if (last != by)
    game::log("the pointer goes by %s", by);
  last = by;
}
}

bool on()
{
  return g_on;
}

void close()
{
  g_on = g_byKey = false;
  g_over = g_from = Fn::None;
}

void key(bool pressed, bool held, double now)
{
  if (pressed && g_on)
    return close();
  if (pressed)
  {
    g_on = g_byKey = true;
    g_since = g_last = now;
    g_free = g_seen = g_moved = g_down = g_enter = false;
    g_away = 0;
    g_wait = true; // a mouse button that is down already
  }
  else if (g_byKey && !held)
  {
    g_byKey = false;
    if (now - g_since > kHold)
      close();
  }
}

Press tick(const std::vector<hud::Area>& areas, double now)
{
  Press out;
  const float dt = float(std::max(0.0, std::min(0.1, now - g_last)));
  g_last = now;
  blockGameInput(VH_BLOCK_MOUSE);
  if (areas.empty())
    return out;
  float l = 1, t = 1, r = 0, b = 0;
  for (const hud::Area& a : areas)
    l = std::min(l, a.x), t = std::min(t, a.y), r = std::max(r, a.x + a.w), b = std::max(b, a.y + a.h);
  // It is where it was last, or on the first key; and by the panel, should that have moved.
  if (!g_placed || g_x < l || g_x > r || g_y < t || g_y > b)
    if (!g_free)
      put(areas.front()), g_placed = true;

  VhMouse m{};
  m.size = sizeof(m);
  const bool mouse = getMouseState(&m) != FALSE;
  float x, y;
  game::look(&x, &y);
  bool cursorMoved = false;
  if (mouse)
  {
    cursorMoved = g_seen && m.inside && std::fabs(m.x - g_mouseX) + std::fabs(m.y - g_mouseY) > 0.0005f;
    g_moved = g_moved || cursorMoved;
    const float off = std::fabs(m.x - 0.5f) + std::fabs(m.y - 0.5f);
    if (off < 0.01f)
      g_free = false, g_away = 0; // put back in the middle: it is held
    else if (g_moved && m.inside && off > 0.1f && ++g_away >= 3 && !g_free)
      g_free = cursorMoved = true;
    if (g_seen)
      out.wheel = m.wheel / kNotch - g_wheel;
    g_seen = true;
    g_mouseX = m.x, g_mouseY = m.y, g_wheel = m.wheel / kNotch;
  }
  if (g_free)
  {
    if (cursorMoved)
      g_x = m.x, g_y = m.y, said("the mouse's cursor");
  }
  else if (std::fabs(x) + std::fabs(y) > 0.01f)
  {
    const float way = kSpeed * config::settings().panel.pointer * dt;
    g_x = std::max(l, std::min(r - 0.0005f, g_x + draw::wide(std::max(-1.f, std::min(1.f, x)) * way)));
    g_y = std::max(t, std::min(b - 0.0005f, g_y + std::max(-1.f, std::min(1.f, y)) * way));
    said("the camera's controls");
  }
  const hud::Area* over = at(areas, g_x, g_y);
  g_over = over ? over->fn : Fn::None;
  const input::Nav& n = input::nav();
  for (int i = 0; i < std::min(4, n.left + n.right); ++i)
    step(areas, n.right > i ? 1 : -1, 0);
  for (int i = 0; i < std::min(4, n.up + n.down); ++i)
    step(areas, 0, n.down > i ? 1 : -1);

  const bool button = mouse && (m.buttons & 1);
  g_wait = g_wait && button;
  g_enter = n.ok || (g_enter && n.okHeld);
  const bool down = (button && !g_wait) || g_enter;
  if (down && !g_down)
    out.hit = g_from = g_over;
  else if (down && lever(g_from) && lever(g_over) && g_from != g_over)
    out.hit = g_from = g_over; // the lever goes along
  if (!down)
    g_from = Fn::None;
  g_down = down;
  out.held = g_from;
  if (n.back)
    close();
  return out;
}

void show(hud::Shown* s)
{
  s->pointer = g_on;
  s->pointerX = g_x, s->pointerY = g_y;
  s->over = g_over, s->pressed = g_down;
}
}
