#include "dressing.h"

#include "hooks.h"
#include "testrules.h"

namespace dressing
{
namespace
{
struct WornKey // VhWornKey (ViceHook 0.29.2)
{
  uint32_t item, category;
  uint8_t key[12];
  uint32_t hasKey;
};
struct BodyControl // VhBodyControl (0.28.1)
{
  uint32_t id;
  float value;
};

std::vector<WornKey> worn(const Ped& p)
{
  static const auto fn = vicehook<int (*)(Ped, WornKey*, int)>("pedWornKeys");
  WornKey got[96];
  const int n = fn && game::exists(p) ? std::min(fn(p, got, int(std::size(got))), int(std::size(got))) : 0;
  return std::vector<WornKey>(got, got + std::max(0, n));
}

std::vector<testrules::Piece> plain(const std::vector<WornKey>& v)
{
  std::vector<testrules::Piece> out;
  for (const WornKey& k : v)
    out.push_back({k.item, k.category});
  return out;
}
} // namespace

std::string text(const Notes& n)
{
  std::string s = core::fmt("%016llX", (unsigned long long)n.model);
  for (const Piece& p : n.worn)
  {
    s += core::fmt(" p%08X:%08X", p.item, p.slot);
    if (p.hasKey)
    {
      s += ':';
      for (uint8_t b : p.key)
        s += core::fmt("%02X", b);
    }
  }
  for (const auto& b : n.body)
    s += core::fmt(" b%08X:%.4f", b.first, b.second);
  return s;
}

bool read(const std::string& s, Notes* n)
{
  *n = Notes{};
  size_t at = 0;
  bool first = true;
  while (at < s.size())
  {
    size_t end = s.find(' ', at);
    if (end == std::string::npos)
      end = s.size();
    const std::string w = s.substr(at, end - at);
    at = end + 1;
    if (w.empty())
      continue;
    if (first)
    {
      n->model = std::strtoull(w.c_str(), nullptr, 16);
      first = false;
      continue;
    }
    const size_t c = w.find(':');
    if (c == std::string::npos)
      continue;
    const uint32_t id = uint32_t(std::strtoul(w.substr(1, c - 1).c_str(), nullptr, 16));
    if (w[0] == 'b')
    {
      const float v = float(std::atof(w.c_str() + c + 1));
      if (std::isfinite(v) && std::fabs(v) < 100.f && n->body.size() < 256)
        n->body.push_back({id, v});
    }
    else if (w[0] == 'p' && n->worn.size() < 96)
    {
      Piece p;
      p.item = id;
      p.slot = uint32_t(std::strtoul(w.substr(c + 1, 8).c_str(), nullptr, 16));
      const size_t k = w.find(':', c + 1);
      if (k != std::string::npos && w.size() == k + 1 + 24)
      {
        p.hasKey = true;
        for (size_t i = 0; i < 12; ++i)
          p.key[i] = uint8_t(std::strtoul(w.substr(k + 1 + i * 2, 2).c_str(), nullptr, 16));
      }
      n->worn.push_back(p);
    }
  }
  return n->model != 0;
}

bool take(const Ped& p, Notes* n)
{
  static const auto body = vicehook<int (*)(Ped, BodyControl*, int)>("pedBody");
  const std::vector<WornKey> now = worn(p);
  if (now.empty())
    return false;
  *n = Notes{};
  n->model = game::model(p);
  for (const WornKey& k : now)
  {
    Piece w;
    w.item = k.item, w.slot = k.category, w.hasKey = k.hasKey != 0;
    std::copy(std::begin(k.key), std::end(k.key), std::begin(w.key));
    n->worn.push_back(w);
  }
  BodyControl shape[160];
  const int m = body ? std::min(body(p, shape, 160), 160) : 0;
  for (int i = 0; i < m; ++i)
    n->body.push_back({shape[i].id, shape[i].value});
  return true;
}

void waitDressed(const Ped& p, const Going& going)
{
  for (int i = 0; i < 80 && going() && game::exists(p) && worn(p).empty(); ++i)
    WAIT(50);
}

int put(const Ped& p, const Notes& n, const Going& going)
{
  static const auto equip = vicehook<BOOL (*)(Ped, const uint8_t*)>("pedWornEquip");
  static const auto takeOff = vicehook<BOOL (*)(Ped, uint32_t)>("pedWornRemove");
  static const auto shape = vicehook<BOOL (*)(Ped, uint32_t, float)>("pedBodySet");
  std::vector<testrules::Piece> want;
  for (const Piece& w : n.worn)
    want.push_back({w.item, w.slot});
  if (!equip || want.empty())
    return 0;
  const double t0 = core::now();
  // What's in a piece's place comes off first: beside the old ones the game takes no more after some twenty.
  for (int round = 0; round < 2; ++round)
  {
    int row = 0;
    for (const Piece& w : n.worn)
    {
      if (!going() || !game::exists(p) || core::now() - t0 > 20.0 || row >= 4)
        break;
      const std::vector<testrules::Piece> now = plain(worn(p));
      if (!w.hasKey || testrules::wears(now, w.item))
        continue;
      for (const testrules::Piece& o : now)
        if (o.slot == w.slot && takeOff && !testrules::wears(want, o.item))
          takeOff(p, o.item);
      row = equip(p, w.key) ? 0 : row + 1;
    }
    if (!going() || !game::exists(p))
      return 0;
    if (takeOff)
      for (uint32_t item : testrules::extra(want, plain(worn(p))))
        takeOff(p, item);
    if (testrules::same(want, plain(worn(p))) == int(want.size()))
      break;
    WAIT(1000);
  }
  if (!going() || !game::exists(p))
    return 0;
  if (shape)
    for (const auto& b : n.body)
      shape(p, b.first, b.second);
  return testrules::same(want, plain(worn(p)));
}

Ped make(uint64_t model, Vector3 at, float heading, const Notes& n, const Going& going)
{
  Ped p;
  const uint64_t key = n.model ? n.model : model;
  if (!key || !going() || !game::loadModel(key, 5000))
    return p;
  game::createPed(key, at, heading, &p);
  game::releaseModel(key);
  if (!game::exists(p))
    return Ped{};
  game::keep(p);
  game::claim(p);
  game::ignoreWorld(p, true);
  game::standStill(p, -1);
  if (!n.empty())
  {
    game::unseen(p, true); // (not while they change)
    waitDressed(p, going);
    const int like = put(p, n, going);
    if (game::exists(p))
      game::unseen(p, false);
    core::log("somebody again: %d of %d pieces", like, int(n.worn.size()));
  }
  if (going())
    return p;
  if (game::exists(p))
  {
    game::unclaim(p);
    game::removePed(p);
  }
  return Ped{};
}
} // namespace dressing
