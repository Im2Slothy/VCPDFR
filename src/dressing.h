#pragma once

// The same person again tomorrow (dressing.cpp): what somebody wears and how their body is shaped, written down as text, and
// put back on somebody the game makes new. Tried in the game with the test drive: 27 of 27 pieces, 160 of 160 body controls.

#include "game.h"

#include <functional>
#include <string>
#include <vector>

namespace dressing
{
struct Piece
{
  uint32_t item = 0, slot = 0;
  uint8_t key[12] = {};
  bool hasKey = false;
};
struct Notes
{
  uint64_t model = 0;
  std::vector<Piece> worn;
  std::vector<std::pair<uint32_t, float>> body;
  bool empty() const { return worn.empty(); }
};
std::string text(const Notes& n);          // one line
bool read(const std::string& s, Notes* n); // FALSE: that isn't one
bool take(const Ped& p, Notes* n);         // FALSE: they aren't dressed yet

// ---- On the builder (these wait) ----
using Going = std::function<bool()>; // FALSE: never mind any more
void waitDressed(const Ped& p, const Going& going);
int put(const Ped& p, const Notes& n, const Going& going); // how many of the pieces are on them now
// Somebody standing there, out of the world's way, looking like NOTES when there are any. Taken over by nobody else.
Ped make(uint64_t model, Vector3 at, float heading, const Notes& n, const Going& going);
} // namespace dressing
