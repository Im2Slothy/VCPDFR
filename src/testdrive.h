#pragma once

// The test drive: four questions the detective and Air One plans hang on, answered in the game. Can you go into places
// and does somebody stay in there, can the same person be made again, can you ride in the helicopter, and do the street's
// cars and people stay when you're high up? Only there with vcpdfr.ini test_drive = 1. One key (test_drive_key, Page Down)
// goes on; the answers are on screen, in vcpdfr.log ("test drive: ...") and as pictures in mods\vcpdfr\testdrive.

#include "ui.h"

namespace testdrive
{
bool enabled(); // vcpdfr.ini test_drive
bool on();
void addRows(ui::Items& items); // Settings: start, start at one of the tests, stop. Nothing unless enabled
void tick(double now);
void clear(); // nothing in here waits (also run before a reload)
} // namespace testdrive
