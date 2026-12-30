// Getting a prisoner who lies there back on their feet: what comes next. Nothing of the game in here.
//
// Knocked out is a state of its own in the game: no clip plays on someone in it, and nothing ends it unless it's told to.
#pragma once

namespace wakerules
{
constexpr double kDownFor = 1.2;  // s on the ground before anyone does something about it
constexpr double kComesTo = 0.6;  // s after they come to, in which the game may get them up by itself
constexpr double kPatience = 6.0; // s until they're put on their feet without a clip
constexpr double kGameUp = 10.0;  // s the game gets when it's getting them up
constexpr double kStands = 0.5;   // s on their feet: that's it
constexpr int kTries = 4;

enum class Do
{
  Wait,
  Wake,  // end the knockout
  Roll,  // onto their front, and up from there
  Force, // on their feet at once
  Done
};

struct Look
{
  bool knockedOut = false, lying = false, limp = false; // (limp: a ragdoll)
  bool gettingUp = false;                               // by the game itself
  bool clips = false;                                   // loaded
  bool still = false;                                   // not sliding or falling
  double in = 0;                                        // since it began
  double awake = 0;                                     // since they last were knocked out
  double up = 0;                                        // on their feet for so long
};

inline bool down(bool knockedOut, bool lying, bool limp)
{
  return knockedOut || lying || limp;
}

inline Do next(const Look& l)
{
  if (!down(l.knockedOut, l.lying, l.limp))
    return l.up >= kStands ? Do::Done : Do::Wait;
  if (l.gettingUp && !l.knockedOut)
    return l.in > kGameUp ? Do::Force : Do::Wait;
  if (l.in > kPatience)
    return Do::Force;
  if (l.knockedOut)
    return Do::Wake;
  if (l.lying && l.clips && l.still && l.awake >= kComesTo)
    return Do::Roll;
  return Do::Wait;
}
} // namespace wakerules
