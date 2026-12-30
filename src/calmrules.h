// A stranger who goes for you on duty though you never touched them (you looked at them, or bumped their car): the game
// makes passers-by like that. They're talked down first. Nothing of the game in here.
#pragma once

namespace calmrules
{
enum class Do
{
  Calm,  // take the fight out of them, now
  Wait,  // just done: give it a moment to work
  Fight  // it's a real one: yours and your officers' to deal with
};

struct Stranger
{
  int tries = 0;
  double last = -1e9;
};

constexpr int kTries = 4;
constexpr double kBetween = 1.2;   // s one try gets
constexpr double kForget = 60.0;   // s after which they start with a clean slate
constexpr double kKeepCalm = 25.0; // s they take no notice of what goes on around them

inline Do step(Stranger& s, bool youHitThem, double now)
{
  if (youHitThem)
    return Do::Fight;
  if (now - s.last > kForget)
    s.tries = 0;
  if (now - s.last < kBetween)
    return Do::Wait;
  if (s.tries >= kTries)
    return Do::Fight;
  ++s.tries;
  s.last = now;
  return Do::Calm;
}
} // namespace calmrules
