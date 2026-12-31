#pragma once

// Settings (vcls.ini): the tones there are, which vehicle has which, the rules, the panel and the sound.
// No game code; reading and writing the file is done through two functions the caller gives, so the tests need no disk.

#include "control.h"
#include "ini.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace config
{
enum class Service
{
  Police,
  Medical,
  Fire
};

// What the sirens are.
enum class Source
{
  Game,  // the game's own
  Files, // recordings of yours, from the sirens folder
  Synth, // made by VCLS
  Count
};

struct Panel
{
  bool shown = true;
  int style = 1;        // 0 the control head, 1 Luxart's panel, 2 the one with a readout
  bool toneName = true; // what sounds, written by the panel (the readout has it in it)
  float x = 0.985f, y = 0.955f; // its bottom right corner, in fractions of the window
  float scale = 1.f;
  int backlight = 0; // 0 by the clock, 1 off, 2 on
  float pointer = 1.f; // how fast the pointer goes
};

struct Sound
{
  Source source = Source::Synth;
  float sirens = 0.6f, buttons = 0.5f, reminders = 0.35f;
  int style = 0;      // button clicks
  bool cabin = true;  // muffled when the camera is inside the car
};

struct Settings
{
  control::Rules rules;
  Panel panel;
  Sound sound;
  bool stopAtOnce = true;    // a siren switched off is silent at once, with no running down
  bool signals = true;       // turn signals and hazards, in any road vehicle
  bool takeHorn = true;      // the game's own horn button sounds the air horn
  bool muteFactory = true;   // the game's own siren stays silent in the car you drive
  bool trailers = true;      // a trailer's lights go with the car's
  bool pad = true;
  float workLights = 1.f; // the brightness of the alley and scene lights
};

using Read = std::function<bool(const std::string& name, std::string* out)>;
using Write = std::function<bool(const std::string& name, const std::string& text)>;
using Log = std::function<void(const std::string&)>;
// The names of the files in the sirens folder; READ gets them as "sirens\name".
using List = std::function<std::vector<std::string>()>;

// Reads everything; writes the default file when there is none. GAMETONES: more of the game's own siren can be had than
// its first tone.
void load(const Read& read, const Write& write, const Log& log, const List& list = nullptr, bool gameTones = false);
// A recording of a real siren for the built-in tone ID, at synth::kRate. Before load().
void setRecording(const std::string& id, std::vector<float> samples);
// Reads the tones again, with what the sirens folder has now. The numbers of all tones may change.
void findTones();
int recordings(); // how many there are
// Writes the settings back if any changed since the last save.
void save();
void touch(); // a setting was changed

Settings& settings();
Ini& ini();

const std::vector<synth::ToneRef>& tones();
int toneIndex(const std::string& id); // -1: no such tone
synth::ToneRef tone(int index);       // null for -1
std::string toneName(int index);      // "None" for -1

// Where the tones come from for a vehicle with or without a siren of the game's. With no recordings it is the game's
// siren, and without one of those VCLS's own.
Source sourceFor(bool gameSiren);
// The tones of a vehicle model: what you set for it, else its service's. Each source keeps its own.
control::Loadout loadout(uint64_t model, Service s, bool gameSiren = true);
enum class Role
{
  Main,
  Horn,
  Manual,
  ManualHorn,
  Aux
};
// The tones that can be put there, -1 (none) first.
std::vector<int> choices(Role r, const control::Loadout& l);
void saveLoadout(uint64_t model, Service s, const control::Loadout& l);
void resetLoadout(uint64_t model, const control::Loadout& l); // of this source
// The settings of this loadout for every vehicle of its service (their own settings go).
void saveForService(Service s, const control::Loadout& l);
void resetAll();

// Models you told VCLS to treat as emergency vehicles.
bool extraModel(uint64_t model);
void setExtraModel(uint64_t model, bool on);

const char* useName(control::Use u);
}
