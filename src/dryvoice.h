#pragma once

// Takes the room out of a recorded voice (22 kHz mono samples). The voices of real people were recorded at home, and
// what the walls gave back is in every line they speak: on the radio nobody hears it, face to face on an open street it
// sounds like somebody in an empty room. No game code here.
//
// What the walls give back is what was said a moment ago, weaker by a fixed amount for every hundredth of a second. So
// from the sound's spectrum, piece by piece, what must be left of the pieces before is taken off (Lebart's way). A voice
// that was recorded in a dry place has little of it, and stays as it is.

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace dryvoice
{
constexpr int kSize = 512, kHop = 128, kBins = kSize / 2 + 1; // 23 ms pieces, one every 6 ms
using Bin = std::complex<float>;

// e^(-i 2 pi k / n), worked out once for a whole voice. (Not kept in the thread: the plugin can be reloaded while one of
// its threads still runs.)
inline std::vector<Bin> turns(size_t n)
{
  std::vector<Bin> w(n / 2);
  for (size_t k = 0; k < n / 2; ++k)
    w[k] = Bin(float(std::cos(6.283185307179586 * double(k) / double(n))), float(-std::sin(6.283185307179586 * double(k) / double(n))));
  return w;
}

inline void fourier(std::vector<Bin>& a, bool back, const std::vector<Bin>& w)
{
  const size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; ++i)
  {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1)
      j ^= bit;
    j ^= bit;
    if (i < j)
      std::swap(a[i], a[j]);
  }
  const float way = back ? -1.f : 1.f;
  for (size_t len = 2; len <= n; len <<= 1)
  {
    const size_t skip = n / len;
    for (size_t i = 0; i < n; i += len)
      for (size_t k = 0; k < len / 2; ++k)
      {
        const float c = w[k * skip].real(), d = w[k * skip].imag() * way;
        const Bin u = a[i + k], v = a[i + k + len / 2], t(v.real() * c - v.imag() * d, v.real() * d + v.imag() * c);
        a[i + k] = u + t;
        a[i + k + len / 2] = u - t;
      }
  }
}

inline void fourier(std::vector<Bin>& a, bool back)
{
  fourier(a, back, turns(a.size()));
}

// A sound through its spectrum and back, in pieces laid over each other: work(piece) changes the first kBins of each.
template <typename Work> void through(std::vector<float>& s, Work work)
{
  std::vector<float> win(static_cast<size_t>(kSize));
  for (int i = 0; i < kSize; ++i)
    win[size_t(i)] = std::sin(3.14159265f * (float(i) + 0.5f) / float(kSize)); // (its square, four deep, adds up to 2)
  const size_t pad = size_t(kSize - kHop), n = s.size();
  std::vector<float> in(pad + n + size_t(kSize), 0.f), out(in.size(), 0.f);
  std::copy(s.begin(), s.end(), in.begin() + long(pad));
  std::vector<Bin> a(static_cast<size_t>(kSize));
  const std::vector<Bin> w = turns(a.size());
  for (size_t from = 0; from + size_t(kSize) <= in.size(); from += size_t(kHop))
  {
    for (int i = 0; i < kSize; ++i)
      a[size_t(i)] = Bin(in[from + size_t(i)] * win[size_t(i)], 0.f);
    fourier(a, false, w);
    work(a);
    for (int k = 1; k < kSize / 2; ++k)
      a[size_t(kSize - k)] = std::conj(a[size_t(k)]);
    fourier(a, true, w);
    for (int i = 0; i < kSize; ++i)
      out[from + size_t(i)] += a[size_t(i)].real() * win[size_t(i)] / (2.f * float(kSize));
  }
  std::copy(out.begin() + long(pad), out.begin() + long(pad + n), s.begin());
}

struct How
{
  float ring = 0.50f;   // seconds a room like that takes to fall silent (60 dB)
  float late = 0.045f;  // what comes back sooner than this belongs to the voice
  float much = 0.45f;   // how much of the voice the walls give back (its power)
  float least = 0.10f;  // never quieter than this (-20 dB): silence cut out of a voice sounds worse than a room
};

inline void clean(std::vector<float>& s, const How& how = {})
{
  if (s.size() < size_t(kSize) * 2)
    return;
  const float hz = 22050.f, step = float(kHop) / hz;
  const int delay = std::max(1, int(how.late / step + 0.5f));
  const float fall = std::pow(10.f, -6.f * step / how.ring); // (of the power, in one step)
  const float left = std::pow(fall, float(delay));
  std::vector<std::vector<float>> before(size_t(delay), std::vector<float>(size_t(kBins), 0.f)); // the power of the last pieces
  std::vector<float> even(size_t(kBins), 0.f), gain(size_t(kBins), 1.f), raw(size_t(kBins), 1.f);
  size_t at = 0;
  through(s, [&](std::vector<Bin>& a) {
    std::vector<float>& old = before[at % size_t(delay)];
    for (int k = 0; k < kBins; ++k)
    {
      const size_t b = size_t(k);
      const float p = std::norm(a[b]);
      const float room = how.much * left * old[b]; // what the walls still give back of what was said `late` ago
      const float g = std::sqrt(std::max(0.f, 1.f - room / std::max(p, 1e-12f)));
      raw[b] = std::max(how.least, g);
      // The room's sound falls evenly, whatever the voice does: rises at once, falls no faster than the room.
      even[b] = std::max(p, even[b] * fall);
      old[b] = even[b];
    }
    for (int k = 0; k < kBins; ++k)
    {
      // Neighbours together, and no jump from one piece to the next: single tones left standing chirp.
      const size_t b = size_t(k), lo = size_t(std::max(0, k - 1)), hi = size_t(std::min(kBins - 1, k + 1));
      const float g = 0.25f * raw[lo] + 0.5f * raw[b] + 0.25f * raw[hi];
      gain[b] += (g > gain[b] ? 0.75f : 0.45f) * (g - gain[b]);
      a[b] *= gain[b];
    }
    ++at;
  });
}

// How long this one rings on after a word, in seconds (60 dB): the fall of its strength where a word ends, the middle one
// of all there are. 0.1 is a voice in a dry place, 0.3 and more is a room. Below 0: no word ends cleanly enough to tell.
inline float rings(const std::vector<float>& s)
{
  constexpr int hop = 110, win = 220; // 5 ms steps
  std::vector<float> e;
  for (size_t i = 0; i + size_t(win) < s.size(); i += size_t(hop))
  {
    float p = 1e-10f;
    for (int k = 0; k < win; ++k)
      p += s[i + size_t(k)] * s[i + size_t(k)] / float(win);
    e.push_back(10.f * std::log10(p));
  }
  if (e.size() < 50)
    return -1.f;
  std::vector<float> order = e;
  std::nth_element(order.begin(), order.begin() + long(order.size() * 9 / 10), order.end());
  const float loud = order[order.size() * 9 / 10];
  std::vector<float> falls;
  for (size_t i = 2; i + 4 < e.size(); ++i)
  {
    if (e[i] < loud - 10.f || e[i + 1] >= e[i])
      continue;
    size_t j = i;
    while (j + 1 < e.size() && e[j + 1] < e[j] + 1.f)
      ++j;
    if (e[i] - e[j] < 22.f)
      continue;
    float n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (size_t k = i; k <= j; ++k)
      if (const float d = e[i] - e[k]; d >= 4.f && d <= 24.f)
      {
        const float x = float((k - i) * size_t(hop)) / 22050.f;
        n += 1, sx += x, sy += e[k], sxx += x * x, sxy += x * e[k];
      }
    if (n >= 3.f)
      if (const float slope = (n * sxy - sx * sy) / (n * sxx - sx * sx); slope < 0.f)
        falls.push_back(-60.f / slope);
    i = j;
  }
  if (falls.empty())
    return -1.f;
  std::nth_element(falls.begin(), falls.begin() + long(falls.size() / 2), falls.end());
  return falls[falls.size() / 2];
}

// A voice for face to face: the more room there is in it, the more is taken out; a dry one is hardly touched.
inline void faceToFace(std::vector<float>& s)
{
  const float ring = rings(s);
  How how;
  how.ring = std::max(how.ring, std::min(1.f, ring)); // (a bigger room than most)
  how.much *= ring < 0.f ? 1.f : std::max(0.15f, std::min(1.f, (ring - 0.10f) / 0.12f));
  clean(s, how);
}
} // namespace dryvoice
