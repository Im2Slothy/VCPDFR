// The breathalyzer you work by hand: how a breath goes, when a sample is good, and what the screen counts up to. Real
// handheld testers have a button for this: you take the sample from the end of a long breath, the air from deep in the
// lungs. Nothing of the game in here (third-eye/tests/breath_test.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace breathrules
{
constexpr float kLimit = 0.08f;             // Leonida's, as Florida's
constexpr float kFrom = 0.66f, kTo = 0.92f; // of a breath: the part that makes a good sample
constexpr float kByItself = 0.80f;          // the last try: the device takes it by itself here
constexpr int kTries = 3;
constexpr float kReading = 2.0f; // s until the number stands

// One long breath into it.
struct Blow
{
  float seconds = 5.5f;
  float uneven = 0.f; // 0 steady, up to 0.9: it comes in gusts (they're drunk, or nervous)
};

inline Blow blowOf(uint64_t seed, float bac, bool nervous)
{
  Blow b;
  b.seconds = 4.6f + float(seed % 97u) / 96.f * 1.4f;
  b.uneven = bac >= kLimit ? 0.8f : nervous ? 0.5f : 0.1f;
  return b;
}

// How much of it is out after T seconds: 0 to 1, never back.
inline float air(const Blow& b, float t)
{
  const float x = std::max(0.f, std::min(1.f, t / b.seconds));
  return std::max(0.f, std::min(1.f, x + b.uneven * std::sin(x * 12.566371f) / 12.566371f));
}

enum class Sample
{
  Short, // too soon: only air from the mouth
  Good,
  Late // nothing left to measure
};
inline Sample judge(float air)
{
  return air < kFrom ? Sample::Short : air <= kTo ? Sample::Good : Sample::Late;
}

// The number on the screen T seconds after the sample.
inline float shown(float bac, float t)
{
  const float x = std::max(0.f, std::min(1.f, t / (kReading * 0.85f)));
  return bac * (1.f - (1.f - x) * (1.f - x));
}

// As it's written: cut after three places, the way these testers do it (never rounded up over the limit).
inline float written(float bac)
{
  return std::floor(std::max(0.f, bac) * 1000.f + 0.01f) / 1000.f;
}
} // namespace breathrules
