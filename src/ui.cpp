#include "ui.h"

#include "cards.h"
#include "hud.h"
#include "lang.h"
#include "menurows.h"
#include "radio.h"

#include <unordered_map>

namespace ui
{
namespace
{
struct Level
{
  Page page;
  int sel = 0;
  int scroll = 0;
  // The highlighted row as it was last shown: its label, and which one of the rows with that label.
  std::string label;
  int nth = 0;
};
std::vector<Level> g_stack;
Page g_root;
bool g_open = false;
const Host* g_host = nullptr;
std::vector<Level> g_parked; // put away for a moment (park)
int g_opened = 0;
float g_hintLevel = 0.f; // of the button prompts: 0 none, 1 all there

constexpr float kX = 0.015f, kY = 0.20f, kW = 0.25f;
constexpr float kHeaderH = 0.066f, kRowH = 0.0345f, kHeadRowH = 0.034f, kGapH = 0.014f; // (a heading; a gap without words)
constexpr int kVisible = 12; // rows of one line; fewer when some take more
constexpr float kLineH = 0.0215f; // each further line of a row
constexpr float kText = 0.0190f;
constexpr float kEdge = 0.014f; // from the card's side to what's in it
// Segoe UI's capitals stand low in their line (1.08 above the baseline, 0.70 tall): up by this and they're in the
// middle of the row, and of its highlight.
constexpr float kTextUp = kText * 0.229f;

constexpr uint32_t kNavy = 0x0A1A3FF2;
constexpr uint32_t kBar = 0x070B16F2;
constexpr uint32_t kRow = 0x0B1220D8;
constexpr uint32_t kRowLine = 0xFFFFFF10;
constexpr uint32_t kSel = 0xEEF3FAF8;
constexpr uint32_t kSelText = 0x0A1A3FFF;
constexpr uint32_t kHeadRow = 0x0E1A33E6;
constexpr uint32_t kShadow = 0x00000070;
constexpr uint32_t kPanel = 0x0B1220E0;
constexpr uint32_t kCard = 0x0C1118F4, kSoftText = 0x93A0B4FF, kLine = 0xFFFFFF14, kBrand = 0x8B5CF6FF; // the police menu

struct Hint
{
  std::string button, text;
};
std::vector<Hint> g_hints;


// Roughly how wide text is on screen (window widths) at this height: average glyph of the overlay font.
float textWidth(const std::string& s, float size)
{
  return langrules::width(s) * size * 0.31f;
}

// Text width from the overlay itself when it can tell, else the estimate.
float measure(const std::string& s, float size)
{
  const float w = getTextWidth(s.c_str(), size);
  return w > 0.f ? w : textWidth(s, size);
}

// What was measured is kept (a page of notes is a few hundred words, drawn every frame) until the window changes size.
struct Measured
{
  std::unordered_map<std::string, float> words;
  std::unordered_map<std::string, menurows::Row> rows;
  std::unordered_map<std::string, std::vector<std::string>> texts;
  float check = -1.f;
};
Measured g_measured;

void measuredTick()
{
  const float now = measure("Leonida 0123", kText);
  if (std::fabs(now - g_measured.check) > 1e-6f || g_measured.words.size() > 4000 || g_measured.rows.size() > 500 ||
      g_measured.texts.size() > 200)
    g_measured = Measured{};
  g_measured.check = now;
}

menurows::Measure measureAt(float size)
{
  return [size](const std::string& s) {
    const std::string key = core::fmt("%.5f|", size) + s;
    const auto it = g_measured.words.find(key);
    return it != g_measured.words.end() ? it->second : g_measured.words[key] = measure(s, size);
  };
}

// Words into lines no wider than that.
const std::vector<std::string>& wrapped(const std::string& s, float size, float width)
{
  const std::string key = core::fmt("%.5f|%.4f|", size, width) + s;
  const auto it = g_measured.texts.find(key);
  return it != g_measured.texts.end() ? it->second : g_measured.texts[key] = menurows::wrap(s, width, measureAt(size));
}

const menurows::Row& rowOf(const std::string& label, const std::string& value, float fixed, float room)
{
  const std::string key = core::fmt("%.4f|%.4f|", fixed, room) + label + '\x1f' + value;
  const auto it = g_measured.rows.find(key);
  return it != g_measured.rows.end() ? it->second
                                     : g_measured.rows[key] = menurows::row(label, value, fixed, room, 0.010f, measureAt(kText));
}

// Shortens text to fit a width, ending in ".." (where there is only one line for it).
std::string fit(const std::string& s, float size, float width)
{
  if (measure(s, size) <= width)
    return s;
  size_t keep = std::min(s.size(), size_t(std::max(1, int(width / (size * 0.24f)))));
  auto whole = [&] {
    while (keep > 0 && keep < s.size() && (static_cast<unsigned char>(s[keep]) & 0xC0) == 0x80)
      --keep; // don't cut a UTF-8 character in half
  };
  whole();
  while (keep > 1 && measure(s.substr(0, keep) + "..", size) > width)
    --keep, whole();
  return s.substr(0, keep) + "..";
}

// "Case notes..." opens a page: the arrow says so, and the dots look like text that was cut off.
std::string withoutDots(std::string s)
{
  for (const char* dots : {"...", "\xE2\x80\xA6"}) // ("…": a translation's)
    while (s.size() > 3 && s.compare(s.size() - 3, 3, dots) == 0)
      s.resize(s.size() - 3);
  return s;
}

// A soft shadow under a card: two dark rectangles a little down and to the right.
void shadow(float x, float y, float w, float h)
{
  drawRect(x + 0.0045f, y + 0.006f, w, h, 0x00000040);
  drawRect(x + 0.0025f, y + 0.0035f, w, h, kShadow);
}

// The light bar: red and blue halves that flash in turn, like a patrol car's.
void lightBar(float x, float y, float w, float h)
{
  const double t = core::now();
  const bool phase = std::fmod(t, 0.9) < 0.45;
  const uint32_t red = phase ? 0xFF3B3BFF : 0x7A1C1CFF, blue = phase ? 0x24408CFF : 0x3D7BFFFF;
  drawRect(x, y, w * 0.5f, h, red);
  drawRect(x + w * 0.5f, y, w * 0.5f, h, blue);
}

Items current(Level& lv)
{
  Items items;
  if (lv.page.build)
    lv.page.build(items);
  return items;
}

void fixSelection(Level& lv, const Items& items, int dir)
{
  const int n = int(items.size());
  if (n == 0)
  {
    lv.sel = 0;
    return;
  }
  lv.sel = std::max(0, std::min(n - 1, lv.sel));
  for (int tries = 0; tries < n && items[size_t(lv.sel)].header; ++tries)
    lv.sel = (lv.sel + (dir >= 0 ? 1 : -1) + n) % n;
}

// A label without what changes in it: "Release units (2)" -> "Release units ", "Interact: Ana Ruiz" -> "Interact".
std::string stem(const std::string& label)
{
  std::string s;
  for (char c : label)
  {
    if (c == ':' || c == '(')
      break;
    if (c < '0' || c > '9')
      s += c;
  }
  return s;
}

void remember(Level& lv, const Items& items)
{
  if (lv.sel < 0 || lv.sel >= int(items.size()))
    return;
  lv.label = items[size_t(lv.sel)].label;
  lv.nth = 0;
  for (int i = 0; i < lv.sel; ++i)
    lv.nth += items[size_t(i)].label == lv.label ? 1 : 0;
}

// Rows come and go while a page is open (a call comes in, a prisoner is booked): the highlight stays on the row it was
// on, wherever that is now. FALSE: that row is gone (the highlight is then on another one).
bool follow(Level& lv, const Items& items)
{
  if (lv.label.empty())
    return true;
  auto same = [&](int i, bool exact) {
    const Item& it = items[size_t(i)];
    return !it.header && (exact ? it.label == lv.label : !stem(lv.label).empty() && stem(it.label) == stem(lv.label));
  };
  int seen = 0;
  for (int i = 0; i < int(items.size()); ++i)
    if (same(i, true) && seen++ == lv.nth)
    {
      lv.sel = i;
      return true;
    }
  // Its text changed (a count, a name): the row like it nearest to where it was.
  int best = -1;
  for (int i = 0; i < int(items.size()); ++i)
    if (same(i, false) && (best < 0 || std::abs(i - lv.sel) < std::abs(best - lv.sel)))
      best = i;
  if (best < 0)
    return false;
  lv.sel = best;
  return true;
}

void move(Level& lv, const Items& items, int dir)
{
  const int n = int(items.size());
  if (n == 0)
    return;
  for (int tries = 0; tries < n; ++tries)
  {
    lv.sel = (lv.sel + dir + n) % n;
    if (!items[size_t(lv.sel)].header)
      break;
  }
}
}

Item action(std::string label, std::string desc, std::function<void()> fn)
{
  Item it;
  it.label = std::move(label);
  it.desc = std::move(desc);
  it.select = std::move(fn);
  return it;
}

Item info(std::string label, std::function<std::string()> value, std::string desc)
{
  Item it;
  it.label = std::move(label);
  it.desc = std::move(desc);
  it.value = std::move(value);
  return it;
}

Item toggle(std::string label, bool* v, std::string desc, std::function<void()> changed)
{
  Item it;
  it.label = std::move(label);
  it.desc = std::move(desc);
  it.value = [v] {
    return std::string(*v ? "ON" : "OFF");
  };
  it.select = [v, changed] {
    *v = !*v;
    if (changed)
      changed();
  };
  it.adjust = [v, changed](int) {
    *v = !*v;
    if (changed)
      changed();
  };
  return it;
}

Item number(std::string label, int* v, int lo, int hi, int step, const char* unit, std::string desc,
            std::function<void()> changed)
{
  Item it;
  it.label = std::move(label);
  it.desc = std::move(desc);
  const std::string u = unit ? unit : "";
  it.value = [v, u] {
    return "< " + std::to_string(*v) + u + " >";
  };
  it.adjust = [v, lo, hi, step, changed](int dir) {
    *v = std::max(lo, std::min(hi, *v + dir * step));
    if (changed)
      changed();
  };
  return it;
}

Item choice(std::string label, std::vector<std::string> options, int* index, std::string desc,
            std::function<void(int)> chosen)
{
  Item it;
  it.label = std::move(label);
  it.desc = std::move(desc);
  const int n = int(options.size());
  it.value = [options, index, n] {
    if (n == 0)
      return std::string();
    *index = std::max(0, std::min(n - 1, *index));
    return "< " + options[size_t(*index)] + " >";
  };
  it.adjust = [index, n](int dir) {
    if (n > 0)
      *index = (*index + dir + n) % n;
  };
  if (chosen)
    it.select = [index, chosen] {
      chosen(*index);
    };
  return it;
}

Item link(std::string label, std::string desc, std::function<void()> openFn)
{
  Item it;
  it.label = std::move(label);
  it.desc = std::move(desc);
  it.select = std::move(openFn);
  it.value = [] {
    return std::string(">");
  };
  return it;
}

Item section(std::string label)
{
  Item it;
  it.label = std::move(label);
  it.header = true;
  return it;
}

Item field(std::string label, std::string* text, std::string hint, std::string desc, std::function<void()> submit)
{
  Item it;
  it.label = std::move(label);
  it.text = text;
  it.hint = std::move(hint);
  it.desc = std::move(desc);
  it.select = std::move(submit);
  return it;
}

Item colored(Item it, uint32_t color)
{
  it.color = color;
  return it;
}

void open(const Page& root)
{
  g_root = root;
  g_stack.clear();
  g_stack.push_back({root});
  g_open = true;
  ++g_opened;
}

void show(const Page& page)
{
  g_stack.clear();
  g_stack.push_back({page});
  g_open = true;
}

void push(const Page& page)
{
  g_stack.push_back({page});
  g_open = true;
}

void pop()
{
  if (g_stack.size() > 1)
    g_stack.pop_back();
  else
    close();
}

void close()
{
  g_open = false;
}

bool isOpen()
{
  return g_open;
}

std::string pageTitle()
{
  return g_open && !g_stack.empty() ? g_stack.back().page.title : std::string();
}

int selectedRow()
{
  return g_open && !g_stack.empty() ? g_stack.back().sel : -1;
}

void setHost(const Host* host)
{
  g_host = host;
}

void dropPages()
{
  g_stack.clear();
}

bool menuUp()
{
  return g_open && !g_host;
}

int opened()
{
  return g_opened;
}

void keepFromGame()
{
  if (!g_open)
    return;
  if (g_host && g_host->block)
    g_host->block();
  else
  {
    if (!input::keepMenuKeys())
      blockGameInput(VH_BLOCK_KEYBOARD);
    input::keepPad();
  }
}

void park()
{
  g_parked.swap(g_stack);
  g_stack.clear();
  g_stack.push_back({g_root}); // the menu key works meanwhile
  g_open = false;
}

bool unpark()
{
  if (g_parked.empty() || g_open)
    return false;
  g_stack.swap(g_parked);
  g_parked.clear();
  return g_open = true;
}

void dropParked()
{
  g_parked.clear();
}

bool hintsUp()
{
  return g_hintLevel > 0.f;
}

void toggle()
{
  if (!g_open)
  {
    g_stack.clear();
    g_stack.push_back({g_root});
    ++g_opened;
  }
  g_open = !g_open;
  radio::sfx(g_open ? radio::Sfx::Open : radio::Sfx::Close);
}

void panel(float x, float y, float w, const std::vector<std::pair<std::string, uint32_t>>& lines, float size)
{
  if (lines.empty())
    return;
  const float lineH = size * 1.35f;
  const float h = lineH * float(lines.size()) + size * 0.7f;
  std::vector<std::string> says;
  for (const auto& l : lines)
  {
    says.push_back(lang::tr(l.first));
    w = std::max(w, textWidth(says.back(), size) + 0.02f);
  }
  if (x < 0.f)
    x = 0.5f - w * 0.5f;
  shadow(x, y, w, h);
  drawRect(x, y, w, h, kPanel);
  drawRect(x, y, 0.003f, h, kBlue);
  drawRect(x, y, w, 0.0015f, 0xFFFFFF18);
  float ly = y + size * 0.35f;
  for (size_t i = 0; i < lines.size(); ++i)
  {
    drawText(says[i].c_str(), x + 0.008f, ly, size, lines[i].second, 0);
    ly += lineH;
  }
}

void hint(input::Action a, const std::string& text)
{
  if (a == input::Action::Context)
    input::contextPromptUp();
  hintRaw(input::prompt(a), text);
}

void hintRaw(const std::string& button, const std::string& text)
{
  for (const Hint& h : g_hints)
    if (h.button == button && h.text == text)
      return;
  g_hints.push_back({button, text});
}

// ---- Button icons ----
// Controller buttons drawn as the pad shows them (Xbox: coloured A B X Y, bumpers, triggers, sticks, D-pad,
// View and Menu; PlayStation: cross, circle, square, triangle, L1/R1, L2/R2), keyboard keys as key caps and the
// mouse as a mouse. Labels joined with " + " draw as a row; "Hold " in front draws as a word.
namespace
{
// Window height over width: circles stay round on any screen.
float aspect()
{
  static float s_aspect = 9.f / 16.f;
  static double s_next = 0;
  const double now = core::now();
  if (now >= s_next)
  {
    s_next = now + 2.0;
    const HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg)
      GetWindowThreadProcessId(fg, &pid);
    RECT r{};
    if (fg && pid == GetCurrentProcessId() && GetClientRect(fg, &r) && r.right > 0 && r.bottom > 0)
      s_aspect = float(r.bottom) / float(r.right);
  }
  return s_aspect;
}

void circle(float cx, float cy, float rh, uint32_t c, int n = 24)
{
  float pts[64 * 2];
  const float rw = rh * aspect();
  for (int i = 0; i < n; ++i)
  {
    const float a = 6.2831853f * float(i) / float(n);
    pts[i * 2] = cx + std::cos(a) * rw;
    pts[i * 2 + 1] = cy + std::sin(a) * rh;
  }
  drawPoly(pts, n, c);
}

void ring(float cx, float cy, float rh, float th, uint32_t c, int n = 24)
{
  const float rw = rh * aspect();
  for (int i = 0; i < n; ++i)
  {
    const float a0 = 6.2831853f * float(i) / float(n), a1 = 6.2831853f * float(i + 1) / float(n);
    drawLine(cx + std::cos(a0) * rw, cy + std::sin(a0) * rh, cx + std::cos(a1) * rw, cy + std::sin(a1) * rh, th, c);
  }
}

// A rectangle with rounded corners (radius r as a fraction of the window's height).
void rounded(float x, float y, float w, float h, float r, uint32_t c)
{
  const float rw = std::min(r * aspect(), w * 0.5f), rh = std::min(r, h * 0.5f);
  float pts[40 * 2];
  int n = 0;
  const float cx[4] = {x + w - rw, x + rw, x + rw, x + w - rw}, cy[4] = {y + rh, y + rh, y + h - rh, y + h - rh};
  n = 20;
  // Corners anticlockwise from the top right, five points each.
  for (int i = 0; i < n; ++i)
  {
    const int k = i / 5;
    const float a = 1.5707963f * float(k) + 1.5707963f * float(i % 5) / 4.f;
    pts[i * 2] = cx[k] + std::cos(a) * rw;
    pts[i * 2 + 1] = cy[k] - std::sin(a) * rh;
  }
  drawPoly(pts, n, c);
}

constexpr uint32_t kKeyFace = 0xFFFFFFFF, kKeyEdge = 0xA9B4C0FF, kKeyInk = 0x10161EFF;
constexpr uint32_t kPadBody = 0x1A1F2BFF, kPadRim = 0x5B6478FF;

bool is(const std::string& s, std::initializer_list<const char*> l)
{
  for (const char* k : l)
    if (s == k)
      return true;
  return false;
}

std::string upperOf(std::string s)
{
  for (char& c : s)
    c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// One icon. Returns its width; draws it only when draw is true. y is the top, h the height.
float glyph(const std::string& t, float x, float y, float h, bool draw)
{
  const float a = aspect();
  const float cw = h * a; // a circle's width
  const float cx = x + cw * 0.5f, cy = y + h * 0.5f, r = h * 0.5f;
  // Xbox face buttons (with the keyboard, B and Y are keys like any other)
  if (input::device() == input::Device::Pad && is(t, {"A", "B", "X", "Y"}))
  {
    if (draw)
    {
      const uint32_t col = t == "A" ? 0x5DC24BFF : t == "B" ? 0xE5483DFF : t == "X" ? 0x3B8FE8FF : 0xF2C230FF;
      circle(cx, cy, r, kPadBody);
      ring(cx, cy, r * 0.92f, h * 0.07f, col);
      drawTextFont(t.c_str(), cx, cy - h * 0.36f, h * 0.68f, col, 1, 2);
    }
    return cw;
  }
  // PlayStation face buttons
  if (is(t, {"Cross", "Circle", "Square", "Triangle"}))
  {
    if (draw)
    {
      circle(cx, cy, r, kPadBody);
      const float s = r * 0.48f, sw = s * a, th = h * 0.075f;
      if (t == "Cross")
      {
        const uint32_t c = 0x7DB4EBFF;
        drawLine(cx - sw, cy - s, cx + sw, cy + s, th, c);
        drawLine(cx - sw, cy + s, cx + sw, cy - s, th, c);
      }
      else if (t == "Circle")
        ring(cx, cy, s, th, 0xFF6B6BFF);
      else if (t == "Square")
      {
        const uint32_t c = 0xE896CCFF;
        drawLine(cx - sw, cy - s, cx + sw, cy - s, th, c);
        drawLine(cx + sw, cy - s, cx + sw, cy + s, th, c);
        drawLine(cx + sw, cy + s, cx - sw, cy + s, th, c);
        drawLine(cx - sw, cy + s, cx - sw, cy - s, th, c);
      }
      else
      {
        const uint32_t c = 0x48DDB2FF;
        drawLine(cx, cy - s, cx + sw, cy + s * 0.75f, th, c);
        drawLine(cx + sw, cy + s * 0.75f, cx - sw, cy + s * 0.75f, th, c);
        drawLine(cx - sw, cy + s * 0.75f, cx, cy - s, th, c);
      }
    }
    return cw;
  }
  // Bumpers: a flat rounded bar
  if (is(t, {"LB", "RB", "L1", "R1"}))
  {
    const float w = cw * 1.75f;
    if (draw)
    {
      rounded(x, y + h * 0.18f, w, h * 0.64f, h * 0.2f, kPadRim);
      rounded(x + h * 0.05f * a, y + h * 0.22f, w - h * 0.1f * a, h * 0.56f, h * 0.18f, kPadBody);
      drawTextFont(t.c_str(), x + w * 0.5f, y + h * 0.5f - h * 0.27f, h * 0.5f, kWhite, 1, 2);
    }
    return w;
  }
  // Triggers: taller, rounded on top
  if (is(t, {"LT", "RT", "L2", "R2"}))
  {
    const float w = cw * 1.25f;
    if (draw)
    {
      rounded(x, y, w, h, h * 0.42f, kPadRim);
      rounded(x + h * 0.05f * a, y + h * 0.05f, w - h * 0.1f * a, h * 0.9f, h * 0.38f, kPadBody);
      drawRect(x + h * 0.05f * a, y + h * 0.6f, w - h * 0.1f * a, h * 0.35f, kPadBody);
      drawTextFont(t.c_str(), x + w * 0.5f, y + h * 0.5f - h * 0.25f, h * 0.48f, kWhite, 1, 2);
    }
    return w;
  }
  // Sticks: a ring with L / R and a dot
  if (is(t, {"L3", "R3", "LS", "RS"}))
  {
    if (draw)
    {
      circle(cx, cy, r, kPadRim);
      circle(cx, cy, r * 0.8f, kPadBody);
      const std::string l(1, t[0]);
      drawTextFont(l.c_str(), cx, cy - h * 0.3f, h * 0.56f, kWhite, 1, 2);
    }
    return cw;
  }
  // View / Create: two small overlapping squares; Menu / Options: three lines
  if (is(t, {"View", "Create", "Menu", "Options"}))
  {
    if (draw)
    {
      circle(cx, cy, r, kPadBody);
      ring(cx, cy, r * 0.92f, h * 0.05f, kPadRim);
      const float s = r * 0.32f, sw = s * a, th = h * 0.05f;
      if (t == "View" || t == "Create")
      {
        drawRect(cx - sw * 1.3f, cy - s * 1.1f, sw * 1.6f, s * 1.5f, 0xFFFFFFC0);
        drawRect(cx - sw * 0.3f, cy - s * 0.4f, sw * 1.6f, s * 1.5f, kWhite);
      }
      else
        for (int i = -1; i <= 1; ++i)
          drawLine(cx - sw * 1.3f, cy + float(i) * s * 0.8f, cx + sw * 1.3f, cy + float(i) * s * 0.8f, th, kWhite);
    }
    return cw;
  }
  // D-pad: a cross, the arms you press lit
  if (t.rfind("D-pad", 0) == 0)
  {
    if (draw)
    {
      const std::string dir = t.size() > 6 ? t.substr(6) : "";
      const float arm = h * 0.34f, armW = arm * a;
      drawRect(cx - armW * 0.5f, y + h * 0.04f, armW, h * 0.92f, kPadRim);
      drawRect(cx - cw * 0.46f, cy - arm * 0.5f, cw * 0.92f, arm, kPadRim);
      const uint32_t lit = kWhite;
      auto has = [&](const char* d) { return dir.find(d) != std::string::npos; };
      if (has("up"))
        drawRect(cx - armW * 0.5f, y + h * 0.04f, armW, h * 0.3f, lit);
      if (has("down"))
        drawRect(cx - armW * 0.5f, y + h * 0.66f, armW, h * 0.3f, lit);
      if (has("left"))
        drawRect(cx - cw * 0.46f, cy - arm * 0.5f, cw * 0.3f, arm, lit);
      if (has("right"))
        drawRect(cx + cw * 0.16f, cy - arm * 0.5f, cw * 0.3f, arm, lit);
    }
    return cw;
  }
  // The mouse
  if (is(t, {"right mouse", "left mouse", "middle mouse", "Right mouse", "Left mouse", "RMB", "LMB", "Mouse"}))
  {
    const float w = cw * 0.72f;
    if (draw)
    {
      rounded(x, y, w, h, h * 0.36f, kKeyFace);
      const bool right = t[0] == 'r' || t[0] == 'R';
      const bool left = t[0] == 'l' || t[0] == 'L';
      if (right || left)
        drawRect(right ? x + w * 0.5f : x + w * 0.12f, y + h * 0.1f, w * 0.38f, h * 0.34f, kBlue);
      drawLine(x + w * 0.5f, y + h * 0.05f, x + w * 0.5f, y + h * 0.45f, h * 0.04f, kKeyEdge);
      drawLine(x + w * 0.08f, y + h * 0.45f, x + w * 0.92f, y + h * 0.45f, h * 0.04f, kKeyEdge);
    }
    return w;
  }
  // A keyboard key: a key cap with its name (arrows as arrows)
  std::string label = t;
  if (t == "Up")
    label = "\xE2\x86\x91";
  else if (t == "Down")
    label = "\xE2\x86\x93";
  else if (t == "Left")
    label = "\xE2\x86\x90";
  else if (t == "Right")
    label = "\xE2\x86\x92";
  else if (t.size() <= 3)
    label = upperOf(t);
  const float size = h * (label.size() == 1 ? 0.68f : 0.56f), face = h * 0.91f;
  const float tw = getTextWidth(label.c_str(), size);
  const float w = std::max(cw, (tw > 0.f ? tw : textWidth(label, size)) + cw * 0.5f);
  if (draw)
  {
    rounded(x, y + h * 0.1f, w, h * 0.9f, h * 0.2f, kKeyEdge); // its front edge, below the face
    rounded(x, y, w, face, h * 0.2f, kKeyFace);
    drawText(label.c_str(), x + w * 0.5f, y + face * 0.5f - size * 0.729f, size, kKeyInk, 1); // (capitals stand low: kTextUp)
  }
  return w;
}
} // namespace

float buttonIcons(const std::string& label, float x, float y, float h, bool draw)
{
  float cur = x;
  std::string rest = label;
  const float gap = h * aspect() * 0.18f;
  // "Hold X": the word, then the button
  if (rest.rfind("Hold ", 0) == 0)
  {
    const float size = h * 0.55f;
    const std::string hold = lang::tr("Hold");
    if (draw)
      drawText(hold.c_str(), cur, y + (h - size) * 0.45f, size, kWhite, 0);
    cur += measure(hold, size) + gap;
    rest = rest.substr(5);
  }
  // "Up/Down", "D-pad up/down": one icon for a D-pad pair, two keys for the arrows
  size_t at = 0;
  bool first = true;
  while (at <= rest.size())
  {
    const size_t plus = rest.find(" + ", at);
    const std::string part = rest.substr(at, plus == std::string::npos ? std::string::npos : plus - at);
    if (!first)
    {
      const float size = h * 0.55f;
      if (draw)
        drawText("+", cur + gap * 0.5f, y + (h - size) * 0.45f, size, kGrey, 0);
      cur += gap * 2.f + h * aspect() * 0.3f;
    }
    first = false;
    if (part.find('/') != std::string::npos && part.rfind("D-pad", 0) != 0)
    {
      // "Up/Down", "Left/Right": a key for each
      size_t s = 0;
      while (s <= part.size())
      {
        const size_t slash = part.find('/', s);
        cur += glyph(part.substr(s, slash == std::string::npos ? std::string::npos : slash - s), cur, y, h, draw) + gap;
        if (slash == std::string::npos)
          break;
        s = slash + 1;
      }
      cur -= gap;
    }
    else
      cur += glyph(part, cur, y, h, draw);
    if (plus == std::string::npos)
      break;
    at = plus + 3;
  }
  return cur - x;
}

void drawHints()
{
  // One capsule along the bottom of the screen: each prompt is its button (the pad's own, or the key / mouse on
  // keyboard and mouse) and what it does. It fades and rises in when the prompts change.
  // They stay for a moment after the last frame that asked for them and then fade: one frame without any (the person in
  // front of you changing, the script waiting for the game) used to take them away and fade them in again.
  static std::vector<Hint> s_shown;
  static double s_asked = -100, s_drawn = 0;
  float& s_level = g_hintLevel;
  const double now = core::now();
  const float dt = float(std::min(0.1, std::max(0.0, now - s_drawn)));
  s_drawn = now;
  if (!g_hints.empty())
  {
    s_shown.swap(g_hints);
    s_asked = now;
  }
  g_hints.clear();
  const bool asked = now - s_asked < 0.35;
  s_level = asked ? std::min(1.f, s_level + dt / 0.22f) : std::max(0.f, s_level - dt / 0.18f);
  if (s_shown.empty() || (!asked && (s_level <= 0.f || isOpen())))
  {
    s_shown.clear();
    s_level = 0.f;
    return;
  }
  const float in = 1.f - (1.f - s_level) * (1.f - s_level) * (1.f - s_level);
  auto fadeA = [&](uint32_t c) {
    const uint32_t al = uint32_t(float(c & 0xFF) * in);
    return (c & 0xFFFFFF00u) | al;
  };
  constexpr float size = 0.0172f, icon = 0.0245f, h = 0.040f, pad = 0.0085f, gap = 0.0055f, apart = 0.012f;
  auto textW = [&](const std::string& s) {
    const float w = getTextWidth(s.c_str(), size);
    return w > 0.f ? w : textWidth(s, size);
  };
  float total = pad * 2.f - apart;
  std::vector<std::string> says;
  for (const Hint& hn : s_shown)
  {
    says.push_back(lang::tr(hn.text));
    total += buttonIcons(hn.button, 0.f, 0.f, icon, false) + gap + textW(says.back()) + apart;
  }
  const float x0 = 0.5f - total * 0.5f, y = 0.902f + (1.f - in) * 0.012f;
  rounded(x0, y, total, h, 0.008f, fadeA(0x0D141BE0)); // flat, in the MDT's colour
  float x = x0 + pad;
  for (size_t i = 0; i < s_shown.size(); ++i)
  {
    const Hint& hn = s_shown[i];
    const float iw = buttonIcons(hn.button, x, y + (h - icon) * 0.5f, icon, in > 0.4f);
    drawText(says[i].c_str(), x + iw + gap, y + h * 0.5f - size * 0.729f, size, fadeA(0xFFFFFFFF), 0);
    x += iw + gap + textW(says[i]) + apart;
  }
}

void commandPanel(const std::string& title, const std::string& status,
                  const std::vector<std::pair<std::string, std::string>>& rows, int selected)
{
  // The commands for the person you hold LT on: a card on the right, drawn as the police menu is. The driver license and
  // the plate take the right side (x .70-.975, y .30-.85): while one shows, the panel stands just left of them.
  constexpr float w = 0.205f, rowH = 0.034f, edge = 0.013f, titleSize = 0.0225f, lineSize = 0.0142f;
  const bool card = hud::cardShowing();
  const float x = card ? 0.70f - w - 0.012f : 0.775f;
  // What doesn't fit on a line goes on over the next one.
  measuredTick();
  constexpr float statusH = 0.0175f;
  const std::vector<std::string> none;
  const std::vector<std::string>& says = status.empty() ? none : wrapped(lang::tr(status), lineSize, w - edge * 2.f);
  const float head = (says.empty() ? 0.046f : 0.044f) + statusH * float(says.size()) + (says.empty() ? 0.f : 0.004f);
  std::vector<const std::vector<std::string>*> texts;
  float h = head + 0.005f + 0.008f;
  for (const auto& r : rows)
  {
    const float at = edge + (r.first.empty() ? 0.f : buttonIcons(r.first, 0.f, 0.f, 0.022f, false) + 0.008f);
    texts.push_back(&wrapped(withoutDots(lang::tr(r.second)), kText, w - at - 0.024f));
    h += rowH + kLineH * float(texts.back()->size() - 1);
  }
  float y = std::min(card ? 0.30f : 0.54f, 0.965f - h);
  for (int i = 3; i > 0; --i)
  {
    const float o = 0.0022f * float(i);
    rounded(x - o * aspect(), y - o + 0.002f, w + 2.f * o * aspect(), h + 2.f * o, 0.010f + o, 0x00000022);
  }
  rounded(x, y, w, h, 0.010f, kCard);
  drawTextFont(fit(lang::tr(title, false), titleSize, w - edge * 2.f).c_str(), x + edge, y + 0.0115f, titleSize, kWhite, 0, 2);
  for (size_t k = 0; k < says.size(); ++k)
    drawTextFont(says[k].c_str(), x + edge, y + 0.0375f + statusH * float(k), lineSize, kSoftText, 0, 3);
  drawRect(x + edge, y + head, w - edge * 2.f, 0.0010f, kLine);
  y += head + 0.005f;
  for (size_t i = 0; i < rows.size(); ++i)
  {
    const auto& r = rows[i];
    const bool sel = int(i) == selected;
    const std::vector<std::string>& lines = *texts[i];
    const float tall = rowH + kLineH * float(lines.size() - 1);
    if (sel)
    {
      rounded(x + 0.006f, y + 0.001f, w - 0.012f, tall - 0.002f, 0.006f, 0xFFFFFF1C);
      rounded(x + 0.006f, y + 0.0075f, 0.0020f, tall - 0.015f, 0.002f, kBrand);
    }
    float tx = x + edge;
    if (!r.first.empty())
      tx += buttonIcons(r.first, tx, y + (rowH - 0.022f) * 0.5f, 0.022f, true) + 0.008f;
    for (size_t k = 0; k < lines.size(); ++k)
      drawText(lines[k].c_str(), tx, y + (rowH - kText) * 0.5f - kTextUp + kLineH * float(k), kText, sel ? kWhite : 0xD6DEEAFF, 0);
    if (r.second == "More...") // (it goes on to their full menu: the mark the menu's own links have)
    {
      const float cx = x + w - edge - 0.002f, cy = y + tall * 0.5f, k = 0.0055f;
      drawLine(cx - k * aspect() * 1.2f, cy - k, cx, cy, 0.0022f, sel ? kWhite : 0x5F6B7DFF);
      drawLine(cx, cy, cx - k * aspect() * 1.2f, cy + k, 0.0022f, sel ? kWhite : 0x5F6B7DFF);
    }
    y += tall;
  }
}

void worldMarker(float x, float y, const std::string& who)
{
  const std::string label = lang::tr(who, false);
  // A diamond pointing down at the person, with the name above it.
  const float s = 0.010f;
  for (int i = 0; i < 4; ++i)
  {
    const float w = s * float(4 - i) * 0.5f;
    drawRect(x - w * 0.5f - 0.0012f, y - 0.004f - float(i) * 0.004f, w + 0.0024f, 0.0045f, 0x000000A0);
    drawRect(x - w * 0.5f, y - 0.0035f - float(i) * 0.004f, w, 0.0035f, i == 0 ? 0xFFFFFFFF : kBlue);
  }
  if (!label.empty())
  {
    const float size = 0.0165f, tw = textWidth(label, size) + 0.012f, h = 0.026f, ty = y - 0.022f - h;
    shadow(x - tw * 0.5f, ty, tw, h);
    drawRect(x - tw * 0.5f, ty, tw, h, kPanel);
    drawRect(x - tw * 0.5f, ty + h - 0.002f, tw, 0.002f, kBlue);
    drawText(label.c_str(), x, ty + (h - size) * 0.5f, size, kWhite, 1);
  }
}

namespace
{
// The colour with its alpha scaled (0..1).
uint32_t fade(uint32_t c, float a)
{
  const uint32_t al = uint32_t(std::clamp(float(c & 0xFF) * a, 0.f, 255.f));
  return al == 0 ? 0 : (c & 0xFFFFFF00u) | std::max(1u, al);
}

// Dark text for a light pill.
constexpr uint32_t kInk = 0x0A1220FF;
}

void nameplate(float x, float y, const Plate& p)
{
  // Near: full size and colour; far: down to 80% and 55% opacity.
  const float d = std::max(0.f, p.distance);
  const float scale = std::clamp(1.1f - d / 70.f, 0.8f, 1.1f);
  const float a = p.focus ? 1.f : std::clamp(1.15f - d / 60.f, 0.55f, 1.f);

  const float nameSize = 0.019f * scale, subSize = 0.0138f * scale, tagSize = 0.0112f * scale;
  const float pad = 0.008f * scale, gap = 0.006f * scale;
  const std::string name = fit(lang::tr(p.name, false), nameSize, 0.20f);
  const std::string sub = fit(lang::tr(p.sub), subSize, 0.24f);
  const std::string tag = lang::tr(p.tag);
  const float nameW = measure(name, nameSize) * 0.92f;
  const float tagW = tag.empty() ? 0.f : measure(tag, tagSize) * 0.92f + 0.011f * scale;
  const float keyH = subSize * 1.3f;
  const float keyW = p.key.empty() ? 0.f : buttonIcons(p.key, 0.f, 0.f, keyH, false) + 0.005f;
  const float subW = (sub.empty() ? 0.f : measure(sub, subSize) * 0.94f) + keyW;
  const float lineW = nameW + (tagW > 0.f ? gap + tagW : 0.f);
  const float w = pad * 2.f + 0.003f + std::max(lineW, subW);
  const bool twoLines = !sub.empty() || !p.key.empty();
  // (The letters stand about 0.98 of their size below the top of their line, so the second line starts lower than that.)
  const float h = pad * 1.2f + nameSize * (twoLines ? 1.34f : 1.2f) + (twoLines ? subSize * 1.3f : 0.f);
  const float pointerH = 0.010f * scale;
  const float left = x - w * 0.5f, top = y - pointerH - h;
  const float r = 0.007f * scale;

  // The one you're facing: a soft glow round the card that breathes.
  if (p.focus)
  {
    const float breathe = 0.5f + 0.5f * float(std::sin(core::now() * 4.0));
    const float g = 0.004f + 0.002f * breathe;
    rounded(left - g * aspect() * 1.6f, top - g, w + 2.f * g * aspect() * 1.6f, h + 2.f * g, r + g,
            fade((p.accent & 0xFFFFFF00u) | 0x50u, a * (0.6f + 0.4f * breathe)));
  }
  // Card: shadow, body, a glass highlight on the top half, the accent on the left.
  rounded(left + 0.002f, top + 0.004f, w, h, r, fade(0x00000070, a));
  rounded(left, top, w, h, r, fade(0x0A1224EC, a));
  rounded(left + 0.0015f, top + 0.0015f, w - 0.003f, h * 0.46f, r, fade(0xFFFFFF0C, a));
  drawRect(left, top + r * 0.6f, 0.0028f * scale, h - r * 1.2f, fade(p.accent, a));

  // Name, then the tag as a rounded pill.
  const float tx = left + pad + 0.003f;
  const float ny = top + pad * 0.3f;
  drawTextFont(name.c_str(), tx, ny, nameSize, fade(kWhite, a), 0, 2);
  if (tagW > 0.f)
  {
    const float px = tx + nameW + gap, ph = tagSize * 1.45f, py = ny + nameSize * 0.64f - ph * 0.5f;
    rounded(px, py, tagW, ph, ph * 0.5f, fade(p.accent, a));
    drawTextFont(tag.c_str(), px + tagW * 0.5f, py + ph * 0.5f - tagSize * 0.61f, tagSize, fade(kInk, a), 1, 2);
  }
  // The line under: the button (its icon) and what's going on.
  if (twoLines)
  {
    const float ly = ny + nameSize * 1.34f;
    float lx = tx;
    if (!p.key.empty())
      lx += buttonIcons(p.key, lx, ly + subSize * 0.14f, keyH, a > 0.5f) + 0.005f;
    if (!sub.empty())
      drawTextFont(sub.c_str(), lx, ly, subSize, fade(0xB8C4D6FF, a), 0, 3);
  }
  // Pointer: a small triangle down at them.
  const float pw = 0.011f * scale;
  const float pts[6] = {x - pw * 0.5f, top + h - 0.0005f, x + pw * 0.5f, top + h - 0.0005f, x, top + h + pointerH};
  drawPoly(pts, 3, fade(p.focus ? kWhite : p.accent, a));
}

void edgeMarker(float angle, const Plate& p)
{
  // Round the screen's middle on an oval, kept inside the edges; behind you it sits at the bottom.
  const float sx = std::sin(angle), cy = std::cos(angle);
  const float x = std::clamp(0.5f + sx * 0.44f, 0.06f, 0.94f);
  const float y = std::clamp(0.5f - cy * 0.40f, 0.10f, 0.88f);
  const float size = 0.0138f;
  const std::string label = p.tag.empty() ? lang::tr(p.name, false) : lang::tr(p.tag);
  const std::string dist = lang::tr(core::distance(p.distance));
  const float h = 0.030f, disc = h * 0.5f;
  const float discW = disc * aspect() * 2.f;
  const float w = discW + 0.010f + measure(label, size) * 0.92f + 0.008f + measure(dist, size) * 0.92f + 0.012f;
  const float left = std::clamp(x - w * 0.5f, 0.01f, 0.99f - w), top = y - h * 0.5f;
  rounded(left + 0.002f, top + 0.004f, w, h, h * 0.5f, 0x00000070);
  rounded(left, top, w, h, h * 0.5f, 0x0A1224EC);
  // A disc in the marker's colour with an arrow pointing the way to them.
  const float cxd = left + discW * 0.5f + 0.002f, cyd = top + h * 0.5f;
  {
    float pts[40];
    for (int i = 0; i < 20; ++i)
    {
      const float t = 6.2831853f * float(i) / 20.f;
      pts[i * 2] = cxd + std::cos(t) * (disc - 0.002f) * aspect();
      pts[i * 2 + 1] = cyd + std::sin(t) * (disc - 0.002f);
    }
    drawPoly(pts, 20, p.accent);
  }
  const float ax = sx, ay = -cy; // the screen direction to them
  const float len = disc * 0.62f;
  const float tipX = cxd + ax * len * aspect(), tipY = cyd + ay * len;
  const float bx = cxd - ax * len * 0.55f * aspect(), by = cyd - ay * len * 0.55f;
  const float px = -ay, py = ax; // across the arrow
  const float tri[6] = {tipX, tipY, bx + px * len * 0.6f * aspect(), by + py * len * 0.6f, bx - px * len * 0.6f * aspect(),
                        by - py * len * 0.6f};
  drawPoly(tri, 3, kInk);
  const float tx = left + discW + 0.010f;
  drawTextFont(label.c_str(), tx, top + (h - size) * 0.5f - 0.0006f, size, kWhite, 0, 2);
  drawTextFont(dist.c_str(), tx + measure(label, size) * 0.92f + 0.008f, top + (h - size) * 0.5f - 0.0006f, size,
               0xB8C4D6FF, 0, 3);
}

void toast(const std::string& title, const std::vector<std::string>& lines, double seconds)
{
  // Drawn by the HUD as a report card (the old centred box is gone).
  hud::report(title, lines, seconds);
}

void tick(double)
{
  if (input::pressed(input::Action::Menu) && !g_stack.empty())
    toggle();
  // The key that closed the menu is still down for a moment: the game must not take it for its own (Esc its pause menu).
  static bool s_wasOpen = false;
  static double s_closingUntil = 0;
  if (!g_open || g_stack.empty())
  {
    if (s_wasOpen)
      s_closingUntil = core::now() + 2.0;
    s_wasOpen = false;
    if (core::now() < s_closingUntil && !input::blockHeldMenuKeys())
      s_closingUntil = 0;
    return;
  }
  s_wasOpen = true;

  keepFromGame();
  input::Nav in = input::nav();

  Level& lv = g_stack.back();
  Items items = current(lv);
  if (!follow(lv, items))
    in.ok = in.left = in.right = false; // the row you were on just went: a press meant for it does nothing
  fixSelection(lv, items, 1);
  if (g_host && g_host->input)
  {
    g_host->input(items, &lv.sel, &in);
    if (!g_open)
      return;
    fixSelection(lv, items, 1);
  }
  for (int i = 0; i < std::min(in.upN, 8); ++i)
    move(lv, items, -1);
  for (int i = 0; i < std::min(in.downN, 8); ++i)
    move(lv, items, 1);
  remember(lv, items);
  bool changed = false; // a value changed or an action ran: the page is built again to show it
  if (in.up || in.down)
    radio::sfx(radio::Sfx::Move);
  if (!items.empty())
  {
    Item& it = items[size_t(lv.sel)];
    if ((in.left || in.right) && it.adjust)
    {
      it.adjust(in.left ? -1 : 1);
      radio::sfx(radio::Sfx::Move);
      changed = true;
    }
    if (in.ok && it.select)
    {
      radio::sfx(radio::Sfx::Select);
      const size_t depth = g_stack.size();
      const Level* before = &g_stack.back();
      it.select();
      changed = true;
      if (g_stack.size() != depth || !g_open || before != &g_stack.back())
        return;
    }
  }
  if (in.back)
  {
    radio::sfx(g_stack.size() > 1 ? radio::Sfx::Back : radio::Sfx::Close);
    pop();
    return;
  }

  Level& top = g_stack.back();
  if (changed)
  {
    items = current(top);
    follow(top, items);
    fixSelection(top, items, 1);
    remember(top, items);
  }
  if (g_host)
  {
    View view;
    for (const Level& l : g_stack)
      view.path.push_back(l.page.title);
    view.items = &items;
    view.sel = top.sel;
    view.scroll = &top.scroll;
    if (g_host->draw)
      g_host->draw(view);
    return;
  }
  const int n = int(items.size());
  // The rows as they are laid out: a text too long for one line goes on over the next ones.
  measuredTick();
  struct Shown
  {
    std::string value;
    bool toggle = false, link = false;
    const menurows::Row* row = nullptr;
  };
  std::vector<Shown> rows(items.size());
  std::vector<float> heights(items.size(), kRowH);
  std::vector<bool> headings(items.size(), false);
  const float listH = kRowH * float(kVisible);
  float allH = 0.f;
  for (int i = 0; i < n; ++i)
  {
    const Item& it = items[size_t(i)];
    Shown& s = rows[size_t(i)];
    headings[size_t(i)] = it.header;
    if (!it.header)
    {
      s.value = it.value ? it.value() : std::string();
      s.toggle = s.value == "ON" || s.value == "OFF";
      s.link = s.value == ">";
      if (s.value.size() > 4 && s.value.front() == '<' && s.value.back() == '>')
        s.value = "\xE2\x80\xB9 " + lang::tr(s.value.substr(2, s.value.size() - 4)) + " \xE2\x80\xBA";
      else if (!s.toggle && !s.link)
        s.value = lang::tr(s.value);
      const std::string label = lang::tr(it.label);
      s.row = &rowOf(it.select ? withoutDots(label) : label, s.toggle || s.link ? std::string() : s.value,
                     s.toggle ? 0.030f : s.link ? 0.012f : 0.f, kW - kEdge * 2.f);
      heights[size_t(i)] = std::min(listH, kRowH + kLineH * float(s.row->lines - 1));
    }
    else
      heights[size_t(i)] = it.label.empty() ? kGapH : kHeadRowH;
    allH += heights[size_t(i)];
  }
  int visible = menurows::window(heights, headings, top.sel, listH, &top.scroll);
  const bool more = visible < n;
  while (more && visible > 1 && top.scroll + visible < n && headings[size_t(top.scroll + visible - 1)] && top.sel < top.scroll + visible - 1)
    --visible; // a heading at the bottom without its rows
  float shownH = 0.f;
  for (int i = top.scroll; i < top.scroll + visible; ++i)
    shownH += heights[size_t(i)];

  // ---- Drawing ----
  const double now = core::now();
  static double s_lastFrame = 0, s_openAt = 0;
  if (now - s_lastFrame > 0.3)
    s_openAt = now;
  s_lastFrame = now;
  const float openT = std::min(1.f, float(now - s_openAt) / 0.2f);
  const float slide = 1.f - (1.f - openT) * (1.f - openT) * (1.f - openT);
  const float X = kX - (1.f - slide) * 0.035f;
  const float footH = 0.036f;
  constexpr float descSize = 0.0152f, descLineH = 0.0195f;
  const auto* description = n > 0 && !items[size_t(top.sel)].desc.empty()
      ? &wrapped(lang::tr(items[size_t(top.sel)].desc), descSize, kW - kEdge * 2.f)
      : nullptr;
  const float descH = description ? descLineH * float(description->size()) + 0.012f : 0.f;
  const float rowsTop = kY + kHeaderH + 0.004f;
  const float totalH = kHeaderH + 0.004f + shownH + 0.008f + descH + footH;
  const float r = 0.010f;

  // Card and its shadow.
  for (int i = 3; i > 0; --i)
  {
    const float o = 0.0022f * float(i);
    rounded(X - o * aspect(), kY - o + 0.002f, kW + 2.f * o * aspect(), totalH + 2.f * o, r + o, 0x00000022);
  }
  rounded(X, kY, kW, totalH, r, kCard);

  // The seal, the page and, under it, where you are: your department and unit on the first page, the pages before it on others.
  {
    constexpr float sealH = 0.044f, titleSize = 0.0225f, lineSize = 0.0142f;
    const bool first = g_stack.size() == 1;
    cards::picture("seal", X + kEdge - 0.002f, kY + (kHeaderH - sealH) * 0.5f, sealH * aspect(), sealH, 1.f);
    const float tx = X + kEdge + sealH * aspect() + 0.006f, room = X + kW - kEdge - tx;
    std::string line = first ? (top.page.line ? top.page.line() : std::string(MOD_NAME)) : std::string();
    for (size_t k = 0; k + 1 < g_stack.size(); ++k)
      line += (line.empty() ? "" : "  \xE2\x80\xBA  ") + (g_stack[k].page.line ? std::string(MOD_NAME) : lang::tr(g_stack[k].page.title));
    while (line.size() > 8 && measure(line, lineSize) > room)
    {
      // Cut from the front on a whole character (the "›" between pages is three bytes).
      size_t at = std::min(line.size(), size_t(line.rfind("..", 0) == 0 ? 3 : 1));
      while (at < line.size() && (static_cast<unsigned char>(line[at]) & 0xC0) == 0x80)
        ++at;
      line = ".." + line.substr(at);
    }
    const std::string title = fit(first && top.page.line ? std::string(MOD_NAME) : lang::tr(top.page.title), titleSize, room);
    drawTextFont(title.c_str(), tx, kY + 0.0125f, titleSize, kWhite, 0, 2);
    drawTextFont(line.c_str(), tx, kY + 0.0375f, lineSize, kSoftText, 0, 3);
    drawRect(X + kEdge, kY + kHeaderH - 0.001f, kW - kEdge * 2.f, 0.0010f, kLine);
  }
  float y = rowsTop;

  // Bind the highlight to the current row, including after paging or wrapping.
  float selTarget = rowsTop;
  for (int i = top.scroll; i < top.sel && i < n; ++i)
    selTarget += heights[size_t(i)];
  const float selH = n > 0 ? heights[size_t(top.sel)] : kRowH;
  if (n > 0 && !items[size_t(top.sel)].header)
  {
    const float w = kW - 0.012f - (more ? 0.006f : 0.f);
    rounded(X + 0.006f, selTarget + 0.001f, w, selH - 0.002f, 0.006f, 0xFFFFFF1C);
    rounded(X + 0.006f, selTarget + 0.0075f, 0.0020f, selH - 0.015f, 0.002f, kBrand);
  }

  for (int i = top.scroll; i < top.scroll + visible; ++i)
  {
    const Item& it = items[size_t(i)];
    const float rowH = heights[size_t(i)];
    const bool sel = i == top.sel;
    if (it.header)
    {
      // A section: small caps with room above, no line.
      const std::string caps = lang::upper(lang::tr(it.label));
      const float hs = 0.0122f;
      if (!caps.empty())
        drawTextFont(caps.c_str(), X + kEdge, y + rowH - hs - 0.0065f, hs, kSoftText, 0, 2);
    }
    else
    {
      const uint32_t col = sel ? kWhite : (it.color ? it.color : 0xD6DEEAFF);
      const float right = X + kW - kEdge;
      const Shown& s = rows[size_t(i)];
      const float text = y + (kRowH - kText) * 0.5f - kTextUp;
      for (size_t k = 0; k < s.row->label.size(); ++k)
        drawText(s.row->label[k].c_str(), X + kEdge, text + kLineH * float(k), kText, col, 0);
      if (s.toggle)
      {
        const bool onv = s.value == "ON";
        const float ph = 0.0165f, pw = ph * 1.9f * aspect(), px = right - pw, py = y + (rowH - ph) * 0.5f, k = ph * 0.5f;
        rounded(px, py, pw, ph, k, onv ? 0x7C3AEDFF : 0x3A4350FF);
        circle(onv ? px + pw - k * aspect() : px + k * aspect(), py + k, k - 0.0024f, onv ? kWhite : 0xAEB8C6FF);
      }
      else if (s.link)
      {
        const float cx = right - 0.004f, cy = y + rowH * 0.5f, k = 0.0055f;
        drawLine(cx - k * aspect() * 1.2f, cy - k, cx, cy, 0.0022f, sel ? kWhite : 0x5F6B7DFF);
        drawLine(cx, cy, cx - k * aspect() * 1.2f, cy + k, 0.0022f, sel ? kWhite : 0x5F6B7DFF);
      }
      else
        for (size_t k = 0; k < s.row->value.size(); ++k)
          drawText(s.row->value[k].c_str(), right, text + kLineH * float(s.row->valueFrom + int(k)), kText,
                   sel ? kWhite : kSoftText, 2);
      // A fine line under a row of several lines: where the next one begins.
      if (s.row->lines > 1 && !sel && i + 1 < top.scroll + visible && !items[size_t(i + 1)].header && i + 1 != top.sel)
        drawRect(X + 0.014f, y + rowH, kW - 0.030f, 0.0010f, 0xFFFFFF14);
    }
    y += rowH;
  }
  // A slim scrollbar when the page runs past the screen.
  if (more)
  {
    float above = 0.f;
    for (int i = 0; i < top.scroll; ++i)
      above += heights[size_t(i)];
    const float trackY = rowsTop + 0.004f, trackH = shownH - 0.008f;
    drawRect(X + kW - 0.007f, trackY, 0.0022f, trackH, 0xFFFFFF14);
    const float thumbH = std::max(0.02f, trackH * shownH / allH);
    const float thumbY = trackY + (trackH - thumbH) * above / std::max(0.001f, allH - shownH);
    rounded(X + kW - 0.0075f, thumbY, 0.0032f, thumbH, 0.002f, 0xFFFFFF50);
  }
  y = rowsTop + shownH + 0.008f;
  drawRect(X + kEdge, y - 0.002f, kW - kEdge * 2.f, 0.0010f, kLine);

  // What the row does, then the buttons.
  if (description)
  {
    float ly = y + 0.007f;
    for (const std::string& line : *description)
    {
      drawText(line.c_str(), X + kEdge, ly, descSize, 0xB4BFCEFF, 0);
      ly += descLineH;
    }
    y += descH;
  }

  // Button help for the device you're using.
  const bool canAdjust = n > 0 && items[size_t(top.sel)].adjust;
  std::vector<std::pair<std::string, std::string>> help = {{input::promptOk(), lang::tr("select")}, {input::promptBack(), lang::tr("back")}};
  if (canAdjust)
    help.push_back({input::promptAdjust(), lang::tr("change")});
  {
    constexpr float icon = 0.0185f, size = 0.0138f;
    float hx = X + kEdge;
    for (const auto& hp : help)
    {
      hx += buttonIcons(hp.first, hx, y + (footH - icon) * 0.5f, icon, true) + 0.004f;
      drawTextFont(hp.second.c_str(), hx, y + (footH - size) * 0.5f, size, kSoftText, 0, 3);
      hx += measure(hp.second, size) + 0.012f;
    }
  }
}
}
