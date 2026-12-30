#pragma once

// People sent somewhere on foot stay on foot. The game's own "go there by any means" takes that literally: an officer whose
// patrol car stood 80 m off got into the nearest car to go there, and that was yours. Whoever is sent off (game::moveTo) is
// watched until they're there: the moment they reach for a car they're stopped, and walk the rest in short legs, each too
// short for a car to be worth it.

#include "game.h"

namespace onfoot
{
bool go(const Ped& p, Vector3 at, float pace); // FALSE: it can't be done here (no such task, or they keep going for cars)
void forget(const Ped& p);                     // they've been told something else since
bool gettingIn(const Ped& p);                  // reaching for a car this moment
void tick(double now);
void clear();
} // namespace onfoot
