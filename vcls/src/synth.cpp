#include "synth.h"
#include "decode.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace synth
{
namespace
{
constexpr float kTau = 6.28318531f;

// Rounds off the corners of a hard edge so it doesn't alias (polynomial band-limited step).
float edge(float phase, float step)
{
  if (step <= 0.f)
    return 0.f;
  if (phase < step)
  {
    const float t = phase / step;
    return t + t - t * t - 1.f;
  }
  if (phase > 1.f - step)
  {
    const float t = (phase - 1.f) / step;
    return t * t + t + t + 1.f;
  }
  return 0.f;
}

float pulse(float phase, float width, float step)
{
  float second = phase + 1.f - width;
  if (second >= 1.f)
    second -= 1.f;
  return (phase < width ? 1.f : -1.f) + edge(phase, step) - edge(second, step) - (2.f * width - 1.f);
}

float saw(float phase, float step)
{
  return 2.f * phase - 1.f - edge(phase, step);
}

void advance(float& phase, float step)
{
  phase += step;
  if (phase >= 1.f)
    phase -= 1.f;
}

// A capacitor charging: how a siren's sweep really moves, quick at first and slowing towards the top.
float charge(float x)
{
  constexpr float k = 1.7f;
  static const float whole = 1.f - std::exp(-k);
  return (1.f - std::exp(-k * x)) / whole;
}

struct Cookbook
{
  float c, alpha;
  Cookbook(float hz, float q)
  {
    const float w = kTau * std::min(hz, kRate * 0.45f) / kRate;
    c = std::cos(w);
    alpha = std::sin(w) / (2.f * q);
  }
};

Biquad normal(float b0, float b1, float b2, float a0, float a1, float a2)
{
  Biquad f;
  f.b0 = b0 / a0, f.b1 = b1 / a0, f.b2 = b2 / a0, f.a1 = a1 / a0, f.a2 = a2 / a0;
  return f;
}
}

float pitchAt(const Tone& t, double seconds)
{
  switch (t.kind)
  {
  case Kind::Sweep:
  case Kind::TwoTone: {
    const double round = double(t.rise) + t.fall + t.rest;
    const float at = float(round > 0 ? std::fmod(seconds, round) : 0);
    if (at >= t.rise + t.fall && t.rest > 0.f)
      return -1.f;
    if (t.kind == Kind::TwoTone)
      return at < t.rise ? 0.f : 1.f;
    return at < t.rise ? charge(at / t.rise) : 1.f - charge(std::min(1.f, (at - t.rise) / std::max(t.fall, 1e-6f)));
  }
  case Kind::Motor:
    return 1.f - std::exp(-2.5f * float(seconds) / std::max(t.rise, 0.05f));
  default:
    return 0.5f;
  }
}

Biquad Biquad::lowPass(float hz, float q)
{
  const Cookbook k(hz, q);
  return normal((1 - k.c) / 2, 1 - k.c, (1 - k.c) / 2, 1 + k.alpha, -2 * k.c, 1 - k.alpha);
}

Biquad Biquad::highPass(float hz, float q)
{
  const Cookbook k(hz, q);
  return normal((1 + k.c) / 2, -(1 + k.c), (1 + k.c) / 2, 1 + k.alpha, -2 * k.c, 1 - k.alpha);
}

Biquad Biquad::peak(float hz, float q, float db)
{
  const Cookbook k(hz, q);
  const float a = std::pow(10.f, db / 40.f);
  return normal(1 + k.alpha * a, -2 * k.c, 1 - k.alpha * a, 1 + k.alpha / a, -2 * k.c, 1 - k.alpha / a);
}

Voice::Voice(ToneRef tone) : m_tone(std::move(tone))
{
  // The loudspeaker behind the grille: no real lows, a honk in the middle, little above 6 kHz.
  switch (m_tone->kind)
  {
  case Kind::Horn:
    m_f[0] = Biquad::highPass(150.f, 0.7f);
    m_f[1] = Biquad::peak(850.f, 0.9f, 5.f);
    m_f[2] = Biquad::lowPass(3600.f, 0.7f);
    m_filters = 3;
    break;
  case Kind::AirHorn:
    m_f[0] = Biquad::highPass(420.f, 0.8f);
    m_f[1] = Biquad::peak(900.f, 1.1f, 9.f);
    m_f[2] = Biquad::lowPass(3400.f, 0.7f);
    m_filters = 3;
    m_phase2 = 0.f; // the two notes come from one clock
    break;
  case Kind::Motor:
    m_f[0] = Biquad::highPass(120.f, 0.7f);
    m_f[1] = Biquad::lowPass(3200.f, 0.7f);
    m_filters = 2;
    break;
  case Kind::Sample:
    break;
  case Kind::Game:
    m_done = true;
    break;
  default:
    m_f[0] = Biquad::highPass(380.f, 0.8f);
    m_f[1] = Biquad::peak(1250.f, 1.1f, 5.f);
    m_f[2] = Biquad::peak(2900.f, 1.4f, 3.f);
    m_f[3] = Biquad::lowPass(5800.f, 0.7f);
    m_filters = 4;
    break;
  }
  m_sub = Biquad::lowPass(170.f, 0.8f);
}

void Voice::control()
{
  const Tone& t = *m_tone;
  const float dt = kControl / kRate;
  float target = t.lo;
  m_gateTo = 1.f;
  switch (t.kind)
  {
  case Kind::Sweep:
  case Kind::TwoTone: {
    const float p = pitchAt(t, m_time);
    m_gateTo = p < 0.f ? 0.f : 1.f;
    target = t.lo * std::pow(t.hi / t.lo, std::max(p, 0.f));
    break;
  }
  case Kind::Horn:
    target = t.lo * (1.f - 0.07f * std::exp(-float(m_age) / 0.035f)); // the note settles as the pressure comes up
    break;
  case Kind::Motor:
    if (m_releasing)
      m_spin -= m_spin * dt * 3.f / std::max(t.coast, 0.05f);
    else
      m_spin += (1.f - m_spin) * dt * 2.5f / std::max(t.rise, 0.05f);
    target = std::max(t.hi * m_spin, 20.f);
    break;
  case Kind::AirHorn:
  case Kind::Sample:
  case Kind::Game:
    break;
  }
  // A slow siren that is let go runs down to its lowest note as it fades.
  if (m_releasing && t.kind == Kind::Sweep && t.coast > 0.15f)
  {
    if (m_released == 0)
      m_freqAtRelease = m_freq;
    target = t.lo + (m_freqAtRelease - t.lo) * std::exp(-3.f * float(m_released) / t.coast);
    m_gateTo = 1.f;
  }
  if (m_age == 0)
    m_freq = target;
  m_step = (target - m_freq) / kControl;

  const double round = t.kind == Kind::Sweep || t.kind == Kind::TwoTone ? double(t.rise) + t.fall + t.rest : 0;
  m_time += dt;
  if (round > 0 && m_time >= round)
    m_time -= round;
  m_age += dt;
  if (m_releasing)
    m_released += dt;
}

float Voice::next()
{
  if (m_done)
    return 0.f;
  if (m_tick == 0)
    control();
  if (++m_tick == kControl)
    m_tick = 0;
  const Tone& t = *m_tone;
  m_freq += m_step;

  // In and out without a click. A mechanical siren fades by slowing down instead.
  if (t.kind == Kind::Motor)
  {
    m_env = m_spin * std::sqrt(m_spin);
    if (m_releasing && m_spin < 0.07f)
      m_done = true;
  }
  else if (m_releasing)
  {
    m_env -= 1.f / (std::max(t.coast, 0.005f) * kRate);
    if (m_env <= 0.f)
      m_done = true, m_env = 0.f;
  }
  else
    m_env = std::min(1.f, m_env + 1.f / ((t.kind == Kind::Horn ? 0.03f : 0.004f) * kRate));
  m_gate += (m_gateTo - m_gate) * 0.01f;

  float x = 0.f;
  const float step = m_freq / kRate;
  switch (t.kind)
  {
  case Kind::Horn: {
    const float step2 = step * t.hi / t.lo;
    x = 0.42f * saw(m_phase, step) + 0.36f * saw(m_phase2, step2) + 0.2f * pulse(m_phase, 0.3f, step);
    advance(m_phase, step);
    advance(m_phase2, step2);
    break;
  }
  case Kind::AirHorn: {
    // A siren's amplifier only knows on and off, so its two notes aren't added but switched against each other. What
    // comes of it repeats at the note both are multiples of (97 Hz for 388 and 485): the rasp of a police air horn.
    // The mix, the pulse width and the filters are fitted to the spectra of some thirty real ones.
    const float step2 = step * t.hi / t.lo, off = 2.f * t.duty - 1.f;
    const float a = pulse(m_phase, t.duty, step) + off, b = pulse(m_phase2, t.duty, step2) + off;
    x = 0.72f * (0.15f * (a + b - 2.f * off) + 0.55f * (a * b - off * off));
    advance(m_phase, step);
    advance(m_phase2, step2);
    break;
  }
  case Kind::Motor: {
    const float w = kTau * m_phase;
    x = std::tanh(1.8f * (std::sin(w) + 0.35f * std::sin(2.f * w + 0.4f) + 0.18f * std::sin(3.f * w)));
    advance(m_phase, step);
    break;
  }
  case Kind::Sample:
    if (!t.sample || t.sample->empty())
      return m_done = true, 0.f;
    x = (*t.sample)[m_pos];
    if (++m_pos >= t.sample->size())
      m_pos = 0;
    break;
  default:
    x = 0.6f * pulse(m_phase, t.duty, step);
    advance(m_phase, step);
    break;
  }
  for (int i = 0; i < m_filters; ++i)
    x = m_f[i].run(x);
  if (t.kind != Kind::Sample)
    x = 0.85f * std::tanh(1.3f * x);
  if (t.rumble > 0.f)
  {
    // Two octaves and a bit below, felt more than heard.
    x += t.rumble * 0.9f * m_sub.run(pulse(m_subPhase, 0.5f, step * 0.2f));
    advance(m_subPhase, step * 0.2f);
  }
  return x * m_env * m_gate * t.gain;
}

// ---- Button clicks ----
namespace
{
struct Noise
{
  uint32_t s;
  float next()
  {
    s = s * 1664525u + 1013904223u;
    return float(int32_t(s)) / 2147483648.f;
  }
};

// Something small and hard being struck: a burst of noise ringing in two resonances.
void strike(std::vector<float>& out, float at, float hz1, float hz2, float ring, float level, uint32_t seed)
{
  Noise n{seed};
  const size_t from = size_t(at * kRate), len = size_t(ring * 7.f * kRate);
  if (out.size() < from + len)
    out.resize(from + len, 0.f);
  Biquad a = Biquad::peak(hz1, 6.f, 18.f), b = Biquad::peak(hz2, 7.f, 15.f), cut = Biquad::highPass(hz1 * 0.5f, 0.7f);
  for (size_t i = 0; i < len; ++i)
  {
    const float t = float(i) / kRate;
    const float hit = t < 0.0016f ? n.next() : n.next() * 0.05f;
    out[from + i] += level * 0.35f * cut.run(b.run(a.run(hit))) * std::exp(-t / ring);
  }
}

void beep(std::vector<float>& out, float at, float hz, float seconds, float level)
{
  const size_t from = size_t(at * kRate), len = size_t(seconds * kRate);
  if (out.size() < from + len)
    out.resize(from + len, 0.f);
  for (size_t i = 0; i < len; ++i)
  {
    const float t = float(i) / kRate, left = seconds - t;
    const float env = std::min(1.f, std::min(t, left) / 0.003f);
    const float w = kTau * hz * t;
    out[from + i] += level * env * (0.8f * std::sin(w) + 0.2f * std::sin(3.f * w));
  }
}
}

const char* clickStyleName(int style)
{
  static const char* const names[kClickStyles] = {"SSP2000", "SSP3000", "Cencom", "ST300",
                                                  "Rocker switch", "Rubber keypad", "Beeper"};
  return names[style < 0 || style >= kClickStyles ? 0 : style];
}

const char* clickStyleId(int style)
{
  static const char* const ids[kClickStyles] = {"ssp2000", "ssp3000", "cencom", "st300", "rocker", "keypad", "beeper"};
  return ids[style < 0 || style >= kClickStyles ? 0 : style];
}

namespace
{
std::vector<float> g_recorded[kRecorded][int(Click::Count)];
}

void setClick(int style, Click c, std::vector<float> samples)
{
  if (style >= 0 && style < kRecorded)
    g_recorded[style][int(c)] = std::move(samples);
}

std::vector<float> click(Click c, int style)
{
  if (style >= 0 && style < kRecorded && !g_recorded[style][int(c)].empty())
    return g_recorded[style][int(c)];
  std::vector<float> out;
  // The same in every style: they aren't the siren box's own buttons.
  switch (c)
  {
  case Click::Reminder:
    beep(out, 0.f, 1250.f, 0.07f, 0.5f);
    beep(out, 0.12f, 1250.f, 0.07f, 0.5f);
    return out;
  case Click::Lock:
    strike(out, 0.f, 900.f, 2100.f, 0.012f, 0.9f, 11);
    strike(out, 0.07f, 1300.f, 2900.f, 0.010f, 0.8f, 12);
    return out;
  case Click::LockedPress:
    beep(out, 0.f, 420.f, 0.09f, 0.45f);
    beep(out, 0.13f, 330.f, 0.13f, 0.45f);
    return out;
  case Click::HazardOn:
    strike(out, 0.f, 700.f, 1700.f, 0.016f, 1.f, 21);
    return out;
  case Click::HazardOff:
    strike(out, 0.f, 520.f, 1300.f, 0.016f, 1.f, 22);
    return out;
  default:
    break;
  }
  // How high and how hard each button sounds, relative to the style's own.
  float pitch = 1.f, level = 1.f;
  bool twice = false;
  switch (c)
  {
  case Click::LightsOn: pitch = 1.f, twice = true; break;
  case Click::LightsOff: pitch = 0.8f, twice = true; break;
  case Click::Up: pitch = 1.25f; break;
  case Click::Down: pitch = 0.9f; break;
  case Click::Press: pitch = 1.1f, level = 0.8f; break;
  default: pitch = 0.95f, level = 0.6f; break;
  }
  const uint32_t seed = 101u + uint32_t(c) * 17u;
  if (style == 6)
  {
    beep(out, 0.f, 1900.f * pitch, 0.045f, 0.45f * level);
    if (twice)
      beep(out, 0.065f, 1900.f * pitch * (c == Click::LightsOn ? 1.25f : 0.8f), 0.05f, 0.45f * level);
  }
  else if (style == 5)
  {
    strike(out, 0.f, 420.f * pitch, 980.f * pitch, 0.009f, 1.1f * level, seed);
  }
  else
  {
    strike(out, 0.f, 1500.f * pitch, 3300.f * pitch, 0.007f, level, seed);
    if (twice)
      strike(out, 0.028f, 1100.f * pitch, 2600.f * pitch, 0.011f, 0.8f * level, seed + 1);
  }
  return out;
}

// ---- WAV files ----
std::vector<float> readWav(const std::vector<uint8_t>& f, std::string* why)
{
  auto fail = [&](const char* text) {
    if (why)
      *why = text;
    return std::vector<float>{};
  };
  auto u16 = [&](size_t at) { return uint32_t(f[at]) | uint32_t(f[at + 1]) << 8; };
  auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
  if (f.size() < 12 || std::memcmp(f.data(), "RIFF", 4) != 0 || std::memcmp(f.data() + 8, "WAVE", 4) != 0)
    return fail("not a WAV file");
  uint32_t format = 0, channels = 0, rate = 0, bits = 0;
  size_t data = 0, size = 0;
  for (size_t at = 12; at + 8 <= f.size();)
  {
    const size_t len = u32(at + 4), body = at + 8;
    if (std::memcmp(&f[at], "fmt ", 4) == 0 && len >= 16 && body + len <= f.size())
    {
      format = u16(body), channels = u16(body + 2), rate = u32(body + 4), bits = u16(body + 14);
      if (format == 0xFFFE && len >= 26)
        format = u16(body + 24);
    }
    else if (std::memcmp(&f[at], "data", 4) == 0)
    {
      data = body, size = std::min(len, f.size() - body);
      break;
    }
    at = body + len + (len & 1);
  }
  if (!data || !channels || channels > 8 || rate < 4000 || rate > 400000)
    return fail("no sound in it that can be read");
  const bool real = format == 3 && bits == 32;
  if (!real && !(format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)))
    return fail("only PCM or 32-bit float WAVs can be read");
  const size_t bytes = bits / 8, frame = bytes * channels, frames = size / frame;
  if (frames < 32)
    return fail("too short");
  if (frames / rate > 120)
    return fail("longer than two minutes");
  std::vector<float> mono(frames);
  for (size_t i = 0; i < frames; ++i)
  {
    float sum = 0.f;
    for (size_t c = 0; c < channels; ++c)
    {
      const size_t at = data + i * frame + c * bytes;
      if (real)
      {
        float v;
        std::memcpy(&v, &f[at], 4);
        sum += std::isfinite(v) ? v : 0.f;
      }
      else if (bits == 8)
        sum += (float(f[at]) - 128.f) / 128.f;
      else
      {
        uint32_t v = 0;
        for (size_t b = 0; b < bytes; ++b)
          v |= uint32_t(f[at + b]) << (8 * (4 - bytes + b));
        sum += float(int32_t(v)) / 2147483648.f;
      }
    }
    mono[i] = std::max(-1.f, std::min(1.f, sum / float(channels)));
  }
  return decode::resample(mono, rate);
}
}
