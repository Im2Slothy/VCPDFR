#include "officerlook.h"

#include "dressing.h"
#include "fleet.h"
#include "hooks.h"
#include "lang.h"
#include "pedlook.h"

namespace officerlook
{
namespace
{
#include "officer_pieces.inc"

constexpr uint64_t kInsert = 0x702229C7017811F7ull; // _INSERT_OUTFIT_COLLECTION_ITEM(collection, item | look << 32)
constexpr uint64_t kRemove = 0x015459341C6A1F83ull; // _REMOVE_OUTFIT_COLLECTION_ITEM(collection, item)
constexpr uint32_t kUsualLook = 0x44E21C90u;        // most pieces' only look
constexpr double kStill = 0.25;                     // you stopped going through a row: now they change
constexpr double kHidden = 8.0;                     // nobody stays unseen longer than this
constexpr float kBelow = 30.f;                      // m under the ground: where the helpers wait

struct Person
{
  uint64_t from = 0; // the officers' model they came from
  Bits worn;
  std::vector<std::pair<uint32_t, float>> shape;
  bool empty() const { return worn.empty(); }
};

int g_on = -1;
std::string g_name;     // the uniform it's about, and
bool g_air = false;     // flight gear on it
Bits g_base;            // the uniform as issued: the same one each shift
// Your officer and your medic are not the same person: each has their own face, hair and beard.
constexpr int kSets = 4; // the man, the woman; the medics, the same
const char* const kSetNames[kSets] = {"man_", "woman_", "medic_man_", "medic_woman_"};
Picks g_wear, g_self[kSets];
Person g_person[kSets];
std::vector<Person> g_faces; // seen so far, of the one it's about now
int g_face = -1;
bool g_new = false;     // the next one is somebody new

Ped g_ped;
Bits g_natural;         // as the game made them
Person g_naturalOne;
bool g_hidden = false, g_working = false, g_dirty = false, g_loaded = false;
double g_since = 0, g_at = 0, g_nextCheck = 0;
Bits g_done;            // what they wore when it was done
int g_again = 0, g_lost = 0;
uint32_t g_refused = 0; // rows (bits)
bool g_changed = false; // since the file was written
struct Helper
{
  uint64_t model;
  Ped ped;
};
std::vector<Helper> g_helpers;
struct Check // (the clothes check, below)
{
  std::vector<std::pair<Row, uint32_t>> todo;
  size_t at = 0;
  int good = 0;
  bool worn = false;
  double since = 0;
  Picks wear, self;
} g_check;

std::wstring file()
{
  return core::dataDir() + L"\\officer.ini";
}
bool woman()
{
  const int i = table().officer(game::modelKey(g_name.c_str()));
  return i >= 0 ? kOfficers[i].woman : g_name.compare(0, 4, "s_f_") == 0;
}
int slot() // whose looks these are (kSetNames)
{
  return (woman() ? 1 : 0) + (g_name.find("_emt_") != std::string::npos ? 2 : 0);
}
std::string keyOf(const std::string& name, bool air)
{
  return name + (air ? "_air" : "");
}
bool natives()
{
  static const bool s_ok = game::has(kInsert) && game::has(kRemove) && vicehook<void*>("outfitSave") && vicehook<void*>("outfitApply");
  return s_ok;
}

uint32_t word(const uint8_t* b)
{
  return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
}
Bits bitsOf(const dressing::Notes& n)
{
  Bits out;
  for (const dressing::Piece& p : n.worn)
    out.push_back({p.item, p.hasKey ? word(p.key + 4) : 0u, p.slot, p.hasKey ? word(p.key) : p.item});
  return out;
}
Bits wornBy(const Ped& p, uint8_t* odd = nullptr)
{
  dressing::Notes n;
  if (!game::exists(p) || !dressing::take(p, &n))
    return {};
  for (const dressing::Piece& w : n.worn)
    if (odd && w.hasKey)
    {
      *odd = w.key[8];
      break;
    }
  return bitsOf(n);
}

// What flight gear is, for an agency (or a woman) without a flight crew's uniform in the game.
Picks flightGear(uint64_t model)
{
  Picks p;
  auto take = [&](Row r, const char* name) {
    for (const Look* l : table().of(r, model))
      if (std::string(l->name) == name)
      {
        p[r] = table().id(*l);
        return;
      }
  };
  take(Row::Shirt, "Flight coveralls");
  take(Row::Headset, "Pilot headset");
  take(Row::Gloves, "Tactical gloves");
  p[Row::Hat] = 0;
  return p;
}
Picks asIssued()
{
  return g_air ? flightGear(game::modelKey(g_name.c_str())) : Picks{};
}

std::string shapeText(const std::vector<std::pair<uint32_t, float>>& v)
{
  std::string s;
  for (const auto& b : v)
    s += core::fmt("%s%08X:%.4f", s.empty() ? "" : " ", b.first, b.second);
  return s;
}
std::vector<std::pair<uint32_t, float>> shapeOf(const std::string& s)
{
  std::vector<std::pair<uint32_t, float>> out;
  for (const std::string& w : words(s))
  {
    unsigned id = 0;
    float v = 0.f;
    if (out.size() < 256 && std::sscanf(w.c_str(), "%8x:%f", &id, &v) == 2 && std::isfinite(v) && std::fabs(v) < 100.f)
      out.push_back({id, v});
  }
  return out;
}

void dirty(double after)
{
  g_dirty = true;
  g_at = core::now() + after;
  g_again = 0;
}

// ---- The helpers ----
void dismiss(Helper& h)
{
  game::unclaim(h.ped); // (only our own list: also when the game took them away)
  if (game::exists(h.ped))
    game::removePed(h.ped);
  h.ped = Ped{};
}

// Somebody of each of these models is about, out of sight under the ground: the game keeps their clothes loaded as long.
void bringIn(const std::vector<uint64_t>& models, const Ped& to, const std::function<bool()>& going)
{
  for (uint64_t m : models)
  {
    auto it = std::find_if(g_helpers.begin(), g_helpers.end(), [m](const Helper& h) { return h.model == m; });
    if (it != g_helpers.end() && game::exists(it->ped) && !game::dead(it->ped))
      continue;
    if (it != g_helpers.end())
      dismiss(*it), g_helpers.erase(it);
    if (!going() || !game::loadModel(m, 5000))
      continue;
    const Vector3 at = game::pos(to);
    Ped p;
    const bool made = game::createPed(m, game::vec(at.x, at.y, at.z - kBelow), 0.f, &p);
    game::releaseModel(m);
    if (!made)
      continue;
    game::keep(p);
    game::claim(p);
    game::ignoreWorld(p, true);
    game::hide(p, true);
    game::teleport(p, game::vec(at.x, at.y, at.z - kBelow));
    g_helpers.push_back({m, p});
    dressing::waitDressed(p, going);
    core::log("your officer: a helper (%016llX) is about, for what only they have", (unsigned long long)m);
  }
}
void sendHome(const std::vector<uint64_t>& but)
{
  for (size_t i = 0; i < g_helpers.size();)
    if (std::find(but.begin(), but.end(), g_helpers[i].model) == but.end())
      dismiss(g_helpers[i]), g_helpers.erase(g_helpers.begin() + ptrdiff_t(i));
    else
      ++i;
}

// ---- The change itself (on the builder: it waits) ----
Bits missing(const Bits& want, const Bits& worn)
{
  Bits out;
  for (const Bit& b : want)
    if (!in(worn, b))
      out.push_back(b);
  return out;
}

// All at once, so that nobody stands there half dressed. BAD: what the game wouldn't take; then nothing has changed.
bool change(const Ped& p, const Bits& want, Bits* bad)
{
  const Bits now = wornBy(p);
  uint32_t outfit = pedlook::keepOutfit(p);
  if (!outfit || now.empty())
    return false;
  for (const Bit& b : now)
    if (!in(want, b))
      vh::invoke<uint64_t>(kRemove, outfit, b.item);
  for (const Bit& b : want)
    if (!in(now, b))
    {
      const uint64_t piece = uint64_t(b.item) | uint64_t(b.pack ? b.pack : kUsualLook) << 32;
      if (!(vh::invoke<uint64_t>(kInsert, outfit, piece) & 0xFF))
        bad->push_back(b);
    }
  const bool ok = bad->empty() && pedlook::wearOutfit(p, outfit);
  pedlook::dropOutfit(outfit);
  return ok;
}

// The other way in, for one the game refuses like that: ViceHook puts it on by its key. What it replaces goes after it's on.
bool equip(const Ped& p, const Bit& b, const Bits& want)
{
  static const auto on = vicehook<BOOL (*)(Ped, const uint8_t*)>("pedWornEquip");
  static const auto off = vicehook<BOOL (*)(Ped, uint32_t)>("pedWornRemove");
  if (!on || !b.holder)
    return false;
  uint8_t key[12] = {};
  if (wornBy(p, &key[8]).empty())
    return false;
  const uint32_t pack = b.pack ? b.pack : kUsualLook;
  for (int i = 0; i < 4; ++i)
    key[i] = uint8_t(b.holder >> i * 8), key[4 + i] = uint8_t(pack >> i * 8);
  key[9] = 0x04, key[10] = 0x0F, key[11] = 0xFF;
  if (!on(p, key))
    return false;
  for (const Bit& o : wornBy(p))
    if (off && o.slot == b.slot && o.item != b.item && o.item != b.holder && !in(want, o))
      off(p, o.item);
  return true;
}

// What makes a head and the skin on it (and what the game gives no slot: heads, mostly).
bool head(uint32_t slot)
{
  for (uint32_t s : {0x378AD10Cu, 0xEA24B45Eu, 0x96EDAE5Cu, 0xF87BA513u, 0x3817131Du, 0x44925BFDu, 0x2B7F9BC8u, 0u})
    if (s == slot)
      return true;
  return false;
}

std::string list(const Bits& l)
{
  std::string s;
  for (const Bit& b : l)
    s += core::fmt(" %08X/%08X/%08X", b.item, b.pack, b.slot);
  return s;
}

void work()
{
  const Ped p = g_ped;
  const auto going = [p] { return g_ped == p && game::exists(p) && !game::dead(p); };
  const double t0 = core::now();
  const Table& t = table();
  dressing::waitDressed(p, going);
  if (!going())
    return;
  const uint64_t model = game::model(p);
  const int w = woman() ? 1 : 0, me = slot();
  if (g_natural.empty())
  {
    dressing::Notes n;
    if (!dressing::take(p, &n))
      return core::log("your officer: %s isn't dressed", game::ref(p).c_str());
    g_natural = bitsOf(n);
    g_naturalOne = {model, half(t, g_natural, true), n.body};
  }
  if (g_new || g_person[me].empty())
  {
    g_person[me] = g_naturalOne;
    if (g_new || g_faces.empty())
      g_faces.push_back(g_naturalOne), g_face = int(g_faces.size()) - 1;
    g_new = false;
  }
  if (g_base.empty())
    g_base = half(t, g_natural, false);
  Picks wear = g_wear, self = g_self[me];
  Person one = g_person[me];
  Bits base = g_base;
  uint32_t refused = 0;
  bool done = false;
  std::vector<uint64_t> need;
  Bits byKey; // put on by their key already
  // (G_DIRTY: you've picked something else meanwhile. That one is next, without finishing this.)
  for (int round = 0; round < 6 && going() && !g_dirty && !done; ++round)
  {
    Bits want = compose(t, w != 0, base, one.worn, wear, self);
    if (!dressed(t, want))
    {
      core::log("your officer: that's no whole uniform:%s", list(want).c_str());
      base = half(t, g_natural, false);
      wear = Picks{};
      want = compose(t, w != 0, base, one.worn, wear, self);
    }
    need = helpers(t, model, one.from, want);
    bringIn(need, p, going);
    if (!going())
      return;
    Bits bad;
    if (!missing(want, wornBy(p)).empty() || !missing(wornBy(p), want).empty())
    {
      if (!change(p, want, &bad) && bad.empty() && round < 2)
      {
        core::log("your officer: the game didn't dress them (try %d)", round + 1);
        WAIT(300);
        continue;
      }
      if (bad.empty()) // (the last pieces come in over a moment)
        for (int i = 0; i < 30 && going() && !g_dirty && !missing(want, wornBy(p)).empty(); ++i)
          WAIT(50);
    }
    if (!going() || g_dirty)
      return;
    g_done = want;
    if (bad.empty())
      bad = missing(want, wornBy(p));
    Bits still;
    for (const Bit& b : bad)
      if (in(byKey, b) || core::now() - t0 > 6.0 || !equip(p, b, want)) // (off again: it and another one don't go together)
        still.push_back(b);
      else
        byKey.push_back(b);
    if (!bad.empty())
      core::log("your officer: not taken:%s%s", list(bad).c_str(), still.size() < bad.size() ? " (some by key then)" : "");
    done = still.empty() && bad.empty();
    if (still.empty())
      continue; // (once more: what the new ones replace comes off)
    // Without those: that row as it was issued, a face without that detail.
    for (const Bit& b : still)
    {
      const Row r = t.rowOf(b);
      const auto drop = [&b](Bits* l) {
        l->erase(std::remove_if(l->begin(), l->end(), [&b](const Bit& o) { return o.item == b.item; }), l->end());
      };
      // (a badge or pants can have come with the shirt)
      const Look* shirt = t.find(Row::Shirt, w != 0, wear[Row::Shirt]);
      const bool with = shirt && in(piecesOf(t, *shirt, shirt->parts, shirt->with), b);
      if (r != Row::Count && (ofPerson(r) ? self : wear)[r] != kAsIssued)
        refused |= 1u << int(r), (ofPerson(r) ? self : wear)[r] = kAsIssued;
      else if (with)
        refused |= 1u << int(Row::Shirt), wear[Row::Shirt] = kAsIssued;
      else if (r == Row::Count && head(b.slot))
      {
        // Nobody goes without a head or their skin: then it's the face the game gave them.
        if (one.from != g_naturalOne.from || text(one.worn) != text(g_naturalOne.worn))
          core::log("your officer: that face isn't to be had here: the one they came with");
        one = g_naturalOne;
      }
      else if (r == Row::Count || ofPerson(r))
        drop(&one.worn);
      else
      {
        drop(&base);
        if (!has(t, base, r))
          for (const Bit& o : g_natural)
            if (t.rowOf(o) == r && o.item != b.item)
              base.push_back(o);
      }
    }
  }
  if (!going() || g_dirty)
    return;
  static const auto shape = vicehook<BOOL (*)(Ped, uint32_t, float)>("pedBodySet");
  static Ped s_shaped;
  static uint64_t s_shape = 0;
  const uint64_t like = std::hash<std::string>{}(shapeText(one.shape));
  if (shape && !one.shape.empty() && !(s_shaped == p && s_shape == like))
  {
    int taken = 0;
    for (const auto& b : one.shape)
      taken += shape(p, b.first, b.second) != FALSE;
    s_shaped = p, s_shape = like;
    core::log("your officer: %d of %d body controls", taken, int(one.shape.size()));
  }
  sendHome(need);
  g_refused = refused;
  g_lost = 0;
  g_nextCheck = core::now() + 10.0;
  core::log("your officer: %s: %d of %d pieces after %.1f s, %d helper(s)%s%s", keyOf(g_name, g_air).c_str(),
            int(g_done.size() - missing(g_done, wornBy(p)).size()), int(g_done.size()), core::now() - t0, int(g_helpers.size()),
            refused ? ", refused rows " : "", refused ? core::fmt("%X", refused).c_str() : "");
}

void reveal()
{
  if (g_hidden && game::exists(g_ped))
    game::unseen(g_ped, false);
  g_hidden = false;
}
} // namespace

namespace
{
// A change that's under way for them stops here: what's picked from now on is somebody else's.
void letGo()
{
  reveal();
  g_ped = Ped{};
  g_natural.clear(), g_done.clear();
  g_naturalOne = Person{};
  g_dirty = false;
}
} // namespace

const Table& table()
{
  static const Table t{kOfficers, int(std::size(kOfficers)), kPieces, kLooks, int(std::size(kLooks)),
                       kStrays,   int(std::size(kStrays)),   kAgencies, int(std::size(kAgencies))};
  return t;
}

bool on()
{
  if (g_on < 0)
  {
    core::Ini ini;
    ini.load(core::iniPath());
    g_on = ini.geti("your_officer", 1) != 0 ? 1 : 0;
    if (g_on && !natives())
      g_on = 0, core::log("your officer: this game or ViceHook hasn't got what it takes: officers as the game makes them");
  }
  return g_on != 0;
}

void load()
{
  g_on = -1;
  g_loaded = false;
}

namespace
{
void read()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(file());
  for (int me = 0; me < kSets; ++me)
  {
    const std::string who = kSetNames[me];
    g_person[me].worn = bits(ini.get(who + "face"));
    g_person[me].from = std::strtoull(ini.get(who + "from").c_str(), nullptr, 16);
    g_person[me].shape = shapeOf(ini.get(who + "shape"));
    g_self[me] = picks(ini.get(who + "picks"));
  }
}
} // namespace

void choose(const std::string& name, bool air)
{
  if (!on() || (name == g_name && air == g_air && g_loaded))
    return;
  read();
  const int was = g_name.empty() ? -1 : slot();
  if (g_changed)
    keep();
  letGo();
  g_name = name, g_air = air;
  core::Ini ini;
  ini.load(file());
  const std::string key = keyOf(name, air);
  g_base = bits(ini.get("base_" + key));
  // (kept as text even when it's all as issued: an empty line means you've been there)
  const std::string mine = ini.get("wear_" + key, "?");
  g_wear = mine == "?" ? asIssued() : picks(mine);
  g_refused = 0;
  if (was != slot() || g_faces.empty())
  {
    g_faces.clear();
    if (!g_person[slot()].empty())
      g_faces.push_back(g_person[slot()]);
    g_face = int(g_faces.size()) - 1;
  }
}

void dress(const Ped& p, bool waitToShow)
{
  if (!on() || g_name.empty() || !game::exists(p))
    return;
  if (p != g_ped)
  {
    letGo();
    g_ped = p;
  }
  g_since = core::now();
  if (waitToShow)
    game::unseen(p, true), g_hidden = true;
  dirty(0.0);
}

void dressAs(const Ped& p, const char* name)
{
  if (!on() || p == g_ped)
    return; // (whoever you took over from the start screen is dressed already)
  if (g_name != name)
    choose(name);
  dress(p, false);
}

void adopt(const Ped& p)
{
  if (!on())
    return;
  core::Ini ini;
  ini.load(file());
  std::string name = ini.get("last");
  const bool air = name.size() > 4 && name.compare(name.size() - 4, 4, "_air") == 0;
  if (air)
    name.resize(name.size() - 4);
  if (name.empty() || game::modelKey(name.c_str()) != game::model(p))
    return;
  choose(name, air);
  dress(p, false);
}

bool has(const Ped& p)
{
  return !on() || g_name.empty() || p == g_ped;
}

void newFace()
{
  letGo(); // (the one still standing there isn't the new one)
  g_new = true;
  g_changed = true;
}

void otherFace(int by, bool* fresh)
{
  *fresh = false;
  const int at = g_face + (by < 0 ? -1 : 1);
  if (at < 0)
    return;
  if (at >= int(g_faces.size()))
  {
    *fresh = true;
    return newFace();
  }
  g_face = at;
  g_person[slot()] = g_faces[size_t(at)];
  g_changed = true;
  dirty(kStill);
}

bool busy()
{
  return game::exists(g_ped) && (g_dirty || g_working);
}

void keep()
{
  if (!on() || g_name.empty() || !g_check.todo.empty()) // (what the check tries on isn't yours)
    return;
  core::Ini ini;
  ini.load(file());
  const std::string key = keyOf(g_name, g_air);
  for (int me = 0; me < kSets; ++me)
  {
    const std::string who = kSetNames[me];
    if (g_person[me].empty())
      continue;
    ini.set(who + "face", text(g_person[me].worn));
    ini.set(who + "from", core::fmt("%016llX", (unsigned long long)g_person[me].from));
    ini.set(who + "shape", shapeText(g_person[me].shape));
    ini.set(who + "picks", text(g_self[me]));
  }
  if (!g_base.empty())
    ini.set("base_" + key, text(g_base));
  ini.set("wear_" + key, text(g_wear));
  ini.set("last", key);
  if (ini.save(file()))
    g_changed = false;
}

void away()
{
  letGo();
  if (g_changed)
    keep();
  sendHome({});
}

// ---- The clothes check (vcpdfr.ini clothes_check = 1): every piece of this uniform once, and what the game made of it in the log ----
namespace
{
bool changing(double now)
{
  return g_dirty || g_working || now < g_check.since;
}

void checkTick(double now)
{
  Check& c = g_check;
  if (c.todo.empty() || changing(now))
    return;
  const int w = woman() ? 1 : 0, me = slot();
  if (!game::exists(g_ped))
  {
    c.todo.clear();
    g_wear = c.wear, g_self[me] = c.self;
    return core::log("clothes check: stopped, nobody to dress");
  }
  if (c.worn)
  {
    const auto& was = c.todo[c.at];
    const Look* l = table().find(was.first, w != 0, was.second);
    const bool ok = !(g_refused >> int(was.first) & 1) && missing(g_done, wornBy(g_ped)).empty();
    c.good += ok;
    core::log("clothes check: %s %s %08X %s %s%s", ok ? "ok" : "failed", key(was.first), was.second, l ? l->name : "none",
              l ? l->colour : "", ok ? "" : list(missing(g_done, wornBy(g_ped))).c_str());
    c.worn = false;
    if (++c.at >= c.todo.size())
    {
      const int all = int(c.todo.size());
      c.todo.clear();
      g_wear = c.wear, g_self[me] = c.self;
      dirty(0.0);
      core::log("clothes check: done, %d of %d", c.good, all);
      return core::notify("Clothes check: %d of %d pieces work.", c.good, all);
    }
  }
  g_wear = c.wear, g_self[me] = c.self;
  const auto& next = c.todo[c.at];
  (ofPerson(next.first) ? g_self[me] : g_wear)[next.first] = next.second;
  c.worn = true;
  c.since = now + 0.4; // (long enough to see it)
  dirty(0.0);
}
} // namespace

void check()
{
  if (!g_check.todo.empty())
  {
    g_check.at = g_check.todo.size() - 1; // (the one that's on is the last)
    return;
  }
  g_check = Check{};
  g_check.wear = g_wear, g_check.self = g_self[slot()];
  const uint64_t model = game::modelKey(g_name.c_str());
  for (int i = 0; i < kRows; ++i)
  {
    const std::vector<uint32_t> all = choices(table(), Row(i), model);
    // (of the long lists of hair and beards only some)
    const size_t by = ofPerson(Row(i)) ? std::max<size_t>(1, all.size() / 12) : 1;
    for (size_t k = 1; k < all.size(); k += by)
      g_check.todo.push_back({Row(i), all[k]});
  }
  core::log("clothes check: %s, %d to try", keyOf(g_name, g_air).c_str(), int(g_check.todo.size()));
}

void tick(double now)
{
  checkTick(now);
  if (g_hidden && (now - g_since > kHidden || (!g_dirty && !g_working)))
    reveal();
  if (g_working || !g_ped.valid())
    return;
  if (!game::exists(g_ped))
  {
    // (they're gone, and nobody has taken their place yet: a new officer is a moment away)
    g_dirty = false;
    return;
  }
  if (g_dirty && now >= g_at)
  {
    g_dirty = false;
    g_working = true;
    return fleet::inBackground([] {
      work();
      g_working = false;
    });
  }
  // Still on? The game may let go of a piece whose helper it took away.
  if (g_dirty || g_done.empty() || now < g_nextCheck)
    return;
  g_nextCheck = now + 10.0;
  if (game::dead(g_ped) || game::inVehicle(g_ped))
    return;
  int gone = 0;
  for (const Bit& b : missing(g_done, wornBy(g_ped)))
  {
    const Row r = table().rowOf(b);
    if (r != Row::Hat && r != Row::Glasses && r != Row::Headset && r != Row::Mask) // (those can be knocked off)
      ++gone;
  }
  g_lost = gone ? g_lost + 1 : 0;
  if (g_lost >= 2 && g_again < 3)
  {
    core::log("your officer: %d piece(s) gone: once more", gone);
    const int again = g_again + 1;
    dirty(0.0);
    g_again = again;
  }
}

// ---- The page ----
namespace
{
struct Kind
{
  Row row;
  const char* label;
  const char* what;
  int focus;
};
const Kind kKinds[] = {
    {Row::Hair, "Hair", "Your officer's hair, in every uniform.", 1},
    {Row::HairColour, "Hair color", "A beard goes with it.", 1},
    {Row::Beard, "Beard", "Your officer's beard, in every uniform.", 1},
    {Row::Mustache, "Mustache", "Your officer's mustache, in every uniform.", 1},
    {Row::Shirt, "Shirt", "With its own badge, name tag and pants, unless you pick those yourself.", 2},
    {Row::Pants, "Pants", "What your agency wears.", 3},
    {Row::Boots, "Boots", "What your agency wears.", 3},
    {Row::Hat, "Hat", "Hats, caps and helmets of your agency.", 1},
    {Row::Glasses, "Glasses", "Sunglasses, glasses and goggles.", 1},
    {Row::Headset, "Headset", "For the radio, or for the helicopter.", 1},
    {Row::Mask, "Mask", "What covers your officer's face.", 1},
    {Row::Vest, "Vest", "Worn over the shirt, with what's on it.", 2},
    {Row::Belt, "Belt", "The duty belt.", 2},
    {Row::Holster, "Holster", "Beside the one on the belt.", 2},
    {Row::Badge, "Badge", "Your agency's badge.", 2},
    {Row::NameTag, "Name tag", "On the chest.", 2},
    {Row::Gloves, "Gloves", "Riding gloves and tactical gloves.", 2},
    {Row::Watch, "Watch", "On the wrist.", 2},
};

// The game's pieces have no names of their own, and many share a kind (a dozen buzz cuts): those are numbered, so you see
// that it changed.
std::string nameOf(const Look& l, const std::vector<const Look*>& all)
{
  const auto same = [&](const Look* o) { return std::string(o->name) == l.name && std::string(o->colour) == l.colour; };
  std::string name = lang::tr(l.name);
  int number = 0, of = 0;
  for (const Look* o : all)
    if (same(o))
      ++of, number = o == &l ? of : number;
  if (of > 1 && number)
    name += " " + std::to_string(number);
  return *l.colour ? name + "  \xC2\xB7  " + lang::tr(l.colour) : name;
}
} // namespace

std::string summary()
{
  const Picks issued = asIssued();
  int n = 0;
  for (int i = 0; i < kRows; ++i)
    n += (ofPerson(Row(i)) ? g_self[slot()].of[i] != kAsIssued : g_wear.of[i] != issued.of[i]);
  return n == 0 ? std::string("As issued") : n == 1 ? std::string("1 change") : core::fmt("%d changes", n);
}

void rows(std::vector<ui::Item>* items, std::vector<int>* focus, void (*face)(int by))
{
  const Table& t = table();
  const uint64_t model = game::modelKey(g_name.c_str());
  auto add = [&](ui::Item it, int at) {
    items->push_back(std::move(it));
    focus->push_back(at);
  };
  if (face)
  {
    ui::Item it;
    it.label = "Face";
    it.desc = "Right: somebody new. Left: back to one you've seen. Whoever you pick stays your officer.";
    it.value = [] { return g_faces.empty() ? std::string("< Face 1 >") : core::fmt("< Face %d >", g_face + 1); };
    it.select = [face] { face(1); };
    it.adjust = [face](int by) { face(by); };
    add(std::move(it), 1);
  }
  const int w = woman() ? 1 : 0, me = slot();
  const Look* shirt = t.find(Row::Shirt, w != 0, g_wear[Row::Shirt]);
  const Look* hat = t.find(Row::Hat, w != 0, g_wear[Row::Hat]);
  const bool helmet = hat ? t.pieces[hat->at].item == kFlightHelmet : g_wear[Row::Hat] == kAsIssued && visor(g_base);
  const bool suit = shirt ? t.pieces[shirt->at].slot == kOnePiece : onePiece(g_base);
  for (const Kind& k : kKinds)
  {
    if (k.row == Row::Shirt)
      add(ui::section("Uniform"), -1);
    const std::vector<uint32_t> all = choices(t, k.row, model);
    if (all.size() < 2 || (suit && k.row == Row::Pants) || (helmet && k.row == Row::Glasses)) // (flight suits are their own pants)
      continue;
    const Row r = k.row;
    const uint32_t now = ofPerson(r) ? g_self[me][r] : g_wear[r];
    const Look* l = t.find(r, w != 0, now);
    const int at = int(std::find(all.begin(), all.end(), now) - all.begin());
    const std::string value = now == kAsIssued ? lang::tr(ofPerson(r) ? "Their own" : g_air && asIssued()[r] != kAsIssued ? "From patrol" : "As issued") : l ? nameOf(*l, t.of(r, model)) : lang::tr("None");
    ui::Item it;
    it.label = k.label;
    it.desc = lang::tr(k.what);
    if (g_refused >> int(r) & 1)
      it.desc = lang::tr("The game won't put this on here. Try another one.");
    else if (all.size() > 3 && at < int(all.size()))
      it.desc += " " + core::fmt("%d of %d.", at + 1, int(all.size()));
    it.value = [value] { return "< " + value + " >"; };
    it.adjust = [r, model, me](int by) {
      uint32_t& mine = ofPerson(r) ? g_self[me][r] : g_wear[r];
      mine = step(choices(table(), r, model), mine, by);
      g_refused &= ~(1u << int(r));
      g_changed = true;
      dirty(kStill);
    };
    it.select = [f = it.adjust] { f(1); };
    add(std::move(it), k.focus);
  }
  static const bool s_test = [] {
    core::Ini ini;
    ini.load(core::iniPath());
    return ini.geti("clothes_check", 0) != 0;
  }();
  if (s_test)
  {
    ui::Item it = ui::action("Clothes check", "Tries every piece of this uniform once and writes down what the game takes.", [] { check(); });
    it.value = [] {
      return g_check.todo.empty() ? std::string("Start") : core::fmt("%d / %d", int(g_check.at), int(g_check.todo.size()));
    };
    add(std::move(it), 0);
  }
  if (summary() != "As issued" && g_check.todo.empty())
  {
    ui::Item it = ui::action("Undo", "Everything back to how the uniform is issued. The face stays.", [] {
      g_wear = asIssued();
      g_self[slot()] = Picks{};
      g_refused = 0;
      g_changed = true;
      dirty(0.0);
    });
    it.value = [] { return std::string("As issued"); };
    add(std::move(it), 0);
  }
}
} // namespace officerlook
