// Tests of everything that needs no game: the siren box's rules, the settings file, the tones and the mixer.
//   tests.exe            runs them
//   tests.exe --wav DIR  also writes every tone and click as a WAV, to listen to
#include "../src/config.h"
#include "../src/decode.h"
#include "../src/mixer.h"
#include "../src/extras.h"

#include <algorithm>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

namespace
{
int g_failed = 0, g_checks = 0;
#define CHECK(x) check((x), #x, __LINE__)
void check(bool ok, const char* what, int line)
{
  ++g_checks;
  if (!ok)
    ++g_failed, std::printf("  FAILED line %d: %s\n", line, what);
}

using control::Box;
using control::Buttons;
using control::Outcome;
using synth::Click;

std::map<std::string, std::string> g_files;
std::vector<std::string> g_logged;

void loadConfig(bool gameTones = false)
{
  g_logged.clear();
  config::load(
      [](const std::string& n, std::string* out) {
        const auto it = g_files.find(n);
        if (it == g_files.end())
          return false;
        *out = it->second;
        return true;
      },
      [](const std::string& n, const std::string& t) { return g_files[n] = t, true; },
      [](const std::string& s) { g_logged.push_back(s); },
      [] {
        std::vector<std::string> names;
        for (const auto& f : g_files)
          if (f.first.compare(0, 7, "sirens\\") == 0)
            names.push_back(f.first.substr(7));
        return names;
      },
      gameTones);
}

// A car with a driver: presses buttons and keeps the lights as the game would.
struct Rig
{
  control::Panel panel;
  control::Rules rules;
  control::Loadout l;
  Box b;
  bool lights = false;
  double t = 0;
  Outcome last;
  Rig()
  {
    l.tones = {0, 1, 2};
    l.use.assign(3, control::Use::CycleAndKey);
    l.horn = 9, l.manual = 0, l.manualHorn = 1, l.aux = 1;
  }
  Outcome frame(Buttons k = {}, double dt = 0.02)
  {
    t += dt;
    last = panel.step(b, l, rules, k, lights, t);
    if (last.lights >= 0)
      lights = last.lights == 1;
    return last;
  }
  Outcome lightsKey() { Buttons k; k.lights = true; return frame(k); }
  Outcome siren() { Buttons k; k.siren = true; return frame(k); }
  Outcome aux() { Buttons k; k.aux = true; return frame(k); }
  Outcome lock() { Buttons k; k.lock = true; return frame(k); }
  Outcome tone(int i) { Buttons k; k.tone = i; return frame(k); }
  Outcome hold(bool cycle, bool horn) { Buttons k; k.cycle = cycle, k.horn = horn; return frame(k); }
};

bool clicked(const Outcome& o, Click c)
{
  for (Click x : o.clicks)
    if (x == c)
      return true;
  return false;
}

void testBox()
{
  std::printf("siren box\n");
  Rig r;
  r.siren();
  CHECK(r.b.main == -1); // no siren without lights
  r.aux();
  CHECK(r.b.aux == -1);
  CHECK(r.lightsKey().lights == 1 && clicked(r.last, Click::LightsOn));
  r.siren();
  CHECK(r.b.main == 0 && clicked(r.last, Click::Up));
  // The cycle button: next tone when it's let go, round and round.
  r.hold(true, false);
  CHECK(r.b.main == 0 && r.b.air == -1);
  r.hold(false, false);
  CHECK(r.b.main == 1);
  r.hold(true, false), r.hold(false, false);
  r.hold(true, false), r.hold(false, false);
  CHECK(r.b.main == 0);
  // Auxiliary over it.
  r.aux();
  CHECK(r.b.aux == 1 && r.b.main == 0);
  // The air horn pauses the siren, not the auxiliary, and the siren comes back.
  r.hold(false, true);
  CHECK(r.b.air == 9 && r.b.sounding() == -1 && r.b.main == 0 && r.b.aux == 1);
  r.frame();
  CHECK(r.b.air == -1 && r.b.sounding() == 0);
  r.rules.hornCutsSiren = false;
  r.hold(false, true);
  CHECK(r.b.air == 9 && r.b.sounding() == 0);
  r.rules.hornCutsSiren = true;
  // Lights off while the horn is held: the siren doesn't come back when it's let go.
  r.hold(false, true);
  { Buttons k; k.horn = true, k.lights = true; r.frame(k); }
  r.frame();
  CHECK(!r.lights && r.b.main == -1 && r.b.sounding() == -1 && r.b.aux == -1);
}

void testManual()
{
  std::printf("manual tones\n");
  Rig r;
  r.hold(true, false);
  CHECK(r.b.air == 0); // without lights too
  r.hold(true, true);
  CHECK(r.b.air == 1);
  r.hold(false, true);
  CHECK(r.b.air == 9);
  r.frame();
  CHECK(r.b.air == -1);
  // A siren started while the manual button is held: letting go doesn't change its tone.
  r.lightsKey();
  r.hold(true, false);
  { Buttons k; k.cycle = true, k.siren = true; r.frame(k); }
  CHECK(r.b.main == 0 && r.b.air == -1);
  r.frame();
  CHECK(r.b.main == 0);
  r.rules.clickManual = r.rules.clickHorn = true;
  r.siren();
  CHECK(clicked(r.hold(true, false), Click::Press));
  CHECK(clicked(r.frame(), Click::Release));
}

// Our own: the cycle button tapped starts the siren for good, held it sounds for as long as that.
void testTapStarts()
{
  std::printf("tap to start\n");
  Rig r;
  r.rules.tapStarts = true;
  r.hold(true, false);
  CHECK(r.b.main == -1 && r.b.air == 0); // with no lights it is the manual siren, as ever
  r.frame();
  r.lightsKey();
  r.hold(true, false);
  CHECK(r.b.main == 0 && r.b.air == -1); // at once
  r.hold(false, false);
  CHECK(r.b.main == 0);
  for (int i = 0; i < 300; ++i)
    r.frame();
  CHECK(r.b.main == 0); // and it stays
  r.hold(true, false), r.hold(false, false);
  CHECK(r.b.main == 1); // the next tap: the next tone
  r.hold(true, false);
  for (int i = 0; i < 50; ++i)
    r.hold(true, false);
  r.hold(false, false);
  CHECK(r.b.main == 2); // however long, with a siren on
  r.siren();
  CHECK(r.b.main == -1);
  for (int i = 0; i < 30; ++i)
    r.hold(true, false);
  CHECK(r.b.main == 0);
  r.frame();
  CHECK(r.b.main == -1); // held: over as it's let go
  // Lights off with the button down: silent, and letting go starts nothing.
  r.hold(true, false);
  { Buttons k; k.cycle = true, k.lights = true; r.frame(k); }
  r.frame();
  CHECK(!r.lights && r.b.main == -1 && r.b.air == -1);
}

void testKeysAndUses()
{
  std::printf("number keys and uses\n");
  Rig r;
  r.tone(1);
  CHECK(r.b.main == -1);
  r.lightsKey();
  r.tone(1);
  CHECK(r.b.main == 1);
  r.tone(2);
  CHECK(r.b.main == 2);
  r.tone(2);
  CHECK(r.b.main == -1);
  r.tone(7);
  CHECK(r.b.main == -1);
  CHECK(r.l.setUse(0, control::Use::Off));
  CHECK(r.l.setUse(1, control::Use::KeyOnly));
  CHECK(!r.l.setUse(2, control::Use::KeyOnly)); // the last one to cycle stays
  CHECK(r.l.use[2] == control::Use::CycleAndKey);
  r.siren();
  CHECK(r.b.main == 2);
  r.hold(true, false), r.frame();
  CHECK(r.b.main == 2);
  r.tone(0);
  CHECK(r.b.main == 2);
  r.tone(1);
  CHECK(r.b.main == 1);
  CHECK(r.l.setUse(2, control::Use::CycleOnly));
  r.tone(2);
  CHECK(r.b.main == 1);
}

void testMemoryParkLock()
{
  std::printf("standby, park kill, lock, reminder\n");
  Rig r;
  r.lightsKey();
  r.tone(2);
  r.siren(), r.siren();
  CHECK(r.b.main == 0); // standby: the first again
  r.rules.standby = false;
  r.tone(2);
  r.siren(), r.siren();
  CHECK(r.b.main == 2);
  r.lightsKey(), r.lightsKey(), r.siren();
  CHECK(r.b.main == 2);
  // The game switched the lights off by itself.
  r.lights = false;
  r.frame();
  CHECK(r.b.main == -1 && r.b.last == 2);
  r.lights = true;
  r.siren();
  r.hold(false, true);
  control::Panel::leave(r.b, r.rules);
  CHECK(r.b.main == 2 && r.b.air == -1 && r.b.sounding() == 2);
  r.rules.parkKill = true;
  control::Panel::leave(r.b, r.rules);
  CHECK(r.b.main == -1);

  r.siren();
  CHECK(r.lock().lockToggled && r.panel.locked);
  int reminders = 0;
  for (int i = 1; i <= 25; ++i)
  {
    const bool said = r.siren().lockedReminder;
    reminders += said;
    CHECK(said == (i == 5 || i == 15 || i == 25));
  }
  CHECK(reminders == 3 && r.b.main == 2);
  r.hold(true, true);
  CHECK(r.b.air == -1);
  r.lock();
  CHECK(!r.panel.locked);

  Rig q;
  q.rules.remindEvery = 30;
  q.lightsKey();
  int beeps = 0;
  for (int i = 0; i < 95 * 10; ++i)
    beeps += clicked(q.frame({}, 0.1), Click::Reminder);
  CHECK(beeps == 3);
  q.siren();
  for (int i = 0; i < 600; ++i)
    CHECK(!clicked(q.frame({}, 0.1), Click::Reminder));
}

void testSignals()
{
  std::printf("turn signals\n");
  control::Signals s;
  std::vector<Click> c;
  double t = 0;
  CHECK(s.step(true, false, false, 0, t, &c) && s.state == control::Signals::Left);
  CHECK(s.step(false, true, false, 0, t, &c) && s.state == control::Signals::Right);
  for (int i = 0; i < 1000; ++i)
    s.step(false, false, false, 2.f, t += 0.02, &c);
  CHECK(s.state == control::Signals::Right); // waiting to turn
  for (int i = 0; i < 145; ++i)
    s.step(false, false, false, 12.f, t += 0.02, &c);
  CHECK(s.state == control::Signals::Right);
  for (int i = 0; i < 10; ++i)
    s.step(false, false, false, 12.f, t += 0.02, &c);
  CHECK(s.state == control::Signals::None);
  // Hazards: held, once each time, and they stay on at speed.
  for (int i = 0; i < 30; ++i)
    s.step(false, false, true, 12.f, t += 0.02, &c);
  CHECK(s.state == control::Signals::None);
  for (int i = 0; i < 200; ++i)
    s.step(false, false, true, 12.f, t += 0.02, &c);
  CHECK(s.state == control::Signals::Hazard && c.size() == 1);
  s.step(false, false, false, 12.f, t += 0.02, &c);
  for (int i = 0; i < 50; ++i)
    s.step(false, false, true, 12.f, t += 0.02, &c);
  CHECK(s.state == control::Signals::None && c.size() == 2 && c[1] == Click::HazardOff);
}

void testConfig()
{
  std::printf("settings\n");
  g_files.clear();
  loadConfig();
  CHECK(g_files.count("vcls.ini") == 1 && g_logged.empty());
  CHECK(config::tones().size() == 12 && config::settings().sound.source == config::Source::Synth);
  control::Loadout p = config::loadout(0x1122334455667788ull, config::Service::Police);
  CHECK(p.tones.size() == 4 && p.tones[0] == config::toneIndex("wail") && p.horn == config::toneIndex("airhorn"));
  control::Loadout f = config::loadout(1, config::Service::Fire);
  CHECK(f.horn == config::toneIndex("lowhorn") && f.manual == config::toneIndex("motor"));

  // One vehicle's own settings, saved and read back; another one's untouched.
  CHECK(p.setUse(1, control::Use::KeyOnly));
  p.aux = config::toneIndex("hilo"), p.horn = -1;
  config::saveLoadout(0x1122334455667788ull, config::Service::Police, p);
  config::saveLoadout(77, config::Service::Fire, p);
  config::settings().sound.sirens = 0.35f;
  config::settings().panel.backlight = 2;
  config::settings().rules.parkKill = true;
  config::setExtraModel(0xABCDEF0123456789ull, true);
  config::save();
  const std::string saved = g_files["vcls.ini"];
  CHECK(saved.find("; VCLS settings.") == 0 && saved.find("menu=\\") != std::string::npos);
  loadConfig();
  p = config::loadout(0x1122334455667788ull, config::Service::Police);
  CHECK(p.use[1] == control::Use::KeyOnly && p.aux == config::toneIndex("hilo") && p.horn == -1);
  CHECK(config::loadout(5, config::Service::Police).use[1] == control::Use::CycleAndKey);
  CHECK(std::fabs(config::settings().sound.sirens - 0.35f) < 0.001f && config::settings().panel.backlight == 2);
  CHECK(config::settings().rules.parkKill && config::extraModel(0xABCDEF0123456789ull) && !config::extraModel(3));
  config::touch(), config::save();
  CHECK(g_files["vcls.ini"] == saved); // nothing piles up

  config::saveForService(config::Service::Police, p);
  CHECK(config::loadout(5, config::Service::Police).use[1] == control::Use::KeyOnly);
  CHECK(config::loadout(77, config::Service::Fire).horn == -1); // another service's vehicle keeps its own
  config::resetAll(), config::save();
  loadConfig();
  config::settings().sound.source = config::Source::Synth;
  p = config::loadout(0x1122334455667788ull, config::Service::Police);
  CHECK(p.use[1] == control::Use::CycleAndKey && p.horn == config::toneIndex("airhorn"));
  CHECK(!config::settings().rules.parkKill && config::extraModel(0xABCDEF0123456789ull));
  CHECK(config::ini().get("keys", "right") == "=" && config::ini().get("keys", "left") == "-");

  // Tones of your own, and mistakes in the file.
  std::string wav = "RIFF....WAVEfmt ";
  auto put = [&](uint32_t v, int n) { for (int i = 0; i < n; ++i) wav += char(v >> (8 * i)); };
  put(16, 4), put(1, 2), put(1, 2), put(24000, 4), put(48000, 4), put(2, 2), put(16, 2);
  wav += "data", put(4800, 4);
  for (int i = 0; i < 2400; ++i)
    put(uint32_t(int(12000 * std::sin(i * 0.2))), 2);
  g_files["mine.wav"] = wav;
  g_files["bad.wav"] = "hello";
  g_files["vcls.ini"] = "[police]\ntones=mine, mywail ,nosuch,mine\naux=mywail\n[tone.mywail]\nname=My wail\nkind=sweep\n"
                       "low=700\nhigh=99999\nrise=abc\n[tone.mine]\nkind=wav\nfile=mine.wav\n[tone.bad]\nkind=wav\n"
                       "file=bad.wav\n[tone.out]\nkind=wav\nfile=..\\mine.wav\n[tone.yelp]\nname=Fast one\n[sound]\n"
                       "sirens=9000\nsource=synth\n";
  loadConfig();
  CHECK(config::toneIndex("bad") == -1 && config::toneIndex("out") == -1);
  p = config::loadout(9, config::Service::Police);
  CHECK(p.tones.size() == 2 && config::toneName(p.tones[1]) == "My wail" && p.aux == p.tones[1]);
  CHECK(config::tone(p.tones[1])->hi == 8000.f && config::tone(p.tones[1])->rise == 1.f);
  CHECK(config::toneName(config::toneIndex("yelp")) == "Fast one");
  const auto mine = config::tone(config::toneIndex("mine"));
  CHECK(mine && mine->sample && mine->sample->size() == 4800);
  CHECK(config::settings().sound.sirens == 1.f);
  g_files.clear();
  loadConfig();
}

std::vector<uint8_t> dataFile(const std::string& name)
{
  std::ifstream f("tests/data/" + name, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

struct Bytes
{
  std::vector<uint8_t> b;
  Bytes& u(uint64_t v, int n)
  {
    for (int i = 0; i < n; ++i)
      b.push_back(uint8_t(v >> (8 * i)));
    return *this;
  }
  Bytes& s(const char* t) { return b.insert(b.end(), t, t + std::strlen(t)), *this; }
};

int16_t sine(int i, double hz, double rate)
{
  return int16_t(20000 * std::sin(6.283185307 * hz * i / rate));
}

std::vector<uint8_t> wav(double hz, int frames, uint32_t rate = 48000)
{
  Bytes o;
  o.s("RIFF").u(36 + frames * 2, 4).s("WAVEfmt ").u(16, 4).u(1, 2).u(1, 2).u(rate, 4).u(rate * 2, 4).u(2, 2).u(16, 2);
  o.s("data").u(uint32_t(frames) * 2, 4);
  for (int i = 0; i < frames; ++i)
    o.u(uint16_t(sine(i, hz, rate)), 2);
  return o.b;
}

uint32_t joaat(const std::string& s)
{
  uint32_t h = 0;
  for (char c : s)
    h += uint8_t(c >= 'A' && c <= 'Z' ? c + 32 : c), h += h << 10, h ^= h >> 6;
  h += h << 3, h ^= h >> 11;
  return h + (h << 15);
}

// An .awc as GTA V has them: one stream a name, PCM or IMA ADPCM.
std::vector<uint8_t> awc(const std::vector<std::string>& names, bool packed, uint32_t flags = 0xFF01)
{
  constexpr int kSamples = 22050;
  constexpr uint32_t kRate = 44100;
  std::vector<std::vector<uint8_t>> data;
  for (size_t n = 0; n < names.size(); ++n)
  {
    Bytes d;
    int value = 0, index = 0;
    static const int kIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    static std::vector<int> table;
    if (table.empty())
      for (int s : {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
                    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
                    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
                    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
                    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
                    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767})
        table.push_back(s);
    auto encode = [&](int want) {
      const int st = table[size_t(index)];
      int diff = want - value, code = 0;
      if (diff < 0)
        code = 8, diff = -diff;
      int got = st >> 3;
      if (diff >= st)
        code |= 4, diff -= st, got += st;
      if (diff >= st >> 1)
        code |= 2, diff -= st >> 1, got += st >> 1;
      if (diff >= st >> 2)
        code |= 1, got += st >> 2;
      value = std::max(-32768, std::min(32767, code & 8 ? value - got : value + got));
      index = std::max(0, std::min(88, index + kIndex[code & 7]));
      return code;
    };
    const double hz = 500 + 200 * double(n);
    for (int i = 0; i < kSamples;)
    {
      if (!packed)
      {
        d.u(uint16_t(sine(i++, hz, kRate)), 2);
        continue;
      }
      if (d.b.size() % 2048 == 0)
        d.u(uint32_t(index), 2).u(uint16_t(value), 2);
      const int a = encode(sine(i, hz, kRate)), b = encode(sine(i + 1, hz, kRate));
      d.u(uint32_t(a | b << 4), 1), i += 2;
    }
    data.push_back(d.b);
  }
  const size_t n = names.size();
  size_t format = 16 + n * 2 + n * 4 + n * 16, at = format + n * 24;
  Bytes o;
  o.s("ADAT").u(1 | flags << 16, 4).u(n, 4).u(at, 4);
  for (size_t i = 0; i < n; ++i)
    o.u(i * 2, 2);
  for (const std::string& s : names)
    o.u((joaat(s) & 0x1FFFFFFF) | 2u << 29, 4);
  for (size_t i = 0; i < n; ++i)
  {
    o.u(uint64_t(0x55) << 56 | uint64_t(data[i].size()) << 28 | at, 8), at += data[i].size();
    o.u(uint64_t(0xFA) << 56 | uint64_t(24) << 28 | (format + i * 24), 8);
  }
  for (size_t i = 0; i < n; ++i)
    o.u(kSamples, 4).u(0, 4).u(kRate, 2).u(0, 2).u(0, 6).u(0, 1).u(packed ? 4 : 0, 1).u(0, 4);
  for (const auto& d : data)
    o.b.insert(o.b.end(), d.begin(), d.end());
  return o.b;
}

// How often it swings up through zero in a second.
double pitch(const std::vector<float>& s)
{
  int n = 0;
  for (size_t i = 1; i < s.size(); ++i)
    n += s[i - 1] < 0 && s[i] >= 0;
  return n / (double(s.size()) / synth::kRate);
}

void testFiles()
{
  std::printf("sound files\n");
  std::string why;
  // The same 700 Hz for 0.6 s, stereo at 44.1 kHz.
  for (const char* f : {"tone.mp3", "tone.ogg", "tone.flac"})
  {
    const auto got = decode::read(f, dataFile(f), &why);
    CHECK(got.size() == 1 && got[0].name == "Tone");
    if (got.size() != 1)
      continue;
    const double seconds = double(got[0].samples.size()) / synth::kRate, hz = pitch(got[0].samples);
    std::printf("  %-9s %.3f s, %.0f Hz\n", f, seconds, hz);
    CHECK(std::fabs(seconds - 0.6) < 0.06 && std::fabs(hz - 700) < 25);
  }
  CHECK(decode::read("wrong.mp3", wav(600, 4800), &why).size() == 1); // what it is, not what it's called
  CHECK(decode::read("a.mp3", {1, 2, 3, 4, 5, 6}, &why).empty() && why.find("not a WAV") == 0);
  CHECK(decode::read("a.wav", wav(600, 48000 * 121), &why).empty() && why.find("two minutes") != std::string::npos);

  for (bool packed : {false, true})
  {
    const auto pack = decode::read("My_Pack.awc", awc({"my_pack_horn", "SIREN_PA20A_WAIL", "yelp", "whatisthis"}, packed), &why);
    CHECK(pack.size() == 4);
    if (pack.size() != 4)
      continue;
    CHECK(pack[0].name == "Horn" && pack[1].name == "Wail" && pack[2].name == "Yelp" && pack[3].name == "My Pack 4");
    for (size_t i = 0; i < 4; ++i)
      CHECK(pack[i].samples.size() == 24000 && std::fabs(pitch(pack[i].samples) - (500 + 200.0 * double(i))) < 8);
  }
  CHECK(decode::read("a.awc", awc({"yelp"}, false, 0xFF03), &why).empty() && why.find("encrypted") != std::string::npos);
  // A whole game's file: only the sirens in it.
  std::vector<std::string> many;
  for (int i = 0; i < 40; ++i)
    many.push_back("engine" + std::to_string(i));
  many[7] = "SIREN_2";
  const auto sirens = decode::read("vehicles.awc", awc(many, false), &why);
  CHECK(sirens.size() == 1 && sirens[0].name == "Yelp");

  CHECK(decode::nameFrom("02_long-wail.wav") == "Long wail" && decode::nameFrom("0x0D329446.wav") == "Wail");
  CHECK(decode::nameFrom("POLICE_WARNING.wav") == "Priority" && decode::nameFrom("3tone.mp3") == "3tone");
  CHECK(decode::nameFrom("1. SIREN_2.wav") == "Yelp" && decode::nameFrom("___.wav") == "Siren");
  CHECK(decode::orderOf("12 yelp.wav") == 12 && decode::orderOf("yelp.wav") > 1000 && decode::orderOf("0x0D329446.wav") > 1000);
  CHECK(decode::known("A.FLAC") && decode::known("b.awc") && !decode::known("readme.txt") && !decode::known(".wav"));

  // Damaged files give a reason or a sound, never a crash or a number that isn't one.
  uint32_t seed = 7;
  auto random = [&](uint32_t n) { return seed = seed * 1664525u + 1013904223u, (seed >> 8) % n; };
  const std::vector<std::vector<uint8_t>> whole = {dataFile("tone.mp3"), dataFile("tone.ogg"), dataFile("tone.flac"),
                                                   awc({"yelp", "wail"}, true), wav(500, 3000)};
  bool fine = true;
  for (int i = 0; i < 1500; ++i)
  {
    std::vector<uint8_t> b = whole[size_t(i) % whole.size()];
    const uint32_t near = i % 3 ? uint32_t(b.size()) : std::min<uint32_t>(160, uint32_t(b.size())); // the head matters most
    for (uint32_t k = 0, n = 1 + random(6); k < n; ++k)
      b[random(near)] = uint8_t(random(256));
    if (i % 4 == 0)
      b.resize(random(uint32_t(b.size())));
    for (const decode::Sound& s : decode::read("x.wav", b, &why))
      for (float x : s.samples)
        fine = fine && std::isfinite(x);
  }
  CHECK(fine);
}

void testSources()
{
  std::printf("where the sirens come from\n");
  using config::Role;
  using config::Service;
  using config::Source;
  auto id = [](int i) { return i < 0 ? std::string("none") : config::tone(i)->id; };
  auto ids = [&](const control::Loadout& l) {
    std::string s;
    for (int t : l.tones)
      s += (s.empty() ? "" : ",") + id(t);
    return s;
  };
  auto text = [](const std::vector<uint8_t>& b) { return std::string(b.begin(), b.end()); };

  // An update: the settings 1.2 wrote. The game's sirens and Luxart's panel from now on, the rest as it was.
  g_files.clear();
  g_files["vcls.ini"] = "[keys]\nlights=K\n[police]\ntones=yelp,wail\n[vehicle.0000000000000005]\ntones=hilo\nhorn=none\n"
                       "[sound]\nsource=game\nbutton_style=0\nsirens=60\n";
  loadConfig(true);
  CHECK(config::settings().sound.source == Source::Game && config::settings().panel.style == 1 && config::settings().sound.style == 0);
  control::Loadout l = config::loadout(5, Service::Police);
  CHECK(ids(l) == "game1,game2,game3" && id(l.horn) == "airhorn" && id(l.manual) == "gamemanual" && id(l.manualHorn) == "game3");
  // The police air horn is for the police, unless you say so. The game's own is there to choose.
  CHECK(id(config::loadout(5, Service::Fire).horn) == "gamehorn" && id(config::loadout(5, Service::Medical).horn) == "gamehorn");
  const std::vector<int> horns = config::choices(config::Role::Horn, l);
  for (const char* one : {"airhorn", "lowhorn", "gamehorn"})
    CHECK(std::count(horns.begin(), horns.end(), config::toneIndex(one)) == 1);
  CHECK(std::count(horns.begin(), horns.end(), config::toneIndex("yelp")) == 0);
  l.horn = config::toneIndex("gamehorn"), config::saveForService(Service::Police, l);
  CHECK(id(config::loadout(5, Service::Police).horn) == "gamehorn");
  l.horn = config::toneIndex("airhorn"), config::saveForService(Service::Fire, l);
  CHECK(id(config::loadout(5, Service::Fire).horn) == "airhorn");
  CHECK(l.aux == -1 && l.next(-1) == l.tones[0]);
  // A car the game has no siren for gets the synthesised ones, as set for it.
  l = config::loadout(5, Service::Police, false);
  CHECK(ids(l) == "hilo" && l.horn == -1 && Source(l.source) == Source::Synth);
  // The game's tones can be only what they are.
  l = config::loadout(5, Service::Police);
  CHECK(config::choices(Role::Horn, l).size() == 4 && config::choices(Role::Manual, l).size() == 2);
  CHECK(config::choices(Role::Aux, l).size() == 1 && config::choices(Role::ManualHorn, l).size() == 4);

  // Its own settings, apart from the synthesised tones'.
  CHECK(l.setUse(1, control::Use::Off));
  l.horn = -1;
  config::saveLoadout(5, Service::Police, l), config::save();
  loadConfig(true);
  l = config::loadout(5, Service::Police);
  CHECK(l.use[1] == control::Use::Off && l.horn == -1 && ids(config::loadout(5, Service::Police, false)) == "hilo");
  CHECK(config::loadout(6, Service::Police).use[1] == control::Use::CycleAndKey);
  config::saveForService(Service::Police, l);
  CHECK(config::loadout(6, Service::Police).use[1] == control::Use::Off && config::loadout(6, Service::Fire).horn >= 0);
  config::resetLoadout(5, l), config::resetAll();
  CHECK(config::loadout(5, Service::Police).use[1] == control::Use::CycleAndKey);

  // The panel's look: what 1.3 saved by itself is no choice of yours, what is chosen now stays.
  auto look = [](const char* panel) {
    g_files["vcls.ini"] = std::string("[panel]\n") + panel;
    loadConfig(true);
    const int was = config::settings().panel.style;
    config::touch(), config::save(), loadConfig(true);
    return config::settings().panel.style == was ? was : -1;
  };
  CHECK(look("style=luxart\n") == 1 && look("") == 1 && look("style=readout\n") == 1);
  CHECK(look("look=luxart\nstyle=readout\n") == 1 && look("look=readout\n") == 1 && look("look=compact\n") == 1 && look("look=head\n") == 1 && look("look=full\n") == 0);
  g_files["vcls.ini"] = "[sound]\nsource=game\n";

  // Another game build: just its first tone, and the car's own horn.
  loadConfig(false);
  l = config::loadout(5, Service::Fire);
  CHECK(ids(l) == "game1" && id(l.horn) == "airhorn" && l.manual == -1 && l.manualHorn == -1);

  // Files of yours. None yet: the game's.
  g_files["vcls.ini"] = "[sound]\nsource=custom\n[tone.file.wail]\nname=My wail\ngain=0.5\n[tone.game2]\nname=Yelp\n";
  loadConfig(true);
  CHECK(config::recordings() == 0 && ids(config::loadout(5, Service::Police)) == "game1,game2,game3");
  CHECK(config::toneName(config::toneIndex("game2")) == "Yelp");
  g_files["sirens\\yelp.wav"] = text(wav(900, 4800));
  g_files["sirens\\wail.mp3"] = text(dataFile("tone.mp3"));
  g_files["sirens\\readme.txt"] = "hello";
  g_files["sirens\\broken.ogg"] = "OggS and nothing";
  config::findTones();
  CHECK(config::recordings() == 2 && g_logged.size() == 1 && g_logged[0].find("sirens\\broken.ogg: ") == 0);
  l = config::loadout(5, Service::Police);
  CHECK(ids(l) == "file.wail,file.yelp" && config::toneName(l.tones[0]) == "My wail" && config::tone(l.tones[0])->gain == 0.5f);
  CHECK(id(l.horn) == "airhorn" && id(l.manual) == "gamemanual" && id(l.manualHorn) == "game3" && id(l.aux) == "file.yelp");
  CHECK(id(config::loadout(5, Service::Fire).horn) == "gamehorn");
  l = config::loadout(5, Service::Police, false);
  CHECK(id(l.horn) == "airhorn" && id(l.manual) == "file.wail" && id(l.manualHorn) == "file.yelp");
  // Your own choice stays when a file joins them, and the new one is there by itself.
  l = config::loadout(5, Service::Police);
  CHECK(l.setUse(1, control::Use::KeyOnly));
  config::saveLoadout(5, Service::Police, l);
  g_files["sirens\\1 Priority.wav"] = text(wav(700, 4800));
  g_files["sirens\\Air Horn.wav"] = text(wav(300, 4800));
  g_files["sirens\\Bull horn.wav"] = text(wav(200, 4800));
  g_files["sirens\\manual.wav"] = text(wav(400, 4800));
  g_files["sirens\\more\\"] = "";
  g_files["sirens\\yelp.flac"] = text(dataFile("tone.flac"));
  config::findTones();
  l = config::loadout(5, Service::Police);
  CHECK(ids(l) == "file.priority,file.wail,file.yelp,file.yelp_2,file.bull_horn");
  CHECK(l.use[2] == control::Use::KeyOnly && l.use[4] == control::Use::Off && config::toneName(l.tones[3]) == "Yelp (2)");
  l = config::loadout(6, Service::Police);
  CHECK(id(l.horn) == "file.air_horn" && id(l.manual) == "file.manual");
  // An order of your own.
  config::ini().set("custom.police", "tones", "file.yelp,file.wail,wail,game1");
  CHECK(ids(config::loadout(6, Service::Police)) == "file.yelp,file.wail,game1");
  // Only a horn: it is what there is.
  for (auto it = g_files.begin(); it != g_files.end();)
    it = it->first.compare(0, 7, "sirens\\") == 0 && it->first != "sirens\\Air Horn.wav" ? g_files.erase(it) : std::next(it);
  g_files["vcls.ini"] = "[sound]\nsource=custom\n";
  loadConfig(true);
  l = config::loadout(6, Service::Police);
  CHECK(ids(l) == "file.air_horn" && l.next(-1) == l.tones[0] && id(l.horn) == "file.air_horn");
  g_files.clear();
  loadConfig();
}

// Luxart's button sounds, as art.cpp takes them out of the plugin.
void testRecordedClicks()
{
  std::printf("Luxart's button sounds\n");
  std::string why;
  int n = 0;
  for (const char* style : {"SSP2000", "SSP3000", "Cencom", "ST300", ""})
    for (const char* c : {"On", "Off", "Upgrade", "Downgrade", "Press", "Release", "Reminder", "Key_Lock", "Locked_Press", "Hazards_On", "Hazards_Off"})
    {
      const bool shared = std::strchr(c, '_') != nullptr;
      if (shared != !*style)
        continue;
      std::ifstream f(std::string("assets/luxart/sounds/") + style + "/" + c + ".ogg", std::ios::binary);
      const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      const auto got = decode::read("click", b, &why);
      const bool silent = !std::strcmp(c, "Release") && (!std::strcmp(style, "SSP3000") || !std::strcmp(style, "ST300"));
      if (got.size() != 1 && !silent)
        std::printf("  %s %s: %s\n", style, c, why.c_str());
      CHECK(!b.empty() && (got.size() == 1 || silent));
      ++n;
    }
  CHECK(n == 32);
  std::vector<float> mine(100, 0.25f);
  synth::setClick(1, Click::Up, mine);
  CHECK(synth::click(Click::Up, 1) == mine && synth::click(Click::Up, 2) != mine);
  synth::setClick(1, Click::Up, {});
}

void writeWav(const std::string& path, const std::vector<float>& s)
{
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f)
    return;
  const uint32_t bytes = uint32_t(s.size() * 2);
  auto u = [&](uint32_t v, int n) { std::fwrite(&v, 1, size_t(n), f); };
  std::fwrite("RIFF", 1, 4, f), u(36 + bytes, 4), std::fwrite("WAVEfmt ", 1, 8, f);
  u(16, 4), u(1, 2), u(1, 2), u(48000, 4), u(96000, 4), u(2, 2), u(16, 2);
  std::fwrite("data", 1, 4, f), u(bytes, 4);
  for (float x : s)
    u(uint32_t(int32_t(std::max(-1.f, std::min(1.f, x)) * 32000.f)), 2);
  std::fclose(f);
}

void testTones(const char* dir)
{
  std::printf("tones\n");
  for (const synth::ToneRef& t : config::tones())
  {
    synth::Voice v(t);
    if (t->kind == synth::Kind::Game)
    {
      CHECK(v.next() == 0.f && v.done()); // nothing of it comes from VCLS
      continue;
    }
    std::vector<float> s;
    float peak = 0, lo = 1e9f, hi = 0, jump = 0, before = 0;
    double sum = 0;
    bool finite = true;
    const int n = int(synth::kRate * 9);
    for (int i = 0; i < n; ++i)
    {
      const float x = v.next();
      finite = finite && std::isfinite(x);
      peak = std::max(peak, std::fabs(x));
      jump = i < 200 ? std::max(jump, std::fabs(x - before)) : jump;
      before = x;
      sum += double(x) * x;
      if (i > 4800)
        lo = std::min(lo, v.frequency()), hi = std::max(hi, v.frequency());
      s.push_back(x);
    }
    CHECK(finite && !v.done());
    v.release();
    int tail = 0;
    while (!v.done() && tail < int(synth::kRate * 20))
      s.push_back(v.next()), ++tail;
    CHECK(v.done());
    const double rms = std::sqrt(sum / n);
    std::printf("  %-9s %5.0f to %5.0f Hz, peak %.2f, rms %.2f, first step %.3f, dies away in %.2f s\n", t->id.c_str(),
                lo, hi, peak, rms, jump, tail / synth::kRate);
    CHECK(peak < 1.6f && rms > 0.12 && rms < 0.75);
    if (t->kind == synth::Kind::Sweep)
      CHECK(lo < t->lo * 1.06f && hi > t->hi * 0.94f && hi <= t->hi * 1.01f);
    if (t->kind == synth::Kind::AirHorn)
    {
      // Its two notes make one sound that repeats 97 times a second, and it is there at once: a tap is heard.
      const size_t round = size_t(synth::kRate / 97.f + 0.5f), from = 24000;
      double same = 0, all = 0, early = 0, half = 0;
      for (size_t i = from; i < from + 48000; ++i)
        same += double(s[i]) * s[i + round], half += double(s[i]) * s[i + round / 2], all += double(s[i]) * s[i];
      for (size_t i = 480; i < 1440; ++i)
        early += double(s[i]) * s[i] / 960;
      CHECK(same / all > 0.97 && half / all < 0.8 && std::sqrt(early) > 0.8 * rms && tail / synth::kRate < 0.05f);
    }
    if (dir)
      writeWav(std::string(dir) + "/tone-" + t->id + ".wav", s);
  }
  for (int style = 0; style < synth::kClickStyles; ++style)
    for (int c = 0; c < int(Click::Count); ++c)
    {
      const auto s = synth::click(Click(c), style);
      float peak = 0;
      for (float x : s)
        peak = std::max(peak, std::fabs(x));
      CHECK(!s.empty() && s.size() < size_t(synth::kRate * 0.5f) && std::isfinite(peak) && peak > 0.05f && peak < 1.5f);
      if (dir)
        writeWav(std::string(dir) + "/click-" + std::to_string(style) + "-" + std::to_string(c) + ".wav", s);
    }
}

void testMixer(const char* dir)
{
  std::printf("mixer\n");
  mix::Mixer m;
  std::vector<float> block(960), all;
  auto run = [&](double seconds, float* left, float* right) {
    double l = 0, r = 0;
    float most = 0;
    const int blocks = int(seconds * 100);
    for (int b = 0; b < blocks; ++b)
    {
      m.render(block.data(), 480);
      for (int i = 0; i < 480; ++i)
      {
        l += double(block[size_t(i) * 2]) * block[size_t(i) * 2], r += double(block[size_t(i) * 2 + 1]) * block[size_t(i) * 2 + 1];
        most = std::max(most, std::max(std::fabs(block[size_t(i) * 2]), std::fabs(block[size_t(i) * 2 + 1])));
        all.push_back(0.5f * (block[size_t(i) * 2] + block[size_t(i) * 2 + 1]));
      }
    }
    *left = float(std::sqrt(l / (blocks * 480))), *right = float(std::sqrt(r / (blocks * 480)));
    return most;
  };
  const auto tone = [](const char* id) { return config::tone(config::toneIndex(id)); };
  float l, r;
  CHECK(run(0.1, &l, &r) == 0.f && m.silent());
  m.setPlace(0, {}, true);
  m.setTone(0, mix::Main, tone("wail"));
  CHECK(run(2, &l, &r) <= 1.f && l > 0.05f && std::fabs(l - r) < 0.01f);
  const float near = l;
  m.setTone(0, mix::Main, tone("yelp"));
  m.setTone(0, mix::Aux, tone("wail"));
  m.setTone(0, mix::Air, tone("airhorn"));
  m.play(Click::Up, 0, 1.f);
  CHECK(run(2, &l, &r) <= 1.f);
  m.setTone(0, mix::Aux, nullptr), m.setTone(0, mix::Air, nullptr);
  m.setPlace(0, {0.2f, 0.9f, 1500.f}, false);
  run(0.5, &l, &r), run(1, &l, &r);
  CHECK(r > l * 2 && r < near);
  // Off the buildings: a little fuller, never much louder, and it's gone a moment after the siren.
  {
    mix::Mixer dry, wet;
    float loud[2], after[2];
    int n = 0;
    for (mix::Mixer* x : {&dry, &wet})
    {
      mix::Place p;
      p.gain = 0.42f, p.cutoff = 7000.f, p.room = x == &wet ? 0.7f : 0.f;
      x->setPlace(0, p, true);
      x->setTone(0, mix::Main, tone("wail"));
      auto level = [&](double seconds) {
        double sum = 0;
        const int blocks = int(seconds * 100);
        for (int b = 0; b < blocks; ++b)
        {
          x->render(block.data(), 480);
          for (float v : block)
            sum += double(v) * v;
        }
        return float(std::sqrt(sum / (blocks * 960)));
      };
      loud[n] = level(3);
      x->setTone(0, mix::Main, nullptr);
      level(2);
      after[n++] = level(0.5);
    }
    std::printf("  dry %.3f, with the street %.3f, 2 s after %.6f\n", loud[0], loud[1], after[1]);
    CHECK(loud[1] >= loud[0] * 0.95f && loud[1] < loud[0] * 1.5f && after[0] == 0.f && after[1] < 0.0005f);
  }
  // The game stopped (pause menu): quiet, then back.
  m.setActive(false);
  run(0.5, &l, &r), run(0.5, &l, &r);
  CHECK(l < 0.002f && r < 0.002f && !m.silent());
  m.setActive(true);
  run(0.5, &l, &r);
  CHECK(r > 0.01f);
  m.setTone(0, mix::Main, nullptr);
  run(1, &l, &r);
  CHECK(m.silent());
  // Switched as fast as anybody could.
  for (int i = 0; i < 400; ++i)
  {
    m.setTone(i % 4, mix::Slot(i % 3), i % 5 ? tone(i % 2 ? "yelp" : "motor") : nullptr);
    m.render(block.data(), 480);
    for (float x : block)
      if (!std::isfinite(x) || std::fabs(x) > 1.f)
        CHECK(false);
  }
  if (dir)
    writeWav(std::string(dir) + "/mix.wav", all);
}
}

// What the panel's keys do to the siren box.
void testPanelKeys()
{
  std::printf("the panel's keys\n");
  Rig r;
  auto with = [&](auto set) { Buttons k; set(k); return r.frame(k); };
  auto stage = [&](int n) { return with([n](Buttons& k) { k.stage = n; }); };
  auto next = [&] { return with([](Buttons& k) { k.next = true; }); };
  auto pick = [&](int t) { return with([t](Buttons& k) { k.pick = t; }); };
  // The lever goes anywhere from anywhere, and staying changes nothing.
  for (int from = 0; from < 3; ++from)
    for (int to = 0; to < 3; ++to)
    {
      stage(from), stage(to);
      CHECK(r.lights == (to > 0) && r.b.lights == r.lights && r.b.main == (to == 2 ? 0 : -1));
      if (from == to)
        CHECK(r.last.clicks.empty() && r.last.lights == -1);
    }
  // Lights without siren is without the second one too.
  stage(2), r.aux();
  CHECK(r.b.aux == 1);
  stage(1);
  CHECK(r.b.main == -1 && r.b.aux == -1 && r.lights);
  // Hands free: every tone, then none. What the cycle button passes over, this does.
  r.l.use[1] = control::Use::KeyOnly;
  next();
  CHECK(r.b.main == 0);
  next();
  CHECK(r.b.main == 2);
  next();
  CHECK(r.b.main == -1 && r.lights && clicked(r.last, Click::Down));
  r.l.use = {control::Use::KeyOnly, control::Use::CycleOnly, control::Use::Off};
  next();
  CHECK(r.b.main == 1);
  next();
  CHECK(r.b.main == -1); // just one to cycle
  stage(0), next();
  CHECK(r.b.main == -1 && !r.lights); // no siren without lights
  // By the game's button: every tone, then all is off, the auxiliary siren too. From lights only it's the siren.
  auto nextOff = [&] { with([](Buttons& k) { k.nextOff = true; }); };
  r.l.use = {control::Use::CycleAndKey, control::Use::KeyOnly, control::Use::CycleOnly};
  stage(1), nextOff();
  CHECK(r.b.main == 0 && r.lights);
  r.aux(), nextOff();
  CHECK(r.b.main == 2 && r.b.aux == 1 && r.lights && r.last.lights == -1);
  nextOff();
  CHECK(r.b.main == -1 && r.b.aux == -1 && !r.lights && r.last.lights == 0 && clicked(r.last, Click::LightsOff));
  nextOff();
  CHECK(r.b.main == -1 && !r.lights);
  r.l.use = {control::Use::KeyOnly, control::Use::CycleOnly, control::Use::Off};
  stage(1), nextOff();
  CHECK(r.b.main == 1 && r.lights);
  nextOff();
  CHECK(r.b.main == -1 && !r.lights); // just one to cycle: siren, off
  // A tone of its own brings the lights, and the same again is off.
  CHECK(pick(1).lights == 1 && r.b.main == 1);
  pick(2);
  CHECK(r.b.main == 2 && r.last.lights == -1);
  pick(2);
  CHECK(r.b.main == -1 && r.lights);
  // The manual siren over another, which waits.
  pick(1);
  with([](Buttons& k) { k.manual = true; });
  CHECK(r.b.air == 0 && r.b.sounding() == -1 && r.b.main == 1 && r.b.onManual());
  with([](Buttons& k) { k.manual = k.horn = true; });
  CHECK(r.b.air == 1 && r.b.sounding() == -1);
  r.frame();
  CHECK(r.b.air == -1 && r.b.sounding() == 1 && !r.b.onManual());
  r.l.manual = -1, with([](Buttons& k) { k.manual = true; });
  CHECK(r.b.air == -1 && r.b.sounding() == 1); // it has none
  r.l.manual = 0;
  with([](Buttons& k) { k.manual = true; }), control::Panel::leave(r.b, r.rules);
  CHECK(!r.b.man && r.b.air == -1 && r.b.sounding() == 1);
  // Locked, each of them is a press on a locked box.
  r.lock();
  int reminders = 0;
  for (int i = 0; i < 5; ++i)
  {
    Buttons k;
    if (i == 0) k.stage = 0;
    if (i == 1) k.next = true;
    if (i == 2) k.pick = 2;
    if (i > 2) k.other = true;
    k.manual = i == 4;
    reminders += r.frame(k).lockedReminder;
    CHECK(r.lights && r.b.main == 1 && r.b.air == -1 && !r.b.onManual());
  }
  CHECK(reminders == 1);

  std::printf("a tap or a hold\n");
  control::TapOrHold b(0.25);
  using T = control::TapOrHold;
  double t = 10;
  CHECK(b.step(false, t) == T::Nothing && b.step(true, t += 0.02) == T::Nothing && b.step(true, t += 0.2) == T::Nothing);
  CHECK(!b.holding() && b.step(false, t += 0.02) == T::Tapped && b.step(false, t += 0.02) == T::Nothing);
  CHECK(b.step(true, t += 1) == T::Nothing && b.step(true, t += 0.3) == T::Held && b.holding());
  CHECK(b.step(true, t += 0.3) == T::Nothing && b.holding() && b.step(false, t += 0.1) == T::Nothing && !b.holding());

  std::printf("work and warning lights\n");
  using namespace extras;
  bool on[kLights] = {};
  const Body body;
  CHECK(lamps(on, body, 1, 1, control::Signals::None).empty());
  // Whichever way it is signalled, the lights behind run that way.
  on[TracerRear] = true;
  for (const control::Signals::State way : {control::Signals::Left, control::Signals::Right, control::Signals::None})
  {
    int left = 0, right = 0, two = 0;
    float was = 0;
    bool had = false;
    for (double at = 0; at < 3; at += 0.02)
    {
      const std::vector<Lamp> l = lamps(on, body, at, 1, way);
      two += l.size() == 2;
      if (l.size() == 1 && had && std::fabs(l[0].x - was) < 0.6f)
        left += l[0].x < was, right += l[0].x > was;
      had = l.size() == 1;
      if (had)
        was = l[0].x;
    }
    if (way == control::Signals::None)
      CHECK(two > 50 && !left && !right);
    else
      CHECK(!two && (way == control::Signals::Left ? left > 10 && !right : right > 10 && !left));
  }
  // At any time, everything at once: few enough for the game, none inside the car, all numbers in reason.
  for (bool& b2 : on)
    b2 = true;
  size_t most = 0;
  for (double at = 0; at < 20; at += 0.013)
  {
    const std::vector<Lamp> l = lamps(on, body, at + 1e6, 2, control::Signals::Hazard);
    most = std::max(most, l.size());
    for (const Lamp& a : l)
      if (!(a.x < body.left || a.x > body.right || a.y < body.back || a.y > body.front) || a.power <= 0 || a.power > 20 ||
          a.range < 5 || a.range > 40 || std::fabs(a.x) > 12 || std::fabs(a.y) > 12)
        return CHECK(!"a lamp out of place");
  }
  CHECK(most >= 9 && most <= 10);
}

// The recordings VCLS brings: in the place of its own tones, no files of yours, whole in the plugin's folder.
void testRealSirens()
{
  std::printf("the real siren\n");
  for (const char* id : {"wail", "yelp", "pierce", "airhorn"})
  {
    std::vector<uint8_t> bytes;
    if (FILE* f = std::fopen((std::string("assets/whelen/") + id + ".flac").c_str(), "rb"))
    {
      for (int c; (c = std::fgetc(f)) != EOF;)
        bytes.push_back(uint8_t(c));
      std::fclose(f);
    }
    std::string why;
    auto got = decode::read("siren", bytes, &why);
    CHECK(got.size() == 1 && got[0].samples.size() > size_t(4 * synth::kRate));
    if (got.empty())
      continue;
    // Round and round without a click: the step at the seam is one like those inside.
    const std::vector<float>& s = got[0].samples;
    float most = 0, peak = 0;
    for (size_t i = 1; i < s.size(); ++i)
      most = std::max(most, std::fabs(s[i] - s[i - 1])), peak = std::max(peak, std::fabs(s[i]));
    CHECK(std::fabs(s.front() - s.back()) < most && peak > 0.5f && peak <= 1.f);
    config::setRecording(id, std::move(got[0].samples));
  }
  g_files.clear();
  loadConfig(true);
  auto kind = [](const char* id) { return config::tone(config::toneIndex(id))->kind; };
  CHECK(kind("wail") == synth::Kind::Sample && kind("yelp") == synth::Kind::Sample && kind("pierce") == synth::Kind::Sample);
  CHECK(kind("airhorn") == synth::Kind::Sample && kind("warble") == synth::Kind::Sweep && config::recordings() == 0);
  control::Loadout l = config::loadout(5, config::Service::Police);
  CHECK(l.tones.size() == 4 && l.tones[0] == config::toneIndex("wail") && l.horn == config::toneIndex("airhorn"));
  // With your own files or the game's sirens they don't get among them; the horn may.
  config::settings().sound.source = config::Source::Game;
  l = config::loadout(5, config::Service::Police);
  CHECK(l.tones[0] == config::toneIndex("game1") && l.horn == config::toneIndex("airhorn"));
  const auto main = config::choices(config::Role::Main, l), horns = config::choices(config::Role::Horn, l);
  CHECK(std::count(main.begin(), main.end(), config::toneIndex("wail")) == 0 && std::count(horns.begin(), horns.end(), config::toneIndex("airhorn")) == 1);
  // One you've shaped yourself stays the way you made it.
  g_files["vcls.ini"] = "[tone.wail]\nlow=500\n[tone.yelp]\ngain=0.5\n";
  loadConfig(true);
  CHECK(kind("wail") == synth::Kind::Sweep && kind("yelp") == synth::Kind::Sample && config::tone(config::toneIndex("yelp"))->gain == 0.5f);
  g_files.clear();
}

int main(int argc, char** argv)
{
  const char* dir = argc > 2 && std::strcmp(argv[1], "--wav") == 0 ? argv[2] : nullptr;
  testBox();
  testManual();
  testTapStarts();
  testKeysAndUses();
  testMemoryParkLock();
  testSignals();
  testPanelKeys();
  testConfig();
  testFiles();
  testSources();
  testRecordedClicks();
  testTones(dir);
  testMixer(dir);
  testRealSirens();
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
