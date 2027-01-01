#pragma once

#include "game.h"

namespace emsstretcher
{
enum class State { Empty, SettingUp, Parked, Pushing, Placing, Loading, Loaded, Failed };
enum class Action { None, Push, Park, PlacePatient, LoadAmbulance };

State state();
void setup();
void clear();
void tick(double now);
Action available(bool treated);
const char* label(Action action);
bool perform(Action action, bool treated);
bool byPatient();
int passengerSeat();
} // namespace emsstretcher
