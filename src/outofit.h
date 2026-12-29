#pragma once

// Somebody who's on the ground for more than a stumble (shot, tased, knocked out) is no threat to anybody while they lie
// there: officers neither shoot at them nor take cover from them. Back on their feet, they count again.

#include "game.h"

#include <algorithm>
#include <vector>

// Asked again and again while it matters (a gap of 3 s and it's counted anew).
inline bool outOfIt(const Ped& p, double now)
{
  constexpr double kStumble = 1.5;
  struct Down
  {
    Ped ped;
    double since, asked;
  };
  static std::vector<Down> s_down;
  const auto it = std::find_if(s_down.begin(), s_down.end(), [&](const Down& d) { return d.ped == p; });
  if (!game::exists(p) || !(game::ragdoll(p) || game::knockedOut(p)))
  {
    if (it != s_down.end())
      s_down.erase(it);
    return false;
  }
  if (it == s_down.end())
  {
    if (s_down.size() >= 48)
      s_down.erase(s_down.begin());
    s_down.push_back({p, now, now});
    return false;
  }
  if (now - it->asked > 3.0)
    it->since = now;
  it->asked = now;
  return now - it->since > kStumble;
}
