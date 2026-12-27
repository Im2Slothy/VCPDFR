// What an officer does with their hands on someone, as the game animates it: the arrest (on their feet, on the ground, or
// a runner brought down), the cuffs coming off, the pat down (arrestscene.cpp). For you, for backup, for your partner and
// for the tactical team alike.
#pragma once

#include "core.h"
#include "game.h"

namespace arrestscene
{
enum class State
{
  None,
  Busy,
  Done,  // it was done: the cuffs are on (or off), they've been searched
  Failed // broken off before that
};

// OFFICER walks the last steps up to SUSPECT and cuffs them, on their feet or where they lie. SETTLE: seconds they get
// first (to get up off their knees). FALSE: it can't be played here (the log says why): do it without.
bool start(const Ped& officer, const Ped& suspect, double settle = 0);
// OFFICER takes the cuffs off SUSPECT, or pats them down.
bool release(const Ped& officer, const Ped& suspect);
bool search(const Ped& officer, const Ped& suspect);
// OFFICER brings a runner down, now, and cuffs them there. FALSE: too far off or not facing them, or a car is in the way.
bool tackle(const Ped& officer, const Ped& runner);
bool canTackle(const Ped& officer, const Ped& runner);
// Someone may be tackled any moment: the clips are kept in memory for the next seconds.
void standBy();

State state(const Ped& suspect);                         // (Done and Failed are remembered for a few seconds)
bool busy(const Ped& who);                               // one of the two in it
bool arresting(const Ped& officer, const Ped& suspect);  // these two, and it's an arrest
void cancel(const Ped& who);
void tick(double now);
void clear();
void reload();
} // namespace arrestscene
