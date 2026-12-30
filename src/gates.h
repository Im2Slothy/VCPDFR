#pragma once

// The gates of a police station open for your police car (gates.cpp).

namespace gates
{
extern bool enabled; // [Settings] Station gates
void tick(double now);
void clear();
void saveSettings();
void reload();
} // namespace gates
