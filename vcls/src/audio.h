#pragma once

// The mixer on its own thread, out through Windows' default sound device.

#include "mixer.h"

#include <string>

namespace audio
{
void start();
void stop(); // tells the thread to end, never waits for it
// Once a frame: without it for a while (the pause menu, a loading screen) everything fades out.
void alive();
void tone(int car, mix::Slot slot, const synth::ToneRef& t);
void place(int car, const mix::Place& p, bool atOnce);
void click(synth::Click c, int style, float volume);
void volume(float sirens);
std::string problem(); // "" when the sound works
}
