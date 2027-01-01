#pragma once

#include "ui.h"

namespace ems
{
void reload();
void clear();
bool active();
void addClockIn(ui::Items& items);
void addRows(ui::Items& items);
void open();
void tick(double now);
} // namespace ems
