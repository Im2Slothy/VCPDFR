#pragma once

// Which unit one press of the radio button sends for in a chase: plain numbers, no game calls (tests in third-eye/tests).

namespace chaserules
{
enum class Next
{
  Cars, // patrol cars join the chase
  Air,  // the helicopter
  None  // everything that may come is out: the button opens the radio page, as it does outside a chase
};

// WITH: police units with you or on the way. FREE: how many more may come. AIR: you may call the helicopter (your rank),
// and AIROUT: it's up or on its way.
inline Next next(int with, int free, bool air, bool airOut)
{
  if (with <= 0 && free > 0)
    return Next::Cars; // somebody beside you first
  if (air && !airOut)
    return Next::Air;
  return free > 0 ? Next::Cars : Next::None;
}
} // namespace chaserules
