#pragma once

// The third eye, as ox_target has it: hold Alt on foot, look at someone, right-click for what you can do with them,
// left-click one. It shows the same actions as the command panel (right mouse without Alt), from the same place.
#include "police.h"

namespace thirdeye
{
using Actions = std::vector<contacts::ContextAction>;

struct Source
{
  std::function<Actions(const Ped&)> actions;                    // what you can do with this person now
  std::function<void(const Ped&)> more;                          // their full menu; not called for a body or an officer
  std::function<bool(const Ped&)> hasMore;
  std::function<std::string(const Ped&)> name;
  // Evidence on the ground: which one is under the pointer (0 none), where it is, its name and what you can do with it.
  std::function<int(float, float)> spotAt;
  std::function<bool(int, Vector3*)> spotPos;
  std::function<std::string(int)> spotName;
  std::function<Actions(int)> spotActions;
  std::function<Actions(const Vehicle&)> carActions; // what you can do with a car, whoever it belongs to
};
void setSource(const Source& source);

void tick(double now);
void draw(double now);
bool up();   // the eye or its list is on screen
void clear();
}
