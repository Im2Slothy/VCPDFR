#pragma once

// When the case of a call is over, once every suspect is dealt with. Plain logic with no game calls (cases.cpp).
//
// An arrest doesn't end it: there may be the one in your cuffs to question, a witness, a victim, the scene to look over.
// It ends when nothing is left to do, when you drive off, or when nothing has happened for a long while.

#include <algorithm>

namespace caserules
{
constexpr double kSink = 8.0;       // the last answer is heard out before it closes
constexpr float kAway = 250.f;      // nearer than this you haven't left
constexpr float kFurther = 150.f;   // and only further off than you've been since: on your way back counts as staying
constexpr double kDriving = 15.0;   // for this long
constexpr double kQuiet = 600.0;    // nothing asked or found for this long
constexpr double kRemind = 300.0;   // you're told once that it's still open

struct Left
{
  bool people = false;  // a witness or the victim still has something to tell
  bool scene = false;   // it hasn't been looked over
  bool suspect = false; // someone you hold can still be asked or looked over
  bool any() const { return people || scene || suspect; }
};
struct Linger
{
  double since = 0, news = 0, away = 0;
  float nearest = 1e9f;
  bool reminded = false;
};
enum class Turn
{
  Open,
  Begins, // just now: the suspects are dealt with, and there's more to do
  Remind,
  Done,
  DroveOff,
  Forgotten
};

// Called every frame from when the last suspect is dealt with. OFF: how far you are from what's left. NEWS in L is when
// something last happened (an arrest, an answer, a find).
inline Turn step(Linger& l, const Left& left, float off, bool driving, double now)
{
  if (!left.any())
  {
    if (l.since == 0)
      l.since = now;
    return now - std::max(l.news, l.since) > kSink ? Turn::Done : Turn::Open;
  }
  const bool first = l.nearest > 1e8f;
  if (l.since == 0)
    l.since = now;
  l.news = std::max(l.news, first ? now : l.since);
  l.nearest = std::min(l.nearest, off);
  if (first)
    return Turn::Begins;
  if (driving && off > kAway && off > l.nearest + kFurther)
  {
    if (l.away == 0)
      l.away = now;
    if (now - l.away > kDriving)
      return Turn::DroveOff;
  }
  else
    l.away = 0;
  if (now - l.news > kQuiet)
    return Turn::Forgotten;
  if (!l.reminded && now - l.news > kRemind)
  {
    l.reminded = true;
    return Turn::Remind;
  }
  return Turn::Open;
}
} // namespace caserules
