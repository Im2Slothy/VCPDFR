#pragma once

// Siren tones and button clicks, made from scratch as samples: no recordings, and nothing of the game or of Windows in
// here, so the tests run it as it is.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace synth
{
constexpr float kRate = 48000.f;

enum class Kind
{
  Sweep,   // pitch runs from lo to hi and back (wail, yelp, ...)
  TwoTone, // lo and hi in turn
  Horn,    // lo and hi together, like a pair of a truck's horns
  AirHorn, // the air horn of a police siren: lo and hi switched against each other, through its loudspeaker
  Motor,   // a mechanical siren: spins up to hi, coasts down when let go
  Sample,  // a recording of your own, looped
  Game     // the game sounds it (factory.h), VCLS doesn't
};
constexpr int kGameHorn = 5; // Tone::game: 1 to 4 are factory::Tone

struct Tone
{
  std::string id, name;
  Kind kind = Kind::Sweep;
  float lo = 650.f, hi = 1500.f; // Hz
  float rise = 1.f, fall = 1.f;  // seconds up and down (TwoTone: seconds on each; Motor: rise is the spin-up)
  float rest = 0.f;              // seconds of silence after each round
  float duty = 0.42f;            // pulse width: thinner is more nasal
  float rumble = 0.f;            // how much low-frequency layer goes under it, 0 to 1
  float coast = 0.05f;           // seconds it takes to die away
  float gain = 1.f;
  std::shared_ptr<const std::vector<float>> sample; // Kind::Sample, at kRate
  bool ours = false;                                // a recording VCLS brings, not one of yours
  int game = 0;                                     // Kind::Game: which of the game's
};
using ToneRef = std::shared_ptr<const Tone>;

// Where a tone's pitch is SECONDS after it started: 0 lowest to 1 highest, -1 while it is silent between rounds.
float pitchAt(const Tone& t, double seconds);

struct Biquad
{
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  static Biquad lowPass(float hz, float q);
  static Biquad highPass(float hz, float q);
  static Biquad peak(float hz, float q, float db);
  float run(float x)
  {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

// One sounding tone.
class Voice
{
public:
  explicit Voice(ToneRef tone);
  float next();
  void release() { m_releasing = true; }
  bool done() const { return m_done; }
  float frequency() const { return m_freq; }
  const ToneRef& tone() const { return m_tone; }

private:
  void control(); // once every kControl samples
  static constexpr int kControl = 16;

  ToneRef m_tone;
  Biquad m_f[4];
  int m_filters = 0;
  Biquad m_sub;
  int m_tick = 0;
  double m_time = 0;     // seconds into the round
  double m_age = 0;      // seconds since it started
  double m_released = 0; // seconds since it was let go
  float m_freq = 0, m_step = 0, m_freqAtRelease = 0;
  float m_phase = 0, m_phase2 = 0.3f, m_subPhase = 0;
  float m_env = 0, m_gate = 1, m_gateTo = 1, m_spin = 0;
  size_t m_pos = 0;
  bool m_releasing = false, m_done = false;
};

enum class Click
{
  LightsOn,
  LightsOff,
  Up,
  Down,
  Press,
  Release,
  Reminder,
  Lock,
  LockedPress,
  HazardOn,
  HazardOff,
  Count
};
constexpr int kRecorded = 4;    // the first styles are Luxart's recordings
constexpr int kClickStyles = 7; // and the rest are made here
const char* clickStyleName(int style); // as in the menu
const char* clickStyleId(int style);   // as in vcls.ini, and the folder of its recordings
// One of Luxart's recordings. Before anything clicks: nothing guards it.
void setClick(int style, Click c, std::vector<float> samples);
// A recording that isn't there is made here instead.
std::vector<float> click(Click c, int style);

// Reads a PCM (8, 16, 24, 32 bit) or float WAV into mono at kRate. Empty, with WHY, when it can't.
std::vector<float> readWav(const std::vector<uint8_t>& file, std::string* why);
}
