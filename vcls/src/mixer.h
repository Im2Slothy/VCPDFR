#pragma once

// Puts the tones of every car and the button clicks together into one stereo stream. No Windows and no locks in here:
// audio.cpp calls it with its lock held, the tests call it straight.

#include "synth.h"

#include <list>

namespace mix
{
constexpr int kCars = 4; // cars that can sound at once: the one you drive and the ones you left running
enum Slot
{
  Main,
  Aux,
  Air, // air horn and manual tones
  kSlots
};

// Where a car is, heard from the camera.
struct Place
{
  float gain = 1.f;       // 0 to 1
  float pan = 0.f;        // -1 left to 1 right
  float cutoff = 20000.f; // Hz: far away, or heard from inside the cabin, the highs go
  float room = 0.f;       // 0 to 1: how much of it comes back off the buildings
};

class Mixer
{
public:
  // What a car's slot should sound (null: nothing). The old tone dies away as the new one starts.
  void setTone(int car, Slot slot, const synth::ToneRef& tone);
  void setPlace(int car, const Place& place, bool atOnce);
  void play(synth::Click c, int style, float volume);
  void setVolume(float sirens) { m_volume = sirens; }
  void setActive(bool on) { m_active = on; } // false fades everything out (the game is paused or behind a window)
  void render(float* stereo, int frames);
  bool silent() const;

private:
  struct Channel
  {
    std::list<synth::Voice> voices; // the last is the one wanted, the ones before are dying away
    synth::ToneRef want;
  };
  struct Car
  {
    Channel slots[kSlots];
    Place place, now;
    float lp1 = 0, lp2 = 0;
  };
  struct Shot
  {
    std::vector<float> samples;
    size_t at = 0;
    float volume = 1;
  };
  Car m_cars[kCars];
  std::list<Shot> m_shots;
  float m_volume = 0.6f, m_volumeNow = 0.6f, m_activeNow = 1.f;
  bool m_active = true;
  // The street's answer to the sirens: four echoes that feed on themselves, each a little duller every time round.
  static constexpr int kEchoes = 4;
  std::vector<float> m_echo[kEchoes], m_send;
  size_t m_echoAt[kEchoes] = {};
  float m_echoLow[kEchoes] = {};
};
}
