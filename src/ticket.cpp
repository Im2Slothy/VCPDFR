// Writing a ticket by hand: the pad comes up in front of you, you pick what it's for and what it costs, and hold the button to
// sign it. Then it's their turn: they sign, or they'd rather not. What you've seen or read yourself stands first, with a mark.
// Keyboard: arrows and Enter. Mouse: the wheel changes the line, the left button goes on and signs, the right one goes back.
// Controller: the d-pad or the left stick, A and B.
#include "ticket.h"

#include "handset.h"
#include "input.h"
#include "lang.h"
#include "police.h"
#include "radio.h"
#include "rawmouse.h"
#include "ui.h"

#include <cmath>

namespace ticket
{
bool byHand = true;
void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("ticket_by_hand", byHand ? 1 : 0);
  ini.save(core::iniPath());
}

namespace
{
bool g_loaded = false;
using namespace ticketrules;
const char* const kTitle = "Ticket";
enum class Stage
{
  Off,
  Fill,
  Sign,  // your name
  Hand,  // they read it
  Theirs,
  Refuses,
  Over
};
struct Pad
{
  Stage stage = Stage::Off;
  Ped who;
  std::string name, plate, where, when;
  int attitude = 0;
  uint64_t seed = 0;
  std::vector<Line> lines;
  int line = 0, how = 0, row = 0;
  float ink = 0.f; // how much of your name is there
  bool byItself = false, told = false, theirs = false;
  double at = 0, opened = 0, heldAt = 0, last = 0;
  Done done;
} g;

void to(Stage s) { g.stage = s, g.at = core::now(); }
const Line& line() { return g.lines[size_t(g.line)]; }
How how() { return hows(line())[size_t(g.how) % hows(line()).size()]; }

void turnLine(int by)
{
  const int n = int(g.lines.size());
  g.line = ((g.line + by) % n + n) % n, g.how = 0;
  radio::sfx(radio::Sfx::Move);
}

void shut()
{
  if (g.stage == Stage::Off)
    return;
  g = Pad{};
  ui::setHost(nullptr);
  if (ui::pageTitle() == kTitle)
    ui::close();
}

std::string costText()
{
  switch (how())
  {
  case How::Fix: return lang::tr("Fixed within 30 days: no fine");
  case How::Court: return lang::tr("Court date: a judge decides");
  default: return core::fmt(lang::tr("Fine: $%d").c_str(), line().fine);
  }
}

bool held() // the button you sign with
{
  VhPad pad{};
  getPadState(&pad);
  VhMouse m{};
  m.size = sizeof(m);
  const bool mouse = getMouseState(&m) && (m.buttons & 1);
  return mouse || (pad.buttons & 0x1000) || input::keyHeld(VK_RETURN) || input::keyHeld(VK_SPACE);
}

void onInput(const ui::Items&, int*, input::Nav* in)
{
  input::Nav nav = *in;
  *in = input::Nav{};
  static int s_wheel = 0;
  static uint32_t s_buttons = 3;
  VhMouse m{};
  m.size = sizeof(m);
  if (getMouseState(&m))
  {
    const int turned = m.wheel / 120 - s_wheel;
    const bool fresh = core::now() - g.opened < 0.15; // (what was pressed or turned before it came up isn't for it)
    s_wheel = m.wheel / 120;
    if (!fresh && turned != 0)
      (turned > 0 ? nav.left : nav.right) = true;
    if (!fresh && (m.buttons & 1) && !(s_buttons & 1))
      nav.ok = true;
    if (!fresh && (m.buttons & 2) && !(s_buttons & 2))
      nav.back = true;
    s_buttons = m.buttons;
  }
  if (g.stage == Stage::Fill)
  {
    if (nav.back)
    {
      radio::sfx(radio::Sfx::Back);
      if (g.row > 0)
        return void(--g.row);
      return shut();
    }
    if (nav.up || nav.down)
      g.row = std::max(0, std::min(2, g.row + (nav.down ? 1 : -1))), radio::sfx(radio::Sfx::Move);
    const int by = nav.right ? 1 : nav.left ? -1 : 0;
    if (by && g.row == 0)
      turnLine(by);
    else if (by && g.row == 1)
      g.how = (g.how + 1) % int(hows(line()).size()), radio::sfx(radio::Sfx::Move);
    if (nav.ok && g.row < 2)
      ++g.row, radio::sfx(radio::Sfx::Select);
    else if (nav.ok)
      to(Stage::Sign), g.heldAt = core::now(), g.byItself = false;
  }
  else if (g.stage == Stage::Refuses && !radio::asking())
  {
    if (!g.told && (nav.up || nav.down || nav.left || nav.right)) // (left and right: the mouse wheel)
      g.row = 1 - std::min(1, g.row), radio::sfx(radio::Sfx::Move);
    if (nav.ok)
    {
      radio::sfx(radio::Sfx::Select);
      if (g.row == 0 && !g.told)
      {
        g.told = true;
        const Ped who = g.who;
        radio::youSay("Signing it isn't admitting anything. It only says that you got it.", [who] {
          if (g.stage == Stage::Refuses && g.who == who)
            to(signs(g.attitude, true, line().backed, g.seed) ? Stage::Theirs : Stage::Refuses), g.row = 1;
          if (g.stage == Stage::Refuses && game::exists(who))
            radio::pedSay(who, "I heard you the first time. No.", true);
        });
      }
      else
        g.theirs = false, to(Stage::Over);
    }
  }
}

void block()
{
  rawmouse::hold(); // (the launcher turns the camera with the mouse's own moves, whatever the game is kept from)
  blockGameInput(VH_BLOCK_MOUSE);
  input::keepPad();
  for (int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_ESCAPE, VK_SPACE})
    blockGameKey(vk);
}

void onDraw(const ui::View&)
{
  if (g.stage == Stage::Off || g.lines.empty())
    return;
  using handset::rounded;
  constexpr uint32_t kPaper = 0xF7F3E6FF, kUnder = 0xE9D37AFF, kInk = 0x23262BFF, kFaint = 0x8A8777FF, kPen = 0x1D3FA8FF, kRule = 0xC9C3AEFF, kMark = 0x2A7F4FFF, kPick = 0xFFE08A90;
  const double now = core::now();
  const float a = handset::shape(), in = std::min(1.f, float(now - g.opened) / 0.22f), slide = (1.f - in) * (1.f - in) * 0.2f;
  constexpr float w = 0.46f, h = 0.60f;
  const float x = 0.72f - w * a * 0.5f, y = 0.17f + slide;
  auto X = [&](float v) { return x + v * a; };
  auto text = [&](const std::string& s, float px, float py, float size, uint32_t c, int align, float room = 0.f) {
    float z = size;
    if (room > 0.f)
      z = std::min(size, size * room * a / std::max(0.001f, getTextWidth(s.c_str(), size)));
    drawText(s.c_str(), X(px), y + py - z * 1.08f, z, c, align);
  };
  auto rule = [&](float py) { drawRect(X(0.03f), y + py, (w - 0.06f) * a, 0.0011f, kRule); };
  // The copies under it, the board, and the sheet.
  rounded(X(-0.016f), y - 0.020f, (w + 0.032f) * a, h + 0.044f, 0.014f, 0x2C2620FF);
  rounded(X(0.008f), y + 0.010f, w * a, h, 0.004f, 0xE7B7B7FF);
  rounded(X(0.004f), y + 0.005f, w * a, h, 0.004f, kUnder);
  rounded(X(0.f), y, w * a, h, 0.004f, kPaper);
  rounded(X(w * 0.5f - 0.06f), y - 0.030f, 0.12f * a, 0.030f, 0.008f, 0x9AA0A8FF);
  text(lang::tr("STATE OF LEONIDA"), w * 0.5f, 0.040f, 0.0135f, kFaint, 1);
  text(lang::tr("UNIFORM TRAFFIC CITATION"), w * 0.5f, 0.066f, 0.0215f, kInk, 1, w - 0.06f);
  rule(0.080f);
  auto field = [&](const char* label, const std::string& value, float px, float py, float room) {
    text(lang::tr(label), px, py, 0.0110f, kFaint, 0, room);
    text(value, px, py + 0.024f, 0.0185f, kPen, 0, room);
  };
  field("NAME", g.name, 0.03f, 0.100f, 0.25f);
  field(g.plate.empty() ? "TIME" : "PLATE", g.plate.empty() ? g.when : g.plate, 0.30f, 0.100f, 0.13f);
  field("PLACE", g.where, 0.03f, 0.146f, 0.25f);
  field(g.plate.empty() ? "UNIT" : "TIME", g.plate.empty() ? radio::callsign() : g.when, 0.30f, 0.146f, 0.13f);
  rule(0.184f);
  const bool fill = g.stage == Stage::Fill;
  auto pick = [&](int row, float py, float high) {
    if (fill && g.row == row)
      rounded(X(0.018f), y + py, (w - 0.036f) * a, high, 0.006f, kPick);
  };
  pick(0, 0.192f, 0.088f);
  text(lang::tr("VIOLATION"), 0.03f, 0.210f, 0.0110f, kFaint, 0);
  text(core::fmt("%d / %d", g.line + 1, int(g.lines.size())), w - 0.03f, 0.210f, 0.0110f, kFaint, 2);
  text(lang::tr(line().what), w * 0.5f, 0.243f, 0.0260f, kPen, 1, w - 0.13f);
  text(lang::tr(line().backed ? "You have this on them" : "Only your word for it"), w * 0.5f, 0.268f, 0.0135f, line().backed ? kMark : 0xB4703AFF, 1);
  pick(1, 0.288f, 0.062f);
  text(lang::tr("WHAT IT COSTS"), 0.03f, 0.306f, 0.0110f, kFaint, 0);
  text(costText(), w * 0.5f, 0.336f, 0.0200f, kPen, 1, w - 0.13f);
  if (fill && g.row < 2)
    for (const float side : {-1.f, 1.f})
    {
      const float cx = X(w * 0.5f + side * (w * 0.5f - 0.036f)), cy = y + (g.row == 0 ? 0.236f : 0.328f), r = 0.011f;
      const float tri[] = {cx - side * r * 0.5f * a, cy - r, cx + side * r * 0.7f * a, cy, cx - side * r * 0.5f * a, cy + r};
      drawPoly(tri, 3, kInk);
    }
  rule(0.362f);
  // The names.
  auto sign = [&](const std::string& name, float py, float part) {
    const std::vector<std::pair<float, float>> p = signature(name);
    const float sx = 0.055f, sw = w - 0.17f, sh = 0.060f, thick = 0.00125f;
    const int n = int(float(p.size() - 1) * std::max(0.f, std::min(1.f, part)));
    for (int i = 0; i < n; ++i)
    {
      const float x0 = sx + p[size_t(i)].first * sw, y0 = py + p[size_t(i)].second * sh, x1 = sx + p[size_t(i) + 1].first * sw, y1 = py + p[size_t(i) + 1].second * sh;
      const float len = std::max(0.0001f, std::hypot(x1 - x0, y1 - y0)), nx = -(y1 - y0) / len * thick, ny = (x1 - x0) / len * thick;
      const float line_[] = {X(x0 + nx), y + y0 + ny, X(x1 + nx), y + y1 + ny, X(x1 - nx), y + y1 - ny, X(x0 - nx), y + y0 - ny};
      drawPoly(line_, 4, kPen);
    }
    return n < int(p.size()) - 1 && n > 0 ? std::make_pair(sx + p[size_t(n)].first * sw, py + p[size_t(n)].second * sh) : std::make_pair(-1.f, 0.f);
  };
  auto pen = [&](std::pair<float, float> tip) {
    if (tip.first < 0.f)
      return;
    const float px = X(tip.first), py = y + tip.second, l = 0.11f, t = 0.0065f;
    const float body[] = {px + 0.012f * a, py - 0.020f, px + (l * 0.62f - t) * a, py - l - t, px + (l * 0.62f + t) * a, py - l + t, px + 0.022f * a, py - 0.012f};
    const float point[] = {px, py, px + 0.012f * a, py - 0.020f, px + 0.022f * a, py - 0.012f};
    drawPoly(body, 4, 0x20242BFF), drawPoly(point, 3, 0xB9BEC6FF);
  };
  pick(2, 0.372f, 0.090f);
  text("X", 0.034f, 0.446f, 0.0200f, kInk, 0);
  rule(0.450f);
  text(core::fmt("%s, %s", lang::tr("OFFICER").c_str(), radio::callsign().c_str()), 0.055f, 0.466f, 0.0110f, kFaint, 0);
  const std::pair<float, float> mine = sign("Officer " + radio::callsign(), 0.388f, g.stage == Stage::Fill ? 0.f : g.ink);
  text("X", 0.034f, 0.548f, 0.0200f, kInk, 0);
  rule(0.552f);
  text(g.name, 0.055f, 0.568f, 0.0110f, kFaint, 0, 0.3f);
  text(lang::tr("Not an admission of guilt"), w - 0.03f, 0.590f, 0.0100f, kFaint, 2);
  std::pair<float, float> their{-1.f, 0.f};
  if (g.stage == Stage::Theirs || (g.stage == Stage::Over && g.theirs))
    their = sign(g.name, 0.490f, g.stage == Stage::Over ? 1.f : float((now - g.at) / kTheirs));
  else if (g.stage == Stage::Over)
    text(lang::tr("REFUSED TO SIGN"), w * 0.5f, 0.542f, 0.0230f, 0xB3261EFF, 1);
  if (g.stage == Stage::Sign)
    pen(mine);
  pen(their);

  // Under it: what to press, for what you're holding.
  const bool pad = input::device() == input::Device::Pad;
  auto keys = [&](std::initializer_list<std::pair<std::string, const char*>> list) {
    float wide = 0.f;
    const float z = 0.0190f, gap = 0.020f * a;
    for (const auto& k : list)
      wide += ui::buttonIcons(k.first, 0, 0, 0.026f, false) + 0.008f * a + getTextWidth(lang::tr(k.second).c_str(), z) + gap;
    float px = X(w * 0.5f) - (wide - gap) * 0.5f;
    const float py = y + h + 0.046f;
    rounded(px - 0.014f * a, py - 0.010f, wide - gap + 0.028f * a, 0.046f, 0.010f, 0x0D1016E0);
    for (const auto& k : list)
    {
      px += ui::buttonIcons(k.first, px, py, 0.026f, true) + 0.008f * a;
      const std::string s = lang::tr(k.second);
      drawText(s.c_str(), px, py + 0.0005f, z, 0xF1F4F9FF, 0);
      px += getTextWidth(s.c_str(), z) + gap;
    }
  };
  const std::string ok = pad ? "A" : "Enter", back = pad ? "B" : "Backspace", side = pad ? "D-pad left/right" : "Left/Right";
  if (fill && g.row < 2)
    keys({{side, "Change"}, {ok, "Next"}, {back, g.row > 0 ? "Back" : "Put it away"}});
  else if (fill)
    keys({{ok, "Hold to sign"}, {back, "Back"}});
  else if (g.stage == Stage::Sign)
    keys({{ok, "Hold to sign"}});
  else if (g.stage == Stage::Refuses && !radio::asking())
  {
    const char* const say[] = {"\"Signing isn't admitting it\"", "Write REFUSED on it"};
    for (int i = g.told ? 1 : 0; i < 2; ++i)
    {
      const float py = y + 0.482f + float(i) * 0.040f;
      rounded(X(0.05f), py, (w - 0.10f) * a, 0.036f, 0.008f, g.row == i || g.told ? 0x1C3A4BFF : 0x4A5058FF);
      text(lang::tr(say[i]), w * 0.5f, py - y + 0.0255f, 0.0170f, 0xF1F4F9FF, 1, w - 0.14f);
    }
    keys({{ok, "Choose"}});
  }
}

void hostOn()
{
  static const ui::Host s_host{onInput, onDraw, block};
  ui::setHost(&s_host);
}
} // namespace

bool up() { return g.stage != Stage::Off; }
void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(core::iniPath());
  byHand = ini.geti("ticket_by_hand", 1) != 0;
}

void open(const Ped& who, bool driving, const std::vector<std::string>& seen, const std::string& plate, Done done)
{
  g = Pad{};
  g.who = who, g.done = std::move(done), g.plate = plate;
  g.name = persona::name(who);
  g.attitude = persona::of(who).attitude;
  g.seed = core::mix64(who.a ^ core::mix64(who.b + 77));
  g.lines = lines(driving, seen);
  g.where = radio::district(game::pos(who));
  g.when = game::clockText();
  g.opened = g.last = core::now();
  to(Stage::Fill);
  ui::show({kTitle, [](ui::Items& items) { items.push_back(ui::info(kTitle, [] { return std::string(); })); }});
  hostOn();
  core::log("ticket for %s: %d on the list, %d with something behind them", game::ref(who).c_str(), int(g.lines.size()), int(std::count_if(g.lines.begin(), g.lines.end(), [](const Line& l) { return l.backed; })));
}

void tick(double now)
{
  if (g.stage == Stage::Off)
    return;
  const float dt = float(std::max(0.0, std::min(0.2, now - g.last)));
  g.last = now;
  if (ui::pageTitle() != kTitle) // another page came up, or the menu's key was pressed
  {
    g = Pad{};
    return ui::setHost(nullptr);
  }
  if (!duty::on() || !game::exists(g.who) || game::dead(g.who) || game::dead(game::me()) || game::distTo(g.who) > 7.f || pursuit::involves(g.who))
  {
    core::log("ticket: put away, they're gone");
    return shut();
  }
  switch (g.stage)
  {
  case Stage::Sign:
    // Held, it goes on; let go, it waits. (A tap, or a button nobody can read as held: it writes by itself.)
    if (!g.byItself && now - g.at > 0.35 && g.ink < 0.2f)
      g.byItself = true;
    if (g.byItself || held())
      g.ink += dt / float(kYours);
    if (g.ink >= 1.f)
    {
      radio::sfx(radio::Sfx::Select);
      to(Stage::Hand);
      radio::youSay(how() == How::Fix ? "Get it fixed within thirty days, and there's nothing to pay. Sign here, please." : how() == How::Court ? "A judge will look at this one. The date's on it. Sign here, please." : "You can pay it or fight it, it's all on there. Sign here, please.");
    }
    return;
  case Stage::Hand:
    if (now - g.at < 1.6 || (radio::asking() && now - g.at < 7.0))
      return;
    if (signs(g.attitude, false, line().backed, g.seed))
      return to(Stage::Theirs);
    g.row = 0;
    radio::pedSay(g.who, line().backed ? "I'm not signing that." : "I didn't do that. I'm not signing anything.", true);
    return to(Stage::Refuses);
  case Stage::Theirs:
    if (now - g.at > kTheirs)
      g.theirs = true, to(Stage::Over);
    return;
  case Stage::Over:
    if (now - g.at > 0.9)
    {
      const Pad was = g;
      shut();
      core::log("ticket: %s, %s", was.lines[size_t(was.line)].what.c_str(), was.theirs ? "signed" : "not signed");
      if (was.done)
        was.done(was.lines[size_t(was.line)], hows(was.lines[size_t(was.line)])[size_t(was.how) % hows(was.lines[size_t(was.line)]).size()], was.theirs);
    }
    return;
  default: return;
  }
}

void clear() { shut(); }
} // namespace ticket
