// Air One's searchlight (airlight.cpp, lamprules.h): the game's own lamp under the helicopter, on the suspect in a pursuit.
#pragma once

#include "game.h"

namespace airlight
{
void fit(const Vehicle& heli); // the lamp goes on a helicopter just made
// Every frame while it's up. RUNNER: who it is after (none: nobody). SEARCHING: nobody knows where they are, they were last
// seen at SEEN.
void tick(const Vehicle& heli, const Ped& pilot, const Ped& runner, bool searching, Vector3 seen, double now);
void off(); // the helicopter leaves
// Four fingers up (codefour.cpp): the lamp goes onto WHO for the next SECONDS; once it's SEEN it answers, twice off and on.
void hail(const Ped& who, double seconds);
void seen();
void reload();
} // namespace airlight
