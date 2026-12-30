#pragma once

// How the start-of-shift screen looks (shiftpanel.cpp): the choices down the left of the picture, and the cover while you
// are on your way. Only drawing: what the choices are and what they do is in shiftscreen.cpp.

#include <string>

#include "ui.h"

namespace shiftpanel
{
struct Info
{
  std::string callsign;
  std::string rank, next; // career mode: your rank, and what's left to the next one ("": career mode is off)
  float part = 0.f;       // of the way there
  std::string busy;       // what's still being brought into the picture ("": nothing)
  bool canLook = false;   // the picture is there: the stick or the mouse turns it
  std::string place;      // the station it's at, in full ("": where you stood)
  int number = 0, of = 0; // the agency's in the list
  std::string name, line; // who or what the camera looks at, and a line under it
};
// A page of choices. Its first row is the agency, set as the headline; its last one the button that starts the shift. A
// header row is a small heading over the ones after it, a row's hint a tag beside its value ("Locked"). On a page behind that one the first row is only a headline and the
// button goes back; its rows are closer together when there are many. SHADE: 0..1, how far the picture behind it is still
// covered.
void draw(const ui::View& view, const Info& info, float shade, double now);

// The whole window dark, with where you're going.
struct Cover
{
  std::string title, callsign, line;
};
void cover(const Cover& c, float alpha, double now);

float aspect(); // the window's width over its height
void redraw();  // the last picture again, while the main script waits
void clear();
} // namespace shiftpanel
