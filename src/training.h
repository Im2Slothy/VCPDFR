// The guided first shift with your training officer (training.cpp, trainingrules.h). Kept in training.ini.
#pragma once

#include "ui.h"

namespace training
{
void tick(double now);
void clear();
bool underWay(); // a lesson is going on
bool quiet();    // ... and dispatch leaves you alone for it
bool finished(); // you've been signed off
void rows(ui::Items& items); // for the career page
void open();
} // namespace training
