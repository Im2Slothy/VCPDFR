#pragma once

// The detective's cases in the game (detective.cpp): the scene, the people, the lab and the judge. What the case is, who did
// it and what each of them says comes from casefile.h. An open case is kept in detective.txt and goes on next time.

#include "police.h"
#include "ui.h"

namespace detective
{
void tick(double now);
void clear();
bool open();                                   // there's a case you're working on
std::vector<callouts::Person> people();        // for their name plates
std::vector<contacts::ContextAction> actions(const Ped& p); // what you can ask or do with somebody of the case
bool statusLine(std::string* title, std::string* where);
// Somebody was booked. TRUE: it's about the case, and the prosecutor has it (no ordinary hearing).
bool booked(const std::string& name);
void openBoard();                              // the case board
void addRows(ui::Items& items);                // on the police menu's first page
int badge();                                   // things that came in and you haven't looked at
} // namespace detective
