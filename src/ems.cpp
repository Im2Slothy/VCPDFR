#include "ems.h"

#include "emsrules.h"
#include "emsstretcher.h"
#include "mdt.h"
#include "repair.h"
#include "shiftscreen.h"
#include "emsview.h"
#include "police.h"
#include "servicerules.h"

namespace ems
{
namespace
{
bool g_enabled = false;
services::Shift g_shift;
Drill g_drill;
int g_treatment = -1;
using SceneState = emsstretcher::State;
using WorldAction = emsstretcher::Action;

void runWorldAction(WorldAction action)
{
  if (emsstretcher::perform(action, g_drill.readyToLoad()) && ui::isOpen())
    ui::close();
}

void cancelCall()
{
  emsstretcher::clear();
  g_drill.cancel();
}

const ui::Host kHost{
    [](const ui::Items& items, int* selected, input::Nav* nav) { emsview::input(g_drill, ui::pageTitle() == "EMS treatment" ? g_treatment : -1, items, selected, nav); },
    [](const ui::View& view) { emsview::draw(g_drill, !view.path.empty() && view.path.back() == "EMS treatment" ? g_treatment : -1, view); },
    emsview::block};

void treatment(int injury)
{
  g_treatment = injury;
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
            }, {}, &kHost});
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
  emsstretcher::clear();
  g_shift.end();
  g_drill = Drill{};
  g_treatment = -1;
  emsview::reset();
}

bool active()
{
  return g_shift.active();
}

void addClockIn(ui::Items& items)
{
  if (g_enabled)
    items.push_back(ui::link("EMS training shift", "Set up a real ambulance, practice patient, and stretcher for a training call.", [] {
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
    if (emsstretcher::state() == SceneState::SettingUp)
      items.push_back(ui::info("Setting up the scene", [] { return std::string("Please wait"); }));
    else
      items.push_back(ui::action("Set up practice scene", "Stage an ambulance, stretcher, and practice patient near this area.", [] {
        if (game::inVehicle(game::me()))
          core::notify("Step out of your vehicle before setting up the EMS practice scene.");
        else
          emsstretcher::setup();
      }));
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
        items.push_back(ui::link(region, std::string("Training supply: ") + name(injury.treatment), [i] {
          if (emsstretcher::byPatient())
            treatment(i);
          else
            core::notify("Move beside the practice patient first.");
        }));
    }
    const WorldAction action = emsstretcher::available(g_drill.readyToLoad());
    if (action != WorldAction::None)
      items.push_back(ui::action(emsstretcher::label(action), "Use the stretcher at the scene.", [action] { runWorldAction(action); }));
    else
      items.push_back(ui::info("Stretcher", [] { return std::string("Use near the stretcher"); }));
    break;
  }
  case Stage::Transport:
    status(items, "Transporting");
    items.push_back(ui::action("End transport drill", "Complete the simulated hospital handoff.", [] {
      if (g_drill.handoff())
        emsstretcher::clear();
    }));
    break;
  case Stage::Complete:
    status(items, "Handoff complete");
    items.push_back(ui::action("Request another call", "Return to service and draw a different incident.", dispatch));
    break;
  }
  if (g_drill.stage() != Stage::Available && g_drill.stage() != Stage::Complete)
    items.push_back(ui::action("Cancel call", "Clear the current training incident.", cancelCall));
  items.push_back(ui::action("End EMS training shift", "Return to the normal off-duty menu.", [] {
    clear();
    ui::close();
  }));
}

void open()
{
  if (active() && ui::pageTitle() != "EMS training" && ui::pageTitle() != "EMS treatment")
  {
    g_treatment = -1;
    emsview::reset();
    ui::push({"EMS training", addRows, {}, &kHost});
  }
}

void tick(double now)
{
  if (!active())
    return;
  emsstretcher::tick(now);
  const SceneState state = emsstretcher::state();
  if (state == SceneState::Failed && (g_drill.stage() == Stage::AtScene || g_drill.stage() == Stage::Transport))
  {
    cancelCall();
    return;
  }
  if (state == SceneState::Parked && g_drill.stage() == Stage::EnRoute)
    g_drill.arrive();
  if (state == SceneState::Loaded && g_drill.stage() == Stage::AtScene && g_drill.load())
    core::notify("Patient secured in rear seat %d.", emsstretcher::passengerSeat());

  const WorldAction action = emsstretcher::available(g_drill.readyToLoad());
  if (action != WorldAction::None && game::gameFocused() && !ui::isOpen() && !mdt::up() && !repair::up() && !shiftscreen::up())
    prompt::offer(emsstretcher::label(action), [action] { runWorldAction(action); });
}

} // namespace ems
