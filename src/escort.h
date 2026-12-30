// Someone in cuffs held by the arm and walked along (escort.cpp, holding.h): the officer's left hand is round their upper
// arm, they walk half a step ahead and go wherever the officer goes. For you, for backup and for the transport officer.
#pragma once

#include "core.h"
#include "game.h"

namespace escort
{
// OFFICER takes PRISONER by the arm, from at most a few steps off. FALSE: it can't be done here (the log says why): walk
// them the plain way.
bool take(const Ped& officer, const Ped& prisoner);
void letGo(const Ped& prisoner, const char* why = "let go"); // they stand where they are
bool held(const Ped& prisoner);
bool settled(const Ped& prisoner); // the hand is on the arm: off you go
bool busy(const Ped& officer); // has someone by the arm
Ped by(const Ped& prisoner);
void tick(double now);
void clear();
void reload();
} // namespace escort
