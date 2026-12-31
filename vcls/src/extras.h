#pragma once

// The work and warning lights the game has nothing for: where they stand around the car, and which are lit now. Only
// numbers, drawn by game.cpp.

#include "control.h"

#include <vector>

namespace extras
{
enum Light
{
  AlleyLeft,
  AlleyRight,
  Scene,
  TracerLeft,
  TracerRear,
  InnerEdge,
  kLights
};

// The car's size, from its middle: x to the right, y ahead, z up.
struct Body
{
  float left = -1.f, right = 1.f, back = -2.5f, front = 2.5f, bottom = -0.5f, top = 1.f;
};

struct Lamp
{
  float x, y, z;
  int r, g, b;
  float range, power;
};

// BRIGHT: of the white ones, 1 as they come. SIGNAL: the way the lights behind the car run.
std::vector<Lamp> lamps(const bool (&on)[kLights], const Body& body, double now, float bright,
                        control::Signals::State signal);
bool flashOn(double now); // the flashing high beams, now
}
