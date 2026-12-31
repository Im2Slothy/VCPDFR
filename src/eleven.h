#pragma once
// ElevenLabs voices for the dispatcher and for people (optional): set elevenlabs_key in vcpdfr.ini. Lines are
// turned into speech by ElevenLabs' text-to-speech API, kept on disk (vcpdfr\voices) so a line said again
// costs nothing, and the Windows voices take over whenever ElevenLabs can't answer.

#include "core.h"

#include <string>
#include <vector>

namespace eleven
{
// Reads elevenlabs_key, elevenlabs_model, elevenlabs_dispatcher_voice, elevenlabs_male_voices,
// elevenlabs_female_voices, elevenlabs_library and elevenlabs (0 turns it off with a key set) from vcpdfr.ini.
void load(const core::Ini& ini);
// There's a key and it's switched on. (Lines said before are on the disk: they can be heard even while enabled() is FALSE.)
bool known();
// FALSE too while it rests after three failures in a row (5 minutes; 30 after a wrong key or no credits).
bool enabled();
// Another try now (the player switched the voice on again).
void retry();
// Worker threads only (they wait on the network). 22,050 Hz mono samples, -1..1; empty when it failed.
// mood: how it's said (only the models that take direction, v3 and later, do anything with it).
enum class Mood
{
  Plain,
  Radio, // the dispatcher: routine
  Nervous,
  Angry,
  Shouting,
  Drunk,
  Urgent,  // the dispatcher, when it matters
  Officer, // on the radio: routine
  Hurried, // on the radio, in the thick of it
  Mine     // you: steady, whatever happens
};
std::vector<float> speak(const std::string& text, const std::string& voiceId, Mood mood = Mood::Plain);
// TRUE: ElevenLabs refused that voice (it's gone, or not in the account's plan). Ask for one again: it'll be another.
bool lost(const std::string& voiceId);
// An American voice for a person of that age (the same one for the same seed), or for the dispatcher: real people's from
// ElevenLabs' library, or the account's own where the library can't be used. Voices named in vcpdfr.ini come first.
// Worker threads only: the first call may read your account's voices.
// met: somebody on the street. They keep the voice they got, and nobody new gets one you've heard lately.
std::string voiceFor(uint64_t seed, bool male, int age = 40, bool met = false);
// Worker threads only, once at start: has each of the library's voices speak once, so none keeps you waiting later.
void wake(const volatile long& stop);
std::string dispatcherVoice();
// Yours: elevenlabs_my_voice, else one that nobody else has.
std::string officerVoice(bool male);
// Worker threads only, once at start: past voice_cache_mb (300; 0 no limit) the saved lines not heard for longest go.
void prune();
}
