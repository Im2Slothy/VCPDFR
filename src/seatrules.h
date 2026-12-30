#pragma once

// Which car a prisoner is put in: the police car you're standing next to, and only one with a real back seat. No game
// calls here, so it can be tested outside the game.

#include <vector>

namespace seatrules
{
constexpr float kBeside = 5.f;   // metres from you to its bodywork: next to you
constexpr float kReach = 25.f;   // and from the prisoner: they can walk there

struct Car
{
  bool police = false;
  bool driven = false;       // somebody else is at the wheel: it may drive off
  int seats = -1;            // besides the driver's; -1: the game can't say
  bool free1 = true, free2 = true; // the two back seats (the game calls a seat that isn't there free)
  float fromYou = 0.f, fromThem = 0.f;
};

// The back seats are 1 and 2 (0 is beside the driver). FREE: what the game says of that seat.
inline bool realSeat(int seats, int seat) { return (seat == 1 || seat == 2) && (seats < 0 || seat < seats); }

inline int backSeat(const Car& c)
{
  return realSeat(c.seats, 1) && c.free1 ? 1 : realSeat(c.seats, 2) && c.free2 ? 2 : -2;
}

// Its place in ALL, or -1. FULL: there is a police car beside you, but no back seat free in it.
inline int choose(const std::vector<Car>& all, bool* full)
{
  int best = -1;
  bool none = false;
  for (int i = 0; i < int(all.size()); ++i)
  {
    const Car& c = all[size_t(i)];
    if (!c.police || c.driven || c.fromYou > kBeside || c.fromThem > kReach)
      continue;
    if (backSeat(c) < 0)
      none = true;
    else if (best < 0 || c.fromYou < all[size_t(best)].fromYou)
      best = i;
  }
  if (full)
    *full = best < 0 && none;
  return best;
}
} // namespace seatrules
