// The hurricane: how long each part of it lasts, how hard it blows, its name, and what came of it. Nothing of the game in here
// (third-eye/tests/career_test.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace stormrules
{
enum class Phase
{
  None,
  Coming, // announced: it's in the paper, and here on your next shift
  Watch,  // on its way: get people out
  Night,  // overhead
  After   // gone: what it left
};
constexpr double kWatch = 9 * 60, kNight = 13 * 60, kAfter = 9 * 60; // s on duty
constexpr double kClears = 150;                                      // s till the sky is itself again
constexpr int kStreets = 3;
inline double lasts(Phase p) { return p == Phase::Watch ? kWatch : p == Phase::Night ? kNight : p == Phase::After ? kAfter : 0; }
inline Phase next(Phase p) { return p == Phase::Watch ? Phase::Night : p == Phase::Night ? Phase::After : Phase::None; }
// (oddrules.h: Scene::storm)
inline int scenes(Phase p) { return p == Phase::Watch ? 1 : p == Phase::Night ? 2 : p == Phase::After ? 3 : 0; }

constexpr int kNames = 14;
inline const char* name(int n)
{
  static const char* const k[kNames] = {"Agnes", "Boone", "Celeste", "Dutch", "Estelle", "Floyd", "Gloria", "Hank", "Ines", "Jasper", "Kevin", "Loretta", "Moses", "Nadine"};
  return k[(n % kNames + kNames) % kNames];
}
// Is the next one on its way? SHIFTS since the last; ROLL 0..99.
constexpr int kRest = 4;
inline bool forms(int shifts, int roll) { return shifts >= kRest && roll < std::min(60, 25 + 10 * (shifts - kRest)); }

// How hard it blows, 0 to 1, IN seconds into a part of it.
inline float strength(Phase p, double in)
{
  const auto ease = [](double t) { t = std::max(0.0, std::min(1.0, t)); return float(t * t * (3 - 2 * t)); };
  switch (p)
  {
  case Phase::Watch: return 0.62f * ease(in / (kWatch * 0.9));
  case Phase::Night: return 0.62f + 0.38f * ease(in / 100.0) - 0.45f * ease((in - (kNight - 120.0)) / 120.0);
  case Phase::After: return 0.55f * (1.f - ease(in / kClears));
  default: return 0.f;
  }
}
// The sky at that strength: from one of the game's kinds of weather to the next.
struct Sky
{
  int from = 0, to = 0; // kSkies
  float mix = 0, wind = 0, flash = 0; // flash: s between two of them (0: none)
  int sea = 0;
};
const char* const kSkies[] = {"clouds", "rain", "thunder", "hurricane"};
inline Sky sky(float s)
{
  static const float at[] = {0.f, 0.30f, 0.62f, 1.f}, wind[] = {5.5f, 11.f, 18.f, 28.f}, sea[] = {3.f, 5.f, 8.f, 11.f}, flash[] = {0.f, 0.f, 8.f, 3.2f};
  s = std::max(0.f, std::min(1.f, s));
  int i = 0;
  while (i < 2 && s > at[i + 1])
    ++i;
  Sky k;
  k.from = i, k.to = i + 1, k.mix = (s - at[i]) / (at[i + 1] - at[i]);
  k.wind = wind[i] + (wind[i + 1] - wind[i]) * k.mix;
  k.sea = int(sea[i] + (sea[i + 1] - sea[i]) * k.mix + 0.5f);
  k.flash = s >= 0.5f ? (flash[i] == 0.f ? flash[i + 1] : flash[i] + (flash[i + 1] - flash[i]) * k.mix) : 0.f;
  return k;
}
// Minutes the clock still has to go to HOUR.
inline int minutesTo(int h, int m, int hour) { return ((hour * 60 - h * 60 - m) % 1440 + 1440) % 1440; }

struct Tally
{
  int good = 0, bad = 0, streets = 0, looked = 0;
};
inline int points(const Tally& t) { return std::min(60, 10 + t.good * 6 + t.streets * 4 + t.looked * 2); }
inline std::string summary(const Tally& t) // for the front page
{
  std::string s = t.streets >= kStreets ? "The streets by the water were empty when it came. " : t.streets > 0 ? "Some of the streets by the water were empty when it came. " : "Many people had stayed in their houses. ";
  if (t.good >= 5)
    s += "The police were out all night, and " + std::to_string(t.good) + " families have a story about it.";
  else if (t.good > t.bad)
    s += "Most of those who called for help got it.";
  else if (t.good + t.bad > 0)
    s += "Not everybody who called for help got it in time.";
  else
    s += "Residents say they hardly saw anyone in uniform.";
  return s;
}
} // namespace stormrules
