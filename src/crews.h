// The street crews (crews.cpp, crewrules.h): tips, watching them, and the big day. Kept in crews.txt.
#pragma once

#include "game.h"
#include "police.h"
#include "ui.h"

#include <string>
#include <vector>

namespace crews
{
constexpr int kFirst = 20000; // the number of the big day among the scripted calls (api.cpp)
extern bool enabled;          // vcpdfr.ini street_crews
void saveSettings();
bool can(int script);
bool pick(int script, Vector3* at, float* heading);
bool approach(int script);
void onScene(int script);
void run(int script);
void ended(int script, const char* outcome);

void tick(double now);
void clear();
void shiftStarted();
void draw(double now); // the marker over who you're watching

// Somebody in cuffs who may know them: the question to put to them ("" nobody of interest), and what they say.
constexpr const char* kAsk = "Who do you work for?";
bool worthAsking(const Ped& p);
std::string answer(const Ped& p);
void asked(const Ped& p); // they've said it

void open();                 // the page
void rows(ui::Items& items); // one row each, for the page with what's going on
int badge();                 // big days that are ready
} // namespace crews
