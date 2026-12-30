// The breathalyzer on your screen, and you take the sample (breath.cpp).
#pragma once

#include "game.h"

namespace breath
{
// It's in your hand, for WHO. ALONE: there's no scene played with it (sobriety.cpp), so they blow by themselves.
void open(const Ped& who, bool alone);
void blow();                 // they begin to blow
bool again();                // the sample was no good: they have to blow once more
bool on(const Ped& who);     // it's up for them
bool ready(const Ped& who);  // it has its number
void reveal(const Ped& who); // only the number, without the rest of it
void close();
void tick(double now);
void draw(double now);
} // namespace breath
