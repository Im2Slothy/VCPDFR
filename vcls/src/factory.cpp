#include "factory.h"

#include <cmath>
#include <cstring>

namespace factory
{
namespace
{
constexpr uint32_t kBuild = 1794606036u; // 1.0.2.1
constexpr uintptr_t kLinked = 0x140000000;
constexpr uint32_t kSiren = 0xAC411D57u, kNoSound = 0xE38FCF16u;
constexpr double kLongestCoast = 8.0; // the manual siren running down

// A few bytes of the routine that reads the player's siren controls (0x143822150). Each lies in one aligned 8-byte
// word and leaves the instructions around it where they are, so it is changed in one step, whatever runs meanwhile.
struct Patch
{
  uint32_t at;
  uint8_t n, was[5], held[5];
  bool on;
};
Patch g_patches[] = {
    {0x38222AD, 3, {0x0F, 0x94, 0xC2}, {0xB2, 0x01, 0x90}, false},                         // sete dl: mov dl, 1
    {0x38222B0, 2, {0x20, 0xC2}, {0x08, 0xC2}, false},                                     // and dl, al: or dl, al
    {0x3822593, 3, {0x41, 0x89, 0xC0}, {0x41, 0xB0, 0x01}, false},                         // mov r8d, eax: mov r8b, 1
    {0x38223C3, 2, {0x76, 0x09}, {0x66, 0x90}, false},                                     // jbe: the stick isn't up
    {0x38223BA, 5, {0x0F, 0x97, 0x44, 0x24, 0x3F}, {0xC6, 0x44, 0x24, 0x3F, 0x01}, false}, // seta: the stick is down
    {0x38225D5, 2, {0x75, 0x5F}, {0x66, 0x90}, false}, // jne: held button or stick switches the lights on
};
enum Part
{
  Button, // three of them: into the game's hold detector (two), and the audio's own look at it
  StickUp = 3,
  StickDown,
  KeepLights
};
// The game's hold detector for that button: +4 how long is held (s), +8 how long it has been down.
constexpr uint32_t kDetector = 0x9E2FF20;

bool g_broken = false; // the code isn't what it was any more: hands off
bool g_button = false, g_manual = false;
double g_buttonAt = 0, g_letGoAt = -1;

char* at(uint32_t rva)
{
  return static_cast<char*>(getGameBase()) + rva;
}

template <class F> F call(uintptr_t linked)
{
  return reinterpret_cast<F>(at(uint32_t(linked - kLinked)));
}

bool swap(Patch& p, bool on)
{
  if (p.on == on)
    return true;
  if (g_broken && on)
    return false;
  char* const where = at(p.at);
  char* const word = reinterpret_cast<char*>(reinterpret_cast<uintptr_t>(where) & ~uintptr_t(7));
  const size_t in = size_t(where - word);
  DWORD old;
  if (!VirtualProtect(word, 8, PAGE_EXECUTE_READWRITE, &old))
    return false;
  LONG64 now, next;
  std::memcpy(&now, word, 8);
  bool ok = std::memcmp(reinterpret_cast<char*>(&now) + in, on ? p.was : p.held, p.n) == 0;
  if (ok)
  {
    next = now;
    std::memcpy(reinterpret_cast<char*>(&next) + in, on ? p.held : p.was, p.n);
    ok = InterlockedCompareExchange64(reinterpret_cast<LONG64*>(word), next, now) == now;
  }
  VirtualProtect(word, 8, old, &old);
  FlushInstructionCache(GetCurrentProcess(), word, 8);
  p.on = ok ? on : false;
  if (!ok)
    g_broken = true;
  return ok;
}

bool hold(int part, bool on)
{
  if (part != Button)
    return swap(g_patches[part], on);
  bool ok = true;
  for (int i = 0; i < StickUp; ++i)
    ok = swap(g_patches[i], on) && ok;
  return ok;
}

// The button counts as held from now on: its tone starts at once, and let go it was no tap (a tap is the siren switch).
void countAsHeld()
{
  const float* const longEnough = reinterpret_cast<const float*>(at(kDetector + 4));
  float* const down = reinterpret_cast<float*>(at(kDetector + 8));
  if (*longEnough > 0.f && *longEnough < 5.f && !(*down > *longEnough))
    *down = *longEnough * 1.01f + 0.001f;
}

// The siren among V's sounds, as the game's routine looks it up: what it is made of, or what it plays now.
char* sirenOf(const Vehicle& v, bool playing)
{
  char* const e = call<char* (*)(const Vehicle*)>(0x140D35050)(&v);
  char* const o = e ? call<char* (*)(uint32_t)>(0x14506C3D0)(*reinterpret_cast<uint32_t*>(e + 0x9C)) : nullptr;
  if (!o)
    return nullptr;
  char* const list = (*reinterpret_cast<char* (***)(char*)>(o))[0x160 / 8](o);
  return list ? call<char* (*)(char*, uint32_t)>(playing ? 0x144DD9C70 : 0x144DD9C90)(list, kSiren) : nullptr;
}

// 2 the first tone, 4 the second, 3 the third, 7 the manual siren, else starting or stopping. -1: no siren.
int state(const Vehicle& v)
{
  const char* const s = sirenOf(v, true);
  return s ? *reinterpret_cast<const int*>(s + 0x9C) : -1;
}

// Once for each tone, a moment after it began: the log says whether the game plays what it was asked for.
void report(const Vehicle& v, int tone, bool sounding, double now)
{
  static int of = 0;
  static double since = 0;
  static bool said[Manual + 1];
  if (tone != of || game::hornButton()) // held by you, that button changes the tone, as in the game
    of = tone, since = now;
  if (!tone || said[tone] || !sounding || now - since < 1.0)
    return;
  said[tone] = true;
  static const char* const kNames[] = {"", "first tone", "second tone", "third tone", "manual siren"};
  static const int kState[] = {0, 2, 4, 3, 7};
  const int s = state(v);
  game::log("the game's %s: %s (state %d)", kNames[tone], s == kState[tone] ? "it plays" : "it doesn't play", s);
}
}

bool available()
{
  static int ok = -1;
  if (ok < 0)
  {
    ok = getGameVersion() == kBuild && getGameBase();
    for (Patch& p : g_patches)
      if (ok && std::memcmp(at(p.at), p.held, p.n) == 0)
        p.on = true, swap(p, false); // left behind by a VCLS that ended without a chance to undo it
    for (const Patch& p : g_patches)
      ok = ok && std::memcmp(at(p.at), p.was, p.n) == 0;
    game::log(ok ? "the game's own siren tones, manual siren and horn can be used"
                 : "this game build isn't known to VCLS: of the game's own siren only the first tone can be used");
  }
  return ok == 1 && !g_broken;
}

bool has(const Vehicle& v)
{
  if (!available())
    return true;
  const char* const s = sirenOf(v, false);
  const char* const made = s ? *reinterpret_cast<const char* const*>(s + 0x10) : nullptr;
  if (!made)
    return false;
  const uint32_t id = call<uint32_t (*)(uint32_t)>(0x144E66270)(*reinterpret_cast<const uint32_t*>(made + 0x60));
  return id && id != kNoSound;
}

bool drive(const Vehicle& v, const Want& w, bool sounding, double now)
{
  if (!available())
    return w.tone != None; // whichever it is, the first tone is what there is
  // Let go, the manual siren runs down before it is muted, as in the game.
  if (w.tone == Manual)
    g_manual = true, g_letGoAt = -1;
  else if (w.tone)
    g_manual = false;
  else if (g_manual)
  {
    if (g_letGoAt < 0)
      g_letGoAt = now;
    const double t = now - g_letGoAt;
    if (t > kLongestCoast || (t > 0.1 && state(v) != 7))
      g_manual = false;
  }

  const bool button = (w.tone == Second || w.tone == Third) && sounding;
  if (button && !g_button)
    g_buttonAt = now;
  // The stick after the button: the other way round it is the manual siren.
  const bool up = w.tone == Manual || (w.tone == Third && button && now - g_buttonAt > 0.12);
  const bool keep = button || up || w.ownHorn;
  bool ok = !keep || hold(KeepLights, true);
  if (button != g_button)
    countAsHeld();
  g_button = button;
  ok = hold(Button, button) && ok;
  ok = hold(StickUp, up) && ok;
  ok = hold(StickDown, w.horn) && ok;
  ok = (keep || hold(KeepLights, false)) && ok;
  if (!ok)
  {
    release();
    game::log("the game's siren code was changed by something else: only the first tone from here on");
    showNotification("VCLS: another mod works the game's siren too. Only its first tone is left.");
    return w.tone != None;
  }
  report(v, w.tone, sounding, now);
  return w.tone != None || g_manual;
}

void release()
{
  if (g_button)
    countAsHeld();
  g_button = g_manual = false;
  for (int part : {Button, StickUp, StickDown, KeepLights})
    hold(part, false);
}

bool holdsButton()
{
  return g_button;
}

void noTap()
{
  if (available())
    countAsHeld();
}
}
