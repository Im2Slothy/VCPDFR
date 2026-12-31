#pragma once

// The pictures VCLS carries inside: its control head, and Luxart's panel. And Luxart's button sounds.

#include "headlayout.h"

#include <string>

namespace art
{
enum Part
{
  Siren,
  Horn,
  Takedown,
  Lock,
  Slide,
  Strip, // the traffic advisor's lamps: only ever off
  kParts
};

// Puts the pictures in FOLDER. Luxart's are laid out as in its textures folder, and those already there stay: they may
// be yours. The control head's go in "head"; your own head\\logo.png there takes the place of its logo. Then reads the
// button sounds.
void load(const std::wstring& folder);
void loadSirens(); // the recordings of a real siren (assets/whelen), to the settings: before config::load()
bool headReady(); // every picture of the control head can be drawn
int head(head::Id id, bool big); // BIG is 1060 wide, the other half of that
bool ready(); // the same of Luxart's panel
// The numbers drawImage takes.
int background();
int picture(Part p, bool night, bool on);
}
