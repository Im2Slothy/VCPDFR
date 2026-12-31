#pragma once

// Reads sound files into tones: WAV, MP3, OGG Vorbis, FLAC, and the .awc packs FiveM sirens come in. No game and no
// Windows in here.

#include <cstdint>
#include <string>
#include <vector>

namespace decode
{
struct Sound
{
  std::string name;           // what to call it, from the file's name or the pack's
  std::vector<float> samples; // mono, at synth::kRate
};

// Every sound in FILE. Empty, with WHY, when there is none it can read. What a file is shows in its bytes: its
// extension may be wrong.
std::vector<Sound> read(const std::string& file, const std::vector<uint8_t>& bytes, std::string* why);
// A file VCLS looks at, by its extension.
bool known(const std::string& file);
// "02_wail-long.wav": "Wail long". A number GTA V has for one of its sirens becomes that siren's name.
std::string nameFrom(const std::string& file);
// The number a file's name starts with, to put files in order by it; a large one for none.
int orderOf(const std::string& file);

// Mono samples at RATE to synth::kRate.
std::vector<float> resample(const std::vector<float>& mono, double rate);
// Interleaved samples to mono at synth::kRate.
std::vector<float> toMono(const std::vector<float>& mixed, unsigned channels, double rate);

// decoders.cpp: the other people's decoders. Interleaved; stops after LONGEST seconds. FALSE: can't be read.
constexpr double kLongest = 120.0;
struct Pcm
{
  std::vector<float> samples;
  unsigned channels = 0, rate = 0;
  bool cut = false; // there was more
};
bool mp3(const std::vector<uint8_t>& b, Pcm* out);
bool flac(const std::vector<uint8_t>& b, Pcm* out);
bool vorbis(const std::vector<uint8_t>& b, Pcm* out);
}
