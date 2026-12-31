#pragma once

// The odd calls: scenes with people, animals and things in them that you talk to and deal with by hand (odd.cpp, oddrules.h).
// What happens in each is written in text files (situations/), built into the mod; a player's own go in the mod's folder.

#include "game.h"
#include "police.h"
#include "ui.h"

#include <string>
#include <vector>

namespace odd
{
constexpr int kFirst = 10000; // the numbers of these calls among the scripted ones (api.cpp)
extern const char* const kSource;
bool can(int script);
bool stormy(int script); // one of the hurricane's
bool pick(int script, Vector3* at, float* heading);
bool approach(int script);
void onScene(int script);
void run(int script);
void ended(int script, const char* outcome);

void asked();          // you picked one yourself: any hour, seen or not
void tick(double now); // puts the calls on dispatch's list, and tidies up what the last one left
void draw(double now); // the marks on things, tempers, the needle
void clear();
std::vector<callouts::Person> people(); // who has something to say
void rows(ui::Items& items);            // the odd calls by kind, to choose one from, with the endings you've seen
extern bool enabled;                    // vcpdfr.ini odd_calls
void saveSettings();
} // namespace odd
