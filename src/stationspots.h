#pragma once

// Where the officer and the car stand on the start of shift screen, picked by hand for each station (stationspots.cpp).

#include "spotrules.h"

namespace stationspots
{
// The spots of that station (its full name). Not set: nobody picked one, the screen finds a place there by itself.
const spotrules::Spots& of(const std::string& station);
void openPage(); // Settings > Station spots: go to each station and save them
void reload();
} // namespace stationspots
