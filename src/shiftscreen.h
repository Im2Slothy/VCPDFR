#pragma once

// The start-of-shift screen (shiftscreen.cpp): your officer beside their car, and what you choose for the shift.

namespace shiftscreen
{
bool usable();         // on in vcpdfr.ini, and this game build has a camera for it
void open();           // from the police menu, or from the sergeant
bool up();             // open, or on the way from it into the shift
void tick(double now); // before ui::tick, which works its page
void after();          // after ui::tick
void redraw();         // the last picture again, while the main script waits
void clear();          // everything it made away, and you back where you stood: no waiting
void reload();
void keepInput(); // this frame, nothing you press is the game's (the window is dark)
} // namespace shiftscreen
