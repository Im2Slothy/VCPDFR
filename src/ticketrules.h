// The ticket you write by hand: what it's for, what it costs, how somebody signs it, and whether they do. Nothing of the game
// in here (third-eye/tests/career_test.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ticketrules
{
struct Violation
{
  const char* what;
  int fine;     // $
  bool driving; // at the wheel; else on foot
  bool fixable; // put it right within 30 days, and it's over
};
const Violation kViolations[] = {
    {"Speeding", 204, true, false},
    {"Running a red light", 262, true, false},
    {"Reckless driving", 500, true, false},
    {"Failure to signal", 166, true, false},
    {"Expired registration", 116, true, true},
    {"No insurance", 150, true, true},
    {"Driving without a license", 250, true, false},
    {"Broken tail light", 116, true, true},
    {"Illegal U-turn", 166, true, false},
    {"Using a phone while driving", 116, true, false},
    {"Seatbelt violation", 116, true, false},
    {"Tinted windows", 116, true, true},
    {"Jaywalking", 77, false, false},
    {"Public intoxication", 100, false, false},
    {"Disorderly conduct", 250, false, false},
    {"Littering", 150, false, false},
    {"Loitering", 100, false, false},
    {"Trespassing", 250, false, false},
    {"Noise complaint", 150, false, false},
    {"Open container", 100, false, false},
    {"Public urination", 150, false, false},
};
struct Line
{
  std::string what;
  int fine = 200;
  bool fixable = false;
  bool backed = false; // you have something to show for it
};
// What you can write down: what you have something for first. SEEN: that, by name; anything not in the list is added.
inline std::vector<Line> lines(bool driving, const std::vector<std::string>& seen)
{
  std::vector<Line> out;
  const auto has = [&](const std::string& what) { return std::any_of(out.begin(), out.end(), [&](const Line& l) { return l.what == what; }); };
  for (const std::string& s : seen)
  {
    if (s.empty() || has(s))
      continue;
    Line l;
    l.what = s, l.backed = true;
    for (const Violation& v : kViolations)
      if (s == v.what)
        l.fine = v.fine, l.fixable = v.fixable;
    out.push_back(l);
  }
  for (const Violation& v : kViolations)
    if (v.driving == driving && !has(v.what))
      out.push_back({v.what, v.fine, v.fixable, false});
  return out;
}

enum class How
{
  Fine,
  Fix,  // 30 days to put it right
  Court // a judge decides
};
inline std::vector<How> hows(const Line& l) { return l.fixable ? std::vector<How>{How::Fix, How::Fine} : std::vector<How>{How::Fine, How::Court}; }

inline uint64_t mix(uint64_t x)
{
  x ^= x >> 30, x *= 0xBF58476D1CE4E5B9ull;
  x ^= x >> 27, x *= 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
inline int roll(uint64_t seed, int salt, int n) { return int(mix(seed + 0x9E3779B97F4A7C15ull * uint64_t(salt + 1)) % uint64_t(n)); }

// Would they put their name under it? ATTITUDE: 0 calm, 1 nervous, 2 hostile. TOLD: you've said that it admits nothing.
inline bool signs(int attitude, bool told, bool backed, uint64_t seed)
{
  const int refuse = (attitude == 2 ? 45 : attitude == 1 ? 6 : 3) + (backed ? 0 : 12);
  return roll(seed, told ? 2 : 1, 100) >= (told ? refuse * 2 / 3 : refuse);
}
// They fight it later, and a judge finds nothing behind it.
inline bool thrownOut(bool backed, uint64_t seed) { return !backed && roll(seed, 3, 100) < 40; }

// A name written in a hurry: points from 0 to 1, the pen down all the way. The same name looks the same every time.
inline std::vector<std::pair<float, float>> signature(const std::string& name)
{
  uint64_t seed = 1469598103934665603ull;
  for (char c : name)
    seed = (seed ^ uint64_t(static_cast<unsigned char>(c))) * 1099511628211ull;
  std::vector<std::pair<float, float>> out;
  const int letters = std::max(5, std::min(13, int(name.size())));
  for (int i = 0; i < letters; ++i)
  {
    const bool big = i == 0 || (i < int(name.size()) && name[size_t(i)] == ' ');
    const float high = big ? 0.46f : 0.10f + 0.16f * float(roll(seed, i * 3, 100)) / 100.f + (roll(seed, i * 3 + 1, 5) == 0 ? 0.18f : 0.f);
    const float at = float(i) / float(letters), wide = 1.45f / float(letters);
    for (int k = 0; k < 9; ++k)
    {
      const float t = float(k) / 9.f, turn = 6.2831853f * t;
      out.push_back({std::min(1.f, at * 0.93f + wide * (t * 0.62f + 0.24f * std::sin(turn))), 0.62f - high * (0.5f - 0.5f * std::cos(turn)) + 0.05f * float(roll(seed, i, 5) - 2)});
    }
  }
  out.push_back({1.f, 0.55f + 0.1f * float(roll(seed, 99, 3))}); // the last stroke runs on
  for (auto& p : out)
    p.first = std::max(0.f, std::min(1.f, p.first)), p.second = std::max(0.f, std::min(1.f, p.second));
  return out;
}
constexpr double kYours = 1.1, kTheirs = 1.5; // s to write a name
} // namespace ticketrules
