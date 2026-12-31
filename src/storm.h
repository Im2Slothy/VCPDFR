// The hurricane (storm.cpp, stormrules.h): on its way, overhead, gone. Kept in storm.ini, so it goes on next shift.
#pragma once

#include "ui.h"

namespace storm
{
extern bool enabled; // vcpdfr.ini hurricanes: they come by themselves now and then
void saveSettings();
void load();
void tick(double now);
void clear();        // off duty, or the mod stops: the sky is the game's again
void shiftStarted();
int now();           // for the scenes: 0 none, 1 on its way, 2 overhead, 3 gone (oddrules.h)
float pace();        // how long till the next call, against usual
void played(const std::string& scene, const std::string& how); // one of its scenes ended
bool had(const std::string& scene);                           // ... already, in this storm
void rows(ui::Items& items); // for the page with what's going on
std::string line();          // "Hurricane Agnes: overhead", or ""
} // namespace storm
