#pragma once

// The Leonida Ledger (paper.cpp, paperart.h): the morning's front page about what you did, a little into your shift.

namespace paper
{
void tick(double now);
void draw(double now);
bool showing();
void open(); // the last days again, from the menu
bool news(); // there is something to read
void clear();
extern bool enabled;
void loadSettings();
void saveSettings();
} // namespace paper
