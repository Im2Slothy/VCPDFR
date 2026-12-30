#pragma once

// A voice out in the street, from a recording made in front of a microphone (22 kHz mono samples). No game code here.
//
// A recording sounds like one for three reasons, and each is undone:
//  - Its tone. A microphone a hand's width away gives a voice more bass and far more treble than anybody hears across a
//    street, and whoever reads into it speaks softly. project() gives it the spectrum of people speaking up (measured on
//    people: ANSI S3.5), and lets breaths and lips go under, as they do outside.
//  - It's nowhere: the same in both ears, however far. Street puts it where the speaker stands, with the time between your
//    ears, the shadow of your head, the distance, and their back when they turn it to you.
//  - It has nothing round it. Outside that's the ground, always, and walls when there are any: each gives the voice back
//    once, late by the way it went. Far off, what the street scatters is most of what you hear.

#include "dryvoice.h"

#include <array>

namespace streetvoice
{
constexpr float kRate = 22050.f, kSound = 343.f; // samples and metres a second

// ---- its tone ----
constexpr int kOctaves = 7; // 125 Hz to 8 kHz
// People speaking up, by octave, per hertz, in dB against the one at 500 Hz (talking inside a car: talking normally).
constexpr float kSpeakingUp[kOctaves] = {-7.f, -1.7f, 0.f, -5.5f, -14.f, -23.f, -34.f};
constexpr float kTalking[kOctaves] = {-2.f, 0.f, 0.f, -9.3f, -16.9f, -24.9f, -33.f};

inline float octaveOf(int bin)
{
  return std::log2(std::max(1.f, float(bin)) * kRate / float(dryvoice::kSize) / 125.f);
}

// Its own spectrum by octave, in dB against 500 Hz.
inline std::array<float, kOctaves> spectrum(const std::vector<float>& s)
{
  std::vector<double> p(size_t(dryvoice::kBins), 0.0);
  std::vector<dryvoice::Bin> a(static_cast<size_t>(dryvoice::kSize));
  const std::vector<dryvoice::Bin> w = dryvoice::turns(a.size());
  for (size_t from = 0; from + a.size() <= s.size(); from += a.size() / 2)
  {
    for (size_t i = 0; i < a.size(); ++i)
      a[i] = s[from + i] * (0.5f - 0.5f * std::cos(6.2831853f * float(i) / float(a.size())));
    dryvoice::fourier(a, false, w);
    for (size_t k = 0; k < p.size(); ++k)
      p[k] += std::norm(a[k]);
  }
  std::array<float, kOctaves> out{};
  for (int o = 0; o < kOctaves; ++o)
  {
    double sum = 0;
    int n = 0;
    for (int k = 1; k < dryvoice::kBins; ++k)
      if (std::fabs(octaveOf(k) - float(o)) <= 0.5f)
        sum += p[size_t(k)], ++n;
    out[size_t(o)] = float(10.0 * std::log10(sum / double(std::max(1, n)) + 1e-12));
  }
  const float middle = out[2];
  for (float& x : out)
    x -= middle;
  return out;
}

// The voice as somebody would say it to a person over there, not to a microphone.
inline void project(std::vector<float>& s, bool speakingUp)
{
  if (s.size() < size_t(dryvoice::kSize) * 2)
    return;
  const float* const want = speakingUp ? kSpeakingUp : kTalking;
  const std::array<float, kOctaves> has = spectrum(s);
  float step[kOctaves];
  for (int o = 0; o < kOctaves; ++o)
  {
    step[o] = std::max(-14.f, std::min(6.f, 0.8f * (want[o] - has[size_t(o)])));
    if (o < 2)
      step[o] = std::min(step[o], 0.f); // (a woman's voice has nothing down there: nothing to bring up but rumble)
  }
  std::vector<float> gain(size_t(dryvoice::kBins), 0.f);
  for (int k = 0; k < dryvoice::kBins; ++k)
  {
    const float at = octaveOf(k), in = std::max(0.f, std::min(float(kOctaves - 1), at));
    const int o = std::min(kOctaves - 2, int(in));
    float db = step[o] + (step[o + 1] - step[o]) * (in - float(o));
    if (at < -0.3f)
      db -= 18.f * (-0.3f - at); // nothing below 100 Hz
    gain[size_t(k)] = std::pow(10.f, std::max(-40.f, db) / 20.f);
  }
  dryvoice::through(s, [&](std::vector<dryvoice::Bin>& a) {
    for (int k = 0; k < dryvoice::kBins; ++k)
      a[size_t(k)] *= gain[size_t(k)];
  });
  // Breaths and lips: what's 30 dB under the voice goes down as far again.
  const size_t hop = 220;
  std::vector<float> e;
  for (size_t i = 0; i < s.size(); i += hop)
  {
    float p = 1e-10f;
    const size_t to = std::min(s.size(), i + hop);
    for (size_t k = i; k < to; ++k)
      p += s[k] * s[k] / float(to - i);
    e.push_back(10.f * std::log10(p));
  }
  std::vector<float> order = e;
  std::nth_element(order.begin(), order.begin() + long(order.size() * 9 / 10), order.end());
  const float under = order[order.size() * 9 / 10] - 30.f;
  float g = 1.f;
  for (size_t i = 0; i < s.size(); ++i)
  {
    const size_t f = i / hop;
    const float loudest = std::max(e[f], f + 1 < e.size() ? e[f + 1] : -100.f); // (up before the word starts)
    const float to = loudest >= under ? 1.f : std::pow(10.f, std::max(-18.f, loudest - under) / 20.f);
    g += (to > g ? 0.02f : 0.002f) * (to - g);
    s[i] *= g;
  }
}

// ---- its place ----
// Where the speaker is for whoever listens, now.
struct Place
{
  float side = 0.f;  // -1 left .. 1 right
  float ahead = 1.f; // 1 in front .. -1 behind you
  float metres = 2.f;
  float away = 0.f;    // 0 they face you .. 1 their back
  float behind = 0.f;  // 0 nothing between you .. 1 car windows
  bool cabin = false;  // both of you in one car: no street
};

// A wall that gives the voice back: how much longer that way is (metres from them to it and to you), and from which side.
struct Wall
{
  float way = 0.f, side = 0.f;
};

// How loud somebody is at that distance (1 at two metres). Outside it falls faster; a game has to stay playable.
inline float loudness(float metres)
{
  return std::pow(2.f / std::max(2.f, metres), 0.75f);
}

class Street
{
public:
  // scatter: 0 an open field .. 1 a street with houses on both sides.
  void begin(const Place& at, const std::vector<Wall>& walls, float scatter)
  {
    m_line.assign(size_t(kLine), 0.f);
    m_at = 0;
    m_walls = walls;
    if (m_walls.size() > 5)
      m_walls.resize(5);
    m_wallLow.assign(m_walls.size(), 0.f);
    m_scatter = std::max(0.f, std::min(1.f, scatter));
    m_now = aim(at);
    m_groundLow = m_shadow[0] = m_shadow[1] = m_back = m_glass[0] = m_glass[1] = m_dust[0] = m_dust[1] = 0.f;
  }

  // The next n samples, to two ears each (n * 2 floats). `to` is where they are by the end of it.
  void next(const float* in, size_t n, const Place& to, float* out)
  {
    const Aim want = aim(to);
    Aim step = want;
    const float part = 1.f / float(std::max<size_t>(1, n));
    for (size_t k = 0; k < kValues; ++k)
      step.v[k] = (want.v[k] - m_now.v[k]) * part;
    for (size_t i = 0; i < n; ++i)
    {
      for (size_t k = 0; k < kValues; ++k)
        m_now.v[k] += step.v[k];
      const float* v = m_now.v;
      // Their back to you: the high end goes the other way.
      m_back += v[kBackPole] * (in[i] - m_back);
      m_line[m_at] = m_back;
      float ear[2];
      for (int e = 0; e < 2; ++e)
      {
        const float x = read(v[e ? kLateR : kLateL]);
        m_shadow[e] += v[e ? kPoleR : kPoleL] * (x - m_shadow[e]);
        ear[e] = m_shadow[e] * v[e ? kGainR : kGainL];
      }
      m_groundLow += 0.62f * (read(v[kGroundLate]) - m_groundLow); // asphalt keeps the highest
      const float ground = m_groundLow * v[kGround];
      ear[0] += ground, ear[1] += ground;
      if (v[kOutside] > 0.001f)
      {
        for (size_t w = 0; w < m_walls.size(); ++w)
        {
          m_wallLow[w] += 0.42f * (read(late(m_walls[w].way)) - m_wallLow[w]);
          const float x = m_wallLow[w] * v[kOutside] * 0.5f * 2.f / std::max(4.f, m_walls[w].way + v[kMetres]);
          ear[0] += x * (1.f - 0.55f * std::max(0.f, m_walls[w].side));
          ear[1] += x * (1.f + 0.55f * std::min(0.f, m_walls[w].side));
        }
        // What the street scatters: as loud wherever they stand, so it tells how far that is.
        for (int e = 0; e < 2; ++e)
        {
          float x = 0.f;
          for (int k = 0; k < kDust; ++k)
            x += read(kDustLate[e][k] * kRate) * kDustLoud[k];
          m_dust[e] += 0.32f * (x - m_dust[e]);
          ear[e] += m_dust[e] * v[kOutside] * m_scatter * 0.05f;
        }
      }
      // Windows between you.
      for (int e = 0; e < 2; ++e)
      {
        m_glass[e] += v[kGlassPole] * (ear[e] - m_glass[e]);
        out[i * 2 + size_t(e)] = m_glass[e] * v[kLoud];
      }
      m_at = (m_at + 1) & (kLine - 1);
    }
    m_now = want;
  }

  // How long it goes on after the last word (samples).
  size_t rest() const { return size_t(0.36f * kRate); }

private:
  enum
  {
    kLateL,
    kLateR,
    kGainL,
    kGainR,
    kPoleL,
    kPoleR,
    kGround,
    kGroundLate,
    kBackPole,
    kGlassPole,
    kOutside,
    kLoud,
    kMetres,
    kValues
  };
  struct Aim
  {
    float v[kValues];
  };
  static constexpr size_t kLine = 16384; // 0.74 s
  static constexpr int kDust = 9;
  static constexpr float kDustLate[2][kDust] = {{0.031f, 0.047f, 0.068f, 0.089f, 0.117f, 0.149f, 0.191f, 0.243f, 0.307f},
                                                {0.036f, 0.053f, 0.063f, 0.097f, 0.109f, 0.161f, 0.203f, 0.229f, 0.318f}};
  static constexpr float kDustLoud[kDust] = {1.f, -0.92f, 0.83f, 0.74f, -0.62f, 0.5f, -0.4f, 0.3f, -0.2f};

  static float pole(float hz) { return 1.f - std::exp(-6.2831853f * hz / kRate); }
  static float late(float metres) { return std::min(metres / kSound, 0.70f) * kRate; }

  static Aim aim(const Place& p)
  {
    Aim a{};
    const float d = std::max(0.3f, std::min(80.f, p.metres));
    // Right at your ear (your own voice, somebody beside you in the car) there's hardly a side to it.
    const float beside = std::max(0.f, std::min(1.f, (d - 0.4f) / 1.2f)) * (p.cabin ? 0.6f : 1.f);
    const float side = std::max(-1.f, std::min(1.f, p.side)) * beside;
    const float turn = std::asin(side), between = 0.0875f / kSound * (std::fabs(side) + std::fabs(turn)) * kRate; // samples between the ears
    a.v[kLateL] = side > 0.f ? between : 0.f;
    a.v[kLateR] = side < 0.f ? between : 0.f;
    const float backDull = 1.f - 0.45f * std::max(0.f, -p.ahead) * beside; // (behind you: your ears point forward)
    for (int e = 0; e < 2; ++e)
    {
      const float hidden = std::max(0.f, e ? -side : side), close = std::max(0.f, e ? side : -side);
      a.v[e ? kGainR : kGainL] = (1.f - 0.38f * hidden) * (1.f + 0.12f * close);
      a.v[e ? kPoleR : kPoleL] = pole((10500.f * std::pow(0.17f, hidden)) * backDull);
    }
    // The ground between two people standing: the way over it is longer by this much.
    const float over = std::sqrt(d * d + 3.3f * 3.3f);
    a.v[kGround] = p.cabin ? 0.f : 0.55f * d / over;
    a.v[kGroundLate] = (over - d) / kSound * kRate;
    a.v[kBackPole] = pole(11000.f * std::pow(0.16f, std::max(0.f, std::min(1.f, p.away))));
    a.v[kGlassPole] = pole(10500.f * std::pow(0.13f, std::max(0.f, std::min(1.f, p.behind))));
    a.v[kLoud] = loudness(d) * (1.f - 0.4f * std::max(0.f, std::min(1.f, p.behind)));
    a.v[kMetres] = d;
    a.v[kOutside] = p.cabin ? 0.f : 1.f / loudness(d); // (against the voice itself, which gets fainter with the distance)
    return a;
  }

  float read(float back) const
  {
    const size_t whole = size_t(back);
    const float f = back - float(whole);
    const float a = m_line[(m_at - whole) & (kLine - 1)], b = m_line[(m_at - whole - 1) & (kLine - 1)];
    return a + (b - a) * f;
  }

  std::vector<float> m_line, m_wallLow;
  std::vector<Wall> m_walls;
  size_t m_at = 0;
  Aim m_now{};
  float m_scatter = 0.f, m_groundLow = 0.f, m_shadow[2] = {}, m_back = 0.f, m_glass[2] = {}, m_dust[2] = {};
};
} // namespace streetvoice
