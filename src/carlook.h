#pragma once

// What a car looks like in words, for whoever has to find it: "White Buffalo" (carlook.cpp).

#include "game.h"

#include <string>

namespace carlook
{
// The game's name for it ("Buffalo"), without a make: the game keeps those apart. "" when it has none.
std::string name(const Vehicle& v);
// A car, truck, bus or motorcycle: something you can pull over. Not a trailer, boat, train, aircraft, bicycle or machine.
bool road(const Vehicle& v);
// Colour and name; only the name when its paint can't be read here, "" when there's neither.
std::string describe(const Vehicle& v);
} // namespace carlook
