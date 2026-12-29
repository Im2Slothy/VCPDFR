#pragma once

// Putting prisoners in a patrol car: which officer takes whom and to which door, who rides in which car, and whether the car
// is brought to them first. Plain logic with no game calls (the game's side of it is transport.cpp).

#include <algorithm>
#include <cmath>
#include <vector>

namespace crewload
{
constexpr int kPerCar = 2;           // the back seat holds two
constexpr float kFetchFrom = 30.f;   // from further off nobody is marched to the car: the driver gets it first
constexpr float kFetchSaves = 15.f;  // ...when that brings it at least this much nearer

struct Spot
{
  float x, y;
};
inline float apart(Spot a, Spot b)
{
  return std::hypot(a.x - b.x, a.y - b.y);
}

struct Pair
{
  int officer, prisoner;
};

// As many at once as there are officers, prisoners and seats for it; of all the ways to do that the one with the least
// walking (so their ways don't cross either).
inline std::vector<Pair> share(const std::vector<Spot>& officers, const std::vector<Spot>& prisoners, int seats)
{
  const size_t most = std::min({officers.size(), prisoners.size(), size_t(std::max(0, seats))});
  std::vector<Pair> best, now;
  float least = 1e30f;
  std::vector<bool> taken(prisoners.size(), false);
  auto next = [&](auto&& self, size_t o, float walked) -> void {
    if (now.size() == most)
    {
      if (walked < least)
        least = walked, best = now;
      return;
    }
    if (o >= officers.size() || officers.size() - o < most - now.size() || walked >= least)
      return;
    for (size_t p = 0; p < prisoners.size(); ++p)
      if (!taken[p])
      {
        taken[p] = true;
        now.push_back({int(o), int(p)});
        self(self, o + 1, walked + apart(officers[o], prisoners[p]));
        now.pop_back();
        taken[p] = false;
      }
    self(self, o + 1, walked);
  };
  if (most > 0)
    next(next, 0, 0.f);
  return best;
}

// Two of them at once: TRUE when the first goes to the door on the right and the second to the one on the left.
inline bool firstRight(Spot first, Spot second, Spot left, Spot right)
{
  return apart(first, right) + apart(second, left) <= apart(first, left) + apart(second, right);
}

// The car stands CARTOTHEM metres off; there's a place for it SPOTTOTHEM metres from them (below 0: none).
inline bool bringCar(float carToThem, float spotToThem)
{
  return carToThem > kFetchFrom && spotToThem >= 0.f && spotToThem + kFetchSaves < carToThem;
}

// How many cars this many prisoners need.
inline int carsFor(int prisoners)
{
  return (std::max(0, prisoners) + kPerCar - 1) / kPerCar;
}

// It has calmed down but the job goes on: how many units stay. Two officers for every two people there are to look after.
inline int unitsToKeep(int inCustody, int stillToDealWith)
{
  return std::max(1, std::min(3, carsFor(inCustody + stillToDealWith)));
}
} // namespace crewload
