#include "extras.h"

#include <cmath>

namespace extras
{
namespace
{
// Which of N steps of EACH seconds it is.
int step(double now, double each, int n)
{
  return int(std::fmod(now / each, double(n)));
}
}

bool flashOn(double now)
{
  return step(now, 0.2, 2) == 0;
}

std::vector<Lamp> lamps(const bool (&on)[kLights], const Body& b, double now, float bright, control::Signals::State signal)
{
  std::vector<Lamp> out;
  const float midX = (b.left + b.right) * 0.5f, midY = (b.back + b.front) * 0.5f;
  auto white = [&](float x, float y, float z, float range, float power) {
    if (bright > 0.f)
      out.push_back({x, y, z, 255, 244, 224, range, power * bright});
  };
  // These light every way, so they stand clear of the car: one by it, one further out.
  for (const bool left : {true, false})
  {
    const float side = left ? b.left : b.right, way = left ? -1.f : 1.f;
    const bool alley = on[left ? AlleyLeft : AlleyRight];
    if (alley || on[Scene])
      white(side + way * 3.f, midY, b.top + 0.6f, 20.f, 6.f);
    if (alley)
      white(side + way * 8.5f, midY, b.top + 1.f, 28.f, 9.f);
  }
  if (on[Scene])
  {
    white(midX, b.front + 3.5f, b.top + 0.6f, 20.f, 6.f);
    white(midX, b.back - 3.5f, b.top + 0.6f, 20.f, 6.f);
  }

  // Down the side at the sill, front to back: red, then blue.
  if (on[TracerLeft])
  {
    constexpr int kSteps = 6, kDark = 2;
    const int at = step(now, 0.07, 2 * (kSteps + kDark)), i = at % (kSteps + kDark);
    const bool red = at < kSteps + kDark;
    if (i < kSteps)
      out.push_back({b.left - 0.5f, b.front - (b.front - b.back) * (float(i) + 0.5f) / float(kSteps), b.bottom + 0.4f,
                     red ? 255 : 30, red ? 25 : 70, red ? 20 : 255, 7.f, 5.f});
  }
  // Amber behind the car, running the way you signal, else from the middle to both sides.
  if (on[TracerRear])
  {
    constexpr int kSteps = 5, kDark = 2;
    const int i = step(now, 0.11, kSteps + kDark);
    const float half = (b.right - b.left) * 0.5f, to = float(i) / float(kSteps - 1);
    auto amber = [&](float x) { out.push_back({midX + x, b.back - 0.8f, b.top, 255, 140, 10, 9.f, 5.f}); };
    if (i >= kSteps)
      ;
    else if (signal == control::Signals::Left)
      amber(half - 2.f * half * to);
    else if (signal == control::Signals::Right)
      amber(2.f * half * to - half);
    else
      amber(-half * to), amber(half * to);
  }
  // Ahead, behind the windscreen: a double flash on each side in turn, as VCPDFR draws it on its units.
  if (on[InnerEdge])
  {
    const int i = step(now, 0.075, 8);
    if (i == 0 || i == 2)
      out.push_back({midX - 0.5f, b.front + 0.9f, b.top - 0.2f, 255, 25, 20, 14.f, 6.f});
    else if (i == 4 || i == 6)
      out.push_back({midX + 0.5f, b.front + 0.9f, b.top - 0.2f, 30, 70, 255, 14.f, 6.f});
  }
  return out;
}
}
