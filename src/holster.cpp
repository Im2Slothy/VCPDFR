// Duty holster: while you are on duty, drawing and holstering a pistol or revolver uses the game's own
// right-hip police holster animations instead of the civilian draw from the waistband.
//
// How it works: when you press the holster/draw control with your sidearm in the right holster (or in
// your hand), the game's own action is blocked for that frame and the police clip plays on the upper body
// (you can keep walking or running). Part-way through the clip the weapon is moved: into your hand on a
// draw, back to the holster on a holster. Anything unusual (a ragdoll, a vehicle, another weapon, a
// missing clip) leaves the game's own behaviour in place.
//
// Idea from CopHolster by DutchxArms (a VISE script): https://github.com/dutchxarms/GTA6-Copholster
// This is an independent implementation for VCPDFR. vcpdfr.ini: duty_holster = 0 turns it off.
//
// And the weapon stays in the holster (keep, below): an animation that empties your hands can make the game lose it from
// your belt, until you draw it and put it away again. It's hung back there, by the rules in holsterrules.h.
// The gun's place is the right hip. The game keeps two sidearms on a belt, right and left, and counts the taser as one: it
// can hang the taser in the gun's holster. Then they change places. vcpdfr.ini: holster_keep = 0 turns all that off.

#include "arrestscene.h"
#include "codefour.h"
#include "escort.h"
#include "holsterrules.h"
#include "police.h"
#include "radio.h"
#include "repair.h"
#include "shiftscreen.h"
#include "sobriety.h"

#include <cstring>
#include <optional>

namespace holster
{
namespace
{
// Natives (names from the ViceHook SDK).
constexpr uint64_t kPlayScriptedAnim = 0xB818030E885E113Aull; // PLAY_ENTITY_SCRIPTED_ANIM
constexpr uint64_t kIsPlayingAnim = 0x593B6EB7211B62A3ull;    // IS_ENTITY_PLAYING_ANIM
constexpr uint64_t kStopAnim = 0x2BF15FF56800C95Eull;         // STOP_ANIM_TASK
constexpr uint64_t kAnimTime = 0x61D7758C9D8ADFC7ull;         // GET_ENTITY_ANIM_CURRENT_TIME
constexpr uint64_t kRequestDict = 0xCDE06B4B579D5D52ull;      // REQUEST_ANIM_DICT
constexpr uint64_t kDictLoaded = 0xFF64BF35D8009017ull;       // HAS_ANIM_DICT_LOADED
constexpr uint64_t kHeldWeapon = 0xA8FED2547BDA3A0Full;       // _GET_PED_CURRENT_HELD_WEAPON
constexpr uint64_t kWeaponAt = 0x465FE2ABC5781BB4ull;         // GET_CURRENT_PED_WEAPON (by attach point)
constexpr uint64_t kSetWeapon = 0xAB6883F352096D4Dull;        // SET_CURRENT_PED_WEAPON
constexpr uint64_t kHideWeapons = 0x21C39C1303337791ull;      // _HIDE_PED_WEAPONS
constexpr uint64_t kIsPistol = 0xCE1125492239B0A1ull;         // IS_WEAPON_PISTOL
constexpr uint64_t kIsRevolver = 0xA57DCD443DED0E2Full;       // IS_WEAPON_REVOLVER
constexpr uint64_t kJustPressed = 0xE224B6D0A7FBE8EFull;      // IS_CONTROL_JUST_PRESSED
constexpr uint64_t kDisableControl = 0xF863094301664992ull;   // DISABLE_CONTROL_ACTION
constexpr uint64_t kRagdoll = 0xA7E3A4AAB81B1688ull;          // IS_PED_RAGDOLL
constexpr uint64_t kClearSecondary = 0x06DF28F8E8931309ull;   // CLEAR_PED_SECONDARY_TASK

constexpr uint32_t kUnarmed = 0xA2719263u;
constexpr uint32_t kHolsterControl = 0xB238FE0Bu; // the holster / draw action
// The game's right-belt police sidearm clips: one dictionary each for the draw and the holster, the same
// "on the spot" clip name in both, and the upper-body bone filter.
constexpr uint32_t kDrawDict = 0xA354E861u, kHolsterDict = 0x845B5F0Fu, kClip = 0x2FC5A238u;
constexpr uint32_t kUpperBody = 0xA2D3A818u;
constexpr uint32_t kAnimFlags = 16 | 32; // upper body only, as a secondary task (keeps you moving)

enum class Kind
{
  Draw,
  Holster
};

struct Move
{
  Kind kind;
  uint32_t weapon = 0, dict = 0;
  double started = 0;
  bool moved = false, seen = false;
};

bool g_enabled = true, g_keep = true, g_loaded = false;
bool g_ready[2] = {}, g_missing = false;
double g_requestUntil = 0;
std::optional<Move> g_move;

bool yes(uint64_t r)
{
  return (r & 0xFF) != 0;
}

bool available()
{
  static int ok = -1;
  if (ok < 0)
  {
    ok = 1;
    for (uint64_t h : {kPlayScriptedAnim, kIsPlayingAnim, kStopAnim, kRequestDict, kDictLoaded, kHeldWeapon,
                       kWeaponAt, kSetWeapon, kHideWeapons, kIsPistol, kJustPressed, kDisableControl})
      if (!game::has(h))
        ok = 0;
    if (!ok)
      core::log("holster: a game function is missing; the duty holster is off");
  }
  return ok == 1;
}

uint32_t weaponAt(const Ped& p, int point)
{
  alignas(16) uint64_t buf[4] = {};
  if (!yes(vh::invoke<uint64_t>(kWeaponAt, p, reinterpret_cast<Any>(buf), int32_t(point), FALSE)))
    return 0;
  return uint32_t(buf[0]);
}

bool sidearm(uint32_t w)
{
  if (w == 0 || w == kUnarmed)
    return false;
  if (yes(vh::invoke<uint64_t>(kIsPistol, w)))
    return true;
  return game::has(kIsRevolver) && yes(vh::invoke<uint64_t>(kIsRevolver, w));
}

// Keep both dictionaries in memory while on duty.
bool streamed(double now)
{
  if (g_missing)
    return false;
  const uint32_t dicts[2] = {kDrawDict, kHolsterDict};
  bool all = true;
  for (int i = 0; i < 2; ++i)
  {
    if (g_ready[i] && yes(vh::invoke<uint64_t>(kDictLoaded, dicts[i])))
      continue;
    if (g_requestUntil == 0)
      g_requestUntil = now + 15.0;
    vh::invoke<void>(kRequestDict, dicts[i]);
    g_ready[i] = yes(vh::invoke<uint64_t>(kDictLoaded, dicts[i]));
    all = all && g_ready[i];
  }
  if (all)
  {
    g_requestUntil = 0;
    return true;
  }
  if (g_requestUntil > 0 && now > g_requestUntil)
  {
    g_missing = true;
    core::log("holster: the police holster animations would not load; the game's own draw is used");
  }
  return false;
}

bool playing(const Ped& p, const Move& m)
{
  return yes(vh::invoke<uint64_t>(kIsPlayingAnim, p, int32_t(m.dict), int32_t(kClip), int32_t(3)));
}

void stopClip(const Ped& p, const Move& m)
{
  if (playing(p, m))
    vh::invoke<void>(kStopAnim, p, int32_t(m.dict), int32_t(kClip), -4.0f);
}

// The weapon changes place part-way through the clip, when the hand reaches the holster.
void moveWeapon(const Ped& p, Move& m)
{
  if (m.moved)
    return;
  m.moved = true;
  if (m.kind == Kind::Draw)
    vh::invoke<void>(kSetWeapon, p, m.weapon, TRUE, int32_t(0), FALSE, FALSE, int32_t(0));
  else
    vh::invoke<void>(kHideWeapons, p, int32_t(0), TRUE);
}

void start(const Ped& p, Kind kind, uint32_t weapon, double now)
{
  Move m;
  m.kind = kind;
  m.weapon = weapon;
  m.dict = kind == Kind::Draw ? kDrawDict : kHolsterDict;
  m.started = now;

  // Block the game's own draw or holster for this press.
  vh::invoke<void>(kDisableControl, int32_t(0), kHolsterControl, TRUE);
  if (kind == Kind::Holster && game::has(kClearSecondary))
    vh::invoke<void>(kClearSecondary, p);

  // PLAY_ENTITY_SCRIPTED_ANIM takes one parameter block (0x90 bytes in build 1.0.2.1).
  alignas(16) uint8_t params[0x90] = {};
  auto put32 = [&](int at, uint32_t v) { std::memcpy(params + at, &v, 4); };
  auto putF = [&](int at, float v) { std::memcpy(params + at, &v, 4); };
  const bool draw = kind == Kind::Draw;
  put32(0x08, m.dict);
  put32(0x0C, kClip);
  putF(0x10, draw ? 0.0f : 0.33f);  // start phase (the holster clip opens with a long reach)
  putF(0x14, 1.25f);                // playback rate
  putF(0x18, 1.0f);                 // weight
  put32(0x1C, kUpperBody);          // bone filter
  putF(0x20, draw ? 0.08f : 0.01f); // blend in (seconds)
  putF(0x24, 0.15f);                // blend out (seconds)
  put32(0x28, draw ? 720 : 850);    // duration (ms): trims the two-handed end of the clip
  put32(0x38, kAnimFlags);
  put32(0x40, 1);
  putF(0x50, -1.0f);
  vh::invoke<void>(kPlayScriptedAnim, p, reinterpret_cast<Any>(params));
  g_move = m;
}

void finish(const Ped& p, bool commit)
{
  if (!g_move)
    return;
  Move m = *g_move;
  g_move.reset();
  if (commit)
    moveWeapon(p, m);
  stopClip(p, m);
}

void loadSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  g_enabled = std::atoi(ini.get("duty_holster", "1").c_str()) != 0;
  g_keep = std::atoi(ini.get("holster_keep", "1").c_str()) != 0;
  g_loaded = true;
}

// ---- The weapon stays on your belt ----
constexpr uint64_t kObjectAt = 0x650F4A03C4C6F56Cull;   // GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ped, point)
constexpr uint64_t kSeeable = 0x805BFB3500369134ull;    // IS_ENTITY_VISIBLE
constexpr uint64_t kMakeSeen = 0x37B27ED0E86B4B03ull;   // SET_ENTITY_VISIBLE
constexpr uint64_t kShowAt = 0xA3F368F3981DE533ull;     // _SET_PED_WEAPON_ATTACH_POINT_VISIBILITY(ped, point, on)
constexpr uint64_t kPressed = 0x6A8DA5B50C5DE432ull;    // IS_CONTROL_PRESSED
constexpr uint32_t kDutyPistol = 0x5875B5DCu;           // the K17
constexpr uint32_t kTasers[] = {0xF591E1D5u, 0x5BCC9B46u};
constexpr int kPoints = 14;  // places on the body; 0 and 1 are the hands
constexpr int kHips[] = {3, 2}; // the game hangs the K17 at 3, and the taser at 2 where it's never seen
constexpr double kEvery = 0.1, kGuard = 0.3, kInHand = 0.12;

struct Kept
{
  const char* what;
  uint32_t weapon = 0;
  int point = kHips[0]; // where the game hangs it, or did last
  bool objects = false; // its thing on the belt has been seen: from then on a missing one means something
  holsterrules::Keeper keeper;
};
Kept g_gun{"sidearm"};
int g_lastArg = 0;           // SET_CURRENT_PED_WEAPON's last number: VCPDFR has always passed 0, the game's scripts pass 4
double g_nextKeep = 0;
double g_guardUntil = 0;     // just hung back: should it turn up in the hand instead, it's put away at once
double g_guardFrom = 0;      // (or not before this: held for a moment on purpose)
uint32_t g_guarded = 0;
const char* g_after = "nothing VCPDFR did";
double g_afterAt = -100;
int g_keepLines = 0;

template <typename... A> void keepLog(const char* f, A... a)
{
  if (++g_keepLines <= 120)
    core::log(f, a...);
}

bool taser(uint32_t w)
{
  return w == kTasers[0] || w == kTasers[1];
}

bool atButtons()
{
  static const uint32_t kThese[] = {kHolsterControl, core::joaat("INPUT_AIM"), core::joaat("INPUT_ATTACK"),
                                    core::joaat("INPUT_OPEN_WHEEL_MENU")};
  if (game::has(kPressed))
    for (uint32_t c : kThese)
      if (yes(vh::invoke<uint64_t>(kPressed, int32_t(0), c)))
        return true;
  return false;
}

// The animation you're in the middle of, for the log (nullptr: none).
const char* animation(const Ped& p)
{
  if (arrestscene::busy(p))
    return "an arrest, a search or a tackle";
  if (escort::busy(p))
    return "taking someone by the arm";
  if (codefour::busy(p))
    return "the four-finger sign";
  if (sobriety::busy(p))
    return "a sobriety test";
  if (scene::fistfight())
    return "a fist fight";
  if (radio::youTalking())
    return "talking on the radio";
  return nullptr;
}

// (For the log only.)
const char* const kLogBelt[] = {"", " (unseen)", " (no thing)"};
const char* const kLogGone[] = {"it hangs nowhere", "no thing to see", "it hangs there unseen"};

// What hangs on you and where, for the log: a line each time it changes.
void logBelt(const Ped& p)
{
  if (!game::has(kObjectAt) || !game::has(kSeeable))
    return;
  static std::string last;
  static int lines = 0;
  if (lines >= 60)
    return;
  std::string now;
  for (int point = 0; point < kPoints; ++point)
  {
    const uint32_t w = weaponAt(p, point);
    if (w == 0 || w == kUnarmed)
      continue;
    const Entity thing = vh::invoke<Entity>(kObjectAt, p, int32_t(point));
    now += core::fmt(" %d %08X%s", point, w,
                     kLogBelt[!game::exists(thing) ? 2 : yes(vh::invoke<uint64_t>(kSeeable, thing)) ? 0 : 1]);
  }
  if (now == last)
    return;
  last = now;
  ++lines;
  core::log("holster: on you (0 and 1 are the hands):%s", now.empty() ? " nothing" : now.c_str());
}

bool nothing(uint32_t w)
{
  if (w == 0 || w == kUnarmed)
    return true;
  return game::has(0x12D191DEF700EF66ull) && w == uint32_t(WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(game::me()));
}

// Where W hangs on you (-1: nowhere).
int hangsAt(const Ped& p, uint32_t w)
{
  for (int point = 2; point < kPoints; ++point)
    if (weaponAt(p, point) == w)
      return point;
  return -1;
}

// The gun on your belt, wherever the game has hung it; never the taser (0: none).
uint32_t beltGun(const Ped& p)
{
  if (g_gun.weapon != 0 && hangsAt(p, g_gun.weapon) >= 0)
    return g_gun.weapon;
  for (int point : kHips)
    if (const uint32_t w = weaponAt(p, point); !taser(w) && sidearm(w))
      return w;
  return 0;
}

void look(const Ped& p, Kept& k, holsterrules::Seen& s)
{
  s.object = s.shown = true;
  if (const int at = hangsAt(p, k.weapon); at >= 0)
    k.point = at, s.attached = true; // the game's choice: never moved
  else if (!nothing(weaponAt(p, k.point)))
  {
    s.taken = true;
    for (int hip : kHips)
      if (s.taken && nothing(weaponAt(p, hip)))
        k.point = hip, s.taken = false;
  }
  if (!s.attached || !game::has(kObjectAt) || !game::has(kSeeable))
    return;
  const Entity thing = vh::invoke<Entity>(kObjectAt, p, int32_t(k.point));
  const bool real = game::exists(thing), seen = real && yes(vh::invoke<uint64_t>(kSeeable, thing));
  k.objects = k.objects || seen;
  s.object = real || !k.objects;
  s.shown = seen || !real;
}

void hang(const Ped& p, uint32_t weapon, int point)
{
  vh::invoke<void>(kSetWeapon, p, weapon, TRUE, int32_t(point), FALSE, FALSE, int32_t(g_lastArg));
  if (game::has(kShowAt))
    vh::invoke<void>(kShowAt, p, int32_t(point), TRUE);
}

void act(const Ped& p, Kept& k, holsterrules::Do what, const holsterrules::Seen& s, double now)
{
  using holsterrules::Do;
  if (what == Do::GiveUp)
  {
    keepLog("holster: your %s %08X won't stay on the belt: left alone until you've had it in your hand, or for a minute", k.what,
            k.weapon);
    return;
  }
  const bool canShow = game::has(kShowAt);
  if (what == Do::Place || what == Do::Redraw)
    g_guardFrom = 0, g_guardUntil = now + kGuard, g_guarded = k.weapon;
  if (what == Do::Show || what == Do::Cover)
  {
    if (canShow)
      vh::invoke<void>(kShowAt, p, int32_t(k.point), what == Do::Show ? TRUE : FALSE);
    if (what == Do::Show && k.keeper.shows > 1 && game::has(kObjectAt) && game::has(kMakeSeen))
      if (const Entity thing = vh::invoke<Entity>(kObjectAt, p, int32_t(k.point)); game::exists(thing))
        vh::invoke<void>(kMakeSeen, thing, TRUE); // the place wasn't it: the thing itself
  }
  else if (what == Do::Place)
  {
    if (k.keeper.places > 1)
      g_lastArg = g_lastArg == 0 ? 4 : 0; // the first way didn't take
    hang(p, k.weapon, k.point);
  }
  else if (what == Do::Redraw)
  {
    vh::invoke<void>(kSetWeapon, p, k.weapon, TRUE, int32_t(0), FALSE, FALSE, int32_t(0));
    if (k.keeper.redraws < 2)
      vh::invoke<void>(kHideWeapons, p, int32_t(0), TRUE);
    else // out and in within one frame did nothing: a moment in the hand (put away in keep, below)
      g_guardFrom = now + kInHand, g_guardUntil = g_guardFrom + kGuard;
  }
  if (what == Do::Cover)
    keepLog("holster: your %s %08X was in your hand and on the belt: the one on the belt is hidden", k.what, k.weapon);
  else
    keepLog("holster: your %s %08X can't be seen on the belt (%s; last: %s, %.1f s ago): %s (place %d, last number %d)", k.what, k.weapon,
            kLogGone[!s.attached ? 0 : !s.object ? 1 : 2], g_after, now - g_afterAt,
            holsterrules::name(what), k.point, g_lastArg);
}

// HELD is what's in your hands, 0 for nothing.
void keep(const Ped& p, uint32_t held, uint32_t hand, uint32_t hip, bool ok, double now)
{
  if (!g_keep)
    return;
  const bool buttons = ok && atButtons();
  // Just hung back, and it's in the hand without you asking for it: away with it.
  if (now < g_guardUntil)
  {
    if (!ok || buttons || g_move)
      g_guardUntil = 0;
    else if (now < g_guardFrom)
      return;
    else if (g_guarded != 0 && (held == g_guarded || hand == g_guarded))
    {
      vh::invoke<void>(kHideWeapons, p, int32_t(0), TRUE);
      g_nextKeep = now + kEvery; // (it's still in the hand this frame)
      if (g_gun.keeper.last == holsterrules::Do::Place)
      {
        g_gun.keeper.placeWentWrong();
        keepLog("holster: hanging %08X on the belt put it in your hand: put away, not done that way again", g_guarded);
      }
      g_guardUntil = 0;
      return;
    }
  }
  const char* busy = ok ? animation(p) : nullptr;
  if (busy)
    g_after = busy, g_afterAt = now;
  else if (!ok)
    g_after = "a vehicle, the ground or a dark screen", g_afterAt = now;
  static bool told = false;
  if (!told && ok)
  {
    told = true;
    keepLog("holster: bare hands: the game's own number is %08X; %08X, which VCPDFR's animations use, is%s a weapon to it",
            game::has(0x12D191DEF700EF66ull) ? uint32_t(WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)) : 0, kUnarmed,
            WEAPON::IS_WEAPON_VALID(kUnarmed) != FALSE ? "" : " NOT");
  }
  if (now < g_nextKeep)
    return;
  g_nextKeep = now + kEvery;
  if (ok)
    logBelt(p);

  // Which gun it is: the last one seen in your hand or on your belt. In uniform the duty pistol, before any was.
  for (uint32_t w : {held, hip})
    if (w != g_gun.weapon && !taser(w) && sidearm(w))
    {
      g_gun = Kept{"sidearm"};
      g_gun.weapon = w;
    }
  if (g_gun.weapon == 0 && uniform::wearing())
    g_gun.weapon = kDutyPistol;
  if (g_gun.weapon == 0)
    return;
  holsterrules::Seen s;
  s.ok = ok;
  if (ok)
  {
    s.carried = WEAPON::IS_PED_CARRYING_WEAPON(p, g_gun.weapon) != FALSE;
    s.inHand = held == g_gun.weapon || hand == g_gun.weapon;
    s.moving = g_move.has_value() || buttons;
    s.handsFree = held == 0;
    s.calm = !busy && now - g_afterAt > 0.3;
    look(p, g_gun, s);
  }
  const holsterrules::Do what = g_gun.keeper.step(s, now);
  if (g_gun.keeper.back)
    keepLog("holster: your %s %08X is seen on the belt again (%s), %.1f s after it went", g_gun.what, g_gun.weapon,
            holsterrules::name(g_gun.keeper.last), g_gun.keeper.backAfter);
  if (what != holsterrules::Do::Nothing)
    act(p, g_gun, what, s, now);
}

void forget()
{
  g_gun = Kept{"sidearm"};
  g_guardUntil = 0;
}

// Your hands were just emptied for an animation: looked at again a moment later.
double g_emptyCheck = 0;
uint32_t g_emptied = 0;

void bareHands(const Ped& p)
{
  WEAPON::SET_CURRENT_PED_WEAPON(p, kUnarmed, TRUE, 0, FALSE, FALSE, 0);
}
} // namespace

// The game's own way of putting a weapon away, as holstering does at the end: it goes onto the belt. The way used
// before (bare hands taken "in hand") freed the hand, but the gun could then hang nowhere until you drew it again.
void emptyHands(const Ped& p)
{
  if (!(p == game::me()) || !game::has(kHideWeapons) || !game::has(kHeldWeapon))
    return bareHands(p);
  g_emptied = uint32_t(vh::invoke<uint64_t>(kHeldWeapon, p));
  vh::invoke<void>(kHideWeapons, p, int32_t(0), TRUE);
  g_emptyCheck = core::now() + 0.25;
}

void tick(double now)
{
  if (!g_loaded)
    loadSettings();
  const Ped p = game::me();
  if (g_emptyCheck != 0 && now >= g_emptyCheck)
  {
    g_emptyCheck = 0;
    if (game::exists(p) && !game::dead(p) && g_emptied != 0 && game::armed(p) &&
        uint32_t(vh::invoke<uint64_t>(kHeldWeapon, p)) == g_emptied && !atButtons())
    {
      keepLog("holster: %08X was still in your hand after it was put away: emptied the other way", g_emptied);
      bareHands(p);
    }
  }
  if (!g_enabled || !duty::on() || !available() || !game::exists(p))
  {
    g_requestUntil = 0; // the wait for the animations starts again when they're asked for again
    if (g_move && game::exists(p))
      finish(p, true);
    forget();
    return;
  }
  if (game::dead(p) || game::inVehicle(p) || (game::has(kRagdoll) && yes(vh::invoke<uint64_t>(kRagdoll, p))))
  {
    g_requestUntil = 0;
    finish(p, true);
    keep(p, 0, 0, 0, false, now);
    return;
  }

  const uint32_t held = uint32_t(vh::invoke<uint64_t>(kHeldWeapon, p));
  const uint32_t hand = weaponAt(p, 0), hip = beltGun(p);
  // (Bare hands have a number of their own for some people.)
  const bool empty = held == 0 || held == kUnarmed ||
                     (game::has(0x12D191DEF700EF66ull) && held == uint32_t(WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)));
  keep(p, empty ? 0 : held, hand, hip, !repair::up() && !shiftscreen::up(), now);
  if (!streamed(now))
    return;

  if (g_move)
  {
    Move& m = *g_move;
    const double age = now - m.started;
    // Another weapon picked from the wheel: let the game have it.
    if (!empty && held != m.weapon)
    {
      const Move ended = m;
      g_move.reset();
      stopClip(p, ended);
      return;
    }
    const bool on = playing(p, m);
    m.seen = m.seen || on;
    if (!m.moved)
    {
      const float phase = on ? vh::invoke<float>(kAnimTime, p, int32_t(m.dict), int32_t(kClip)) : -1.0f;
      const bool draw = m.kind == Kind::Draw;
      if ((phase >= 0 && phase >= (draw ? 0.30f : 0.60f)) || age >= (draw ? 0.36 : 0.30) || (m.seen && !on))
        moveWeapon(p, m);
      return;
    }
    if (age > 1.3 || (!on && (m.seen || age > 0.7)))
      finish(p, false);
    return;
  }

  // Sprinting hard: the game's own draw is quicker and looks right at speed.
  if (game::speed(p) > 12.0f)
    return;
  if (!yes(vh::invoke<uint64_t>(kJustPressed, int32_t(0), kHolsterControl)))
    return;

  if (empty && hip != 0 && hand != hip)
    start(p, Kind::Draw, hip, now);
  else if (!empty && sidearm(held) && hand == held)
    start(p, Kind::Holster, held, now);
}

void clear()
{
  const Ped p = game::me();
  if (game::exists(p))
    finish(p, true);
  g_move.reset();
  forget();
}

void reload()
{
  g_loaded = false;
}

bool busy()
{
  return g_move.has_value();
}
} // namespace holster
