#pragma once

// Your car and what's in it, in the police menu and the third eye (repair.cpp): the car repaired behind a dark window, as on your way to it at the
// start of a shift, and your ammo and health refilled.

#include "ui.h"

namespace repair
{
void addRows(ui::Items& items);
void start();          // repairs the car you're in or stand near, or says why not
void refill();         // your ammo and health, in a car or at your patrol car
bool up();             // the window is dark, or on its way there or back: no menu, hints, status bar or hotkeys
void tick(double now);
void after();          // draws the cover, over everything VCPDFR drew before it
void redraw();         // the same, while the main script waits
void clear();          // nothing in here waits (also run before a reload)
} // namespace repair
