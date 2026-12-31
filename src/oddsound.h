#pragma once

// Sounds of the odd calls, made from nothing: a party's bass through a wall, a smoke alarm that wants a battery, a rooster at
// four in the morning. Each is a loop. No game calls, no Windows.

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace oddsound
{
constexpr int kRate = 22050;
constexpr float kTau = 6.2831853f;

struct Noise
{
  uint32_t s = 0x1234567u;
  float operator()() { return s ^= s << 13, s ^= s >> 17, s ^= s << 5, float(int32_t(s)) / 2147483648.f; }
};

inline std::vector<float> make(const std::string& what)
{
  std::vector<float> v;
  Noise noise;
  auto blank = [&](float seconds) { v.assign(size_t(seconds * kRate), 0.f); };
  auto tone = [&](float at, float len, float from, float to, float loud, int shape, float attack = 0.01f) { // 0 sine, 1 reedy, 2 square
    float ph = 0.f;
    const size_t a = size_t(at * kRate), n = size_t(len * kRate);
    for (size_t i = 0; i < n && a + i < v.size(); ++i)
    {
      const float t = float(i) / float(n), sec = float(i) / kRate;
      ph += kTau * (from + (to - from) * t) / kRate;
      float x = std::sin(ph);
      if (shape == 1)
        x = 0.5f * x + 0.3f * std::sin(2 * ph) + 0.25f * std::sin(3 * ph) + 0.15f * std::sin(5 * ph);
      else if (shape == 2)
        x = std::tanh(4.f * x) * 0.7f;
      v[a + i] += x * loud * std::min(1.f, sec / attack) * std::min(1.f, (1.f - t) * len / 0.04f);
    }
  };
  auto burst = [&](float at, float len, float loud, float dull) { // noise, dying away
    float low = 0.f;
    const size_t a = size_t(at * kRate), n = size_t(len * kRate);
    for (size_t i = 0; i < n && a + i < v.size(); ++i)
      low += (noise() - low) * dull, v[a + i] += low * loud * std::pow(1.f - float(i) / float(n), 2.f);
  };
  if (what == "bass") // four to the floor at 126, and three notes that never change
  {
    const float beat = 60.f / 126.f;
    blank(beat * 16.f);
    static const float kNotes[] = {55.f, 55.f, 65.4f, 49.f};
    for (int i = 0; i < 16; ++i)
    {
      tone(beat * float(i), 0.16f, 120.f, 42.f, 0.9f, 0, 0.002f);
      tone(beat * (float(i) + 0.5f), beat * 0.42f, kNotes[i / 4], kNotes[i / 4], 0.42f, 1);
      burst(beat * (float(i) + 0.5f), 0.05f, 0.16f, 0.9f);
      if (i % 2)
        burst(beat * float(i), 0.12f, 0.3f, 0.6f);
    }
  }
  else if (what == "chirp") // the battery is low. It's always at night
  {
    blank(9.f);
    tone(0.2f, 0.09f, 3150.f, 3150.f, 0.55f, 2, 0.001f);
  }
  else if (what == "alarm") // a car
  {
    blank(4.8f);
    for (int i = 0; i < 6; ++i)
      tone(float(i) * 0.4f, 0.2f, 620.f, 1250.f, 0.4f, 2), tone(float(i) * 0.4f + 0.2f, 0.2f, 1250.f, 620.f, 0.4f, 2);
    for (int i = 0; i < 6; ++i)
      tone(2.4f + float(i) * 0.4f, 0.24f, 830.f, 830.f, 0.4f, 2);
  }
  else if (what == "blower")
  {
    blank(4.f);
    float low = 0.f, ph = 0.f;
    for (size_t i = 0; i < v.size(); ++i)
    {
      const float rev = 1.f + 0.12f * std::sin(kTau * float(i) / float(v.size())) + 0.07f * std::sin(kTau * 3.f * float(i) / float(v.size()));
      ph += kTau * 118.f * rev / kRate;
      low += (noise() - low) * 0.35f;
      v[i] = 0.3f * low + 0.22f * std::tanh(3.f * std::sin(ph)) + 0.1f * std::sin(ph * 6.f);
    }
  }
  else if (what == "crow") // cock-a-doodle-doo, and a rest
  {
    blank(6.5f);
    tone(0.1f, 0.16f, 480.f, 640.f, 0.5f, 1), tone(0.3f, 0.13f, 690.f, 740.f, 0.55f, 1), tone(0.47f, 0.24f, 760.f, 900.f, 0.6f, 1), tone(0.75f, 0.75f, 930.f, 560.f, 0.6f, 1);
    tone(3.9f, 0.14f, 480.f, 640.f, 0.35f, 1), tone(4.1f, 0.12f, 690.f, 740.f, 0.4f, 1), tone(4.26f, 0.7f, 900.f, 520.f, 0.45f, 1);
  }
  else if (what == "bark")
  {
    blank(5.f);
    for (float at : {0.1f, 0.5f, 0.85f, 2.4f, 2.75f, 3.9f})
      tone(at, 0.15f, 520.f, 260.f, 0.55f, 1, 0.004f), burst(at, 0.13f, 0.5f, 0.5f);
  }
  else if (what == "bell") // a hand bell, rung by somebody who means it
  {
    blank(4.f);
    for (float at : {0.05f, 0.45f, 0.85f, 1.25f, 1.65f, 2.05f})
      for (float f : {1180.f, 2360.f, 3130.f, 4720.f})
      {
        const size_t a = size_t(at * kRate);
        for (size_t i = 0; a + i < v.size() && i < size_t(1.4f * kRate); ++i)
          v[a + i] += std::sin(kTau * f * float(i) / kRate) * std::exp(-float(i) / kRate * (2.f + f / 1500.f)) * 0.16f;
      }
  }
  else if (what == "horn") // an air horn
  {
    blank(5.f);
    for (float at : {0.1f, 0.7f, 1.3f})
      tone(at, at > 1.f ? 1.2f : 0.35f, 466.f, 462.f, 0.35f, 2), tone(at, at > 1.f ? 1.2f : 0.35f, 588.f, 583.f, 0.3f, 2);
  }
  else if (what == "drums") // a circle of them, not quite together
  {
    const float beat = 0.3f;
    blank(beat * 16.f);
    static const char kLow[] = "x..x..x.x..x..x.", kHigh[] = "..x.xx....x.xxx.";
    for (int i = 0; i < 16; ++i)
    {
      const float late = 0.02f * noise();
      if (kLow[i] == 'x')
        tone(std::max(0.f, beat * float(i) + late), 0.22f, 150.f, 85.f, 0.7f, 0, 0.002f);
      if (kHigh[i] == 'x')
        tone(std::max(0.f, beat * float(i) - late), 0.1f, 330.f, 250.f, 0.4f, 0, 0.002f), burst(beat * float(i), 0.05f, 0.25f, 0.7f);
    }
  }
  for (float& x : v)
    x = std::tanh(x);
  return v;
}
} // namespace oddsound
