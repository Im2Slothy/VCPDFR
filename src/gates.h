#pragma once

#include "doorlist.h"
#include "game.h"

// The gates of a police station open for your police car (gates.cpp).

namespace gates
{
extern bool enabled; // [Settings] Station gates
void tick(double now);
void clear();
void saveSettings();
void reload();
// The doors the game has round a place (none on a build whose list isn't known).
std::vector<doorlist::Door> doorsAround(Vector3 at, float within);
} // namespace gates
