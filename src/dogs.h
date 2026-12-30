// What a police dog does with its body, by the game's own clips of a big dog: sitting, its nose down, a leap at someone,
// into a car and out (dogs.cpp). For the K9 unit you call and for your own dog alike.
#pragma once

#include "core.h"
#include "game.h"

namespace dogs
{
enum class Move
{
  ToSit,
  Sit,
  Up,
  Sniff,
  Leap,
  CarIn,
  CarOut,
  CarSit,
  Count
};

bool ready();  // the clips are in memory (asked for, and kept for the next while)
// Plays one from FROM seconds in.
void play(const Ped& dog, Move m, float from = 0.f, float rate = 1.f, float in = 0.25f);
bool playing(const Ped& dog, Move m);
void stop(const Ped& dog); // whichever of them it's playing

// Called every frame it's to sit there. rise: up on its feet again; TRUE once it is.
void sit(const Ped& dog, double now);
bool sitting(const Ped& dog);
bool rise(const Ped& dog, double now);
void letGo(const Ped& dog); // at once: whatever it was playing or sitting on is over

void bark(const Ped& dog, const Entity& at);
// The dog leaps at WHO and has them on the ground: a runner gives up there, someone fighting is stopped. FALSE: they're
// in a car, or not to be brought down.
bool bringDown(const Ped& dog, const Ped& who);

void tick(double now);
void clear();
} // namespace dogs
