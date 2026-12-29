#include "carsetup.h"

#include <iterator>

#include "game.h"

namespace carsetup
{
namespace
{
#include "car_parts.inc"

const Kind kKindText[] = {
    {"Roof light bar", "The light bar on the roof. An unmarked car with one isn't unmarked any more: people see you coming.",
     true, 30.f, 30.f},
    {"Extra roof lights", "Two more lights that go with the roof light bar.", true, 30.f, 30.f},
    {"Ram bar", "The bar in front of the grille, for pushing cars out of the way.", false, 24.f, 24.f},
    {"Visor lights", "The lights behind the windshield, with the ones in the rear window.", true, 22.f, 22.f},
    {"Grille lights", "Lights in the grille.", true, 18.f, 18.f},
    {"Front bumper lights", "Lights in the front bumper.", true, 18.f, 18.f},
    {"Rear bumper lights", "Lights in the rear bumper.", true, 145.f, 100.f},
    {"Side lights", "Lights low along both sides.", true, -72.f, 105.f},
    {"Body lights", "Small lights on the bodywork.", true, -60.f, 60.f},
    {"Spotlight", "The searchlight beside the windshield.", false, 30.f, 30.f},
    {"Plate reader cameras", "The cameras on the car. The plate reader works the same without them.", false, 40.f, 40.f},
    {"Aerials", "The radio aerials on the roof and the trunk.", false, 100.f, 60.f},
};
static_assert(std::size(kKindText) == size_t(carbuild::kKinds), "one text for each kind");

std::string keyOf(const std::string& dept, const std::string& model)
{
  return "car_parts_" + (dept.empty() ? std::string("undercover") : dept) + "_" + model;
}
} // namespace

const carbuild::Table& table()
{
  static const carbuild::Table t{kCarParts, int(std::size(kCarParts)), kCarClashes, int(std::size(kCarClashes)),
                                 kCarBringers, int(std::size(kCarBringers)), kNoBarLightSet, kFullLightSet};
  return t;
}

const char* model(uint64_t key)
{
  static const std::vector<std::pair<uint64_t, const char*>> s_models = [] {
    std::vector<std::pair<uint64_t, const char*>> out;
    for (const carbuild::Part& p : kCarParts)
      if (out.empty() || std::strcmp(out.back().second, p.model) != 0)
        out.push_back({game::modelKey(p.model), p.model});
    return out;
  }();
  for (const auto& m : s_models)
    if (m.first == key)
      return m.second;
  return "";
}

const Kind& kind(int k)
{
  return kKindText[std::max(0, std::min(carbuild::kKinds - 1, k))];
}

carbuild::Setup load(const core::Ini& ini, const std::string& dept, const std::string& model)
{
  return model.empty() ? carbuild::Setup{} : carbuild::read(table(), model, ini.get(keyOf(dept, model), ""));
}

void store(core::Ini& ini, const std::string& dept, const std::string& model, const carbuild::Setup& s)
{
  if (!model.empty() && (s.own() || !ini.get(keyOf(dept, model), "").empty()))
    ini.set(keyOf(dept, model), carbuild::text(s));
}

carbuild::Setup load(const std::string& dept, uint64_t modelKey)
{
  core::Ini ini;
  ini.load(core::iniPath());
  return load(ini, dept, model(modelKey));
}
} // namespace carsetup
