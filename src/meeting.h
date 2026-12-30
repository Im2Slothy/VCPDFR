#pragma once

// Someone who remembers you comes over (meeting.cpp): what they say and do, and what you can say back. One at a time.
// Who remembers you, and for what, is town.cpp's; how such a talk goes is meetrules.h.

#include "meetrules.h"
#include "police.h"

namespace meeting
{
enum class End
{
  None,     // still going on
  Missed,   // it never came to it
  Friendly, // they've said thanks
  Settled,  // talked down
  Angry,    // they left it at that
  Fought    // it came to blows, or to guns
};

// violent FALSE: whatever happens, they don't lay a hand on you.
void begin(const Ped& p, const townrules::Resident& who, meetrules::Act act, bool violent, long long wallNow);
bool on();
Ped with();
// Every tick; how it ended, once.
End tick(double now);
std::vector<contacts::ContextAction> actions(const Ped& p); // what you can say to them now
bool spoken(const Ped& p, const std::string& words); // you said that to them in your own words: taken as one of these
std::vector<callouts::Person> people();                     // for their name plate
bool threat(const Ped& p);                                  // with a hand in their jacket: nothing else to ask them now
// "Drop it! Hands up!" to someone who came with a gun. FALSE: that isn't them. *gaveUp: they did.
bool demandSurrender(const Ped& p, bool* gaveUp);
void clear();
} // namespace meeting
