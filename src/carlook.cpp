// A car in words: "White Buffalo". The name is the game's own for the model. The colour is read off the car: its body
// paint is one of its parts, and carlooks.inc (tools/gen_carlooks.py, from the game's data) has the plain word for each.

#include "carlook.h"

#include "core.h"
#include "police.h"

#include <algorithm>
#include <iterator>

namespace carlook
{
namespace
{
#include "carlooks.inc"

const CarName* find(const Vehicle& v)
{
  const uint64_t model = game::model(v);
  const auto it = std::lower_bound(std::begin(kCarNames), std::end(kCarNames), model,
                                   [](const CarName& c, uint64_t x) { return c.model < x; });
  return it != std::end(kCarNames) && it->model == model ? &*it : nullptr;
}

// The parts on it: read by VCPDFR itself, or by ViceHook where that isn't possible (another version of the game).
std::vector<uint32_t> partsOf(const Vehicle& v)
{
  std::vector<uint32_t> parts = vparts::list(v);
  using Get = int (*)(Vehicle, uint32_t*, int); // (looked up: not in every ViceHook)
  static const Get get = reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ViceHook.dll"), "getVehicleParts")));
  if (parts.empty() && get)
  {
    uint32_t got[512];
    const int n = get(v, got, int(std::size(got)));
    parts.assign(got, got + std::clamp(n, 0, int(std::size(got))));
  }
  return parts;
}

// "White %s", or nullptr.
const char* colour(const Vehicle& v)
{
  const std::vector<uint32_t> parts = partsOf(v);
  for (const uint32_t part : parts)
  {
    const auto it = std::lower_bound(std::begin(kBodyPaints), std::end(kBodyPaints), part,
                                     [](const BodyPaint& p, uint32_t x) { return p.part < x; });
    if (it != std::end(kBodyPaints) && it->part == part)
      return kColours[it->colour];
  }
  static int s_told = 0;
  if (s_told < 5)
  {
    ++s_told;
    core::log("car look: no body paint known among the %d parts of %s (%016llX)", int(parts.size()), name(v).c_str(),
              (unsigned long long)game::model(v));
  }
  return nullptr;
}
} // namespace

std::string name(const Vehicle& v)
{
  const CarName* const c = find(v);
  return c ? c->name : "";
}

bool road(const Vehicle& v)
{
  if (const CarName* const c = find(v))
    return c->road;
  // Not one of the game's own (another mod's): what the game can say about it.
  constexpr uint64_t kBoat = 0xA48BC4EA86630383ull, kTrain = 0x3E120E8B03F73707ull; // IS_THIS_MODEL_A_BOAT / _TRAIN
  const uint64_t m = game::model(v);
  return !(game::has(kBoat) && (vh::invoke<uint64_t>(kBoat, m) & 0xFF)) && !(game::has(kTrain) && (vh::invoke<uint64_t>(kTrain, m) & 0xFF));
}

std::string describe(const Vehicle& v)
{
  if (!game::exists(v))
    return {};
  const std::string n = name(v);
  const char* const c = colour(v);
  return c ? core::fmt(c, n.empty() ? "vehicle" : n.c_str()) : n;
}
} // namespace carlook
