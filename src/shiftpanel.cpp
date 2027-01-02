#include "shiftpanel.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "cards.h"
#include "lang.h"
#include "langrules.h"
#include "menurows.h"
#include "shiftstage.h"

namespace shiftpanel
{
namespace
{
constexpr uint32_t kBrand = 0x8B5CF6FF, kWhite = 0xFFFFFFFF, kSoft = 0xB9C5D8FF, kDim = 0x8593AAFF, kInk = 0x141007FF;
constexpr uint32_t kNight = 0x060B16FF, kPick = 0xFFFFFF24;

// Down the page, in window heights.
constexpr float kLeft = 0.046f, kRight = 0.572f; // the choices' own margins
constexpr float kTop = 0.056f, kHead = 0.112f, kHeadH = 0.096f, kRankY = 0.222f, kRows = 0.262f, kRowH = 0.0480f;
constexpr float kHeadShare = 0.86f, kNote = 0.074f; // a heading, of a row's height; the room for the lines over the button
constexpr float kSubRows = 0.196f, kSubNote = 0.076f; // a page behind the first: its rows, and room for the lines under them
constexpr float kValueX = 0.150f;                // a row's value, from its label
constexpr float kButtonY = 0.800f, kButtonH = 0.060f, kFootY = 0.888f;
constexpr float kHeadText = 0.047f, kValueText = 0.0208f, kLabelText = 0.0168f, kNoteText = 0.0162f;

// ---- Everything goes through these, so that it can be drawn again while the main script waits ----
struct Cmd
{
  enum Kind
  {
    kRect,
    kText,
    kPoly,
    kLine,
    kSeal
  } kind;
  float a = 0, b = 0, c = 0, d = 0, e = 0;
  uint32_t color = 0;
  int align = 0, font = 0;
  std::string text;
  std::vector<float> points;
};
std::vector<Cmd> g_cmds;

void run(const Cmd& c)
{
  switch (c.kind)
  {
  case Cmd::kRect: drawRect(c.a, c.b, c.c, c.d, c.color); break;
  case Cmd::kText:
    if (c.font)
      drawTextFont(c.text.c_str(), c.a, c.b, c.c, c.color, c.align, c.font);
    else
      drawText(c.text.c_str(), c.a, c.b, c.c, c.color, c.align);
    break;
  case Cmd::kSeal: cards::picture("seal", c.a, c.b, c.c, c.d, float(c.color & 0xFF) / 255.f); break;
  case Cmd::kPoly: drawPoly(c.points.data(), int(c.points.size() / 2), c.color); break;
  case Cmd::kLine: drawLine(c.a, c.b, c.c, c.d, c.e, c.color); break;
  }
}

void put(Cmd c)
{
  if (!(c.color & 0xFF))
    return;
  run(c);
  g_cmds.push_back(std::move(c));
}

uint32_t faded(uint32_t color, float a)
{
  return (color & 0xFFFFFF00u) | uint32_t(float(color & 0xFF) * std::max(0.f, std::min(1.f, a)));
}

float across(float heights) // a length in window heights as a share of its width
{
  return heights / aspect();
}

void rect(float x, float y, float w, float h, uint32_t color)
{
  Cmd c{Cmd::kRect};
  c.a = x, c.b = y, c.c = w, c.d = h, c.color = color;
  put(std::move(c));
}

void text(const std::string& s, float x, float y, float size, uint32_t color, int align = 0, int font = 0)
{
  if (s.empty())
    return;
  Cmd c{Cmd::kText};
  c.a = x, c.b = y, c.c = size, c.color = color, c.align = align, c.font = font, c.text = s;
  put(std::move(c));
}

void poly(std::vector<float> points, uint32_t color)
{
  Cmd c{Cmd::kPoly};
  c.points = std::move(points), c.color = color;
  put(std::move(c));
}

void line(float x1, float y1, float x2, float y2, float width, uint32_t color)
{
  Cmd c{Cmd::kLine};
  c.a = x1, c.b = y1, c.c = x2, c.d = y2, c.e = width, c.color = color;
  put(std::move(c));
}

void rounded(float x, float y, float w, float h, float r, uint32_t color)
{
  const float rw = std::min(across(r), w * 0.5f), rh = std::min(r, h * 0.5f);
  const float cx[4] = {x + w - rw, x + rw, x + rw, x + w - rw}, cy[4] = {y + rh, y + rh, y + h - rh, y + h - rh};
  std::vector<float> p;
  p.reserve(40);
  for (int i = 0; i < 20; ++i)
  {
    const float a = 1.5707963f * float(i / 5) + 1.5707963f * float(i % 5) / 4.f;
    p.push_back(cx[i / 5] + std::cos(a) * rw);
    p.push_back(cy[i / 5] - std::sin(a) * rh);
  }
  poly(std::move(p), color);
}

// ‹ (way -1) or › (way 1)
void arrow(float x, float y, float size, int way, uint32_t color)
{
  const float dx = across(size) * 0.55f * float(way);
  line(x - dx, y - size, x, y, 0.0030f, color);
  line(x, y, x - dx, y + size, 0.0030f, color);
}

void seal(float x, float y, float h)
{
  Cmd c{Cmd::kSeal};
  c.a = x, c.b = y, c.c = across(h), c.d = h, c.color = kWhite;
  put(std::move(c));
}

// The row you're on, as in the police menu: lighter, with a purple bar at its left.
void picked(float x, float y, float w, float h)
{
  rounded(x - across(0.014f), y, w + across(0.028f), h, 0.008f, kPick);
  rounded(x - across(0.014f), y + h * 0.16f, across(0.0050f), h * 0.68f, 0.0025f, kBrand);
}

// Darker behind a piece of text, without an edge: the picture shows through.
void glow(float x, float y, float w, float h)
{
  constexpr int kLayers = 9;
  for (int i = 0; i < kLayers; ++i)
  {
    const float in = float(i) / float(kLayers) * 0.42f;
    rounded(x + w * in * 0.5f, y + h * in, w - w * in * 0.5f, h - h * in * 2.f, h * 0.45f, faded(kNight, 0.085f));
  }
}

// ---- Text, measured once ----
std::unordered_map<std::string, float> g_words;
std::unordered_map<std::string, std::vector<std::string>> g_notes;
float g_check = -1.f;

float measure(const std::string& s, float size)
{
  const std::string key = core::fmt("%.5f|", size) + s;
  const auto it = g_words.find(key);
  if (it != g_words.end())
    return it->second;
  const float w = getTextWidth(s.c_str(), size);
  return g_words[key] = w > 0.f ? w : langrules::width(s) * size * 0.31f;
}

void measuredTick() // (the window's size changed, or there's too much of it)
{
  const float now = getTextWidth("Leonida 0123", kValueText);
  if (std::fabs(now - g_check) > 1e-6f || g_words.size() > 3000 || g_notes.size() > 200)
    g_words.clear(), g_notes.clear();
  g_check = now;
}

// As big as fits, down to 60%.
float sized(const std::string& s, float size, float room)
{
  const float w = measure(s, size);
  return w <= room ? size : std::max(size * 0.60f, size * room / w);
}

const std::vector<std::string>& wrapped(const std::string& s, float size, float width)
{
  const std::string key = core::fmt("%.5f|%.4f|", size, width) + s;
  const auto it = g_notes.find(key);
  return it != g_notes.end() ? it->second : g_notes[key] = menurows::wrap(s, width, [size](const std::string& t) { return measure(t, size); });
}

// What a row shows: its value without the arrows.
struct Shown
{
  std::string value;
  bool both = false, toggle = false;
};
Shown shownOf(const ui::Item& it)
{
  Shown s;
  s.value = it.value ? it.value() : std::string();
  s.toggle = s.value == "ON" || s.value == "OFF";
  if (s.value.size() > 4 && s.value.front() == '<' && s.value.back() == '>')
    s.value = s.value.substr(2, s.value.size() - 4), s.both = true;
  s.value = lang::tr(s.value);
  return s;
}

// Three dots, one after the other.
void dots(float x, float y, float size, uint32_t color, double now)
{
  for (int i = 0; i < 3; ++i)
  {
    const float t = float(std::fmod(now * 1.6 + 3.0 - double(i) * 0.22, 1.0));
    rounded(x + across(size * 1.9f) * float(i), y, across(size), size, size * 0.5f, faded(color, t < 0.5f ? 1.f : 0.35f));
  }
}

void backdrop()
{
  // One on top of the other from the widest in, each as dark as brings the whole to a smooth curve: side by side their
  // edges would show as stripes.
  const float full = across(shiftstage::kPanel), soft = across(0.26f);
  constexpr int kLayers = 36;
  constexpr float kDark = 0.90f;
  float before = 0.f;
  for (int i = 1; i <= kLayers; ++i)
  {
    const float t = float(i) / float(kLayers), dark = kDark * t * t * (3.f - 2.f * t);
    rect(0.f, 0.f, full + soft * (1.f - t), 1.f, faded(kNight, 1.f - (1.f - dark) / (1.f - before)));
    before = 1.f - (1.f - before) * (1.f - float(int(255.f * (1.f - (1.f - dark) / (1.f - before)))) / 255.f);
  }
}

void hints(float x, float right, const Info& info, bool sub)
{
  const bool pad = input::device() == input::Device::Pad;
  std::vector<std::pair<std::string, std::string>> help = {
      {pad ? "D-pad \xE2\x80\xB9 \xE2\x80\xBA" : "\xE2\x80\xB9 \xE2\x80\xBA", "change"}, {pad ? input::promptBack() : "Esc", sub ? "back" : "leave"}};
  if (info.canLook)
    help.push_back({pad ? "Right stick" : "Mouse", "turn"});
  const float size = 0.0152f, h = 0.026f;
  for (auto& e : help)
  {
    const std::string key = lang::tr(e.first), what = lang::tr(e.second);
    const float kw = measure(key, size) + across(0.018f), ww = measure(what, size);
    if (x + kw + across(0.008f) + ww > right)
      break;
    rounded(x, kFootY, kw, h, 0.005f, 0xE9EEF5FF);
    text(key, x + kw * 0.5f, kFootY + (h - size) * 0.5f - 0.001f, size, 0x0E1626FF, 1);
    text(what, x + kw + across(0.008f), kFootY + (h - size) * 0.5f - 0.001f, size, kSoft);
    x += kw + ww + across(0.030f);
  }
}
} // namespace

float aspect()
{
  static float s_aspect = 16.f / 9.f;
  static double s_next = 0;
  const double now = core::now();
  if (now >= s_next)
  {
    s_next = now + 1.0;
    DWORD pid = 0;
    const HWND fg = GetForegroundWindow();
    if (fg)
      GetWindowThreadProcessId(fg, &pid);
    RECT r{};
    if (fg && pid == GetCurrentProcessId() && GetClientRect(fg, &r) && r.right > 0 && r.bottom > 0)
      s_aspect = float(r.right) / float(r.bottom);
  }
  return s_aspect;
}

void draw(const ui::View& view, const Info& info, float shade, double now)
{
  g_cmds.clear();
  if (!view.items || view.items->empty())
    return;
  measuredTick();
  const ui::Items& items = *view.items;
  const int last = int(items.size()) - 1;
  if (shade > 0.f)
    rect(0.f, 0.f, 1.f, 1.f, faded(0x04070EFF, shade));
  backdrop();
  const float x = across(kLeft), right = across(kRight), w = right - x;
  const bool sub = view.path.size() > 1; // a page behind the first

  // Who you are on the radio.
  seal(x, kTop, 0.040f);
  text(lang::tr(sub ? view.path.back() : "Start of shift"), x + across(0.050f), kTop + 0.0100f, 0.0190f, kSoft);
  text(info.callsign, right, kTop + 0.0090f, 0.0210f, kWhite, 2, 2);

  // The agency, as the headline, and where its shift starts.
  {
    const ui::Item& it = items[0];
    const Shown s = shownOf(it);
    const bool sel = view.sel == 0, turns = bool(it.adjust);
    if (sel)
      picked(x, kHead, w, kHeadH);
    // (Career mode: left and right do nothing here. That's said all the time, not only with this row picked.)
    const std::string tag = sub || it.hint.empty() ? std::string() : lang::tr(it.hint);
    const float tagW = tag.empty() ? 0.f : measure(tag, 0.0145f) + across(0.016f);
    const float room = w - across(turns ? 0.060f : tag.empty() ? 0.f : 0.040f) - tagW;
    const float size = std::min(kHeadText, sized(s.value, kHeadText * 0.92f, room) / 0.92f);
    text(s.value, x, kHead + 0.0100f + (kHeadText - size) * 0.5f, size, kWhite, 0, 2);
    const float cy = kHead + 0.0100f + kHeadText * 0.5f;
    if (turns)
    {
      arrow(right - across(0.034f), cy, 0.0105f, -1, sel ? kWhite : kDim);
      arrow(right - across(0.004f), cy, 0.0105f, 1, sel ? kWhite : kDim);
    }
    if (!tag.empty())
    {
      const float th = 0.0245f, tx = right - tagW - across(0.022f);
      rounded(tx, cy - th * 0.5f, tagW, th, 0.006f, 0xFFB84AFF);
      text(tag, tx + tagW * 0.5f, cy - 0.0145f * 0.62f, 0.0145f, kInk, 1);
      arrow(right - across(0.004f), cy, 0.0095f, 1, 0xFFB84AFF);
      const std::string how = lang::tr("Another department? Pick this to transfer, or turn off Career mode below.");
      text(how, x, kHead + kHeadH - 0.0290f, sized(how, 0.0165f, w), 0xFFB84AFF);
    }
    else if (!sub)
    {
      const std::string count = info.of > 1 ? core::fmt("%d / %d", info.number, info.of) : std::string();
      const std::string where = lang::tr(info.place.empty() ? "Where you're standing" : info.place);
      const float ts = 0.0165f, ty = kHead + kHeadH - 0.0290f;
      text(where, x, ty, sized(where, ts, w - measure(count, ts) - across(0.020f)), kSoft);
      text(count, right, ty, ts, kDim, 2);
    }
  }

  // Career mode: how far you are.
  if (!info.rank.empty())
  {
    text(lang::tr(info.rank), x, kRankY, 0.0170f, kWhite);
    text(lang::tr(info.next), right, kRankY + 0.0010f, 0.0155f, kSoft, 2);
    rounded(x, kRankY + 0.0260f, w, 0.0050f, 0.0025f, 0xFFFFFF1E);
    rounded(x, kRankY + 0.0260f, std::max(across(0.005f), w * std::max(0.f, std::min(1.f, info.part))), 0.0050f, 0.0025f, kBrand);
  }

  // The choices, under small headings. As tall as there's room for.
  const float top = sub ? kSubRows : info.rank.empty() ? kRankY : kRows;
  int heads = 0;
  for (int i = 1; i < last; ++i)
    heads += items[size_t(i)].header ? 1 : 0;
  const float room = kButtonY - (sub ? kSubNote : kNote) - top;
  const float rowH = std::min(kRowH, room / (float(std::max(1, last - 1 - heads)) + float(heads) * kHeadShare));
  float y = top;
  for (int i = 1; i < last; ++i)
  {
    const ui::Item& it = items[size_t(i)];
    if (it.header)
    {
      const float h = rowH * kHeadShare;
      text(lang::upper(lang::tr(it.label)), x, y + h - 0.0225f, 0.0135f, kDim);
      y += h;
      continue;
    }
    const Shown s = shownOf(it);
    const bool sel = i == view.sel;
    if (sel)
      picked(x, y + 0.0015f, w, rowH - 0.003f);
    const float mid = y + rowH * 0.5f, vx = x + across(kValueX);
    {
      const std::string label = lang::tr(it.label);
      const float size = sized(label, kLabelText, across(kValueX - 0.012f));
      text(label, x, mid - size * 0.62f, size, sel ? 0xDDE3EDFF : kDim);
    }
    float space = right - vx - across(0.030f);
    if (s.toggle)
    {
      const bool on = s.value == lang::tr("ON");
      const float ph = 0.024f, pw = across(0.044f), dot = 0.017f;
      rounded(right - pw, mid - ph * 0.5f, pw, ph, ph * 0.5f, on ? kBrand : 0x3E495CFF);
      rounded(on ? right - across(dot + 0.0035f) : right - pw + across(0.0035f), mid - dot * 0.5f, across(dot), dot, dot * 0.5f, on ? kWhite : 0xB4BDCBFF);
    }
    else
    {
      if (!it.hint.empty())
      {
        const std::string tag = lang::tr(it.hint);
        const float ts = 0.0145f, tw = measure(tag, ts) + across(0.016f), th = 0.0245f;
        const float tx = right - tw - (sel ? across(0.050f) : 0.f);
        rounded(tx, mid - th * 0.5f, tw, th, 0.006f, 0xFFB84AFF);
        text(tag, tx + tw * 0.5f, mid - ts * 0.62f, ts, kInk, 1);
        space = tx - vx - across(0.010f);
      }
      else if (sel)
        space -= across(0.022f);
      const float size = sized(s.value, kValueText, space);
      text(s.value, vx, mid - size * 0.62f, size, it.hint.empty() ? sel ? kWhite : 0xE6ECF6FF : 0xC3CBD8FF);
    }
    if (!sub && !s.toggle && !it.adjust && it.select) // (it opens a page)
      arrow(right - across(0.004f), mid, 0.0080f, 1, sel ? kWhite : kDim);
    if (sel && !s.toggle && it.adjust)
    {
      arrow(right - across(0.030f), mid, 0.0080f, -1, kWhite);
      arrow(right - across(0.004f), mid, 0.0080f, 1, kWhite);
    }
    y += rowH;
  }

  // What the row does, in a line or two over the button.
  const ui::Item& at = items[size_t(std::max(0, std::min(last, view.sel)))];
  y = kButtonY - (sub ? kSubNote : kNote) + 0.016f;
  for (const std::string& l : wrapped(lang::tr(at.desc), kNoteText, w))
  {
    if (y + kNoteText > kButtonY - 0.010f)
      break;
    text(l, x, y, kNoteText, kSoft);
    y += kNoteText * 1.36f;
  }

  // Start.
  {
    const ui::Item& it = items[size_t(last)];
    const bool sel = view.sel == last, off = !it.hint.empty();
    if (sel)
      rounded(x - across(0.0185f), kButtonY - 0.0045f, w + across(0.037f), kButtonH + 0.009f, 0.0135f, off ? 0xFFB84AFF : kWhite);
    rounded(x - across(0.014f), kButtonY, w + across(0.028f), kButtonH, 0.010f, off ? 0x4A505CFF : sel ? 0x7C3AEDFF : kBrand);
    const std::string label = lang::tr(it.label);
    const float size = std::min(0.0310f, sized(label, 0.0278f, w * 0.9f) * 1.115f);
    text(label, x + w * 0.5f, kButtonY + (kButtonH - size) * 0.5f - 0.002f, size, off ? 0xC9CFD9FF : kWhite, 1, 2);
  }
  hints(x, right, info, sub);

  // At the foot of the picture: who or what you're looking at, or what isn't in it yet.
  if (!info.name.empty())
  {
    const std::string name = lang::tr(info.name), under = lang::tr(info.busy.empty() ? info.line : info.busy);
    const float end = 0.968f, size = sized(name, 0.0400f, 0.968f - across(shiftstage::kPanel) - across(0.06f));
    const float wide = std::max(measure(name, size) * 1.04f, measure(under, 0.0180f) + across(0.050f));
    glow(end - wide - across(0.050f), 0.838f, wide + across(0.050f) + (1.f - end), 0.110f);
    text(name, end, 0.8480f + (0.0400f - size), size, kWhite, 2, 2);
    const float dotsW = info.busy.empty() ? 0.f : across(0.046f);
    text(under, end - dotsW, 0.9000f, 0.0180f, info.busy.empty() ? kSoft : kWhite, 2);
    if (!info.busy.empty())
      dots(end - across(0.0335f), 0.9080f, 0.007f, kBrand, now);
  }
}

void cover(const Cover& c, float alpha, double now)
{
  g_cmds.clear();
  if (alpha <= 0.f)
    return;
  measuredTick();
  rect(0.f, 0.f, 1.f, 1.f, faded(0x04070EFF, alpha));
  const float x = across(kLeft);
  seal(x, 0.780f, 0.050f * std::min(1.f, alpha * 1.2f));
  text(lang::tr(c.title), x + across(0.056f), 0.772f, 0.0480f, faded(kWhite, alpha), 0, 2);
  text(c.callsign, x + across(0.056f), 0.826f, 0.0270f, faded(kBrand, alpha), 0, 2);
  const std::string s = lang::tr(c.line);
  text(s, x, 0.880f, 0.0185f, faded(kSoft, alpha));
  if (!s.empty())
    dots(x + measure(s, 0.0185f) + across(0.010f), 0.8865f, 0.007f, faded(kBrand, alpha), now);
}

void redraw()
{
  for (const Cmd& c : g_cmds)
    run(c);
}

void clear()
{
  g_cmds.clear();
}
} // namespace shiftpanel
