#pragma once

// The pointer that presses the panel's keys: by the mouse, the right stick, the arrow keys or the d-pad.

#include "hud.h"

namespace point
{
struct Press
{
  control::Fn hit = control::Fn::None;  // pressed just now
  control::Fn held = control::Fn::None; // and still is
  int wheel = 0;                        // notches of the mouse wheel, up is more
};

bool on();
void close();
// Its own key, every frame: a tap shows it or takes it away, held longer it is there for that long.
void key(bool pressed, bool held, double now);
// Every frame it is on: moves it, and keeps the mouse from the game.
Press tick(const std::vector<hud::Area>& areas, double now);
void show(hud::Shown* s); // where it is and what is under it
}
