#include "mixer.h"

#include <algorithm>
#include <cmath>

namespace mix
{
namespace
{
constexpr size_t kMostVoices = 4; // a slot switched very fast: the oldest tails are cut
constexpr size_t kMostShots = 8;

float towards(float now, float to, float rate)
{
  return now + (to - now) * rate;
}
}

void Mixer::setTone(int car, Slot slot, const synth::ToneRef& tone)
{
  if (car < 0 || car >= kCars)
    return;
  Channel& c = m_cars[car].slots[slot];
  if (c.want == tone)
    return;
  for (synth::Voice& v : c.voices)
    v.release();
  c.want = tone;
  if (tone)
    c.voices.emplace_back(tone);
  while (c.voices.size() > kMostVoices)
    c.voices.pop_front();
}

void Mixer::setPlace(int car, const Place& place, bool atOnce)
{
  if (car < 0 || car >= kCars)
    return;
  m_cars[car].place = place;
  if (atOnce)
    m_cars[car].now = place;
}

void Mixer::play(synth::Click c, int style, float volume)
{
  if (volume <= 0.f)
    return;
  if (m_shots.size() >= kMostShots)
    m_shots.pop_front();
  m_shots.push_back({synth::click(c, style), 0, volume});
}

bool Mixer::silent() const
{
  for (const Car& c : m_cars)
    for (const Channel& s : c.slots)
      if (!s.voices.empty())
        return false;
  return m_shots.empty();
}

void Mixer::render(float* out, int frames)
{
  std::fill(out, out + frames * 2, 0.f);
  m_send.assign(size_t(frames), 0.f);
  for (Car& c : m_cars)
  {
    bool any = false;
    for (Channel& s : c.slots)
    {
      s.voices.remove_if([](const synth::Voice& v) { return v.done(); });
      any = any || !s.voices.empty();
    }
    if (!any)
    {
      c.now = c.place;
      c.lp1 = c.lp2 = 0.f;
      continue;
    }
    for (int i = 0; i < frames; ++i)
    {
      // Gliding, not jumping, from frame to frame of the game.
      c.now.gain = towards(c.now.gain, c.place.gain, 0.0008f);
      c.now.pan = towards(c.now.pan, c.place.pan, 0.0008f);
      c.now.cutoff = towards(c.now.cutoff, c.place.cutoff, 0.0008f);
      float x = 0.f;
      for (Channel& s : c.slots)
        for (synth::Voice& v : s.voices)
          x += v.next();
      if (c.now.cutoff < 16000.f)
      {
        const float k = 1.f - std::exp(-6.2831853f * std::max(c.now.cutoff, 100.f) / synth::kRate);
        c.lp1 += (x - c.lp1) * k;
        c.lp2 += (c.lp1 - c.lp2) * k;
        x = c.lp2;
      }
      else
        c.lp1 = c.lp2 = x;
      m_send[size_t(i)] += x * c.now.gain * c.place.room;
      const float angle = (std::max(-1.f, std::min(1.f, c.now.pan)) + 1.f) * 0.78539816f;
      out[i * 2] += x * c.now.gain * std::cos(angle);
      out[i * 2 + 1] += x * c.now.gain * std::sin(angle);
    }
  }
  // Off the walls: without it a siren sounds stuck to the screen instead of standing in the street.
  static constexpr int kTimes[kEchoes] = {2311, 3089, 4001, 5209}; // samples: 48 to 109 ms
  for (int e = 0; e < kEchoes; ++e)
    if (m_echo[e].empty())
      m_echo[e].assign(size_t(kTimes[e]), 0.f);
  for (int i = 0; i < frames; ++i)
    for (int e = 0; e < kEchoes; ++e)
    {
      float& cell = m_echo[e][m_echoAt[e]];
      const float back = cell;
      m_echoLow[e] += (back - m_echoLow[e]) * 0.28f;
      if (std::fabs(m_echoLow[e]) < 1e-9f)
        m_echoLow[e] = 0.f; // (died away: really nothing)
      cell = m_send[size_t(i)] * 0.5f + m_echoLow[e] * 0.55f;
      m_echoAt[e] = (m_echoAt[e] + 1) % m_echo[e].size();
      out[i * 2 + (e & 1)] += m_echoLow[e] * 0.6f;
    }
  for (int i = 0; i < frames; ++i)
  {
    m_volumeNow = towards(m_volumeNow, m_volume, 0.001f);
    out[i * 2] *= m_volumeNow;
    out[i * 2 + 1] *= m_volumeNow;
  }
  for (Shot& s : m_shots)
    for (int i = 0; i < frames && s.at < s.samples.size(); ++i, ++s.at)
    {
      out[i * 2] += s.samples[s.at] * s.volume;
      out[i * 2 + 1] += s.samples[s.at] * s.volume;
    }
  m_shots.remove_if([](const Shot& s) { return s.at >= s.samples.size(); });
  for (int i = 0; i < frames; ++i)
  {
    m_activeNow = towards(m_activeNow, m_active ? 1.f : 0.f, 0.0005f);
    out[i * 2] = std::tanh(out[i * 2] * m_activeNow);
    out[i * 2 + 1] = std::tanh(out[i * 2 + 1] * m_activeNow);
  }
}
}
