#pragma once

// What a row of the MDT shows beside its words (mdt.cpp draws it): a person, a car, a bag of evidence or a call. On a row
// it fills the right side while the row is picked. On a page's first heading it fills the page, with the rows under it as
// buttons. The police menu, which has no room for it, shows the row as it is.

#include "hud.h"

#include <cstdint>
#include <string>
#include <vector>

namespace mdt
{
struct Card
{
  enum class Kind
  {
    Person,
    Car,
    Bag,
    Call
  } kind = Kind::Person;

  // The wide line on top: in words, the colour only says it again.
  enum class Verdict
  {
    None,
    Clear,
    Caution,
    Stop
  } verdict = Verdict::None;
  std::string word, why;

  std::string title;              // the name, the car, the call
  std::vector<std::string> lines; // under it, the first one brighter
  std::string next;               // what pressing the row does, as a button ("" nothing)

  struct Fact
  {
    std::string label, value, under;
    uint32_t chip = 0; // on this colour
    std::string opens; // a click on it presses the row of the page with this name
  };
  std::vector<Fact> facts;
  std::vector<std::string> log; // on their own page: what happened with them, the last first

  bool woman = false;    // Person: which drawing stands in for the photo
  hud::PlateCard plate;  // Car

  // Bag: its label, how far it is, and what came of it.
  int number = 0;
  std::string item, caseNumber, found, where, when, by;
  std::vector<std::string> steps;
  int done = 0;             // of those
  float progress = -1.f;    // of the next one, 0 to 1 (below 0: it isn't being worked on)
  std::string state;        // in the list
  std::string result, about;
  bool good = false; // it leads to somebody
};
} // namespace mdt
