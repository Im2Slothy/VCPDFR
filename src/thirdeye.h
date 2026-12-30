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
};
void setSource(const Source& source);

void tick(double now);
void draw(double now);
bool up();   // the eye or its list is on screen
void clear();
}
