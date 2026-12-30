#pragma once
// Talking in your own words (optional): what you say to somebody goes to Google's Gemini as sound, and what comes back is
// what you said, what they say, and which order or question it was. Your own key, from Google AI Studio: gemini_key in
// vcpdfr.ini (Settings can take it from the clipboard). Free within Google's daily limit; past it, and whenever Gemini
// can't answer, everything works as it does without it.
#include "core.h"
#include "geminirules.h"

#include <functional>

namespace gemini
{
void load();
bool known(); // there's a key
bool on();    // ... it's switched on, and Gemini has answers left
void enable(bool yes);
bool enabled();
std::string state(); // for Settings: "On", "Off", "No key", "Resting"...
bool keyFromClipboard();

// The microphone, from the moment you press the key. device: its name (Windows' default when there's no such one).
void record(const std::string& device);
void cancel();
// Done talking: ask it with what was recorded (ask.pcm is filled in here). then(nullptr) when nothing came of it. It runs on
// the script thread. FALSE: there was nothing to send, then() isn't called.
bool send(geminirules::Ask ask, std::function<void(const geminirules::Answer*)> then);
bool waiting(); // for an answer

void tick();
void shutdown(bool wait);
} // namespace gemini
