// The breathalyzer on your screen. They blow, the bar fills, and you take the sample with the Context button while it's on
// the mark: too soon or too late and they blow again. The third time the device takes it by itself, so you never get
// stuck. Then the number counts up. The rules are in breathrules.h; the scene with it is played by sobriety.cpp.
#include "breath.h"

#include "breathrules.h"
#include "handset.h"
#include "lang.h"
#include "police.h"
#include "radio.h"
#include "ui.h"

#include <cmath>
#include <initializer_list>

namespace breath
{
namespace
{
enum class Stage
{
  Off,
  Ready, // held up to them
  Blowing,
  Again, // no good
  Reading,
  Read
};
constexpr double kStays = 7.0, kSettle = 1.4;

struct Device
{
  Stage stage = Stage::Off;
  Ped who;
  std::string name;
  float bac = 0.f;
  bool alone = false;
  int tries = 0;
  double at = 0, opened = 0, nextBlip = 0; // since when it's at this stage; when it came up
  breathrules::Blow blow;
  breathrules::Sample last = breathrules::Sample::Good;
} g;

void to(Stage s)
{
  g.stage = s, g.at = core::now();
}

// A plain tone, soft at both ends.
void tone(float hertz, float seconds, float loud)
{
  std::vector<int16_t> pcm(size_t(22050.f * seconds));
  for (size_t i = 0; i < pcm.size(); ++i)
  {
    const float edge = std::min(1.f, float(std::min(i, pcm.size() - i)) / 90.f);
    pcm[i] = int16_t(std::sin(6.2831853f * hertz * float(i) / 22050.f) * edge * loud * 32000.f);
  }
  radio::clip(pcm);
}

float airNow(double now)
{
  return breathrules::air(g.blow, float(now - g.at));
}

void take(double now, bool byItself)
{
  const float air = airNow(now);
  g.last = byItself ? breathrules::Sample::Good : breathrules::judge(air);
  core::log("breathalyzer %s: sample %d at %.0f%% of the breath: %s%s", game::ref(g.who).c_str(), g.tries, air * 100.f,
            g.last == breathrules::Sample::Good ? "good" : g.last == breathrules::Sample::Short ? "too soon" : "too late", byItself ? ", by itself" : "");
  const bool good = g.last == breathrules::Sample::Good;
  tone(good ? 2300.f : 700.f, good ? 0.12f : 0.28f, 0.22f);
  to(good ? Stage::Reading : Stage::Again);
}

void pickUp(const Ped& who)
{
  const persona::Record r = persona::of(who);
  g = Device();
  g.who = who;
  g.name = persona::name(who);
  g.bac = breathrules::written(r.bac);
  g.blow = breathrules::blowOf(core::mix64(who.a ^ core::mix64(who.b)), r.bac, r.attitude == 1);
  g.opened = core::now();
}
} // namespace

void open(const Ped& who, bool alone)
{
  pickUp(who);
  g.alone = alone;
  to(Stage::Ready);
}

void blow()
{
  if (g.stage != Stage::Ready && g.stage != Stage::Again)
    return;
  ++g.tries;
  g.nextBlip = 0;
  to(Stage::Blowing);
}

bool again()
{
  return g.stage == Stage::Again;
}

bool on(const Ped& who)
{
  return g.stage != Stage::Off && g.who == who;
}

bool ready(const Ped& who)
{
  return g.stage == Stage::Read && g.who == who;
}

void reveal(const Ped& who)
{
  pickUp(who);
  to(Stage::Reading);
}

void close()
{
  g = Device();
}

void tick(double now)
{
  if (g.stage == Stage::Off)
    return;
  if (!duty::on() || !game::exists(g.who) || (g.stage != Stage::Read && (game::dead(g.who) || game::distTo(g.who) > 5.f)) ||
      (g.stage == Stage::Read && now - g.at > kStays))
    return close();
  switch (g.stage)
  {
  case Stage::Ready:
  case Stage::Again:
    if (g.alone && now - g.at > kSettle)
      blow();
    return;
  case Stage::Blowing:
  {
    const float air = airNow(now);
    if (now >= g.nextBlip) // (higher while it's time: you can hear it too)
    {
      const bool good = breathrules::judge(air) == breathrules::Sample::Good;
      g.nextBlip = now + (good ? 0.22 : 0.45);
      tone(good ? 1900.f : 1300.f, 0.05f, 0.10f);
    }
    if (g.tries >= breathrules::kTries && air >= breathrules::kByItself)
      return take(now, true);
    if (air >= 1.f)
      return take(now, false);
    prompt::offer("Take the sample", [] {
      if (g.stage == Stage::Blowing)
        take(core::now(), false);
    });
    return;
  }
  case Stage::Reading:
    if (now - g.at > breathrules::kReading)
    {
      to(Stage::Read);
      const bool over = g.bac >= breathrules::kLimit;
      tone(over ? 950.f : 2100.f, over ? 0.45f : 0.16f, 0.22f);
    }
    return;
  default: return;
  }
}

// Drawn after the tester most US police carry (Intoximeters' Alco-Sensor FST): a yellow body as tall as a hand, the white
// tube clicked in slantwise on top, and the screen on a block at its side, turned to the officer.
void draw(double now)
{
  if (g.stage == Stage::Off || ui::isOpen())
    return;
  using handset::rounded;
  constexpr uint32_t kInk = 0x10180EFF, kDim = 0xA9B2C2FF, kText = 0xF1F4F9FF, kGreen = 0x39E07FFF, kAmber = 0xFFB84DFF;
  constexpr uint32_t kYellow = 0xF3D21BFF, kShade = 0xC9A90EFF, kShine = 0xFFE85CFF, kRubber = 0x1C1F22FF;
  const float a = handset::shape(), in = std::min(1.f, float(now - g.opened) / 0.2f);
  constexpr float k = 1.2f; // its size
  const float x = 0.60f, y = 0.44f + (1.f - in) * (1.f - in) * 0.08f;
  // In its own measure: 1 is the screen's height, from its top left.
  auto X = [&](float v) { return x + v * a * k; };
  auto Y = [&](float v) { return y + v * k; };
  auto box = [&](float bx, float by, float bw, float bh, float r, uint32_t c) { rounded(X(bx), Y(by), bw * a * k, bh * k, r * k, c); };
  auto shape = [&](std::initializer_list<float> at, uint32_t c) {
    float xy[16];
    int n = 0;
    for (const float v : at)
      xy[n] = n % 2 ? Y(v) : X(v), ++n;
    drawPoly(xy, n / 2, c);
  };
  // (PY is where the letters stand: Segoe UI's line starts 1.08 of its size above that.)
  auto text = [&](const std::string& s, float px, float py, float size, uint32_t c, int align) { drawText(s.c_str(), X(px), Y(py - size * 1.08f), size * k, c, align); };
  auto bar = [&](float bx, float by, float bw, float bh, uint32_t c) { drawRect(X(bx), Y(by), bw * a * k, bh * k, c); };
  auto fit = [&](const std::string& s, float size, float room) { return std::min(size, size * room * a / std::max(0.001f, getTextWidth(s.c_str(), size))); };
  const bool blowing = g.stage == Stage::Blowing, read = g.stage == Stage::Read, over = g.bac >= breathrules::kLimit;
  const float air = blowing ? airNow(now) : g.stage == Stage::Reading || read ? 1.f : 0.f;
  const bool good = blowing && breathrules::judge(air) == breathrules::Sample::Good;

  // The tube, and the dark channel it clicks into.
  shape({-0.066f, -0.050f, -0.048f, -0.064f, 0.074f, 0.040f, 0.058f, 0.056f}, 0xD9DDDFFF);
  shape({-0.066f, -0.050f, -0.057f, -0.057f, 0.066f, 0.048f, 0.058f, 0.056f}, 0xF8FAFAFF);
  // The body, a little narrower at the foot.
  shape({0.002f, 0.030f, 0.128f, 0.030f, 0.120f, 0.380f, 0.012f, 0.380f}, kShade);
  box(0.f, 0.006f, 0.130f, 0.060f, 0.022f, kShade);
  box(0.010f, 0.360f, 0.112f, 0.034f, 0.014f, kShade);
  shape({0.007f, 0.030f, 0.110f, 0.030f, 0.103f, 0.380f, 0.018f, 0.380f}, kYellow);
  box(0.005f, 0.010f, 0.106f, 0.050f, 0.018f, kYellow);
  box(0.017f, 0.350f, 0.088f, 0.038f, 0.012f, kYellow);
  shape({0.012f, 0.040f, 0.019f, 0.040f, 0.028f, 0.350f, 0.023f, 0.350f}, kShine);
  shape({0.018f, 0.012f, 0.100f, 0.012f, 0.112f, 0.052f, 0.052f, 0.052f}, 0x4A4210FF);
  shape({0.010f, -0.0145f, 0.074f, 0.040f, 0.058f, 0.056f, -0.006f, 0.0014f}, 0xEEF1F1FF);
  // Its label, and the vents at the foot.
  box(0.034f, 0.292f, 0.056f, 0.036f, 0.003f, 0xF4F5F2FF);
  text("BREATH TEST", 0.062f, 0.304f, 0.0080f, kInk, 1);
  for (int i = 0; i < 14; ++i)
    bar(0.040f + float(i) * 0.0032f, 0.309f, i * 7 % 3 ? 0.0010f : 0.0020f, 0.013f, kInk);
  for (int i = 0; i < 3; ++i)
    box(0.040f + float(i) * 0.016f, 0.368f, 0.009f, 0.006f, 0.003f, kShade);

  // The block with the screen, lit green, or red once it's over.
  box(0.066f, 0.078f, 0.204f, 0.172f, 0.018f, kShade);
  box(0.068f, 0.076f, 0.200f, 0.166f, 0.016f, kYellow);
  box(0.080f, 0.088f, 0.176f, 0.142f, 0.010f, kRubber);
  box(0.086f, 0.094f, 0.164f, 0.104f, 0.005f, read && over ? 0xFF6A5AFF : read && g.bac > 0.f ? 0xFFC95AFF : 0x7BE36BFF);
  const std::string figures = core::fmt("%.3f", g.stage == Stage::Reading ? breathrules::shown(g.bac, float(now - g.at)) : g.bac);
  text(g.stage == Stage::Reading || read ? (figures[0] == '0' ? figures.substr(1) : figures) : std::string(".---"), 0.168f, 0.1615f, 0.0560f, kInk, 1);
  text("%BAC", 0.092f, 0.108f, 0.0120f, kInk, 0);
  text(core::fmt("%d/%d", std::max(1, g.tries), breathrules::kTries), 0.244f, 0.108f, 0.0120f, kInk, 2);
  const std::string state = lang::tr(read                           ? (over ? "OVER THE LIMIT" : g.bac > 0.f ? "UNDER THE LIMIT" : "NO ALCOHOL")
                                     : g.stage == Stage::Reading ? "ANALYZING"
                                     : blowing                    ? "BLOW"
                                     : g.stage == Stage::Again    ? "AGAIN"
                                                                  : "READY");
  // The breath runs along the foot of the screen; the solid part is where the sample is good.
  if (blowing || g.stage == Stage::Reading)
  {
    const float bx = 0.092f, bw = 0.152f, by = 0.168f, bh = 0.024f;
    box(bx, by, bw, bh, 0.003f, 0x10180E38);
    bar(bx + bw * breathrules::kFrom, by, bw * (breathrules::kTo - breathrules::kFrom), bh, good && std::fmod(now, 0.24) < 0.12 ? 0xF4FFF0FF : 0x10180E70);
    if (air > 0.02f)
      bar(bx, by + 0.006f, bw * air, bh - 0.012f, kInk);
    bar(bx + bw * air - 0.0015f, by - 0.002f, 0.003f, bh + 0.004f, kInk);
  }
  else
    text(state, 0.168f, 0.188f, fit(state, 0.0165f, 0.152f), kInk, 1);
  // The button under it: it glows when it's time.
  if (good)
    box(0.128f, 0.201f, 0.080f, 0.026f, 0.010f, 0x39E07F80);
  box(0.132f, 0.204f, 0.072f, 0.020f, 0.008f, good ? kGreen : 0x565D64FF);
  text(lang::tr("SAMPLE"), 0.168f, 0.2178f, fit(lang::tr("SAMPLE"), 0.0105f, 0.064f), good ? kInk : 0xE8ECEFFF, 1);

  // What it says, beside it.
  const std::string say = lang::tr(read                                    ? (over ? "On file as evidence" : "On file")
                                   : good                                    ? "Now!"
                                   : blowing                                 ? (air < breathrules::kFrom ? "Wait for the mark" : "Running out...")
                                   : g.stage == Stage::Reading             ? "Got it"
                                   : g.stage != Stage::Again               ? "Hold it up to them"
                                   : g.last == breathrules::Sample::Short ? "Too soon"
                                                                           : "Too late");
  box(0.136f, 0.262f, 0.186f, read ? 0.072f : 0.036f, 0.010f, 0x0D1016E0);
  if (read)
    text(g.name, 0.229f, 0.291f, fit(g.name, 0.0200f, 0.166f), kText, 1);
  const uint32_t tint = good || (read && !over) ? kGreen : g.stage == Stage::Again || read ? kAmber : kText;
  text(say, 0.229f, read ? 0.317f : 0.286f, fit(say, 0.0170f, 0.166f), read ? kDim : tint, 1);
}
} // namespace breath
