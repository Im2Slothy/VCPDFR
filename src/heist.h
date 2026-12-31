#pragma once

// Bank robberies, armored trucks and hold-ups with people inside (heist.cpp, heistrules.h): calls dispatch sends like any
// other, played by VCPDFR itself. The crews are kept in heists.txt: whoever gets away comes back.

#include "game.h"
#include "ui.h"

#include <string>

namespace heist
{
constexpr int kFirst = 9000; // the numbers of these calls among the scripted ones (api.cpp)
bool can(int script);
bool pick(int script, Vector3* at, float* heading);
bool approach(int script);
void onScene(int script);
void run(int script);
void ended(int script, const char* outcome);

void asked(); // you picked one yourself: no pause since the last
void tick(double now); // puts the calls on dispatch's list
void clear();
extern bool enabled; // vcpdfr.ini robberies
void saveSettings();
void crewRows(ui::Items& items); // who they are and who is still out there (crews.cpp has the page)
} // namespace heist
