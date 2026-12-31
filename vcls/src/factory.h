#pragma once

// The game's own siren and horn, tone by tone. Script fiber only.
//
// The game sounds the siren of the car you drive from its horn button and the left stick: nothing held is the wail,
// the button held a second tone, both held a third, the stick up alone the manual siren, the stick down the horn. VCLS
// holds them for you, by changing the few instructions that read them. Found out by ViceNativeELS (MIT, by
// paulohenriquekavasouza); only on game build 1.0.2.1, and only while its code there is as expected.

#include "game.h"

namespace factory
{
enum Tone
{
  None,
  First, // the wail
  Second,
  Third,
  Manual
};

struct Want
{
  int tone = None;
  bool horn = false;
  bool ownHorn = false; // VCLS has the game's horn button: held, it doesn't switch the lights on
};

// FALSE: only the first tone can be had, by unmuting the siren.
bool available();
// V has a siren the game can sound. A car's kit can bring it a moment after the car.
bool has(const Vehicle& v);
// Once a frame for the car you drive. TRUE while its siren has to be heard: the lights on, the siren not muted.
bool drive(const Vehicle& v, const Want& w, bool sounding, double now);
// Nothing is held any more and the game's code is as it was. Any thread, no game function in it.
void release();
// The game's horn button isn't answered by the game now: VCLS holds it.
bool holdsButton();
// That button is down for the horn: let go, it was no tap, which is the game's siren switch.
void noTap();
}
