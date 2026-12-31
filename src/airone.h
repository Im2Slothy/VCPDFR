#pragma once

// The air unit (airone.cpp, airrules.h): you ride in Air One and work its camera. You find them; the units on the ground go
// where you send them.

#include "ui.h"

#include "game.h"

namespace airone
{
void tick(double now);
void draw(double now); // the picture's own marks, over the game
void clear();
bool up();             // you're aboard, on your way there or back
bool camera();         // the camera has the screen
bool statusLine(std::string* title, std::string* where);
void addRows(ui::Items& items);
// Where on the ground it's happening, while you're up there (units come there, not to the sky). FALSE: you're not.
bool below(Vector3* at);
} // namespace airone
