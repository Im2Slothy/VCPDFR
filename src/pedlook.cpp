// A person in words, from what they wear. ViceHook (0.28.1 or newer) lists the pieces; pedlooks.inc (tools/gen_pedlooks.py,
// from the game's own clothing lists) has the word and the colour the game gives each. With an older ViceHook only their sex
// and age are known, as before.

#include "pedlook.h"

#include "core.h"
#include "lookwords.h"
#include "police.h"
#include "radio.h"

namespace pedlook
{
namespace
{
template <class Fn>
Fn hook(const char* name)
{
  const HMODULE h = GetModuleHandleA("ViceHook.dll");
  return h ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(h, name))) : nullptr;
}

struct WornPiece // ViceHook's VhWornPiece
{
  uint32_t item, category;
};
using WornFn = int (*)(Ped, WornPiece*, int);

WornFn wornFn()
{
  static const WornFn fn = hook<WornFn>("pedWorn");
  static bool s_told = false;
  if (!fn && !s_told)
    core::log("ped look: this ViceHook can't list clothes (0.28.1 or newer can): people are described by sex and age");
  s_told = true;
  return fn;
}

// 1 a man, 0 a woman, -1 the game doesn't say.
int sexOf(const Ped& p)
{
  constexpr uint64_t kIsPedMale = 0x8B7745B99260A055ull;
  return !game::has(kIsPedMale) ? -1 : PED::IS_PED_MALE(p) != FALSE ? 1 : 0;
}

std::vector<lookwords::Worn> wornBy(const Ped& p)
{
  std::vector<lookwords::Worn> out;
  WornPiece got[96];
  const WornFn fn = wornFn();
  const int n = fn && game::exists(p) ? std::min(fn(p, got, int(std::size(got))), int(std::size(got))) : 0;
  for (int i = 0; i < n; ++i)
    out.push_back({got[i].item, got[i].category});
  return out;
}

lookwords::Look read(const Ped& p, bool log)
{
  const std::vector<lookwords::Worn> worn = wornBy(p);
  const int sex = sexOf(p);
  const lookwords::Look look = lookwords::read(worn, sex == 1);
  if (log)
  {
    std::string raw;
    for (const lookwords::Worn& w : worn)
      raw += core::fmt(" %08X/%08X%s", w.item, w.slot, lookwords::find(w.item) ? "" : "?");
    core::log("ped look: %s (%016llX): \"%s\", %d of %d pieces known, %d by kind only:%s", game::ref(p).c_str(),
              (unsigned long long)game::model(p), lookwords::full(look, sex, persona::of(p).age).c_str(), look.known,
              int(worn.size()), look.plain, raw.c_str());
  }
  return look;
}
} // namespace

bool ready(const Ped& p)
{
  return !wornFn() || !game::exists(p) || !wornBy(p).empty();
}

std::string who(const Ped& p)
{
  return lookwords::who(read(p, false), sexOf(p), persona::of(p).age);
}

std::string brief(const Ped& p)
{
  return lookwords::brief(read(p, false), sexOf(p), persona::of(p).age);
}

std::string full(const Ped& p)
{
  return lookwords::full(read(p, true), sexOf(p), persona::of(p).age);
}

int fitAge(const Ped& p, int age)
{
  // The face, as it was when first asked for: an ID's age never changes.
  static std::vector<std::pair<Ped, int>> s_faces;
  for (const auto& f : s_faces)
    if (f.first == p)
      return lookwords::fitAge(age, f.second);
  const int face = lookwords::read(wornBy(p), true).age;
  if (s_faces.size() >= 256)
    s_faces.erase(s_faces.begin(), s_faces.begin() + 128);
  s_faces.push_back({p, face});
  return lookwords::fitAge(age, face);
}

uint32_t keepOutfit(const Ped& p)
{
  static const auto fn = hook<uint32_t (*)(Ped)>("outfitSave");
  return fn && game::exists(p) ? fn(p) : 0;
}

bool wearOutfit(const Ped& p, uint32_t outfit)
{
  static const auto fn = hook<BOOL (*)(Ped, uint32_t)>("outfitApply");
  const bool ok = fn && outfit && game::exists(p) && fn(p, outfit) != FALSE;
  core::log("ped look: %s %s", game::ref(p).c_str(), ok ? "is dressed as they were" : "couldn't be dressed as they were");
  return ok;
}

void dropOutfit(uint32_t& outfit)
{
  static const auto fn = hook<void (*)(uint32_t)>("outfitRelease");
  if (fn && outfit)
    fn(outfit);
  outfit = 0;
}

bool searchAreas()
{
  static int s_on = -1;
  if (s_on < 0)
  {
    core::Ini ini;
    ini.load(core::iniPath());
    s_on = ini.geti("search_areas", 1) != 0;
  }
  return s_on != 0;
}
} // namespace pedlook
