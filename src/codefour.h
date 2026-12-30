// Four fingers up to Air One: code 4, they can go home (codefour.cpp, fourrules.h).
#pragma once

#include "core.h"
#include "game.h"

#include <string>

namespace codefour
{
bool enabled();
// Whether the crew could see it now. WHY: what's in the way, for the screen.
bool can(std::string* why = nullptr);
bool sign();                 // now, because you said so (FALSE: it can't be seen now)
bool on();                   // it's going on
bool waits();                // Air One doesn't go home by itself yet: it's over, and you'll show them in a moment
std::string hudLine();
bool busy(const Ped& who);   // your arm is up
bool hover(Vector3* off);    // where Air One should hang so you see each other (from you, the map's axes)
void tick(double now);
void clear();
void reload();
} // namespace codefour
