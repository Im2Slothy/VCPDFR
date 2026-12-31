// The ticket pad in your hand (ticket.cpp, ticketrules.h).
#pragma once

#include "game.h"
#include "ticketrules.h"

#include <functional>
#include <string>
#include <vector>

namespace ticket
{
extern bool byHand; // vcpdfr.ini ticket_by_hand: 0 is a list in the menu
void saveSettings();
void load();
// The pad comes up for WHO. SEEN: what you have something for. DONE: signed (or not) and handed over.
using Done = std::function<void(const ticketrules::Line& what, ticketrules::How how, bool signedIt)>;
void open(const Ped& who, bool driving, const std::vector<std::string>& seen, const std::string& plate, Done done);
bool up();
void tick(double now); // before ui::tick
void clear();
} // namespace ticket
