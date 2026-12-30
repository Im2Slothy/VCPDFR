#pragma once

#include "game.h"

#include <vector>

// The voices of people who talk to you, heard from where they stand (outside.cpp; streetvoice.h does the sound).
namespace outside
{
extern bool enabled; // vcpdfr.ini voices_outside; off: the plain recording in both ears

// Script thread: somebody starts a line (you: it's yours), and every frame until it's over.
void start(const Ped& who, bool you);
void tick();

// Voice thread. The words as said to somebody over there (or beside you in the car) instead of to a microphone.
void shape(std::vector<float>& words);
// Plays them from there, till the end or until *stop is set. FALSE: no stereo sound here.
bool play(std::vector<float> words, float gain, const volatile long* stop);
} // namespace outside
