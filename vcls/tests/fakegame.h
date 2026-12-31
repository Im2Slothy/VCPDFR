#pragma once
// The bit of game build 1.0.2.1 that src/factory.cpp changes and calls, made up: the same bytes at the same places, and
// a routine that does what those bytes say to the car you drive, as the game's does (read from its code: the hold
// detector at 0x1453C4270, the player's siren controls at 0x143822150, the siren's states at 0x14453B3E0).
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <map>

namespace fakegame
{
struct Siren
{
  bool there = true;  // the car has one
  int state = 0;      // 2 wail, 4 second tone, 3 third, 7 manual
  bool horn = false;  // the horn sounds
  double coast = 0;
  // Laid out as the game's objects are where VCLS looks.
  char entity[0x100] = {}, holder[8] = {}, playing[0xA0] = {}, made[0x18] = {}, madeOf[0x64] = {};
};
inline std::map<uint64_t, Siren> sirens; // by the handle's second half
inline int forced = 0, taps = 0; // the routine switched the lights on by itself, and by a tap of the button
inline bool torn = false;        // its code was neither the game's nor VCLS's

inline char* memory()
{
  static char* m = nullptr;
  if (m)
    return m;
  m = static_cast<char*>(VirtualAlloc(nullptr, 0xB200000, MEM_RESERVE, PAGE_NOACCESS));
  auto put = [](uint32_t at, const void* bytes, size_t n) {
    VirtualAlloc(m + (at & ~0xFFFu), 0x2000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    std::memcpy(m + at, bytes, n);
  };
  put(0x38222AD, "\x0F\x94\xC2\x20\xC2", 5);
  put(0x3822593, "\x41\x89\xC0", 3);
  put(0x38223BA, "\x0F\x97\x44\x24\x3F\xC5\xF8\x2E\xC8\x76\x09", 11);
  put(0x38225D5, "\x75\x5F", 2);
  const float detector[3] = {0.f, 0.5f, 0.f};
  put(0x9E2FF20, detector, sizeof(detector));
  using Fn = char* (*)(void*, uint32_t);
  auto stub = [&](uint32_t at, Fn to) { // mov rax, to; jmp rax
    char code[12] = {'\x48', '\xB8', 0, 0, 0, 0, 0, 0, 0, 0, '\xFF', '\xE0'};
    std::memcpy(code + 2, &to, 8);
    put(at, code, 12);
  };
  static void* table[0x170 / 8];
  table[0x160 / 8] = reinterpret_cast<void*>(Fn([](void* holder, uint32_t) { return static_cast<char*>(holder); }));
  stub(0xD35050, [](void* handle, uint32_t) -> char* {
    const uint64_t id = static_cast<const uint64_t*>(handle)[1];
    Siren& s = sirens[id];
    const uint32_t n = uint32_t(id);
    std::memcpy(s.entity + 0x9C, &n, 4);
    return s.entity;
  });
  stub(0x506C3D0, [](void* id, uint32_t) -> char* {
    Siren& s = sirens[uint32_t(reinterpret_cast<uintptr_t>(id))];
    void* t = table;
    std::memcpy(s.holder, &t, 8);
    return s.holder;
  });
  static auto of = [](void* holder) -> Siren& {
    for (auto& s : sirens)
      if (s.second.holder == holder)
        return s.second;
    return sirens[0];
  };
  stub(0x4DD9C70, [](void* list, uint32_t hash) -> char* {
    Siren& s = of(list);
    std::memcpy(s.playing + 0x9C, &s.state, 4);
    return s.there && hash == 0xAC411D57u ? s.playing : nullptr;
  });
  stub(0x4DD9C90, [](void* list, uint32_t hash) -> char* {
    Siren& s = of(list);
    char* p = s.madeOf;
    const uint32_t sound = 1234;
    std::memcpy(s.made + 0x10, &p, 8), std::memcpy(s.madeOf + 0x60, &sound, 4);
    return s.there && hash == 0xAC411D57u ? s.made : nullptr;
  });
  stub(0x4E66270, [](void* id, uint32_t) { return static_cast<char*>(id); });
  return m;
}

inline bool is(uint32_t at, const char* bytes, size_t n)
{
  return std::memcmp(memory() + at, bytes, n) == 0;
}

// As it came, but for the one change that stays while VCLS has the horn button: held, it switches no lights on.
inline bool atRest()
{
  return is(0x38222AD, "\x0F\x94\xC2\x20\xC2", 5) && is(0x3822593, "\x41\x89\xC0", 3) &&
         is(0x38223BA, "\x0F\x97\x44\x24\x3F\xC5\xF8\x2E\xC8\x76\x09", 11) &&
         (is(0x38225D5, "\x75\x5F", 2) || is(0x38225D5, "\x66\x90", 2));
}

// The game's code there is as it came.
inline bool untouched()
{
  return is(0x38222AD, "\x0F\x94\xC2\x20\xC2", 5) && is(0x3822593, "\x41\x89\xC0", 3) &&
         is(0x38223BA, "\x0F\x97\x44\x24\x3F\xC5\xF8\x2E\xC8\x76\x09", 11) && is(0x38225D5, "\x75\x5F", 2);
}

// The routine, once a frame for the car you drive. BUTTON and STICKUP: what you hold yourself.
inline void run(uint64_t car, bool* lights, bool muted, bool button, bool stickUp, double dt)
{
  Siren& s = sirens[car];
  auto either = [](uint32_t at, const char* was, const char* held, size_t n) {
    if (is(at, held, n))
      return true;
    torn = torn || !is(at, was, n);
    return false;
  };
  bool down = either(0x38222AD, "\x0F\x94\xC2", "\xB2\x01\x90", 3) || true; // sete dl: nothing in the way
  down = either(0x38222B0, "\x20\xC2", "\x08\xC2", 2) ? down || button : down && button;
  const bool heard = either(0x3822593, "\x41\x89\xC0", "\x41\xB0\x01", 3) || button;
  const bool up = either(0x38223C3, "\x76\x09", "\x66\x90", 2) || stickUp;
  s.horn = s.there && either(0x38223BA, "\x0F\x97\x44\x24\x3F", "\xC6\x44\x24\x3F\x01", 5);
  const bool keeps = either(0x38225D5, "\x75\x5F", "\x66\x90", 2);

  float* d = reinterpret_cast<float*>(memory() + 0x9E2FF20);
  bool held = false, tap = false;
  if (down)
    d[2] = (d[2] > 0 ? d[2] : 0) + float(dt), held = d[2] > d[1];
  else
    tap = d[2] > 0 && d[1] > d[2], d[2] = d[0];

  if (s.there && (held || up) && !keeps && !*lights)
    *lights = true, ++forced;
  if (tap)
    *lights = !*lights, ++taps;
  if (!s.there || !*lights || muted)
    s.state = 0;
  else if (held && heard)
    s.state = up ? 3 : 4;
  else if (up)
    s.state = 7, s.coast = 0.5;
  else if (s.state == 7 && s.coast > 0)
    s.coast -= dt;
  else
    s.state = 2;
}
}
