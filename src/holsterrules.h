// When a weapon that belongs on your belt is put back there (holster.cpp, tested by itself: nothing of the game in here).
//
// The game shows a holstered weapon by itself, at a place on the body. Emptying the hand for an animation can lose it: it's
// still yours, but it hangs nowhere until you draw it and put it away again. This watches for that and says what to do.
#pragma once

namespace holsterrules
{
constexpr double kSettle = 0.5;    // gone this long before anything's done (the game puts weapons away by itself)
constexpr double kArrive = 1.0;    // and this long after getting out of a car, up from the ground and the like
constexpr double kUnseenSettle = 0.2, kUnseenArrive = 0.3; // the same when it hangs there unseen: the game leaves it so
constexpr double kBetween = 0.4;   // one try to the next
constexpr double kTwin = 0.4;      // in the hand this long and still on the belt: that one is hidden
constexpr double kRest = 60.0;     // it won't stay: left alone this long, or until you've had it in your hand
constexpr double kOften = 20.0;    // put back kMany times in this many seconds: something keeps taking it away
constexpr int kMany = 4;

enum class Do
{
  Nothing,
  Show,   // it hangs there unseen
  Place,  // hang it there
  Redraw, // into the hand and away again, at once: what you'd do yourself
  Cover,  // it's in your hand and on the belt too: hide that one
  GiveUp
};

inline const char* name(Do d)
{
  switch (d)
  {
  case Do::Show: return "shown again";
  case Do::Place: return "hung there again";
  case Do::Redraw: return "drawn and put away again";
  case Do::Cover: return "hidden";
  case Do::GiveUp: return "given up";
  default: return "nothing";
  }
}

struct Seen
{
  bool ok = false;        // on duty, on your feet, nothing on screen that hides you
  bool carried = false;   // it's still yours
  bool inHand = false;
  bool moving = false;    // it's being drawn or put away, or you're at the buttons for that
  bool attached = false;  // the game says it hangs at its place
  bool object = true;     // and it's a thing in the world (true when that can't be told)
  bool shown = true;      // that can be seen (the same)
  bool taken = false;     // something else hangs there
  bool handsFree = false; // nothing in the hands
  bool calm = false;      // no animation, no fight: a draw would break nothing off
};

struct Keeper
{
  bool mayRedraw = true;

  double okAt = -1, goneAt = -1, handAt = -1, nextAt = 0, againAt = 0;
  double puts[kMany] = {-1e9, -1e9, -1e9, -1e9};
  int put = 0;
  int shows = 0, places = 0, redraws = 0; // tried since it went
  int placeBad = 0;                       // rounds that ended without it
  bool placeGood = false, everGood = false, covered = false, gaveUp = false, ours = false;
  int gaveUps = 0;
  Do last = Do::Nothing;
  // Set for one step when it hangs there again after we did something.
  bool back = false;
  double backAfter = 0;

  void fresh()
  {
    goneAt = -1;
    shows = places = redraws = 0;
  }

  // It went into the hand instead of onto the belt: not that way again.
  void placeWentWrong()
  {
    placeBad = 2;
    placeGood = false;
    last = Do::Redraw; // (which is what it came to)
  }

  Do did(Do d, double now)
  {
    if (goneAt >= 0 && shows + places + redraws == 0)
    {
      puts[put] = now;
      put = (put + 1) % kMany;
    }
    if (d == Do::Show)
      ++shows;
    else if (d == Do::Place)
      ++places;
    else if (d == Do::Redraw)
      ++redraws;
    last = d;
    ours = true;
    nextAt = now + kBetween;
    return d;
  }

  Do stop(double now)
  {
    if (places > 0 && !placeGood)
      ++placeBad;
    gaveUp = true;
    ++gaveUps;
    againAt = now + kRest;
    fresh();
    return last = Do::GiveUp;
  }

  Do step(const Seen& s, double now)
  {
    back = false;
    if (!s.ok || !s.carried)
    {
      okAt = handAt = -1;
      gaveUp = false; // out of a car or up from the ground the game hangs everything anew: worth another try
      fresh();
      return Do::Nothing;
    }
    if (okAt < 0)
      okAt = now;
    if (s.moving)
    {
      goneAt = handAt = -1;
      return Do::Nothing;
    }
    if (s.inHand)
    {
      fresh();
      gaveUp = false;
      if (handAt < 0)
        handAt = now;
      // (Only when we hung it there: the game takes its own away.)
      if (ours && !covered && s.attached && s.object && s.shown && now - handAt > kTwin)
      {
        covered = true;
        return Do::Cover;
      }
      return Do::Nothing;
    }
    handAt = -1;
    if (s.attached && s.object && covered)
    {
      covered = false;
      if (!s.shown)
        return Do::Show; // out of the hand: seen again at once
    }
    if (s.attached && s.object && s.shown)
    {
      everGood = true;
      if (goneAt >= 0 && shows + places + redraws > 0)
      {
        back = true;
        backAfter = now - goneAt;
        if (last == Do::Place)
          placeGood = true, placeBad = 0;
        else if (places > 0 && !placeGood)
          ++placeBad;
      }
      fresh();
      return Do::Nothing;
    }
    if (s.taken)
    {
      fresh();
      return Do::Nothing;
    }
    if (gaveUp && now < againAt)
      return Do::Nothing;
    if (!everGood && gaveUps >= 2)
      return Do::Nothing; // never seen on the belt at all: what the game says of it can't be trusted
    if (goneAt < 0)
      goneAt = now;
    const bool unseen = s.attached && s.object;
    if (now - goneAt < (unseen ? kUnseenSettle : kSettle) || now - okAt < (unseen ? kUnseenArrive : kArrive) || now < nextAt)
      return Do::Nothing;
    if (shows + places + redraws == 0 && now - puts[put] < kOften)
      return stop(now);
    if (unseen)
    {
      // Out and in again, as you'd do: the game shows it then. Telling it to show the place did nothing (a session's log).
      if (mayRedraw && redraws < 2)
        return s.calm && s.handsFree ? did(Do::Redraw, now) : Do::Nothing;
      return shows < 2 ? did(Do::Show, now) : stop(now);
    }
    if (placeBad < 2 && places < 2)
      return did(Do::Place, now);
    if (!mayRedraw || redraws >= 2)
      return stop(now);
    if (s.calm && s.handsFree)
      return did(Do::Redraw, now);
    return Do::Nothing; // at the end of the animation
  }
};
} // namespace holsterrules
