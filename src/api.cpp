// The station of sdk/vcpdfr/vcpdfr.h: its desks (VcpdfrStation), the plugins that come to them, and the wire, which is what
// goes out over ViceHook's event bus and what Lua and JS mods ask for on it. docs/SDK.md is the guide.
#include "api.h"
#include "crews.h"
#include "evidence.h"
#include "heist.h"
#include "jobs.h"
#include "odd.h"
#include "shiftcard.h"
#include "storm.h"

#include "core.h"
#include "hud.h"
#include "input.h"
#include "police.h"
#include "radio.h"

#include "../sdk/vcpdfr/vcpdfr.h"

#include <psapi.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

extern HMODULE g_module;

namespace api
{
namespace
{
// ---- Who's calling ----
// Plugins run their own scripts as fibers on the same thread as VCPDFR's: a call from VCPDFR's own fiber (one of its
// callbacks) can act at once; one from another plugin's script is queued, so it never runs in the middle of
// something VCPDFR's script was doing when it last waited.
void* g_fiber = nullptr;

bool ours()
{
  return g_fiber && GetCurrentFiber() == g_fiber;
}

std::vector<std::function<void()>> g_queue;

void run(std::function<void()> fn)
{
  if (ours())
    fn();
  else if (g_queue.size() < 256)
    g_queue.push_back(std::move(fn));
}

// ---- Plugins that crash ----
// What VCPDFR calls in a plugin runs in here. If it crashes, the plugin is turned off on the next frame (tick), and nothing of
// its is called again. The shift goes on.
std::vector<HMODULE> g_crashed;
std::string g_crashedIn;

bool crashed(HMODULE plugin)
{
  return std::find(g_crashed.begin(), g_crashed.end(), plugin) != g_crashed.end();
}

#ifdef _MSC_VER
int isCrash(unsigned long code)
{
  return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_PRIV_INSTRUCTION ||
                 code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == EXCEPTION_IN_PAGE_ERROR || code == 0xE06D7363 // (a C++ throw)
             ? EXCEPTION_EXECUTE_HANDLER
             : EXCEPTION_CONTINUE_SEARCH;
}
unsigned long tried(void (*fn)(void*), void* ctx)
{
  __try
  {
    fn(ctx);
    return 0;
  }
  __except (isCrash(GetExceptionCode()))
  {
    return GetExceptionCode();
  }
}
#else
unsigned long tried(void (*fn)(void*), void* ctx)
{
  fn(ctx);
  return 0;
}
#endif

std::string moduleName(HMODULE m);

// Calls FN, which calls the plugin. FALSE: it crashed.
template <class F>
bool guarded(HMODULE plugin, const char* in, F fn)
{
  const unsigned long code = tried([](void* f) { (*static_cast<F*>(f))(); }, &fn);
  if (!code)
    return true;
  g_crashed.push_back(plugin);
  g_crashedIn = in;
  core::log("plugin %s crashed in %s (0x%08lX): it's turned off", moduleName(plugin).c_str(), in, code);
  return false;
}

// A plugin's callback may only be called while the plugin that registered it is still loaded, and hasn't crashed.
bool alive(HMODULE plugin, const void* fn)
{
  if (!fn)
    return false;
  HMODULE h = nullptr;
  return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(fn), &h) &&
         h == plugin && !crashed(plugin);
}

// The plugin is still loaded (its base address is still a module's).
bool loaded(HMODULE plugin)
{
  HMODULE h = nullptr;
  return plugin &&
         GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(plugin), &h) &&
         h == plugin;
}

std::string moduleName(HMODULE m)
{
  wchar_t path[MAX_PATH] = {};
  if (!m || !GetModuleFileNameW(m, path, MAX_PATH))
    return "a plugin";
  const wchar_t* name = wcsrchr(path, L'\\');
  name = name ? name + 1 : path;
  std::string out;
  for (const wchar_t* c = name; *c; ++c)
    out += *c < 128 ? char(*c) : '?';
  return out;
}

int copyOut(const std::string& s, char* buf, int cap)
{
  if (buf && cap > 0)
  {
    const size_t n = std::min(s.size(), size_t(cap - 1));
    memcpy(buf, s.data(), n);
    buf[n] = 0;
  }
  return int(s.size());
}

std::string str(const char* s)
{
  return s ? std::string(s) : std::string();
}

Entity ent(VcEntity e)
{
  Entity out;
  out.a = e.a, out.b = e.b;
  return out;
}

VcEntity lent(const Entity& e)
{
  VcEntity out;
  out.a = e.a, out.b = e.b;
  return out;
}

// ---- The player's status (what the status bar shows) ----
int status()
{
  if (!duty::on())
    return VC_OFF_DUTY;
  if (pursuit::active())
    return VC_CHASE;
  if (callouts::in1099())
    return VC_SHOTS_FIRED;
  std::string title, where;
  float dist = 0.f;
  bool code3 = false;
  const int call = callouts::status(&title, &dist, &where, &code3);
  if (call == 1)
    return VC_OFFERED;
  if (call >= 2)
    return call == 3 ? VC_ON_SCENE : VC_EN_ROUTE;
  bool traffic = false;
  if (contacts::stoppedCount(&traffic) > 0)
  {
    const Ped driver = contacts::stoppedDriverNear(150.f);
    if (driver.valid() && contacts::highRisk(driver))
      return VC_FELONY_STOP;
    return traffic ? VC_TRAFFIC_STOP : VC_FOOT_STOP;
  }
  if (contacts::custodyCount() > 0 && !transport::allTaken())
    return VC_PRISONER;
  if (callouts::busy())
    return VC_BUSY;
  return VC_PATROL;
}

const char* statusName(int s)
{
  static const char* const k[] = {"off_duty", "patrol", "busy", "offered", "en_route", "on_scene",
                                  "traffic_stop", "felony_stop", "foot_stop", "prisoner", "chase", "shots_fired"};
  return s >= 0 && s < int(sizeof(k) / sizeof(k[0])) ? k[s] : "unknown";
}

std::string statusJson()
{
  const Vector3 here = game::pos(game::me());
  const int s = status();
  return core::fmt("{\"code\":%d,\"status\":\"%s\",\"on_duty\":%s,\"free\":%s,\"job\":\"%s\",\"callsign\":%s,"
                   "\"department\":%s,\"department_key\":%s,\"district\":%s,\"units\":%d,\"prisoners\":%d}",
                   s, statusName(s), duty::on() ? "true" : "false", callouts::available() ? "true" : "false",
                   jobrules::key(jobs::now()), json(radio::callsign()).c_str(), json(duty::department()).c_str(),
                   json(duty::departmentKey()).c_str(), json(radio::district(here)).c_str(), backup::count(),
                   contacts::custodyCount());
}

// ---- Menu rows ----
struct MenuRow
{
  int id = 0;
  HMODULE plugin = nullptr;
  std::string label, about;
  VcRow row{};
};
std::vector<MenuRow> g_rows;
int g_nextRow = 1;

// ---- Plugin callouts ----
struct Script
{
  HMODULE plugin = nullptr;
  std::string id;
  VcCall cb{}; // the strings in it aren't used after registration (copied into the definition)
  bool removed = false;
};
std::vector<Script> g_scripts;

// The info a callback gets: kept alive here while it runs.
callouts::Info g_info;
VcCallInfo g_cinfo;

const VcCallInfo* fillInfo()
{
  g_info = callouts::Info{};
  callouts::info(&g_info);
  g_cinfo = VcCallInfo{};
  g_cinfo.size = sizeof(g_cinfo);
  g_cinfo.id = g_info.id.c_str();
  g_cinfo.title = g_info.title.c_str();
  g_cinfo.details = g_info.details.c_str();
  g_cinfo.stage = g_info.state;
  g_cinfo.code = g_info.code;
  g_cinfo.scene = {g_info.scene.x, g_info.scene.y, g_info.scene.z};
  g_cinfo.heading = g_info.heading;
  g_cinfo.suspects = g_info.suspects;
  g_cinfo.suspectsLeft = g_info.left;
  return &g_cinfo;
}

Script* script(int i)
{
  if (i < 0 || i >= int(g_scripts.size()) || g_scripts[size_t(i)].removed)
    return nullptr;
  return &g_scripts[size_t(i)];
}

// ---- The desks ----
const char* modVersion()
{
  return MOD_VERSION;
}
void logLine(HMODULE self, const char* text)
{
  core::log("plugin %s: %s", moduleName(self).c_str(), text ? text : "");
}
int folder(char* buf, int cap)
{
  return copyOut(core::toUtf8(core::dataDir() + L"plugins\\"), buf, cap);
}

// ---- Shift
const VcShiftDesk kShift = {
    sizeof(VcShiftDesk),
    []() -> int { return duty::on(); },
    status,
    []() -> int { return callouts::available(); },
    [] { return int(jobs::now()); },
    [](char* buf, int cap) { return copyOut(radio::callsign(), buf, cap); },
    [](char* buf, int cap) { return copyOut(duty::department(), buf, cap); },
    [](char* buf, int cap) { return copyOut(duty::departmentKey(), buf, cap); },
    [](VcPoint at, char* buf, int cap) { return copyOut(radio::district(game::vec(at.x, at.y, at.z)), buf, cap); },
    [] {
      const Vehicle v = duty::patrolCar();
      return game::exists(v) ? lent(v) : VcEntity{0, 0};
    },
    [] {
      const Ped p = partner::present() ? partner::ped() : Ped{};
      return game::exists(p) ? lent(p) : VcEntity{0, 0};
    },
};

// ---- Radio
void radioSay(const char* text)
{
  const std::string t = str(text);
  if (!t.empty())
    run([t] { radio::say(t); });
}
void radioNotice(const char* text)
{
  const std::string t = str(text);
  if (!t.empty())
    run([t] { core::notify("%s", t.c_str()); });
}
void radioCard(const char* title, const char* text, uint32_t colour)
{
  std::vector<std::string> lines(1);
  for (const char* c = text ? text : ""; *c; ++c)
    if (*c != '\n')
      lines.back() += *c;
    else if (lines.size() < 8)
      lines.emplace_back();
    else
      break;
  const std::string head = str(title);
  run([head, lines, colour] { hud::report(head, lines, 8.0, colour); });
}
void radioSend(int unit)
{
  run([unit] {
    switch (unit)
    {
    case VC_UNIT_CODE2: return backup::request(backup::Type::Patrol2);
    case VC_UNIT_CODE3: return backup::request(backup::Type::Patrol3);
    case VC_UNIT_SWAT: return backup::request(backup::Type::Swat);
    case VC_UNIT_AIR: return backup::request(backup::Type::Air);
    case VC_UNIT_EMS: return backup::request(backup::Type::Ems);
    case VC_UNIT_TRANSPORT: transport::request(); return;
    case VC_UNIT_K9: k9::request(); return;
    case VC_UNIT_TOW: tow::requestLooking(); return;
    default: return;
    }
  });
}
const VcRadioDesk kRadio = {sizeof(VcRadioDesk), radioSay, radioNotice, radioCard, radioSend, [] { return backup::count(); }};

// ---- People
void peopleStop(VcEntity p)
{
  const Ped ped = ent(p);
  run([ped] {
    if (game::exists(ped) && !game::dead(ped) && !contacts::isStopped(ped) && !contacts::inCustody(ped))
      contacts::stop(ped);
  });
}
void peopleArrest(VcEntity p)
{
  const Ped ped = ent(p);
  run([ped] {
    if (game::exists(ped) && !game::dead(ped) && !contacts::inCustody(ped))
      contacts::arrest(ped);
  });
}
void peopleLetGo(VcEntity p, int ticket)
{
  const Ped ped = ent(p);
  run([ped, ticket] {
    if (game::exists(ped) && (contacts::isStopped(ped) || contacts::inCustody(ped)))
      contacts::release(ped, ticket != 0);
  });
}
void peopleTreat(VcEntity p, int yes)
{
  const Ped ped = ent(p);
  run([ped, yes] { yes ? contacts::addSuspect(ped) : contacts::dropSuspect(ped); });
}
void peoplePapers(VcEntity p, const VcPapers* papers)
{
  if (!papers || papers->size < sizeof(uint32_t))
    return;
  // A plugin made with an older header has a shorter struct: what isn't in it is left alone.
  VcPapers r{};
  r.alcohol = -1.f, r.gun = r.mood = r.licence = -1;
  memcpy(&r, papers, std::min(size_t(papers->size), sizeof(r)));
  persona::Override o;
  o.first = str(r.first), o.last = str(r.last);
  o.warrant = str(r.warrant), o.noWarrant = r.warrant && !*r.warrant;
  o.bac = r.alcohol, o.armed = r.gun, o.attitude = r.mood;
  static const char* const kLicence[] = {"Valid", "Suspended", "Expired", "None"};
  if (r.licence >= VC_LICENCE_VALID && r.licence <= VC_LICENCE_NONE)
    o.license = kLicence[r.licence];
  persona::setOverride(ent(p), o); // a record, no game state: safe at once
}
void peopleCharge(VcEntity p, const char* with)
{
  if (with && *with)
    persona::conduct(ent(p)).extra.push_back(with);
}
const VcPeopleDesk kPeople = {
    sizeof(VcPeopleDesk),
    [](VcEntity p) -> int { return contacts::isStopped(ent(p)); },
    [](VcEntity p) -> int { return contacts::inCustody(ent(p)); },
    [](VcEntity p) -> int { return contacts::isSuspect(ent(p)); },
    peopleStop, peopleArrest, peopleLetGo, peopleTreat, peoplePapers, peopleCharge,
    [](VcEntity p, char* buf, int cap) {
      const Ped ped = ent(p);
      return copyOut(game::exists(ped) ? persona::realName(ped) : std::string(), buf, cap);
    },
};

// ---- Chases
void chaseStart(VcEntity p, const char* why)
{
  const Ped ped = ent(p);
  const std::string reason = why && *why ? why : "Fleeing suspect";
  run([ped, reason] { pursuit::start(ped, reason.c_str()); });
}
void chaseEnd(const char* how)
{
  const std::string outcome = how && *how ? how : "Pursuit called off";
  run([outcome] {
    static std::string s_how; // pursuit::end may keep the text
    s_how = outcome;
    pursuit::end(s_how.c_str());
  });
}
const VcChaseDesk kChase = {
    sizeof(VcChaseDesk), chaseStart, []() -> int { return pursuit::active(); },
    [](VcEntity p) -> int { return pursuit::involves(ent(p)); }, chaseEnd,
};

// ---- Evidence
void evidenceBag(VcEntity from, const char* what, const char* where)
{
  const Ped ped = ent(from);
  const std::string w = str(what), at = str(where);
  if (!w.empty())
    run([ped, w, at] { evidence::handedIn(ped, w, at); });
}
const VcEvidenceDesk kEvidence = {
    sizeof(VcEvidenceDesk), evidenceBag,
    [](VcEntity p) {
      const Ped ped = ent(p);
      return game::exists(ped) ? evidence::backing(persona::realName(ped)) : 0;
    },
    [] { return evidence::news(); },
};

// ---- The career
const VcCareerDesk kCareer = {
    sizeof(VcCareerDesk), []() -> int { return career::enabled(); },
    [](char* buf, int cap) {
      std::string rank, next;
      float part = 0.f;
      return copyOut(career::standing(&rank, &next, &part) ? rank : std::string(), buf, cap);
    },
    [](char* buf, int cap, float* part) {
      std::string rank, next;
      float way = 0.f;
      const bool any = career::standing(&rank, &next, &way);
      if (part)
        *part = any ? way : 0.f;
      return copyOut(any ? next : std::string(), buf, cap);
    },
    [](char* buf, int cap, int* have, int* need) {
      std::string what;
      int h = 0, n = 0;
      if (!shiftcard::goal(&what, &h, &n))
        what.clear(), h = n = 0;
      if (have)
        *have = h;
      if (need)
        *need = n;
      return copyOut(what, buf, cap);
    },
};

// ---- Calls
// Those a plugin wrote the callouts.ini way: they go with it.
struct IniCall
{
  HMODULE plugin = nullptr;
  std::string id;
};
std::vector<IniCall> g_iniCalls;

int callsAddText(HMODULE self, const char* text, const char* from)
{
  const std::string ini = str(text);
  for (size_t at = 0; self && at < ini.size();)
  {
    const size_t end = std::min(ini.find('\n', at), ini.size());
    const size_t open = ini.find_first_not_of(" \t", at);
    if (open < end && ini[open] == '[')
    {
      const size_t close = std::min(ini.find(']', open), end);
      const std::string id = ini.substr(open + 1, close - open - 1);
      // An id that's added again belongs to whoever did it last.
      g_iniCalls.erase(std::remove_if(g_iniCalls.begin(), g_iniCalls.end(), [&id](const IniCall& c) { return c.id == id; }),
                       g_iniCalls.end());
      g_iniCalls.push_back({self, id});
    }
    at = end + 1;
  }
  return ini.empty() ? 0 : callouts::registerIni(ini, from && *from ? from : self ? moduleName(self) : "a plugin");
}
int callsAdd(HMODULE self, const VcCall* c)
{
  if (!c || c->size < offsetof(VcCall, over) + sizeof(void*) || !c->id || !*c->id || !c->title || !*c->title)
    return 0;
  // The same id again takes the old one's place (which stays in the list, marked removed: the numbers don't move).
  for (Script& s : g_scripts)
    s.removed = s.removed || s.id == c->id;
  Script s;
  s.plugin = self;
  s.id = c->id;
  s.cb = *c;
  g_scripts.push_back(s);
  if (!callouts::addScripted(c->id, c->title, str(c->details), str(c->arrival), c->code, c->often, int(g_scripts.size()) - 1, moduleName(self)))
    g_scripts.back().removed = true;
  return !g_scripts.back().removed;
}
void callsRemove(const char* id)
{
  const std::string i = str(id);
  if (i.empty())
    return;
  for (Script& s : g_scripts)
    s.removed = s.removed || s.id == i;
  callouts::removeById(i);
}
int callsOffer(const char* id, char* whyNot, int cap)
{
  const std::string i = str(id);
  if (i.empty())
    return copyOut("unknown id", whyNot, cap), 0;
  if (!ours())
  {
    // Offering builds the scene (it can wait): done on VCPDFR's script. The wire has the answer.
    run([i] { callouts::offerById(i); });
    return copyOut("", whyNot, cap), 1;
  }
  const char* no = callouts::offerById(i);
  copyOut(str(no), whyNot, cap);
  return !no;
}
int callsCurrent(VcCallInfo* out)
{
  if (!out || out->size < sizeof(VcCallInfo))
    return 0;
  static callouts::Info s_info; // its texts are good until the next time
  s_info = callouts::Info{};
  *out = VcCallInfo{};
  out->size = sizeof(VcCallInfo);
  if (!callouts::info(&s_info))
    return 0;
  *out = {sizeof(VcCallInfo), s_info.id.c_str(), s_info.title.c_str(), s_info.details.c_str(), s_info.state, s_info.code,
          {s_info.scene.x, s_info.scene.y, s_info.scene.z}, s_info.heading, s_info.suspects, s_info.left};
  return 1;
}
int callsSuspect(VcEntity p)
{
  return callouts::addSuspect(ent(p)); // bookkeeping, and a blip on the next frame: safe at once
}
void callsEnd(const char* how)
{
  const std::string outcome = how && *how ? how : "Code 4";
  run([outcome] {
    static std::string s_how;
    s_how = outcome;
    callouts::finish(s_how.c_str());
  });
}
const VcCallsDesk kCalls = {sizeof(VcCallsDesk), callsAdd, callsAddText, callsRemove, callsOffer, callsCurrent, callsSuspect, callsEnd};

// ---- The menu
int menuAdd(HMODULE self, const VcRow* row)
{
  if (!row || row->size < offsetof(VcRow, shown) + sizeof(void*) || !row->label || !row->press)
    return 0;
  MenuRow r;
  r.id = g_nextRow++;
  r.plugin = self;
  r.label = row->label;
  r.about = str(row->about);
  r.row = *row;
  g_rows.push_back(r);
  return r.id;
}
void menuRemove(int number)
{
  g_rows.erase(std::remove_if(g_rows.begin(), g_rows.end(), [number](const MenuRow& r) { return r.id == number; }),
               g_rows.end());
}

// ---- The city
uint64_t cityLook()
{
  std::vector<uint64_t> seen;
  for (const Ped& p : game::nearbyPeds(120.f, 48))
    if (game::isHuman(p) && !game::isCop(p) && !game::isPlayer(p) && !game::dead(p) && !game::storyPed(p))
    {
      const uint64_t m = game::model(p);
      if (m && !game::storyModel(m) && std::find(seen.begin(), seen.end(), m) == seen.end())
        seen.push_back(m);
    }
  return seen.empty() ? 0 : seen[size_t(core::randInt(0, int(seen.size()) - 1))];
}

// ---- What plugins make: removed when the plugin is unloaded or turned off ----
struct Made
{
  HMODULE plugin = nullptr;
  Entity e{};
  bool vehicle = false;
};
std::vector<Made> g_made;

void trackIt(HMODULE plugin, const Entity& e, bool vehicle)
{
  if (!plugin || !(e.a || e.b))
    return;
  for (const Made& m : g_made)
    if (m.e == e)
      return;
  g_made.push_back({plugin, e, vehicle});
}

// One of them goes. A person is out of VCPDFR's hands first (a stop, custody); a car you're in is only let go.
bool takeAway(const Made& m)
{
  if (!game::exists(m.e))
    return false;
  if (m.vehicle)
  {
    if (m.e == game::vehicleOf(game::me()))
      return game::release(m.e), false;
    Vehicle v = m.e;
    return game::removeVehicle(v);
  }
  if (contacts::isStopped(m.e))
    contacts::letGo(m.e);
  if (contacts::known(m.e))
    contacts::handOver(m.e);
  contacts::dropSuspect(m.e);
  Ped p = m.e;
  return game::removePed(p);
}

// All a plugin made: people first, then cars.
void cleanUp(HMODULE plugin)
{
  int gone[2] = {0, 0};
  for (int cars = 0; cars < 2; ++cars)
    for (size_t i = 0; i < g_made.size();)
    {
      const Made m = g_made[i];
      if (m.plugin != plugin || m.vehicle != (cars == 1))
      {
        ++i;
        continue;
      }
      gone[cars] += takeAway(m);
      g_made.erase(g_made.begin() + long(i));
    }
  if (gone[0] || gone[1])
    core::log("plugin cleanup: %d person(s), %d vehicle(s) removed", gone[0], gone[1]);
}

// E if a plugin made it, and off the list.
bool noLongerTheirs(const Entity& e, Made* was)
{
  const auto m = std::find_if(g_made.begin(), g_made.end(), [&e](const Made& x) { return x.e == e; });
  if (m == g_made.end())
    return false;
  *was = *m;
  g_made.erase(m);
  return true;
}

VcEntity cityPerson(HMODULE plugin, uint64_t model, VcPoint at, float heading)
{
  Ped p;
  if (!model || !game::loadModel(model, 4000))
    return VcEntity{0, 0};
  game::createPed(model, game::vec(at.x, at.y, at.z), heading, &p);
  game::releaseModel(model);
  if (!game::exists(p))
    return VcEntity{0, 0};
  game::keep(p);
  trackIt(plugin, p, false);
  return lent(p);
}
VcEntity cityCar(HMODULE plugin, uint64_t model, VcPoint at, float heading)
{
  Vehicle v;
  if (!model || !game::loadModel(model, 4000))
    return VcEntity{0, 0};
  game::createVehicle(model, game::vec(at.x, at.y, at.z), heading, &v);
  game::releaseModel(model);
  if (!game::exists(v))
    return VcEntity{0, 0};
  game::keep(v);
  trackIt(plugin, v, true);
  return lent(v);
}
void cityAdopt(HMODULE plugin, VcEntity e)
{
  const Entity x = ent(e);
  if (game::exists(x))
    trackIt(plugin, x, !game::isPed(x));
}
void cityHandBack(VcEntity e)
{
  const Entity x = ent(e);
  run([x] {
    Made m;
    // (Somebody you've stopped or cuffed stays where they are: they're VCPDFR's now.)
    if (noLongerTheirs(x, &m) && game::exists(x) && (m.vehicle || !(contacts::isStopped(x) || contacts::inCustody(x))))
      game::release(x);
  });
}
void cityRemove(VcEntity e)
{
  const Entity x = ent(e);
  run([x] {
    Made m;
    if (noLongerTheirs(x, &m))
      takeAway(m);
  });
}
uint64_t cityCarLook()
{
  std::vector<uint64_t> seen;
  for (const Vehicle& v : game::nearbyVehicles(160.f, 32))
  {
    const Ped dr = game::driverOf(v);
    if (game::exists(dr) && !game::isCop(dr) && !game::isPlayer(dr))
    {
      const uint64_t m = game::model(v);
      if (m && std::find(seen.begin(), seen.end(), m) == seen.end())
        seen.push_back(m);
    }
  }
  return seen.empty() ? 0 : seen[size_t(core::randInt(0, int(seen.size()) - 1))];
}

const VcCityDesk kCity = {
    sizeof(VcCityDesk),
    [](const char* name) { return name && *name ? game::modelKey(name) : uint64_t(0); },
    cityLook, cityCarLook, cityPerson, cityCar, cityAdopt, cityHandBack, cityRemove,
    [] { return storm::now(); },
    [](char* buf, int cap) { return copyOut(storm::line(), buf, cap); },
};

// ---- The wire
// Event subscriptions made for plugins: kept, so they can be dropped when the plugin is unloaded.
struct Sub
{
  int id = 0;
  HMODULE plugin = nullptr;
};
std::vector<Sub> g_subs;

// ViceHook's bus takes an event's whole name, or "*" for every event. "vcpdfr.*" is every event for the bus, and this
// passes on the ones that begin that way. Never freed before VCPDFR goes: the bus may be calling it as it's dropped.
struct Filter
{
  int id = 0;
  HMODULE owner = nullptr; // the module the handler is in
  std::string prefix;
  void (*handler)(const char*, const char*, void*) = nullptr; // nullptr: dropped
  void* ctx = nullptr;
};
std::vector<std::unique_ptr<Filter>> g_filters;

void onFiltered(const char* name, const char* json, void* ctx)
{
  const Filter* f = static_cast<const Filter*>(ctx);
  if (name && f->handler && strncmp(name, f->prefix.c_str(), f->prefix.size()) == 0 &&
      alive(f->owner, reinterpret_cast<const void*>(f->handler)))
    f->handler(name, json, f->ctx);
}

int wireListen(HMODULE plugin, const char* event, void (*handler)(const char*, const char*, void*), void* ctx)
{
  using Fn = int (*)(HMODULE, const char*, void (*)(const char*, const char*, void*), void*);
  static Fn sub = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "eventSubscribe"));
  if (!sub || !event || !*event || !handler)
    return 0;
  const size_t len = strlen(event);
  if (len > 1 && event[len - 1] == '*')
  {
    std::unique_ptr<Filter> f(new Filter);
    f->prefix.assign(event, len - 1);
    f->handler = handler, f->ctx = ctx;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(handler), &f->owner))
      return 0;
    // Under VCPDFR's name: the code the bus calls is VCPDFR's, so it goes when VCPDFR does.
    f->id = sub(g_module, "*", onFiltered, f.get());
    if (f->id <= 0)
      return 0;
    const int id = f->id;
    g_filters.push_back(std::move(f));
    g_subs.push_back({id, plugin});
    return id;
  }
  int id = sub(plugin ? plugin : g_module, event, handler, ctx);
  if (id <= 0 && plugin && plugin != g_module)
    id = sub(g_module, event, handler, ctx); // a module ViceHook didn't load itself: held under VCPDFR's name
  if (id > 0)
    g_subs.push_back({id, plugin});
  return id;
}

void dropSub(int id)
{
  using Fn = BOOL (*)(int);
  static Fn unsub = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "eventUnsubscribe"));
  for (const std::unique_ptr<Filter>& f : g_filters)
    if (f->id == id)
      f->handler = nullptr;
  if (unsub && id > 0)
    unsub(id);
}

void wireStop(int id)
{
  dropSub(id);
  g_subs.erase(std::remove_if(g_subs.begin(), g_subs.end(), [id](const Sub& x) { return x.id == id; }), g_subs.end());
}

const VcWireDesk kWire = {sizeof(VcWireDesk), wireListen, wireStop};

// ---- Cars, and the keys that are shared (a siren box needs both)
HMODULE g_sirenPlugin = nullptr, g_keyPlugin = nullptr; // who sounds the siren, whose key is shared

int carsLights(VcEntity* car)
{
  Vehicle v;
  const int stage = lightbar::driven(&v);
  if (car)
    *car = lent(v);
  return stage;
}
void carsTakeSiren(HMODULE self, int take)
{
  if (!self || (!take && self != g_sirenPlugin))
    return;
  g_sirenPlugin = take ? self : nullptr;
  lightbar::takeSiren(take != 0);
}
const VcCarsDesk kCars = {
    sizeof(VcCarsDesk),
    [](VcEntity car, int stolen, int contraband) { persona::setVehicleOverride(ent(car), {stolen != 0, contraband != 0}); },
    carsLights,
    [](int lights) -> int { return lightbar::set(lights); }, // the car's switches and the stage only, nothing waits: safe at once
    carsTakeSiren,
};
void menuShare(HMODULE self, int key)
{
  if (!self || key < 0 || key > 255 || (!key && self != g_keyPlugin))
    return;
  g_keyPlugin = key ? self : nullptr;
  input::shareKey(key);
}
const VcMenuDesk kMenu = {
    sizeof(VcMenuDesk), menuAdd, menuRemove, []() -> int { return ui::isOpen(); }, [] { ui::close(); },
    []() -> int { return input::typing(); }, [] { return input::promptKey(); }, menuShare,
};

const VcStation kStation = {
    sizeof(VcStation), VC_SDK_VERSION, modVersion, logLine, folder,
    &kShift, &kRadio, &kPeople, &kCars, &kChase, &kCalls, &kEvidence, &kCareer, &kCity, &kMenu, &kWire,
};

// ---- Plugins: the DLLs in mods\vcpdfr\plugins\ ----
struct Plugin
{
  std::wstring file;  // "MyPlugin.dll"
  HMODULE module = nullptr;
  VcPluginStop unload = nullptr;
  std::string name, version, author, description;
  std::string status; // "loaded", "off", or why not
};
std::vector<Plugin> g_plugins;
std::wstring g_pluginDir, g_copyDir;

// Everything a plugin registered or made goes: its scripts, events, menu rows, callouts, people and vehicles. TRUE when
// it had callouts.
bool forget(HMODULE m)
{
  scriptUnregister(m);
  carsTakeSiren(m, 0);
  menuShare(m, 0);
  for (const Sub& x : g_subs)
    if (x.plugin == m)
      dropSub(x.id);
  g_subs.erase(std::remove_if(g_subs.begin(), g_subs.end(), [m](const Sub& x) { return x.plugin == m; }), g_subs.end());
  g_rows.erase(std::remove_if(g_rows.begin(), g_rows.end(), [m](const MenuRow& r) { return r.plugin == m; }), g_rows.end());
  bool calls = false;
  for (Script& sc : g_scripts)
    if (!sc.removed && sc.plugin == m)
    {
      sc.removed = calls = true;
      callouts::removeById(sc.id);
    }
  for (const IniCall& c : g_iniCalls)
    if (c.plugin == m)
    {
      calls = true;
      callouts::removeById(c.id);
    }
  g_iniCalls.erase(std::remove_if(g_iniCalls.begin(), g_iniCalls.end(), [m](const IniCall& c) { return c.plugin == m; }),
                   g_iniCalls.end());
  cleanUp(m);
  return calls;
}

std::string narrow(const std::wstring& w)
{
  return core::toUtf8(w);
}

std::string lowerName(const std::wstring& w)
{
  std::string s = narrow(w);
  for (char& c : s)
    c = char(tolower(static_cast<unsigned char>(c)));
  return s;
}

// The plugins turned off in the menu: vcpdfr.ini plugins_off=a.dll,b.dll
std::vector<std::string> offList()
{
  core::Ini ini;
  ini.load(core::iniPath());
  std::vector<std::string> out;
  std::string all = ini.get("plugins_off", "") + ",";
  size_t at = 0, comma;
  while ((comma = all.find(',', at)) != std::string::npos)
  {
    std::string n = all.substr(at, comma - at);
    if (!n.empty())
      out.push_back(n);
    at = comma + 1;
  }
  return out;
}

void saveOff(const std::string& file, bool off)
{
  std::vector<std::string> list = offList();
  list.erase(std::remove(list.begin(), list.end(), file), list.end());
  if (off)
    list.push_back(file);
  std::string joined;
  for (const std::string& n : list)
    joined += (joined.empty() ? "" : ",") + n;
  core::Ini ini;
  ini.load(core::iniPath());
  ini.set("plugins_off", joined);
  ini.save(core::iniPath());
}

// Loads one plugin from a fresh copy (so its own file is never locked: it can be replaced while the game runs, and
// the next load takes the new one) and calls its VcpdfrPluginStart.
void loadOne(Plugin& pl)
{
  pl.status.clear();
  const std::string fileName = narrow(pl.file);
  const std::wstring copy = g_copyDir + std::to_wstring(GetTickCount64()) + L"-" + pl.file;
  if (!CopyFileW((g_pluginDir + pl.file).c_str(), copy.c_str(), FALSE))
  {
    pl.status = core::fmt("couldn't copy it (Windows error %lu)", GetLastError());
    core::log("plugin %s: %s", fileName.c_str(), pl.status.c_str());
    return;
  }
  HMODULE m = LoadLibraryW(copy.c_str());
  if (!m)
  {
    const DWORD err = GetLastError();
    pl.status = err == ERROR_MOD_NOT_FOUND || err == ERROR_PROC_NOT_FOUND
                    ? core::fmt("needs something that isn't here (Windows error %lu): a newer ViceHook?", err)
                    : core::fmt("didn't load (Windows error %lu)", err);
    core::log("plugin %s: %s", fileName.c_str(), pl.status.c_str());
    return;
  }
  const auto load = reinterpret_cast<VcPluginStart>(GetProcAddress(m, "VcpdfrPluginStart"));
  pl.unload = reinterpret_cast<VcPluginStop>(GetProcAddress(m, "VcpdfrPluginStop"));
  const auto badge = reinterpret_cast<VcPluginBadge>(GetProcAddress(m, "VcpdfrPluginBadge"));
  VcBadge info{};
  info.size = sizeof(info);
  if (badge && guarded(m, "VcpdfrPluginBadge", [&] { badge(&info); }))
  {
    if (info.name && *info.name)
      pl.name = info.name;
    pl.version = str(info.version), pl.author = str(info.author), pl.description = str(info.about);
  }
  pl.module = m;
  int ran = 0;
  const bool whole = load && !crashed(m) && guarded(m, "VcpdfrPluginStart", [&] { ran = load(&kStation, m); });
  pl.status = !load ? "not a VCPDFR plugin: there's no VcpdfrPluginStart in it" : !whole ? "crashed while it started" : !ran ? "turned itself off" : "loaded";
  if (pl.status != "loaded")
  {
    // Nothing of it runs: what it may have set up goes, and the copy is let go (nothing of it is running).
    forget(m);
    if (whole || !load)
      FreeLibrary(m);
    pl.module = nullptr;
    pl.unload = nullptr;
  }
  core::log("plugin %s (%s%s%s): %s", fileName.c_str(), pl.name.c_str(), pl.version.empty() ? "" : " ",
            pl.version.c_str(), pl.status.c_str());
}

// Takes everything of a plugin away: its call (ended), its own unload, its scripts, events, menu rows and callouts,
// and the people and vehicles it made. Its copy stays mapped (never FreeLibrary'd: ViceHook may still hold the fiber
// of a script that just ended); turning it on again loads a fresh copy. TRUE when it had callouts.
bool unloadOne(Plugin& pl, const char* why)
{
  if (!pl.module)
    return false;
  const HMODULE m = pl.module;
  {
    callouts::Info call;
    if (callouts::info(&call))
      for (const Script& sc : g_scripts)
        if (!sc.removed && sc.plugin == m && sc.id == call.id)
        {
          callouts::finish("Cancelled"); // its over() runs now, while it's all still there
          break;
        }
  }
  if (pl.unload && !crashed(m))
    guarded(m, "VcpdfrPluginStop", [&] { pl.unload(); });
  const bool calls = forget(m);
  core::log("plugin %s unloaded (%s)", narrow(pl.file).c_str(), why);
  pl.module = nullptr;
  pl.unload = nullptr;
  return calls;
}

void loadPlugins()
{
  g_pluginDir = core::dataDir() + L"plugins\\";
  CreateDirectoryW(g_pluginDir.c_str(), nullptr);
  wchar_t tmp[MAX_PATH] = {};
  GetTempPathW(MAX_PATH, tmp);
  g_copyDir = std::wstring(tmp) + L"VCPDFR\\";
  CreateDirectoryW(g_copyDir.c_str(), nullptr);
  g_copyDir += L"plugins\\";
  CreateDirectoryW(g_copyDir.c_str(), nullptr);
  {
    // Copies left from earlier loads (the ones still mapped can't be deleted, and that's fine).
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_copyDir + L"*.dll").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
      do
        DeleteFileW((g_copyDir + fd.cFileName).c_str());
      while (FindNextFileW(h, &fd));
      FindClose(h);
    }
  }
  std::vector<std::wstring> files;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((g_pluginDir + L"*.dll").c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE)
  {
    do
      if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        files.push_back(fd.cFileName);
    while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  std::sort(files.begin(), files.end());
  const std::vector<std::string> off = offList();
  for (const std::wstring& f : files)
  {
    Plugin pl;
    pl.file = f;
    pl.name = narrow(f.substr(0, f.size() > 4 ? f.size() - 4 : f.size()));
    if (std::find(off.begin(), off.end(), lowerName(f)) != off.end())
    {
      pl.status = "off";
      core::log("plugin %s: off (turned off in the menu)", narrow(f).c_str());
    }
    else
      loadOne(pl);
    g_plugins.push_back(pl);
  }
  if (!files.empty())
    core::log("plugins: %d in mods\\vcpdfr\\plugins, %d loaded", int(files.size()),
              int(std::count_if(g_plugins.begin(), g_plugins.end(), [](const Plugin& p) { return p.module != nullptr; })));
}

// Those that crashed since the last frame.
void turnOffCrashed()
{
  static size_t s_done = 0;
  while (s_done < g_crashed.size())
  {
    const HMODULE m = g_crashed[s_done++];
    const auto pl = std::find_if(g_plugins.begin(), g_plugins.end(), [m](const Plugin& p) { return p.module == m; });
    const std::string name = pl != g_plugins.end() ? pl->name : moduleName(m);
    if (pl == g_plugins.end())
      forget(m); // (an .asi, or one that crashed while it started: that has been seen to)
    else
    {
      if (unloadOne(*pl, "it crashed") && !callouts::active() && !callouts::pending())
        callouts::load();
      pl->status = "crashed in " + g_crashedIn;
      core::notify("%s crashed and was turned off. Your shift goes on.", name.c_str());
    }
  }
}

void setPluginOn(size_t i, bool on)
{
  if (i >= g_plugins.size())
    return;
  Plugin& pl = g_plugins[i];
  saveOff(lowerName(pl.file), !on);
  if (on && !pl.module)
  {
    loadOne(pl);
    core::notify(pl.module ? "%s is on." : "%s couldn't be turned on: %s.", pl.name.c_str(), pl.status.c_str());
  }
  else if (!on && pl.module)
  {
    // A call of VCPDFR's own that the plugin had replaced comes back (loading ends a call in progress, so not then).
    if (unloadOne(pl, "turned off in the menu") && !callouts::active() && !callouts::pending())
      callouts::load();
    pl.status = "off";
    core::notify("%s is off. Everything it added has been removed.", pl.name.c_str());
  }
  else if (!on)
    pl.status = "off";
}

// ---- Requests over the event bus (Lua and JS mods; plugins may use them too) ----
// Where the value of KEY starts in a JSON text (npos: it isn't there). Only a key counts, not a text that reads the same.
size_t valueOf(const std::string& j, const std::string& key)
{
  for (size_t i = 0; i < j.size(); ++i)
  {
    if (j[i] != '"')
      continue;
    const size_t from = ++i;
    while (i < j.size() && j[i] != '"')
      i += j[i] == '\\' ? 2 : 1;
    if (i >= j.size())
      break;
    const size_t colon = j.find_first_not_of(" \t\r\n", i + 1);
    if (colon != std::string::npos && j[colon] == ':' && j.compare(from, i - from, key) == 0)
      return j.find_first_not_of(" \t\r\n", colon + 1);
  }
  return std::string::npos;
}

// The JSON string whose opening quote is at AT, as UTF-8.
std::string stringAt(const std::string& j, size_t at)
{
  std::string out;
  for (size_t i = at + 1; i < j.size() && j[i] != '"'; ++i)
  {
    if (j[i] != '\\' || i + 1 >= j.size())
    {
      out += j[i];
      continue;
    }
    const char e = j[++i];
    if (e == 'n' || e == 't' || e == 'r' || e == 'b' || e == 'f')
      out += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : ' ';
    else if (e == 'u' && i + 4 < j.size())
    {
      unsigned long c = strtoul(j.substr(i + 1, 4).c_str(), nullptr, 16);
      i += 4;
      if (c >= 0xD800 && c < 0xDC00 && i + 6 < j.size() && j[i + 1] == '\\' && j[i + 2] == 'u')
      {
        const unsigned long low = strtoul(j.substr(i + 3, 4).c_str(), nullptr, 16);
        if (low >= 0xDC00 && low < 0xE000)
          c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00), i += 6;
      }
      if (!c || (c >= 0xD800 && c < 0xE000))
        c = '?'; // half a pair, or a zero that would end the text
      if (c < 0x80)
        out += char(c);
      else if (c < 0x800)
        out += char(0xC0 | (c >> 6)), out += char(0x80 | (c & 0x3F));
      else if (c < 0x10000)
        out += char(0xE0 | (c >> 12)), out += char(0x80 | ((c >> 6) & 0x3F)), out += char(0x80 | (c & 0x3F));
      else
        out += char(0xF0 | (c >> 18)), out += char(0x80 | ((c >> 12) & 0x3F)), out += char(0x80 | ((c >> 6) & 0x3F)),
            out += char(0x80 | (c & 0x3F));
    }
    else
      out += e;
  }
  return out;
}

// A field of a request, as text ("" when it isn't there).
std::string field(const std::string& j, const char* key)
{
  const size_t at = valueOf(j, key);
  if (at == std::string::npos)
    return std::string();
  if (j[at] == '"')
    return stringAt(j, at);
  std::string v = j.substr(at, std::min(j.find_first_of(",}", at), j.size()) - at);
  while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r' || v.back() == '\n'))
    v.pop_back();
  return v;
}

struct Request
{
  std::string name, json;
};
std::vector<Request> g_requests;

void onRequest(const char* name, const char* json, void*)
{
  if (g_requests.size() < 64)
    g_requests.push_back({name ? name : "", json ? json : ""});
}

// "code2", "k9"... or their number.
int unitNamed(const std::string& t)
{
  static const char* const k[] = {"code2", "code3", "swat", "air", "ems", "transport", "k9", "tow"};
  for (int i = 0; i < 8; ++i)
    if (t == k[i])
      return i;
  return t.empty() ? VC_UNIT_CODE3 : atoi(t.c_str());
}

bool said(const std::string& j, const char* key, bool otherwise)
{
  const std::string v = field(j, key);
  return v.empty() ? otherwise : v != "false" && v != "0";
}

// What can be asked for: vcpdfr.ask.<name>. (callouts.cpp has vcpdfr.ask.calls.*)
struct Ask
{
  const char* name;
  bool somebody; // it's about the "person" in it
  void (*does)(const std::string& j, VcEntity who);
};
const Ask kAsks[] = {
    {"vcpdfr.ask.status", false, [](const std::string&, VcEntity) { emit("vcpdfr.status", statusJson()); }},
    {"vcpdfr.ask.say", false, [](const std::string& j, VcEntity) { radioSay(field(j, "text").c_str()); }},
    {"vcpdfr.ask.notice", false, [](const std::string& j, VcEntity) { radioNotice(field(j, "text").c_str()); }},
    {"vcpdfr.ask.card", false,
     [](const std::string& j, VcEntity) {
       radioCard(field(j, "title").c_str(), field(j, "lines").c_str(), uint32_t(strtoul(field(j, "colour").c_str(), nullptr, 0)));
     }},
    {"vcpdfr.ask.units", false, [](const std::string& j, VcEntity) { radioSend(unitNamed(field(j, "unit"))); }},
    {"vcpdfr.ask.stop", true, [](const std::string&, VcEntity who) { peopleStop(who); }},
    {"vcpdfr.ask.arrest", true, [](const std::string&, VcEntity who) { peopleArrest(who); }},
    {"vcpdfr.ask.let_go", true, [](const std::string& j, VcEntity who) { peopleLetGo(who, said(j, "ticket", false)); }},
    {"vcpdfr.ask.suspect", true, [](const std::string& j, VcEntity who) { peopleTreat(who, said(j, "yes", true)); }},
    {"vcpdfr.ask.charge", true, [](const std::string& j, VcEntity who) { peopleCharge(who, field(j, "with").c_str()); }},
    {"vcpdfr.ask.evidence", true,
     [](const std::string& j, VcEntity who) { evidenceBag(who, field(j, "what").c_str(), field(j, "where").c_str()); }},
    {"vcpdfr.ask.chase", true, [](const std::string& j, VcEntity who) { chaseStart(who, field(j, "why").c_str()); }},
    {"vcpdfr.ask.chase.end", false, [](const std::string& j, VcEntity) { chaseEnd(field(j, "how").c_str()); }},
    {"vcpdfr.ask.calls.suspect", true, [](const std::string&, VcEntity who) { callsSuspect(who); }},
};

void handle(const Request& r)
{
  Entity e{};
  const bool somebody = parseEntity(field(r.json, "person"), &e);
  for (const Ask& a : kAsks)
    if (r.name == a.name && (somebody || !a.somebody))
      a.does(r.json, lent(e));
}

void subscribe()
{
  using Fn = int (*)(HMODULE, const char*, void (*)(const char*, const char*, void*), void*);
  const Fn sub = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "eventSubscribe"));
  for (const Ask& a : kAsks)
    if (sub)
      sub(g_module, a.name, onRequest, nullptr);
}

bool g_ready = false;
int g_lastStatus = -1;
bool g_wasOnDuty = false;
double g_nextPrune = 0, g_nextLook = 0;
int g_lastStorm = -1;
std::string g_lastRank;
bool g_gone = false; // a reload has taken this VCPDFR apart; it's only still mapped until its threads end

// The table of another VCPDFR in the process, or nullptr.
const VcStation* otherTable(uint32_t version)
{
  static HMODULE s_found = nullptr;
  static bool s_asking = false; // two that are both gone would ask each other for ever
  if (s_asking)
    return nullptr;
  s_asking = true;
  auto ask = [version](HMODULE m) -> const VcStation* {
    HMODULE held = nullptr; // held while it's asked: it may be on its way out as well
    if (!m || m == g_module ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(m), &held))
      return nullptr;
    const auto get = reinterpret_cast<VcFindStation>(GetProcAddress(held, "VcpdfrStation"));
    const VcStation* table = get ? get(version) : nullptr;
    FreeLibrary(held);
    return table;
  };
  const VcStation* table = ask(s_found);
  if (!table)
  {
    std::vector<HMODULE> all(2048);
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), all.data(), DWORD(all.size() * sizeof(HMODULE)), &bytes))
      bytes = 0;
    all.resize(std::min(all.size(), size_t(bytes / sizeof(HMODULE))));
    for (HMODULE m : all)
      if ((table = ask(m)) != nullptr)
      {
        s_found = m;
        break;
      }
  }
  s_asking = false;
  return table;
}
} // namespace

const VcStation* table(uint32_t version)
{
  if (g_gone)
    return otherTable(version);
  return version <= VC_SDK_VERSION ? &kStation : nullptr;
}

void bindScript()
{
  g_fiber = GetCurrentFiber();
}

std::string json(const std::string& s)
{
  std::string out = "\"";
  for (unsigned char c : s)
  {
    if (c == '"' || c == '\\')
      out += '\\', out += char(c);
    else if (c == '\n')
      out += "\\n";
    else if (c < 0x20)
      out += ' ';
    else
      out += char(c);
  }
  return out + "\"";
}

std::string entity(const Entity& e)
{
  return "\"" + game::ref(e) + "\"";
}

bool parseEntity(const std::string& text, Entity* out)
{
  VcEntity e{};
  if (text.empty() || !vcReadEntity(text.c_str(), &e))
    return false;
  *out = ent(e);
  return true;
}

void emit(const char* name, const std::string& j)
{
  using Fn = BOOL (*)(const char*, const char*);
  static Fn fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "eventEmit"));
  if (fn)
    fn(name, j.empty() ? "{}" : j.c_str());
}

void tick(double now)
{
  if (!g_ready)
  {
    g_ready = true;
    subscribe();
    core::log("the station is open: SDK %d, the wire is vcpdfr.*", VC_SDK_VERSION);
    loadPlugins(); // on VCPDFR's script: what they add takes effect at once
    emit("vcpdfr.ready", core::fmt("{\"version\":%s,\"sdk\":%d}", json(MOD_VERSION).c_str(), VC_SDK_VERSION));
  }
  // Requests over the bus, then what plugins' scripts asked for since the last frame.
  std::vector<Request> reqs;
  reqs.swap(g_requests);
  for (const Request& r : reqs)
    handle(r);
  std::vector<std::function<void()>> q;
  q.swap(g_queue);
  for (auto& fn : q)
    fn();
  turnOffCrashed();

  const bool onDuty = duty::on();
  if (onDuty != g_wasOnDuty)
  {
    g_wasOnDuty = onDuty;
    if (onDuty)
      emit("vcpdfr.shift.start", core::fmt("{\"department\":%s,\"department_key\":%s,\"callsign\":%s,\"job\":\"%s\"}",
                                           json(duty::department()).c_str(), json(duty::departmentKey()).c_str(),
                                           json(radio::callsign()).c_str(), jobrules::key(jobs::now())));
    else
      emit("vcpdfr.shift.end", "{}");
  }
  const int s = status();
  if (s != g_lastStatus)
  {
    g_lastStatus = s;
    emit("vcpdfr.status", statusJson());
  }
  // The storm and your rank change now and then: looked at once a second.
  if (now >= g_nextLook)
  {
    g_nextLook = now + 1.0;
    static const char* const kStages[] = {"none", "coming", "overhead", "gone"};
    const int st = storm::now();
    if (onDuty && st != g_lastStorm && st >= 0 && st < 4)
    {
      if (st || g_lastStorm > 0)
        emit("vcpdfr.storm", core::fmt("{\"stage\":\"%s\",\"line\":%s}", kStages[st], json(storm::line()).c_str()));
      g_lastStorm = st;
    }
    std::string rank, next;
    float part = 0.f;
    if (onDuty && career::standing(&rank, &next, &part) && rank != g_lastRank)
    {
      if (!g_lastRank.empty())
        emit("vcpdfr.career.rank", core::fmt("{\"rank\":%s,\"before\":%s,\"next\":%s}", json(rank).c_str(), json(g_lastRank).c_str(), json(next).c_str()));
      g_lastRank = rank;
    }
  }

  // Plugins that were unloaded: their rows and calls go (their code is gone).
  if (now >= g_nextPrune)
  {
    g_nextPrune = now + 1.0;
    if (g_sirenPlugin && !loaded(g_sirenPlugin))
      carsTakeSiren(g_sirenPlugin, 0);
    if (g_keyPlugin && !loaded(g_keyPlugin))
      menuShare(g_keyPlugin, 0);
    g_rows.erase(std::remove_if(g_rows.begin(), g_rows.end(),
                                [](const MenuRow& r) { return !alive(r.plugin, reinterpret_cast<const void*>(r.row.press)); }),
                 g_rows.end());
    for (Script& sc : g_scripts)
      if (!sc.removed && !loaded(sc.plugin))
      {
        core::log("plugin API: the plugin of the call %s is gone; the call is removed", sc.id.c_str());
        sc.removed = true;
        callouts::removeById(sc.id);
      }
  }
}

void unloadPlugins()
{
  // Just before a reload unloads VCPDFR: every plugin is taken away with all it added and made.
  for (Plugin& pl : g_plugins)
    unloadOne(pl, "reload");
  // What .asi plugins subscribed to by a prefix runs through VCPDFR's code: it ends with it. They subscribe again on
  // the next vcpdfr.ready.
  for (const std::unique_ptr<Filter>& f : g_filters)
    if (f->handler)
      dropSub(f->id);
  g_subs.clear();
  g_rows.clear();
  g_gone = true;
}

void addPluginRows(ui::Items& items)
{
  if (g_plugins.empty())
  {
    items.push_back(ui::info("No plugins", [] { return std::string(); },
                             "Put VCPDFR plugins (.dll) in mods\\vcpdfr\\plugins and reload (Insert)."));
    return;
  }
  for (size_t i = 0; i < g_plugins.size(); ++i)
  {
    const Plugin& pl = g_plugins[i];
    std::string desc = pl.description;
    if (!pl.author.empty())
      desc += (desc.empty() ? "By " : " By ") + pl.author + ".";
    desc += (desc.empty() ? "" : " ") + narrow(pl.file) + ". Select to turn it ";
    desc += pl.module ? "off: everything it added and made is removed." : "on.";
    if (!pl.module && pl.status != "off")
      desc = "Didn't load: " + pl.status + ". " + desc;
    const std::string label = pl.name + (pl.version.empty() ? "" : " " + pl.version);
    items.push_back(ui::colored(ui::action(label, desc, [i] {
                                  setPluginOn(i, !g_plugins[i].module);
                                }),
                                pl.module ? ui::kGreen : pl.status == "off" ? 0u : ui::kAmber));
    items.back().value = [i] {
      const Plugin& p = g_plugins[i];
      return std::string(p.module ? "ON" : p.status == "off" ? "OFF" : "ERROR");
    };
  }
}

int pluginCount()
{
  int n = 0;
  for (const Plugin& pl : g_plugins)
    n += pl.module ? 1 : 0;
  return n;
}

void addRows(ui::Items& items)
{
  bool header = false;
  const std::vector<MenuRow> rows = g_rows; // a plugin's shown() may add or remove rows
  for (const MenuRow& r : rows)
  {
    const VcRow it = r.row;
    const HMODULE plugin = r.plugin;
    if (!alive(plugin, reinterpret_cast<const void*>(it.press)))
      continue;
    if (it.shown && alive(plugin, reinterpret_cast<const void*>(it.shown)))
    {
      int yes = 0;
      if (!guarded(plugin, "a row's shown", [&] { yes = it.shown(it.ctx); }) || !yes)
        continue;
    }
    if (!header)
    {
      items.push_back(ui::section("Plugins"));
      header = true;
    }
    items.push_back(ui::action(r.label, r.about, [plugin, it] {
      if (alive(plugin, reinterpret_cast<const void*>(it.press)))
        guarded(plugin, "a row's press", [&] { it.press(it.ctx); });
    }));
    if (it.value)
      items.back().value = [plugin, it] {
        char buf[64] = {};
        int n = 0;
        if (!alive(plugin, reinterpret_cast<const void*>(it.value)) || !guarded(plugin, "a row's value", [&] { n = it.value(buf, int(sizeof(buf)), it.ctx); }) || n <= 0)
          return std::string();
        buf[sizeof(buf) - 1] = 0;
        return std::string(buf);
      };
  }
}

// ---- Plugin callouts ----
bool calloutCan(int i)
{
  if (i >= crews::kFirst)
    return crews::can(i);
  if (i >= odd::kFirst) // (one of VCPDFR's own)
    return odd::can(i);
  if (i >= heist::kFirst)
    return heist::can(i);
  const Script* s = script(i);
  if (!s)
    return false;
  if (!s->cb.possible)
    return loaded(s->plugin) && !crashed(s->plugin);
  if (!alive(s->plugin, reinterpret_cast<const void*>(s->cb.possible)))
    return false;
  const VcCall cb = s->cb;
  int yes = 0;
  return guarded(s->plugin, "a call's possible", [&] { yes = cb.possible(cb.ctx); }) && yes;
}

bool calloutPick(int i, Vector3* at, float* heading)
{
  if (i >= crews::kFirst)
    return crews::pick(i, at, heading);
  if (i >= odd::kFirst)
    return odd::pick(i, at, heading);
  if (i >= heist::kFirst)
    return heist::pick(i, at, heading);
  const Script* s = script(i);
  if (!s || !alive(s->plugin, reinterpret_cast<const void*>(s->cb.place)))
    return false;
  VcPoint v{0, 0, 0};
  float h = 0.f;
  const VcCall cb = s->cb;
  int yes = 0;
  if (!guarded(s->plugin, "a call's place", [&] { yes = cb.place(&v, &h, cb.ctx); }) || !yes)
    return false;
  *at = game::vec(v.x, v.y, v.z);
  *heading = h;
  return true;
}

bool calloutApproach(int i)
{
  if (i >= crews::kFirst)
    return crews::approach(i);
  if (i >= odd::kFirst)
    return odd::approach(i);
  if (i >= heist::kFirst)
    return heist::approach(i);
  const Script* s = script(i);
  if (!s)
    return false;
  if (!s->cb.setup)
    return true; // nothing to make: the call is the scene itself
  if (!alive(s->plugin, reinterpret_cast<const void*>(s->cb.setup)))
    return false;
  const VcCall cb = s->cb; // the callback may register calls (g_scripts may move)
  const HMODULE plugin = s->plugin;
  int yes = 0;
  return guarded(plugin, "a call's setup", [&] { yes = cb.setup(fillInfo(), cb.ctx); }) && yes;
}

void calloutEvent(int i, CalloutStep step)
{
  if (i >= crews::kFirst)
    return step == CalloutStep::OnScene ? crews::onScene(i) : void();
  if (i >= odd::kFirst)
    return step == CalloutStep::OnScene ? odd::onScene(i) : void();
  if (i >= heist::kFirst)
    return step == CalloutStep::OnScene ? heist::onScene(i) : void();
  const Script* s = script(i);
  if (!s)
    return;
  const VcCall cb = s->cb;
  void (*fn)(const VcCallInfo*, void*) =
      step == CalloutStep::Offered ? cb.offered : step == CalloutStep::Accepted ? cb.accepted : cb.arrived;
  if (alive(s->plugin, reinterpret_cast<const void*>(fn)))
    guarded(s->plugin, "a call's offered, accepted or arrived", [&] { fn(fillInfo(), cb.ctx); });
}

void calloutTick(int i)
{
  if (i >= crews::kFirst)
    return crews::run(i);
  if (i >= odd::kFirst)
    return odd::run(i);
  if (i >= heist::kFirst)
    return heist::run(i);
  const Script* s = script(i);
  if (!s || !alive(s->plugin, reinterpret_cast<const void*>(s->cb.frame)))
    return;
  const VcCall cb = s->cb;
  guarded(s->plugin, "a call's frame", [&] { cb.frame(fillInfo(), cb.ctx); });
}

void calloutEnded(int i, const char* outcome)
{
  if (i >= crews::kFirst)
    return crews::ended(i, outcome ? outcome : "Cancelled");
  if (i >= odd::kFirst)
    return odd::ended(i, outcome ? outcome : "Cancelled");
  if (i >= heist::kFirst)
    return heist::ended(i, outcome ? outcome : "Cancelled");
  if (i < 0 || i >= int(g_scripts.size()))
    return;
  const Script& s = g_scripts[size_t(i)]; // even if removed meanwhile: it still has to clean up
  if (!alive(s.plugin, reinterpret_cast<const void*>(s.cb.over)))
    return;
  const VcCall cb = s.cb;
  guarded(s.plugin, "a call's over", [&] { cb.over(fillInfo(), outcome ? outcome : "Cancelled", cb.ctx); });
}

bool calloutAutoEnd(int i)
{
  if (i >= crews::kFirst)
    return true; // (it ends when they are all dealt with)
  if (i >= odd::kFirst)
    return false; // (its story ends it)
  if (i >= heist::kFirst)
    return true;
  const Script* s = script(i);
  return !s || s->cb.endsItself != 0;
}
} // namespace api

// The one door: GetProcAddress(GetModuleHandleW(L"VCPDFR.asi"), "VcpdfrStation"). Just after a reload that can be the old
// VCPDFR's, while its threads are still ending: it then shows you to the new one's.
extern "C" __declspec(dllexport) const VcStation* VcpdfrStation(uint32_t version)
{
  return api::table(version);
}
