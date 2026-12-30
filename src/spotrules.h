#pragma once

// A department's own spots for the start of shift screen, as lines of text (stationspots.cpp keeps them in
// mods\vcpdfr\station_spots.txt). Nothing of the game in here, so it can be tried without it.
//
//   car|Port Gellhorn Police Department|-6240.12|3128.40|4.71|182.0|35
//   officer|Port Gellhorn Police Department|-6233.50|3114.02|5.10|90.0
//
// The place is on the ground. The heading is where the car or the officer points: 0 north, 90 west. The car's last number
// is where you look at it from: degrees off its nose, + on its right.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace spotrules
{
struct Spot
{
  bool set = false;
  float x = 0.f, y = 0.f, z = 0.f, heading = 0.f;
  float look = 36.9f;
};
struct Spots
{
  std::string station;
  Spot car, officer;
};
constexpr float kFarthest = 400.f; // m from the station: further off it's another one's

// -180 to 180
inline float around(float degrees)
{
  const float d = std::fmod(degrees, 360.f);
  return d > 180.f ? d - 360.f : d <= -180.f ? d + 360.f : d;
}

// Where somebody at (x, y) stands off the nose of a car: degrees, + on its right.
inline float offNose(float carX, float carY, float heading, float x, float y)
{
  const float rad = 0.01745329f, dx = x - carX, dy = y - carY;
  const float ahead = -std::sin(heading * rad) * dx + std::cos(heading * rad) * dy;
  const float right = std::cos(heading * rad) * dx + std::sin(heading * rad) * dy;
  return std::atan2(right, ahead) / rad;
}

// One line into ALL. FALSE: it isn't one.
inline bool read(const std::string& line, std::vector<Spots>* all)
{
  std::vector<std::string> p;
  for (size_t at = 0; at <= line.size();)
  {
    size_t end = line.find('|', at);
    end = end == std::string::npos ? line.size() : end;
    p.push_back(line.substr(at, end - at));
    at = end + 1;
  }
  const bool car = p[0] == "car";
  if ((!car && p[0] != "officer") || p.size() < 6 || p[1].empty())
    return false;
  float n[5] = {0.f, 0.f, 0.f, 0.f, 36.9f};
  for (size_t i = 0; i < 5 && i + 2 < p.size(); ++i)
  {
    char* end = nullptr;
    n[i] = std::strtof(p[i + 2].c_str(), &end);
    if (end == p[i + 2].c_str() || !std::isfinite(n[i]))
      return false;
  }
  Spots* s = nullptr;
  for (Spots& o : *all)
    if (o.station == p[1])
      s = &o;
  if (!s)
  {
    all->push_back({});
    s = &all->back();
    s->station = p[1];
  }
  Spot& to = car ? s->car : s->officer;
  to.set = true, to.x = n[0], to.y = n[1], to.z = n[2], to.heading = n[3], to.look = around(n[4]);
  return true;
}

inline std::string write(const Spots& s)
{
  std::string out;
  char b[160];
  if (s.car.set)
  {
    std::snprintf(b, sizeof(b), "|%.2f|%.2f|%.2f|%.1f|%.0f\n", s.car.x, s.car.y, s.car.z, s.car.heading, s.car.look);
    out += "car|" + s.station + b;
  }
  if (s.officer.set)
  {
    std::snprintf(b, sizeof(b), "|%.2f|%.2f|%.2f|%.1f\n", s.officer.x, s.officer.y, s.officer.z, s.officer.heading);
    out += "officer|" + s.station + b;
  }
  return out;
}
} // namespace spotrules
