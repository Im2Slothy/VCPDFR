#pragma once

// What the city remembers, one line for each thing that happened, and what the morning paper makes of it. No game calls.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace historyrules
{
enum class Kind
{
  Shift, // the end of one: how it went
  Solved,
  Cold,
  WrongMan, // you arrested somebody who hadn't done it
  Bank,     // a robbery that ended well
  BankLost, // ... that didn't
  Crew,     // the last of a crew is in
  Chase,
  Escape,
  Found, // somebody missing
  Fire,
  Air,
  Convicted,
  Odd, // an odd call: how it ended
  StormComing, // a hurricane is on its way
  Storm,       // ... and has passed
  Boss,        // the head of a street crew is in
  Count
};
struct Event
{
  long long at = 0;
  Kind kind = Kind::Shift;
  std::string who, what, where; // "Rosa Vega", "the corner store robbery", "247 - Downtown"
  bool printed = false;         // it has been in the paper
};

inline std::string clean(std::string s)
{
  for (char& c : s)
    if (c == '|' || c == '\n' || c == '\r')
      c = ' ';
  return s;
}
inline std::string write(const Event& e)
{
  char head[64];
  std::snprintf(head, sizeof(head), "%lld|%d|%d|", e.at, int(e.kind), e.printed ? 1 : 0);
  return head + clean(e.who) + "|" + clean(e.what) + "|" + clean(e.where) + "\n";
}
inline std::vector<Event> read(const std::string& text)
{
  std::vector<Event> out;
  size_t at = 0;
  while (at < text.size())
  {
    size_t end = text.find('\n', at);
    if (end == std::string::npos)
      end = text.size();
    std::string line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    std::vector<std::string> cell(1);
    for (char c : line)
      if (c == '|')
        cell.emplace_back();
      else
        cell.back() += c;
    if (cell.size() != 6)
      continue;
    Event e;
    e.at = std::atoll(cell[0].c_str());
    const int k = std::atoi(cell[1].c_str());
    if (e.at <= 0 || k < 0 || k >= int(Kind::Count))
      continue;
    e.kind = Kind(k), e.printed = cell[2] == "1";
    e.who = cell[3], e.what = cell[4], e.where = cell[5];
    out.push_back(e);
  }
  return out;
}
constexpr size_t kKept = 400;
inline void prune(std::vector<Event>& v)
{
  if (v.size() > kKept)
    v.erase(v.begin(), v.end() - std::ptrdiff_t(kKept));
}

inline int news(Kind k) // how big it is
{
  switch (k)
  {
  case Kind::Crew: return 100;
  case Kind::Solved: return 90;
  case Kind::Bank: return 85;
  case Kind::BankLost: return 80;
  case Kind::WrongMan: return 75;
  case Kind::Found: return 60;
  case Kind::Cold: return 50;
  case Kind::Fire: return 45;
  case Kind::Chase: return 40;
  case Kind::Escape: return 38;
  case Kind::Convicted: return 35;
  case Kind::Air: return 30;
  case Kind::Odd: return 42;
  case Kind::StormComing: return 95;
  case Kind::Storm: return 98;
  case Kind::Boss: return 97;
  default: return 0;
  }
}

struct Article
{
  std::string head, text, picture;
};
// The same story is told in more than one way: SEED picks.
inline Article article(const Event& e, uint64_t seed)
{
  auto one = [&](std::vector<const char*> v) { return std::string(v[size_t(seed % v.size())]); };
  const std::string who = e.who.empty() ? "a suspect" : e.who, where = e.where.empty() ? "Vice City" : e.where, what = e.what;
  Article a;
  switch (e.kind)
  {
  case Kind::Solved:
    a.head = one({"CASE CLOSED", "GOT THE RIGHT ONE", "NO LONGER A MYSTERY"});
    a.text = "Detectives have charged " + who + " over " + what + " at " + where + ". \"It was the small things,\" a source at the department says.";
    a.picture = "court";
    break;
  case Kind::Cold:
    a.head = one({"STILL NO ANSWERS", "TRAIL GOES COLD"});
    a.text = "Nobody has been charged over " + what + " at " + where + ". The file stays open, police say. Neighbors aren't so sure.";
    a.picture = "tape";
    break;
  case Kind::WrongMan:
    a.head = one({"\"I TOLD THEM IT WASN'T ME\"", "WRONG PERSON HELD"});
    a.text = who + " spent a night in a cell over " + what + ", and had nothing to do with it. The department has apologized. By letter.";
    a.picture = "court";
    break;
  case Kind::Bank:
    a.head = one({"BANK CREW WALKS OUT, HANDS UP", "ROBBERY ENDS AT THE DOOR", "NOT A CENT LOST"});
    a.text = "A robbery at " + where + " ended with the robbers in handcuffs. " + (what.empty() ? std::string("Everybody inside went home.") : what);
    a.picture = "bank";
    break;
  case Kind::BankLost:
    a.head = one({"ROBBERS GET AWAY", "GONE IN FOUR MINUTES"});
    a.text = "The robbers of " + where + " are still out there. " + (what.empty() ? std::string("Police ask anybody who saw their car to call.") : what);
    a.picture = "bank";
    break;
  case Kind::Crew:
    a.head = one({"THE LAST OF THEM", "END OF THE LINE"});
    a.text = "With " + who + " in custody, " + what + " is no more. Bank tellers all over the city are said to be sleeping better.";
    a.picture = "bank";
    break;
  case Kind::Chase:
    a.head = one({"CHASE ENDS IN HANDCUFFS", "OUT OF ROAD"});
    a.text = who + " didn't stop for the police in " + where + ". " + "It took a while, and it didn't help.";
    a.picture = "chase";
    break;
  case Kind::Escape:
    a.head = one({"HAVE YOU SEEN THIS DRIVER?", "GOT AWAY, FOR NOW"});
    a.text = who + " lost the police in " + where + " and hasn't been seen since. Police say they have a name, and patience.";
    a.picture = "chase";
    break;
  case Kind::Found:
    a.head = one({"FOUND SAFE", "\"I ONLY WENT FOR A WALK\""});
    a.text = who + ", missing since the afternoon, was spotted from the air in " + where + " and is back home.";
    a.picture = "air";
    break;
  case Kind::Fire:
    a.head = one({"SEEN FROM ABOVE", "SMOKE OVER THE CITY"});
    a.text = "A fire in " + where + " was out before it could spread. The helicopter crew saw it first.";
    a.picture = "air";
    break;
  case Kind::Air:
    a.head = one({"EYES IN THE SKY", "NOWHERE TO HIDE"});
    a.text = who + " hid well in " + where + ". Not well enough for a camera that sees heat.";
    a.picture = "air";
    break;
  case Kind::Convicted:
    a.head = one({"GUILTY", "THE COURT HAS SPOKEN"});
    a.text = who + " heard the verdict without a word: " + what + ".";
    a.picture = "court";
    break;
  case Kind::Odd:
    a.head = who;
    for (char& c : a.head)
      c = c >= 'a' && c <= 'z' ? char(c - 32) : c;
    a.text = what + (seed % 3 == 0 ? " It happened in " + where + ", where people are still talking about it." : seed % 3 == 1 ? std::string(" The officer declined to comment, and was seen smiling.") : " This was in " + where + ". Of course it was.");
    a.picture = "tape";
    break;
  case Kind::StormComing:
    a.head = who;
    for (char& c : a.head)
      c = c >= 'a' && c <= 'z' ? char(c - 32) : c;
    a.head += one({": ON ITS WAY", ": IT'S COMING HERE"});
    a.text = who + " is out at sea and heading for Vice City. People by the water are asked to pack their papers, and to stop buying all the bread.";
    a.picture = "storm";
    break;
  case Kind::Storm:
    a.head = one({"THE MORNING AFTER", "STILL STANDING", "IT CAME, IT WENT"});
    a.text = who + " passed over Vice City in the night. " + what;
    a.picture = "storm";
    break;
  case Kind::Boss:
    a.head = one({"THE ONE AT THE TOP", "CREW LOSES ITS HEAD", "DOOR OPENS, GAME OVER"});
    a.text = who + ", said to have run " + what + ", was arrested at " + where + ". The police had been putting it together for weeks.";
    a.picture = "court";
    break;
  default: break;
  }
  if (!a.text.empty() && a.text[0] >= 'a' && a.text[0] <= 'z')
    a.text[0] = char(a.text[0] - 32);
  return a;
}

// The rest of it, for the one on top of the page.
inline std::string further(Kind k, uint64_t seed)
{
  auto one = [&](std::vector<const char*> v) { return std::string(v[size_t(seed % v.size())]); };
  switch (k)
  {
  case Kind::Solved:
    return one({" Neighbors brought the detectives a key lime pie. It has been logged as evidence.", " The prosecutor calls the file \"the tidiest I've had on my desk this year\"."});
  case Kind::Cold:
    return one({" Flowers have been left outside. Anyone who saw something can call the department, day or night.", " \"Somebody knows,\" says a woman who lives across the street. \"Somebody always knows.\""});
  case Kind::WrongMan:
    return one({" A lawyer has been hired. So has a second lawyer.", " Asked who did do it, a spokesperson said that was \"a very good question\"."});
  case Kind::Bank:
    return one({" Tellers were back behind the counter an hour later. One asked for a raise.", " The street was closed until the evening. A food truck made the best of it."});
  case Kind::BankLost:
    return one({" The bank won't say how much is missing, only that it was \"mostly other people's\".", " Banks across the city have put on extra guards."});
  case Kind::Crew:
    return one({" It took the police months. \"They were good,\" one officer admits. \"Just not good enough.\""});
  case Kind::Chase:
  case Kind::Escape:
    return one({" Two mailboxes and a hot dog stand did not survive.", " Traffic was backed up to the bridge. So, nothing unusual."});
  case Kind::Found:
    return one({" The family has asked for privacy, and then invited everybody to a barbecue."});
  case Kind::StormComing:
    return one({" The shelter at the high school opens tomorrow. Bring a blanket. Leave the alligator.", " One bar on the beach is staying open. It stayed open the last time, too. It's a new building."});
  case Kind::Storm:
    return one({" The power is back in most places. A boat was found in a tree, and a tree in a boat.", " The mayor thanked everybody who was out there, and promised new palms."});
  case Kind::Boss:
    return one({" Asked what broke it open, one officer says: \"Somebody always talks. You only have to be polite.\"", " Two lawyers were seen running up the steps of the courthouse. A third was walking."});
  default:
    return one({" People on the ground waved at the helicopter. The helicopter did not wave back.", " Residents complain about the noise. Fewer of them than last week."});
  }
}

// Stories for a page with room on it.
inline Article stock(uint64_t seed)
{
  static const Article k[] = {
      {"CITY ORDERS NEW PALMS", "Two hundred palm trees arrive next month to replace the ones people drove into. The mayor asks drivers to \"look forward, mostly\".", ""},
      {"BRIDGE WORK DELAYED", "The bridge will reopen in the spring, the county says. It said so last spring. Boats are advised to be patient, and cars to be boats.", ""},
      {"QUIET NIGHT", "Nothing worth printing happened on the beach last night, police say. Residents of the beach dispute this, and have videos.", ""},
      {"MANATEE STOPS TRAFFIC", "A manatee resting on a boat ramp held up forty boats for three hours. It left when it was ready. Nobody was cited.", ""},
      {"POWER BACK, MOSTLY", "Lights are on again in most of the city after Tuesday's storm. Those still in the dark are asked to report it online.", ""},
      {"DINER TURNS FIFTY", "The same booth, the same waitress, the same coffee. \"Some of it literally the same coffee,\" the owner says, and laughs.", ""},
      {"AIRBOAT TOUR LOST, FOUND", "Eleven tourists spent an afternoon longer in the swamp than they had paid for. All eleven have asked to go again.", ""},
      {"RENT GOES UP AGAIN", "A closet near the ocean is on the market for more than a house inland. It has a view, the agent says, if you open the door.", ""},
  };
  return k[size_t(seed % (sizeof(k) / sizeof(k[0])))];
}

// What fills the rest of the page.
inline std::string filler(uint64_t seed)
{
  static const char* const k[] = {
      "WEATHER: Hot. Then a storm at four. Then hot.",
      "ALLIGATOR IN POOL: Owner asks police to \"tell it to leave\". Alligator declines.",
      "PARKING on Ocean Drive goes up again. Nobody is surprised, everybody is angry.",
      "LOST: one iguana, green, answers to nothing. Reward.",
      "LETTERS: \"Your crossword is wrong and I can prove it.\"",
      "MAN sells same bridge three times. Buyers want to split the toll.",
      "HURRICANE NAMES for next year are out. Kevin is among them.",
      "BOAT found on roof of parking garage. Owner says it was cheaper than a mooring.",
      "PSYCHIC FAIR cancelled. Reason not given, though many had guessed.",
      "CITY MARATHON: the winner took a cab. So did second place.",
      "FOR SALE: metal detector. Found nothing. Tired.",
      "TOURIST asks officer for directions to the other ocean.",
  };
  return k[size_t(seed % (sizeof(k) / sizeof(k[0])))];
}

// What goes on the front page, biggest first: up to N things that haven't been in it. WALL: now; older than three days is no news.
inline std::vector<size_t> frontPage(const std::vector<Event>& v, long long wall, size_t n)
{
  std::vector<size_t> pick;
  for (size_t i = v.size(); i-- > 0;)
    if (!v[i].printed && news(v[i].kind) > 0 && wall - v[i].at < 3 * 86400)
    {
      size_t at = pick.size();
      while (at > 0 && news(v[pick[at - 1]].kind) < news(v[i].kind))
        --at;
      pick.insert(pick.begin() + std::ptrdiff_t(at), i);
    }
  if (pick.size() > n)
    pick.resize(n);
  return pick;
}
} // namespace historyrules
