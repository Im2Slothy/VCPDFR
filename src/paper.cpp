#include "paper.h"
#include "unfinished.h"

#include "airone.h"
#include "cards.h"
#include "core.h"
#include "history.h"
#include "hooks.h"
#include "input.h"
#include "mdt.h"
#include "paperart.h"
#include "police.h"
#include "shiftscreen.h"
#include "ui.h"

#include <ctime>

namespace paper
{
bool enabled = true;

namespace
{
using namespace historyrules;
constexpr double kShown = 22.0, kIn = 0.45, kOut = 0.3;

int g_texture = -1;
uint64_t g_printed = 0; // what is on the page now: the same one isn't set twice
std::string g_photo;
double g_from = 0, g_until = 0, g_dueAt = 0;
bool g_wasOn = false, g_loaded = false, g_byHand = false;

std::string today()
{
  static const char* const kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static const char* const kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
  const std::time_t t = std::time(nullptr);
  std::tm d{};
  localtime_s(&d, &t);
  return core::fmt("%s, %s %d", kDays[d.tm_wday], kMonths[d.tm_mon], d.tm_mday);
}

std::vector<size_t> pick(bool again)
{
  std::vector<Event> v = history::all();
  if (again)
    for (Event& e : v)
      e.printed = false;
  return frontPage(v, static_cast<long long>(std::time(nullptr)), 3);
}

bool print(bool again)
{
  const std::vector<size_t> on = pick(again);
  if (on.empty())
    return false;
  const std::vector<Event>& v = history::all();
  uint64_t seed = 1469598103934665603ull;
  for (size_t i : on)
    seed = (seed ^ uint64_t(v[i].at) ^ (uint64_t(v[i].kind) << 40)) * 1099511628211ull;
  seed ^= seed >> 29;
  if (seed == g_printed && g_texture >= 0)
    return true;
  static const auto make = vicehook<int (*)(const uint32_t*, int, int)>("createTextureFromPixels");
  if (!make)
    return false;
  paperart::Edition e;
  e.name = "The Leonida Ledger";
  e.strip = "Vice City, Leonida|" + today() + "|75 cents";
  const Event& top = v[on[0]];
  const Article a = article(top, seed);
  e.lead = {a.head, a.text + further(top.kind, seed >> 3)};
  e.caption = (top.where.empty() ? std::string("Vice City") : top.where) + ". Photo: Ledger staff";
  for (size_t i = 1; i < on.size(); ++i)
  {
    const Article m = article(v[on[i]], seed >> (4 * i));
    if (m.head != a.head)
      e.more.push_back({m.head, m.text});
  }
  for (uint64_t i = 0; e.more.size() < 2; ++i)
  {
    const Article m = stock((seed >> 7) + i);
    e.more.push_back({m.head, m.text});
  }
  e.aside = "AROUND TOWN";
  for (uint64_t i = 0; i < 6; ++i)
    e.notes.push_back(filler((seed >> 11) + i));
  const double began = core::now();
  const paperart::Page page = paperart::print(e);
  if (!page.ok)
    return false;
  // (Textures stay for the session: an edition is only set when there's something new in it.)
  g_texture = make(page.bgra.data(), paperart::kW, paperart::kH);
  if (g_texture < 0)
    return false;
  g_printed = seed;
  g_photo = "paper_" + a.picture;
  cards::ready(g_photo);
  core::log("paper: \"%s\" and %d more, set in %.0f ms", a.head.c_str(), int(on.size()) - 1, (core::now() - began) * 1000.0);
  return true;
}

void show(bool byHand)
{
  g_from = core::now(), g_until = g_from + (byHand ? 60.0 : kShown), g_byHand = byHand;
}

bool busy()
{
  return ui::isOpen() || mdt::up() || shiftscreen::up() || airone::up() || callouts::active() || callouts::pending() || pursuit::active() || contacts::stoppedCount() > 0 || contacts::custodyCount() > 0 || hud::cardShowing();
}
} // namespace

void loadSettings()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(core::iniPath());
  enabled = unfinished::on && ini.getf("newspaper", 1.f) != 0.f;
}

void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("newspaper", enabled ? 1 : 0);
  ini.save(core::iniPath());
  if (!enabled)
    g_until = 0;
}

bool showing() { return g_until > core::now(); }
bool news() { return !pick(true).empty(); }

void open()
{
  if (!print(true))
    return core::notify("Nothing about you in the paper these days.");
  ui::close();
  show(true);
}

void tick(double now)
{
  loadSettings();
  const bool on = duty::on();
  if (on && !g_wasOn)
    g_dueAt = now + 14.0;
  g_wasOn = on;
  if (showing())
  {
    if (busy() && now - g_from > 1.0 && g_until - now > kOut)
      g_until = now + kOut; // something came up: out of the way
    else if (g_until - now > kOut)
      prompt::offer("Put the paper away", [] { g_until = core::now() + kOut; });
    return;
  }
  if (!on || !enabled || g_dueAt == 0 || now < g_dueAt)
    return;
  if (now > g_dueAt + 420.0)
  {
    g_dueAt = 0; // (you had better things to do: next shift)
    return;
  }
  if (busy() || game::speed(game::me()) > 1.5f)
    return;
  g_dueAt = 0;
  const std::vector<size_t> pages = pick(false);
  if (pages.empty() || !print(false))
    return;
  for (size_t i : pages)
    history::printed(i);
  show(false);
}

void draw(double now)
{
  if (!showing() || g_texture < 0 || ui::isOpen())
    return;
  const float in = float(std::min(1.0, (now - g_from) / kIn)), out = float(std::min(1.0, (g_until - now) / kOut));
  const float ease = 1.f - (1.f - in) * (1.f - in) * (1.f - in), alpha = std::min(in * 1.6f, 1.f) * out;
  const float asp = aspect();
  const float h = 0.80f, w = h * float(paperart::kW) / float(paperart::kH) / asp;
  const float x = 1.f - w - 0.035f, y = 0.11f + (1.f - ease) * 0.10f + (1.f - out) * 0.04f;
  const uint32_t shade = uint32_t(70.f * alpha);
  drawRect(x + 0.004f, y + 0.007f, w, h, shade);
  drawRect(x + 0.002f, y + 0.0035f, w, h, shade);
  drawImage(g_texture, x, y, w, h, alpha);
  cards::picture(g_photo, x + w * float(paperart::kPhotoX) / float(paperart::kW), y + h * float(paperart::kPhotoY) / float(paperart::kH),
                 w * float(paperart::kPhotoW) / float(paperart::kW), h * float(paperart::kPhotoH) / float(paperart::kH), alpha);
}

void clear() { g_until = 0, g_from = 0; }
} // namespace paper
