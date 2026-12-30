#pragma once

#include "wraithstate.h"

// The Wraith ARS 2X look of the traffic radar and the plate reader (wraith.cpp).
namespace wraith
{
extern int look; // vcpdfr.ini radar_look: 0 VCPDFR's own, 1 Wraith ARS 2X
extern int size; // vcpdfr.ini radar_size: percent, for either look
constexpr int kSmallest = 40, kBiggest = 160;
void load();
void saveSize();
// The other look, from now on.
void change();
std::string name(); // "WRAITH ARS 2X"
// It's the look you chose, and it can be drawn here.
bool on();

// Where something was drawn, in fractions of the screen.
struct Place
{
  float x = 0, y = 0, w = 0, h = 0;
};
// The radar, bottom right. FALSE while it's being made (a few frames, the first time).
bool radar(const wraithart::Radar& r, Place* at);
// The plate reader, standing on the radar.
void reader(const wraithart::Reader& r, const Place& radarAt);

// Its sounds, in place of VCPDFR's.
void soundPower(bool on);
void soundLock(int side, bool closing); // a beep, then "front, closing": side 0 front, 1 rear
void soundRelease();
void soundHit();
} // namespace wraith

namespace platereader
{
// What its two windows show. FALSE: it isn't on, or a card you're holding takes its place.
bool windows(wraithart::Reader* out);
} // namespace platereader
