#pragma once

// The rules of your officer, piece by piece: what there is for each row of the page (officer_pieces.inc, made from the game's own clothing
// lists), what you picked, and all of it put together into what to wear. No game calls here (officerlook.cpp has those), so
// it can be tested outside the game.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace officerlook
{
enum class Row
{
  Hat, Glasses, Shirt, Pants, Boots, Belt, Holster, Badge, NameTag, Vest, Gloves, Watch, Headset, Mask, // the uniform
  Hair, Beard, Mustache, HairColour,                                                                    // the person
  Count
};
constexpr int kRows = int(Row::Count);
inline bool ofPerson(Row r) { return r >= Row::Hair; }
// Never without: there's no "None" there.
inline bool needed(Row r) { return r == Row::Shirt || r == Row::Pants || r == Row::Boots || r == Row::HairColour; }

struct Officer // one of the game's own, by model
{
  uint64_t model;
  const char* agency;
  bool woman;
};
struct Piece
{
  uint32_t item, pack, slot;
  uint32_t holder;     // the item that has its look (itself, or the one it only recolours)
  uint64_t has[2];     // the officers (bits, in the order of the table) whose list has it loaded
};
struct Look
{
  Row row;
  bool woman;
  uint32_t agencies;   // bits
  int at, parts, with; // its pieces, and after them what goes with it: its badge, name tag and pants
  const char* name;
  const char* colour;
};
struct Stray
{
  uint32_t item, slot;
};

// Worn, or to be worn.
struct Bit
{
  uint32_t item = 0, pack = 0, slot = 0, holder = 0;
};
using Bits = std::vector<Bit>;
inline bool in(const Bits& l, const Bit& b) // the same piece in the same look (0: not known which)
{
  return std::any_of(l.begin(), l.end(), [&](const Bit& o) { return o.item == b.item && (o.pack == b.pack || !o.pack || !b.pack); });
}

constexpr uint32_t kAsIssued = 0xFFFFFFFFu; // as the game dressed them
struct Picks
{
  uint32_t of[kRows]; // a look's id, 0 for none of it, or kAsIssued
  Picks() { std::fill(std::begin(of), std::end(of), kAsIssued); }
  uint32_t& operator[](Row r) { return of[int(r)]; }
  uint32_t operator[](Row r) const { return of[int(r)]; }
  bool own() const { return std::any_of(std::begin(of), std::end(of), [](uint32_t p) { return p != kAsIssued; }); }
  bool operator==(const Picks& o) const { return std::equal(std::begin(of), std::end(of), std::begin(o.of)); }
};

struct Table
{
  const Officer* officers;
  int officerCount;
  const Piece* pieces;
  const Look* looks;
  int lookCount;
  const Stray* strays;
  int strayCount;
  const char* const* agencies;
  int agencyCount;

  int officer(uint64_t model) const
  {
    for (int i = 0; i < officerCount; ++i)
      if (officers[i].model == model)
        return i;
    return -1;
  }
  // Which look it is, whatever its place in the table is next time.
  uint32_t id(const Look& l) const
  {
    uint32_t h = 2166136261u;
    for (int i = 0; i < l.parts; ++i)
      for (uint32_t v : {pieces[l.at + i].item, pieces[l.at + i].pack})
        for (int b = 0; b < 32; b += 8)
          h = (h ^ (v >> b & 255u)) * 16777619u;
    return h == 0 || h == kAsIssued ? 1u : h;
  }
  const Look* find(Row r, bool woman, uint32_t which) const
  {
    for (int i = 0; which && which != kAsIssued && i < lookCount; ++i)
      if (looks[i].row == r && looks[i].woman == woman && id(looks[i]) == which)
        return &looks[i];
    return nullptr;
  }
  // What there is for an officer in a row: their agency's, or what every agency has when it isn't in the table.
  std::vector<const Look*> of(Row r, uint64_t model) const
  {
    std::vector<const Look*> out;
    const int who = officer(model);
    if (who < 0)
      return out;
    uint32_t bit = 0;
    for (int i = 0; i < agencyCount; ++i)
      if (std::string(agencies[i]) == officers[who].agency)
        bit = 1u << i;
    for (int i = 0; i < lookCount; ++i)
      if (looks[i].row == r && looks[i].woman == officers[who].woman && (looks[i].agencies & bit))
        out.push_back(&looks[i]);
    return out;
  }
  // The row a piece belongs to. Count: none, it's part of the person (their head, their skin).
  Row rowOf(uint32_t item, uint32_t slot) const
  {
    for (int i = 0; !slot && i < strayCount; ++i)
      if (strays[i].item == item)
        slot = strays[i].slot;
    static const struct { uint32_t slot; Row row; } kSlots[] = {
        {0x9925C067, Row::Hat},      {0x119F1244, Row::Hat},      {0xD49A5421, Row::Glasses}, {0xAA762282, Row::Glasses},
        {0x7A4CDFC3, Row::Glasses},  {0x1B3E549C, Row::Shirt},    {0xB7174333, Row::Shirt},   {0xAC82AD6B, Row::Shirt},
        {0x5FC29285, Row::Shirt},    {0x1D4C528A, Row::Pants},    {0x917311A8, Row::Pants},   {0x777EC6EF, Row::Boots},
        {0xD7C6BADD, Row::Boots},    {0xCB9390D3, Row::Belt},     {0xE193801E, Row::Holster}, {0x9BD332FB, Row::Holster},
        {0x3F7F3587, Row::Badge},    {0xF964BFB7, Row::NameTag},  {0xF8BB65BE, Row::Vest},    {0x62835DE4, Row::Vest},
        {0x5374A87E, Row::Vest},     {0xAC641C9A, Row::Vest},     {0xEABE0032, Row::Gloves},  {0x7FE84E9E, Row::Watch},
        {0xBCC9A791, Row::Headset},  {0xBF718B3A, Row::Mask},     {0x864B03AE, Row::Hair},    {0x44D2709F, Row::Beard},
        {0x1A19EE85, Row::Mustache}, {0x83BC550A, Row::HairColour}, {0x435C1AA9, Row::HairColour}};
    for (const auto& s : kSlots)
      if (s.slot == slot)
        return s.row;
    return Row::Count;
  }
  Row rowOf(const Bit& b) const { return rowOf(b.item, b.slot); }
};

constexpr uint32_t kOnePiece = 0xAC82AD6Bu, kHelmet = 0x119F1244u; // slots
// The flight helmet has its own visor: with glasses on, the game takes one of the two off again.
constexpr uint32_t kFlightHelmet = 0xF481ADC2u;

inline Bits piecesOf(const Table& t, const Look& l, int from, int n)
{
  Bits out;
  for (int i = from; i < from + n; ++i)
  {
    const Piece& p = t.pieces[l.at + i];
    out.push_back({p.item, p.pack, p.slot, p.holder});
  }
  return out;
}

inline void drop(const Table& t, Bits* l, Row r)
{
  l->erase(std::remove_if(l->begin(), l->end(), [&](const Bit& b) { return t.rowOf(b) == r; }), l->end());
}
inline bool has(const Table& t, const Bits& l, Row r)
{
  return std::any_of(l.begin(), l.end(), [&](const Bit& b) { return t.rowOf(b) == r; });
}
inline bool onePiece(const Bits& l)
{
  return std::any_of(l.begin(), l.end(), [](const Bit& b) { return b.slot == kOnePiece; });
}

inline bool visor(const Bits& l)
{
  return std::any_of(l.begin(), l.end(), [](const Bit& b) { return b.item == kFlightHelmet; });
}

// The person's own part of what somebody wears, or the uniform's.
inline Bits half(const Table& t, const Bits& l, bool person)
{
  Bits out;
  for (const Bit& b : l)
  {
    const Row r = t.rowOf(b);
    if ((r == Row::Count || ofPerson(r)) == person)
      out.push_back(b);
  }
  return out;
}

// All of it together: UNIFORM as issued, the PERSON in it, and your picks (the uniform's of WEAR, the person's of SELF).
inline Bits compose(const Table& t, bool woman, const Bits& uniform, const Bits& person, const Picks& wear, const Picks& self)
{
  Bits out = half(t, uniform, false);
  const Bits body = half(t, person, true);
  out.insert(out.end(), body.begin(), body.end());
  auto put = [&](const Bits& l) {
    for (const Bit& b : l)
      if (!in(out, b))
        out.push_back(b);
  };
  auto apply = [&](Row r, uint32_t pick) {
    const Look* l = t.find(r, woman, pick);
    if (pick == kAsIssued || (!l && (pick || needed(r)))) // (not in the table any more: as issued)
      return;
    drop(t, &out, r);
    if (l)
      put(piecesOf(t, *l, 0, l->parts));
  };
  // The shirt first: it brings its own badge, name tag and pants, unless you picked those yourself.
  apply(Row::Shirt, wear[Row::Shirt]);
  if (const Look* l = t.find(Row::Shirt, woman, wear[Row::Shirt]))
    for (const Bit& b : piecesOf(t, *l, l->parts, l->with))
    {
      const Row r = t.rowOf(b);
      if (wear[r] == kAsIssued)
        drop(t, &out, r), put({b});
    }
  const bool suit = onePiece(out);
  for (int i = 0; i < kRows; ++i)
  {
    const Row r = Row(i);
    if (r != Row::Shirt && !(suit && r == Row::Pants))
      apply(r, ofPerson(r) ? self[r] : wear[r]);
  }
  if (suit)
  {
    drop(t, &out, Row::Pants); // it is them
    if (wear[Row::Shirt] != kAsIssued)
      for (Row r : {Row::Badge, Row::NameTag, Row::Vest, Row::Belt})
        if (wear[r] == kAsIssued)
          drop(t, &out, r);
  }
  if (visor(out) && (wear[Row::Hat] != kAsIssued || wear[Row::Glasses] != kAsIssued))
    drop(t, &out, Row::Glasses);
  // A headset doesn't go on over a helmet you didn't ask for.
  if (wear[Row::Headset] != kAsIssued && wear[Row::Headset] && wear[Row::Hat] == kAsIssued)
    out.erase(std::remove_if(out.begin(), out.end(), [](const Bit& b) { return b.slot == kHelmet; }), out.end());
  return out;
}

// Decent: nobody goes out without these.
inline bool dressed(const Table& t, const Bits& l)
{
  return has(t, l, Row::Shirt) && (onePiece(l) || has(t, l, Row::Pants)) && has(t, l, Row::Boots);
}

// The next choice in a row: as issued, none (where that can be), and all there is.
inline std::vector<uint32_t> choices(const Table& t, Row r, uint64_t model)
{
  std::vector<uint32_t> out = {kAsIssued};
  const std::vector<const Look*> all = t.of(r, model);
  if (!needed(r) && !all.empty())
    out.push_back(0);
  for (const Look* l : all)
    out.push_back(t.id(*l));
  return out;
}
inline uint32_t step(const std::vector<uint32_t>& all, uint32_t now, int by)
{
  const int n = int(all.size());
  if (!n)
    return now;
  const auto it = std::find(all.begin(), all.end(), now);
  const int at = it == all.end() ? 0 : int(it - all.begin());
  return all[size_t(((at + by) % n + n) % n)];
}

// Which officers have to be about for WANT to be there on somebody of MODEL: the game has a piece loaded as long as somebody
// is there whose own list it's on. As few as do it. FACE: the officer the person came from (0: this one).
inline std::vector<uint64_t> helpers(const Table& t, uint64_t model, uint64_t face, const Bits& want)
{
  std::vector<uint64_t> out;
  const int me = t.officer(model);
  std::vector<const Piece*> left;
  for (const Bit& b : want)
  {
    // (the same piece may be in the table more than once: any of them says who has it)
    const Piece* p = nullptr;
    for (int i = 0; i < t.lookCount && !p; ++i)
      for (int k = t.looks[i].at; k < t.looks[i].at + t.looks[i].parts + t.looks[i].with; ++k)
        if (t.pieces[k].item == b.item && t.pieces[k].pack == b.pack)
        {
          p = &t.pieces[k];
          break;
        }
    if (p && (me < 0 || !(p->has[me / 64] >> (me % 64) & 1)))
      left.push_back(p);
  }
  auto serve = [&](int who) {
    left.erase(std::remove_if(left.begin(), left.end(), [who](const Piece* p) { return p->has[who / 64] >> (who % 64) & 1; }), left.end());
  };
  if (face && face != model)
  {
    out.push_back(face);
    if (t.officer(face) >= 0)
      serve(t.officer(face));
  }
  while (!left.empty() && out.size() < 5)
  {
    int best = -1, most = 0;
    for (int i = 0; i < t.officerCount; ++i)
    {
      const int n = int(std::count_if(left.begin(), left.end(), [i](const Piece* p) { return p->has[i / 64] >> (i % 64) & 1; }));
      if (n > most)
        most = n, best = i;
    }
    if (best < 0)
      break;
    out.push_back(t.officers[best].model);
    serve(best);
  }
  return out;
}

// ---- As text, for the file ----
inline const char* key(Row r)
{
  static const char* const k[kRows] = {"hat", "glasses", "shirt", "pants", "boots", "belt", "holster", "badge", "nametag", "vest",
                                       "gloves", "watch", "headset", "mask", "hair", "beard", "mustache", "haircolor"};
  return k[int(r)];
}
inline std::string text(const Picks& p)
{
  std::string s;
  for (int i = 0; i < kRows; ++i)
    if (p.of[i] != kAsIssued)
    {
      char b[40];
      std::snprintf(b, sizeof(b), "%s%s:%08X", s.empty() ? "" : " ", key(Row(i)), p.of[i]);
      s += b;
    }
  return s;
}
inline std::vector<std::string> words(const std::string& s)
{
  std::vector<std::string> out;
  for (size_t at = 0; at < s.size();)
  {
    size_t end = s.find(' ', at);
    if (end == std::string::npos)
      end = s.size();
    if (end > at)
      out.push_back(s.substr(at, end - at));
    at = end + 1;
  }
  return out;
}
inline Picks picks(const std::string& s)
{
  Picks p;
  for (const std::string& w : words(s))
  {
    const size_t c = w.find(':');
    for (int i = 0; c != std::string::npos && c + 1 < w.size() && i < kRows; ++i)
      if (w.compare(0, c, key(Row(i))) == 0)
        p.of[i] = uint32_t(std::strtoul(w.c_str() + c + 1, nullptr, 16));
  }
  return p;
}
inline std::string text(const Bits& l)
{
  std::string s;
  for (const Bit& b : l)
  {
    char t[64];
    std::snprintf(t, sizeof(t), "%s%08X:%08X:%08X:%08X", s.empty() ? "" : " ", b.item, b.pack, b.slot, b.holder);
    s += t;
  }
  return s;
}
inline Bits bits(const std::string& s)
{
  Bits out;
  for (const std::string& w : words(s))
  {
    Bit b;
    if (out.size() < 96 && std::sscanf(w.c_str(), "%8x:%8x:%8x:%8x", &b.item, &b.pack, &b.slot, &b.holder) == 4 && b.item)
      out.push_back(b);
  }
  return out;
}

const Table& table(); // (officerlook.cpp; the tests have their own)
} // namespace officerlook
