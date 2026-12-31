#include "decode.h"
#include "synth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace decode
{
namespace
{
std::string lower(std::string s)
{
  for (char& c : s)
    if (c >= 'A' && c <= 'Z')
      c = char(c + 32);
  return s;
}

std::string baseOf(const std::string& file)
{
  const size_t slash = file.find_last_of("/\\");
  std::string s = slash == std::string::npos ? file : file.substr(slash + 1);
  const size_t dot = s.find_last_of('.');
  return dot == std::string::npos || dot == 0 ? s : s.substr(0, dot);
}

uint32_t joaat(const std::string& s)
{
  uint32_t h = 0;
  for (char c : lower(s))
  {
    h += uint8_t(c);
    h += h << 10;
    h ^= h >> 6;
  }
  h += h << 3;
  h ^= h >> 11;
  return h + (h << 15);
}

// GTA V's own siren sounds, as siren packs name them (or only number them), with Luxart's names for them.
struct Known
{
  const char *id, *name;
};
const Known kKnown[] = {{"SIREN_PA20A_WAIL", "Wail"},
                        {"SIREN_2", "Yelp"},
                        {"POLICE_WARNING", "Priority"},
                        {"AIRHORN_EQD", "Air horn"},
                        {"AMBULANCE_WARNING", "Powercall"},
                        {"FIRE_TRUCK_HORN", "Fire horn"},
                        {"SIREN_FIRETRUCK_WAIL_01", "Fire wail"},
                        {"SIREN_FIRETRUCK_QUICK_01", "Fire yelp"},
                        {"SIREN_WAIL_01", "Wail 1"},
                        {"SIREN_WAIL_02", "Wail 2"},
                        {"SIREN_WAIL_03", "Wail 3"},
                        {"SIREN_WAIL_04", "Wail 4"},
                        {"SIREN_QUICK_01", "Yelp 1"},
                        {"SIREN_QUICK_02", "Yelp 2"},
                        {"SIREN_QUICK_03", "Yelp 3"},
                        {"SIREN_QUICK_04", "Yelp 4"}};
// What makers of packs call their tones.
const char* const kWords[] = {"wail",  "yelp",    "priority", "pierce",  "piercer", "phaser",    "hilo",   "hi_lo",  "warning",
                              "horn",  "airhorn", "air_horn", "bullhorn", "manual", "powercall", "howler", "rumbler", "siren",
                              "wail1", "wail2",   "yelp1",    "yelp2",   "chirp",   "stutter",   "warble", "aux"};

constexpr uint32_t kStream = 0x1FFFFFFF; // a pack keeps 29 bits of the name's hash

const char* gameName(uint32_t hash)
{
  for (const Known& k : kKnown)
    if ((joaat(k.id) & kStream) == (hash & kStream))
      return k.name;
  return nullptr;
}

std::string tidy(std::string s)
{
  for (char& c : s)
    if (c == '_' || c == '-')
      c = ' ';
  std::string out;
  for (char c : s)
    if (uint8_t(c) >= 32 && (c != ' ' || (!out.empty() && out.back() != ' ')))
      out += c;
  while (!out.empty() && out.back() == ' ')
    out.pop_back();
  // All capitals read as shouting.
  if (std::none_of(out.begin(), out.end(), [](char c) { return c >= 'a' && c <= 'z'; }))
    out = lower(out);
  if (!out.empty() && out[0] >= 'a' && out[0] <= 'z')
    out[0] = char(out[0] - 32);
  if (out.size() > 24)
  {
    out.resize(24);
    while (!out.empty() && (uint8_t(out.back()) & 0xC0) == 0x80)
      out.pop_back(); // not in the middle of a letter
    if (!out.empty() && uint8_t(out.back()) >= 0xC0)
      out.pop_back();
  }
  return out;
}

// ---- .awc: GTA V's audio pack ----
struct Reader
{
  const std::vector<uint8_t>& b;
  bool has(size_t at, size_t n) const { return at <= b.size() && n <= b.size() - at; }
  uint32_t u16(size_t at) const { return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8; }
  uint32_t u32(size_t at) const { return u16(at) | u16(at + 2) << 16; }
  uint64_t u64(size_t at) const { return u32(at) | uint64_t(u32(at + 4)) << 32; }
};

// IMA ADPCM in blocks of 2048 bytes: a step index, a first sample, then two samples a byte.
std::vector<float> adpcm(const uint8_t* d, size_t size, size_t samples)
{
  static const int kStep[89] = {
      7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
      31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
      130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
      544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
      2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
      9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
  static const int kIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  std::vector<float> out;
  int value = 0, index = 0;
  auto nibble = [&](int n) {
    const int step = kStep[index];
    int diff = step >> 3;
    if (n & 4)
      diff += step;
    if (n & 2)
      diff += step >> 1;
    if (n & 1)
      diff += step >> 2;
    value = std::max(-32768, std::min(32767, n & 8 ? value - diff : value + diff));
    index = std::max(0, std::min(88, index + kIndex[n & 7]));
    if (out.size() < samples)
      out.push_back(float(value) / 32768.f);
  };
  for (size_t at = 0; at < size && out.size() < samples; ++at)
  {
    if (at % 2048 == 0)
    {
      if (size - at < 4)
        break;
      index = std::min<int>(88, d[at]);
      value = int16_t(uint16_t(d[at + 2] | d[at + 3] << 8));
      at += 3;
      continue;
    }
    nibble(d[at] & 15), nibble(d[at] >> 4);
  }
  return out;
}

std::vector<Sound> awc(const std::string& base, const std::vector<uint8_t>& bytes, std::string* why)
{
  constexpr uint32_t kIndexed = 1, kLocked = 2 | 8; // in the flags
  constexpr uint32_t kData = 0x55, kFormat = 0xFA;
  constexpr size_t kMany = 24; // more streams than this is a whole game's file: only the sirens in it
  const Reader r{bytes};
  std::vector<Sound> out;
  auto fail = [&](const char* text) { return *why = text, out; };
  if (!r.has(0, 16))
    return fail("too short");
  const uint32_t flags = r.u32(4) >> 16, count = r.u32(8);
  if (flags & kLocked)
    return fail("it is encrypted");
  if (!count || count > 4096)
    return fail("no sound in it that can be read");
  size_t info = 16 + (flags & kIndexed ? size_t(count) * 2 : 0);
  size_t tag = info + size_t(count) * 4;
  size_t unread = 0;
  const std::string lead = lower(base) + "_";
  for (uint32_t i = 0; i < count; ++i, info += 4)
  {
    if (!r.has(info, 4))
      return fail("it is cut short");
    const uint32_t id = r.u32(info) & kStream, tags = r.u32(info) >> 29;
    if (!r.has(tag, size_t(tags) * 8))
      return fail("it is cut short");
    size_t data = 0, size = 0, format = 0;
    for (uint32_t t = 0; t < tags; ++t, tag += 8)
    {
      const uint64_t v = r.u64(tag);
      const uint32_t type = uint32_t(v >> 56);
      const size_t len = size_t(v >> 28) & 0xFFFFFFF, from = size_t(v) & 0xFFFFFFF;
      if (type == kData)
        data = from, size = len;
      else if (type == kFormat && len >= 20 && r.has(from, 20))
        format = from;
    }
    const char* known = gameName(id);
    if (count > kMany && !known)
      continue;
    if (!format || !size || !r.has(data, size))
    {
      ++unread;
      continue;
    }
    const size_t samples = r.u32(format);
    const uint32_t rate = r.u16(format + 8), codec = bytes[format + 19];
    if (rate < 4000 || samples < 32 || double(samples) > kLongest * rate || (codec != 0 && codec != 4))
    {
      ++unread;
      continue;
    }
    std::vector<float> wave;
    if (codec == 4)
      wave = adpcm(&bytes[data], size, samples);
    else
      for (size_t k = 0; k < std::min(samples, size / 2); ++k)
        wave.push_back(float(int16_t(uint16_t(r.u16(data + k * 2)))) / 32768.f);
    Sound s;
    if (known)
      s.name = known;
    for (const char* w : kWords)
      if (s.name.empty() && ((joaat(w) & kStream) == id || (joaat(lead + w) & kStream) == id))
        s.name = tidy(w);
    if (s.name.empty())
      s.name = tidy(base) + " " + std::to_string(out.size() + 1);
    s.samples = resample(wave, rate);
    if (s.samples.size() >= 32)
      out.push_back(std::move(s));
  }
  if (out.empty())
    return fail(unread ? "its sounds are packed in a way VCLS can't read" : "no sirens in it");
  return out;
}

// A seam that jumps clicks once a round: the two ends are led to silence over 2 ms. A loop made to fit stays as it is.
void mendSeam(std::vector<float>* s)
{
  const size_t n = std::min<size_t>(96, s->size() / 4);
  if (!n || std::fabs(s->front() - s->back()) < 0.15f)
    return;
  for (size_t i = 0; i < n; ++i)
  {
    const float k = float(i) / float(n);
    (*s)[i] *= k;
    (*s)[s->size() - 1 - i] *= k;
  }
}
}

std::vector<float> resample(const std::vector<float>& mono, double rate)
{
  if (rate == double(synth::kRate) || mono.empty())
    return mono;
  std::vector<float> out(std::max<size_t>(1, size_t(double(mono.size()) * synth::kRate / rate)));
  for (size_t i = 0; i < out.size(); ++i)
  {
    const double at = double(i) * rate / synth::kRate;
    const size_t a = std::min(size_t(at), mono.size() - 1), b = (a + 1) % mono.size(); // it loops
    const float t = float(at - double(a));
    out[i] = mono[a] + (mono[b] - mono[a]) * t;
  }
  return out;
}

std::vector<float> toMono(const std::vector<float>& mixed, unsigned channels, double rate)
{
  std::vector<float> mono(channels ? mixed.size() / channels : 0);
  for (size_t i = 0; i < mono.size(); ++i)
  {
    float sum = 0.f;
    for (unsigned c = 0; c < channels; ++c)
    {
      const float v = mixed[i * channels + c];
      sum += std::isfinite(v) ? v : 0.f;
    }
    mono[i] = std::max(-1.f, std::min(1.f, sum / float(channels)));
  }
  return resample(mono, rate);
}

bool known(const std::string& file)
{
  const std::string f = lower(file);
  for (const char* e : {".wav", ".mp3", ".ogg", ".flac", ".awc"})
  {
    const size_t n = std::strlen(e);
    if (f.size() > n && f.compare(f.size() - n, n, e) == 0)
      return true;
  }
  return false;
}

int orderOf(const std::string& file)
{
  const std::string s = baseOf(file);
  if (s.compare(0, 2, "0x") == 0 || s.compare(0, 2, "0X") == 0)
    return 1 << 30;
  int n = 0;
  size_t i = 0;
  for (; i < s.size() && i < 6 && s[i] >= '0' && s[i] <= '9'; ++i)
    n = n * 10 + (s[i] - '0');
  return i ? n : 1 << 30;
}

std::string nameFrom(const std::string& file)
{
  const std::string s = baseOf(file);
  if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') &&
      s.find_first_not_of("0123456789abcdefABCDEF", 2) == std::string::npos)
    if (const char* n = gameName(uint32_t(std::strtoul(s.c_str(), nullptr, 16))))
      return n;
  if (const char* n = gameName(joaat(s)))
    return n;
  size_t at = 0;
  while (at < s.size() && s[at] >= '0' && s[at] <= '9')
    ++at;
  const size_t digits = at;
  while (at < s.size() && (s[at] == ' ' || s[at] == '_' || s[at] == '-' || s[at] == '.' || s[at] == ')'))
    ++at;
  // "01 wail" loses its number; "911" and "3tone" keep theirs.
  const std::string rest = digits && at > digits && at < s.size() ? s.substr(at) : s;
  if (rest != s)
    if (const char* n = gameName(joaat(rest)))
      return n;
  const std::string name = tidy(rest);
  return name.empty() ? "Siren" : name;
}

std::vector<Sound> read(const std::string& file, const std::vector<uint8_t>& b, std::string* why)
{
  std::vector<Sound> out;
  auto starts = [&](const char* m) { return b.size() >= 4 && std::memcmp(b.data(), m, 4) == 0; };
  if (starts("ADAT"))
    out = awc(baseOf(file), b, why);
  else if (starts("RIFF"))
  {
    std::vector<float> s = synth::readWav(b, why);
    if (!s.empty())
      out.push_back({nameFrom(file), std::move(s)});
  }
  else
  {
    Pcm p;
    bool ok = false;
    if (starts("OggS"))
      ok = vorbis(b, &p);
    else if (starts("fLaC"))
      ok = flac(b, &p);
    else if (b.size() > 4 && (std::memcmp(b.data(), "ID3", 3) == 0 || (b[0] == 0xFF && (b[1] & 0xE0) == 0xE0)))
      ok = mp3(b, &p);
    else
      return *why = "not a WAV, MP3, OGG, FLAC or AWC file", out;
    if (!ok)
      return *why = starts("OggS") ? "no OGG Vorbis in it (Opus can't be read)" : "it is damaged or empty", out;
    if (p.cut)
      return *why = "longer than two minutes", out;
    out.push_back({nameFrom(file), toMono(p.samples, p.channels, p.rate)});
    if (out[0].samples.size() < 32)
      return *why = "too short", std::vector<Sound>{};
  }
  for (Sound& s : out)
    mendSeam(&s.samples);
  return out;
}
}
