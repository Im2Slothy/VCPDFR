// An officer's or a suspect's clip that something knocked out (your gun came up, you moved): played again from where they
// are in it, instead of giving the arrest up. Nothing of the game in here.
#pragma once

namespace cliprules
{
struct Lost
{
  double since = 0, again = 0;
  int tries = 0;
};

enum class Do
{
  Nothing,
  Again, // play it again from here
  GiveUp
};

constexpr double kNotice = 0.12, kBetween = 0.3, kGiveUp = 2.0; // s
constexpr int kTries = 6;                                       // in one arrest

// LEFT: seconds of the clip still to come.
inline Do step(Lost& l, bool playing, float left, double now)
{
  if (playing || left < 0.25f)
  {
    l.since = 0;
    return Do::Nothing;
  }
  if (l.since == 0)
    l.since = now;
  if (now - l.since > kGiveUp || (l.tries >= kTries && now - l.since > 0.5))
    return Do::GiveUp;
  if (l.tries < kTries && now - l.since >= kNotice && now - l.again >= kBetween)
  {
    ++l.tries;
    l.again = now;
    return Do::Again;
  }
  return Do::Nothing;
}
} // namespace cliprules
