// The guided first shift: Sergeant Whitlock rides along and takes you through five lessons, each on the real thing: a car you
// pull over, a call dispatch sends, somebody with a warrant. Offered once, at the start of a shift; it can be left and picked
// up again on the career page. It earns points and one piece of gear of your choice before its time.
#include "training.h"

#include "affairs.h"
#include "airone.h"
#include "careerrules.h"
#include "dressing.h"
#include "evidence.h"
#include "fleet.h"
#include "hud.h"
#include "input.h"
#include "jobs.h"
#include "lang.h"
#include "mdt.h"
#include "police.h"
#include "radio.h"
#include "shiftscreen.h"
#include "trainingrules.h"

#include <deque>

namespace training
{
namespace
{
using namespace trainingrules;
enum class State
{
  Fresh, // never asked
  No,    // no, thank you
  Going,
  Passed
};
State g_state = State::Fresh;
Progress g;
bool g_loaded = false, g_on = false, g_asked = false, g_gift = false;
double g_since = 0, g_next = 0, g_sayAt = 0, g_listAt = 0, g_nagAt = 0, g_moveOn = 0, g_bringAt = 0;
std::deque<std::string> g_say;
uint32_t g_said = 0; // lessons whose second line is out, a bit each

std::vector<int> g_casings;
Vector3 g_scene{};
bool g_laid = false;
struct Wanted
{
  Ped ped;
  int blip = 0, gen = 0;
  bool making = false;
  double lostAt = 0;
} g_wanted;

std::wstring path() { return core::dataDir() + L"training.ini"; }

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(path());
  g_state = State(std::max(0, std::min(3, ini.geti("state", 0))));
  g.lesson = std::max(0, std::min(kLessons, ini.geti("lesson", 0)));
  g.well = ini.geti("well", 0);
  g_gift = ini.geti("gift", 0) != 0;
}

void save()
{
  core::Ini ini;
  ini.load(path());
  ini.seti("state", int(g_state)), ini.seti("lesson", g.lesson), ini.seti("well", g.well), ini.seti("gift", g_gift ? 1 : 0);
  ini.save(path());
}

void say(const std::string& line) { g_say.push_back(line); }

void talkTick(double now)
{
  if (g_say.empty() || now < g_sayAt || radio::asking() || voice::transmitting())
    return;
  const std::string line = g_say.front();
  g_say.pop_front();
  g_sayAt = now + 2.0 + double(line.size()) / 15.0;
  const Ped who = partner::ped();
  if (partner::present() && game::distTo(who) < 30.f)
    radio::pedSay(who, line, true);
  else
    core::notify("Sergeant %s: %s", kLast, lang::tr(line).c_str()); // (over your earpiece)
}

void dropWanted()
{
  ++g_wanted.gen;
  game::blipRemove(g_wanted.blip);
  Ped p = g_wanted.ped;
  if (p.valid())
  {
    game::unclaim(p);
    if (game::exists(p) && !contacts::known(p) && !pursuit::involves(p) && !game::dead(p) && (game::inSight(p) || !game::removePed(p)))
      game::ignoreWorld(p, false), game::release(p);
  }
  g_wanted = Wanted{Ped{}, 0, g_wanted.gen, false, 0};
}

// Somebody with a warrant, a little way off.
void makeWanted()
{
  if (g_wanted.making || g_wanted.ped.valid())
    return;
  g_wanted.making = true;
  const int gen = g_wanted.gen;
  const Vector3 here = game::pos(game::me());
  fleet::inBackground([gen, here] {
    const auto going = [gen] { return gen == g_wanted.gen; };
    Vector3 spot{};
    bool found = false;
    for (int i = 0; i < 14 && !found; ++i)
    {
      const float a = core::randFloat(0.f, 6.28f), d = 55.f + 5.f * float(i);
      found = fleet::footSpot(game::vec(here.x + std::cos(a) * d, here.y + std::sin(a) * d, here.z), &spot) && game::dist2d(spot, here) > 30.f && game::dist2d(spot, here) < 170.f;
    }
    Ped p;
    if (found)
      p = dressing::make(game::modelKey(core::chance(0.5f) ? "a_m_x_aa_genpop_casual_mixed_mid_00" : "a_f_x_aa_genpop_casual_mixed_mid_00"), spot, core::randFloat(0.f, 360.f), dressing::Notes{}, going);
    if (!going())
    {
      if (game::exists(p))
        game::unclaim(p), game::removePed(p);
      return;
    }
    g_wanted.making = false;
    if (!game::exists(p))
      return; // (tried again)
    persona::Override o;
    o.warrant = "Failure to appear", o.attitude = 0, o.armed = 0, o.priors = 2, o.nerve = 90;
    persona::setOverride(p, o);
    g_wanted.ped = p;
    g_wanted.blip = game::blipAdd(game::pos(p), "blip_style_objective_minor", nullptr);
    game::blipColour(g_wanted.blip, {"color_yellow", "color_orange"});
    core::log("training: somebody with a warrant, %.0f m off", game::distTo(p));
  });
}

void wantedTick(double now)
{
  const Ped p = g_wanted.ped;
  if (!p.valid())
  {
    if (now > g_wanted.lostAt)
      g_wanted.lostAt = now + 8.0, makeWanted();
    return;
  }
  if (contacts::inCustody(p))
    return game::blipRemove(g_wanted.blip);
  if (!game::exists(p) || game::dead(p) || pursuit::lost(p) || (game::distTo(p) > 400.f && !pursuit::involves(p)))
  {
    core::log("training: the one with the warrant is gone, another one");
    dropWanted();
    g_wanted.lostAt = now + 10.0;
    return;
  }
  game::blipMove(g_wanted.blip, game::pos(p));
}

// Two shell casings, a few steps from where you are.
void layScene()
{
  const Vector3 me = game::pos(game::me());
  Vector3 at{};
  for (int i = 0; i < 12 && !g_laid; ++i)
  {
    const float a = core::randFloat(0.f, 6.28f), d = 14.f + 1.5f * float(i);
    if (!fleet::footSpot(game::vec(me.x + std::cos(a) * d, me.y + std::sin(a) * d, me.z), &at) || game::dist2d(at, me) > 60.f || std::fabs(at.z - me.z) > 4.f)
      continue;
    g_laid = true;
  }
  if (!g_laid)
    return;
  g_scene = at;
  const float a = core::randFloat(0.f, 6.28f);
  for (int i = 0; i < 2; ++i)
    g_casings.push_back(evidence::practice(game::vec(at.x + std::cos(a + 2.6f * float(i)) * 2.6f, at.y + std::sin(a + 2.6f * float(i)) * 2.6f, at.z + 0.95f)));
  game::setWaypoint(at);
  core::log("training: two shell casings laid, %.0f m off", game::dist2d(at, me));
}

Seen seen(double now)
{
  Seen s;
  s.now = now;
  const Ped me = game::me();
  const Vehicle car = game::vehicleOf(me);
  s.inCar = game::exists(car) && car == game::myVehicle() && !airone::up();
  s.lights = s.inCar && game::sirenOn(car);
  Vehicle stopped;
  Ped driver;
  bool pulling = false;
  if (contacts::trafficStop(&stopped, &driver, &pulling) && !pulling)
    s.pulled = true, s.plate = contacts::plateRun(driver), s.asked = contacts::idSeen(driver);
  std::string t, w;
  float d = 0;
  bool c3 = false;
  const int call = callouts::status(&t, &d, &w, &c3);
  s.onCall = call >= 2, s.there = call == 3;
  s.atScene = g_laid && game::dist2d(g_scene, game::pos(me)) < 14.f;
  for (const Ped& p : contacts::custody())
    s.cuffed = true, s.rights |= persona::conduct(p).rightsRead, s.searched |= contacts::searchedThem(p);
  const duty::Stats& n = duty::shift();
  s.nobody = contacts::stoppedCount() == 0 && contacts::custodyCount() == 0 && !pursuit::active();
  s.papers = n.citations + n.warnings, s.calls = n.callouts, s.jailed = n.arrests;
  if (g_laid)
    s.left = int(std::count_if(g_casings.begin(), g_casings.end(), [](int id) { return evidence::lies(id); }));
  return s;
}

std::string how() // the key or button for what's next
{
  const auto key = [](input::Action a) { return input::prompt(a); };
  for (int t = first(Lesson(g.lesson)); t <= last(Lesson(g.lesson)); ++t)
    if (!g.has(t))
      switch (t)
      {
      case Pulled: return "Behind them: " + key(input::Action::Traffic);
      case Plate:
      case Asked:
      case Ended:
      case Cuffed:
      case Rights:
      case Searched: return "Up close: " + key(input::Action::Interact);
      case Taken: return "Menu: " + key(input::Action::Menu);
      case FoundOne:
      case FoundBoth: return "Bag it: " + key(input::Action::Context);
      case Jailed: return "Radio: " + key(input::Action::Radio);
      default: return "";
      }
  return "";
}

void list(double now, double seconds)
{
  std::vector<std::string> lines;
  for (int t = first(Lesson(g.lesson)); t <= last(Lesson(g.lesson)); ++t)
    if (!g.has(t))
      lines.push_back(task(t).what);
  if (lines.empty())
    return;
  if (lines.size() > 3)
    lines.resize(3);
  hud::todo(core::fmt("%s %d/%d", lang::tr("Training").c_str(), g.lesson + 1, kLessons), how(), lines, seconds);
  g_listAt = now;
}

void startLesson(double now)
{
  begin(g, seen(now));
  g_said &= ~(1u << g.lesson);
  g_casings.clear(), g_laid = false;
  dropWanted();
  say(talk(Lesson(g.lesson)).intro);
  if (Lesson(g.lesson) == Lesson::Scene)
    layScene();
  g_moveOn = 0, g_nagAt = now + 120.0;
  list(now, 20.0);
  core::log("training: lesson %d, %s", g.lesson + 1, title(Lesson(g.lesson)));
}

void bring(double now)
{
  if (partner::present() && partner::named() != kLast)
    partner::sendHome();
  if (!partner::present())
    partner::bringAs(kFirst, kLast);
  g_bringAt = now + 30.0;
}

void start(double now)
{
  g_on = true, g_state = State::Going;
  g_say.clear(), g_sayAt = now + 4.0;
  if (g.over())
    g = Progress{};
  bring(now);
  const bool again = g.lesson > 0;
  startLesson(now);
  if (again)
    g_say.push_front("There you are. Let's go on where we stopped.");
  save();
}

void stop()
{
  g_on = false;
  g_say.clear(), g_casings.clear();
  dropWanted();
}

void openGift();
void finish(double now)
{
  (void)now;
  g_state = State::Passed;
  stop();
  const bool career = career::enabled();
  const int pts = career ? points(g) : 0;
  const char* const line = farewell(g);
  if (partner::present())
    radio::pedSay(partner::ped(), line, true);
  std::vector<std::string> lines = {core::fmt("%d of %d lessons done the way they should be.", wellDone(g), kLessons)};
  if (pts > 0)
    career::award(pts), lines.push_back(core::fmt("%d points for your career.", pts));
  g_gift = career && !career::giftable().empty();
  if (g_gift)
    lines.push_back("Pick one piece of gear to have early: My shift, Field training.");
  ui::toast(std::string("Field training: ") + verdict(g), lines, 14.0);
  core::log("training: signed off, %d of %d done well, %d points", wellDone(g), kLessons, pts);
  save();
  if (g_gift)
    radio::later(9.0, [] {
      if (duty::on() && g_gift && !ui::isOpen() && !mdt::up() && !game::inVehicle(game::me()) && !scene::gunfight())
        openGift();
    });
}

void giftRows(ui::Items& items)
{
  items.push_back(ui::section("Yours early: pick one"));
  for (careerrules::Kit k : career::giftable())
  {
    const careerrules::Issue& i = careerrules::issue(k);
    items.push_back(ui::colored(ui::action(i.name, i.gives, [k] {
                                  g_gift = false;
                                  career::gift(k);
                                  save();
                                  ui::toast(std::string("Unlocked: ") + careerrules::issue(k).name, {"A present from Sergeant Whitlock."}, 8.0);
                                  ui::close();
                                }), ui::kGreen));
  }
}

void openGift()
{
  ui::show({"Signed off", [](ui::Items& items) { giftRows(items); }});
}

void openOffer()
{
  ui::show({"Field training", [](ui::Items& items) {
              items.push_back(ui::info("Sergeant Whitlock can ride with you", [] { return std::string("About 15 min"); },
                                       "Five short lessons on the real thing: your car, a traffic stop, a call, a scene and an arrest. It earns points and one piece of gear early."));
              items.push_back(ui::colored(ui::action("Ride with the training officer", "You can stop at any time and go on later.", [] {
                                            ui::close();
                                            start(core::now());
                                          }), ui::kGreen));
              items.push_back(ui::action("Not today", "You're asked again on your next shift.", [] { ui::close(); }));
              items.push_back(ui::action("No, I know the job", "You aren't asked again. It stays under My shift.", [] {
                g_state = State::No;
                save();
                ui::close();
              }));
            }});
}
} // namespace

bool underWay() { return g_on; }
bool quiet() { return g_on && !g.over() && Lesson(g.lesson) != Lesson::Call; }
bool finished()
{
  load();
  return g_state == State::Passed;
}

void tick(double now)
{
  if (now < g_next)
    return;
  g_next = now + 0.25;
  if (!duty::on())
  {
    if (g_on)
      stop();
    g_since = 0, g_asked = false;
    return;
  }
  if (g_since == 0)
    g_since = now;
  load();
  const bool free = !ui::isOpen() && !mdt::up() && !shiftscreen::up() && !callouts::active() && !callouts::pending() && !pursuit::active() && contacts::stoppedCount() == 0 &&
                    contacts::custodyCount() == 0 && !affairs::hearing() && !affairs::relieved() && !airone::up() && !scene::gunfight();
  if (!g_on)
  {
    if (g_asked || now - g_since < 14.0 || !free || jobs::now() != jobrules::Job::Patrol || game::dead(game::me()))
      return;
    g_asked = true;
    if (g_state == State::Going)
      start(now);
    else if (g_state == State::Fresh)
      openOffer();
    return;
  }
  if (game::dead(game::me()))
    return;
  if (!partner::present() && now > g_bringAt && free)
    bring(now); // (they were hurt, or sent home)
  talkTick(now);
  if (g_moveOn != 0)
  {
    if (now < g_moveOn || !g_say.empty() || !free)
      return;
    advance(g, false);
    save();
    return g.over() ? finish(now) : startLesson(now);
  }
  const Lesson l = Lesson(g.lesson);
  if (l == Lesson::Scene && !g_laid && free)
    layScene();
  if (l == Lesson::Arrest)
    wantedTick(now);
  const uint32_t fresh = look(g, seen(now));
  if (fresh != 0)
  {
    for (int t = 0; t < kTasks; ++t)
      if ((fresh >> t) & 1)
        core::log("training: done: %s", task(t).what);
    radio::sfx(radio::Sfx::Select);
    g_nagAt = now + 120.0;
    if (lessonDone(g))
    {
      g_say.clear();
      say(didWell(g) ? talk(l).well : talk(l).almost);
      g_moveOn = now + 6.0;
      dropWanted();
      return;
    }
    if (!((g_said >> g.lesson) & 1))
      g_said |= 1u << g.lesson, say(talk(l).why);
    list(now, 14.0);
  }
  else if (now - g_listAt > 45.0 && !callouts::active() && !ui::isOpen())
    list(now, 12.0);
  if (now > g_nagAt && l == Lesson::Call && !callouts::active() && !callouts::pending())
    g_nagAt = now + 60.0, callouts::request(); // (nobody asked: dispatch sends one)
  if (l == Lesson::Scene && !g.has(FoundBoth) && now > g_nagAt)
    g_nagAt = now + 90.0, game::setWaypoint(g_scene), say("They're still there. Walk around the spot on your map, and hold the light low.");
}

void clear()
{
  stop();
  g_since = 0, g_asked = false;
}

void open()
{
  load();
  ui::push({"Field training", [](ui::Items& items) {
              if (g_gift)
                giftRows(items);
              if (g_state == State::Passed)
                items.push_back(ui::colored(ui::info("Signed off", [] { return std::string(verdict(g)); }, "By Sergeant Whitlock."), ui::kGreen));
              items.push_back(ui::section("Lessons"));
              for (int i = 0; i < kLessons; ++i)
              {
                const bool done = i < g.lesson, well = (g.well >> i) & 1, now = g_on && i == g.lesson;
                items.push_back(ui::colored(ui::info(title(Lesson(i)), [=] { return std::string(now ? "Now" : well ? "Well done" : done ? "Done" : ""); }), well ? ui::kGreen : now ? ui::kBlue : ui::kGrey));
              }
              items.push_back(ui::section(""));
              if (!duty::on())
                return items.push_back(ui::info("Go on duty to start", [] { return std::string(); }));
              if (g_on)
              {
                items.push_back(ui::action("Skip this lesson", "On to the next one. It doesn't count as done well.", [] {
                  g_say.clear(), dropWanted();
                  advance(g, true);
                  save();
                  ui::close();
                  g.over() ? finish(core::now()) : startLesson(core::now());
                }));
                items.push_back(ui::action("Stop for today", "Sergeant Whitlock goes on with you on your next shift.", [] {
                  stop();
                  if (partner::named() == kLast)
                    partner::sendHome();
                  ui::close();
                }));
                items.push_back(ui::action("Stop for good", "You aren't asked again. You can always come back to this page.", [] {
                  stop();
                  g_state = State::No;
                  save();
                  if (partner::named() == kLast)
                    partner::sendHome();
                  ui::close();
                }));
                return;
              }
              if (g_state != State::Passed)
                items.push_back(ui::colored(ui::action(g.lesson > 0 ? "Go on with your training" : "Ride with the training officer", "About fifteen minutes, on the real thing. It earns points and one piece of gear early.", [] {
                                              ui::close();
                                              start(core::now());
                                            }), ui::kGreen));
              else if (!partner::present())
                items.push_back(ui::action("Ride with Sergeant Whitlock", "As your partner for this shift.", [] {
                  ui::close();
                  partner::bringAs(kFirst, kLast);
                }));
            }});
}

void rows(ui::Items& items)
{
  load();
  ui::Item it = ui::link("Field training", "Five short lessons with Sergeant Whitlock beside you.", [] { open(); });
  const std::string value = g_gift ? "Pick your gear" : g_state == State::Passed ? verdict(g) : g_on || g_state == State::Going ? core::fmt("%d of %d", g.lesson, kLessons) : "Not done";
  it.value = [value] { return value; };
  items.push_back(ui::colored(it, g_gift ? ui::kAmber : g_state == State::Passed ? ui::kGreen : 0u));
}
} // namespace training
