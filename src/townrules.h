// The rules of the neighbourhood (no game calls, so they can be tested on their own): who remembers you, where the
// trouble builds up, which scenes are worth going back to, and how it's all written to mods\vcpdfr\town.txt.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace townrules
{
enum class Memory
{
  Helped,  // you answered their call, took their report
  Warned,  // let off with a warning
  Cited,   // wrote them up
  Kept,    // held them a long while, and there was nothing
  Gunpoint, // had your gun on them, and let them go
  Cuffed,  // cuffed them, and let them go
  Hurt,    // hit, tased, shot or ran them over
  KinJailed, // you locked up someone close to them
  KinKilled, // you killed someone close to them
};
constexpr int kMemories = 9;
inline bool good(Memory m)
{
  return m == Memory::Helped || m == Memory::Warned;
}
inline bool kin(Memory m) // (they are somebody else than the one it happened to)
{
  return m == Memory::KinJailed || m == Memory::KinKilled;
}

struct Resident
{
  Memory kind = Memory::Helped;
  uint64_t model = 0;
  std::string first, last;
  float x = 0, y = 0, z = 0;
  long long when = 0, seen = 0; // when it happened; when they last greeted you
  bool deserved = false;        // they'd run from you or fought you
  int times = 0;                // how often they've come at you over it
  std::string about;            // the one it happened to (kin)
  bool aboutMale = true;
};

// Their own for good: how hot they run, 0..99 (from the name, so it needs no room in the file; family's first name is only
// known once they've been there).
inline int temper(const Resident& r)
{
  uint32_t h = 2166136261u;
  for (const std::string& s : {kin(r.kind) ? std::string() : r.first, r.last, r.about})
    for (char c : s)
      h = (h ^ uint8_t(c)) * 16777619u;
  h ^= h >> 15;
  return int(h % 100);
}

// "just now", "earlier today", "yesterday", "3 days ago".
inline std::string ago(long long seconds)
{
  const long long days = seconds / 86400;
  return seconds < 7200 ? "not long ago" : days < 1 ? "earlier today" : days < 2 ? "yesterday" : days < 14 ? std::to_string(days) + " days ago"
                                                                                                    : "a few weeks ago";
}

struct Cell
{
  int cx = 0, cy = 0;
  float heat = 0;
  long long when = 0; // heat was right at this time (it fades from then)
};

struct Scene
{
  float x = 0, y = 0, z = 0;
  long long when = 0;
  int visits = 0;
};

struct Town
{
  std::vector<Resident> residents;
  std::vector<Cell> cells;
  std::vector<Scene> scenes;
};

constexpr float kCell = 200.f;              // metres
constexpr float kHot = 8.f;                 // heat that makes a priority patrol area
constexpr double kHalfLife = 3 * 86400.0;   // heat halves in three days
constexpr long long kForgotten = 30 * 86400; // a resident you haven't met in this long
constexpr long long kSceneOver = 3 * 86400;
constexpr size_t kResidents = 60, kCells = 200, kScenes = 12;

inline float heatNow(const Cell& c, long long now)
{
  return c.heat * float(std::pow(0.5, double(std::max(0ll, now - c.when)) / kHalfLife));
}

inline int cellOf(float v)
{
  return int(std::floor(v / kCell));
}

// Something happened here. Returns true when this is what turned the area into a priority one.
inline bool addHeat(Town& t, float x, float y, float amount, long long now)
{
  const int cx = cellOf(x), cy = cellOf(y);
  for (Cell& c : t.cells)
    if (c.cx == cx && c.cy == cy)
    {
      const float before = heatNow(c, now);
      c.heat = std::min(40.f, before + amount);
      c.when = now;
      return before < kHot && c.heat >= kHot;
    }
  t.cells.push_back({cx, cy, amount, now});
  return amount >= kHot;
}

inline float heatAt(const Town& t, float x, float y, long long now)
{
  for (const Cell& c : t.cells)
    if (c.cx == cellOf(x) && c.cy == cellOf(y))
      return heatNow(c, now);
  return 0.f;
}

// One resident per spot and face: a later encounter replaces the earlier one.
inline void remember(Town& t, const Resident& r)
{
  for (Resident& o : t.residents)
    if (o.model == r.model && o.first == r.first && o.last == r.last && (o.about == r.about || !r.first.empty()))
    {
      if (kin(o.kind) && !kin(r.kind)) // (what you did to their family weighs more)
      {
        o.seen = r.seen;
        return;
      }
      const int times = kin(o.kind) == kin(r.kind) && !good(r.kind) ? o.times : 0;
      o = r;
      o.times = times;
      return;
    }
  t.residents.push_back(r);
}

// They're out of the way (locked up, or it has been settled): no longer someone who comes over.
inline void forget(Town& t, uint64_t model, const std::string& first, const std::string& last)
{
  t.residents.erase(std::remove_if(t.residents.begin(), t.residents.end(),
                                   [&](const Resident& r) { return r.model == model && r.first == first && r.last == last; }),
                    t.residents.end());
}

inline bool ready(const Resident& r, long long now, long long after)
{
  return now - r.when >= after && now - r.seen >= after && now - r.when < kForgotten;
}

inline bool ready(const Scene& s, long long now, long long after)
{
  return now - s.when >= after && now - s.when < kSceneOver && s.visits < 2;
}

// A shooting where one is already on file (same spot, within a day) isn't a second scene.
inline void addScene(Town& t, float x, float y, float z, long long now)
{
  for (Scene& s : t.scenes)
    if (std::fabs(s.x - x) < 60.f && std::fabs(s.y - y) < 60.f && now - s.when < 86400)
      return;
  t.scenes.push_back({x, y, z, now, 0});
}

inline void prune(Town& t, long long now)
{
  auto drop = [](auto& v, auto pred) { v.erase(std::remove_if(v.begin(), v.end(), pred), v.end()); };
  drop(t.residents, [now](const Resident& r) { return now - r.when >= kForgotten; });
  drop(t.cells, [now](const Cell& c) { return heatNow(c, now) < 0.25f; });
  drop(t.scenes, [now](const Scene& s) { return now - s.when >= kSceneOver; });
  if (t.residents.size() > kResidents)
    t.residents.erase(t.residents.begin(), t.residents.end() - long(kResidents));
  if (t.cells.size() > kCells)
    t.cells.erase(t.cells.begin(), t.cells.end() - long(kCells));
  if (t.scenes.size() > kScenes)
    t.scenes.erase(t.scenes.begin(), t.scenes.end() - long(kScenes));
}

inline std::string clean(std::string s)
{
  for (char& c : s)
    if (c == '|' || c == '\n' || c == '\r')
      c = ' ';
  return s;
}

inline std::string serialize(const Town& t)
{
  std::string out;
  char buf[320];
  for (const Resident& r : t.residents)
  {
    snprintf(buf, sizeof(buf), "M|%d|%llu|%s|%s|%.1f|%.1f|%.1f|%lld|%lld|%d|%d|%s|%d\n", int(r.kind), (unsigned long long)r.model,
             clean(r.first).substr(0, 40).c_str(), clean(r.last).substr(0, 40).c_str(), r.x, r.y, r.z, r.when, r.seen,
             r.deserved ? 1 : 0, r.times, clean(r.about).substr(0, 40).c_str(), r.aboutMale ? 1 : 0);
    out += buf;
  }
  for (const Cell& c : t.cells)
  {
    snprintf(buf, sizeof(buf), "H|%d|%d|%.3f|%lld\n", c.cx, c.cy, c.heat, c.when);
    out += buf;
  }
  for (const Scene& s : t.scenes)
  {
    snprintf(buf, sizeof(buf), "S|%.1f|%.1f|%.1f|%lld|%d\n", s.x, s.y, s.z, s.when, s.visits);
    out += buf;
  }
  return out;
}

inline Town parse(const std::string& text)
{
  Town t;
  for (size_t at = 0; at < text.size();)
  {
    size_t end = text.find('\n', at);
    if (end == std::string::npos)
      end = text.size();
    std::vector<std::string> f;
    for (size_t i = at; i <= end;)
    {
      size_t bar = text.find('|', i);
      if (bar == std::string::npos || bar > end)
        bar = end;
      f.push_back(text.substr(i, bar - i));
      i = bar + 1;
    }
    at = end + 1;
    auto num = [&f](size_t i) { return std::strtoll(f[i].c_str(), nullptr, 10); };
    auto real = [&f](size_t i) { return float(std::atof(f[i].c_str())); };
    if (f[0] == "M" && (f.size() == 10 || f.size() == 14)) // (10: written before 0.9.11)
    {
      Resident r;
      r.kind = Memory(std::max(0ll, std::min((long long)kMemories - 1, num(1))));
      r.model = std::strtoull(f[2].c_str(), nullptr, 10);
      r.first = f[3], r.last = f[4];
      r.x = real(5), r.y = real(6), r.z = real(7), r.when = num(8), r.seen = num(9);
      if (f.size() == 14)
        r.deserved = num(10) != 0, r.times = int(std::max(0ll, std::min(99ll, num(11)))), r.about = f[12], r.aboutMale = num(13) != 0;
      t.residents.push_back(r);
    }
    else if (f[0] == "H" && f.size() == 5)
      t.cells.push_back({int(num(1)), int(num(2)), real(3), num(4)});
    else if (f[0] == "S" && f.size() == 6)
      t.scenes.push_back({real(1), real(2), real(3), num(4), int(num(5))});
  }
  return t;
}
} // namespace townrules
