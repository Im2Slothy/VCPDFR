#pragma once

// What someone looks like in words, from the pieces they wear: "white man in his 30s, red tank top, black shorts".
// Plain logic with no game calls (pedlook.cpp asks the game what they wear). Only what the game's own lists say about a
// piece is used: a piece with no colour there is named without one.

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace lookwords
{
enum class Area : uint8_t
{
  Top,
  Bottom,
  Whole, // dresses, overalls: top and bottom in one
  Feet,
  Hat,
  Eyes,
  Mask,
  Bag,
  Hair,
  HairColour,
  Beard,
  Head,
  Count
};

struct Kind
{
  Area area;
  int rank; // several worn in one place: the highest is the one you see
  const char* words;
};
struct Slot
{
  uint32_t slot;
  int kind;
};
struct Piece
{
  uint32_t item;
  uint8_t kind, look;
};

#include "pedlooks.inc"

struct Worn
{
  uint32_t item, slot;
};

struct Look
{
  int known = 0, plain = 0; // pieces found in the lists, and ones known only by their slot
  std::string race;
  int age = 0; // of the face: 1 young, 2 grown, 3 old (0 not known)
  std::string hair, beard, hat, eyes, mask, bag, top, bottom, feet;
  bool any() const { return known + plain > 0; }
};

inline const Piece* find(uint32_t item)
{
  const Piece* const end = std::end(kPieces);
  const Piece* const at = std::lower_bound(std::begin(kPieces), end, item, [](const Piece& p, uint32_t i) { return p.item < i; });
  return at != end && at->item == item ? at : nullptr;
}

// "red tank top", "striped black shirt", "camouflage cap".
inline std::string piece(const char* words, uint8_t look)
{
  const std::string colour = (look & 0x1F) < std::size(kColours) ? kColours[look & 0x1F] : "";
  const char* const pattern = look & 0x80 ? "camouflage" : look & 0x40 ? "striped" : look & 0x20 ? "patterned" : "";
  std::string out = pattern;
  if (!colour.empty() && !(look & 0x80))
    out += (out.empty() ? "" : " ") + colour;
  return out.empty() ? words : out + " " + words;
}

inline Look read(const std::vector<Worn>& worn, bool male)
{
  Look out;
  struct Best
  {
    int rank = -1;
    const char* words = "";
    uint8_t look = 0;
  } best[size_t(Area::Count)];
  for (const Worn& w : worn)
  {
    int kind = -1;
    uint8_t look = 0;
    if (const Piece* p = find(w.item))
      kind = p->kind, look = p->look, ++out.known;
    else
      for (const Slot& s : kSlots)
        if (s.slot == w.slot)
        {
          kind = s.kind, ++out.plain;
          break;
        }
    if (kind < 0)
      continue;
    const Kind& k = kKinds[kind];
    Best& b = best[size_t(k.area)];
    // (Two of the same rank: the one that has something to say about it.)
    if (k.rank > b.rank || (k.rank == b.rank && !b.look && look))
      b.rank = k.rank, b.words = k.words, b.look = look;
  }
  auto at = [&](Area a) -> const Best& { return best[size_t(a)]; };
  auto say = [&](Area a) { return at(a).rank >= 0 && *at(a).words ? piece(at(a).words, at(a).look) : std::string(); };
  out.top = say(Area::Top), out.bottom = say(Area::Bottom), out.feet = say(Area::Feet), out.hat = say(Area::Hat);
  out.eyes = say(Area::Eyes), out.mask = say(Area::Mask), out.bag = say(Area::Bag), out.beard = say(Area::Beard);
  if (at(Area::Whole).rank >= 0 && *at(Area::Whole).words)
  {
    // A dress covers what's under it; a jacket over it still shows, and so does the shirt under overalls.
    const std::string whole = say(Area::Whole);
    if (at(Area::Top).rank < 70)
      out.top = whole;
    out.bottom = out.top == whole ? "" : whole;
  }
  else if (male && at(Area::Top).rank < 0 && at(Area::Whole).rank < 0 && !out.bottom.empty())
    out.top = "no shirt";
  if (at(Area::Head).rank >= 0)
  {
    const uint8_t h = at(Area::Head).look;
    out.race = (h & 7) < std::size(kRaces) ? kRaces[h & 7] : "";
    out.age = h >> 3 & 3;
  }
  if (at(Area::Hair).rank > 10)
  {
    const uint8_t c = at(Area::HairColour).look, length = at(Area::Hair).look & 7;
    const std::string colour = c < std::size(kHairColours) ? kHairColours[c] : "", words = at(Area::Hair).words;
    if (length == 4)
      out.hair = "shaved head";
    else if (words == "hair")
    {
      const char* const l = length == 1 ? "short" : length == 3 ? "long" : "";
      out.hair = std::string(l) + (*l && !colour.empty() ? " " : "") + colour;
      out.hair += out.hair.empty() ? "" : " hair";
    }
    else
      out.hair = colour.empty() ? words : colour + " " + words;
  }
  // (Only when the face is one the lists know: some heads are made with their hair on.)
  else if (at(Area::Hair).rank < 0 && at(Area::Hat).rank < 0 && at(Area::Mask).rank < 0 && out.age && male)
    out.hair = "bald";
  return out;
}

// An ID's age that fits the face: 18-29, 30-52 or 55-70. AGE is one rolled between 18 and 67.
inline int fitAge(int age, int face)
{
  const int a = std::max(18, std::min(67, age)) - 18;
  return face == 1 ? 18 + a * 11 / 49 : face == 2 ? 30 + a * 22 / 49 : face == 3 ? 55 + a * 15 / 49 : age;
}

// "man in his 30s". SEX: 1 a man, 0 a woman, -1 not known. An age that can't be right for the face isn't said.
inline std::string who(const Look& l, int sex, int age)
{
  const bool fits = l.age == 0 || (l.age == 1 ? age < 32 : l.age == 2 ? age >= 26 && age < 58 : age >= 50);
  const char* const his = sex == 1 ? "his" : sex == 0 ? "her" : "their";
  std::string out = l.race.empty() ? "" : l.race + " ";
  if (!fits)
    out = (l.age == 1 ? "young " : l.age == 3 ? "older " : "") + out;
  out += sex == 1 ? "man" : sex == 0 ? "woman" : "person";
  if (fits)
    out += std::string(" in ") + his + (age < 20 ? " late teens" : " " + std::to_string(std::min(9, age / 10)) + "0s");
  return out;
}

inline void add(std::string* out, const std::string& s)
{
  if (!s.empty())
    *out += (out->empty() ? "" : ", ") + s;
}

// For the radio: who, the one thing that stands out most, and the clothes.
inline std::string brief(const Look& l, int sex, int age)
{
  std::string out = who(l, sex, age);
  add(&out, !l.mask.empty() ? l.mask : !l.hat.empty() ? l.hat : l.hair.empty() ? l.beard : l.hair);
  add(&out, l.top);
  add(&out, l.bottom);
  return out;
}

// For the call, the BOLO list and the MDT: everything.
inline std::string full(const Look& l, int sex, int age)
{
  std::string out = who(l, sex, age);
  for (const std::string* s : {&l.hair, &l.beard, &l.hat, &l.mask, &l.eyes, &l.top, &l.bottom, &l.feet, &l.bag})
    add(&out, *s);
  return out;
}

// "a" or "an" in front of a description.
inline std::string withArticle(const std::string& s)
{
  return s.empty() ? s : (std::string("AEIOUaeiou").find(s[0]) != std::string::npos ? "an " : "a ") + s;
}

// A car's description in the middle of a sentence: "White Buffalo" -> "white Buffalo" (a name alone keeps its capital).
inline std::string carWords(std::string s)
{
  static const char* const kFirst[] = {"Black", "Dark", "Gray", "Silver", "White", "Red", "Pink", "Orange", "Brown", "Beige",
                                       "Yellow", "Green", "Light", "Teal", "Blue", "Purple"};
  for (const char* c : kFirst)
    if (s.rfind(std::string(c) + " ", 0) == 0)
      s[0] = char(s[0] + ('a' - 'A'));
  return s;
}

// What a witness remembers of a plate: its first three characters ("AH3 76Y" -> "AH3").
inline std::string partPlate(const std::string& plate)
{
  std::string out;
  for (char c : plate)
    if (c != ' ' && c != '-' && out.size() < 3)
      out += c;
  return plate.size() >= 5 ? out : std::string();
}
} // namespace lookwords
