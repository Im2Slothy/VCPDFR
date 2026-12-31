#include "config.h"
#include "decode.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

namespace config
{
namespace
{
const char* const kFile = "vcls.ini";

const char* const kDefault =
    R"(; VCLS settings. Most of them are in the game too: press \ in an emergency vehicle.
; Press Insert in game (ViceHook's reload key) to use what you change here.

[general]
; The siren starts on its first tone again each time. 0: on the tone you used last
standby=1
; The next tone key (R), tapped with the lights on and no siren: the siren starts and stays on. Held, it sounds while
; you hold it. 0: with no siren it only ever sounds while it's held
tap_starts=1
; A siren you switch off is silent at once. 0: it runs down first
stop_at_once=1
; The siren pauses while the air horn sounds
horn_cuts_siren=1
; The siren stops when you get out. 0: it goes on for as long as the lights are on
park_kill=0
; Turn signals and hazard lights, in any road vehicle
signals=1
; The game's own horn button sounds the air horn in an emergency vehicle
take_horn=1
; With sirens that aren't the game's own, those stay silent in the emergency vehicle you drive
mute_factory_siren=1
; Hands free (the panel's HF): a tap of the horn button is the siren's next tone, held it is the horn. After the last
; tone the game's own button switches everything off, the horn key only the siren
hands_free=0
; How bright the alley and scene lights are, 0 to 200
work_lights=100
; A trailer's emergency lights go on and off with the car's
trailers=1

[keys]
; Which default keys these are, for when VCLS moves one: leave it
layout=2
; A letter, a digit, or one of: LALT RALT LCTRL RCTRL LSHIFT RSHIFT SPACE TAB ENTER BACKSPACE UP DOWN LEFT RIGHT
; HOME END PAGEUP PAGEDOWN DELETE F1-F12 NUM0-NUM9 - = [ ] \ ; ' , . / ` or none
lights=Q
siren=LALT
cycle=R
horn=E
aux=Z
lock=P
takedown=;
menu=\
; A pointer on the panel, to press its keys with the mouse, the arrow keys or the pad
panel=U
left=-
right==
hazard=BACKSPACE
; The panel's other keys: none until you give them one
hands_free=none
radio=none
takedown_flash=none
alley_left=none
alley_right=none
scene=none
tracer_left=none
tracer_rear=none
inner_edge=none
tail_cut=none
override=none
tone1=1
tone2=2
tone3=3
tone4=4
tone5=5
tone6=6
tone7=7
tone8=8
tone9=9
tone10=0

[pad]
; Hold LB and press: d-pad left lights, down siren, right next tone or manual, up auxiliary, B menu,
; A the pointer on the panel. With LT held too, the d-pad is VCPDFR's
enabled=1

[panel]
shown=1
; luxart (the panel of Luxart Vehicle Control), full (every key), or readout (with the name and the pitch of the tone in it)
look=luxart
; The tone that sounds, written by the panel
tone_name=1
; Its bottom right corner, in fractions of the screen
x=0.985
y=0.955
scale=1.0
; auto (by the game's clock), off or on
backlight=auto
; How fast the pointer goes, 25 to 400
pointer_speed=100

[sound]
; What the sirens are. game: the game's own. custom: your own sound files (WAV, MP3, OGG, FLAC, or FiveM's .awc), all
; those in the folder "sirens" beside this file. synth: VCLS's: a real siren box recorded (wail, yelp, pierce and airhorn), and
; the others made by VCLS
source=synth
; 0 to 100. The game's own sirens go by the game's sound settings instead
sirens=60
buttons=50
reminders=35
; ssp2000, ssp3000, cencom or st300 (Luxart's), rocker, keypad or beeper
button_sound=ssp2000
horn_clicks=0
manual_clicks=0
; Muffled when the camera is inside the car
cabin=1
; Seconds with the lights on and no siren between two reminder beeps, 0 for none
remind_every=0

; The tones with source=synth, for each service. See [tone.*] below for your own. The other two sources use what they
; have. To put custom tones in an order of your own: [custom.police], with tones=file.wail,file.yelp and so on
[police]
tones=wail,yelp,pierce,warble
horn=airhorn
manual=wail
manual_with_horn=yelp
; The low rumble under the siren, as a Howler or a Rumbler makes it
aux=rumbler

[medical]
tones=wail,yelp,hilo,chirp,warble
horn=airhorn
manual=wail
manual_with_horn=yelp
aux=chirp

[fire]
tones=longwail,yelp,motor,hilo
horn=lowhorn
manual=motor
manual_with_horn=yelp
aux=motor

[emergency]
; Vehicle models the game doesn't call emergency vehicles, but you do (the menu adds the one you drive)
models=

; Your own synthesised tones. Take the ; off, change what you like, and add the tone's id (what follows "tone.") to a list above.
; A [tone.wail] section changes the built-in wail. The built-in ones: wail longwail yelp pierce warble hilo chirp
; rumbler motor airhorn lowhorn
;
;[tone.mywail]
;name=My wail
; kind: sweep, twotone, horn, airhorn or motor
;kind=sweep
; Hz, and seconds up and down
;low=700
;high=1600
;rise=2.0
;fall=2.5
; Silence after each round, pulse width (0.1 to 0.5), low-frequency layer (0 to 1), seconds to die away, loudness
;rest=0
;width=0.42
;rumble=0
;coast=0.05
;gain=1
;
; Another name or loudness for a tone of the game's (game1, game2, game3, gamemanual, gamehorn) or of yours (file. and
; its name, as [custom.police] would have it):
;[tone.game2]
;name=Yelp
;[tone.file.wail]
;gain=0.8
)";

Settings g_set;
Ini g_ini;
Read g_read;
Write g_write;
Log g_log;
List g_list;
bool g_gameTones = false;
std::vector<synth::ToneRef> g_tones;
std::set<uint64_t> g_extra;
bool g_dirty = false;

std::string hex(uint64_t v)
{
  char b[20];
  std::snprintf(b, sizeof(b), "%08x%08x", unsigned(v >> 32), unsigned(v & 0xFFFFFFFFu));
  return b;
}

std::string num(double v, int places)
{
  char b[32];
  std::snprintf(b, sizeof(b), "%.*f", places, v);
  return b;
}

const char* sectionOf(Service s)
{
  return s == Service::Fire ? "fire" : s == Service::Medical ? "medical" : "police";
}

// Synthesised tones came first and have the plain names.
std::string lead(Source from)
{
  return from == Source::Game ? "game." : from == Source::Files ? "custom." : "";
}

std::string sectionOf(Source from, Service s)
{
  return lead(from) + sectionOf(s);
}

std::string sectionOf(Source from, uint64_t model)
{
  return lead(from) + "vehicle." + hex(model);
}

bool contains(const std::string& name, const char* word)
{
  return Ini::lower(name).find(word) != std::string::npos;
}

std::map<std::string, std::shared_ptr<const std::vector<float>>> g_real; // setRecording()

synth::Tone make(const char* id, const char* name, synth::Kind kind, float lo, float hi, float rise, float fall)
{
  synth::Tone t;
  t.id = id, t.name = name, t.kind = kind, t.lo = lo, t.hi = hi, t.rise = rise, t.fall = fall;
  return t;
}

std::vector<synth::Tone> builtIn()
{
  using synth::Kind;
  std::vector<synth::Tone> v;
  // Pitched and timed like the electronic sirens Florida agencies fit (Whelen, Federal Signal): from about 725 Hz to about
  // 1600, the wail 13 times a minute and the yelp 190, inside what SAE J1849 and California's Title 13 ask of them.
  v.push_back(make("wail", "Wail", Kind::Sweep, 725, 1600, 1.9f, 2.7f));
  v.back().coast = 0.35f;
  v.push_back(make("longwail", "Long wail", Kind::Sweep, 420, 1240, 3.4f, 4.4f));
  v.back().coast = 0.6f, v.back().duty = 0.46f;
  v.push_back(make("yelp", "Yelp", Kind::Sweep, 725, 1600, 0.145f, 0.17f));
  v.push_back(make("pierce", "Pierce", Kind::Sweep, 900, 1650, 0.028f, 0.034f));
  v.back().duty = 0.36f;
  v.push_back(make("warble", "Warble", Kind::Sweep, 760, 1320, 0.07f, 0.07f));
  v.push_back(make("hilo", "Hi-lo", Kind::TwoTone, 660, 880, 0.52f, 0.52f));
  v.push_back(make("chirp", "Chirp", Kind::Sweep, 560, 1620, 0.24f, 0.012f));
  v.back().rest = 0.05f;
  v.push_back(make("rumbler", "Low rumble", Kind::Sweep, 520, 1180, 0.17f, 0.2f));
  v.back().rumble = 0.8f, v.back().gain = 0.85f;
  v.push_back(make("motor", "Motor siren", Kind::Motor, 100, 1080, 3.2f, 0.f));
  v.back().coast = 4.5f;
  v.push_back(make("airhorn", "Air horn", Kind::AirHorn, 388, 485, 0, 0));
  v.back().coast = 0.03f;
  v.push_back(make("lowhorn", "Low horn", Kind::Horn, 152, 193, 0, 0));
  v.back().coast = 0.14f, v.back().rumble = 0.25f;
  // The recordings of a real siren take the place of what they're the real thing of, unless you've shaped that one.
  for (synth::Tone& t : v)
  {
    const auto real = g_real.find(t.id);
    const std::string s = "tone." + t.id;
    if (real == g_real.end() || !g_ini.get(s, "kind").empty() || !g_ini.get(s, "low").empty() || !g_ini.get(s, "high").empty() ||
        !g_ini.get(s, "rise").empty() || !g_ini.get(s, "fall").empty() || !g_ini.get(s, "width").empty())
      continue;
    t.kind = Kind::Sample, t.sample = real->second, t.ours = true;
    t.gain = 1.5f, t.coast = 0.03f; // (as loud as the ones made here)
  }
  return v;
}

void addGameTones(std::vector<synth::Tone>* all)
{
  struct Own
  {
    const char *id, *name;
    int game;
  };
  static const Own kOwn[] = {{"game1", "Wail", 1},
                             {"game2", "Tone 2", 2},
                             {"game3", "Tone 3", 3},
                             {"gamemanual", "Manual", 4},
                             {"gamehorn", "Horn", synth::kGameHorn}};
  for (const Own& o : kOwn)
  {
    if (o.game > 1 && !g_gameTones)
      break;
    synth::Tone t = make(o.id, o.name, synth::Kind::Game, 0, 0, 0, 0);
    t.game = o.game;
    all->push_back(t);
  }
}

// Wail, yelp, priority, then the rest, when the files themselves don't say.
int rank(const std::string& name)
{
  if (contains(name, "wail"))
    return 0;
  if (contains(name, "yelp"))
    return 1;
  return contains(name, "priority") || contains(name, "pierc") || contains(name, "phaser") ? 2 : 3;
}

void addFiles(std::vector<synth::Tone>* all)
{
  constexpr size_t kMost = 40;
  struct Found
  {
    int order, rank;
    synth::Tone t;
  };
  std::vector<Found> found;
  for (const std::string& file : g_list ? g_list() : std::vector<std::string>{})
  {
    if (!decode::known(file))
      continue;
    std::string bytes, why = "it can't be opened, or is over 64 MB";
    std::vector<decode::Sound> sounds;
    if (g_read("sirens\\" + file, &bytes))
      sounds = decode::read(file, std::vector<uint8_t>(bytes.begin(), bytes.end()), &why);
    if (sounds.empty())
      g_log("sirens\\" + file + ": " + why);
    for (decode::Sound& s : sounds)
    {
      synth::Tone t = make("", s.name.c_str(), synth::Kind::Sample, 0, 0, 0, 0);
      t.id = "file.";
      for (char c : Ini::lower(s.name))
        t.id += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '_';
      t.sample = std::make_shared<const std::vector<float>>(std::move(s.samples));
      found.push_back({decode::orderOf(file), rank(s.name), t});
    }
  }
  std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
    return a.order != b.order ? a.order < b.order : a.rank != b.rank ? a.rank < b.rank : a.t.name < b.t.name;
  });
  if (found.size() > kMost)
    g_log("more than " + std::to_string(kMost) + " siren files: the rest is left out"), found.resize(kMost);
  for (Found& f : found)
  {
    // Two files of one name: wail and wail_2.
    const std::string id = f.t.id;
    for (int n = 2; std::any_of(all->begin(), all->end(), [&](const synth::Tone& t) { return t.id == f.t.id; }); ++n)
      f.t.id = id + "_" + std::to_string(n);
    if (f.t.id != id)
      f.t.name += " (" + f.t.id.substr(id.size() + 1) + ")";
    all->push_back(f.t);
  }
}

void loadTones()
{
  using synth::Kind;
  std::vector<synth::Tone> all = builtIn();
  addGameTones(&all);
  addFiles(&all);
  for (const std::string& id : g_ini.sections("tone."))
  {
    const std::string s = "tone." + id;
    auto it = std::find_if(all.begin(), all.end(), [&](const synth::Tone& t) { return t.id == id; });
    if (it == all.end())
    {
      synth::Tone t;
      t.id = t.name = id;
      it = all.insert(all.end(), t);
    }
    synth::Tone& t = *it;
    t.name = g_ini.get(s, "name", t.name);
    if (t.kind == Kind::Game || t.sample)
    {
      t.gain = float(g_ini.number(s, "gain", t.gain, 0, 2));
      continue;
    }
    const std::string kind = Ini::lower(g_ini.get(s, "kind"));
    if (kind == "sweep")
      t.kind = Kind::Sweep;
    else if (kind == "twotone")
      t.kind = Kind::TwoTone;
    else if (kind == "horn")
      t.kind = Kind::Horn;
    else if (kind == "airhorn")
      t.kind = Kind::AirHorn;
    else if (kind == "motor")
      t.kind = Kind::Motor;
    else if (kind == "wav")
      t.kind = Kind::Sample;
    else if (!kind.empty())
      g_log("tone " + id + ": kind \"" + kind + "\" isn't one VCLS knows");
    t.lo = float(g_ini.number(s, "low", t.lo, 30, 8000));
    t.hi = float(g_ini.number(s, "high", t.hi, 30, 8000));
    t.rise = float(g_ini.number(s, "rise", t.rise, 0, 30));
    t.fall = float(g_ini.number(s, "fall", t.fall, 0, 30));
    t.rest = float(g_ini.number(s, "rest", t.rest, 0, 30));
    t.duty = float(g_ini.number(s, "width", t.duty, 0.1, 0.5));
    t.rumble = float(g_ini.number(s, "rumble", t.rumble, 0, 1));
    t.coast = float(g_ini.number(s, "coast", t.coast, 0.005, 15));
    t.gain = float(g_ini.number(s, "gain", t.gain, 0, 2));
    if ((t.kind == Kind::Sweep || t.kind == Kind::TwoTone) && t.rise + t.fall < 0.01f)
      t.rise = t.fall = 0.01f;
    if (t.kind == Kind::Sample)
    {
      std::string bytes, why = "it can't be read";
      const std::string file = g_ini.get(s, "file");
      // Only files in VCLS's own folder.
      if (!file.empty() && file.find_first_of("/\\:") == std::string::npos && g_read(file, &bytes))
      {
        auto wave = synth::readWav(std::vector<uint8_t>(bytes.begin(), bytes.end()), &why);
        if (!wave.empty())
          t.sample = std::make_shared<const std::vector<float>>(std::move(wave));
      }
      if (!t.sample)
      {
        g_log("tone " + id + ": " + file + ": " + why);
        all.erase(it);
      }
    }
  }
  // (Read here, before the other settings: a tone is made once.)
  const bool atOnce = g_ini.flag("general", "stop_at_once", true);
  for (synth::Tone& t : all)
    if (atOnce && !g_ini.number("tone." + t.id, "coast", 0, 0, 15))
      t.coast = std::min(t.coast, 0.03f);
  g_tones.clear();
  for (const synth::Tone& t : all)
    g_tones.push_back(std::make_shared<const synth::Tone>(t));
}

void readSettings()
{
  Settings d;
  auto flag = [&](const char* s, const char* k, bool def) { return g_ini.flag(s, k, def); };
  d.rules.standby = flag("general", "standby", true);
  d.rules.hornCutsSiren = flag("general", "horn_cuts_siren", true);
  d.rules.tapStarts = flag("general", "tap_starts", true);
  d.stopAtOnce = flag("general", "stop_at_once", true);
  d.rules.parkKill = flag("general", "park_kill", false);
  d.rules.handsFree = flag("general", "hands_free", false);
  d.workLights = float(g_ini.number("general", "work_lights", 100, 0, 200)) / 100.f;
  d.signals = flag("general", "signals", true);
  d.takeHorn = flag("general", "take_horn", true);
  d.muteFactory = flag("general", "mute_factory_siren", true);
  d.trailers = flag("general", "trailers", true);
  d.pad = flag("pad", "enabled", true);
  d.panel.shown = flag("panel", "shown", true);
  d.panel.x = float(g_ini.number("panel", "x", d.panel.x, 0.05, 1));
  d.panel.y = float(g_ini.number("panel", "y", d.panel.y, 0.05, 1));
  // Version 1.0.0 put it here, over the lock line of VCPDFR's radar.
  if (std::fabs(d.panel.x - 0.985f) < 0.0005f && std::fabs(d.panel.y - 0.80f) < 0.0005f)
    d.panel.y = Panel{}.y;
  // 1.3 had it as "style", and wrote its default there, luxart, whether you chose it or not.
  std::string look = Ini::lower(g_ini.get("panel", "look", ""));
  if (look.empty() && Ini::lower(g_ini.get("panel", "style", "")) == "readout")
    look = "readout";
  d.panel.style = look == "readout" ? 2 : look == "full" ? 0 : 1; // (until December 2026 "head" was written by itself)
  d.panel.toneName = flag("panel", "tone_name", true);
  d.panel.pointer = float(g_ini.number("panel", "pointer_speed", 100, 25, 400)) / 100.f;
  d.panel.scale = float(g_ini.number("panel", "scale", 1, 0.5, 2.5));
  const std::string light = Ini::lower(g_ini.get("panel", "backlight", "auto"));
  d.panel.backlight = light == "off" ? 1 : light == "on" ? 2 : 0;
  d.sound.sirens = float(g_ini.number("sound", "sirens", 60, 0, 100)) / 100.f;
  d.sound.buttons = float(g_ini.number("sound", "buttons", 50, 0, 100)) / 100.f;
  d.sound.reminders = float(g_ini.number("sound", "reminders", 35, 0, 100)) / 100.f;
  const std::string from = Ini::lower(g_ini.get("sound", "source", "synth"));
  d.sound.source = from == "custom" ? Source::Files : from == "game" ? Source::Game : Source::Synth;
  const std::string style = Ini::lower(g_ini.get("sound", "button_sound", synth::clickStyleId(0)));
  for (int i = 0; i < synth::kClickStyles; ++i)
    if (style == synth::clickStyleId(i))
      d.sound.style = i;
  d.sound.cabin = flag("sound", "cabin", true);
  d.rules.clickHorn = flag("sound", "horn_clicks", false);
  d.rules.clickManual = flag("sound", "manual_clicks", false);
  d.rules.remindEvery = g_ini.number("sound", "remind_every", 0, 0, 3600);
  g_set = d;
  g_extra.clear();
  for (const std::string& m : Ini::list(g_ini.get("emergency", "models")))
    if (const uint64_t v = std::strtoull(m.c_str(), nullptr, 16))
      g_extra.insert(v);
}

void writeSettings()
{
  auto flag = [](const char* s, const char* k, bool v) { g_ini.set(s, k, v ? "1" : "0"); };
  flag("general", "standby", g_set.rules.standby);
  flag("general", "horn_cuts_siren", g_set.rules.hornCutsSiren);
  flag("general", "tap_starts", g_set.rules.tapStarts);
  flag("general", "stop_at_once", g_set.stopAtOnce);
  flag("general", "park_kill", g_set.rules.parkKill);
  flag("general", "hands_free", g_set.rules.handsFree);
  g_ini.set("general", "work_lights", num(g_set.workLights * 100, 0));
  flag("general", "signals", g_set.signals);
  flag("general", "take_horn", g_set.takeHorn);
  flag("general", "mute_factory_siren", g_set.muteFactory);
  flag("general", "trailers", g_set.trailers);
  flag("pad", "enabled", g_set.pad);
  flag("panel", "shown", g_set.panel.shown);
  g_ini.set("panel", "x", num(g_set.panel.x, 3));
  g_ini.set("panel", "y", num(g_set.panel.y, 3));
  g_ini.set("panel", "scale", num(g_set.panel.scale, 2));
  g_ini.set("panel", "look", g_set.panel.style == 2 ? "readout" : g_set.panel.style == 1 ? "luxart" : "full");
  flag("panel", "tone_name", g_set.panel.toneName);
  g_ini.set("panel", "pointer_speed", num(g_set.panel.pointer * 100, 0));
  g_ini.set("panel", "backlight", g_set.panel.backlight == 1 ? "off" : g_set.panel.backlight == 2 ? "on" : "auto");
  g_ini.set("sound", "sirens", num(g_set.sound.sirens * 100, 0));
  g_ini.set("sound", "buttons", num(g_set.sound.buttons * 100, 0));
  g_ini.set("sound", "reminders", num(g_set.sound.reminders * 100, 0));
  g_ini.set("sound", "button_sound", synth::clickStyleId(g_set.sound.style));
  g_ini.set("sound", "source", g_set.sound.source == Source::Files ? "custom" : g_set.sound.source == Source::Synth ? "synth" : "game");
  flag("sound", "cabin", g_set.sound.cabin);
  flag("sound", "horn_clicks", g_set.rules.clickHorn);
  flag("sound", "manual_clicks", g_set.rules.clickManual);
  g_ini.set("sound", "remind_every", num(g_set.rules.remindEvery, 0));
  std::string extra;
  for (uint64_t m : g_extra)
    extra += (extra.empty() ? "" : ",") + hex(m);
  g_ini.set("emergency", "models", extra);
}

const char* useWord(control::Use u)
{
  switch (u)
  {
  case control::Use::CycleOnly: return "cycle";
  case control::Use::KeyOnly: return "key";
  case control::Use::Off: return "off";
  default: return "both";
  }
}

std::string idOf(int tone)
{
  return tone >= 0 && size_t(tone) < g_tones.size() ? g_tones[size_t(tone)]->id : "none";
}

bool fits(Role r, int i, const control::Loadout& l)
{
  const synth::ToneRef t = tone(i);
  if (!t)
    return r != Role::Main;
  if (t->kind == synth::Kind::Sample && !t->ours)
    return true;
  // A horn of VCLS's goes with any siren: the game has the car's own, no police air horn.
  if (r == Role::Horn && (t->kind == synth::Kind::AirHorn || t->kind == synth::Kind::Horn || t->id == "airhorn"))
    return true;
  if (t->kind != synth::Kind::Game)
    return Source(l.source) == Source::Synth || !l.gameSiren;
  if (Source(l.source) == Source::Synth || !l.gameSiren)
    return false;
  switch (r)
  {
  case Role::Main: return t->game <= 3;
  case Role::Horn: return t->game == synth::kGameHorn;
  case Role::Manual: return t->game == 4;
  case Role::ManualHorn: return t->game >= 3;
  default: return false; // the game sounds one siren at a time
  }
}

// Lays what section S says over L.
void layOver(const std::string& s, control::Loadout& l)
{
  if (g_ini.has(s, "tones"))
  {
    std::vector<int> t;
    for (const std::string& id : Ini::list(g_ini.get(s, "tones")))
    {
      const int i = toneIndex(id);
      if (i < 0)
        g_log("[" + s + "]: there is no tone \"" + id + "\"");
      else if (fits(Role::Main, i, l) && std::find(t.begin(), t.end(), i) == t.end())
        t.push_back(i);
    }
    if (!t.empty())
      l.tones = t;
    l.use.assign(l.tones.size(), control::Use::CycleAndKey);
  }
  for (size_t i = 0; i < l.tones.size(); ++i)
  {
    const std::string u = Ini::lower(g_ini.get(s, "use." + idOf(l.tones[i])));
    for (int k = 0; k < int(control::Use::Count); ++k)
      if (u == useWord(control::Use(k)))
        l.setUse(i, control::Use(k));
  }
  // One tone at least stays on the cycle button.
  if (l.next(-1) < 0)
    l.use.assign(l.tones.size(), control::Use::CycleAndKey);
  auto one = [&](Role r, const char* key, int& to) {
    if (!g_ini.has(s, key))
      return;
    const std::string id = Ini::lower(g_ini.get(s, key));
    const int i = toneIndex(id);
    if ((i >= 0 || id == "none") && fits(r, i, l))
      to = i;
  };
  one(Role::Horn, "horn", l.horn);
  one(Role::Manual, "manual", l.manual);
  one(Role::ManualHorn, "manual_with_horn", l.manualHorn);
  one(Role::Aux, "aux", l.aux);
}

void write(const std::string& s, const control::Loadout& l)
{
  std::string list;
  for (size_t i = 0; i < l.tones.size(); ++i)
  {
    list += (i ? "," : "") + idOf(l.tones[i]);
    g_ini.set(s, "use." + idOf(l.tones[i]), useWord(l.use[i]));
  }
  // The other sources go on using all they have: a file added later is there by itself.
  if (Source(l.source) == Source::Synth)
    g_ini.set(s, "tones", list);
  g_ini.set(s, "horn", idOf(l.horn));
  g_ini.set(s, "manual", idOf(l.manual));
  g_ini.set(s, "manual_with_horn", idOf(l.manualHorn));
  g_ini.set(s, "aux", idOf(l.aux));
  g_dirty = true;
}
}

void load(const Read& read, const Write& write, const Log& log, const List& list, bool gameTones)
{
  g_read = read, g_write = write, g_log = log, g_list = list, g_gameTones = gameTones;
  std::string text;
  if (!read(kFile, &text))
  {
    text = kDefault;
    if (!write(kFile, text))
      log("the settings file can't be written: what you change is lost when the game closes");
  }
  g_ini.parse(text);
  g_dirty = false;
  loadTones();
  readSettings();
}

void setRecording(const std::string& id, std::vector<float> samples)
{
  g_real[id] = std::make_shared<const std::vector<float>>(std::move(samples));
}

void findTones()
{
  loadTones();
}

int recordings()
{
  return int(std::count_if(g_tones.begin(), g_tones.end(),
                           [](const synth::ToneRef& t) { return t->kind == synth::Kind::Sample && !t->ours; }));
}

void touch()
{
  g_dirty = true;
}

void save()
{
  if (!g_dirty)
    return;
  g_dirty = false;
  writeSettings();
  if (!g_write(kFile, g_ini.text()))
    g_log("the settings can't be saved");
}

Settings& settings()
{
  return g_set;
}

Ini& ini()
{
  return g_ini;
}

const std::vector<synth::ToneRef>& tones()
{
  return g_tones;
}

int toneIndex(const std::string& id)
{
  for (size_t i = 0; i < g_tones.size(); ++i)
    if (g_tones[i]->id == id)
      return int(i);
  return -1;
}

synth::ToneRef tone(int i)
{
  return i >= 0 && size_t(i) < g_tones.size() ? g_tones[size_t(i)] : nullptr;
}

std::string toneName(int i)
{
  const synth::ToneRef t = tone(i);
  return t ? t->name : "None";
}

Source sourceFor(bool gameSiren)
{
  Source from = g_set.sound.source;
  if (from == Source::Files && !recordings())
    from = Source::Game;
  return from == Source::Game && !gameSiren ? Source::Synth : from;
}

namespace
{
void ownTones(control::Loadout& l)
{
  l.tones = {toneIndex("wail"), toneIndex("yelp"), toneIndex("pierce")};
  l.use.assign(l.tones.size(), control::Use::CycleAndKey);
  l.horn = toneIndex("airhorn"), l.manual = l.tones[0], l.manualHorn = l.aux = l.tones[1];
}

// A police car has a police siren's air horn. The others have the horn the game gave them.
int hornOf(Service s, bool game)
{
  return toneIndex(game && s != Service::Police ? "gamehorn" : "airhorn");
}

void gameTones(control::Loadout& l, Service s)
{
  for (const char* id : {"game1", "game2", "game3"})
    if (toneIndex(id) >= 0)
      l.tones.push_back(toneIndex(id));
  l.use.assign(l.tones.size(), control::Use::CycleAndKey);
  l.horn = hornOf(s, g_gameTones), l.manual = toneIndex("gamemanual");
  l.manualHorn = toneIndex("game3"); // the manual siren and the horn button held together: that is what this tone is
}

// Every file, by what its name says it is: a horn, a manual tone, an auxiliary siren, else one to cycle through.
void fileTones(control::Loadout& l, Service s)
{
  std::vector<int> horns;
  int powercall = -1;
  for (int i = 0; i < int(g_tones.size()); ++i)
  {
    const synth::Tone& t = *g_tones[size_t(i)];
    if (t.kind != synth::Kind::Sample || t.ours)
      continue;
    if (contains(t.name, "horn"))
      horns.push_back(i);
    else if (contains(t.name, "manual") && l.manual < 0)
      l.manual = i;
    else if (contains(t.name, "aux") && l.aux < 0)
      l.aux = i;
    else
    {
      if (contains(t.name, "powercall") && powercall < 0)
        powercall = i;
      l.tones.push_back(i);
    }
  }
  l.use.assign(l.tones.size(), control::Use::CycleAndKey);
  if (!horns.empty())
    l.horn = horns[0];
  // Nothing but horns and the like: then those are what there is to cycle. More horns than one: there, but off.
  const bool only = l.tones.empty();
  if (only && l.manual >= 0)
    l.tones.push_back(l.manual), l.use.push_back(control::Use::CycleAndKey);
  if (only && l.aux >= 0)
    l.tones.push_back(l.aux), l.use.push_back(control::Use::CycleAndKey);
  for (size_t i = only ? 0 : 1; i < horns.size(); ++i)
    l.tones.push_back(horns[i]), l.use.push_back(only ? control::Use::CycleAndKey : control::Use::Off);
  // What the files don't have comes from the game, or from VCLS in a vehicle the game has no siren for.
  const bool game = l.gameSiren && g_gameTones;
  if (l.horn < 0)
    l.horn = hornOf(s, game);
  if (l.manual < 0)
    l.manual = game ? toneIndex("gamemanual") : l.tones[0];
  l.manualHorn = game && l.manual == toneIndex("gamemanual") ? toneIndex("game3") : l.tones[l.tones.size() > 1];
  if (l.aux < 0)
    l.aux = powercall >= 0 ? powercall : l.tones.size() > 1 && l.use[1] != control::Use::Off ? l.tones[1] : -1;
}
}

control::Loadout loadout(uint64_t model, Service s, bool gameSiren)
{
  const Source from = sourceFor(gameSiren);
  control::Loadout l;
  l.source = int(from), l.gameSiren = gameSiren;
  if (from == Source::Synth)
    ownTones(l);
  else if (from == Source::Files)
    fileTones(l, s);
  else
    gameTones(l, s);
  layOver(sectionOf(from, s), l);
  layOver(sectionOf(from, model), l);
  return l;
}

std::vector<int> choices(Role r, const control::Loadout& l)
{
  std::vector<int> out;
  for (int i = r == Role::Main ? 0 : -1; i < int(g_tones.size()); ++i)
    if (fits(r, i, l))
      out.push_back(i);
  return out;
}

void saveLoadout(uint64_t model, Service s, const control::Loadout& l)
{
  const std::string section = sectionOf(Source(l.source), model);
  write(section, l);
  g_ini.set(section, "service", sectionOf(s));
}

void resetLoadout(uint64_t model, const control::Loadout& l)
{
  g_ini.removeSection(sectionOf(Source(l.source), model));
  g_dirty = true;
}

void saveForService(Service s, const control::Loadout& l)
{
  const Source from = Source(l.source);
  write(sectionOf(from, s), l);
  // Settings a vehicle of this service has of its own would hide these.
  const std::string vehicles = lead(from) + "vehicle.";
  for (const std::string& m : g_ini.sections(vehicles))
    if (g_ini.get(vehicles + m, "service") == sectionOf(s))
      g_ini.removeSection(vehicles + m);
}

void resetAll()
{
  // Your own tones and keys stay.
  Ini fresh;
  fresh.parse(kDefault);
  for (const char* of : {"vehicle.", "game.", "custom."})
    for (const std::string& m : g_ini.sections(of))
      g_ini.removeSection(of + m);
  for (const char* s : {"police", "medical", "fire"})
  {
    g_ini.removeSection(s);
    for (const char* k : {"tones", "horn", "manual", "manual_with_horn", "aux"})
      g_ini.set(s, k, fresh.get(s, k));
  }
  const std::set<uint64_t> extra = g_extra;
  Ini mine = g_ini;
  g_ini = fresh;
  readSettings();
  g_ini = mine;
  g_extra = extra;
  g_dirty = true;
}

bool extraModel(uint64_t m)
{
  return g_extra.count(m) != 0;
}

void setExtraModel(uint64_t m, bool on)
{
  if (on)
    g_extra.insert(m);
  else
    g_extra.erase(m);
  g_dirty = true;
}

const char* useName(control::Use u)
{
  switch (u)
  {
  case control::Use::CycleOnly: return "Cycle only";
  case control::Use::KeyOnly: return "Number key only";
  case control::Use::Off: return "Off";
  default: return "Cycle and number key";
  }
}
}
