#pragma once
// Natural voices made on this PC, free and without the internet: Piper (its own small program, vcpdfr\piper) with a pack of
// 904 American speakers. It runs on the processor, never the graphics card, one line at a time on one thread. Without the
// folder, or with natural_voices = 0 in vcpdfr.ini, everything goes on as before (ElevenLabs or the Windows voices).

#include "core.h"

#include <string>
#include <vector>

namespace piper
{
void load(const core::Ini& ini);
// It's there and switched on (and hasn't failed three times in a row).
bool on();
// Another try now (the player switched the voice on again).
void retry();
// Who says it. Everybody on the street has a voice of their own, the same one each time.
enum class Who
{
  Person,
  Dispatcher,
  You
};
// Worker threads only. 22,050 Hz mono samples, -1..1; empty when it failed, or STOP was set. Said before: from the disk.
std::vector<float> speak(const std::string& text, Who who, uint64_t seed, bool male, const volatile long& stop);
// Worker threads only, once at start: the program is up and its first line made, so the first real one isn't late.
void wake(const volatile long& stop);
// Ends the program. Never waits, so it's safe while the plugin unloads.
void quit();
}
