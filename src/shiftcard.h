// Today's goal and the report card of each shift (shiftcard.cpp, shiftrules.h). Career mode only. Kept in shifts.txt.
#pragma once

#include "ui.h"

#include <string>
#include <vector>

namespace shiftcard
{
void started();
void tick(double now);
// The shift is over; COUNTED: it was long enough to be one.
void ended(bool counted, int minutes);
std::vector<std::string> lines(); // of the one that just ended, for the end of watch ({}: no card)

// ---- What happened ----
void booked(bool proven);
void rights();
void ticket(bool backed);
void bagged();
void bolo();
void lead();
void complaint();

bool goal(std::string* what, int* have, int* need); // today's, for plugins: FALSE when there's none
void goalRow(ui::Items& items);
void cardsRow(ui::Items& items); // a link to the last twenty
} // namespace shiftcard
