#pragma once

#include "emsrules.h"
#include "ui.h"

namespace emsview
{
void reset();
void block();
void input(const ems::Drill& drill, int treatment, const ui::Items& items, int* selected, input::Nav* nav);
void draw(const ems::Drill& drill, int treatment, const ui::View& view);
} // namespace emsview
