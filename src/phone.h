#pragma once

// A cell phone in somebody's hand, with the game's own clips (phone.cpp): taken out, held up to film with, looked at, held to
// the ear, put away. They can walk with it.

#include "game.h"

namespace phone
{
enum class Use
{
  None, // put away
  Film,
  Read, // looking down at the screen
  Call
};
void use(const Ped& p, Use u); // from now on (the same again: nothing happens)
bool out(const Ped& p);        // it's in their hand, and to be seen
void drop(const Ped& p);       // gone at once: they've fallen, or somebody took it
void tick(double now);
void clear();
} // namespace phone
