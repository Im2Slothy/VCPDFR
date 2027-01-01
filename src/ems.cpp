#include "ems.h"

#include "emsrules.h"
#include "police.h"
#include "servicerules.h"

namespace ems
{
namespace
{
bool g_enabled = false;
services::Shift g_shift;
Drill g_drill;

void treatment(int injury)
{
  ui::push({"EMS treatment", [injury](ui::Items& items) {
              if (!active() || g_drill.stage() != Stage::AtScene || injury >= g_drill.call().count)
                return;
              const Injury& area = g_drill.call().injuries[std::size_t(injury)];
              items.push_back(ui::section(name(area.region)));
              for (Supply supply : {Supply::Gauze, Supply::Sutures, Supply::Tourniquet})
              {
                const std::string label = name(supply);
                ui::Item action = ui::action(label, "Use a supply on the selected region in this training scenario.",
                                            [injury, supply] {
                                              if (g_drill.treat(injury, supply))
                                                ui::pop();
                                              else
                                                core::notify("That action didn't resolve this training marker.");
                                            });
                action.value = [supply] { return std::to_string(g_drill.remaining(supply)); };
                items.push_back(std::move(action));
              }
            }});
}

void status(ui::Items& items, const char* label)
{
  items.push_back(ui::info(g_drill.call().title, [label] { return std::string(label); }, g_drill.call().report));
}

void dispatch()
{
  g_drill.offer(core::randInt(0, g_drill.choices() - 1));
}
} // namespace

void reload()
{
  core::Ini ini;
  ini.load(core::iniPath());
  g_enabled = ini.geti("ems_prototype", 0) != 0;
}

void clear()
{
  g_shift.end();
  g_drill = Drill{};
}

bool active()
{
  return g_shift.active();
}

void addClockIn(ui::Items& items)
{
  if (g_enabled)
    items.push_back(ui::link("EMS training shift", "Run a simulated EMS call from dispatch to hospital handoff.", [] {
      if (!g_shift.begin(services::Role::Ems, duty::on()))
        return;
      g_drill = Drill{};
      open();
    }));
}

void addRows(ui::Items& items)
{
  if (!active())
    return;
  switch (g_drill.stage())
  {
  case Stage::Available:
    items.push_back(ui::action("Request a call", "Draw a random EMS training incident.", dispatch));
    break;
  case Stage::Offered:
    status(items, "Call offered");
    items.push_back(ui::action("Accept", "Set the unit en route.", [] { g_drill.accept(); }));
    break;
  case Stage::EnRoute:
    status(items, "En route");
    items.push_back(ui::action("Simulate arrival", "Open the simulated patient assessment.", [] { g_drill.arrive(); }));
    break;
  case Stage::AtScene:
  {
    status(items, "On scene");
    const Call& call = g_drill.call();
    for (int i = 0; i < call.count; ++i)
    {
      const Injury& injury = call.injuries[std::size_t(i)];
      const char* region = name(injury.region);
      if (g_drill.treated(i))
        items.push_back(ui::info(region, [] { return std::string("Treated"); }));
      else
        items.push_back(ui::link(region, std::string("Training supply: ") + name(injury.treatment), [i] { treatment(i); }));
    }
    items.push_back(ui::action("Simulate loading patient", "Complete the marked treatments before transport.", [] {
      if (!g_drill.load())
        core::notify("Finish the marked training treatments before loading.");
    }));
    break;
  }
  case Stage::Transport:
    status(items, "Transporting");
    items.push_back(ui::action("Simulate hospital handoff", "Close out the incident at the hospital.", [] { g_drill.handoff(); }));
    break;
  case Stage::Complete:
    status(items, "Handoff complete");
    items.push_back(ui::action("Request another call", "Return to service and draw a different incident.", dispatch));
    break;
  }
  if (g_drill.stage() != Stage::Available && g_drill.stage() != Stage::Complete)
    items.push_back(ui::action("Cancel call", "Clear the current training incident.", [] { g_drill.cancel(); }));
  items.push_back(ui::action("End EMS training shift", "Return to the normal off-duty menu.", [] {
    clear();
    ui::close();
  }));
}

void open()
{
  if (active() && ui::pageTitle() != "EMS training" && ui::pageTitle() != "EMS treatment")
    ui::push({"EMS training", addRows});
}

void draw()
{
  if (!active() || g_drill.stage() != Stage::AtScene)
    return;
  const std::string page = ui::pageTitle();
  if (page != "EMS training" && page != "EMS treatment")
    return;

  struct Area { Region region; float x, y, w, h; };
  constexpr Area areas[] = {
      {Region::Head, .785f, .282f, .034f, .055f},
      {Region::Torso, .771f, .347f, .062f, .112f},
      {Region::LeftArm, .744f, .350f, .020f, .128f},
      {Region::RightArm, .840f, .350f, .020f, .128f},
      {Region::LeftLeg, .774f, .469f, .024f, .140f},
      {Region::RightLeg, .806f, .469f, .024f, .140f},
  };
  drawRect(.704f, .226f, .196f, .451f, 0x101827F2);
  drawText("Patient assessment", .723f, .242f, .018f, 0xFFFFFFFF, 0);
  for (const Area& area : areas)
  {
    uint32_t color = 0x405369FF;
    for (int i = 0; i < g_drill.call().count; ++i)
      if (g_drill.call().injuries[std::size_t(i)].region == area.region)
        color = g_drill.treated(i) ? 0x61D7A7FF : 0xFFB565FF;
    drawRect(area.x, area.y, area.w, area.h, color);
  }
  drawText("Amber: needs attention", .723f, .618f, .013f, 0xFFB565FF, 0);
  drawText("Green: treated", .723f, .644f, .013f, 0x61D7A7FF, 0);
}
} // namespace ems
