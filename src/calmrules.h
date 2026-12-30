// A stranger who goes for you on duty though you never touched them (you looked at them, or bumped their car): the game
// makes passers-by like that. They're talked down. A bump counts for nothing: the game calls it a blow from you when you
// brush somebody while you hold a suspect down. Nothing of the game in here.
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
  int tries = 0, hits = 0; // hits: how often you touched them
  double last = -1e9, lastHit = -1e9;
};
enum class Blow
{
  None,
  Tap, // you bumped into them, or hit them once
  Hard // you shot them, or beat them up
};

constexpr int kTries = 8;
constexpr int kTaps = 3;            // so many in a row and you mean it
constexpr double kTapsFor = 8.0;    // s between two of them in a row at most
constexpr int kHard = 40;           // health they've lost
constexpr double kBetween = 1.2;   // s one try gets
constexpr double kForget = 60.0;   // s after which they start with a clean slate
constexpr double kKeepCalm = 25.0; // s they take no notice of what goes on around them

inline Do step(Stranger& s, Blow blow, double now)
{
  if (blow == Blow::Hard)
    return Do::Fight;
  if (blow == Blow::Tap)
  {
    s.hits = now - s.lastHit > kTapsFor ? 1 : s.hits + 1;
    s.lastHit = now;
  }
  if (s.hits >= kTaps && now - s.lastHit < kForget)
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
