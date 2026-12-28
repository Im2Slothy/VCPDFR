// When the LT command panel stays shut, and when a press on it doesn't count. Nothing of the game in here.
//
// On a controller the panel's "do it" is the button that tackles a runner (LT + A), and the one you sprint with: with the
// panel up in a foot chase, a tackle a step out of reach did whatever came first in the list ("Call medic").
#pragma once

namespace panelrules
{
constexpr float kChase = 30.f;  // a runner on foot this near: you're chasing them
constexpr float kBeside = 3.f;  // someone of yours this near can still be dealt with meanwhile
constexpr double kSettle = 0.7; // s: a press this soon after the list changed under your thumb was meant for the old one

struct Facing
{
  bool runner = false; // they're running from you (or fighting you)
  bool onFoot = true;
  bool yours = false;  // stopped by you, or in custody
  float away = 0.f;    // m from you
};

// NEAREST: the nearest runner on foot, m from you (big: none).
inline bool shows(const Facing& f, float nearest)
{
  if (f.runner && f.onFoot)
    return false;
  return nearest > kChase || (f.yours && f.away < kBeside);
}

class Guard
{
public:
  void changed(double now) { until_ = now + kSettle; }
  bool ready(double now) const { return now >= until_; }

private:
  double until_ = -1.0;
};
} // namespace panelrules
