// Drawing the things you hold (the fingerprint scanner, the breathalyzer): what both need.
#pragma once

#include "core.h"

#include <cmath>

namespace handset
{
// The window's height over its width.
inline float shape()
{
  RECT r{};
  static float s = 9.f / 16.f;
  if (GetClientRect(GetForegroundWindow(), &r) && r.right > 0 && r.bottom > 0)
    s = float(r.bottom) / float(r.right);
  return s;
}

inline void rounded(float x, float y, float w, float h, float r, uint32_t c)
{
  const float a = shape();
  float xy[40];
  for (int i = 0; i < 20; ++i)
  {
    const int corner = i / 5;
    const float u = (float(corner) + float(i % 5) / 4.f) * 1.5707963f;
    const float px = corner == 0 || corner == 3 ? w - r * a : r * a, py = corner < 2 ? h - r : r;
    xy[i * 2] = x + px + std::cos(u) * r * a, xy[i * 2 + 1] = y + py + std::sin(u) * r;
  }
  drawPoly(xy, 20, c);
}
} // namespace handset
