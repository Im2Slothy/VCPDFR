#pragma once

// Your officer (officerlook.cpp): the person you play on duty and what they wear, piece by piece, kept from shift to shift.

#include "officerbuild.h"
#include "game.h"
#include "ui.h"

namespace officerlook
{
bool on(); // vcpdfr.ini your_officer = 0: officers as the game makes them, somebody new each shift
void load();

// Which uniform it's about. NAME: the officers' model by name; AIR: flight gear on it (agencies and women without a crew of
// their own). What's kept for it is in the picks from now on.
void choose(const std::string& name, bool air = false);
// This person in that uniform gets your officer's looks, beside everything else. WAIT TO SHOW: unseen until it's done.
void dress(const Ped& p, bool waitToShow);
void dressAs(const Ped& p, const char* name); // the same, for whoever has only the model's name
void adopt(const Ped& p);                     // after a reload: whoever you play already
void newFace();                               // the next one dressed is somebody new, and they stay
void otherFace(int by, bool* fresh);          // back and forth between those you've seen; FRESH: past the last one
bool has(const Ped& p);                       // it's this one it looks after (or none at all)
bool busy();
void keep();                                  // into officer.ini
void away();                                  // nobody is dressed any more: the helpers go
void tick(double now);

// The page: a row for each thing there is a choice of. FOCUS: what the camera looks at for each (0 all, 1 head, 2 chest, 3 legs).
void rows(std::vector<ui::Item>* items, std::vector<int>* focus, void (*face)(int by));
void check(); // the clothes check: again to stop it
std::string summary(); // "As issued", "3 changes"
} // namespace officerlook
