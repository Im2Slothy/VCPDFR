#pragma once

// At the station: officers of its department come out for your prisoners, take them by the arm and walk them in
// (booking.cpp, bookrules.h). vcpdfr.ini booking_escort = 0: you book them in the menu and they walk in by themselves.

#include "game.h"

#include <string>

namespace booking
{
// They're booked already (from the menu): an officer comes out for them. FALSE: that can't be done here.
bool hand(const Ped& p);
// An officer is on the way to them, has them, or is walking them in.
bool has(const Ped& p);
// What the status bar says while they're on their way out ("" when nobody is).
std::string hudLine();
void tick(double now);
void clear();
void reload();
} // namespace booking

namespace contacts
{
// For booking.cpp (both in contacts.cpp): the arrest goes on file and they're no longer yours; and the way without an
// officer, someone already booked walks in alone.
void fileBooking(const Ped& p);
void walkInAlone(const Ped& p);
} // namespace contacts
