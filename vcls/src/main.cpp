// VCLS: a siren box for the emergency vehicles of GTA VI story mode. This file is built twice: as a VCPDFR plugin
// (VCLS.dll, with VCLS_PLUGIN) and as a ViceHook plugin of its own (VCLS.asi).
//
// The way it is worked (lights, main siren with a cycle button, auxiliary siren, manual tones, air horn that pauses
// the siren, lock, park kill, reminder, turn signals) follows Luxart Vehicle Control for FiveM, by Lt. Caine, Faction
// and TrevorBarns; the panel's pictures and the button sounds are theirs (assets/luxart). The sirens are the game's own,
// files of yours, or synthesised here.
//
// GPL-3.0-or-later, see LICENSE.
#include "art.h"
#include "audio.h"
#include "config.h"
#include "factory.h"
#include "game.h"
#include "hud.h"
#include "input.h"
#include "menu.h"
#include "point.h"
#include "../sdk/vcpdfr/vcpdfr.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

HMODULE g_module = nullptr;

namespace
{
using control::Box;
using control::Fn;
using control::TapOrHold;

// An emergency vehicle VCLS works: the one you drive, and those you left with something on.
struct Unit
{
  Vehicle v;
  int slot = 0; // of the mixer
  uint64_t model = 0;
  config::Service service = config::Service::Police;
  Box box;
  control::Loadout loadout;
  int want = -1; // what the lights are kept at until wantUntil, whatever else switches them: 1 on, 0 off, -1 nothing
  bool hold = false; // for all of that time; else "on" is done once they are on
  double wantSince = 0, wantUntil = 0;
  double offAt = -100;   // VCLS switched them off
  double dropAt = -1;    // they went off by something else, not answered yet
  double sirenAt = -1;   // the siren starts then (the game's siren button)
  double tappedOn = -100; // it was started that way
  int stage = -1;        // of VCPDFR's light bar, as VCLS last saw or set it
  bool hornOff = false; // the game's horn is switched off in it
  bool muted = false;   // the game's siren is
  bool placed = false;
  bool gameSiren = true; // it has one
  double nextLook = 0;   // for one
  bool borrowed = false; // lights on just for the game's manual siren
  bool alone = false;    // the game's siren goes on in it with nobody at the wheel
  bool buttonDown = false; // the game's horn button, while VCLS holds it
  double buttonAt = 0;
  double hornAt = -100;    // that button was last down
  TapOrHold hornKey;       // for hands free
  TapOrHold hornButton;    // the game's button when it is the air horn: a tap of it is the game's siren switch
  bool lamps[extras::kLights] = {}; // its work and warning lights: they stay on when you get out
  extras::Body body;
  float distance = 0;      // from the camera
  int pattern = 0;         // of its light bar, chosen by you; 0 its own
  int patternStage = 0;    // the light bar was off, on, or on with the siren
  double patternAt = -1;   // it is set again then
};

std::vector<Unit> g_units;
control::Panel g_panel;
control::Signals g_signals;
Vehicle g_driven;       // any vehicle
bool g_road = false;    // it has turn signals
bool g_emergency = false;
double g_nextCheck = 0;
bool g_hornSeen = false; // the game's horn control answers on this build
double g_exitAt = -100;  // the game's button for getting out was last down
bool g_exitSeen = false; // and it answers on this build
bool g_dropped = false;  // the lights of the car you drive were off when the frame's scripts began
bool g_greeted = false;
bool g_openMenu = false; // asked for from VCPDFR's menu
bool g_takedown = false; // the high beams of the car you drive, by the takedown key
bool g_flash = false;    // they flash
bool g_beams = false;    // and are on now
bool g_dark = false;     // its head and tail lamps are kept off
bool g_left = false, g_right = false, g_hazard = false; // pressed on the panel, for the turn signals
TapOrHold g_radio{0.6};  // the panel's RAD
bool g_over = false;     // unloading: nothing is touched any more

// ---- Files: mods\vcls\, or mods\vcpdfr\plugins\vcls\ as a VCPDFR plugin ----
std::wstring g_folder;

std::wstring folder()
{
  if (!g_folder.empty())
    return g_folder;
  wchar_t b[MAX_PATH] = {};
  const DWORD n = GetModuleFileNameW(g_module, b, MAX_PATH);
  std::wstring p(b, n < MAX_PATH ? n : 0);
  p = p.substr(0, p.find_last_of(L"\\/") + 1) + L"vcls\\";
  CreateDirectoryW(p.c_str(), nullptr);
  return p;
}

std::wstring wide(const std::string& s)
{
  std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], int(w.size()));
  return w;
}

bool readFile(const std::string& name, std::string* out)
{
  FILE* f = _wfopen((folder() + wide(name)).c_str(), L"rb");
  if (!f)
    return false;
  out->clear();
  char b[16384];
  while (const size_t n = std::fread(b, 1, sizeof(b), f))
  {
    out->append(b, n);
    if (out->size() > 64u * 1024u * 1024u)
      break;
  }
  std::fclose(f);
  return true;
}

// Beside the old one first, then in its place: a crash half way leaves the old one.
bool writeFile(const std::string& name, const std::string& text)
{
  const std::wstring to = folder() + wide(name), fresh = to + L".new";
  FILE* f = _wfopen(fresh.c_str(), L"wb");
  if (!f)
    return false;
  const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  return std::fclose(f) == 0 && ok && MoveFileExW(fresh.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// The files in the sirens folder, made here with a word on what goes in it.
std::vector<std::string> sirenFiles()
{
  const std::wstring in = folder() + L"sirens\\";
  if (CreateDirectoryW(in.c_str(), nullptr))
    writeFile("sirens\\Put your siren files here.txt",
              "Every WAV, MP3, OGG (Vorbis) or FLAC file here is a siren tone, and so is each siren in an .awc file from a\r\n"
              "FiveM siren pack. In the menu, choose Sirens: My sound files, then Look for new files.\r\n\r\n"
              "A file's name is the tone's name, and a number in front puts it in order: \"1 Wail.wav\", \"2 Yelp.mp3\".\r\n"
              "With \"horn\" in its name it is the air horn, with \"manual\" the manual tone, with \"aux\" the auxiliary one.\r\n"
              "Files are looped for as long as the tone is on, up to two minutes long.\r\n");
  std::vector<std::string> out;
  WIN32_FIND_DATAW fd;
  const HANDLE h = FindFirstFileW((in + L"*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE)
    return out;
  do
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
    {
      char name[MAX_PATH * 3 + 1] = {};
      if (WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof(name), nullptr, nullptr) > 0)
        out.push_back(name);
    }
  while (FindNextFileW(h, &fd));
  FindClose(h);
  std::sort(out.begin(), out.end());
  return out;
}

// ---- Vehicles ----
config::Service serviceOf(uint64_t model)
{
  static const uint64_t medical[] = {game::modelKey("ambulance"), game::modelKey("ambulance2")};
  static const uint64_t fire[] = {game::modelKey("firetruk"), game::modelKey("firetruk2"), game::modelKey("firetruck"),
                                  game::modelKey("pumper")};
  for (uint64_t m : medical)
    if (m == model)
      return config::Service::Medical;
  for (uint64_t m : fire)
    if (m == model)
      return config::Service::Fire;
  return config::Service::Police;
}

bool isEmergency(const Vehicle& v)
{
  // VCPDFR's patrol cars and other built ones pass for plain cars: their light bar gives them away.
  return game::police(v) || game::vehicleClass(v) == 18 || config::extraModel(game::model(v)) || game::lights(v) ||
         game::patrolCar() == v;
}

Unit* unitOf(const Vehicle& v)
{
  for (Unit& u : g_units)
    if (u.v == v)
      return &u;
  return nullptr;
}

void quiet(const Unit& u)
{
  for (int s = 0; s < mix::kSlots; ++s)
    audio::tone(u.slot, mix::Slot(s), nullptr);
}

// The game gets the vehicle back as it was. With the lights on the factory siren stays muted: it would start by
// itself.
void giveBack(Unit& u)
{
  if (!game::exists(u.v))
    return;
  if (u.muted && !game::lights(u.v))
    game::muteFactorySiren(u.v, false), u.muted = false;
  if (u.hornOff)
    game::enableHorn(u.v, true);
  u.hornOff = false;
  if (u.alone)
    game::sirenWithNoDriver(u.v, false);
  u.alone = false;
}

// Its tones again: they may come from somewhere else now, with other numbers.
void refit(Unit& u)
{
  u.loadout = config::loadout(u.model, u.service, u.gameSiren);
  u.box.main = u.box.main >= 0 ? u.loadout.next(-1) : -1;
  u.box.aux = u.box.aux >= 0 ? u.loadout.aux : -1;
  u.box.air = u.box.last = -1;
}

bool byVcpdfr(const Vehicle& v)
{
  int stage;
  return game::lightBar(v, &stage);
}

// The light bar's pattern when none is chosen: the first, and VCPDFR takes the second for lights with no siren.
void ownPattern(Unit& u)
{
  u.pattern = 0, u.patternAt = -1;
  if (game::exists(u.v) && game::lights(u.v))
    game::setPattern(u.v, u.patternStage < 2 && byVcpdfr(u.v) && game::hasPattern(u.v, 2) ? 2 : 1);
}

// The one you chose: set again a moment after the lights or the siren went on, when the game and VCPDFR set theirs.
void keepPattern(Unit& u, double now)
{
  const int stage = !game::lights(u.v) ? 0 : u.box.main >= 0 || u.box.aux >= 0 ? 2 : 1;
  if (stage != u.patternStage)
    u.patternStage = stage, u.patternAt = now + 0.5;
  if (!u.pattern || !stage || u.patternAt < 0 || now < u.patternAt)
    return;
  u.patternAt = -1;
  game::setPattern(u.v, u.pattern);
}

void nextPattern(Unit& u, double now)
{
  int n = u.pattern;
  while (++n <= game::kPatterns && !game::hasPattern(u.v, n))
    ;
  if (n <= game::kPatterns)
    u.pattern = n, u.patternAt = now;
  else if (u.pattern)
    ownPattern(u);
  else
    showNotification("VCLS: this vehicle has just the one flash pattern.");
}

bool gamesOwn(int tone)
{
  const synth::ToneRef t = config::tone(tone);
  return t && t->kind == synth::Kind::Game;
}

// What of the game's own siren and horn the box sounds now.
factory::Want wanted(const Box& b)
{
  factory::Want w;
  for (int i : {b.sounding(), b.air})
    if (gamesOwn(i))
    {
      const int t = config::tone(i)->game;
      if (t == synth::kGameHorn)
        w.horn = true;
      else
        w.tone = t;
    }
  return w;
}

Unit& takeOn(const Vehicle& v)
{
  if (Unit* u = unitOf(v))
    return *u;
  if (g_units.size() >= size_t(mix::kCars))
  {
    // The one left longest ago makes room.
    quiet(g_units.front());
    giveBack(g_units.front());
    g_units.erase(g_units.begin());
  }
  Unit u;
  u.v = v;
  for (u.slot = 0; u.slot < mix::kCars; ++u.slot)
    if (std::none_of(g_units.begin(), g_units.end(), [&](const Unit& o) { return o.slot == u.slot; }))
      break;
  u.model = game::model(v);
  u.service = serviceOf(u.model);
  u.gameSiren = factory::has(v);
  u.body = game::body(v);
  u.loadout = config::loadout(u.model, u.service, u.gameSiren);
  u.box.quietSince = game::now();
  static const char* const kServices[] = {"police", "medical", "fire"};
  static const char* const kFrom[] = {"the game's own", "your files", "synthesised"};
  game::log("driving model %016llX: %s, class %d%s%s, sirens: %s", static_cast<unsigned long long>(u.model),
            kServices[int(u.service)], game::vehicleClass(v), game::police(v) ? "" : ", not law enforcement to the game",
            u.gameSiren ? "" : ", no siren of the game's", kFrom[u.loadout.source]);
  g_units.push_back(u);
  return g_units.back();
}

// ---- Lights ----
// VCPDFR works the same light bar. Its stages take "off" for the second tap of the siren button and put the lights on
// again, and when you get out it lights a car that was lit in the last seconds. Its script runs before VCLS's (see
// watchMain), so what VCLS wants is settled here in the same frame: nothing of it is seen.
constexpr double kSwitching = 0.8, kGettingOut = 3.5; // seconds the lights are kept as wanted
constexpr double kExit = 3.0;       // lights that go off this soon after the button for getting out: the game did it
constexpr double kAnswer = 0.12;    // VCPDFR puts the lights on again within this, when it does
constexpr double kDoubleTap = 0.4;  // VCPDFR's lightbar_quick_off: a double tap is lights off, never a siren

void keepLights(Unit& u, bool on, double now, double seconds, bool hold)
{
  u.want = on ? 1 : 0;
  u.hold = hold;
  u.wantSince = now;
  u.wantUntil = now + seconds;
  u.dropAt = u.sirenAt = -1;
}

void trailerLights(const Unit& u, bool on)
{
  if (!config::settings().trailers)
    return;
  const Vehicle t = game::trailer(u.v);
  if (game::exists(t))
    game::setLights(t, on, false), game::muteFactorySiren(t, true);
}

void switchLights(Unit& u, bool on, double now)
{
  keepLights(u, on, now, kSwitching, false);
  if (!on)
    u.offAt = now;
  game::setLights(u.v, on, false);
  trailerLights(u, on);
}

// What the lights are, or are kept at.
bool lightsOf(Unit& u, double now)
{
  const bool on = game::lights(u.v);
  if (u.want == 1 && on && !u.hold)
    u.want = -1;
  if (u.want < 0)
    return on;
  const bool wanted = u.want == 1;
  if (now >= u.wantUntil)
  {
    if (on != wanted)
      game::log("the lights didn't stay %s", wanted ? "on" : "off");
    u.want = -1;
    return on;
  }
  if (on != wanted)
  {
    static bool said = false;
    if (!said && game::vcpdfr() && !wanted)
      game::log("VCPDFR put the lights on again: undone in %s frame", g_dropped ? "the same" : "the next"), said = true;
    game::setLights(u.v, wanted, u.hold || now - u.wantSince > 0.35);
  }
  return wanted;
}

// The same for the car you drive, with what else can switch them: the game's own siren button, the game as you get
// out, VCPDFR. TAPPED: the siren button's second tap, as VCPDFR's stages count it.
bool lightsDriven(Unit& u, double now, bool* tapped)
{
  *tapped = false;
  const bool dropped = g_dropped;
  const bool on = lightsOf(u, now);
  g_dropped = false;
  if (u.want >= 0 || !u.box.lights)
  {
    u.dropAt = -1;
    return on;
  }
  if (u.dropAt < 0 && (dropped || !on))
    u.dropAt = now;
  if (u.dropAt < 0)
    return on;
  if (now - g_exitAt < kExit)
  {
    keepLights(u, true, now, kSwitching, true);
    return lightsOf(u, now);
  }
  if (on)
  {
    u.dropAt = -1;
    *tapped = game::vcpdfr();
    return true;
  }
  if (game::vcpdfr() && now - u.dropAt < kAnswer)
    return true;
  u.dropAt = -1;
  return false;
}

// ---- Sound ----
void place(Unit& u, bool driven)
{
  float d, side;
  game::heard(u.v, &d, &side);
  u.distance = d;
  mix::Place p;
  // Under the game's own sounds, not over them. (At 1 it drowned out everything else.)
  constexpr float kLevel = 0.42f;
  p.gain = kLevel * (d <= 9.f ? 1.f : 9.f / d) * std::max(0.f, 1.f - d / 600.f);
  p.pan = side * 0.8f * std::max(0.f, std::min(1.f, (d - 5.f) / 12.f));
  p.cutoff = std::max(900.f, 7000.f * std::exp(-std::max(0.f, d - 9.f) / 110.f)); // (a horn behind a grille has no hiss)
  p.room = std::min(0.7f, 0.25f + d / 120.f);
  if (driven && d < 1.7f && config::settings().sound.cabin)
    p.gain = kLevel * 0.55f, p.cutoff = 1500.f, p.room = 0.1f;
  audio::place(u.slot, p, !u.placed);
  u.placed = true;
}

void sound(const Unit& u)
{
  auto mine = [](int tone) { return gamesOwn(tone) ? nullptr : config::tone(tone); };
  audio::tone(u.slot, mix::Main, mine(u.box.sounding()));
  audio::tone(u.slot, mix::Aux, mine(u.box.aux));
  audio::tone(u.slot, mix::Air, mine(u.box.air));
}

void click(synth::Click c)
{
  const config::Sound& s = config::settings().sound;
  const bool reminder = c == synth::Click::Reminder || c == synth::Click::LockedPress;
  audio::click(c, s.style, reminder ? s.reminders : s.buttons);
}

// ---- Every frame ----
// The high beams, on or flashing. Every frame: the game's own switch works them too.
void beams(double now)
{
  const bool on = g_flash ? extras::flashOn(now) : g_takedown;
  if ((on || g_beams) && game::exists(g_driven))
    game::highBeams(g_driven, on);
  g_beams = on;
}

void dark(bool on)
{
  if (on != g_dark && game::exists(g_driven))
    game::headlights(g_driven, on ? game::Headlights::Off : game::Headlights::Automatic);
  g_dark = on;
}

// The car's own lamps as the game had them.
void lampsBack()
{
  g_takedown = g_flash = false;
  beams(0);
  dark(false);
}

// Its work and warning lights, drawn for this frame.
void lamps(const Unit& u, bool driven, double now)
{
  if (u.distance > 150.f || std::none_of(std::begin(u.lamps), std::end(u.lamps), [](bool b) { return b; }))
    return;
  const control::Signals::State signal = driven ? g_signals.state : control::Signals::None;
  for (const extras::Lamp& l : extras::lamps(u.lamps, u.body, now, config::settings().workLights, signal))
    game::light(u.v, l);
}

// The panel's keys, by the pointer or a key of their own on the keyboard.
struct Bound
{
  input::Key key;
  Fn fn;
};
const Bound kBound[] = {{input::HandsFree, Fn::HandsFree}, {input::Radio, Fn::Radio}, {input::Takedown, Fn::Takedown},
                        {input::TakedownFlash, Fn::TakedownFlash}, {input::AlleyLeft, Fn::AlleyLeft},
                        {input::AlleyRight, Fn::AlleyRight}, {input::Scene, Fn::Scene},
                        {input::TracerLeft, Fn::TracerLeft}, {input::TracerRear, Fn::TracerRear},
                        {input::InnerEdge, Fn::InnerEdge}, {input::TailCut, Fn::TailCut},
                        {input::Override, Fn::Override}};

// The keyboard's name for what F does, "" for none.
std::string keyFor(Fn f)
{
  const Bound more[] = {{input::Siren, Fn::Siren}, {input::Aux, Fn::Aux}, {input::Lock, Fn::Lock},
                        {input::Lights, Fn::LightsKey}, {input::Horn, Fn::Horn}, {input::Cycle, Fn::Manual},
                        {input::Left, Fn::Left}, {input::Right, Fn::Right}, {input::Hazard, Fn::Hazard}};
  for (const auto& list : {std::vector<Bound>(std::begin(kBound), std::end(kBound)), std::vector<Bound>(std::begin(more), std::end(more))})
    for (const Bound& b : list)
      if (b.fn == f && input::code(b.key))
        return input::keyName(b.key);
  return {};
}

// The tone WAIL, YELP or T3 is for. With several for one of them, a press goes on to the next, and after the last
// it is off.
int toneOf(const Unit& u, Fn f)
{
  std::vector<int> its;
  for (size_t i = 0; i < u.loadout.tones.size(); ++i)
    if (u.loadout.use[i] != control::Use::Off && hud::keyOf(u.loadout.tones[i]) == f)
      its.push_back(u.loadout.tones[i]);
  if (its.empty())
    return -1;
  const auto now = std::find(its.begin(), its.end(), u.box.main);
  return now == its.end() ? its.front() : now + 1 == its.end() ? *now : *(now + 1);
}

void press(Unit& u, Fn f, control::Buttons& b, double now)
{
  switch (f)
  {
  case Fn::None: return;
  case Fn::Left: g_left = true; return;
  case Fn::Right: g_right = true; return;
  case Fn::Hazard: g_hazard = true; return;
  case Fn::Off: b.stage = 0; return;
  case Fn::Lights: case Fn::Standby: b.stage = 1; return;
  case Fn::LightsSiren: b.stage = 2; return;
  case Fn::LightsKey: b.lights = true; return;
  case Fn::Siren: b.siren = true; return;
  case Fn::Aux: b.aux = true; return;
  case Fn::Lock: b.lock = true; return;
  case Fn::Wail: case Fn::Yelp: case Fn::T3: b.pick = toneOf(u, f); break;
  default: break;
  }
  b.other = true;
  if (g_panel.locked)
    return;
  bool on;
  auto lamp = [&](extras::Light l) { on = u.lamps[l] = !u.lamps[l]; };
  switch (f)
  {
  case Fn::HandsFree:
    on = config::settings().rules.handsFree = !config::settings().rules.handsFree;
    config::touch();
    break;
  case Fn::Takedown:
    on = g_takedown = !g_takedown;
    if (on)
      dark(false);
    break;
  case Fn::TakedownFlash:
    on = g_flash = !g_flash;
    if (on)
      dark(false);
    break;
  case Fn::TailCut:
    on = !g_dark;
    if (on)
      lampsBack();
    dark(on);
    break;
  case Fn::AlleyLeft: lamp(extras::AlleyLeft); break;
  case Fn::AlleyRight: lamp(extras::AlleyRight); break;
  case Fn::Scene: lamp(extras::Scene); break;
  case Fn::TracerLeft: lamp(extras::TracerLeft); break;
  case Fn::TracerRear: lamp(extras::TracerRear); break;
  case Fn::InnerEdge: lamp(extras::InnerEdge); break;
  case Fn::Override: nextPattern(u, now), on = u.pattern != 0; break;
  default: return; // held ones, and the tones
  }
  click(on ? synth::Click::Up : synth::Click::Down);
}

void radio(TapOrHold::What what)
{
  if (what == TapOrHold::Nothing)
    return;
  click(synth::Click::Up);
  if (!game::callBackup(what == TapOrHold::Held))
    showNotification("VCLS: RAD calls backup when you're on duty in VCPDFR.");
}

void getOut()
{
  factory::release();
  lampsBack();
  g_radio = TapOrHold{0.6};
  if (Unit* u = unitOf(g_driven))
  {
    const double now = game::now();
    if (u->borrowed)
      u->borrowed = false, u->offAt = now;
    u->buttonDown = false;
    u->hornKey = u->hornButton = TapOrHold{};
    if (now - u->tappedOn < kExit)
      control::Panel::silence(u->box); // that was you getting out, not the siren button
    control::Panel::leave(u->box, config::settings().rules);
    giveBack(*u);
    // The game switches the lights off as you get out, VCPDFR switches them on: they stay as you left them.
    if (u->box.lights)
      keepLights(*u, true, now, kGettingOut, true);
    else if (now - u->offAt < 6.0)
      keepLights(*u, false, now, kGettingOut, true), u->muted = true;
  }
  g_dropped = false;
  g_signals = control::Signals{};
  g_driven = {};
  g_emergency = g_road = false;
}

void getIn(const Vehicle& v)
{
  g_driven = v;
  const int c = game::vehicleClass(v);
  g_road = c != 13 && c != 14 && c != 15 && c != 16 && c != 21; // not cycles, boats, helicopters, planes, trains
  g_emergency = false;
  g_nextCheck = 0;
}

// The tap of the game's button that just came is for the siren's next tone, or after the last one for all off.
bool handsFree(const Unit& u, double now)
{
  return config::settings().rules.handsFree && !g_panel.locked && u.box.main >= 0 && now - u.hornAt < 0.6;
}

// The car you drive, with a VCPDFR that says what stage its light bar is on: the game's siren button and VCPDFR's off
// key change it, and VCLS puts it where the siren box is.
bool lightsByStage(Unit& u, int stage, control::Buttons& b, double now)
{
  u.want = -1;
  u.dropAt = u.sirenAt = -1;
  // Hands free, the siren button's tap is the next tone: VCPDFR took it for off. (After the last one it is off.)
  if (handsFree(u, now) && u.stage == VC_LIGHTS_AND_SIREN && stage == VC_LIGHTS_OFF)
  {
    b.nextOff = true;
    return true;
  }
  // The siren button got to the siren.
  if (stage == VC_LIGHTS_AND_SIREN && u.stage != stage && u.box.main < 0 && u.box.aux < 0 && !g_panel.locked)
    b.siren = true;
  if (u.stage >= 0 && (stage > 0) != (u.stage > 0))
    trailerLights(u, stage > 0);
  return stage > 0;
}

void tellStage(Unit& u, int stage, bool factorySiren, double now)
{
  const Box& x = u.box;
  const int to = factorySiren ? VC_LIGHTS_AND_SIREN
                 : !x.lights  ? VC_LIGHTS_OFF
                 : x.main >= 0 || x.aux >= 0 ? VC_LIGHTS_AND_SIREN
                                             : VC_LIGHTS_ONLY;
  u.stage = to;
  if (to == stage)
    return;
  game::setLightBar(to);
  if ((to > 0) != (stage > 0))
    trailerLights(u, to > 0);
  if (to == VC_LIGHTS_OFF)
    u.offAt = now;
}

// The same with no such VCPDFR: by the lights alone.
bool lightsByThemselves(Unit& u, control::Buttons& b, double now)
{
  if (game::exitButton())
  {
    if (!g_exitSeen)
      game::log("the game's button for getting out is read");
    g_exitSeen = true;
    g_exitAt = now;
  }
  bool tapped;
  bool lights = lightsDriven(u, now, &tapped);
  if (handsFree(u, now) && (tapped || (!lights && u.box.lights)))
  {
    if (!lights)
      switchLights(u, true, now);
    b.nextOff = lights = true, tapped = false;
  }
  if (!lights || g_panel.locked)
    u.sirenAt = -1;
  else if (tapped)
  {
    // The game's siren button goes lights, siren, off, as VCPDFR has it, with VCLS's siren.
    static bool said = false;
    if (!said)
      game::log("VCPDFR's second tap of the game's siren button works VCLS's siren");
    said = true;
    // Standing still, it may be you getting out, as long as that button hasn't been read once.
    if (u.box.main < 0)
      u.sirenAt = now + kDoubleTap;
    else if (g_exitSeen || game::speed(u.v) > 2.f)
      b.lights = true;
  }
  else if (u.sirenAt >= 0 && now >= u.sirenAt)
  {
    u.sirenAt = -1;
    if (u.box.main < 0 && !b.siren)
      b.siren = true, u.tappedOn = now;
  }

  return lights;
}

void drive(Unit& u, double now)
{
  const config::Settings& s = config::settings();
  if (!u.gameSiren && now >= u.nextLook)
  {
    u.nextLook = now + 1.0;
    u.gameSiren = factory::has(u.v);
    if (u.gameSiren)
      game::log("the car has a siren of the game's now"), refit(u);
  }
  if (u.alone)
    game::sirenWithNoDriver(u.v, false), u.alone = false;
  control::Buttons b;
  const bool hands = s.rules.handsFree && u.box.lights && !g_panel.locked;
  bool rad = false;
  if (!hud::moving() && !input::capturing())
  {
    b.lights = input::pressed(input::Lights);
    b.siren = input::pressed(input::Siren);
    b.aux = input::pressed(input::Aux);
    b.lock = input::pressed(input::Lock);
    b.cycle = input::held(input::Cycle);
    b.horn = input::held(input::Horn);
    for (int i = 0; i < 10; ++i)
      if (input::pressed(input::Key(input::Tone1 + i)))
        b.tone = i;
    // The horn's key answers a VCPDFR prompt now: a short tap is the answer, held longer it is the horn.
    if (b.horn && input::code(input::Horn) == game::promptKey() && input::heldFor(input::Horn) < VC_TAP)
      b.horn = false;
    // Hands free, a tap of it is the next tone.
    if (u.hornKey.step(b.horn && hands, now) == TapOrHold::Tapped)
      b.next = true;
    b.horn = b.horn && (!hands || u.hornKey.holding());
    for (const Bound& k : kBound)
      if (input::pressed(k.key))
        press(u, k.fn, b, now);
    if (point::on())
    {
      const point::Press p = point::tick(hud::areas(), now);
      press(u, p.hit, b, now);
      b.manual = p.held == Fn::Manual;
      b.horn = b.horn || p.held == Fn::Horn;
      rad = p.held == Fn::Radio;
      // The wheel pushes the lever.
      const int at = !u.box.lights ? 0 : u.box.main >= 0 || u.box.aux >= 0 ? 2 : 1;
      if (p.wheel && p.hit == Fn::None)
        b.stage = std::max(0, std::min(2, at + (p.wheel > 0 ? 1 : -1)));
      if (b.stage == at)
        b.stage = -1;
    }
    rad = rad || input::held(input::Radio);
  }
  radio(g_radio.step(rad && !g_panel.locked, now));
  if (g_dark && game::headlightButton())
    g_dark = false; // you switched them yourself
  beams(now);
  if (game::hornButton())
    u.hornAt = now;
  // The game's horn button does what it does in the game when the game's horn is the air horn.
  if (s.takeHorn && u.loadout.horn >= 0 && !gamesOwn(u.loadout.horn))
  {
    const bool down = game::hornButton();
    if (down && !g_hornSeen)
      game::log("the game's horn button works the air horn"), g_hornSeen = true;
    if (u.hornButton.step(down, now) == TapOrHold::Tapped && hands)
      b.nextOff = true;
    if (u.hornButton.holding())
      b.horn = true, factory::noTap();
    // Its horn is only taken away once its button is known to reach VCLS.
    if (g_hornSeen && !u.hornOff)
      game::enableHorn(u.v, false), u.hornOff = true;
  }
  else if (u.hornOff)
    game::enableHorn(u.v, true), u.hornOff = false;
  // Held for one of the game's tones, that button's taps don't get to the game: with the siren on, one is "off".
  const bool button = factory::holdsButton() && game::hornButton();
  if (button && !u.buttonDown)
    u.buttonAt = now;
  if (!button && u.buttonDown && factory::holdsButton() && now - u.buttonAt < 0.35)
    (hands ? b.nextOff : b.lights) = true;
  u.buttonDown = button;

  int stage = -1;
  const bool byStage = game::lightBar(u.v, &stage);
  const bool lights = byStage ? lightsByStage(u, stage, b, now) : lightsByThemselves(u, b, now);
  const control::Outcome out = g_panel.step(u.box, u.loadout, s.rules, b, lights && !u.borrowed, now);
  factory::Want want = wanted(u.box);
  want.ownHorn = u.hornOff;
  const bool factorySiren = factory::drive(u.v, want, game::factorySirenSounds(u.v), now);
  // The game's siren needs the lights on. For its manual siren with the lights off they are, just that long.
  const bool borrowed = u.borrowed;
  u.borrowed = factorySiren && !u.box.lights;
  if (byStage)
  {
    if (out.lights == 0 && stage == VC_LIGHTS_OFF)
      trailerLights(u, false); // hands free, the last tap: the car's are off already
    tellStage(u, stage, factorySiren, now);
  }
  else if (out.lights == 1 || (out.lights == 0 && !u.borrowed))
    switchLights(u, out.lights == 1, now);
  else if (u.borrowed != borrowed && (u.borrowed || !u.box.lights))
    switchLights(u, u.borrowed, now);
  for (synth::Click c : out.clicks)
    click(c);
  if (out.lockedReminder)
    showNotification("VCLS: the siren box is locked.");
  else if (out.lockToggled && !s.panel.shown)
    showNotification(g_panel.locked ? "VCLS: siren box locked." : "VCLS: siren box unlocked.");
  // Each frame: other mods, and the game when you get in, give it its sound back.
  const control::Loadout& l = u.loadout;
  if (s.muteFactory || gamesOwn(l.manual) || gamesOwn(l.manualHorn) || std::any_of(l.tones.begin(), l.tones.end(), gamesOwn))
    game::muteFactorySiren(u.v, !factorySiren), u.muted = !factorySiren;
  else if (u.muted)
    game::muteFactorySiren(u.v, false), u.muted = false;
}

void greet()
{
  if (g_greeted)
    return;
  g_greeted = true;
  const std::string text = "VCLS: " + input::keyName(input::Lights) + " lights, " + input::keyName(input::Siren) +
                           " siren, " + input::keyName(input::Cycle) + " siren and next tone, " +
                           input::keyName(input::Horn) + " air horn, " + input::keyName(input::Panel) + " press the panel's keys, " +
                           input::keyName(input::Menu) + " menu.";
  showNotification(text.c_str());
}

// Who sounds the siren, and which key is held for the horn: told when it changes.
void tellVcpdfr(bool driving)
{
  static int siren = -1, key = -1;
  // Muted or not, VCLS sees to it, and goes by VCPDFR's stages.
  const int s = config::settings().muteFactory || config::settings().sound.source != config::Source::Synth, k = driving ? input::code(input::Horn) : 0;
  if (s != siren)
    game::takeSiren(s != 0), siren = s;
  if (k != key)
    game::shareKey(k), key = k;
}

// Which keys and pad buttons are VCPDFR's. They're set in its menu: read again when that closes, and as you get in.
void learnVcpdfr()
{
#ifdef VCLS_PLUGIN
  const char* const kSettings = "..\\..\\vcpdfr.ini";
#else
  const char* const kSettings = "..\\vcpdfr\\vcpdfr.ini";
#endif
  static bool known = false;
  std::string text;
  if (game::vcpdfr() && (readFile(kSettings, &text) || !known))
    input::vcpdfr(text), known = true;
}

// A key both have, because it was changed in VCPDFR or by hand: said once.
void warnOfClash()
{
  static std::string said;
  const std::string clash = input::policeClash();
  if (clash == said)
    return;
  said = clash;
  if (clash.empty())
    return;
  game::log("[keys] %s", clash.c_str());
  showNotification(("VCLS: " + clash + ". Change one of them: " + input::keyName(input::Menu) + ", then Keys.").c_str());
}

void tick()
{
  if (g_over)
    return;
  const double now = game::now();
  audio::alive();
  input::tick(menu::open() || hud::moving() || point::on());

  const Vehicle v = game::driving();
  if (v != g_driven)
  {
    if (g_driven.valid())
      getOut();
    if (v.valid())
      getIn(v), learnVcpdfr();
  }
  static bool theirMenu = false;
  const bool theirMenuWas = theirMenu;
  theirMenu = game::policeMenuOpen();
  if (theirMenuWas && !theirMenu)
    learnVcpdfr();
  const std::string refused = input::refused();
  if (!refused.empty())
    showNotification(refused.c_str());
  if (menu::changedAll())
  {
    g_nextCheck = 0;
    g_emergency = false;
    for (Unit& u : g_units)
      refit(u);
  }
  if (g_driven.valid() && !g_emergency && now >= g_nextCheck)
  {
    g_nextCheck = now + 0.5;
    g_emergency = isEmergency(g_driven);
    if (g_emergency)
    {
      takeOn(g_driven);
      greet();
    }
    else if (Unit* u = unitOf(g_driven))
    {
      // You said it isn't one after all.
      quiet(*u);
      giveBack(*u);
      g_units.erase(g_units.begin() + (u - g_units.data()));
    }
  }

  Unit* mine = g_emergency ? unitOf(g_driven) : nullptr;
  tellVcpdfr(mine != nullptr);
  if (mine)
    warnOfClash();
  if (!mine || menu::open() || hud::moving() || game::policeMenuOpen())
    point::close();
  else if (!input::capturing())
    point::key(input::pressed(input::Panel), input::held(input::Panel), now);
  if (mine)
    drive(*mine, now);

  // Vehicles you left: their sirens last as long as their lights and themselves.
  for (size_t i = g_units.size(); i-- > 0;)
  {
    Unit& u = g_units[i];
    const bool driven = &u == mine;
    if (game::dead(u.v))
    {
      quiet(u);
      g_units.erase(g_units.begin() + std::ptrdiff_t(i));
      mine = g_emergency ? unitOf(g_driven) : nullptr;
      continue;
    }
    if (!driven && (u.want >= 0 || u.muted || u.box.main >= 0 || u.box.aux >= 0))
    {
      if (lightsOf(u, now))
      {
        const bool factorySiren = wanted(u.box).tone != factory::None;
        if (factorySiren != u.alone)
          game::sirenWithNoDriver(u.v, factorySiren), u.alone = factorySiren, u.muted = !factorySiren;
        if (factorySiren || u.muted)
          game::muteFactorySiren(u.v, !factorySiren);
      }
      else
      {
        control::Panel::silence(u.box);
        u.box.lights = false;
        if (u.want < 0)
          giveBack(u);
      }
    }
    place(u, driven);
    sound(u);
    keepPattern(u, now);
    lamps(u, driven, now);
  }
  audio::volume(config::settings().sound.sirens);

  if (g_driven.valid() && g_road && config::settings().signals && !input::capturing())
  {
    std::vector<synth::Click> clicks;
    // Backspace is the menu's while one is open, and so is the press that closed it until it's let go.
    static double menuAt = -100;
    if (menu::open() || hud::moving() || point::on() || game::policeMenuOpen())
      menuAt = now;
    const bool hazard = input::held(input::Hazard) && now - input::heldFor(input::Hazard) > menuAt + 0.1;
    bool changed = g_signals.step(input::pressed(input::Left) || g_left, input::pressed(input::Right) || g_right, hazard,
                                  game::speed(g_driven), now, &clicks);
    if (g_hazard)
      g_signals.hazard(&clicks), changed = true;
    if (changed)
      game::indicators(g_driven, g_signals.state == control::Signals::Left || g_signals.state == control::Signals::Hazard,
                       g_signals.state == control::Signals::Right || g_signals.state == control::Signals::Hazard);
    for (synth::Click c : clicks)
      click(c);
  }

  g_left = g_right = g_hazard = false;

  // The menu and the panel.
  if (hud::moving())
    hud::move();
  else
  {
    // One menu at a time, this one or VCPDFR's: the last one opened.
    if (menu::open() && !input::capturing() && game::policeMenuOpen())
      menu::close();
    if (g_openMenu && !g_driven.valid())
      showNotification("VCLS: get in a vehicle first.");
    if (g_driven.valid() && !input::capturing() && (g_openMenu ? !menu::open() : input::pressed(input::Menu)))
    {
      game::closePoliceMenu();
      menu::toggle();
    }
    g_openMenu = false;
    if (menu::open())
    {
      menu::Vehicle m;
      m.any = g_driven.valid();
      m.emergency = mine != nullptr;
      m.model = game::model(g_driven);
      m.added = config::extraModel(m.model);
      if (mine)
        m.service = mine->service, m.loadout = &mine->loadout;
      menu::tick(m);
    }
  }
  if ((mine && (config::settings().panel.shown || point::on())) || hud::moving())
  {
    hud::Shown shown;
    auto lit = [&](Fn f, bool on) { shown.lit[int(f)] = on; };
    if (mine)
    {
      shown.box = mine->box;
      shown.pattern = mine->pattern;
      const Fn drawn[extras::kLights] = {Fn::AlleyLeft, Fn::AlleyRight, Fn::Scene, Fn::TracerLeft, Fn::TracerRear, Fn::InnerEdge};
      for (int i = 0; i < extras::kLights; ++i)
        lit(drawn[i], mine->lamps[i]);
      lit(Fn::Override, mine->pattern != 0);
      static double next = 0;
      static bool units = false;
      if (now >= next)
        next = now + 0.5, units = game::backup() > 0;
      lit(Fn::Radio, units || g_radio.holding());
    }
    lit(Fn::HandsFree, config::settings().rules.handsFree);
    lit(Fn::Takedown, g_takedown);
    lit(Fn::TakedownFlash, g_flash);
    lit(Fn::TailCut, g_dark);
    point::show(&shown);
    shown.key = keyFor(shown.over);
    shown.signals = g_signals.state, shown.locked = g_panel.locked;
    hud::draw(shown, now);
  }
  input::keepFromGame(mine != nullptr, menu::open() || hud::moving() || point::on());
}

void scriptMain()
{
  game::log("version " MOD_VERSION " on ViceHook %06X, game build %u%s", getHookVersion(), getGameVersion(),
            game::vcpdfr() ? ", beside VCPDFR" : "");
  art::loadSirens();
  const double before = game::now();
  config::load(readFile, writeFile, [](const std::string& s) { game::log("%s", s.c_str()); }, sirenFiles, factory::available());
  if (config::recordings())
    game::log("%d siren(s) of yours read in %.2f s", config::recordings(), game::now() - before);
  input::load();
  learnVcpdfr();
  art::load(folder() + L"panel\\");
#ifdef VCLS_PLUGIN
  menu::setSirensFolder("mods\\vcpdfr\\plugins\\vcls\\sirens");
#else
  menu::setSirensFolder("mods\\vcls\\sirens");
#endif
  audio::start();
  double soundCheck = game::now() + 3.0;
  if (!game::ready())
  {
    game::log("this game build lacks functions VCLS needs: it does nothing");
    showNotification("VCLS doesn't know this game build and stays off.");
    for (;;)
      scriptWait(60000);
  }
  for (;;)
  {
    tick();
    if (soundCheck > 0 && game::now() >= soundCheck)
    {
      soundCheck = 0;
      const std::string p = audio::problem();
      if (!p.empty())
        game::log("%s", p.c_str());
    }
    scriptWait(0);
  }
}

#ifndef VCLS_PLUGIN
// ViceHook runs the scripts in the order they were registered, and loads VCLS.asi before VCPDFR.asi. So VCLS's own
// script is registered here, once every plugin is loaded: it runs after VCPDFR's and has the last word in a frame.
// This one stays first, and sees what the game itself did to the lights before VCPDFR answers it.
void watchMain()
{
  scriptRegister(g_module, scriptMain);
  for (;;)
  {
    const Unit* u = g_emergency ? unitOf(g_driven) : nullptr;
    if (u && (u->want == 0 || (u->want < 0 && u->box.lights)) && game::exists(u->v) && !game::lights(u->v))
      g_dropped = true;
    scriptWait(0);
  }
}
#endif

// Just before ViceHook reloads its plugins (or VCPDFR lets go of this one), natives still working: everything back as the game had it.
void beforeUnload()
{
  g_over = true;
  factory::release();
  lampsBack();
  audio::stop();
  config::save();
  for (Unit& u : g_units)
  {
    if (u.pattern)
      ownPattern(u);
    giveBack(u);
  }
  g_units.clear();
}
}

#ifdef VCLS_PLUGIN
// ---- A VCPDFR plugin: mods\vcpdfr\plugins\VCLS.dll ----
namespace
{
// Settings from when VCLS was an .asi of its own come along, once.
void bringSettings(const std::wstring& from, const std::wstring& to)
{
  if (GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES)
    return;
  CreateDirectoryW(to.c_str(), nullptr);
  int n = 0;
  for (const wchar_t* in : {L"", L"sirens\\"})
  {
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileW((from + in + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
      continue;
    CreateDirectoryW((to + in).c_str(), nullptr);
    do
      if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        n += CopyFileW((from + in + fd.cFileName).c_str(), (to + in + fd.cFileName).c_str(), TRUE) != FALSE;
    while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  if (n)
    game::log("%d file(s) of settings copied from mods\\vcls", n);
}
}

VC_EXPORT void VcpdfrPluginBadge(VcBadge* out)
{
  out->name = MOD_NAME;
  out->version = MOD_VERSION;
  out->author = "Im2Slothy";
  out->about = "A siren box you work by hand: tones, air horn, alley lights, takedowns, turn signals.";
}

VC_EXPORT int VcpdfrPluginStart(const VcStation* station, HMODULE self)
{
  g_module = self;
  char dir[1024] = {};
  if (station->folder(dir, sizeof(dir)) <= 0)
    return 0;
  const std::wstring plugins = wide(dir);
  g_folder = plugins + L"vcls\\";
  bringSettings(plugins + L"..\\..\\vcls\\", g_folder);
  VcRow row{};
  row.size = sizeof(row);
  row.label = "Vice City Lights & Sirens";
  row.about = "Tones, panel, sound and keys of the siren box.";
  row.press = [](void*) { g_openMenu = true; };
  station->menu->add(self, &row);
  keyboardHandlerRegister(input::onKey);
  scriptRegister(self, scriptMain);
  return 1;
}

// VCPDFR ends the script and takes the menu row away.
VC_EXPORT void VcpdfrPluginStop()
{
  beforeUnload();
  keyboardHandlerUnregister(input::onKey);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
  if (reason == DLL_PROCESS_ATTACH)
    DisableThreadLibraryCalls(module);
  else if (reason == DLL_PROCESS_DETACH)
    factory::release(); // should VCPDFR let go of it without a word: the game's code must not stay changed
  return TRUE;
}
#else
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
  if (reason == DLL_PROCESS_ATTACH)
  {
    g_module = module;
    DisableThreadLibraryCalls(module);
    scriptRegister(module, watchMain);
    keyboardHandlerRegister(input::onKey);
    unloadHandlerRegister(module, beforeUnload);
  }
  else if (reason == DLL_PROCESS_DETACH)
  {
    factory::release();
    audio::stop();
    keyboardHandlerUnregister(input::onKey);
    scriptUnregister(module);
  }
  return TRUE;
}
#endif
