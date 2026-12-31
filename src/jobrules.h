#pragma once

// The jobs you can work a shift in, beside your rank: how good you get at each, and which calls come your way. No game calls.

#include <string>

namespace jobrules
{
enum class Job
{
  Patrol,
  Detective,
  Air,
  Count
};
inline const char* name(Job j)
{
  static const char* const k[] = {"Patrol", "Detective", "Air unit"};
  return k[int(j)];
}
inline const char* key(Job j)
{
  static const char* const k[] = {"patrol", "detective", "air"};
  return k[int(j)];
}
inline const char* about(Job j)
{
  static const char* const k[] = {
      "Calls, traffic stops, whatever the street brings.",
      "Whole cases: a scene to search, people who lie to you, and one who did it. Fewer calls in between.",
      "You're in the helicopter, at the camera. You find them, the units on the ground go where you send them.",
  };
  return k[int(j)];
}
constexpr int kLevels = 5;
inline int need(int level) // points for it, 0 to 4
{
  static const int k[kLevels] = {0, 60, 160, 320, 560};
  return k[level < 0 ? 0 : level >= kLevels ? kLevels - 1 : level];
}
inline int level(int points)
{
  int l = 0;
  while (l + 1 < kLevels && points >= need(l + 1))
    ++l;
  return l;
}
inline const char* title(Job j, int level)
{
  static const char* const k[int(Job::Count)][kLevels] = {
      {"Patrol", "Regular", "Beat officer", "Field trainer", "Street legend"},
      {"Trainee detective", "Detective", "Senior detective", "Lead detective", "Major crimes"},
      {"Observer", "Camera operator", "Senior operator", "Lead operator", "Chief of the air unit"},
  };
  return k[int(j)][level < 0 ? 0 : level >= kLevels ? kLevels - 1 : level];
}
// Patrol calls come this much further apart, on average.
inline double spacing(Job j) { return j == Job::Detective ? 2.4 : 1.0; }
// How likely a call is in a job: 1 as ever. Never none: anybody can be the nearest unit.
inline float weight(Job j, const std::string& call)
{
  auto in = [&](const char* list) {
    const std::string l = std::string(" ") + list + " ";
    return l.find(" " + call + " ") != std::string::npos;
  };
  if (j == Job::Detective)
    return in("burglary robbery kidnap felon warrant brandishing getaway atm carbreakin drugdeal metaltheft bankrobbery hostage armoredtruck") ? 3.f : 0.5f;
  return 1.f;
}
} // namespace jobrules
