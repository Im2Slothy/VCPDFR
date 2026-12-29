// The rank a department's marked cars take in career mode (career.cpp, tested by itself: nothing of the game in here).
//
// Each model has a rank; whichever of a department's cars takes the lowest one is open from the first day, so nobody is
// left without a car.
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace carranks
{
// 0 Probationary Officer, 1 Officer, 2 Senior Officer, 3 Corporal, 4 Sergeant, 5 Lieutenant, 6 Captain.
inline int of(const std::string& name)
{
  struct Row
  {
    const char* model;
    int rank;
  };
  static const Row kRows[] = {{"Stanier", 0}, {"Montagne", 1}, {"Lowline", 1},  {"Granger", 2}, {"Bison", 2}, {"Landstalker", 2},
                              {"Buffalo", 3}, {"Gauntlet", 4}, {"Blast", 4},    {"Riot", 5}};
  for (const Row& r : kRows)
    if (name.find(r.model) != std::string::npos)
      return r.rank;
  return 0;
}

// For each of a department's cars, by name.
inline std::vector<int> needed(const std::vector<std::string>& names)
{
  std::vector<int> out;
  for (const std::string& n : names)
    out.push_back(of(n));
  if (out.empty())
    return out;
  const int least = *std::min_element(out.begin(), out.end());
  for (int& r : out)
    if (r == least)
      r = 0;
  return out;
}
} // namespace carranks
