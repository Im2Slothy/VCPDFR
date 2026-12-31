#include "odd.h"
#include "unfinished.h"

#include "airone.h"
#include "anim.h"
#include "dressing.h"
#include "fleet.h"
#include "history.h"
#include "storm.h"
#include "hud.h"
#include "input.h"
#include "jobs.h"
#include "oddrules.h"
#include "oddsound.h"
#include "radio.h"

#include <mmsystem.h>

#include <atomic>
#include <ctime>
#include <memory>

namespace odd
{
bool enabled = true;
const char* const kSource = "odd calls";

void saveSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  ini.seti("odd_calls", enabled ? 1 : 0);
  ini.save(core::iniPath());
}

namespace
{
using namespace oddrules;
#include "oddlooks.inc"
#include "places.inc"
#include "situations.inc"
#include "spots.inc"

std::vector<Scene> g_scenes;
Seen g_seen;
bool g_loaded = false, g_unread = false, g_listed = false;
double g_askedAt = -1e9;

std::wstring path() { return core::dataDir() + L"oddcalls.txt"; }
void save()
{
  if (!g_unread)
    core::writeText(path(), write(g_seen));
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  std::vector<std::string> errors;
  std::string all;
  auto add = [&](const std::string& text, const std::string& file) {
    for (Scene& s : read(text, file, &errors))
    {
      // A player's own scene takes the place of one with the same name.
      const auto same = std::find_if(g_scenes.begin(), g_scenes.end(), [&](const Scene& o) { return o.id == s.id; });
      same == g_scenes.end() ? g_scenes.push_back(std::move(s)) : void(*same = std::move(s));
    }
  };
  for (const char* const* part = kSituations; *part; ++part)
    all += *part;
  add(all, "built in");
  const size_t ours = g_scenes.size();
  const std::wstring dir = core::dataDir() + L"situations\\";
  WIN32_FIND_DATAW f;
  if (HANDLE h = FindFirstFileW((dir + L"*.txt").c_str(), &f); h != INVALID_HANDLE_VALUE)
  {
    do
    {
      std::string text, name;
      for (const wchar_t* c = f.cFileName; *c; ++c)
        name += *c < 128 ? char(*c) : '?';
      if (core::readText(dir + f.cFileName, &text))
        add(text, name);
    } while (FindNextFileW(h, &f));
    FindClose(h);
  }
  for (const std::string& e : errors)
    core::log("odd: left out, %s", e.c_str());
  std::string text;
  g_unread = !core::readText(path(), &text) && GetFileAttributesW(path().c_str()) != INVALID_FILE_ATTRIBUTES;
  g_seen = readSeen(text);
  core::log("odd: %d scenes (%d of your own), %d played before", int(g_scenes.size()), int(g_scenes.size() - ours), int(g_seen.last.size()));
}

// ---- Sounds, heard from where they are ----
struct Loop
{
  std::vector<float> pcm;
  std::atomic<float> left{0.f}, right{0.f}, dull{1.f};
  std::atomic<bool> stop{false};
};
void playOut(Loop& l)
{
  constexpr int kBlock = 1024, kBlocks = 4;
  WAVEFORMATEX wf{};
  wf.wFormatTag = WAVE_FORMAT_PCM, wf.nChannels = 2, wf.nSamplesPerSec = oddsound::kRate, wf.wBitsPerSample = 16, wf.nBlockAlign = 4;
  wf.nAvgBytesPerSec = wf.nSamplesPerSec * 4;
  HWAVEOUT h = nullptr;
  if (l.pcm.empty() || waveOutOpen(&h, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
    return;
  std::vector<int16_t> pcm(size_t(kBlock * 2 * kBlocks));
  WAVEHDR hdr[kBlocks] = {};
  bool ok = true;
  for (int i = 0; i < kBlocks; ++i)
  {
    hdr[i].lpData = reinterpret_cast<LPSTR>(&pcm[size_t(i * kBlock * 2)]), hdr[i].dwBufferLength = DWORD(kBlock * 4);
    ok = ok && waveOutPrepareHeader(h, &hdr[i], sizeof(WAVEHDR)) == MMSYSERR_NOERROR;
    hdr[i].dwFlags |= WHDR_DONE;
  }
  size_t at = 0;
  float a = 0.f, b = 0.f, low = 0.f;
  for (int turn = 0, waited = 0; ok && !l.stop;)
  {
    WAVEHDR& w = hdr[turn % kBlocks];
    if (!(w.dwFlags & WHDR_DONE))
    {
      if (++waited > 400)
        break;
      Sleep(10);
      continue;
    }
    waited = 0;
    int16_t* to = reinterpret_cast<int16_t*>(w.lpData);
    const float la = l.left, ra = l.right, dull = l.dull;
    for (int i = 0; i < kBlock; ++i)
    {
      a += (la - a) * 0.002f, b += (ra - b) * 0.002f; // (louder and softer without a click)
      low += (l.pcm[at] - low) * dull;
      at = (at + 1) % l.pcm.size();
      to[i * 2] = int16_t(low * a * 30000.f), to[i * 2 + 1] = int16_t(low * b * 30000.f);
    }
    w.dwFlags &= ~DWORD(WHDR_DONE);
    ok = waveOutWrite(h, &w, sizeof(WAVEHDR)) == MMSYSERR_NOERROR;
    ++turn;
  }
  waveOutReset(h);
  for (WAVEHDR& w : hdr)
    waveOutUnprepareHeader(h, &w, sizeof(WAVEHDR));
  waveOutClose(h);
}
// (It holds on to this module until its last step: see radio.cpp.)
DWORD WINAPI playLoop(void* arg)
{
  {
    std::unique_ptr<std::shared_ptr<Loop>> hold(static_cast<std::shared_ptr<Loop>*>(arg));
    playOut(**hold);
  }
  HMODULE self = nullptr;
  if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&playLoop), &self))
    FreeLibraryAndExitThread(self, 0);
  return 0;
}

// ---- The scene at hand ----
struct Actor
{
  const Role* r = nullptr;
  Entity e; // a person, an animal, a thing or a car
  Vector3 home{};
  float heading = 0.f;
  bool mine = true, shown = true, held = false; // HELD: you carry it
  bool scuffle = false;                         // hitting somebody else in the scene
  std::string pose;
  uint64_t follows = 0; // 1 you
  int leads = -1;       // whom they go after instead of you
  double next = 0;
  int blip = 0;
  std::shared_ptr<Loop> sound;
};
enum class Stage
{
  None,
  Waiting, // you're on your way
  Making,
  On,
  Closing // it's over, the last words are being said
};
struct Now
{
  Stage stage = Stage::None;
  int scene = -1, script = 0;
  Play play;
  std::vector<Actor> cast;
  Vector3 at{};
  float heading = 0.f;
  double spokenFrom = 0, spokenTo = 0, spokenMost = 0; // a line being said
  double idleFrom = 0, stageAt = 0, awayFrom = 0, heatAt = 0, meUntil = 0, blockUntil = 0;
  bool greeted = false, near_ = false, fled = false;
  Steady steady;
  int steadyAt = -1; // its trigger
  double markAt = 0;
  Vector3 hideAt{};
  int area = 0;
  Line madeUp; // an ending nobody wrote: you shot somebody, you walked away
} g;
int g_gen = 0;
Vector3 g_picked{};
float g_pickedHeading = 0.f;
int g_pickedFor = -1;

// What a scene leaves behind, tidied up once you're gone.
std::vector<std::pair<Entity, char>> g_left;

Scene& scene() { return g_scenes[size_t(g.scene)]; }
Actor* actor(const std::string& id)
{
  for (Actor& a : g.cast)
    if (a.r->id == id)
      return &a;
  return nullptr;
}
bool there(const Actor& a) { return a.e.valid() && game::exists(a.e); }
bool still(int gen) { return gen == g_gen && g.stage == Stage::Making; }
Vector3 where(const Actor& a) { return there(a) ? game::pos(a.e) : a.home; }

// To the right and ahead of somewhere, looking along HEADING.
Vector3 beside(Vector3 at, float heading, float x, float y)
{
  const float r = heading * 0.01745329f;
  return game::vec(at.x + std::cos(r) * x - std::sin(r) * y, at.y + std::sin(r) * x + std::cos(r) * y, at.z);
}

// Somewhere to stand: not through a wall, and on the ground.
Vector3 standing(Vector3 anchor, Vector3 want)
{
  Vector3 from = anchor, to = want, hit{};
  from.z += 1.f, to.z += 1.f;
  if (game::solidAt(from, to, 1 | 16, Entity{}, &hit))
  {
    const float d = game::dist2d(anchor, want), keep = std::max(0.f, game::dist2d(anchor, hit) - 0.7f), t = d > 0.1f ? keep / d : 0.f;
    want = game::vec(anchor.x + (want.x - anchor.x) * t, anchor.y + (want.y - anchor.y) * t, want.z);
  }
  float z = 0.f;
  for (float up : {1.2f, 2.6f})
    if (fleet::groundBelow(game::vec(want.x, want.y, anchor.z + up), &z) && std::fabs(z - anchor.z) < 2.4f)
    {
      want.z = z;
      return want;
    }
  want.z = anchor.z;
  return want;
}

uint64_t modelOf(const Role& r)
{
  if (r.kind != 'p')
    return game::modelKey(r.look.c_str());
  for (const Look& l : kLooks)
    if (r.look == l.name)
      return game::modelKey(r.woman ? l.woman : l.man);
  return game::modelKey(r.look.c_str());
}

bool lying(const std::string& pose) { return pose.rfind("lying", 0) == 0 || pose.rfind("sit", 0) == 0 || pose.rfind("prop", 0) == 0 || pose.rfind("vehicle", 0) == 0 || pose.rfind("kneel", 0) == 0; }

void pose(Actor& a, const std::string& name)
{
  a.pose = name == "none" ? "" : name;
  if (!there(a) || !a.mine || (a.r->kind != 'p' && a.r->kind != 'a'))
    return;
  if (a.pose.empty())
  {
    game::clearTasks(a.e, false);
    game::standStill(a.e, -1);
  }
  else
    game::scenario(a.e, core::joaat(a.pose.c_str()));
}

struct Fade
{
  Ped p;
  double from = 0;
};
std::vector<Fade> g_fades;
void show(Actor& a, bool on)
{
  if (!there(a) || a.shown == on)
    return;
  a.shown = on;
  if (a.r->kind == 'p' || a.r->kind == 'a')
  {
    if (on)
      ENTITY::SET_ENTITY_ALPHA(a.e, 0, FALSE), g_fades.push_back({a.e, core::now()});
    game::hide(a.e, !on);
    if (on && !a.pose.empty())
      pose(a, a.pose);
  }
  else
    game::unseen(a.e, !on);
}
void fadeTick(double now, bool all)
{
  for (size_t i = 0; i < g_fades.size();)
  {
    const float t = all ? 1.f : float((now - g_fades[i].from) / 0.5);
    if (game::exists(g_fades[i].p))
      ENTITY::SET_ENTITY_ALPHA(g_fades[i].p, std::max(0, std::min(255, int(t * 255.f))), FALSE);
    if (t >= 1.f || !game::exists(g_fades[i].p))
      g_fades.erase(g_fades.begin() + std::ptrdiff_t(i));
    else
      ++i;
  }
}

void sound(Actor& a, const std::string& what)
{
  if (a.sound)
    a.sound->stop = true;
  a.sound.reset();
  if (what == "off" || !radio::sounds)
    return;
  auto l = std::make_shared<Loop>();
  l->pcm = oddsound::make(what);
  HMODULE self = nullptr;
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&playLoop), &self))
    return;
  auto* arg = new std::shared_ptr<Loop>(l);
  if (HANDLE t = CreateThread(nullptr, 0, playLoop, arg, 0, nullptr))
    CloseHandle(t), a.sound = l;
  else
    delete arg, FreeLibrary(self);
}
void soundTick()
{
  const Vector3 cam = game::camPos(), f = game::camForward();
  const float flat = std::max(0.01f, std::hypot(f.x, f.y));
  for (Actor& a : g.cast)
    if (a.sound)
    {
      const Vector3 p = where(a);
      const float d = std::max(0.5f, game::dist(p, cam)), side = ((p.x - cam.x) * f.y - (p.y - cam.y) * f.x) / flat / d;
      const float loud = d > 160.f ? 0.f : std::min(0.85f, 5.5f / (3.5f + d)) * float(radio::volume) / 100.f;
      Vector3 mouth = p;
      mouth.z += 0.8f;
      const bool wall = game::solidBetween(mouth, cam, 1, a.e);
      a.sound->left = loud * std::min(1.f, 1.f - 0.7f * side) * (wall ? 0.7f : 1.f);
      a.sound->right = loud * std::min(1.f, 1.f + 0.7f * side) * (wall ? 0.7f : 1.f);
      a.sound->dull = wall ? 0.12f : std::max(0.25f, 0.95f - d * 0.008f);
    }
}

void drop(Actor& a, bool leave) // LEAVE: it stays where it is for as long as you can see it
{
  sound(a, "off");
  game::blipRemove(a.blip);
  if (!a.e.valid())
    return;
  game::unclaim(a.e);
  if (!there(a))
    return;
  if (a.scuffle)
    game::setInvincible(a.e, false);
  const char k = a.r->kind;
  if (a.held || game::attached(a.e))
    game::detach(a.e);
  if (k == 't')
  {
    if (!leave || !game::inSight(a.e))
      game::removeObject(a.e);
    else
      g_left.push_back({a.e, k});
    return;
  }
  if (k == 'c')
  {
    if (!game::driverOf(a.e).valid() && (!leave || !game::inSight(a.e)) && game::removeVehicle(a.e))
      return;
    if (there(a))
      game::release(a.e);
    return;
  }
  if (contacts::known(a.e) || pursuit::involves(a.e) || game::dead(a.e))
    return;
  if (!leave || !a.shown || !game::inSight(a.e))
    if (game::removePed(a.e))
      return;
  ENTITY::FREEZE_ENTITY_POSITION(a.e, FALSE);
  game::ignoreWorld(a.e, false);
  game::release(a.e);
}

void build(int gen)
{
  if (!still(gen))
    return;
  const auto going = [gen] { return still(gen); };
  const Scene s = scene(); // (a copy: this waits)
  const Vector3 anchor = g.at;
  const float h = g.heading;
  std::vector<Actor> cast(s.cast.size());
  int people = 0;
  for (size_t i = 0; i < s.cast.size() && going(); ++i)
  {
    const Role& r = s.cast[i];
    Actor& a = cast[i];
    a.pose = r.pose;
    a.home = standing(anchor, beside(anchor, h, r.x, r.y));
    a.heading = h + (r.face > 1e8f ? 0.f : r.face);
    const uint64_t key = modelOf(r);
    if (r.kind == 'p')
    {
      a.e = dressing::make(key, a.home, a.heading, dressing::Notes{}, going);
      if (!game::exists(a.e) && going())
      {
        core::log("odd: %s can't be made here, somebody else stands in", r.look.c_str());
        a.e = dressing::make(game::modelKey(r.woman ? kLooks[0].woman : kLooks[0].man), a.home, a.heading, dressing::Notes{}, going);
      }
      if (!game::exists(a.e))
        continue;
      ++people;
      persona::Override o;
      o.first = r.first, o.last = r.last;
      o.noWarrant = true, o.armed = r.armed ? 1 : 0;
      if (r.bac >= 0.f)
        o.bac = r.bac;
      if (r.mood >= 0)
        o.attitude = r.mood;
      if (r.last.empty())
        o.first.clear();
      persona::setOverride(a.e, o);
      persona::identify(a.e);
    }
    else if (r.kind == 'a')
    {
      if (game::loadModel(key, 4000) && going())
      {
        Ped p;
        game::createPed(key, a.home, a.heading, &p);
        game::releaseModel(key);
        if (game::exists(p))
        {
          a.e = p;
          game::keep(p), game::claim(p), game::ignoreWorld(p, true), game::standStill(p, -1);
          game::setInvincible(p, true); // (nothing in here is about hurting animals)
        }
      }
    }
    else if (r.kind == 't')
    {
      if (game::loadModel(key, 4000) && going())
      {
        Vector3 at = a.home;
        at.z += r.up;
        if (game::createObject(key, at, &a.e))
        {
          game::setHeading(a.e, a.heading);
          game::keep(a.e), game::claim(a.e);
          Vector3 mn, mx; // stood on the ground by its own underside
          if (game::modelBox(a.e, &mn, &mx) && std::fabs(mn.z) < 3.f)
            at.z -= mn.z, game::teleport(a.e, at);
          if (r.fixed)
            ENTITY::FREEZE_ENTITY_POSITION(a.e, TRUE);
        }
        game::releaseModel(key);
      }
    }
    else
    {
      a.e = fleet::spawnVehicle({{key, {}, r.look.c_str()}}, a.home, a.heading, "");
      if (game::exists(a.e))
        game::keep(a.e), game::claim(a.e);
    }
    if (!game::exists(a.e))
      core::log("odd: %s (%s) couldn't be made", r.first.c_str(), r.look.c_str());
  }
  if (!going() || people == 0)
  {
    for (size_t i = 0; i < cast.size(); ++i)
    {
      cast[i].r = &s.cast[i];
      drop(cast[i], false);
    }
    if (still(gen))
    {
      core::notify("Dispatch: they called back, it's been settled. Disregard.");
      callouts::finish("Nothing found");
    }
    return;
  }
  for (size_t i = 0; i < cast.size(); ++i)
    cast[i].r = &scene().cast[i]; // (the one that stays)
  g.cast = cast;
  for (Actor& a : g.cast)
    if (there(a))
    {
      if (a.r->kind == 'p' && !a.r->with.empty())
      {
        if (Actor* c = actor(a.r->with); c && there(*c) && c->r->kind == 'c')
          game::seatIn(a.e, c->e, game::driverOf(c->e).valid() ? 0 : -1);
      }
      else if (a.r->kind == 't' && !a.r->with.empty())
      {
        if (Actor* c = actor(a.r->with); c && there(*c))
          game::attach(a.e, c->e, game::vec(0.f, 0.38f, 0.12f), 0.f);
      }
      if (a.r->hidden)
        a.shown = true, show(a, false);
      else if (!a.pose.empty())
        pose(a, a.pose);
    }
  g.stage = Stage::On, g.stageAt = core::now();
  core::log("odd: \"%s\" stands, %d of %d in it, at %.1f, %.1f, %.1f", s.id.c_str(), int(std::count_if(g.cast.begin(), g.cast.end(), there)), int(g.cast.size()), anchor.x, anchor.y, anchor.z);
}

// ---- Ending it ----
void finishUp(const Line& end)
{
  const Scene& s = scene();
  const std::vector<std::string> all = s.endings();
  std::set<std::string>& had = g_seen.ends[s.id];
  const bool written = std::find(all.begin(), all.end(), end.who) != all.end();
  const bool fresh = written && had.insert(end.who).second;
  g_seen.last[s.id] = (long long)std::time(nullptr);
  save();
  core::log("odd: \"%s\" ends: %s (%s)", s.id.c_str(), end.who.c_str(), end.args[0].c_str());
  std::vector<std::string> lines = {end.text};
  if (written && all.size() > 1)
    lines.push_back(core::fmt("Ending %d of %d%s", int(had.size()), int(all.size()), fresh ? ", new" : ""));
  ui::toast(end.who, lines, 11.0);
  if (g.near_)
    jobs::reward(jobrules::Job::Patrol, worth(end.args[0]), s.title);
  if (s.storm != 0)
    storm::played(s.id, end.args[0]);
  if (fresh && end.args[0] != "ok")
    history::add(historyrules::Kind::Odd, end.who, end.text, radio::district(g.at));
  g.stage = Stage::Closing, g.stageAt = core::now();
}
void endWith(const char* how, const std::string& title, const std::string& text)
{
  g.madeUp = Line{};
  g.madeUp.kind = Line::End, g.madeUp.who = title, g.madeUp.text = text, g.madeUp.args = {how};
  g.play.over = true;
  finishUp(g.madeUp);
}

// ---- Acting it out ----
void face(Actor& a, const Entity& to)
{
  if (!there(a) || !a.mine || !game::exists(to) || lying(a.pose) || game::inVehicle(a.e))
    return;
  const Vector3 p = game::pos(a.e), t = game::pos(to);
  float d = std::atan2(-(t.x - p.x), t.y - p.y) * 57.29578f - game::heading(a.e);
  d = std::remainder(d, 360.f);
  if (std::fabs(d) > 55.f)
  {
    game::turnToFace(a.e, to);
    a.next = core::now() + 2.2; // then back to how they stood
  }
}

void speak(const Line& l)
{
  const double now = core::now(), long_ = 1.1 + double(l.text.size()) / 15.0;
  g.spokenFrom = now, g.spokenTo = now + std::max(1.8, long_), g.spokenMost = now + long_ * 1.6 + 5.0;
  if (l.who == "me")
  {
    if (!radio::myVoice || radio::pedVoices == 2)
      hud::dialogue("You", -1, l.text);
    return radio::youSay(l.text);
  }
  Actor* a = actor(l.who);
  if (!a || !there(*a))
  {
    g.spokenTo = g.spokenMost = now + 0.2;
    return;
  }
  if (a->r->kind != 'p')
    return hud::dialogue(a->r->name(), -1, l.text);
  if (game::dead(a->e))
    return;
  if (a->shown)
    face(*a, game::me());
  radio::pedSay(a->e, l.text, true);
}

void calm(Actor& a) // the scuffle is over: they can be hurt again
{
  if (a.scuffle && there(a))
    game::setInvincible(a.e, false), game::ignoreWorld(a.e, true);
  a.scuffle = false;
}
void handOver(Actor& a) // from here it's an arrest, a chase or a fight like any other
{
  calm(a);
  a.mine = false, a.follows = 0;
  game::unclaim(a.e);
}
void against(const Ped& p, const std::string& charge)
{
  std::vector<std::string>& extra = persona::conduct(p).extra;
  if (!charge.empty() && std::find(extra.begin(), extra.end(), charge) == extra.end())
    extra.push_back(charge);
}

void act(const Line& l)
{
  const std::vector<std::string>& w = l.args;
  const std::string& v = w[0];
  const double now = core::now();
  const Ped me = game::me();
  Actor* a = w.size() > 1 ? actor(w[1]) : nullptr;
  float n1 = 0, n2 = 0;
  if (v == "pause" && number(w[1], &n1))
    g.blockUntil = now + n1;
  else if (v == "radio")
    radio::say(w[1], true);
  else if (v == "ems")
    backup::request(backup::Type::Ems);
  else if (v == "backup")
    backup::request(backup::Type::Patrol2);
  else if (v == "me")
  {
    game::scenario(me, core::joaat(w[1].c_str()));
    g.meUntil = now + (w.size() > 2 && number(w[2], &n1) ? n1 : 4.f);
    g.blockUntil = g.meUntil;
  }
  else if (v == "steady")
    g.steady = Steady{}, g.steady.began = now;
  else if (v == "remember")
    g_seen.remembered.insert(w[1]), save();
  else if (v == "forget")
    g_seen.remembered.erase(w[1]), save();
  if (!a || !there(*a))
    return;
  const Ped p = a->e;
  if (!a->mine && a->r->kind == 'p')
    return; // (you've arrested them: they're yours)
  const bool living = a->r->kind == 'p' || a->r->kind == 'a';
  if (v == "pose")
    pose(*a, w[2]);
  else if (v == "show")
    show(*a, true);
  else if (v == "hide")
    show(*a, false);
  else if (v == "go" && living && number(w[2], &n1) && number(w[3], &n2))
  {
    a->pose.clear(), a->follows = 0;
    game::moveTo(p, standing(g.at, beside(g.at, g.heading, n1, n2)), w.size() > 4 && w[4] == "run" ? 2.6f : 1.f);
  }
  else if (v == "to" && living)
  {
    Actor* b = actor(w[2]);
    a->pose.clear(), a->follows = 0;
    game::goTo(p, w[2] == "me" || !b ? Entity(me) : b->e, 1.3f, w.size() > 3 && w[3] == "run" ? 2.6f : 1.f);
  }
  else if (v == "face")
  {
    Actor* b = actor(w[2]);
    game::turnToFace(p, w[2] == "me" || !b ? Entity(me) : b->e);
  }
  else if (v == "follow")
    a->follows = 1, a->leads = -1, a->pose.clear(), a->next = 0;
  else if (v == "stay")
    calm(*a), a->follows = 0, game::clearTasks(p, false), game::standStill(p, -1);
  else if (v == "wander" || v == "leave")
  {
    a->pose.clear(), a->follows = 0;
    if (game::inVehicle(p) && game::driverOf(game::vehicleOf(p)) == p)
      game::driveWander(p, game::vehicleOf(p), 11.f, game::drive::kNormal);
    else
      game::clearTasks(p, false), game::wander(p);
  }
  else if (v == "run")
  {
    a->pose.clear(), a->follows = 0;
    game::ignoreWorld(p, false);
    game::flee(p, me);
  }
  else if (v == "cower")
    pose(*a, "stand_stressed");
  else if (v == "hands")
    a->pose.clear(), game::handsUp(p, me, 20000);
  else if (v == "cuffs")
    game::showCuffs(p, w[2] == "on");
  else if (v == "arm")
    game::armBasic(p);
  else if (v == "sound")
    sound(*a, w[2]);
  else if (v == "attack")
  {
    if (Actor* b = actor(w[2]); b && there(*b))
    {
      a->pose.clear(), b->pose.clear();
      game::setInvincible(p, true), game::setInvincible(b->e, true); // (cushions, hats, ice cream: nobody dies of it)
      a->scuffle = b->scuffle = true;
      game::ignoreWorld(p, false), game::ignoreWorld(b->e, false);
      game::fight(p, b->e), game::fight(b->e, p);
    }
  }
  else if (v == "chase")
  {
    handOver(*a);
    against(p, w[2]);
    callouts::addSuspect(p);
    game::ignoreWorld(p, false);
    game::clearTasks(p, false);
    pursuit::start(p, w[2].c_str());
  }
  else if (v == "fight")
  {
    handOver(*a);
    against(p, w[2]);
    persona::conduct(p).fought = true;
    callouts::addSuspect(p);
    contacts::addSuspect(p);
    game::ignoreWorld(p, false);
    game::clearTasks(p, false);
    if (a->r->armed)
      game::armBasic(p);
    game::fight(p, me);
  }
  else if (v == "arrest")
  {
    handOver(*a);
    for (size_t i = 2; i < w.size(); ++i)
      against(p, w[i]);
    game::clearTasks(p, false);
    contacts::stop(p, false, true);
    contacts::arrest(p);
  }
  else if (v == "ticket")
    duty::countCitation(), ui::toast("Ticket for " + a->r->name(), {w[2]}, 7.0);
  else if (v == "warn")
    duty::countWarning();
  else if (v == "carry")
  {
    for (Actor& o : g.cast)
      if (o.held)
        o.held = false, game::detach(o.e), game::teleport(o.e, standing(game::pos(me), game::offset(me, 0.f, 0.8f, 0.f)));
    a->held = true, a->follows = 0, a->pose.clear();
    if (living)
      game::clearTasks(p, true), game::standStill(p, -1);
    else
      ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    game::attach(p, me, game::vec(0.f, 0.42f, living ? 0.05f : 0.f), 0.f);
  }
  else if (v == "drop")
  {
    a->held = false;
    game::detach(p);
    Vector3 at = standing(game::vec(game::pos(me).x, game::pos(me).y, game::pos(me).z - 0.95f), game::offset(me, 0.f, 0.9f, -0.95f)), mn, mx;
    if (!living && game::modelBox(p, &mn, &mx) && std::fabs(mn.z) < 3.f)
      at.z -= mn.z;
    game::teleport(p, at);
    a->home = at;
  }
  else if (v == "catch")
    a->pose.clear(), a->follows = 0, game::wander(p), a->next = now + 1.0;
  else if (v == "find")
  {
    // Out of sight, not far: behind whatever is there.
    Vector3 best = a->home;
    for (int i = 0; i < 14; ++i)
    {
      const float at = float(roll(g.play.seed, 40 + i, 360)) * 0.01745329f, d = 13.f + float(roll(g.play.seed, 60 + i, 20));
      Vector3 foot;
      if (!fleet::footSpot(game::vec(g.at.x + std::cos(at) * d, g.at.y + std::sin(at) * d, g.at.z), &foot) || game::dist2d(foot, g.at) > 45.f || game::dist2d(foot, g.at) < 9.f)
        continue;
      best = foot;
      Vector3 eye = game::pos(me), head = foot;
      eye.z += 0.6f, head.z += 0.8f;
      if (game::solidBetween(eye, head, 1 | 16, p))
        break;
    }
    if (living)
      game::clearTasks(p, true), ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    else if (Vector3 mn, mx; game::modelBox(p, &mn, &mx) && std::fabs(mn.z) < 3.f)
      best.z -= mn.z;
    game::teleport(p, best);
    a->home = best;
    show(*a, true);
    if (!a->pose.empty())
      pose(*a, a->pose);
    // The circle has them somewhere in it, not in the middle.
    g.hideAt = best;
    const float off = float(roll(g.play.seed, 90, 628)) / 100.f;
    game::blipRemove(g.area);
    g.area = game::blipArea(game::vec(best.x + std::cos(off) * 9.f, best.y + std::sin(off) * 9.f, best.z), 20.f);
    a->next = now + 9.0;
  }
  else if (v == "lead")
    a->follows = 1, a->pose.clear(), a->next = 0;
  else if (v == "board")
  {
    Actor* c = actor(w[2]);
    const Vehicle car = w[2] == "car" ? duty::patrolCar() : c ? c->e : Entity{};
    a->pose.clear(), a->follows = 0;
    if (game::exists(car))
      game::enterVehicle(p, car, game::driverOf(car).valid() ? 0 : -1, 1.f);
  }
  else if (v == "drive")
  {
    if (const Vehicle car = game::vehicleOf(p); game::exists(car))
      game::driveWander(p, car, 12.f, game::drive::kNormal);
  }
}

// ---- What happens by itself ----
bool trigger(size_t i, double now)
{
  const Trigger t = g.play.triggers[i];
  const Ped me = game::me();
  Actor* a = actor(t.who);
  float n = 0.f;
  auto fire = [&](bool other) {
    core::log("odd: %s %s%s", t.what.c_str(), t.who.c_str(), other ? ", the other way" : "");
    g.play.fire(i, other);
    return true;
  };
  if (t.what == "wait")
    return number(t.args[1], &n) && now - g.idleFrom > n ? fire(false) : false;
  if (t.what == "steady")
  {
    if (g.steady.won() || g.steady.lost())
      return fire(g.steady.lost());
    prompt::offer(t.args[1], [now] {
      const bool in = g.steady.press(now, g.play.seed);
      radio::sfx(in ? radio::Sfx::Select : radio::Sfx::Back);
    });
    return false;
  }
  if (!a || !there(*a)) // (it never came, or it's gone: the story goes on)
    return t.what == "near" ? false : fire(t.other >= 0);
  const Vector3 mine = game::pos(me), theirs = game::pos(a->e);
  const float d = game::dist(mine, theirs);
  if (t.what == "near")
    return number(t.args[2], &n) && d < n + 1.f ? fire(false) : false;
  if (t.what == "chase" || t.what == "fight")
  {
    if (contacts::inCustody(a->e))
      return fire(false);
    if (game::dead(a->e) || pursuit::lost(a->e))
      return fire(true);
    if (now - g.idleFrom > 12.0 && d > 140.f && !pursuit::involves(a->e))
      return fire(true);
    return false;
  }
  if (t.what == "find")
  {
    if (d < 4.2f && std::fabs(mine.z - theirs.z) < 3.f && (d < 2.2f || game::clearLos(me, a->e)))
    {
      game::blipRemove(g.area);
      return fire(false);
    }
    if (now > a->next && d > 6.f)
    {
      a->next = now + 11.0;
      const Vector3 f = game::camForward();
      const float ahead = (theirs.x - mine.x) * f.x + (theirs.y - mine.y) * f.y, right = (theirs.x - mine.x) * f.y - (theirs.y - mine.y) * f.x;
      const char* side = std::fabs(ahead) > std::fabs(right) ? (ahead > 0 ? "ahead of you" : "behind you") : right > 0 ? "to your right" : "to your left";
      core::notify(d < 12.f ? "Something moves, close by, %s." : "You hear something %s.", side);
    }
    return false;
  }
  if (t.what == "lead")
  {
    const Actor* to = actor(t.args[2]);
    const Vehicle car = duty::patrolCar();
    const Vector3 goal = to ? where(*to) : game::exists(car) ? game::pos(car) : mine;
    return game::dist2d(theirs, goal) < (to ? 3.4f : 5.2f) && d < 9.f ? fire(false) : false;
  }
  if (t.what == "catch")
  {
    const float fast = game::speed(me);
    if (now > a->next)
    {
      if (d < 7.5f && fast > 2.1f) // it hears you coming
      {
        game::flee(a->e, me), a->next = now + 2.4;
        static double s_said = 0;
        if (now - s_said > 14.0)
          core::notify("Slowly. It bolts when you run."), s_said = now;
      }
      else if (d > 26.f || game::dist2d(theirs, g.at) > 34.f) // not off the map
        game::moveTo(a->e, standing(g.at, beside(g.at, g.heading, float(roll(g.play.seed, int(now), 9)) - 4.f, 3.f)), 2.f), a->next = now + 4.0;
      else if (d < 4.f)
        game::standStill(a->e, 1500), a->next = now + 1.4; // (it looks at you)
      else
        game::wander(a->e), a->next = now + 5.0;
    }
    if (d < 2.3f && !game::inVehicle(me))
    {
      static double s_grabbed = -1; // (the panel and the target menu do it after this has returned: it's looked at here, next time round)
      static Entity s_which;
      const Entity it = a->e;
      prompt::offer("Grab " + (a->r->first.empty() ? std::string("it") : a->r->first), [it] { s_grabbed = core::now(), s_which = it; });
      if (s_grabbed >= 0 && s_which == it && now - s_grabbed < 1.0)
      {
        s_grabbed = -1;
        if (roll(g.play.seed + uint64_t(now * 10.0), 3, 100) < 62)
          return fire(false);
        game::flee(it, me), a->next = now + 1.8, core::notify("So close.");
      }
    }
    return false;
  }
  return false;
}

// ---- What you can say and do ----
std::string label(const Open& o) { return o.l->byHand ? o.l->text : "\"" + o.l->text + "\""; }
float reach(const Actor& a) { return a.r->kind == 'p' ? 3.6f : a.r->kind == 'c' ? 4.2f : 2.6f; }

void take(const Open& o)
{
  if (radio::asking() || g.stage != Stage::On || !g.play.idle)
    return;
  core::log("odd: you: %s", o.l->text.c_str());
  g.play.choose(o);
  const double now = core::now(), long_ = 0.9 + double(o.l->text.size()) / 16.0;
  if (o.l->byHand)
  {
    Actor* a = actor(o.l->who);
    if (a && a->r->kind == 't' && there(*a) && std::fabs(game::pos(a->e).z - (game::pos(game::me()).z - 1.f)) < 0.7f)
      game::scenario(game::me(), game::scene::kKneelInspectGround), g.meUntil = now + 2.2;
    g.blockUntil = now + 1.4;
    return;
  }
  radio::youSay(o.l->text);
  g.spokenFrom = now, g.spokenTo = now + long_, g.spokenMost = now + long_ * 1.6 + 4.0;
}

void openChoices(const std::string& title, std::vector<Open> list)
{
  const int gen = g_gen, beat = g.play.beat;
  ui::show({title, [=](ui::Items& items) {
              if (gen != g_gen || g.stage != Stage::On)
                return items.push_back(ui::info("They've stopped talking", [] { return std::string(); }));
              for (const Open& o : list)
                items.push_back(ui::action(label(o), o.l->byHand ? "With your own hands." : "You say this.", [o, gen, beat] {
                  ui::close();
                  if (gen == g_gen && g.play.beat == beat)
                    take(o);
                }));
            }});
}

void offer()
{
  const Ped me = game::me();
  if (game::inVehicle(me) || ui::isOpen() || radio::asking())
    return;
  const std::vector<Open> all = g.play.offered();
  const Vector3 mine = game::pos(me);
  // What's nearest has your hand.
  std::string who;
  float best = 1e9f;
  bool any = false;
  for (const Open& o : all)
  {
    if (o.l->who == "me")
    {
      any = true;
      continue;
    }
    float d = 1e9f, r = 0.f;
    if (o.l->who == "car")
    {
      const Vehicle car = duty::patrolCar();
      if (game::exists(car))
        d = game::dist2d(game::pos(car), mine), r = 4.f;
    }
    else if (const Actor* a = actor(o.l->who); a && (there(*a) || a->r->kind != 'p'))
    {
      d = a->held ? 0.5f : game::dist2d(where(*a), mine), r = reach(*a);
      if (there(*a) && a->r->kind == 'p' && (game::dead(a->e) || !a->shown))
        continue;
    }
    if (d < r && d < best)
      best = d, who = o.l->who;
  }
  std::vector<Open> list;
  for (const Open& o : all)
    if (o.l->who == who || (any && o.l->who == "me"))
      list.push_back(o);
  if (list.empty())
    return;
  if (list.size() == 1)
  {
    const Open o = list[0];
    prompt::offer(label(o), [o] { take(o); });
    return;
  }
  const Actor* a = actor(who);
  const std::string name = a ? a->r->name() : who == "car" ? "Your car" : "What do you do?";
  prompt::offer(a && a->r->kind == 'p' ? "Talk to " + a->r->first : a ? "What about " + a->r->first + "?" : name, [name, list] { openChoices(name, list); });
}

void upkeep(double now) // of everybody in it
{
  const Ped me = game::me();
  for (Actor& a : g.cast)
  {
    if (!there(a) || !a.mine || (a.r->kind != 'p' && a.r->kind != 'a') || a.held)
      continue;
    if (a.follows && now > a.next)
    {
      a.next = now + 1.2;
      const float d = game::distTo(a.e);
      if (d > 2.6f)
        game::goTo(a.e, me, 1.8f, d > 8.f ? 2.4f : 1.2f);
    }
    else if (!a.follows && a.next > 0 && now > a.next && a.r->kind == 'p' && !a.pose.empty() && a.shown && !game::inScenario(a.e))
      a.next = 0, pose(a, a.pose);
  }
  if (g.meUntil > 0 && now > g.meUntil)
    g.meUntil = 0, game::clearTasks(me, false);
}

// You did something no scene can write down.
bool upset()
{
  for (Actor& a : g.cast)
  {
    if (!there(a) || a.r->kind != 'p')
      continue;
    const bool expected = std::any_of(g.play.triggers.begin(), g.play.triggers.end(), [&](const Trigger& t) { return (t.what == "chase" || t.what == "fight") && t.who == a.r->id; });
    if (expected)
      continue;
    if (game::dead(a.e))
    {
      endWith("bad", "This was not that kind of call", a.r->first + " is dead. Nobody will remember what the call was about, only how it ended.");
      return true;
    }
    if (a.mine && contacts::inCustody(a.e))
    {
      handOver(a);
      if (!a.r->crime.empty())
        against(a.e, a.r->crime), endWith("ok", "Arrested on the spot", a.r->name() + " goes with you: " + a.r->crime + ". The rest of the story stays untold.");
      else
        endWith("bad", "The wrong one in cuffs", "You took in " + a.r->name() + ", who hadn't done anything you can write down.");
      return true;
    }
  }
  return false;
}

const Scene* sceneOf(int script)
{
  const int i = script - kFirst;
  return i >= 0 && i < int(g_scenes.size()) ? &g_scenes[size_t(i)] : nullptr;
}
} // namespace

bool stormy(int script)
{
  const Scene* s = sceneOf(script);
  return s && s->storm != 0;
}

bool can(int script)
{
  const Scene* s = sceneOf(script);
  const bool wanted = core::now() - g_askedAt < 4.0;
  if (!s || airone::up() || g.stage != Stage::None || (!enabled && !wanted))
    return false;
  if (!wanted && (!hour(s->when, CLOCK::GET_CLOCK_HOURS()) || !remembers(*s, g_seen) || !weather(*s, storm::now()) || (s->storm ? storm::had(s->id) : lately(*s, g_seen, g_scenes.size()))))
    return false;
  g_pickedFor = -1;
  const Vector3 here = game::pos(game::me());
  struct Fit
  {
    Vector3 at;
    float heading;
  };
  const float lo = callouts::distance == 0 ? 200.f : callouts::distance == 1 ? 330.f : 700.f, hi = callouts::distance == 0 ? 750.f : callouts::distance == 1 ? 1500.f : 2600.f;
  for (float wide : {1.f, 1.7f})
  {
    std::vector<Fit> fits;
    for (int k : s->at)
    {
      if (k == kStreet)
        return true; // (dispatch finds a street)
      if (k < kFirstNamed)
      {
        for (const MapSpot& m : kSpots)
          if (int(m.kind) == k)
            if (const float d = game::dist2d(game::vec(m.x, m.y, m.z), here); d > lo && d < hi * wide)
              fits.push_back({game::vec(m.x, m.y, m.z), float(m.heading)});
      }
      else
        for (const auto& p : kPlaces)
        {
          const PlaceKind want = k == kFirstNamed ? PlaceKind::Store : k == kFirstNamed + 1 ? PlaceKind::Gas : k == kFirstNamed + 2 ? PlaceKind::Bar : k == kFirstNamed + 3 ? PlaceKind::Food : PlaceKind::Bank;
          if (p.kind == want)
            if (const float d = game::dist2d(game::vec(p.x, p.y, p.z), here); d > lo && d < hi * wide)
              fits.push_back({game::vec(p.x, p.y, p.z), -1.f});
        }
    }
    if (fits.empty())
      continue;
    const Fit f = fits[size_t(core::randInt(0, int(fits.size()) - 1))];
    g_picked = f.at, g_pickedHeading = f.heading, g_pickedFor = script;
    return true;
  }
  return false;
}

bool pick(int script, Vector3* at, float* heading)
{
  if (g_pickedFor != script)
    return false;
  *at = g_picked, *heading = std::max(0.f, g_pickedHeading);
  return true;
}

bool approach(int script)
{
  callouts::Info i;
  if (!sceneOf(script) || !callouts::info(&i))
    return false;
  ++g_gen;
  g = Now{};
  g.script = script, g.scene = script - kFirst;
  g.at = i.scene, g.heading = i.heading;
  g.stage = Stage::Waiting, g.stageAt = core::now();
  g.play = begin(scene(), mix(uint64_t(std::time(nullptr)) * 7919ull + uint64_t(core::randInt(1, 1 << 30))), g_seen.remembered);
  g_askedAt = -1e9;
  std::string flags;
  for (const std::string& f : g.play.flags)
    flags += " " + f;
  core::log("odd: \"%s\" at %.1f, %.1f, %.1f facing %.0f%s%s", scene().id.c_str(), g.at.x, g.at.y, g.at.z, g.heading, flags.empty() ? "" : ", this time:", flags.c_str());
  return true;
}

void onScene(int) {}

void run(int)
{
  if (g.stage == Stage::None || g.stage == Stage::Making)
    return;
  const double now = core::now();
  const Ped me = game::me();
  const float d = game::dist2d(game::pos(me), g.at);
  fadeTick(now, false);
  soundTick();
  if (g.stage == Stage::Waiting)
  {
    // Made once you're close enough for the ground there to be real, and far enough not to see them appear.
    if (d > 135.f && now - g.stageAt < 600.0)
      return;
    float z = 0.f;
    if (d > 45.f && !fleet::groundBelow(game::vec(g.at.x, g.at.y, g.at.z + 2.f), &z))
      return;
    const bool named = std::none_of(scene().at.begin(), scene().at.end(), [](int k) { return k < kFirstNamed; });
    if (named) // a shop's door or a street: somewhere people can stand, looking away from the building
    {
      Vector3 foot, curb;
      if (fleet::footSpot(g.at, &foot) && game::dist2d(foot, g.at) < 50.f)
        g.at = foot;
      if (fleet::curbNear(g.at, &curb) && game::dist2d(curb, g.at) > 1.f && game::dist2d(curb, g.at) < 60.f)
        g.heading = std::atan2(-(curb.x - g.at.x), curb.y - g.at.y) * 57.29578f + 90.f; // (along the pavement)
    }
    else if (fleet::groundBelow(game::vec(g.at.x, g.at.y, g.at.z + 1.5f), &z) && std::fabs(z - g.at.z) < 3.f)
      g.at.z = z;
    g.stage = Stage::Making;
    const int gen = g_gen;
    return fleet::inBackground([gen] { build(gen); });
  }
  if (g.stage == Stage::Closing)
  {
    upkeep(now);
    if (now - g.stageAt > 7.0 && !radio::speaking())
      callouts::finish("Handled");
    return;
  }
  upkeep(now);
  if (upset())
    return;
  if (d < 14.f && !g.near_ && !game::inVehicle(me))
    g.near_ = true, g.idleFrom = now;
  if (!g.near_)
    return;
  const bool chasing = std::any_of(g.play.triggers.begin(), g.play.triggers.end(), [](const Trigger& t) { return t.what == "chase" || t.what == "fight"; });
  if (d > 130.f && !chasing)
  {
    if (g.awayFrom == 0)
      g.awayFrom = now;
    if (now - g.awayFrom > 25.0)
      return endWith("bad", "You drove off", "They're still there, telling each other what the police are like.");
  }
  else
    g.awayFrom = 0;
  // Somebody is talking, or your hands are full.
  const bool talking = now < g.spokenTo || (now < g.spokenMost && radio::speaking());
  if (talking || now < g.blockUntil)
  {
    g.idleFrom = now;
    return;
  }
  if (!g.play.idle)
  {
    const Line* l = g.play.next();
    if (!l)
    {
      if (g.play.over && !g.play.ending)
        return endWith("ok", "That's that", "Nothing more to do here.");
      g.idleFrom = now, g.heatAt = now;
      return;
    }
    switch (l->kind)
    {
    case Line::Say: speak(*l); break;
    case Line::Note:
      core::notify("%s", l->text.c_str());
      g.spokenTo = now + std::min(3.2, 1.0 + double(l->text.size()) / 30.0), g.spokenMost = g.spokenTo;
      break;
    case Line::Do: act(*l); break;
    case Line::End: finishUp(*l); break;
    default: break;
    }
    return;
  }
  // Your turn.
  if (g.play.temper >= 0 && d < 25.f && now - g.heatAt > 2.5)
  {
    g.heatAt = now;
    g.play.heat(1);
    if (!g.play.idle)
      return ui::isOpen() ? ui::close() : void();
  }
  for (size_t i = 0; i < g.play.triggers.size(); ++i)
    if (trigger(i, now))
      return;
  offer();
}

void ended(int, const char* outcome)
{
  if (g.stage == Stage::None)
  {
    ++g_gen;
    return;
  }
  if (g.stage == Stage::On && g.near_) // (you called it yourself: seen, but how it ends you'll never know)
    g_seen.last[scene().id] = (long long)std::time(nullptr), save();
  core::log("odd: over (%s)", outcome);
  fadeTick(core::now(), true);
  if (g.meUntil > 0)
    game::clearTasks(game::me(), false);
  game::blipRemove(g.area);
  const bool leave = std::string(outcome) != "cleared";
  for (Actor& a : g.cast)
    if (a.r->kind == 't') // (what's in somebody's hands first)
      drop(a, leave);
  for (Actor& a : g.cast)
    if (a.r->kind != 't')
      drop(a, leave);
  ++g_gen;
  g = Now{};
}

std::vector<callouts::Person> people()
{
  std::vector<callouts::Person> out;
  if (g.stage != Stage::On || !g.play.idle || g.steadyAt >= 0)
    return out;
  std::set<std::string> have;
  for (const Open& o : g.play.offered())
    if (const Actor* a = actor(o.l->who); a && a->r->kind == 'p' && a->mine && a->shown && there(*a) && !game::dead(a->e) && have.insert(o.l->who).second)
      out.push_back({a->e, a->r->caller ? "CALLED IT IN" : "", "Talk to them", ui::kGreen});
  return out;
}

void draw(double now)
{
  if (g.stage != Stage::On || ui::isOpen())
    return;
  // Things you can do something with.
  if (g.play.idle)
  {
    std::set<std::string> have;
    for (const Open& o : g.play.offered())
    {
      const Actor* a = actor(o.l->who);
      if (!a || a->r->kind == 'p' || a->held || !a->shown || !have.insert(o.l->who).second)
        continue;
      Vector3 p = where(*a);
      const float d = game::dist(p, game::pos(game::me()));
      float x = 0, y = 0;
      p.z += a->r->kind == 'c' ? 1.3f : 0.8f;
      if (d < 26.f && game::screenPos(p, &x, &y))
      {
        std::string n = a->r->first;
        n[0] = char(std::toupper(static_cast<unsigned char>(n[0])));
        ui::worldMarker(x, y, n);
      }
    }
  }
  if (g.play.temper >= 0 && g.near_)
  {
    const float w = 0.16f, x = 0.5f - w * 0.5f, y = 0.135f, t = float(g.play.temper) / 100.f;
    const uint32_t c = t > 0.75f ? ui::kRed : t > 0.45f ? ui::kAmber : ui::kGreen;
    ui::panel(x, y, w, {{t > 0.75f ? "This is about to blow" : t > 0.45f ? "Tempers are rising" : "They're listening", c}}, 0.016f);
    drawRect(x + 0.008f, y + 0.033f, w - 0.016f, 0.005f, 0x00000090);
    drawRect(x + 0.008f, y + 0.033f, (w - 0.016f) * t, 0.005f, c);
  }
  if (std::any_of(g.play.triggers.begin(), g.play.triggers.end(), [](const Trigger& t) { return t.what == "steady"; }) && g.play.idle)
  {
    const float w = 0.24f, x = 0.5f - w * 0.5f, y = 0.74f;
    ui::panel(x - 0.01f, y - 0.034f, w + 0.02f, {{core::fmt("In the green, %d more", g.steady.need - g.steady.hits), ui::kWhite}}, 0.017f);
    drawRect(x, y, w, 0.014f, 0x000000A0);
    drawRect(x + w * g.steady.green(g.play.seed), y, w * g.steady.width, 0.014f, ui::kGreen);
    drawRect(x + w * g.steady.needle(now) - 0.0015f, y - 0.004f, 0.003f, 0.022f, 0xFFFFFFFF);
  }
}

void tick(double now)
{
  static bool s_read = false;
  if (!s_read)
  {
    s_read = true;
    core::Ini ini;
    ini.load(core::iniPath());
    enabled = unfinished::on && ini.getf("odd_calls", 1.f) != 0.f;
  }
  if (!unfinished::on)
    return;
  // What the last ones left, once you've turned your back.
  static double s_next = 0;
  if (now > s_next)
  {
    s_next = now + 2.0;
    for (size_t i = 0; i < g_left.size();)
    {
      Entity& e = g_left[i].first;
      const bool gone = !game::exists(e);
      if (gone || (game::distTo(e) > 45.f && !game::inSight(e)) || game::distTo(e) > 150.f)
      {
        if (!gone)
          game::removeObject(e);
        g_left.erase(g_left.begin() + std::ptrdiff_t(i));
      }
      else
        ++i;
    }
  }
  if (!duty::on() || g_listed)
    return;
  g_listed = true;
  load();
  for (size_t i = 0; i < g_scenes.size(); ++i)
  {
    const Scene& s = g_scenes[i];
    std::string calls;
    for (const std::string& c : s.calls)
      calls += (calls.empty() ? "" : "|") + c;
    callouts::addScripted("odd_" + s.id, s.title, calls, "", s.code, s.weight, kFirst + int(i), kSource);
  }
}

void clear()
{
  if (g.stage != Stage::None)
    ended(g.script, "cleared");
  ++g_gen;
  for (auto& l : g_left)
    if (game::exists(l.first))
      game::removeObject(l.first);
  g_left.clear();
}

void asked() { g_askedAt = core::now(); }

void rows(ui::Items& items)
{
  if (!unfinished::on)
    return;
  load();
  int seen = 0;
  for (const Scene& s : g_scenes)
    seen += g_seen.last.count(s.id) ? 1 : 0;
  items.push_back(ui::section(core::fmt("Odd calls: %d of %d seen", seen, int(g_scenes.size()))));
  for (int t = 0; t < kTopicCount; ++t)
  {
    int n = 0;
    for (const Scene& s : g_scenes)
      n += s.topic == t ? 1 : 0;
    if (!n)
      continue;
    items.push_back(ui::link(core::fmt("%s (%d)", topicName(t), n), "Pick one, and see which endings you've had.", [t] {
      ui::push({topicName(t), [t](ui::Items& list) {
                  for (const Scene& s : g_scenes)
                  {
                    if (s.topic != t)
                      continue;
                    const auto had = g_seen.ends.find(s.id);
                    const std::string value = had == g_seen.ends.end() ? "" : core::fmt("%d of %d", int(had->second.size()), int(s.endings().size()));
                    const std::string id = "odd_" + s.id;
                    ui::Item it = ui::action(s.title, s.calls[0], [id] { callouts::requestCall(id); });
                    it.value = [value] { return value; };
                    list.push_back(it);
                  }
                }});
    }));
  }
}
} // namespace odd
