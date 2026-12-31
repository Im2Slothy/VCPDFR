#pragma once

// The job you work this shift in: patrol, detective or the air unit (jobs.cpp, jobrules.h). Kept in jobs.ini, apart from the
// career: whoever only wants to patrol never notices it.

#include "jobrules.h"
#include "ui.h"

#include <functional>

namespace jobs
{
jobrules::Job now();
bool is(jobrules::Job j); // on duty, in this job
void choose(jobrules::Job j);
void next(int by); // on the start of shift screen
int points(jobrules::Job j);
int level(jobrules::Job j);
std::string title(); // of the one you're in, as good as you are at it
// You did well (WHY goes with it on screen). Says so when it takes you up a level.
void reward(jobrules::Job j, int points, const std::string& why);
void rows(ui::Items& items); // for the career page
} // namespace jobs
