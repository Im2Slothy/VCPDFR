#pragma once

// The siren box on screen, as a full controller or a compact VCLS bar.

#include "control.h"

#include <string>
#include <vector>

namespace hud
{
struct Shown
{
  control::Box box;
  control::Signals::State signals = control::Signals::None;
  bool locked = false;
  bool lit[int(control::Fn::Count)] = {}; // the keys that are nothing to the siren
  int pattern = 0;                        // of the light bar, chosen by you
  bool pointer = false, pressed = false;
  float pointerX = 0, pointerY = 0;       // in fractions of the window
  control::Fn over = control::Fn::None;   // what the pointer is on
  std::string key;                        // the keyboard's key for that
};
void draw(const Shown& s, double now);
// What can be pressed on the panel, and where: in fractions of the window.
struct Area
{
  control::Fn fn;
  float x, y, w, h;
};
std::vector<Area> areas();
control::Fn keyOf(int tone); // the key of the control head a tone lights
// Where it stands: by the bottom right, or where Luxart's stands in FiveM.
enum Place
{
  BottomRight,
  AsInFiveM,
  Elsewhere
};
Place place();
void put(Place p);
// Moving it with the arrow keys. TRUE while that goes on; NAV works it.
void startMoving();
bool moving();
void move();
}
