#pragma once

// What a police radio does to a voice (22 kHz mono samples, -1..1): the narrow voice channel, the levelling every
// two-way radio has, the FM link itself, a small speaker, the button's click. No game code here.
//
// The squelch isn't a sound that's pasted on: the voice is put on a carrier, the air's noise is added, and a receiver
// turns it back into sound. The hiss under a voice, the crackle when a car drives behind a building, the pop as the
// carrier comes up and the crash of noise when it drops, until the receiver shuts, all come out of that by themselves.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace fx
{
constexpr float kHz = 22050.f;
using Sound = std::vector<float>;

struct Rng
{
  uint32_t s = 0x1234567u;
  float next()
  {
    s ^= s << 13, s ^= s >> 17, s ^= s << 5;
    return float(s & 0xFFFF) / 32767.5f - 1.f;
  }
  float in(float a, float b) { return a + (b - a) * (next() * 0.5f + 0.5f); }
};

// One second-order filter (the usual audio cookbook ones).
struct Biquad
{
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  static Biquad make(int kind, float hz, float q, float db = 0.f) // 0 low pass, 1 high pass, 2 peak
  {
    const float w = 6.2831853f * hz / kHz, c = std::cos(w), al = std::sin(w) / (2.f * q), A = std::pow(10.f, db / 40.f);
    float b0, b1, b2, a0, a1, a2;
    if (kind == 2)
      b0 = 1 + al * A, b1 = -2 * c, b2 = 1 - al * A, a0 = 1 + al / A, a1 = -2 * c, a2 = 1 - al / A;
    else
    {
      b1 = kind == 0 ? 1 - c : -(1 + c);
      b0 = b2 = kind == 0 ? b1 / 2 : -b1 / 2;
      a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    }
    Biquad f;
    f.b0 = b0 / a0, f.b1 = b1 / a0, f.b2 = b2 / a0, f.a1 = a1 / a0, f.a2 = a2 / a0;
    return f;
  }
  float run(float x)
  {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

inline void filter(Sound& s, Biquad f)
{
  for (float& x : s)
    x = f.run(x);
}

// The voice channel: 24 dB an octave at both ends.
inline void band(Sound& s, float lo, float hi)
{
  for (float q : {0.541f, 1.307f})
  {
    filter(s, Biquad::make(1, lo, q));
    filter(s, Biquad::make(0, hi, q));
  }
}

inline void add(Sound& s, const Sound& more) { s.insert(s.end(), more.begin(), more.end()); }
inline void silence(Sound& s, float seconds) { s.insert(s.end(), size_t(seconds * kHz), 0.f); }

// Every voice at the same loudness (its loud parts: the pauses don't count).
inline void level(Sound& s, float rms)
{
  float peak = 0.f;
  for (float x : s)
    peak = std::max(peak, std::fabs(x));
  if (peak < 0.001f)
    return;
  double sum = 0;
  size_t n = 0;
  for (float x : s)
    if (std::fabs(x) > peak * 0.05f)
      sum += double(x) * x, ++n;
  const float now = float(std::sqrt(sum / double(std::max<size_t>(1, n))));
  const float g = std::min(rms / now, 8.f);
  for (float& x : s)
    x *= g;
}

// The way people talk on a radio: nothing before the first word or after the last, and no pause longer than MOST seconds
// (a voice made for reading aloud leaves a good deal more).
inline void tighten(Sound& s, float most)
{
  const size_t step = size_t(0.01f * kHz), frames = s.size() / step;
  if (frames < 8)
    return;
  std::vector<float> e(frames, 0.f);
  float top = 0.f;
  for (size_t k = 0; k < frames; ++k)
  {
    for (size_t i = 0; i < step; ++i)
      e[k] += s[k * step + i] * s[k * step + i];
    e[k] = std::sqrt(e[k] / float(step));
    top = std::max(top, e[k]);
  }
  const float quiet = top * 0.035f;
  const size_t keep = std::max<size_t>(2, size_t(most / 0.01f)), edge = step / 2;
  Sound out;
  out.reserve(s.size());
  for (size_t k = 0; k < frames;)
  {
    if (e[k] >= quiet)
    {
      out.insert(out.end(), s.begin() + long(k * step), s.begin() + long((k + 1) * step));
      ++k;
      continue;
    }
    size_t to = k;
    while (to < frames && e[to] < quiet)
      ++to;
    const bool ends = k == 0 || to == frames; // (a breath in front of a word, the end of one, are quiet too)
    const size_t stay = std::min(to - k, ends ? size_t(3) : keep), head = k == 0 ? 0 : to == frames ? stay : stay / 2;
    if (stay == to - k)
      out.insert(out.end(), s.begin() + long(k * step), s.begin() + long(to * step));
    else
    {
      out.insert(out.end(), s.begin() + long(k * step), s.begin() + long((k + head) * step));
      for (size_t i = 0; i < edge && i < out.size() && head; ++i) // no step where it's joined
        out[out.size() - 1 - i] *= float(i) / float(edge);
      const size_t at = out.size();
      out.insert(out.end(), s.begin() + long((to - (stay - head)) * step), s.begin() + long(to * step));
      for (size_t i = 0; i < edge && at + i < out.size(); ++i)
        out[at + i] *= float(i) / float(edge);
    }
    k = to;
  }
  s.swap(out);
}

// The same voice, talking faster (1.1: a tenth), at the same pitch: short pieces laid over each other where they fit best.
inline void quicken(Sound& s, float by)
{
  const int win = int(0.030f * kHz), half = win / 2, look = int(0.008f * kHz), n = int(s.size());
  if (by < 1.02f || n < 4 * win)
    return;
  Sound out(s.begin(), s.begin() + half);
  int at = half; // where the last piece would go on by itself
  for (int k = 1;; ++k)
  {
    const int want = int(float(k * half) * by);
    if (want + win + look >= n || at + half >= n)
      break;
    int best = want;
    float top = -1e9f;
    for (int d = -look; d <= look; d += 2)
    {
      if (want + d < 0)
        continue;
      float same = 0.f, mine = 1e-6f;
      for (int i = 0; i < half; i += 2)
        same += s[size_t(at + i)] * s[size_t(want + d + i)], mine += s[size_t(want + d + i)] * s[size_t(want + d + i)];
      same /= std::sqrt(mine);
      if (same > top)
        top = same, best = want + d;
    }
    for (int i = 0; i < half; ++i)
    {
      const float f = float(i) / float(half);
      out.push_back(s[size_t(at + i)] * (1.f - f) + s[size_t(best + i)] * f);
    }
    at = best + half;
  }
  out.insert(out.end(), s.begin() + std::min(at, n), s.end());
  s.swap(out);
}

// Loud parts held down, quiet ones brought up.
inline void compress(Sound& s, float over, float ratio, float makeup)
{
  const float up = 1.f - std::exp(-1.f / (0.004f * kHz)), down = 1.f - std::exp(-1.f / (0.11f * kHz));
  float env = 0.f;
  for (float& x : s)
  {
    const float a = std::fabs(x);
    env += (a > env ? up : down) * (a - env);
    x *= (env > over ? std::pow(env / over, 1.f / ratio - 1.f) : 1.f) * makeup;
  }
}

// Hiss through the same channel, breathing a little.
inline Sound hiss(size_t n, float amp, Rng& rng)
{
  Sound s(n);
  float drift = 0.f;
  for (float& x : s)
  {
    drift += 0.0004f * (rng.next() - drift);
    x = rng.next() * amp * (1.f + 20.f * drift);
  }
  band(s, 450.f, 2900.f);
  return s;
}

enum class From
{
  Dispatch, // a quiet desk
  Unit,     // a car on the road
  Air       // a helicopter
};

// Evenly spread to bell-shaped, near enough for noise.
inline float bell(Rng& rng) { return (rng.next() + rng.next() + rng.next()) * 0.577f; }

// A narrow FM channel, sender to receiver: a voice in, what the receiver's discriminator makes of it out. CARRIER: how
// strong it is against the air's noise (30 a desk with a tower of its own, 10 a car far out, 3 it breaks up, 0 nobody
// sends: the full roar). OFF: how far off frequency the sender is (a few hundredths; heard as a pop when it comes up).
struct Link
{
  static constexpr float kSwing = 2500.f; // Hz at full voice
  static constexpr float kEmph = 0.918f;  // treble up before the air, down after it
  Biquad i1 = Biquad::make(0, 5200.f, 0.541f), i2 = Biquad::make(0, 5200.f, 1.307f), q1 = i1, q2 = i2;
  float phase = 0.f, in = 0.f, out = 0.f, pi = 1.f, pq = 0.f;
  float run(float voice, float carrier, float off, Rng& rng)
  {
    const float pre = (voice - kEmph * in) * 3.2f;
    in = voice;
    phase += 6.2831853f * kSwing / kHz * (std::max(-1.f, std::min(1.f, pre)) + off); // (never wider than the channel)
    if (phase > 6.2831853f)
      phase -= 6.2831853f;
    else if (phase < -6.2831853f)
      phase += 6.2831853f;
    const float i = carrier * std::cos(phase) + i2.run(i1.run(bell(rng))), q = carrier * std::sin(phase) + q2.run(q1.run(bell(rng)));
    const float turn = std::atan2(q * pi - i * pq, i * pi + q * pq);
    pi = i, pq = q;
    out = turn * kHz / (6.2831853f * kSwing) / 3.2f + kEmph * out;
    return out;
  }
};

// The microphone's button: a plastic key going down (or coming up) in a hard case, two clacks a few milliseconds apart.
inline Sound click(float amp, Rng& rng)
{
  Sound s(size_t(0.03f * kHz), 0.f);
  const float ring[3] = {rng.in(1500.f, 1900.f), rng.in(2900.f, 3400.f), rng.in(4300.f, 5200.f)}, loud[3] = {0.5f, 0.35f, 0.2f};
  const float second = rng.in(0.005f, 0.011f);
  for (int hit = 0; hit < 2; ++hit)
  {
    const size_t from = hit ? size_t(second * kHz) : 0;
    const float a = amp * (hit ? 0.55f : 1.f);
    for (size_t i = from; i < s.size(); ++i)
    {
      const float t = float(i - from) / kHz;
      float x = 0.45f * rng.next() * std::exp(-t * 1400.f);
      for (int k = 0; k < 3; ++k)
        x += loud[k] * std::exp(-t * (380.f + 260.f * float(k))) * std::sin(6.2831853f * ring[k] * t);
      s[i] += a * x;
    }
  }
  return s;
}

// The speaker a radio's sound comes out of: the car's, in the cabin, or the small one on your shoulder.
inline void speaker(Sound& s, bool inCar)
{
  filter(s, Biquad::make(1, inCar ? 240.f : 420.f, 0.707f));
  filter(s, Biquad::make(2, inCar ? 800.f : 1150.f, 1.2f, 3.5f));
  filter(s, Biquad::make(2, inCar ? 2300.f : 2700.f, 1.6f, 2.5f));
  filter(s, Biquad::make(0, inCar ? 5200.f : 4300.f, 0.707f));
  if (inCar)
  {
    const Sound dry = s;
    const int d1 = int(0.0037f * kHz), d2 = int(0.0071f * kHz), d3 = int(0.0113f * kHz);
    for (int i = d3; i < int(s.size()); ++i)
      s[size_t(i)] += 0.22f * dry[size_t(i - d1)] + 0.15f * dry[size_t(i - d2)] + 0.09f * dry[size_t(i - d3)];
  }
}

constexpr float kCrash = 0.42f; // the open squelch against the voice: heard, not a slap in the ear

// The receiver shuts (or opens) at once, not over time: a thousandth of a second, or the edge itself would click.
inline float gate(size_t i, size_t from, size_t to)
{
  const float edge = 0.0012f * kHz;
  return i < from || i >= to ? 0.f : std::min(1.f, std::min(float(i - from + 1), float(to - i)) / edge);
}

// A whole transmission as it comes out of your radio: the carrier comes up, their button, the voice, their button
// again, the carrier drops into noise until your receiver shuts. inCar: the car's speaker, else the one on your shoulder.
inline Sound received(Sound voice, From from, bool inCar, Rng& rng)
{
  const bool desk = from == From::Dispatch;
  tighten(voice, desk ? 0.10f : 0.13f);
  quicken(voice, desk ? 1.22f : 1.12f); // (nobody reads aloud on a busy channel)
  level(voice, 0.16f);
  // ---- Their end: what their microphone hears ----
  const size_t up = size_t(rng.in(0.012f, 0.03f) * kHz);           // the carrier is up, your receiver opens
  Sound s(up, 0.f);
  if (!desk) // (a dispatcher has a pedal under the desk)
    add(s, click(rng.in(0.10f, 0.2f), rng));
  silence(s, rng.in(0.07f, 0.2f));
  add(s, voice);
  silence(s, desk ? rng.in(0.12f, 0.24f) : rng.in(0.05f, 0.16f)); // (out here they let go fast)
  if (!desk)
  {
    Sound off = click(rng.in(0.12f, 0.24f), rng);
    off.resize(size_t(0.012f * kHz)); // cut off by its own doing
    add(s, off);
  }
  // Where they are: you hear the road, or the rotor, behind them.
  if (!desk)
  {
    Biquad low = Biquad::make(0, from == From::Air ? 900.f : 600.f, 0.7f);
    for (size_t i = up; i < s.size(); ++i)
    {
      const float beat = from == From::Air ? 0.35f + 0.65f * std::pow(0.5f + 0.5f * std::sin(6.2831853f * 17.f * float(i) / kHz), 3.f) : 1.f;
      s[i] += low.run(rng.next()) * beat * (from == From::Air ? 0.055f : 0.028f);
    }
  }
  band(s, 300.f, 3000.f);
  filter(s, Biquad::make(2, 1900.f, 0.9f, 4.f)); // radios lift the consonants
  compress(s, 0.06f, 4.f, 2.4f);
  for (float& x : s)
    x = std::tanh(x * 1.5f) * 0.7f;
  // ---- The air ----
  const size_t down = s.size();                                    // they let go
  const size_t shut = down + size_t(rng.in(0.11f, 0.21f) * kHz);   // your receiver notices
  // Now and then you hear the tower itself first: a tick of noise, its bare carrier for a moment, then the crash.
  const bool tower = !desk && rng.in(0.f, 1.f) < 0.3f;
  const size_t tick = down + size_t(rng.in(0.025f, 0.045f) * kHz), drop = tower ? tick + size_t(rng.in(0.16f, 0.3f) * kHz) : down;
  const size_t end = tower ? drop + (shut - down) : shut;
  s.resize(end, 0.f);
  const float strong = desk ? rng.in(26.f, 34.f) : from == From::Air ? rng.in(11.f, 16.f) : rng.in(9.f, 17.f);
  const float off = (rng.next() < 0.f ? -1.f : 1.f) * rng.in(0.04f, 0.11f);
  Link link;
  for (int i = 0; i < 400; ++i) // (the receiver has been listening to nothing)
    link.run(0.f, 0.f, 0.f, rng);
  // The signal of someone who moves comes and goes, and sometimes nearly goes.
  size_t next = size_t(rng.in(0.6f, 2.5f) * kHz), until = 0;
  float fade = 0.f, depth = 0.f, sway = 0.f, carrier = 0.f;
  for (size_t i = 0; i < end; ++i)
  {
    if (i == next)
    {
      depth = desk ? rng.in(0.1f, 0.3f) : rng.in(0.45f, 0.86f);
      until = i + size_t(rng.in(0.03f, 0.11f) * kHz);
      next = until + size_t(rng.in(desk ? 3.f : 0.9f, desk ? 8.f : 3.8f) * kHz);
    }
    fade += 0.008f * ((i < until ? depth : 0.f) - fade);
    sway += 0.0006f * (rng.next() * 9.f - sway);
    const bool on = i < down || (i >= tick && i < drop);
    const float want = on ? strong * (1.f - fade) * std::max(0.4f, 1.f + (desk ? 0.4f : 1.6f) * sway) : 0.f;
    carrier += (on ? 0.02f : 0.05f) * (want - carrier);
    s[i] = link.run(s[i], carrier, on ? off : 0.f, rng);
  }
  // What the receiver hands on: the voice band only, and a roar no louder than its amplifier can make it.
  filter(s, Biquad::make(1, 300.f, 0.707f));
  filter(s, Biquad::make(0, 3300.f, 0.541f));
  filter(s, Biquad::make(0, 3300.f, 1.307f));
  float last = 0.f, loud = 1.f;
  for (size_t i = 0; i < s.size(); ++i)
  {
    const float x = s[i];
    loud += 0.03f * ((i >= down ? kCrash : 1.f) - loud);
    s[i] = 0.62f * std::tanh(1.7f * (i >= down ? x - 0.45f * last : x)) * loud * gate(i, up / 2, end); // (noise is all treble)
    last = x;
  }
  silence(s, 0.02f);
  speaker(s, inCar);
  for (float& x : s)
    x = std::max(-0.98f, std::min(0.98f, x));
  silence(s, 0.03f);
  return s;
}

// You key up: the button, and the three quick beeps out of your own speaker that say the channel is yours.
inline Sound keyUp(Rng& rng)
{
  Sound s = click(0.30f, rng);
  silence(s, 0.035f);
  Sound beeps;
  for (int b = 0; b < 3; ++b)
  {
    const int n = int(0.03f * kHz);
    for (int i = 0; i < n; ++i)
    {
      const float t = 6.2831853f * 910.f * float(i) / kHz; // (a cheap little oscillator, not a pure tone)
      beeps.push_back(0.12f * std::min(1.f, float(std::min(i, n - i)) / 40.f) * (std::sin(t) + 0.28f * std::sin(3.f * t) + 0.1f * std::sin(5.f * t)));
    }
    silence(beeps, 0.024f);
  }
  speaker(beeps, false);
  add(s, beeps);
  return s;
}

// You let go: the button, and a moment later the tower's carrier drops out of your own speaker.
inline Sound keyDown(Rng& rng)
{
  Sound s = click(0.24f, rng);
  silence(s, rng.in(0.05f, 0.12f));
  const size_t n = size_t(rng.in(0.07f, 0.13f) * kHz);
  Sound tail(n, 0.f);
  Link link;
  for (int i = 0; i < 300; ++i)
    link.run(0.f, 0.f, 0.f, rng);
  for (float& x : tail)
    x = link.run(0.f, 0.f, 0.f, rng);
  filter(tail, Biquad::make(1, 300.f, 0.707f));
  filter(tail, Biquad::make(0, 3300.f, 0.541f));
  filter(tail, Biquad::make(0, 3300.f, 1.307f));
  float last = 0.f;
  for (size_t i = 0; i < n; ++i)
  {
    const float x = tail[i];
    tail[i] = 0.62f * std::tanh(1.7f * (x - 0.45f * last)) * kCrash * 0.45f * gate(i, 0, n);
    last = x;
  }
  silence(tail, 0.02f);
  speaker(tail, false);
  add(s, tail);
  return s;
}

// Your own voice: you hear yourself, not the radio.
inline Sound spoken(Sound voice)
{
  level(voice, 0.13f);
  for (float& x : voice)
    x = std::fabs(x) < 0.7f ? x : std::copysign(0.7f + 0.3f * std::tanh((std::fabs(x) - 0.7f) / 0.3f), x);
  return voice;
}

// Your voice through the horn behind the car's grille: no lows, no highs, two hard peaks, driven until it's rough, and
// the street throwing it back.
inline Sound loudspeaker(Sound voice, Rng& rng)
{
  level(voice, 0.17f);
  Sound s = click(0.34f, rng);
  silence(s, 0.07f);
  add(s, voice);
  silence(s, 0.05f);
  add(s, click(0.24f, rng));
  band(s, 420.f, 3800.f);
  filter(s, Biquad::make(2, 1150.f, 1.6f, 6.f));
  filter(s, Biquad::make(2, 2500.f, 2.2f, 5.f));
  compress(s, 0.07f, 5.f, 2.6f);
  for (float& x : s)
    x = std::tanh(x * 2.1f) * 0.62f;
  filter(s, Biquad::make(0, 4600.f, 0.707f));
  // The walls and the cars around: three returns, each duller than the last.
  const Sound dry = s;
  silence(s, 0.55f);
  Biquad dull[3] = {Biquad::make(0, 2300.f, 0.7f), Biquad::make(0, 1700.f, 0.7f), Biquad::make(0, 1200.f, 0.7f)};
  const float late[3] = {0.083f, 0.171f, 0.318f}, loud[3] = {0.26f, 0.17f, 0.10f};
  for (int e = 0; e < 3; ++e)
  {
    const size_t from = size_t(late[e] * kHz);
    for (size_t i = 0; i < dry.size() && from + i < s.size(); ++i)
      s[from + i] += loud[e] * dull[e].run(dry[i]);
  }
  for (float& x : s)
    x = std::max(-0.98f, std::min(0.98f, x));
  return s;
}
} // namespace fx
