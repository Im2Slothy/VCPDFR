#include "menu.h"
#include "audio.h"
#include "draw.h"
#include "hud.h"
#include "input.h"

#include <algorithm>
#include <functional>

namespace menu
{
namespace
{
enum class Page
{
  Main,
  Tones,
  Panel,
  Sound,
  Keys,
  Reset
};

struct Row
{
  std::string label, value, help;
  std::function<void(int)> change;  // left (-1), right (1)
  std::function<void()> select;     // Enter; with none, Enter changes it by 1
  bool open = false;                // leads to another page
};

bool g_open = false, g_changedAll = false;
Page g_page = Page::Main;
int g_at = 0, g_mainAt = 0, g_top = 0;
int g_confirm = -1; // the row of the Reset page pressed once
std::string g_sirens; // the sirens folder

// Lines of a width that fits the menu, broken at spaces or after a backslash.
std::vector<std::string> wrap(const std::string& s)
{
  constexpr size_t kMost = 62;
  std::vector<std::string> out;
  size_t at = 0;
  while (s.size() - at > kMost)
  {
    size_t cut = s.find_last_of(" \\", at + kMost - 1);
    if (cut == std::string::npos || cut <= at)
      cut = at + kMost - 1;
    out.push_back(s.substr(at, cut + 1 - at));
    at = cut + 1;
  }
  out.push_back(s.substr(at));
  return out;
}

std::string percent(float v)
{
  return std::to_string(int(v * 100.f + 0.5f)) + " %";
}

Row toggle(const char* label, bool& v, const char* help)
{
  bool* p = &v;
  return {label, v ? "On" : "Off", help, [p](int) { *p = !*p, config::touch(); }, nullptr};
}

Row level(const char* label, float& v, const char* help, std::function<void()> after = nullptr)
{
  float* p = &v;
  return {label, percent(v), help,
          [p, after](int d) {
            *p = std::max(0.f, std::min(1.f, std::round(*p * 20.f + float(d)) / 20.f));
            config::touch();
            if (after)
              after();
          },
          nullptr};
}

Row link(const char* label, Page to, const char* help)
{
  return {label, "", help, nullptr,
          [to] {
            g_mainAt = g_at;
            g_page = to, g_at = g_top = 0, g_confirm = -1;
          },
          true};
}

// The horn, the manual tones and the auxiliary: any tone that can be one, or none.
Row pick(const char* label, int& tone, config::Role role, const Vehicle& v, const char* help)
{
  int* p = &tone;
  return {label, config::toneName(tone), help,
          [p, role, v](int d) {
            const std::vector<int> all = config::choices(role, *v.loadout);
            const int n = int(all.size()), at = int(std::find(all.begin(), all.end(), *p) - all.begin()) % n;
            *p = all[size_t((at + d + n) % n)];
            config::saveLoadout(v.model, v.service, *v.loadout);
          },
          nullptr};
}

std::vector<Row> mainPage(const Vehicle& v)
{
  std::vector<Row> r;
  config::Settings& s = config::settings();
  const int files = config::recordings();
  static const char* const kFrom[] = {"The game's own", "My sound files", "Real siren box"};
  const bool lacks = v.loadout && !v.loadout->gameSiren;
  std::string help;
  if (s.sound.source == config::Source::Files)
    help = files ? std::to_string(files) + (files == 1 ? " sound" : " sounds") + " from " + g_sirens
                 : "None there yet, so the game's own sound. Put WAV, MP3, OGG, FLAC or AWC files in " + g_sirens;
  else if (s.sound.source == config::Source::Game)
    help = lacks ? "The game has no siren for this vehicle: here VCLS makes the sound."
                 : "The sirens the game has for this vehicle. Left or right for your own sound files.";
  else
    help = "Wail, yelp, pierce and air horn recorded from a real one. VCLS makes the others.";
  r.push_back({"Sirens", kFrom[int(s.sound.source)], help,
               [&s](int d) {
                 const int n = int(config::Source::Count);
                 s.sound.source = config::Source((int(s.sound.source) + d + n) % n);
                 config::touch(), g_changedAll = true;
               },
               nullptr});
  if (s.sound.source == config::Source::Files)
    r.push_back({"Look for new files", files ? std::to_string(files) + " found" : "none found",
                 "After you put files in " + g_sirens, nullptr, [] { config::findTones(), g_changedAll = true; }});
  if (v.loadout && v.emergency)
  {
    r.push_back(link("Siren tones", Page::Tones, "How each of this vehicle's tones is reached."));
    r.push_back(pick("Manual tone", v.loadout->manual, config::Role::Manual, v, "Sounds while you hold the manual button with the siren off."));
    r.push_back(pick("Manual tone with horn", v.loadout->manualHorn, config::Role::ManualHorn, v, "The manual button and the air horn held together."));
    r.push_back(pick("Auxiliary tone", v.loadout->aux, config::Role::Aux, v,
                     v.loadout->source == int(config::Source::Game)
                         ? "A second siren over the main one: a sound file of yours. The game has just one."
                         : "The second siren, over the main one."));
    r.push_back(pick("Air horn", v.loadout->horn, config::Role::Horn, v, "None gives the vehicle its own horn back."));
  }
  r.push_back(toggle("Horn pauses the siren", s.rules.hornCutsSiren, "The siren is quiet while the air horn sounds."));
  r.push_back(toggle("Start on first tone", s.rules.standby, "Off: the siren starts on the tone you used last."));
  r.push_back(toggle("Siren off when you get out", s.rules.parkKill, "Off: it goes on for as long as the lights are on."));
  r.push_back(toggle("Hands-free siren", s.rules.handsFree, "A tap of the horn button is the next tone, held it is the horn. The game's button switches all off after the last one. HF on the panel."));
  r.push_back(link("Panel", Page::Panel, "The siren box on screen: show it, move it, its size and light."));
  r.push_back(link("Sound", Page::Sound, "Volumes, button clicks and the standby reminder."));
  r.push_back(link("Keys", Page::Keys, "Every key VCLS uses."));
  if (v.any && (!v.emergency || v.added))
    r.push_back({"Emergency vehicle", v.added ? "Yes" : "No",
                 "For a vehicle the game doesn't take for one: gives this model a siren box.",
                 [v](int) { config::setExtraModel(v.model, !v.added), g_changedAll = true; }, nullptr});
  if (v.loadout && v.emergency)
    r.push_back(link("Copy and reset", Page::Reset, "Use these tones for more vehicles, or go back to the defaults."));
  return r;
}

std::vector<Row> tonesPage(const Vehicle& v)
{
  std::vector<Row> r;
  if (!v.loadout)
    return r;
  for (size_t i = 0; i < v.loadout->tones.size(); ++i)
    r.push_back({std::to_string(i + 1) + "  " + config::toneName(v.loadout->tones[i]),
                 config::useName(v.loadout->use[i]),
                 "One tone at least stays on the cycle button. Names and order: vcls.ini.",
                 [v, i](int d) {
                   const int n = int(control::Use::Count);
                   int u = int(v.loadout->use[i]);
                   for (int k = 0; k < n; ++k)
                   {
                     u = (u + d + n) % n;
                     if (v.loadout->setUse(i, control::Use(u)))
                       break;
                   }
                   config::saveLoadout(v.model, v.service, *v.loadout);
                 },
                 nullptr});
  return r;
}

std::vector<Row> panelPage()
{
  config::Panel& p = config::settings().panel;
  static const char* const kLight[] = {"By the clock", "Off", "On"};
  static const char* const kLook[] = {"Every key", "Luxart", "Readout"};
  static const char* const kPlace[] = {"Bottom right", "Left, as in FiveM", "Where you put it"};
  std::vector<Row> r;
  r.push_back(toggle("Show the panel", p.shown, "The siren box on screen while you drive an emergency vehicle."));
  r.push_back({"Look", kLook[p.style], "Luxart's panel, the big one with every key, or a readout with the tone in it.",
               [&p](int d) {
                 const hud::Place at = hud::place();
                 p.style = (p.style + d + 3) % 3, config::touch();
                 hud::put(at);
               },
               nullptr});
  if (p.style != 2)
    r.push_back(toggle("Name of the tone", p.toneName, "What sounds, written by the panel."));
  r.push_back({"Place", kPlace[hud::place()], "",
               [](int) { hud::put(hud::place() == hud::BottomRight ? hud::AsInFiveM : hud::BottomRight); }, nullptr});
  r.push_back({"Move it", "", "With the arrow keys, then Enter.", nullptr, [] { hud::startMoving(); }, true});
  r.push_back({"Size", percent(p.scale), "",
               [&p](int d) {
                 const hud::Place at = hud::place();
                 p.scale = std::max(0.5f, std::min(2.5f, std::round(p.scale * 20.f + float(d)) / 20.f));
                 config::touch();
                 hud::put(at);
               },
               nullptr});
  r.push_back({"Backlight", kLight[p.backlight], "By the clock: from 20:00 to 6:00 in the game.",
               [&p](int d) { p.backlight = (p.backlight + d + 3) % 3, config::touch(); }, nullptr});
  auto steps = [](const char* label, float& v, float least, float most, const std::string& help) -> Row {
    float* f = &v;
    return {label, percent(v), help,
            [f, least, most](int d) {
              *f = std::max(least, std::min(most, std::round(*f * 10.f + float(d)) / 10.f)), config::touch();
            },
            nullptr};
  };
  r.push_back(steps("Pointer speed", p.pointer, 0.3f, 4.f, "Of the pointer that presses the panel's keys (" + input::keyName(input::Panel) + ")."));
  r.push_back(steps("Work lights", config::settings().workLights, 0.f, 2.f, "How bright the alley and scene lights are."));
  return r;
}

std::vector<Row> soundPage()
{
  config::Settings& s = config::settings();
  auto sample = [&s] { audio::click(synth::Click::Up, s.sound.style, s.sound.buttons); };
  std::vector<Row> r;
  r.push_back(level("Sirens", s.sound.sirens, "Those from your files or made by VCLS. The game's own go by the game's settings."));
  r.push_back(level("Buttons", s.sound.buttons, "The clicks of the siren box, the lock and the hazard switch.", sample));
  r.push_back(level("Reminders", s.sound.reminders, "The standby reminder and the locked box's warning.", [&s] {
    audio::click(synth::Click::Reminder, s.sound.style, s.sound.reminders);
  }));
  r.push_back({"Button sound", synth::clickStyleName(s.sound.style), "",
               [&s, sample](int d) {
                 s.sound.style = (s.sound.style + d + synth::kClickStyles) % synth::kClickStyles;
                 config::touch(), sample();
               },
               nullptr});
  r.push_back(toggle("Air horn clicks", s.rules.clickHorn, "A click as you press and let go of the air horn."));
  r.push_back(toggle("Manual clicks", s.rules.clickManual, "A click as you press and let go of the manual button."));
  static const int kEvery[] = {0, 30, 60, 120, 300, 600};
  int at = 0;
  for (int i = 0; i < 6; ++i)
    if (s.rules.remindEvery >= kEvery[i])
      at = i;
  const int sec = int(s.rules.remindEvery);
  r.push_back({"Standby reminder", sec == 0 ? "Off" : sec < 60 ? std::to_string(sec) + " s" : std::to_string(sec / 60) + " min",
               "Beeps when the lights have been on this long with no siren.",
               [&s, at](int d) { s.rules.remindEvery = kEvery[(at + d + 6) % 6], config::touch(); }, nullptr});
  r.push_back(toggle("Muffled inside the car", s.sound.cabin, "When the camera is inside the vehicle."));
  return r;
}

std::vector<Row> keysPage()
{
  std::vector<Row> r;
  for (int i = 0; i < input::KeyCount; ++i)
  {
    const input::Key k = input::Key(i);
    const std::string clash = input::clash(k), theirs = input::policeHas(k);
    r.push_back({input::title(k), input::capturing(k) ? "press a key" : input::keyName(k),
                 !theirs.empty() ? "VCPDFR has this key too: " + theirs + "."
                 : !clash.empty() ? "Also used for: " + clash + "." : "Enter, then the new key. Esc leaves it, Delete takes it away.",
                 nullptr, [k] { input::capture(k); }});
  }
  return r;
}

std::vector<Row> resetPage(const Vehicle& v)
{
  auto twice = [](int row, std::function<void()> what) {
    return [row, what] {
      if (g_confirm != row)
      {
        g_confirm = row;
        return;
      }
      g_confirm = -1;
      what();
      g_changedAll = true;
    };
  };
  auto ask = [](int row) { return std::string(g_confirm == row ? "Enter again to do it" : ""); };
  static const char* const kAll[] = {"Use for every police vehicle", "Use for every medical vehicle",
                                     "Use for every fire vehicle"};
  std::vector<Row> r;
  r.push_back({kAll[int(v.service)], ask(0), "These tones for all of them. What they had of their own goes.", nullptr,
               twice(0, [v] { if (v.loadout) config::saveForService(v.service, *v.loadout); })});
  r.push_back({"Reset this vehicle", ask(1), "Its tones as they came.", nullptr,
               twice(1, [v] { if (v.loadout) config::resetLoadout(v.model, *v.loadout); })});
  r.push_back({"Reset everything", ask(2), "All vehicles and settings. Your keys and your own tones stay.", nullptr,
               twice(2, [] { config::resetAll(); })});
  return r;
}
}

void setSirensFolder(const std::string& path)
{
  g_sirens = path;
}

bool open()
{
  return g_open;
}

void close()
{
  if (!g_open)
    return;
  g_open = false;
  config::save();
}

void toggle()
{
  if (g_open)
    return close();
  g_open = true;
  g_page = Page::Main;
  g_at = g_mainAt = g_top = 0;
  g_confirm = -1;
}

bool changedAll()
{
  const bool c = g_changedAll;
  g_changedAll = false;
  return c;
}

void tick(const Vehicle& v)
{
  if (!v.any)
    return close();
  if (!(v.loadout && v.emergency) && (g_page == Page::Tones || g_page == Page::Reset))
    g_page = Page::Main, g_at = g_top = 0;
  auto build = [&]() -> std::vector<Row> {
    switch (g_page)
    {
    case Page::Tones: return tonesPage(v);
    case Page::Panel: return panelPage();
    case Page::Sound: return soundPage();
    case Page::Keys: return keysPage();
    case Page::Reset: return resetPage(v);
    default: return mainPage(v);
    }
  };
  std::vector<Row> rows = build();
  const input::Nav& n = input::nav();
  if (!input::capturing() && !rows.empty())
  {
    const int count = int(rows.size());
    if (n.up || n.down)
    {
      g_at = ((g_at + n.down - n.up) % count + count) % count;
      g_confirm = -1;
    }
    g_at = std::min(g_at, count - 1);
    const Row& r = rows[size_t(g_at)];
    if (r.change)
    {
      for (int i = 0; i < std::min(n.left, 5); ++i)
        r.change(-1);
      for (int i = 0; i < std::min(n.right, 5); ++i)
        r.change(1);
    }
    if (n.ok)
    {
      if (r.select)
        r.select();
      else if (r.change)
        r.change(1);
    }
    if (n.back)
    {
      if (g_page == Page::Main)
        return close();
      g_page = Page::Main, g_at = g_mainAt, g_top = 0;
    }
    rows = build();
  }
  if (g_open && !rows.empty())
  {
    static const char* const kTitles[] = {"Siren box", "Siren tones", "Panel", "Sound", "Keys", "Copy and reset"};
    // Laid out like the menu Luxart Vehicle Control has in FiveM: a banner, the page's name on black, rows on a see-through
    // black with the chosen one white, and what it does below.
    constexpr float kW = 0.50f, kRow = 0.034f, kX = 0.02f, kPad = 0.012f, kBanner = 0.070f, kTitle = 0.032f, kLine = 0.021f;
    constexpr int kShown = 13;
    const float x = kX;
    float y = 0.04f;
    g_at = std::min(g_at, int(rows.size()) - 1);
    const int shown = std::min(kShown, int(rows.size()));
    g_top = std::max(std::min(g_top, g_at), g_at - shown + 1);
    g_top = std::max(0, std::min(g_top, int(rows.size()) - shown));
    auto wide = [](float v) { return draw::wide(v); };
    drawRect(x, y, wide(kW), kBanner, 0x15171AFF);
    drawRect(x, y + kBanner - 0.004f, wide(kW * 0.5f), 0.004f, 0xD8232AFF);
    drawRect(x + wide(kW * 0.5f), y + kBanner - 0.004f, wide(kW * 0.5f), 0.004f, 0x2A5BE8FF);
    drawTextFont("LEONIDA VEHICLE CONTROL", x + wide(kW * 0.5f), y + 0.018f, 0.027f, 0xFFFFFFFF, 1, 1);
    y += kBanner;
    drawRect(x, y, wide(kW), kTitle, 0x000000F5);
    drawText(kTitles[int(g_page)], x + wide(kPad), y + 0.006f, 0.018f, 0x5DB6E5FF, 0);
    if (int(rows.size()) > shown)
      drawText((std::to_string(g_at + 1) + " / " + std::to_string(rows.size())).c_str(), x + wide(kW - kPad), y + 0.006f,
               0.018f, 0x5DB6E5FF, 2);
    y += kTitle;
    drawRect(x, y, wide(kW), kRow * float(shown), 0x0A0B0DC8);
    for (int i = 0; i < shown; ++i, y += kRow)
    {
      const Row& r = rows[size_t(g_top + i)];
      const bool on = g_top + i == g_at;
      if (on)
        drawRect(x, y, wide(kW), kRow, 0xF1F1F1FF);
      const uint32_t ink = on ? 0x0B0C0EFF : 0xF1F1F1FF;
      drawText(r.label.c_str(), x + wide(kPad), y + 0.007f, 0.0185f, ink, 0);
      std::string value = r.open ? ">" : r.value;
      if (on && r.change)
        value = "<  " + value + "  >";
      drawText(value.c_str(), x + wide(kW - kPad), y + 0.007f, 0.0185f, ink, 2);
    }
    const std::string& help = rows[size_t(g_at)].help;
    if (!help.empty())
    {
      const std::vector<std::string> lines = wrap(help);
      y += 0.004f;
      drawRect(x, y, wide(kW), 0.003f, 0x000000FF);
      drawRect(x, y, wide(kW), 0.014f + kLine * float(lines.size()), 0x0A0B0DC8);
      for (size_t i = 0; i < lines.size(); ++i)
        drawText(lines[i].c_str(), x + wide(kPad), y + 0.007f + kLine * float(i), 0.0155f, 0xF1F1F1FF, 0);
    }
  }
}
}
