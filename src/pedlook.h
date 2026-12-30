#pragma once

// What a person looks like in words, for whoever has to find them: "white man in his 30s, red tank top, black shorts"
// (pedlook.cpp). Read off the person themselves, so it's true of the one you'll meet.

#include "game.h"

#include <cstdint>
#include <string>

namespace pedlook
{
// Their clothes can be read (someone made a moment ago isn't dressed yet), or never will be here: no use waiting.
bool ready(const Ped& p);
std::string who(const Ped& p);   // "white man in his 30s"
std::string brief(const Ped& p); // for the radio: who, what stands out, top and bottoms
std::string full(const Ped& p);  // everything: hair, beard, hat, glasses, clothes, shoes, bag
// An age for their ID that goes with their face. AGE is the one rolled for them; the same answer every time.
int fitAge(const Ped& p, int age);

// All they wear, kept by the game until it closes, to dress them the same when they turn up again. 0 when it can't.
uint32_t keepOutfit(const Ped& p);
bool wearOutfit(const Ped& p, uint32_t outfit); // waits up to 5 s: only from a job in the background
void dropOutfit(uint32_t& outfit);

// vcpdfr.ini search_areas: a circle to search on the map, not a mark on the wanted person themselves.
bool searchAreas();
} // namespace pedlook
