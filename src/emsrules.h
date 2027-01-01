#pragma once

#include <array>
#include <cstddef>

namespace ems
{
enum class Region { Head, Torso, LeftArm, RightArm, LeftLeg, RightLeg };
enum class Supply { Gauze, Sutures, Tourniquet, Count };
enum class Stage { Available, Offered, EnRoute, AtScene, Transport, Complete };

inline const char* name(Region r)
{
  switch (r)
  {
  case Region::Head: return "Head";
  case Region::Torso: return "Torso";
  case Region::LeftArm: return "Left arm";
  case Region::RightArm: return "Right arm";
  case Region::LeftLeg: return "Left leg";
  case Region::RightLeg: return "Right leg";
  }
  return "";
}

inline const char* name(Supply s)
{
  switch (s)
  {
  case Supply::Gauze: return "Gauze";
  case Supply::Sutures: return "Sutures";
  case Supply::Tourniquet: return "Tourniquet";
  case Supply::Count: break;
  }
  return "";
}

struct Injury
{
  Region region;
  Supply treatment;
};

struct Call
{
  const char* title;
  const char* report;
  std::array<Injury, 2> injuries;
  int count;
};

inline constexpr Injury kUnused{Region::Head, Supply::Gauze};
inline constexpr Call kCalls[] = {
    {"Cyclist down", "A driver found a cyclist on the curb. The bike is still in the road.",
     {{{Region::LeftLeg, Supply::Gauze}, {Region::RightArm, Supply::Sutures}}}, 2},
    {"Kitchen accident", "A food truck cook cut their arm during the lunch rush. The line hasn't moved.",
     {{{Region::LeftArm, Supply::Sutures}, kUnused}}, 1},
    {"Mascot down", "The boardwalk mascot fell during a dance-off. Nobody can find the zipper on the costume.",
     {{{Region::RightLeg, Supply::Gauze}, kUnused}}, 1},
    {"Last trick of the night", "A skater tried to clear a wedding party's rental car. The photographer has footage.",
     {{{Region::RightArm, Supply::Gauze}, {Region::LeftLeg, Supply::Sutures}}}, 2},
    {"Voice under the pier", "A caller hears someone asking for help below the boardwalk. The lights are out.",
     {{{Region::Torso, Supply::Gauze}, {Region::RightLeg, Supply::Tourniquet}}}, 2},
    {"Empty driver seat", "A wrecked car is blocking a lane. A witness thinks the driver made it to the shoulder.",
     {{{Region::Head, Supply::Gauze}, {Region::LeftArm, Supply::Tourniquet}}}, 2},
    {"Bird costume dispute", "One of two people in matching bird costumes went through a patio window.",
     {{{Region::RightArm, Supply::Sutures}, kUnused}}, 1},
    {"Dark service stairwell", "Security lost radio contact with a cleaner. Their cart is still beside the door.",
     {{{Region::LeftLeg, Supply::Tourniquet}, {Region::Head, Supply::Gauze}}}, 2},
    {"Parking lot demolition", "A shopping cart race ended at a speed bump. The runner-up called dispatch.",
     {{{Region::RightLeg, Supply::Gauze}, kUnused}}, 1},
    {"Depot night shift", "A worker was hurt in a loading bay. Their coworker is waiting at the gate.",
     {{{Region::LeftArm, Supply::Tourniquet}, {Region::Torso, Supply::Gauze}}}, 2},
    {"Shrimp festival mix-up", "A festival judge slipped trying to save the trophy. The trophy made it.",
     {{{Region::LeftArm, Supply::Gauze}, kUnused}}, 1},
    {"Knock at the motel office", "A guest turned up at reception hurt and won't go back to their room.",
     {{{Region::Head, Supply::Gauze}, {Region::RightArm, Supply::Sutures}}}, 2},
};
inline constexpr int kCallCount = int(sizeof(kCalls) / sizeof(kCalls[0]));

class Drill
{
public:
  Stage stage() const { return stage_; }
  const Call& call() const { return kCalls[index_]; }
  int remaining(Supply supply) const
  {
    return supply == Supply::Count ? 0 : stock_[std::size_t(supply)];
  }
  bool treated(int injury) const
  {
    return injury >= 0 && injury < call().count && treated_[std::size_t(injury)];
  }

  bool offer(int draw)
  {
    if ((stage_ != Stage::Available && stage_ != Stage::Complete) || draw < 0 || draw >= choices())
      return false;
    const int next = last_ >= 0 && draw >= last_ ? draw + 1 : draw;
    index_ = last_ = next;
    treated_.fill(false);
    stock_.fill(2);
    stage_ = Stage::Offered;
    return true;
  }

  int choices() const { return kCallCount - (last_ >= 0 ? 1 : 0); }
  bool accept() { return advance(Stage::Offered, Stage::EnRoute); }
  bool arrive() { return advance(Stage::EnRoute, Stage::AtScene); }
  bool handoff() { return advance(Stage::Transport, Stage::Complete); }
  void cancel() { stage_ = Stage::Available; }

  bool treat(int injury, Supply supply)
  {
    if (stage_ != Stage::AtScene || injury < 0 || injury >= call().count || treated(injury) ||
        call().injuries[std::size_t(injury)].treatment != supply || remaining(supply) <= 0)
      return false;
    --stock_[std::size_t(supply)];
    treated_[std::size_t(injury)] = true;
    return true;
  }

  bool readyToLoad() const
  {
    if (stage_ != Stage::AtScene)
      return false;
    for (int i = 0; i < call().count; ++i)
      if (!treated(i))
        return false;
    return true;
  }

  bool load()
  {
    return readyToLoad() && advance(Stage::AtScene, Stage::Transport);
  }

private:
  bool advance(Stage from, Stage to)
  {
    if (stage_ != from)
      return false;
    stage_ = to;
    return true;
  }

  Stage stage_ = Stage::Available;
  int index_ = 0, last_ = -1;
  std::array<bool, 2> treated_{};
  std::array<int, std::size_t(Supply::Count)> stock_{};
};
} // namespace ems
