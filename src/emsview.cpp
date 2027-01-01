#include "emsview.h"

#include "lang.h"

#include <cmath>
#include <sstream>

namespace emsview
{
namespace
{
using ems::Region;
using ems::Stage;
constexpr uint32_t kFrame = 0x0D1622F8, kCard = 0x142230FF, kLine = 0x2B414FFF;
constexpr uint32_t kWhite = 0xEFF6FCFF, kMuted = 0xA7BECFFF, kTeal = 0x83E2D4FF, kAmber = 0xFFCC87FF;
constexpr uint32_t kFocus = 0x284657FF, kBody = 0x3B556AFF;
constexpr uint32_t kMousePointer = 8; // documented VH_BLOCK_MOUSE_POINTER for clipped game cursors
constexpr float kRowTop = .316f, kRowStep = .054f;
struct Rect
{
  float x, y, w, h;
  bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
constexpr Rect kPanel{.206f, .199f, .588f, .576f};
constexpr Rect kLeft{.225f, .298f, .214f, .420f};
constexpr Rect kRight{.453f, .298f, .322f, .420f};

struct Area { Region region; Rect box; };
constexpr Area kAreas[] = {
    {Region::Head,     {.317f, .359f, .025f, .057f}},
    {Region::Torso,    {.307f, .416f, .045f, .101f}},
    {Region::LeftArm,  {.284f, .418f, .018f, .111f}},
    {Region::RightArm, {.357f, .418f, .018f, .111f}},
    {Region::LeftLeg,  {.308f, .520f, .018f, .114f}},
    {Region::RightLeg, {.334f, .520f, .018f, .114f}},
};

bool g_seen = false, g_down = false;
float g_x = 0.f, g_y = 0.f;

void fill(Rect r, uint32_t color)
{
  drawRect(r.x, r.y, r.w, r.h, color);
}

void shape(Rect r, float radius, uint32_t color)
{
  // Rounded rectangles share their bounds with the mouse hit regions.
  const float rx = std::min(radius * .56f, r.w * .5f);
  const float ry = std::min(radius, r.h * .5f);
  const float cx[] = {r.x + r.w - rx, r.x + rx, r.x + rx, r.x + r.w - rx};
  const float cy[] = {r.y + r.h - ry, r.y + r.h - ry, r.y + ry, r.y + ry};
  float xy[40];
  for (int corner = 0; corner < 4; ++corner)
    for (int step = 0; step < 5; ++step)
    {
      const int i = corner * 5 + step;
      const float angle = (float(corner) + float(step) / 4.f) * 1.5707963f;
      xy[i * 2] = cx[corner] + std::cos(angle) * rx;
      xy[i * 2 + 1] = cy[corner] + std::sin(angle) * ry;
    }
  drawPoly(xy, 20, color);
}

void text(const std::string& s, float x, float y, float size, uint32_t color = kWhite, int align = 0)
{
  drawText(s.c_str(), x, y, size, color, align);
}

void wrapped(const std::string& words, Rect r, float size, int rows, uint32_t color)
{
  std::istringstream stream(words);
  std::string part, line;
  int row = 0;
  while (stream >> part)
  {
    const std::string tryLine = line.empty() ? part : line + " " + part;
    if (!line.empty() && getTextWidth(tryLine.c_str(), size) > r.w)
    {
      text(line, r.x, r.y + float(row) * size * 1.42f, size, color);
      if (++row == rows)
        return;
      line = part;
    }
    else
      line = tryLine;
  }
  if (!line.empty())
    text(line, r.x, r.y + float(row) * size * 1.42f, size, color);
}

Rect rowBox(int index)
{
  return {.467f, kRowTop + float(index) * kRowStep, .294f, .047f};
}

const char* status(Stage s)
{
  switch (s)
  {
  case Stage::Available: return "Available";
  case Stage::Offered: return "Call offered";
  case Stage::EnRoute: return "En route";
  case Stage::AtScene: return "On scene";
  case Stage::Transport: return "Transporting";
  case Stage::Complete: return "Handoff complete";
  }
  return "";
}

int rowFor(const ui::Items& items, Region region)
{
  for (int i = 0; i < int(items.size()); ++i)
    if (!items[std::size_t(i)].header && items[std::size_t(i)].label == ems::name(region))
      return i;
  return -1;
}

void body(const ems::Drill& drill, const ui::Items& items, int treatment, int selected)
{
  text(lang::tr("Body map"), .241f, .319f, .020f);
  fill({.241f, .348f, .182f, .0015f}, kLine);
  for (const Area& area : kAreas)
  {
    uint32_t color = kBody;
    bool focused = false;
    for (int i = 0; i < drill.call().count; ++i)
      if (drill.call().injuries[std::size_t(i)].region == area.region)
      {
        color = drill.treated(i) ? kTeal : kAmber;
        focused = treatment == i || rowFor(items, area.region) == selected;
      }
    if (focused)
      shape({area.box.x - .002f, area.box.y - .003f, area.box.w + .004f, area.box.h + .006f}, .027f, kWhite);
    shape(area.box, .024f, color);
  }
  text(lang::tr("Needs attention"), .241f, .656f, .014f, kAmber);
  text(lang::tr("Treated"), .241f, .681f, .014f, kTeal);
}

bool clipped()
{
  RECT rect{};
  return GetClipCursor(&rect) && rect.right - rect.left <= 4 && rect.bottom - rect.top <= 4;
}
} // namespace

void reset()
{
  g_seen = g_down = false;
}

void block()
{
  blockGameInput(clipped() ? kMousePointer : VH_BLOCK_MOUSE);
  if (!input::keepMenuKeys())
    blockGameInput(VH_BLOCK_KEYBOARD);
  input::keepPad();
}

void input(const ems::Drill& drill, int treatment, const ui::Items& items, int* selected, input::Nav* nav)
{
  VhMouse mouse{};
  mouse.size = sizeof(mouse);
  if (!getMouseState(&mouse) || !mouse.inside)
  {
    reset();
    return;
  }
  const bool down = (mouse.buttons & 1) != 0;
  const bool moved = g_seen && (std::fabs(mouse.x - g_x) > .001f || std::fabs(mouse.y - g_y) > .001f);
  const bool click = g_seen && down && !g_down;
  g_seen = true;
  g_down = down;
  g_x = mouse.x;
  g_y = mouse.y;
  if (!moved && !click)
    return;
  int row = -1;
  for (int i = 0; i < int(items.size()); ++i)
    if (rowBox(i).contains(mouse.x, mouse.y) && !items[std::size_t(i)].header)
      row = i;
  if (row < 0 && drill.stage() == Stage::AtScene && treatment < 0)
    for (const Area& area : kAreas)
      if (area.box.contains(mouse.x, mouse.y))
        row = rowFor(items, area.region);
  if (row < 0)
    return;
  *selected = row;
  if (click)
  {
    *nav = input::Nav{};
    nav->ok = bool(items[std::size_t(row)].select);
  }
}

void draw(const ems::Drill& drill, int treatment, const ui::View& view)
{
  if (!view.items)
    return;
  const auto& items = *view.items;
  const Stage stage = drill.stage();
  const bool assessment = stage == Stage::AtScene;
  shape({kPanel.x + .005f, kPanel.y + .008f, kPanel.w, kPanel.h}, .017f, 0x00000075);
  shape(kPanel, .017f, kFrame);
  fill({kPanel.x, .279f, kPanel.w, .002f}, kTeal);
  text("VCPDFR  /  EMS", .225f, .217f, .015f, kTeal);
  text(lang::tr(assessment ? "Patient assessment" : "EMS training shift"), .225f, .242f, .024f);
  text(lang::tr(status(stage)), .774f, .244f, .018f, kTeal, 2);
  shape(kLeft, .013f, kCard);
  shape(kRight, .013f, kCard);

  if (assessment)
    body(drill, items, treatment, view.sel);
  else
  {
    const bool available = stage == Stage::Available;
    text(lang::tr(available ? "Dispatch" : "Active incident"), .242f, .319f, .016f, kTeal);
    wrapped(lang::tr(available ? "Medic unit" : drill.call().title), {.242f, .354f, .18f, .07f}, .022f, 2, kWhite);
    wrapped(lang::tr(available ? "Request an incident to begin the training shift." : drill.call().report),
            {.242f, .435f, .18f, .12f}, .017f, 5, kMuted);
  }

  for (int i = 0; i < int(items.size()); ++i)
  {
    const ui::Item& item = items[std::size_t(i)];
    const Rect r = rowBox(i);
    if (view.sel == i && !item.header)
    {
      shape(r, .010f, kFocus);
      fill({r.x, r.y + .006f, .002f, r.h - .012f}, kTeal);
    }
    else
      fill({r.x, r.y + r.h, r.w, .0015f}, kLine);
    text(lang::tr(item.label), r.x + .011f, r.y + .012f, item.header ? .015f : .017f,
         item.header ? kTeal : kWhite);
    if (item.value)
      text(lang::tr(item.value()), r.x + r.w - .010f, r.y + .013f, .015f, kMuted, 2);
    else if (assessment && treatment < 0 && item.select)
      for (const ems::Injury& injury : drill.call().injuries)
        if (item.label == ems::name(injury.region))
        {
          text(lang::tr("Needs attention"), r.x + r.w - .010f, r.y + .013f, .015f, kAmber, 2);
          break;
        }
  }

  const bool pad = ::input::device() == ::input::Device::Pad;
  text(lang::tr(pad ? "D-pad  Move   A  Select   B  Back" : "Arrows  Move   Enter  Select   Esc  Back"),
       .225f, .736f, .015f, kMuted);
  text(lang::tr("Training simulation"), .774f, .736f, .015f, kMuted, 2);
  if (g_seen && !pad)
  {
    drawLine(g_x - .003f, g_y, g_x + .003f, g_y, 0, kWhite);
    drawLine(g_x, g_y - .005f, g_x, g_y + .005f, 0, kWhite);
  }
}
} // namespace emsview
