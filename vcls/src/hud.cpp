#include "hud.h"
#include "art.h"
#include "config.h"
#include "draw.h"
#include "input.h"

#include <algorithm>
#include <cmath>

namespace hud
{
namespace
{
using control::Fn;

constexpr float kW = 0.250f, kH = 0.094f; // the readout's, in window heights, at scale 1
// Luxart's is 602 by 161 pixels, shown at 0.6 of that on a screen 1080 high.
constexpr float kPixel = 0.6f / 1080.f, kLuxartW = 602.f, kLuxartH = 161.f, kFiveMTop = 0.68f;
constexpr uint32_t kCase = 0x14181DEE, kRim = 0x39424CFF, kScreen = 0x0A1613FF, kInk = 0x7CF0C4FF, kInkLow = 0x3D7A66FF,
                   kLabelDay = 0x9AA5B0FF, kLabelNight = 0xE9F6FFFF, kOff = 0x272E36FF, kAmber = 0xFFB547FF,
                   kRed = 0xFF4A4AFF, kBlue = 0x4A8DFFFF, kGreen = 0x4FE07AFF;

// The control head just fits between VCPDFR's radar (down to 0.747) and the panel's place.
constexpr float kHeadPixel = 0.205f / head::kH;

// The control head's keys, from head::Standby on. Their pictures have a margin for the light around them.
constexpr Fn kKeys[] = {Fn::Standby, Fn::Radio, Fn::HandsFree, Fn::Wail, Fn::Yelp, Fn::T3, Fn::Manual, Fn::Horn, Fn::Takedown,
                        Fn::AlleyLeft, Fn::AlleyRight, Fn::TakedownFlash, Fn::Scene, Fn::TracerLeft, Fn::TracerRear,
                        Fn::InnerEdge, Fn::TailCut, Fn::Override, Fn::Left, Fn::Right, Fn::Hazard};
static_assert(sizeof(kKeys) / sizeof(kKeys[0]) == head::Flash - head::Standby + 1, "one for each key");
constexpr float kMargin = 21.f;

bool g_moving = false;
int g_shownTone = -1;
double g_toneSince = 0;

bool lit()
{
  const int b = config::settings().panel.backlight;
  if (b)
    return b == 2;
  static double next = 0;
  static bool night = false;
  if (game::now() >= next)
  {
    next = game::now() + 1.0;
    const int h = game::hour();
    night = h >= 20 || h < 6;
  }
  return night;
}

enum Look
{
  Head,
  Luxart,
  Readout
};
// The one you chose, or the next whose pictures can be drawn.
Look look()
{
  const int s = config::settings().panel.style;
  return s == Head && art::headReady() ? Head : s != Readout && art::ready() ? Luxart : Readout;
}

float width()
{
  const float w[] = {head::kW * kHeadPixel, kLuxartW * kPixel, kW};
  return w[look()] * config::settings().panel.scale;
}

float height()
{
  const float h[] = {head::kH * kHeadPixel, kLuxartH * kPixel, kH};
  return h[look()] * config::settings().panel.scale;
}

// The panel's top left corner: a tall one still fits where a flat one was put.
float left()
{
  return std::max(0.f, config::settings().panel.x - draw::wide(width()));
}

float top()
{
  return std::max(0.f, config::settings().panel.y - height());
}

std::string upper(std::string s)
{
  for (char& c : s)
    if (c >= 'a' && c <= 'z')
      c = char(c - 32);
  return s;
}

bool blinks(control::Signals::State s, control::Signals::State side, double now)
{
  return (s == side || s == control::Signals::Hazard) && std::fmod(now, 0.8) < 0.4;
}

// What a key does, for the pointer's sake.
std::string says(Fn f)
{
  switch (f)
  {
  case Fn::Off: return "EVERYTHING OFF";
  case Fn::Lights: return "LIGHTS";
  case Fn::LightsSiren: return "LIGHTS AND SIREN";
  case Fn::LightsKey: return "LIGHTS ON / OFF";
  case Fn::Siren: return "SIREN ON / OFF";
  case Fn::Aux: return "SECOND SIREN";
  case Fn::Lock: return "LOCK THE SIREN BOX";
  case Fn::Standby: return "STAND BY: LIGHTS, NO SIREN";
  case Fn::Wail: return "SIREN: FIRST TONE";
  case Fn::Yelp: return "SIREN: SECOND TONE";
  case Fn::T3: return "SIREN: THIRD TONE";
  case Fn::Manual: return "MANUAL SIREN, WHILE HELD";
  case Fn::Horn: return "AIR HORN, WHILE HELD";
  case Fn::HandsFree: return "HANDS FREE: HORN TAP = NEXT TONE";
  case Fn::Radio: return "BACKUP CODE 2, HELD: CODE 3";
  case Fn::Takedown: return "TAKEDOWN: HIGH BEAMS";
  case Fn::TakedownFlash: return "HIGH BEAMS FLASH";
  case Fn::AlleyLeft: return "ALLEY LIGHT LEFT";
  case Fn::AlleyRight: return "ALLEY LIGHT RIGHT";
  case Fn::Scene: return "SCENE LIGHTS ALL AROUND";
  case Fn::TracerLeft: return "TRACER ALONG THE LEFT SIDE";
  case Fn::TracerRear: return "AMBER TRACER BEHIND";
  case Fn::InnerEdge: return "RED AND BLUE AHEAD";
  case Fn::TailCut: return "HEAD AND TAIL LAMPS DARK";
  case Fn::Override: return "NEXT FLASH PATTERN";
  case Fn::Left: return "TURN SIGNAL LEFT";
  case Fn::Right: return "TURN SIGNAL RIGHT";
  case Fn::Hazard: return "HAZARD LIGHTS";
  default: return "";
  }
}

// The names of what sounds, on a dark tag over the panel, or under it with BELOW and the room for that. With the
// pointer on a key, what that does.
void nameTag(const Shown& v, bool below)
{
  const config::Panel& p = config::settings().panel;
  if (g_moving)
    return;
  static int pattern = 0;
  static double patternAt = -100;
  if (v.pattern != pattern)
    pattern = v.pattern, patternAt = game::now();
  std::string words = below && v.locked ? "LOCKED" : ""; // the control head has no lamp for that
  for (int t : {v.box.air, v.box.sounding(), v.box.aux})
    if (t >= 0 && p.toneName)
      words += (words.empty() ? "" : " + ") + upper(config::toneName(t));
  if (game::now() - patternAt < 2.5)
    words = pattern ? "FLASH PATTERN " + std::to_string(pattern) : "THE CAR'S OWN PATTERN";
  else if (v.pointer && v.over != Fn::None && !v.pressed)
    words = says(v.over) + (v.key.empty() ? "" : "  [" + v.key + "]");
  if (words.empty())
    return;
  constexpr float kText = 0.0165f, kGap = 0.004f;
  const float size = kText * std::max(1.f, p.scale), tall = size * 1.45f;
  const float measured = getTextWidth(words.c_str(), size) / draw::wide(1.f); // the font here is a little narrower
  const float w = (measured > 0.f ? measured : float(words.size()) * size * 0.55f) + size * 0.8f;
  const float under = top() + height() + kGap;
  const float x = left() + draw::wide(width() - w - 0.0035f * p.scale);
  const float y = below && under + tall < 0.995f ? under : top() - tall - kGap;
  draw::box(x, y, w, tall, 0.004f, 0x101214D8);
  drawTextFont(words.c_str(), x + draw::wide(w * 0.5f), y + tall * 0.17f, size, 0xF2F4F5FF, 1, 3);
}

// The key a main or auxiliary tone lights: the one with its name, else the third.
head::Id pictureOf(int tone)
{
  const synth::ToneRef t = config::tone(tone);
  if (!t)
    return head::T3;
  if (t->kind == synth::Kind::Game && t->game >= 1 && t->game <= 3)
    return t->game == 1 ? head::Wail : t->game == 2 ? head::Yelp : head::T3;
  const std::string name = upper(t->name);
  return name.find("YELP") != std::string::npos ? head::Yelp : name.find("WAIL") != std::string::npos ? head::Wail : head::T3;
}

void drawHead(const Shown& v, double now)
{
  const control::Box& b = v.box;
  const float px = kHeadPixel * config::settings().panel.scale, x = left(), y = top();
  const bool night = lit(), big = px * game::height() > 0.6f; // in the size that is stretched least
  auto image = [&](head::Id id, float right = 0.f) {
    const head::Picture& p = head::kPicture[id];
    drawImage(art::head(id, big), x + draw::wide((p.x + right) * px), y + p.y * px, draw::wide(p.w * px), p.h * px, 1.f);
  };
  static int ready = -1;
  if (ready != int(big))
  {
    ready = big;
    int ids[head::kPictures];
    for (int i = 0; i < head::kPictures; ++i)
      ids[i] = art::head(head::Id(i), big);
    preloadTextures(ids, head::kPictures);
  }
  image(night ? head::Night : head::Day);
  image(head::Logo);

  const bool siren = b.main >= 0 || b.aux >= 0;
  bool on[head::kPictures] = {};
  for (int i = head::Standby; i <= head::Flash; ++i)
    on[i] = v.lit[int(kKeys[i - head::Standby])];
  on[head::Standby] = b.lights && !siren && b.air < 0;
  if (b.main >= 0)
    on[pictureOf(b.main)] = true;
  if (b.aux >= 0)
    on[pictureOf(b.aux)] = true;
  on[head::Man] = b.onManual();
  on[head::Horn] = b.hornHeld && b.air >= 0;
  on[head::Left] = v.signals == control::Signals::Left;
  on[head::Right] = v.signals == control::Signals::Right;
  on[head::Flash] = v.signals == control::Signals::Hazard;
  for (int i = head::Standby; i <= head::Flash; ++i)
    if (on[i])
      image(head::Id(i));

  // The lever: off, lights, lights and siren. It takes a moment to get there.
  const int at = !b.lights ? 0 : siren ? 3 : 2;
  static float lever = 0;
  static double last = 0;
  const float most = float(std::max(0.0, std::min(0.1, now - last))) * 9.f;
  last = now;
  lever += std::max(-most, std::min(most, float(at) - lever));
  if (at)
    for (int i = 0; i <= at; ++i)
      image(head::Lamp, head::kLampStep * float(i));
  image(head::Lever, head::kLeverWay * lever / 3.f);

  // The arrow lamps run the way you signal, and flash for the hazard lights.
  constexpr int kDots = 6;
  const float beat = float(std::fmod(now, 0.8) / 0.8);
  if (v.signals == control::Signals::Hazard && beat < 0.5f)
  {
    image(head::End1), image(head::End2);
    for (int i = 0; i < kDots; ++i)
      image(head::Dot, head::kDotStep * float(i));
  }
  else if (v.signals == control::Signals::Left || v.signals == control::Signals::Right)
  {
    const bool toLeft = v.signals == control::Signals::Left;
    const int lamps = std::min(kDots + 1, int(beat * 10.f)); // the last few steps: all of them
    for (int i = 0; i < std::min(lamps, kDots); ++i)
      image(head::Dot, head::kDotStep * float(toLeft ? kDots - 1 - i : i));
    if (lamps > kDots)
      image(toLeft ? head::End1 : head::End2);
  }
  nameTag(v, true);
}

// As Luxart's page lays it out (index.html, style.css), in its pixels.
void drawLuxart(const Shown& v, double now)
{
  const config::Panel& p = config::settings().panel;
  const control::Box& b = v.box;
  const float px = kPixel * p.scale;
  const float x = left(), y = top();
  const bool night = lit();
  auto image = [&](int id, float ix, float iy, float w, float h) {
    drawImage(id, x + draw::wide(ix * px), y + iy * px, draw::wide(w * px), h * px, 1.f);
  };
  // The pictures of this light, decoded before the first button lights up.
  static int ready = -1;
  if (ready != int(night))
  {
    ready = night;
    int ids[2 * art::kParts + 1], n = 0;
    ids[n++] = art::background();
    for (int i = 0; i < art::kParts; ++i)
      ids[n++] = art::picture(art::Part(i), night, false), ids[n++] = art::picture(art::Part(i), night, true);
    preloadTextures(ids, n);
  }
  image(art::background(), 0, 0, kLuxartW, kLuxartH);
  const bool siren = b.main >= 0 || b.aux >= 0 || b.onManual();
  const bool horn = (b.hornHeld && b.air >= 0) || (b.cycleHeld && b.main >= 0); // the next tone's button lights it too
  const bool on[] = {siren, horn, v.lit[int(Fn::Takedown)], v.locked};
  for (int i = 0; i < 4; ++i)
    image(art::picture(art::Part(art::Siren + i), night, on[i]), 157.f + 107.f * float(i), 24.f, 110.f, 110.f);
  image(art::picture(art::Slide, night, b.lights), 6.f, 52.f, 173.f, 72.f);
  image(art::picture(art::Strip, night, false), 27.f, 124.f, 128.f, 24.6f);
  // Turn signals: the arrows at both ends of the traffic advisor.
  auto arrow = [&](float tip, float way) {
    draw::shape(x + draw::wide(tip * px), y + 135.8f * px, {0, 0, 13.f * way * px, -5.6f * px, 13.f * way * px, 5.6f * px},
                0xFFA21AFF);
  };
  if (blinks(v.signals, control::Signals::Left, now))
    arrow(32.2f, 1.f);
  if (blinks(v.signals, control::Signals::Right, now))
    arrow(150.3f, -1.f);

  nameTag(v, false);
}

// Recordings and the game's tones: a pitch nobody told VCLS, so just a ripple.
float pitch(const synth::Tone& t, double at)
{
  if (t.kind == synth::Kind::Sample || t.kind == synth::Kind::Game)
    return float(0.5 + 0.3 * std::sin(at * 7.0) + 0.15 * std::sin(at * 17.0));
  return synth::pitchAt(t, at);
}

void drawReadout(const Shown& v, double now)
{
  const config::Panel& p = config::settings().panel;
  const control::Box& b = v.box;
  const bool locked = v.locked;
  const float s = p.scale;
  const float x = left(), y = top();
  const bool night = lit();
  auto X = [&](float v) { return x + draw::wide(v * s); };
  auto Y = [&](float v) { return y + v * s; };
  auto box = [&](float bx, float by, float bw, float bh, float r, uint32_t c) {
    draw::box(X(bx), Y(by), bw * s, bh * s, r * s, c);
  };
  auto text = [&](const std::string& t, float tx, float ty, float size, uint32_t c, int align) {
    drawTextFont(t.c_str(), X(tx), Y(ty), size * s, c, align, 3);
  };

  if (night)
    box(-0.003f, -0.003f, kW + 0.006f, kH + 0.006f, 0.013f, 0x9FD8FF22);
  box(-0.001f, -0.001f, kW + 0.002f, kH + 0.002f, 0.011f, kRim);
  box(0, 0, kW, kH, 0.010f, kCase);

  // The beacon: its two halves in turn while the lights are on.
  const bool first = std::fmod(now, 0.5) < 0.25;
  box(0.010f, 0.012f, 0.017f, 0.038f, 0.004f, b.lights && first ? kRed : kOff);
  box(0.029f, 0.012f, 0.017f, 0.038f, 0.004f, b.lights && !first ? kBlue : kOff);

  // The readout: what sounds now, and the run of its pitch.
  box(0.054f, 0.010f, 0.186f, 0.042f, 0.004f, kScreen);
  const int tone = b.air >= 0 ? b.air : b.sounding() >= 0 ? b.sounding() : b.aux;
  if (tone != g_shownTone)
    g_shownTone = tone, g_toneSince = now;
  const synth::ToneRef t = config::tone(tone);
  const std::string words = locked && !t ? "LOCKED" : t ? upper(t->name) : b.lights ? "STANDBY" : "OFF";
  text(words, 0.060f, 0.014f, 0.0185f, t ? kInk : kInkLow, 0);
  constexpr int kBars = 30;
  const float span = !t ? 1.f : t->rise + t->fall > 1.f ? 6.f : 1.5f;
  for (int i = 0; i < kBars; ++i)
  {
    const double at = now - g_toneSince - double(kBars - 1 - i) / kBars * span;
    const float v = t && at >= 0 ? pitch(*t, at) : -1.f;
    const float bar = v < 0.f ? 0.0008f : 0.002f + 0.011f * v;
    drawRect(X(0.060f + float(i) * 0.0058f), Y(0.049f - bar), draw::wide(0.0042f * s), bar * s, t ? kInk : kInkLow);
  }

  // What is on: a small lamp and a name each.
  struct Lamp
  {
    const char* name;
    bool on;
    uint32_t colour;
  };
  const Lamp lamps[] = {{"SIREN", b.main >= 0, kGreen},
                        {"AUX", b.aux >= 0, kGreen},
                        {"MAN", b.onManual(), kAmber},
                        {"HORN", b.hornHeld && b.air >= 0, kAmber},
                        {"LOCK", locked, kRed}};
  const float each = 0.0415f;
  for (int i = 0; i < 5; ++i)
  {
    const float lx = 0.0215f + float(i) * each;
    box(lx, 0.061f, 0.036f, 0.0045f, 0.002f, lamps[i].on ? lamps[i].colour : kOff);
    text(lamps[i].name, lx + 0.018f, 0.068f, 0.0125f, lamps[i].on || night ? kLabelNight : kLabelDay, 1);
  }

  // Turn signals at both ends.
  auto arrow = [&](float ax, float way, bool on) {
    draw::shape(X(ax), Y(0.072f), {-0.006f * way * s, 0, 0.004f * way * s, -0.008f * s, 0.004f * way * s, 0.008f * s},
                on ? kGreen : kOff);
  };
  arrow(0.011f, 1.f, blinks(v.signals, control::Signals::Left, now));
  arrow(kW - 0.011f, -1.f, blinks(v.signals, control::Signals::Right, now));
  if (v.pointer)
    nameTag(v, false);
}

// Over everything: what the pointer is on, and the pointer.
void drawPointer(const Shown& v)
{
  for (const Area& a : areas())
    if (a.fn == v.over)
    {
      const float high = a.h, wide = a.w / draw::wide(1.f);
      draw::box(a.x, a.y, wide, high, std::min(0.004f, high * 0.2f), v.pressed ? 0x1E78FF99 : 0x2F8CFF5C);
    }
  auto arrow = [&](float grow, uint32_t c) {
    const float g = grow;
    draw::shape(v.pointerX, v.pointerY, {-g, -2.f * g, 0.0155f + g, 0.0135f + g, 0.0065f, 0.0140f + g, -g, 0.0205f + 1.6f * g}, c);
  };
  arrow(0.0016f, 0x000000E0);
  arrow(0.f, 0xFFFFFFFF);
}
}

control::Fn keyOf(int tone)
{
  return kKeys[pictureOf(tone) - head::Standby];
}

std::vector<Area> areas()
{
  std::vector<Area> out;
  const Look l = look();
  const float px = (l == Head ? kHeadPixel : l == Luxart ? kPixel : 1.f) * config::settings().panel.scale;
  const float x = left(), y = top();
  auto area = [&](Fn f, float ax, float ay, float w, float h) {
    out.push_back({f, x + draw::wide(ax * px), y + ay * px, draw::wide(w * px), h * px});
  };
  if (l == Head)
  {
    for (int i = head::Standby; i <= head::Flash; ++i)
    {
      const head::Picture& p = head::kPicture[i];
      area(kKeys[i - head::Standby], p.x + kMargin, p.y + kMargin, p.w - 2 * kMargin, p.h - 2 * kMargin);
    }
    // The lever's way with its lamps: off, lights, lights and siren.
    area(Fn::Off, 38, 262, 108, 144);
    area(Fn::Lights, 146, 262, 88, 144);
    area(Fn::LightsSiren, 234, 262, 86, 144);
    const head::Picture& p = head::kPicture[head::Logo];
    area(Fn::Lock, p.x, p.y, p.w, p.h);
  }
  else if (l == Luxart)
  {
    const Fn keys[] = {Fn::Siren, Fn::Horn, Fn::Takedown, Fn::Lock};
    for (int i = 0; i < 4; ++i)
      area(keys[i], 160.f + 107.f * float(i), 24, 104, 110);
    area(Fn::LightsKey, 6, 52, 152, 70);
    area(Fn::Left, 24, 124, 44, 28);
    area(Fn::Right, 114, 124, 44, 28);
  }
  else
  {
    const Fn keys[] = {Fn::Siren, Fn::Aux, Fn::Manual, Fn::Horn, Fn::Lock};
    for (int i = 0; i < 5; ++i)
      area(keys[i], 0.0215f + 0.0415f * float(i), 0.056f, 0.036f, 0.034f);
    area(Fn::LightsKey, 0.008f, 0.010f, 0.040f, 0.042f);
    area(Fn::Left, 0.001f, 0.056f, 0.018f, 0.034f);
    area(Fn::Right, kW - 0.020f, 0.056f, 0.019f, 0.034f);
  }
  return out;
}

void draw(const Shown& s, double now)
{
  const Look l = look();
  (l == Head ? drawHead : l == Luxart ? drawLuxart : drawReadout)(s, now);
  if (s.pointer && !g_moving)
    drawPointer(s);
  if (g_moving)
  {
    const float right = left() + draw::wide(width());
    const bool atLeft = right < 0.5f; // the words go to the side with room
    drawText("Arrow keys move the panel. Enter: done", atLeft ? left() : right, top() - 0.026f, 0.018f, 0xFFFFFFFF, atLeft ? 0 : 2);
  }
}

Place place()
{
  const config::Panel& p = config::settings().panel;
  const config::Panel first;
  auto same = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
  if (same(p.x, first.x) && same(p.y, first.y))
    return BottomRight;
  return same(p.x, draw::wide(width())) && same(p.y, kFiveMTop + height()) ? AsInFiveM : Elsewhere;
}

void put(Place to)
{
  config::Panel& p = config::settings().panel;
  const config::Panel first;
  if (to == BottomRight)
    p.x = first.x, p.y = first.y;
  else if (to == AsInFiveM)
    p.x = draw::wide(width()), p.y = kFiveMTop + height();
  config::touch();
}

void startMoving()
{
  g_moving = true;
}

bool moving()
{
  return g_moving;
}

void move()
{
  const input::Nav& n = input::nav();
  config::Panel& p = config::settings().panel;
  constexpr float kStep = 0.005f;
  p.x += float(n.right - n.left) * kStep * game::aspect();
  p.y += float(n.down - n.up) * kStep;
  p.x = std::max(draw::wide(width()), std::min(1.f, p.x));
  p.y = std::max(height(), std::min(1.f, p.y));
  if (n.ok || n.back)
  {
    g_moving = false;
    config::touch();
    config::save();
  }
}
}
