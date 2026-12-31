#pragma once

// Shapes on ViceHook's overlay. Sizes are in heights of the window, so they look the same on any screen; X and Y are
// ViceHook's fractions of the window.

#include "game.h"

#include <cmath>
#include <initializer_list>

namespace draw
{
// A width of W window heights as a fraction of the window's width.
inline float wide(float w)
{
  return w * game::aspect();
}

inline uint32_t fade(uint32_t rgba, float a)
{
  const float v = float(rgba & 0xFF) * (a < 0.f ? 0.f : a > 1.f ? 1.f : a);
  return (rgba & 0xFFFFFF00u) | uint32_t(v + 0.5f);
}

// W and H in window heights, the corners cut off round by R.
inline void box(float x, float y, float w, float h, float r, uint32_t rgba)
{
  if (r <= 0.f)
    return drawRect(x, y, wide(w), h, rgba);
  float p[48];
  int n = 0;
  const float cx[4] = {w - r, r, r, w - r}, cy[4] = {h - r, h - r, r, r};
  for (int c = 0; c < 4; ++c)
    for (int i = 0; i < 6; ++i)
    {
      const float a = (float(c) + float(i) / 5.f) * 1.5707963f;
      p[n++] = x + wide(cx[c] + r * std::cos(a));
      p[n++] = y + cy[c] + r * std::sin(a);
    }
  drawPoly(p, n / 2, rgba);
}

// Points from (X, Y), in window heights.
inline void shape(float x, float y, std::initializer_list<float> pts, uint32_t rgba)
{
  float p[32];
  int n = 0;
  for (float v : pts)
  {
    if (n == 32)
      break;
    p[n] = n % 2 ? y + v : x + wide(v);
    ++n;
  }
  drawPoly(p, n / 2, rgba);
}
}
