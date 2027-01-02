// Runs the whole plugin without the game: a made-up ViceHook (its script fiber, keys, natives and overlay) over a
// little world of vehicles, with VCPDFR's light bar stages beside it when asked. No window, no sound.
//   world.exe DIR   also writes the overlay's drawing at a few moments to DIR, for tools/draw_frames.py
#include "main.h"
#include "../src/audio.h"
#include "../src/config.h"
#include "../src/game.h"
#include "../src/hud.h"
#include "../src/input.h"
#include "../src/menu.h"
#include "../src/point.h"
#include "fakegame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <xinput.h>

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID);

namespace
{
int g_failed = 0, g_checks = 0;
#define CHECK(x) check((x), #x, __LINE__)
void check(bool ok, const char* what, int line)
{
  ++g_checks;
  if (!ok)
    ++g_failed, std::printf("  FAILED line %d: %s\n", line, what);
}

struct Car
{
  uint64_t model = 0;
  int cls = 0;
  bool police = false, alive = true;
  bool lights = false, muted = false, horn = true, left = false, right = false;
  float speed = 0, x = 0;
  int trailer = 0;
  bool alone = false, beams = false;
  int lamps = 0;           // the headlight switch: 0 automatic, 1 off
  int pattern = 1, sets = 0; // of the light bar, and how often it was set
  unsigned has = 0;        // bit n: it has pattern n
};
struct Lit // a light drawn in the world
{
  float x, y, z, range, power;
  int r, g, b;
};
std::vector<Lit> g_lights;
VhMouse g_mouse{};
bool g_mouseThere = false, g_headlightControl = false;
float g_lookX = 0, g_lookY = 0;
int g_held = 0; // the camera's controls, held back this frame
std::map<uint64_t, Car> g_cars; // by the handle's second half
uint64_t g_driving = 0;
bool g_routine = false; // the game's horn button and stick do in the car what they do in the game
bool g_stickUp = false;
std::vector<std::string> g_textures;
float g_camX = -6;
float g_camYaw = 0;
bool g_hornControl = false;
int g_hour = 12;
double g_now = 100;
VhPad g_pad{};
std::vector<std::string> g_log, g_notes;
std::vector<int> g_blocked;
uint32_t g_blockedAll = 0;
std::string g_drawn;
bool g_exitControl = false, g_rightMouse = false;
bool g_vcpdfr = false; // VCPDFR's light bar stages run too
bool g_vcpdfrLast = false; // and after all of VCLS's scripts
int g_vcpdfrStage = 0;
double g_vcpdfrSirenAt = -1, g_vcpdfrLastOn = -100, g_vcpdfrRelight = 0, g_vcpdfrNext = 0;
uint64_t g_vcpdfrCar = 0; // the one you drive or drove last
bool g_vcpdfrIn = false;
uint64_t g_look = 1; // the car whose light bar is watched
int g_litFrames = 0, g_darkFrames = 0, g_changes = 0, g_factoryFrames = 0; // as the finished frames show it
bool g_wasLit = false;

void* g_mainFiber = nullptr;
std::vector<void*> g_scripts; // fibers, in the order they were registered
void (*g_unload)() = nullptr;
KeyboardHandler g_keys = nullptr;

uint64_t g_id = 0, g_ret[16];
std::vector<uint64_t> g_args;
int g_unknown = 0;

Car* car(size_t arg)
{
  if (arg + 1 >= g_args.size() || g_args[arg] != 0xCA2)
    return nullptr;
  const auto it = g_cars.find(g_args[arg + 1]);
  return it == g_cars.end() ? nullptr : &it->second;
}

uint64_t cells(float a, float b)
{
  uint64_t c;
  float f[2] = {a, b};
  std::memcpy(&c, f, 8);
  return c;
}

// VCPDFR 0.9.6 as far as it works the light bar: the stages of its lightbar.cpp (lightbar_quick_off 0.4) and
// keepLightBar of its main.cpp.
void vcpdfrTick()
{
  if (!g_vcpdfr)
    return;
  if (g_vcpdfrIn && g_driving != g_vcpdfrCar)
  {
    g_vcpdfrIn = false;
    g_vcpdfrSirenAt = -1;
    Car& left = g_cars[g_vcpdfrCar];
    if (g_vcpdfrStage == 0)
      left.muted = false;
    if (g_now - g_vcpdfrLastOn < 5.0)
      g_vcpdfrRelight = g_now + 3.0;
  }
  if (g_driving && !g_vcpdfrIn)
  {
    Car& in = g_cars[g_driving];
    g_vcpdfrIn = true, g_vcpdfrCar = g_driving;
    g_vcpdfrStage = !in.lights ? 0 : in.muted ? 1 : 2;
    if (!in.lights)
      in.muted = true;
    g_vcpdfrLastOn = -100, g_vcpdfrRelight = 0;
    return;
  }
  if (!g_vcpdfrCar)
    return;
  Car& c = g_cars[g_vcpdfrCar];
  if (!g_driving)
  {
    if (g_now < g_vcpdfrRelight && g_now >= g_vcpdfrNext)
      g_vcpdfrNext = g_now + 0.3, c.lights = true, c.muted = true;
    return;
  }
  if (c.lights)
    g_vcpdfrLastOn = g_now;
  if (g_vcpdfrStage == 0 && c.lights)
    g_vcpdfrStage = 1, c.muted = true;
  else if (g_vcpdfrStage == 1 && !c.lights)
    g_vcpdfrStage = 2, c.lights = true, g_vcpdfrSirenAt = g_now + 0.4;
  else if (g_vcpdfrStage == 2 && !c.lights)
    g_vcpdfrStage = 0, c.muted = true, g_vcpdfrSirenAt = -1;
  else if (g_vcpdfrStage == 2 && g_vcpdfrSirenAt >= 0 && g_now >= g_vcpdfrSirenAt)
    g_vcpdfrSirenAt = -1, c.muted = false;
}

void watchFrom(uint64_t id)
{
  g_look = id;
  g_litFrames = g_darkFrames = g_changes = g_factoryFrames = 0;
  g_wasLit = g_cars[id].lights;
}

void frames(int n = 1)
{
  for (int i = 0; i < n; ++i)
  {
    g_now += 1.0 / 60;
    g_drawn.clear();
    g_blocked.clear();
    g_blockedAll = 0;
    g_lights.clear();
    g_held = 0;
    // VCLS.asi's first script, VCPDFR.asi's, then what VCLS registered once all were loaded.
    for (size_t k = 0; k < g_scripts.size(); ++k)
    {
      SwitchToFiber(g_scripts[k]);
      if (k == 0 && !g_vcpdfrLast)
        vcpdfrTick();
    }
    if (g_vcpdfrLast)
      vcpdfrTick();
    if (g_driving)
    {
      Car& d = g_cars[g_driving];
      fakegame::run(g_driving, &d.lights, d.muted, g_routine && g_hornControl, g_routine && g_stickUp, 1.0 / 60);
    }
    const Car& c = g_cars[g_look];
    ++(c.lights ? g_litFrames : g_darkFrames);
    g_changes += c.lights != g_wasLit;
    g_wasLit = c.lights;
    g_factoryFrames += c.lights && !c.muted;
  }
}

// The game's own siren button: its toggle runs between the scripts.
void sirenButton(int after = 2)
{
  Car& c = g_cars[g_driving];
  c.lights = !c.lights;
  frames(after);
}

// Getting out: the button, the lights go off while you still sit in it, then you're out.
void getOut(bool buttonRead = true)
{
  g_cars[g_driving].speed = 0;
  g_exitControl = buttonRead, frames(4), g_exitControl = false;
  frames(20);
  g_cars[g_driving].lights = false;
  frames(50);
  g_driving = 0;
  frames(2);
}

void key(int vk, bool down)
{
  g_keys(DWORD(vk), 1, 0, FALSE, FALSE, !down, !down);
}

void tap(int vk, int heldFrames = 3)
{
  key(vk, true);
  frames(heldFrames);
  key(vk, false);
  frames(2);
}

bool blocked(int vk)
{
  for (int b : g_blocked)
    if (b == vk)
      return true;
  return false;
}

bool drawn(const char* text)
{
  return g_drawn.find(std::string("\t") + text + "\n") != std::string::npos;
}

void shot(const char* dir, const char* name)
{
  if (!dir)
    return;
  if (FILE* f = std::fopen((std::string(dir) + "/" + name + ".txt").c_str(), "wb"))
  {
    std::fwrite(g_drawn.data(), 1, g_drawn.size(), f);
    std::fclose(f);
  }
}
}

namespace game
{
double testNow()
{
  return g_now;
}
bool testVcpdfr()
{
  return g_vcpdfr;
}
}
namespace input
{
bool testRightMouse()
{
  return g_rightMouse;
}
}

// ---- ViceHook ----
extern "C"
{
void scriptRegister(HMODULE, void (*m)())
{
  g_scripts.push_back(CreateFiber(1 << 20, [](LPVOID f) { reinterpret_cast<void (*)()>(f)(); }, reinterpret_cast<void*>(m)));
}
void scriptUnregister(HMODULE) {}
void scriptWait(DWORD) { SwitchToFiber(g_mainFiber); }
void keyboardHandlerRegister(KeyboardHandler h) { g_keys = h; }
void keyboardHandlerUnregister(KeyboardHandler) {}
void unloadHandlerRegister(HMODULE, void (*h)()) { g_unload = h; }
void blockGameKey(int vk) { g_blocked.push_back(vk); }
void blockGameInput(uint32_t what) { g_blockedAll |= what; }
BOOL getPadState(VhPad* p) { *p = g_pad; return TRUE; }
BOOL getMouseState(VhMouse* m)
{
  const uint32_t size = m->size;
  *m = g_mouseThere ? g_mouse : VhMouse{};
  m->size = size;
  return g_mouseThere && size == sizeof(VhMouse);
}
uint32_t getHookVersion() { return 0x000F00; }
uint32_t getGameVersion() { return 1794606036u; }
void logLine(const char* s) { g_log.push_back(s); }
void showNotification(const char* s) { g_notes.push_back(s); }
void drawRect(float x, float y, float w, float h, uint32_t c)
{
  char b[160];
  std::snprintf(b, sizeof(b), "rect\t%f\t%f\t%f\t%f\t%08X\n", x, y, w, h, c);
  g_drawn += b;
}
void drawPoly(const float* p, int n, uint32_t c)
{
  char b[64];
  std::snprintf(b, sizeof(b), "poly\t%08X", c);
  g_drawn += b;
  for (int i = 0; i < n * 2; ++i)
    std::snprintf(b, sizeof(b), "\t%f", p[i]), g_drawn += b;
  g_drawn += "\n";
}
void drawTextFont(const char* s, float x, float y, float size, uint32_t c, int align, int font)
{
  char b[200];
  std::snprintf(b, sizeof(b), "text\t%f\t%f\t%f\t%08X\t%d\t%d\t", x, y, size, c, align, font);
  g_drawn += b + std::string(s) + "\n";
}
void* getGameBase() { return fakegame::memory(); }
int createTexture(const char* path)
{
  if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
    return -1;
  g_textures.push_back(path);
  return int(g_textures.size()) - 1;
}
void preloadTextures(const int*, int) {}
void drawImage(int t, float x, float y, float w, float h, float opacity)
{
  char b[160];
  std::snprintf(b, sizeof(b), "image\t%f\t%f\t%f\t%f\t%f\t", x, y, w, h, opacity);
  g_drawn += b + (t >= 0 && size_t(t) < g_textures.size() ? g_textures[size_t(t)] : "?") + "\n";
}
float getTextWidth(const char* s, float size) { return float(std::strlen(s)) * size * 0.3f; }
void drawText(const char* s, float x, float y, float size, uint32_t c, int align) { drawTextFont(s, x, y, size, c, align, 0); }
BOOL nativeExists(uint64_t) { return TRUE; }
void nativeInit(uint64_t id) { g_id = id, g_args.clear(); }
void nativePush64(uint64_t c) { g_args.push_back(c); }
uint64_t* nativeCall()
{
  std::memset(g_ret, 0, sizeof(g_ret));
  Car* c = car(0);
  switch (g_id)
  {
  case 0x6471F11FF69D8A77ull: g_ret[0] = 1, g_ret[1] = 1; break;                        // PLAYER_PED_ID
  case 0xD1F0E9882BD42914ull: g_ret[0] = g_args[0] == 1 || c; break;                    // DOES_ENTITY_EXIST
  case 0x18AFB44582A4E077ull: g_ret[0] = c && !c->alive; break;                         // IS_ENTITY_DEAD
  case 0xE2DA35F466854298ull: g_ret[0] = g_driving != 0; break;                         // IS_PED_IN_ANY_VEHICLE
  case 0xE5D157829F6B52FEull: if (g_driving) g_ret[0] = 0xCA2, g_ret[1] = g_driving; break;
  case 0x8F49AC9944BF22DDull: if (g_driving && g_args[1] == g_driving) g_ret[0] = g_ret[1] = 1; break;
  case 0x6DEF2C9A2589560Cull: g_ret[0] = c ? c->model : 0; break;
  case 0xB9A1D69F41F0839Eull: g_ret[0] = c ? uint64_t(c->cls) : 0; break;
  case 0x1A222320871FDED3ull: g_ret[0] = c && c->police; break;
  case 0x2BD8340A7E0612F6ull: g_ret[0] = c && c->lights; break;
  case 0x1B9107B9A2DDFF65ull: if (c) c->lights = g_args[2] & 1; break;
  case 0xBF8DB1700AE93DC1ull: case 0x313396396BBC68B5ull: break;
  case 0xA8F21F3C1960BF50ull: if (c) c->muted = g_args[2] & 1; break;
  case 0xF7A6B2F189297C3Eull: if (c) c->horn = g_args[2] & 1; break;
  case 0x1561A233A564614Aull: if (c) (g_args[2] == 1 ? c->left : c->right) = g_args[3] & 1; break;
  case 0x613CF8BE307985DCull:
    if (c && c->trailer)
    {
      uint64_t* out = reinterpret_cast<uint64_t*>(g_args[2]);
      out[0] = 0xCA2, out[1] = uint64_t(c->trailer);
      g_ret[0] = 1;
    }
    break;
  case 0x6A8DA5B50C5DE432ull:
    g_ret[0] = (g_hornControl && uint32_t(g_args[1]) == 0x63A0D258u) || (g_exitControl && uint32_t(g_args[1]) == 0xFEFAB9B4u) ||
               (g_headlightControl && uint32_t(g_args[1]) == 0xF1301666u);
    break;
  case 0x5ACC207E04945AEFull: if (c) std::memcpy(g_ret, &c->speed, 4); break;
  case 0x6C660BB25792A0F9ull: g_ret[0] = cells(0, c ? c->x : 0); break;
  case 0xF467A691A6ACDFDFull: g_ret[0] = cells(0, g_camX); break;
  case 0xA7D6A859FDAD2D4Aull: g_ret[0] = 0, g_ret[1] = cells(g_camYaw, 0); break;
  case 0xC32047AEEAF9E21Bull: g_ret[0] = c && c->lights && !c->muted; break;            // IS_VEHICLE_SIREN_AUDIO_ON
  case 0x4691430DE010F97Cull: if (c) c->alone = g_args[2] & 1; break;                   // SET_SIREN_WITH_NO_DRIVER
  case 0x9408EC238C9C66B2ull: if (c) c->beams = g_args[2] & 1; break;                   // SET_VEHICLE_FULLBEAM
  case 0x3D4E6E6637D30DF7ull: g_ret[0] = uint64_t(g_hour); break;
  case 0x4F5D183C846CFE99ull: if (c) c->lamps = int(g_args[2]); break;                  // the headlight switch
  case 0x23E82748BCEE97B8ull: if (c) c->pattern = int(g_args[2]), ++c->sets, c->lights = c->pattern != 0; break;
  case 0xFC9D0AD97D30A03Cull:
    for (int n = 1; n <= 4; ++n)
    {
      const uint32_t ids[] = {0, 0x4033CB99u, 0xD3E033B7u, 0x30A142F2u, 0x4B149EA1u};
      g_ret[0] |= c && uint32_t(g_args[2]) == ids[n] && (c->has >> n & 1);
    }
    break;
  case 0x2FAB58182347222Aull:                                                           // GET_MODEL_DIMENSIONS
  {
    const float lo[] = {-1.f, -2.6f, -0.6f}, hi[] = {1.f, 2.4f, 1.f};
    std::memcpy(reinterpret_cast<void*>(g_args[1]), lo, 12), std::memcpy(reinterpret_cast<void*>(g_args[2]), hi, 12);
    break;
  }
  case 0x4F1ED7B7E7660CD7ull: g_ret[0] = g_args[2], g_ret[1] = g_args[3]; break;        // GET_OFFSET_FROM_ENTITY...
  case 0xF206D80B2D261FB3ull:                                                           // DRAW_LIGHT_WITH_RANGE
  {
    Lit l;
    std::memcpy(&l.x, &g_args[0], 8), std::memcpy(&l.z, &g_args[1], 4);
    l.r = int(g_args[2]), l.g = int(g_args[3]), l.b = int(g_args[4]);
    std::memcpy(&l.range, &g_args[5], 4), std::memcpy(&l.power, &g_args[6], 4);
    g_lights.push_back(l);
    break;
  }
  case 0xACD84A9C13C36472ull:                                                           // GET_CONTROL_NORMAL
    std::memcpy(g_ret, uint32_t(g_args[1]) == 0xA987235Fu ? &g_lookX : &g_lookY, 4);
    break;
  case 0xF863094301664992ull: ++g_held; break;                                          // DISABLE_CONTROL_ACTION
  default: ++g_unknown, std::printf("  native %016llX isn't in the made-up game\n", static_cast<unsigned long long>(g_id));
  }
  return g_ret;
}
}

// ---- The game's own siren ----
bool lamp(const char* picture)
{
  return g_drawn.find(std::string("\\") + picture + "\n") != std::string::npos;
}

// Luxart's panel with everything off, and with just the lights on.
bool panelOff() { return lamp("slide_off.png") && lamp("siren_off.png"); }
// A tone's name on the tag over the panel, by itself or with others ("AIR HORN + YELP").
bool sounds(const char* tone)
{
  for (size_t at = 0, end; (end = g_drawn.find('\n', at)) != std::string::npos; at = end + 1)
  {
    const std::string line = g_drawn.substr(at, end - at);
    const std::string words = " + " + line.substr(line.rfind('\t') + 1) + " + ";
    if (words.find(std::string(" + ") + tone + " + ") != std::string::npos)
      return true;
  }
  return false;
}
bool panelLocked() { return lamp("lock_on.png"); }
bool panelStandby() { return lamp("slide_on.png") && lamp("siren_off.png"); }

// The settings a panel starts with, but the big one, which has every key.
config::Panel fullPanel()
{
  config::Panel p;
  p.style = 0;
  return p;
}

void gameSirens(const char* dir)
{
  std::printf("the game's own sirens\n");
  Car& police = g_cars[1];
  fakegame::Siren& siren = fakegame::sirens[1];
  g_vcpdfr = false, g_hour = 12, g_routine = true;
  g_driving = 0, frames(60 * 5);
  police = Car{0x1111, 0, true};
  g_driving = 1, frames(40);
  config::settings().panel = fullPanel();
  config::settings().panel.style = 1;
  CHECK(config::settings().sound.source == config::Source::Synth);
  config::ini().set("game.police", "horn", "gamehorn"), config::ini().set("custom.police", "horn", "gamehorn"); // policeHorn() has the usual one
  tap(VK_OEM_5);
  CHECK(drawn("Sirens") && drawn("‹  Real siren box  ›"));
  tap(VK_RIGHT);
  CHECK(drawn("‹  The game's own  ›") && config::settings().sound.source == config::Source::Game);
  shot(dir, "8-menu-game");
  tap(VK_BACK), frames(5);
  CHECK(police.muted && siren.state == 0 && lamp("background.png") && lamp("day\\siren_off.png") && lamp("day\\slide_off.png"));
  fakegame::forced = fakegame::taps = 0;

  tap('K'), frames(10);
  CHECK(police.lights && police.muted && siren.state == 0 && lamp("slide_on.png") && fakegame::untouched());
  tap(VK_LMENU), frames(5);
  CHECK(!police.muted && siren.state == 2 && drawn("WAIL") && lamp("siren_on.png") && fakegame::untouched());
  shot(dir, "9-panel-siren");
  tap('R'), frames(3);
  CHECK(siren.state == 4 && drawn("TONE 2"));
  tap('R'), frames(12);
  CHECK(siren.state == 3 && drawn("TONE 3"));
  frames(120);
  CHECK(siren.state == 3 && police.lights);
  tap('R'), frames(3);
  CHECK(siren.state == 2 && drawn("WAIL") && fakegame::untouched());
  // As fast as a finger goes: never taken for a tap of the game's button, which would switch the lights off.
  watchFrom(1);
  for (int i = 0; i < 40; ++i)
    tap('R', 1 + i % 3);
  for (int i = 0; i < 30; ++i)
    tap('1' + i % 3, 1);
  frames(40);
  CHECK(g_changes == 0 && fakegame::taps == 0 && fakegame::forced == 0 && siren.state != 0);

  // The horn over it, and the siren again after.
  tap('2'), frames(5);
  if (!drawn("TONE 2"))
    tap('2'), frames(5);
  CHECK(siren.state == 4);
  key('E', true), frames(10);
  CHECK(siren.horn && siren.state == 0 && lamp("horn_on.png") && drawn("HORN"));
  key('E', false), frames(8);
  CHECK(!siren.horn && siren.state == 4 && lamp("horn_off.png"));
  config::settings().rules.hornCutsSiren = false;
  key('E', true), frames(10);
  CHECK(siren.horn && siren.state == 4);
  key('E', false), frames(8);
  config::settings().rules.hornCutsSiren = true;

  // A tap of the game's own button while VCLS holds it: "off", as ever.
  g_hornControl = true, frames(5), g_hornControl = false, frames(10);
  CHECK(!police.lights && siren.state == 0 && fakegame::untouched());
  // The first tone holds nothing: the game answers its button itself. Held: its second tone; let go: the first.
  tap('K'), tap(VK_LMENU), frames(10);
  g_hornControl = true, frames(60);
  CHECK(siren.state == 4);
  g_hornControl = false, frames(5);
  CHECK(siren.state == 2 && police.lights);
  g_hornControl = true, frames(5), g_hornControl = false, frames(10);
  CHECK(!police.lights && drawn("OFF") == false && lamp("slide_off.png"));

  // The manual siren, with the lights on: it runs down when let go.
  tap('K'), frames(10);
  key('R', true), frames(20);
  CHECK(siren.state == 7 && lamp("siren_on.png") && drawn("MANUAL"));
  key('R', false), frames(5);
  CHECK(siren.state == 7 && !police.muted);
  frames(60);
  CHECK(siren.state == 0 && police.muted && police.lights && fakegame::untouched());
  // With the horn held too: the third tone.
  key('R', true), frames(5), key('E', true), frames(20);
  CHECK(siren.state == 3);
  key('E', false), frames(3), key('R', false), frames(60);
  CHECK(siren.state == 0 && police.muted);
  // With the lights off they are lent to it.
  tap('K'), frames(60);
  watchFrom(1);
  key('R', true), frames(30);
  CHECK(police.lights && siren.state == 7 && lamp("slide_off.png"));
  key('R', false), frames(90);
  CHECK(!police.lights && siren.state == 0 && g_changes == 2 && fakegame::forced == 0 && fakegame::untouched());
  // The lights switched on, and off, while it is held.
  key('R', true), frames(20), tap('K'), frames(10), key('R', false), frames(90);
  CHECK(police.lights && police.muted);
  key('R', true), frames(20), tap('K'), frames(10);
  CHECK(police.lights && siren.state == 7);
  key('R', false), frames(90);
  CHECK(!police.lights && fakegame::untouched());
  // The horn needs no lights.
  key('E', true), frames(5);
  CHECK(siren.horn && !police.lights);
  key('E', false), frames(5);

  // Locked in the middle of it.
  tap('K'), tap(VK_LMENU), tap('R'), frames(10), key('E', true), frames(5), tap('P');
  CHECK(!siren.horn && siren.state == 4 && lamp("lock_on.png"));
  key('E', false), tap('P'), frames(5);

  std::printf("takedown lights\n");
  tap(VK_OEM_1), frames(3);
  CHECK(police.beams && lamp("tkd_on.png") && blocked(VK_OEM_1));
  tap(VK_OEM_1), frames(3);
  CHECK(!police.beams && lamp("tkd_off.png"));
  tap(VK_OEM_1);

  // Out with the second tone on: nothing of the game's code stays changed, and the siren goes on by itself.
  std::printf("out with the game's siren on\n");
  const int taps = fakegame::taps;
  getOut();
  CHECK(fakegame::untouched() && !police.beams);
  frames(60 * 5);
  CHECK(police.lights && !police.muted && police.alone);
  g_driving = 1, frames(40);
  CHECK(police.lights && !police.alone && siren.state == 4 && fakegame::taps == taps);
  tap(VK_LMENU), frames(60), getOut(), frames(60 * 5);
  CHECK(police.lights && police.muted && !police.alone);
  g_driving = 1, frames(40), tap('K'), frames(60);
  // Out while the manual siren had the lights: off.
  key('R', true), frames(20);
  g_driving = 0, frames(3), key('R', false), frames(60 * 5);
  CHECK(!police.lights && fakegame::untouched());

  // The plain car from before has no siren of the game's.
  g_driving = 2, frames(40);
  tap('K'), tap(VK_LMENU), frames(20);
  CHECK(g_cars[2].lights && g_cars[2].muted && drawn("WAIL") && !drawn("TONE 2"));
  tap('R'), frames(5);
  CHECK(drawn("YELP") && fakegame::is(0x38222AD, "\x0F\x94\xC2\x20\xC2", 5)); // the game's tones aren't asked for
  // Its kit comes: the game's from then on.
  fakegame::sirens[2].there = true, frames(90);
  CHECK(!g_cars[2].muted && fakegame::sirens[2].state == 2 && drawn("WAIL"));
  tap('K'), frames(30);
  fakegame::sirens[2].there = false;
  g_driving = 1, frames(40);
  CHECK(!police.lights && fakegame::forced == 0 && !fakegame::torn);
}

void writeWave(const char* path, double hz)
{
  FILE* f = std::fopen(path, "wb");
  if (!f)
    return;
  auto u = [&](uint32_t v, size_t n) { std::fwrite(&v, 1, n, f); };
  const uint32_t frames = 4800;
  std::fwrite("RIFF", 1, 4, f), u(36 + frames * 2, 4), std::fwrite("WAVEfmt ", 1, 8, f);
  u(16, 4), u(1, 2), u(1, 2), u(48000, 4), u(96000, 4), u(2, 2), u(16, 2), std::fwrite("data", 1, 4, f), u(frames * 2, 4);
  for (uint32_t i = 0; i < frames; ++i)
    u(uint32_t(int32_t(12000 * std::sin(6.2831853 * hz * i / 48000))) & 0xFFFF, 2);
  std::fclose(f);
}

void yourFiles(const char* dir)
{
  std::printf("sirens of your own\n");
  Car& police = g_cars[1];
  fakegame::Siren& siren = fakegame::sirens[1];
  CHECK(GetFileAttributesA("build/vcls/sirens/Put your siren files here.txt") != INVALID_FILE_ATTRIBUTES);
  tap('K'), tap(VK_LMENU), frames(5);
  tap(VK_OEM_5), tap(VK_RIGHT);
  CHECK(drawn("‹  My sound files  ›") && drawn("none found"));
  CHECK(siren.state == 2 && drawn("WAIL")); // none there: the game's own goes on
  shot(dir, "10-menu-files");
  writeWave("build/vcls/sirens/01 Phaser.wav", 700), writeWave("build/vcls/sirens/02 Hyper yelp.wav", 900);
  tap(VK_DOWN), tap(VK_RETURN), frames(3);
  CHECK(drawn("2 found") && drawn("PHASER") && police.muted && siren.state == 0 && police.lights);
  tap(VK_BACK), tap('R'), frames(5);
  CHECK(drawn("HYPER YELP") && siren.state == 0 && fakegame::untouched());
  shot(dir, "11-panel-files");
  // What there is no file for is the game's: its horn, and its manual siren.
  key('E', true), frames(5);
  CHECK(siren.horn && police.muted);
  key('E', false), tap(VK_LMENU), frames(5);
  key('R', true), frames(10);
  CHECK(siren.state == 7 && !police.muted);
  key('R', false), frames(60);
  CHECK(siren.state == 0 && police.muted);
  tap('Z'), frames(3);
  CHECK(drawn("HYPER YELP") && lamp("siren_on.png"));
  tap('Z');
  DeleteFileA("build/vcls/sirens/01 Phaser.wav"), DeleteFileA("build/vcls/sirens/02 Hyper yelp.wav");
  tap(VK_OEM_5), tap(VK_DOWN), tap(VK_RETURN), frames(3);
  CHECK(drawn("none found"));
  tap(VK_UP), tap(VK_LEFT);
  CHECK(config::settings().sound.source == config::Source::Game);

  std::printf("the panel's page\n");
  for (int i = 0; i < 10; ++i)
    tap(VK_DOWN);
  tap(VK_RETURN);
  CHECK(drawn("Look") && drawn("Luxart") && drawn("Bottom right"));
  tap(VK_DOWN), tap(VK_DOWN), tap(VK_DOWN), tap(VK_RIGHT);
  CHECK(drawn("‹  Left, as in FiveM  ›") && hud::place() == hud::AsInFiveM);
  tap(VK_DOWN), tap(VK_DOWN), tap(VK_RIGHT);
  CHECK(hud::place() == hud::AsInFiveM && config::settings().panel.scale > 1.01f);
  tap(VK_LEFT);
  shot(dir, "12-panel-left");
  tap(VK_UP), tap(VK_UP), tap(VK_LEFT);
  CHECK(hud::place() == hud::BottomRight);
  tap(VK_BACK), tap(VK_BACK), tap('K'), frames(30);
  g_hour = 23, frames(90), tap('K'), tap(VK_LMENU), tap(VK_OEM_MINUS), frames(10);
  CHECK(lamp("night\\siren_on.png") && !lamp("day\\siren_on.png"));
  shot(dir, "13-panel-night");
  tap(VK_OEM_MINUS), tap('K'), frames(30);
}

// ---- The control head ----
bool shown(const char* name)
{
  return lamp((std::string("small\\") + name + ".png").c_str());
}

// The keys that are lit, in the order they are on the head.
std::string keysLit()
{
  std::string s;
  for (const char* k : {"standby", "rad", "hf", "wail", "yelp", "t3", "man", "horn", "takedown", "alley1", "alley2", "tdflash", "scene",
                        "tracer1", "tracer2", "inner", "tail", "override", "left", "right", "flash"})
    if (shown(k))
      s += (s.empty() ? "" : " ") + std::string(k);
  return s;
}

// How many of a picture there are, and where the first is.
int count(const std::string& name, float* x = nullptr)
{
  int n = 0;
  std::istringstream lines(g_drawn);
  for (std::string l; std::getline(lines, l);)
    if (l.size() > name.size() && l.compare(l.size() - name.size(), name.size(), name) == 0 && l.compare(0, 5, "image") == 0)
      if (++n == 1 && x)
        *x = std::strtof(l.c_str() + 6, nullptr);
  return n;
}

// The horn a police car comes with: a police siren's air horn, made by VCLS, over the game's siren.
void policeHorn(const char* dir)
{
  std::printf("the police air horn\n");
  Car& police = g_cars[1];
  fakegame::Siren& siren = fakegame::sirens[1];
  config::settings().panel = fullPanel(), config::settings().panel.style = 1;
  config::ini().removeSection("game.police"), config::ini().removeSection("custom.police");
  // The sirens gone round once in the menu: every vehicle's tones are chosen again.
  tap(VK_OEM_5), tap(VK_RIGHT), tap(VK_RIGHT), tap(VK_RIGHT);
  CHECK(drawn("‹  The game's own  ›"));
  for (int i = 0; i < 5; ++i)
    tap(VK_DOWN);
  CHECK(drawn("Air horn") && drawn("‹  Air horn  ›"));
  tap(VK_BACK), frames(160); // (the tag says which flash pattern first)
  fakegame::forced = fakegame::taps = 0;
  auto air = [&] { return drawn("AIR HORN") && !siren.horn; };

  // Everything off: just the horn, and the lights stay off.
  key('E', true), frames(4);
  CHECK(air() && !police.lights && police.muted && siren.state == 0);
  key('E', false), frames(3);
  CHECK(!drawn("AIR HORN") && !police.lights);
  // Over each tone: the siren is cut for as long, and the same one is back at once.
  tap('K'), tap(VK_LMENU), frames(20);
  for (const int want : {2, 4, 3})
  {
    CHECK(siren.state == want);
    int both = 0;
    key('E', true), frames(2);
    for (int i = 0; i < 90; ++i)
      frames(1), both += siren.state != 0 || !air() || !police.lights;
    if (want == 2)
      shot(dir, "22-police-horn");
    key('E', false), frames(10);
    CHECK(both == 0 && siren.state == want && !police.muted && police.lights);
    tap('R'), frames(15);
  }
  // As fast as a finger goes.
  for (int i = 0; i < 30; ++i)
    tap('E', 1 + i % 4);
  frames(30);
  CHECK(siren.state == 2 && police.lights && fakegame::taps == 0 && fakegame::forced == 0);

  // The game's button, on the pad. Held it is the horn, with the first tone and with one VCLS holds that button for;
  // let go at any time after, the siren goes on.
  for (const int want : {2, 4})
    for (const int held : {17, 22, 29, 35, 120})
    {
      CHECK(siren.state == want);
      g_hornControl = true, frames(held);
      CHECK(air() && siren.state == 0 && police.lights);
      g_hornControl = false, frames(20);
      CHECK(!drawn("AIR HORN") && siren.state == want && police.lights);
      if (held == 120)
        tap('R'), frames(15);
    }
  CHECK(!police.horn && fakegame::taps == 0 && fakegame::forced == 0);
  // Tapped, it is the siren switch and no horn.
  tap('1'), frames(20);
  int heard = 0;
  g_hornControl = true;
  for (int i = 0; i < 20; ++i)
    g_hornControl = i < 6, frames(1), heard += drawn("AIR HORN");
  CHECK(heard == 0 && !police.lights && siren.state == 0);
  // Held with the lights off, they stay off.
  g_hornControl = true, frames(60);
  CHECK(air() && !police.lights);
  g_hornControl = false, frames(20);
  CHECK(!police.lights && fakegame::atRest());
  // Out of the car, all is as the game had it.
  g_driving = 0, frames(40);
  CHECK(police.horn && fakegame::untouched() && !fakegame::torn);
  g_driving = 1, frames(40);
  config::ini().set("game.police", "horn", "gamehorn"), config::ini().set("custom.police", "horn", "gamehorn");
  tap(VK_OEM_5), tap(VK_RIGHT), tap(VK_RIGHT), tap(VK_RIGHT), tap(VK_BACK), frames(10);
  config::settings().panel = fullPanel();
}

void controlHead(const char* dir)
{
  std::printf("the control head\n");
  Car& police = g_cars[1];
  g_hour = 12, g_routine = true;
  config::settings().panel = fullPanel();
  frames(90);
  CHECK(!police.lights && shown("day") && shown("logo") && !shown("night") && keysLit() == "" && count("lamp.png") == 0);
  float off = 0, middle = 0, right = 0;
  CHECK(count("lever.png", &off) == 1);
  shot(dir, "14-head-off");

  tap('K'), frames(30);
  CHECK(keysLit() == "standby" && count("lamp.png") == 3 && count("lever.png", &middle) == 1 && middle > off + 0.02f);
  key(VK_LMENU, true), frames(3), key(VK_LMENU, false); // Alt works as it is let go
  float was = middle;
  int steps = 0, back = 0;
  for (int i = 0; i < 20; ++i)
  {
    float x = 0;
    frames(1), count("lever.png", &x);
    steps += x > was, back += x < was, was = x;
  }
  frames(10);
  CHECK(keysLit() == "wail" && count("lamp.png") == 4 && count("lever.png", &right) == 1 && right > middle + 0.01f);
  CHECK(steps >= 5 && steps <= 9 && back == 0); // not all at once
  shot(dir, "15-head-siren");
  tap('R'), frames(10);
  CHECK(keysLit() == "yelp" && drawn("TONE 2"));
  tap('R'), frames(10);
  CHECK(keysLit() == "t3" && drawn("TONE 3"));
  key('E', true), frames(10);
  CHECK(keysLit() == "t3 horn" && drawn("HORN"));
  key('E', false), tap(VK_LMENU), frames(30);
  CHECK(keysLit() == "standby");
  key('R', true), frames(20);
  CHECK(keysLit() == "man" && count("lamp.png") == 3);
  key('E', true), frames(5);
  CHECK(keysLit() == "man horn");
  key('E', false), key('R', false), frames(90);
  tap(VK_OEM_1), tap('P'), frames(3);
  CHECK(keysLit() == "standby takedown" && drawn("LOCKED"));
  config::settings().panel.toneName = false, frames(1);
  CHECK(drawn("LOCKED")); // the head has no lamp for it
  tap('P'), frames(3);
  CHECK(!drawn("LOCKED"));
  config::settings().panel.toneName = true;
  tap(VK_OEM_1);

  // The arrow lamps: one more at a time, the way you signal, then all of them and the arrow.
  for (const bool toLeft : {true, false})
  {
    tap(toLeft ? VK_OEM_MINUS : VK_OEM_PLUS);
    int most = 0, ends = 0, wrong = 0;
    for (int i = 0; i < 60; ++i)
    {
      frames(1);
      const int n = count("\\dot.png");
      most = std::max(most, n), ends += count(toLeft ? "end1.png" : "end2.png"), wrong += count(toLeft ? "end2.png" : "end1.png");
      wrong += count("end1.png") + count("end2.png") > 0 && n != 6;
    }
    CHECK(keysLit() == (toLeft ? "standby left" : "standby right") && most == 6 && ends > 10 && ends < 40 && wrong == 0);
    if (toLeft)
      shot(dir, "16-head-left");
    tap(toLeft ? VK_OEM_MINUS : VK_OEM_PLUS), frames(3);
    CHECK(keysLit() == "standby" && count("\\dot.png") == 0);
  }
  key(VK_BACK, true), frames(60), key(VK_BACK, false);
  int both = 0, one = 0;
  for (int i = 0; i < 48; ++i)
    frames(1), both += count("end1.png") && count("end2.png") && count("\\dot.png") == 6, one += count("end1.png") != count("end2.png");
  CHECK(keysLit() == "standby flash" && both > 15 && both < 33 && one == 0);
  key(VK_BACK, true), frames(60), key(VK_BACK, false), frames(3);
  CHECK(keysLit() == "standby");

  // What sounds, under the head: over it is VCPDFR's radar.
  tap(VK_LMENU), frames(5);
  float under = 0;
  std::istringstream lines(g_drawn);
  for (std::string l; std::getline(lines, l);)
    if (l.size() > 5 && l.compare(0, 4, "text") == 0 && l.compare(l.size() - 4, 4, "WAIL") == 0)
      std::sscanf(l.c_str(), "text\t%*f\t%f", &under);
  CHECK(under > 0.955f && under < 0.99f);
  g_hour = 23, frames(90);
  CHECK(shown("night") && !shown("day") && keysLit() == "wail");
  shot(dir, "17-head-night");
  g_hour = 12, frames(90);

  // Twice as large: the larger pictures.
  config::settings().panel.scale = 2, frames(2);
  CHECK(lamp("big\\day.png") && lamp("big\\wail.png") && !shown("wail"));
  config::settings().panel.scale = 1;
  // Put somewhere for a flat panel, it stays on the screen.
  config::settings().panel.y = 0.1f, config::settings().panel.x = 0.05f, frames(1);
  float x = -1;
  CHECK(count("day.png", &x) == 1 && x >= 0.f && g_drawn.find("\t-0.") == std::string::npos);
  config::settings().panel = fullPanel();

  // VCLS's own tones: the key with the name, else the third.
  tap(VK_OEM_5), tap(VK_LEFT), tap(VK_BACK), frames(5);
  CHECK(config::settings().sound.source == config::Source::Synth && keysLit() == "wail" && drawn("WAIL"));
  tap('R'), frames(3);
  CHECK(keysLit() == "yelp" && drawn("YELP"));
  tap('R'), frames(3);
  CHECK(keysLit() == "t3" && drawn("PIERCE"));
  tap('Z'), frames(3);
  CHECK(keysLit() == "yelp t3" && drawn("PIERCE + YELP")); // the second siren's key too
  tap('Z'), tap(VK_OEM_5), tap(VK_RIGHT), tap(VK_BACK), frames(5);
  CHECK(config::settings().sound.source == config::Source::Game);
  tap('K'), frames(30);
  CHECK(!police.lights && keysLit() == "");
}

// Another mod changes the same code: VCLS lets go of it, says so, and the first tone goes on. Last: it is for good.
void meddled()
{
  std::printf("another mod in the game's siren code\n");
  Car& police = g_cars[1];
  std::memcpy(fakegame::memory() + 0x3822593, "\x90\x90\x90", 3);
  tap('K'), tap(VK_LMENU), frames(5), tap('R'), frames(20);
  CHECK(police.lights && !police.muted && !g_notes.empty() && g_notes.back().find("another mod") != std::string::npos);
  CHECK(std::memcmp(fakegame::memory() + 0x3822593, "\x90\x90\x90", 3) == 0); // not VCLS's to repair
  std::memcpy(fakegame::memory() + 0x3822593, "\x41\x89\xC0", 3);
  CHECK(fakegame::untouched());
  tap('R'), tap('R'), frames(20);
  CHECK(fakegame::untouched() && !police.muted);
  tap('K'), frames(30);
}

// ---- The keys pressed on the panel ----
using control::Fn;
hud::Shown pointer()
{
  hud::Shown s;
  point::show(&s);
  return s;
}

void aim(Fn f)
{
  for (const hud::Area& a : hud::areas())
    if (a.fn == f)
      g_mouse.x = a.x + a.w * 0.5f, g_mouse.y = a.y + a.h * 0.5f;
  frames(4);
}

void click(Fn f, int heldFrames = 3)
{
  aim(f);
  g_mouse.buttons = 1, frames(heldFrames);
  g_mouse.buttons = 0, frames(2);
}

int whites()
{
  return int(std::count_if(g_lights.begin(), g_lights.end(), [](const Lit& l) { return l.r > 200 && l.g > 200 && l.b > 200; }));
}

void panelKeys(const char* dir)
{
  std::printf("the panel's keys, pressed\n");
  Car& police = g_cars[1];
  fakegame::Siren& siren = fakegame::sirens[1];
  police.has = 1u << 1 | 1u << 2 | 1u << 4;
  config::settings().panel = fullPanel();
  CHECK(!police.lights && keysLit() == "" && !point::on() && g_held == 0 && !(g_blockedAll & VH_BLOCK_MOUSE));

  // Its key: a tap shows the pointer, held it is there for that long.
  tap('J');
  CHECK(point::on() && (g_blockedAll & VH_BLOCK_MOUSE) && blocked(VK_UP) && blocked(VK_RETURN) && !blocked('W') && g_held == 2);
  CHECK(pointer().over == Fn::Standby && drawn("STAND BY: LIGHTS, NO SIREN"));
  tap('J');
  CHECK(!point::on() && !(g_blockedAll & VH_BLOCK_MOUSE) && g_held == 0);
  key('J', true), frames(40);
  CHECK(point::on());
  key('J', false), frames(2);
  CHECK(!point::on());

  // The arrow keys go from key to key, Enter presses.
  tap('J');
  const Fn across[] = {Fn::Radio, Fn::HandsFree, Fn::Wail, Fn::Yelp, Fn::T3, Fn::Manual, Fn::Horn};
  for (Fn f : across)
  {
    tap(VK_RIGHT);
    CHECK(pointer().over == f);
  }
  tap(VK_RIGHT);
  CHECK(pointer().over == Fn::Horn);
  const Fn downward[] = {Fn::Scene, Fn::Override, Fn::Hazard};
  for (Fn f : downward)
  {
    tap(VK_DOWN);
    CHECK(pointer().over == f);
  }
  tap(VK_LEFT), tap(VK_LEFT);
  CHECK(pointer().over == Fn::Left);
  // Every key can be got to with the arrows.
  {
    std::vector<Fn> got{pointer().over};
    const int ways[] = {VK_UP, VK_LEFT, VK_DOWN, VK_RIGHT};
    unsigned dice = 7;
    for (int i = 0; i < 700; ++i)
    {
      dice = dice * 1103515245u + 12345u;
      tap(ways[dice >> 16 & 3], 1);
      if (std::find(got.begin(), got.end(), pointer().over) == got.end())
        got.push_back(pointer().over);
    }
    CHECK(got.size() == hud::areas().size());
  }
  {
    const int ways[] = {VK_UP, VK_LEFT, VK_DOWN, VK_RIGHT};
    unsigned dice = 7;
    for (int i = 0; i < 2000 && pointer().over != Fn::Standby; ++i)
      dice = dice * 1103515245u + 12345u, tap(ways[dice >> 16 & 3], 1);
    CHECK(pointer().over == Fn::Standby);
  }
  CHECK(!police.lights);
  tap(VK_RETURN), frames(30);
  CHECK(police.lights && keysLit() == "standby");
  tap(VK_RETURN), frames(5);
  CHECK(police.lights && keysLit() == "standby"); // pressed again it stays

  // The mouse with its cursor held in the middle, as while it turns the camera: the pointer goes by the camera's controls.
  g_mouseThere = true, g_mouse = VhMouse{}, g_mouse.x = g_mouse.y = 0.5f, g_mouse.inside = TRUE, frames(3);
  const float from = pointer().pointerX, level = pointer().pointerY;
  g_lookX = 0.5f, frames(10), g_lookX = 0, frames(2);
  CHECK(pointer().pointerX > from + 0.02f && std::fabs(pointer().pointerY - level) < 1e-5f);
  g_lookX = g_lookY = 1, frames(200), g_lookX = g_lookY = 0, frames(2); // it doesn't leave the panel
  CHECK(pointer().pointerX < 0.99f && pointer().pointerY < 0.96f && pointer().pointerX > 0.95f);
  g_lookX = g_lookY = -1, frames(200), g_lookX = g_lookY = 0, frames(2);
  CHECK(pointer().pointerX > 0.70f && pointer().pointerY > 0.74f);
  g_pad.thumbRX = 32767, frames(10), g_pad.thumbRX = 0; // the right stick, should the control say nothing
  CHECK(pointer().pointerX > 0.75f);

  // Held by being put back all the time, it is seen on its way now and then: that is no cursor let go.
  const float there = pointer().pointerX;
  for (int i = 0; i < 40; ++i)
    g_mouse.x = i % 3 ? 0.5f : 0.75f, frames(1);
  CHECK(pointer().pointerX == there);
  g_mouse.x = 0.5f, frames(2);

  // Its cursor let go: the pointer is where that is.
  aim(Fn::Yelp);
  CHECK(pointer().over == Fn::Yelp && std::fabs(pointer().pointerX - g_mouse.x) < 1e-4f && drawn("SIREN: SECOND TONE"));
  shot(dir, "18-head-pointer");
  click(Fn::Yelp), frames(20);
  CHECK(siren.state == 4 && keysLit() == "yelp");
  click(Fn::T3), frames(30);
  CHECK(siren.state == 3 && keysLit() == "t3");
  click(Fn::Wail), frames(20);
  CHECK(siren.state == 2 && keysLit() == "wail");
  click(Fn::Wail), frames(20);
  CHECK(siren.state == 0 && keysLit() == "standby" && police.lights);

  // Held ones, over a siren.
  click(Fn::Wail), aim(Fn::Manual);
  g_mouse.buttons = 1, frames(20);
  CHECK(siren.state == 7 && keysLit() == "wail man");
  g_mouse.buttons = 0, frames(60 * 9);
  CHECK(siren.state == 2 && keysLit() == "wail");
  aim(Fn::Horn), g_mouse.buttons = 1, frames(20);
  CHECK(siren.horn && keysLit() == "wail horn");
  g_mouse.buttons = 0, frames(10);
  CHECK(!siren.horn && siren.state == 2);

  // The lever: a click, pulled along, the wheel.
  click(Fn::Off), frames(40);
  CHECK(!police.lights && siren.state == 0 && keysLit() == "");
  aim(Fn::Off), g_mouse.buttons = 1, frames(3);
  aim(Fn::Lights), frames(20);
  CHECK(police.lights && siren.state == 0);
  aim(Fn::LightsSiren), frames(20);
  CHECK(police.lights && siren.state == 2 && count("lamp.png") == 4);
  aim(Fn::Off), frames(40);
  CHECK(!police.lights && siren.state == 0);
  g_mouse.buttons = 0, frames(2);
  for (const int want : {1, 2, 2, 1, 0, 0})
  {
    static int turn = 0;
    g_mouse.wheel += ++turn <= 3 ? 120 : -120, frames(40);
    CHECK(police.lights == (want > 0) && (siren.state != 0) == (want == 2));
  }
  // WAIL with the lights off: they come on for it.
  click(Fn::Wail), frames(40);
  CHECK(police.lights && siren.state == 2);
  click(Fn::Lights), frames(20);
  CHECK(police.lights && siren.state == 0);

  // Work lights: white, beside the car.
  click(Fn::AlleyLeft);
  CHECK(keysLit() == "standby alley1" && whites() == 2 && g_lights.size() == 2);
  for (const Lit& l : g_lights)
    CHECK(l.x < -3.f && l.range > 10 && l.power > 1);
  click(Fn::AlleyRight);
  CHECK(whites() == 4 && std::count_if(g_lights.begin(), g_lights.end(), [](const Lit& l) { return l.x > 3.f; }) == 2);
  click(Fn::Scene);
  CHECK(whites() == 6 && std::any_of(g_lights.begin(), g_lights.end(), [](const Lit& l) { return l.y > 5; }) &&
        std::any_of(g_lights.begin(), g_lights.end(), [](const Lit& l) { return l.y < -5; }));
  config::settings().workLights = 0, frames(1);
  CHECK(g_lights.empty());
  config::settings().workLights = 1;
  click(Fn::AlleyLeft), click(Fn::AlleyRight), click(Fn::Scene);
  CHECK(g_lights.empty() && keysLit() == "standby");
  // Warning lights: they run and flash.
  auto over = [&](Fn f) {
    std::vector<Lit> all;
    click(f), aim(Fn::Off);
    for (int i = 0; i < 90; ++i)
      frames(1), all.insert(all.end(), g_lights.begin(), g_lights.end());
    click(f);
    return all;
  };
  std::vector<Lit> all = over(Fn::TracerLeft);
  CHECK(all.size() > 30 && std::all_of(all.begin(), all.end(), [](const Lit& l) { return l.x < -1 && l.y < 2.4f && l.y > -2.6f; }) &&
        std::any_of(all.begin(), all.end(), [](const Lit& l) { return l.r > 200; }) &&
        std::any_of(all.begin(), all.end(), [](const Lit& l) { return l.b > 200; }));
  all = over(Fn::TracerRear);
  CHECK(all.size() > 30 && std::all_of(all.begin(), all.end(), [](const Lit& l) { return l.y < -2.6f && l.b < 50; }));
  all = over(Fn::InnerEdge);
  CHECK(all.size() > 20 && std::all_of(all.begin(), all.end(), [](const Lit& l) { return l.y > 2.4f && (l.r > 200 ? l.x < 0 : l.x > 0); }));
  CHECK(g_lights.empty());

  // The high beams, flashing, and everything dark.
  click(Fn::Takedown);
  CHECK(police.beams && keysLit() == "standby takedown");
  click(Fn::TakedownFlash);
  int lit = 0, turns = 0;
  for (int i = 0; i < 120; ++i)
  {
    const bool before = police.beams;
    frames(1), lit += police.beams, turns += police.beams != before;
  }
  CHECK(lit > 50 && lit < 70 && turns >= 9 && turns <= 11 && keysLit() == "standby takedown tdflash");
  click(Fn::TakedownFlash);
  CHECK(police.beams && keysLit() == "standby takedown");
  click(Fn::TailCut);
  CHECK(!police.beams && police.lamps == 1 && keysLit() == "standby tail" && police.lights);
  click(Fn::TailCut);
  CHECK(police.lamps == 0 && keysLit() == "standby");
  click(Fn::TailCut), g_headlightControl = true, frames(2), g_headlightControl = false, frames(2);
  CHECK(police.lamps == 1 && keysLit() == "standby"); // your headlight button has the last word
  click(Fn::TailCut), click(Fn::Takedown);
  CHECK(police.lamps == 0 && police.beams && keysLit() == "standby takedown");
  click(Fn::Takedown);
  CHECK(!police.beams);

  // The flash patterns this car has: 1, 2 and 4, then its own again. Never 0, which is off.
  const int sets = police.sets;
  for (const int want : {1, 2, 4})
  {
    click(Fn::Override), frames(3);
    CHECK(police.pattern == want && keysLit() == "standby override" &&
          drawn(("FLASH PATTERN " + std::to_string(want)).c_str()));
  }
  CHECK(police.sets == sets + 3);
  // The game and VCPDFR set theirs as the siren goes on: yours comes back.
  click(Fn::Wail), police.pattern = 1, frames(20);
  CHECK(police.pattern == 1);
  frames(30);
  CHECK(police.pattern == 4 && police.lights);
  click(Fn::Wail), frames(60), click(Fn::Override);
  CHECK(police.pattern == 1 && police.lights && drawn("THE CAR'S OWN PATTERN") && keysLit() == "standby");
  police.has = 0, g_notes.clear(), click(Fn::Override);
  CHECK(g_notes.size() == 1 && police.pattern == 1 && keysLit() == "standby");

  // Turn signals.
  click(Fn::Left);
  CHECK(police.left && !police.right && keysLit() == "standby left");
  click(Fn::Hazard);
  CHECK(police.left && police.right && keysLit() == "standby flash");
  click(Fn::Hazard), click(Fn::Right);
  CHECK(!police.left && police.right && keysLit() == "standby right");
  click(Fn::Right);
  CHECK(!police.left && !police.right);

  // Hands free: a tap of the horn is the next tone, after the last one none; held it is the horn.
  click(Fn::HandsFree);
  CHECK(keysLit() == "standby hf" && config::settings().rules.handsFree);
  int horns = 0;
  for (const int want : {2, 4, 3, 0, 2})
  {
    key('E', true);
    for (int i = 0; i < 6; ++i)
      frames(1), horns += siren.horn;
    key('E', false), frames(25);
    CHECK(siren.state == want && police.lights);
  }
  CHECK(horns == 0);
  key('E', true), frames(30);
  CHECK(siren.horn);
  key('E', false), frames(20);
  CHECK(!siren.horn && siren.state == 2);
  // The game's own button too, whichever tone is on. A tap of it switches the lights in the game.
  watchFrom(1);
  for (const int want : {4, 3})
  {
    g_hornControl = true, frames(6), g_hornControl = false, frames(40);
    CHECK(siren.state == want && police.lights);
  }
  CHECK(g_darkFrames <= 2);
  // After the last one everything is off, and stays off.
  g_hornControl = true, frames(6), g_hornControl = false, frames(90);
  CHECK(siren.state == 0 && !police.lights);
  tap('K'), frames(40);
  CHECK(siren.state == 0 && police.lights);
  click(Fn::HandsFree);
  CHECK(!config::settings().rules.handsFree && keysLit() == "standby");

  // RAD: nobody to call without VCPDFR.
  g_notes.clear(), click(Fn::Radio, 6), frames(5);
  CHECK(g_notes.size() == 1 && g_notes[0].find("VCPDFR") != std::string::npos);
  g_notes.clear(), click(Fn::Radio, 60), frames(5);
  CHECK(g_notes.size() == 1);

  // Locked by a click on the logo: nothing else does a thing.
  click(Fn::Lock);
  CHECK(drawn("LOCKED") || drawn("LOCK THE SIREN BOX  [P]"));
  click(Fn::Wail), click(Fn::Off), click(Fn::Scene), click(Fn::TailCut), click(Fn::Override), click(Fn::HandsFree), frames(30);
  CHECK(police.lights && siren.state == 0 && g_lights.empty() && police.lamps == 0 && keysLit() == "standby");
  click(Fn::Lock), click(Fn::Scene);
  CHECK(!g_lights.empty() && keysLit() == "standby scene");

  // A key of your own for one.
  config::ini().set("keys", "alley_left", "U"), input::load();
  aim(Fn::AlleyLeft);
  CHECK(drawn("ALLEY LIGHT LEFT  [U]"));
  tap('U');
  CHECK(keysLit() == "standby alley1 scene" && blocked('U'));

  // Everything on at once, for the picture.
  for (Fn f : {Fn::HandsFree, Fn::Yelp, Fn::Takedown, Fn::AlleyRight, Fn::TakedownFlash, Fn::TracerLeft, Fn::TracerRear, Fn::InnerEdge, Fn::Left})
    click(f);
  aim(Fn::TracerRear), g_hour = 23, frames(90);
  shot(dir, "19-head-all");
  g_hour = 12, frames(90);
  for (Fn f : {Fn::HandsFree, Fn::Yelp, Fn::Takedown, Fn::AlleyRight, Fn::TracerLeft, Fn::TracerRear, Fn::InnerEdge, Fn::Left})
    click(f);
  frames(10);
  CHECK(keysLit() == "standby alley1 tdflash scene");

  // Escape puts it away, the menu too.
  tap(VK_ESCAPE);
  CHECK(!point::on());
  tap('J'), tap(VK_OEM_5);
  CHECK(menu::open() && !point::on());
  tap('J');
  CHECK(!point::on());
  tap(VK_BACK);
  // On the pad: LB + A, then the d-pad and A.
  g_now += 1, g_mouseThere = false;
  g_pad.buttons = XINPUT_GAMEPAD_LEFT_SHOULDER, frames(2), g_pad.buttons |= XINPUT_GAMEPAD_A, frames(2);
  CHECK(point::on());
  g_pad.buttons = 0, frames(2);
  CHECK(point::on() && (g_blockedAll & VH_BLOCK_PAD_NAV));
  const Fn was = pointer().over;
  g_pad.buttons = XINPUT_GAMEPAD_DPAD_UP, frames(2), g_pad.buttons = 0, frames(2);
  CHECK(pointer().over != was);
  {
    const WORD ways[] = {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_RIGHT};
    unsigned dice = 7;
    for (int i = 0; i < 2000 && pointer().over != Fn::Manual; ++i)
    {
      dice = dice * 1103515245u + 12345u;
      g_pad.buttons = ways[dice >> 16 & 3], frames(2), g_pad.buttons = 0, frames(2);
    }
  }
  CHECK(pointer().over == Fn::Manual);
  g_pad.buttons = XINPUT_GAMEPAD_A, frames(20);
  CHECK(siren.state == 7);
  g_pad.buttons = 0, frames(5);
  g_pad.buttons = XINPUT_GAMEPAD_B, frames(2), g_pad.buttons = 0, frames(2);
  CHECK(!point::on());

  // Out of the car: its work lights stay, its own lamps are the game's again.
  g_driving = 0, frames(30);
  CHECK(whites() == 5 && !police.beams);
  g_camX = -400, frames(2);
  CHECK(g_lights.empty()); // too far to see
  g_camX = -6;
  g_driving = 1, frames(40);
  CHECK(keysLit() == "standby alley1 scene");
  tap('J'), g_mouseThere = true, frames(2), click(Fn::Scene), tap('U');
  CHECK(g_lights.empty());

  // The other panels: every place on them does something.
  for (int style : {1})
  {
    config::settings().panel = fullPanel(), config::settings().panel.style = style, frames(2);
    click(Fn::Siren), frames(20);
    CHECK(siren.state == 2);
    aim(Fn::Horn), g_mouse.buttons = 1, frames(10);
    CHECK(siren.horn && lamp("horn_on.png"));
    g_mouse.buttons = 0, frames(5);
    shot(dir, "20-panel-pointer");
    click(Fn::Siren), click(Fn::LightsKey), frames(40);
    CHECK(!police.lights && siren.state == 0);
    click(Fn::LightsKey), frames(20);
    CHECK(police.lights);
  }
  config::settings().panel = fullPanel();
  // With the panel hidden, it shows for as long as the pointer is there.
  config::settings().panel.shown = false, frames(2);
  CHECK(shown("day"));
  tap('J');
  CHECK(!shown("day"));
  config::settings().panel.shown = true;
  g_mouseThere = false, tap('K'), frames(40);
  CHECK(!police.lights && keysLit() == "");
  // What a reload has to put back.
  police.has = 1u << 1 | 1u << 3;
  config::ini().set("keys", "override", "I"), config::ini().set("keys", "tail_cut", "O"), input::load();
  tap('K'), frames(40), tap('I'), tap('I'), tap('O');
  CHECK(police.pattern == 3 && police.lamps == 1);
  tap('K'), frames(40);
}

// What tools/draw_readme.py makes the README's pictures of: the mod as it comes, worked at night. scene.txt has a line for
// each frame of the moving one: its name, the key held and what that does.
void readme(const char* dir)
{
  g_hour = 23, g_routine = true, g_vcpdfr = false;
  g_driving = 1, frames(60 * 12); // the greeting has gone
  FILE* list = std::fopen((std::string(dir) + "/scene.txt").c_str(), "wb");
  if (!list)
    return;
  int at = 0, shots = 0;
  const char *held = "", *does = "";
  auto roll = [&](int n) {
    for (int i = 0; i < n; ++i, ++at)
    {
      frames(1);
      if (at % 6)
        continue;
      char name[16];
      std::snprintf(name, sizeof(name), "scene-%03d", shots++);
      shot(dir, name), std::fprintf(list, "%s\t%s\t%s\n", name, held, does);
    }
  };
  auto press = [&](int vk, const char* keyName, const char* what, int down, int after) {
    held = keyName, does = what;
    key(vk, true), roll(down), key(vk, false), roll(after);
    held = does = "";
  };
  auto go = [&](Fn to, int n) {
    const float x = g_mouse.x, y = g_mouse.y;
    for (const hud::Area& a : hud::areas())
      if (a.fn == to)
        for (int i = 1; i <= n; ++i)
        {
          const float t = float(i) / n, s = t * t * (3 - 2 * t);
          g_mouse.x = x + (a.x + a.w * 0.6f - x) * s, g_mouse.y = y + (a.y + a.h * 0.6f - y) * s;
          roll(1);
        }
  };
  roll(36);
  press('Q', "Q", "Lights, no siren", 9, 60);
  press(VK_LMENU, "Left Alt", "Siren", 9, 66), shot(dir, "head");
  press('R', "R", "Next tone", 9, 54), press('R', "R", "Next tone", 9, 54);
  press('E', "E", "Air horn, over the siren", 72, 12), roll(24);
  press(VK_OEM_MINUS, "-", "Turn signal", 9, 90), press(VK_OEM_MINUS, "-", "Turn signal", 6, 6);
  g_mouse.x = 0.84f, g_mouse.y = 0.93f, g_mouse.inside = TRUE, g_mouseThere = true;
  key('U', true), frames(3), key('U', false);
  held = "U", does = "Press any key on the panel";
  roll(12);
  for (const Fn f : {Fn::AlleyLeft, Fn::AlleyRight, Fn::Scene, Fn::Yelp})
    go(f, 30), g_mouse.buttons = 1, roll(6), g_mouse.buttons = 0, roll(24);
  shot(dir, "pointer");
  for (const Fn f : {Fn::Scene, Fn::AlleyRight, Fn::AlleyLeft})
    click(f);
  g_mouseThere = false, tap('U'), held = does = "";
  press('Q', "Q", "Everything off", 9, 42);
  std::fclose(list);

  g_hour = 12, frames(60), shot(dir, "off");
  tap('Q'), tap(VK_LMENU), frames(30);
  config::settings().panel.style = 1, frames(5), shot(dir, "luxart");
  config::settings().panel.style = 0, tap('Q'), frames(30);
  tap(VK_OEM_5), frames(3), shot(dir, "menu");
  for (int i = 0; i < 12; ++i)
    tap(VK_DOWN);
  tap(VK_RETURN), frames(3), shot(dir, "menu-keys");
  std::printf("%d frames of the scene\n", shots);
}

int main(int argc, char** argv)
{
  const bool meddling = argc > 1 && std::strcmp(argv[1], "meddled") == 0;
  const bool pictures = argc > 2 && std::strcmp(argv[1], "--readme") == 0;
  const char* dir = argc > 1 && !meddling ? argv[1] : nullptr;
  g_cars[1] = {0x1111, 0, true};                         // a police car
  g_cars[2] = {0x2222, 0, false};                        // a plain car
  g_cars[3] = {game::modelKey("ambulance"), 18, false};  // an ambulance
  g_cars[4] = {0x4444, 11, false};                       // a trailer
  fakegame::sirens[2].there = fakegame::sirens[4].there = false;
  // First everything with VCLS's own tones and the panel that says what sounds; the game's sirens and yours come after.
  CreateDirectoryA("build/vcls", nullptr);
  if (FILE* f = std::fopen("build/vcls/vcls.ini", "wb"))
    std::fputs(pictures ? "" : "[general]\r\ntap_starts=0\r\nstop_at_once=0\r\n[keys]\r\npanel=J\r\n[sound]\r\nsource=synth\r\n[panel]\r\nlook=luxart\r\n[medical]\r\ntones=wail,yelp,hilo,chirp,warble\r\n", f),
        std::fclose(f);
  g_mainFiber = ConvertThreadToFiber(nullptr);
  DllMain(GetModuleHandleW(nullptr), DLL_PROCESS_ATTACH, nullptr);
  Car& police = g_cars[1];
  Car& plain = g_cars[2];
  if (pictures)
    return readme(argv[2]), 0;
  if (meddling)
  {
    g_driving = 1, frames(40);
    config::settings().sound.source = config::Source::Game;
    tap(VK_OEM_5), tap(VK_LEFT), tap(VK_RIGHT), tap(VK_BACK); // the menu tells the car
    config::ini().set("keys", "lights", "K"), input::load();
    meddled();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
  }

  std::printf("on foot, then a plain car\n");
  // From MurmurHash3's definition, worked out apart from VCLS.
  CHECK(game::modelKey("ambulance") == 0x3B0670BEA7102573ull);
  CHECK(game::modelKey("firetruk") == 0x0036B690858C9AAFull);
  CHECK(game::modelKey("pumper") == 0xC5D32D03F50E8CD3ull);
  frames(5);
  CHECK(g_drawn.empty() && g_notes.empty());
  g_driving = 2;
  frames(40);
  tap('Q'), tap('E');
  CHECK(!plain.lights && !plain.muted && g_drawn.empty() && g_blocked.empty());
  tap(VK_OEM_MINUS);
  CHECK(plain.left && !plain.right);
  tap(VK_OEM_PLUS);
  CHECK(!plain.left && plain.right);
  plain.speed = 15;
  frames(60 * 4);
  CHECK(!plain.right);
  tap(VK_BACK);
  CHECK(!plain.left);
  tap(VK_BACK, 60);
  CHECK(plain.left && plain.right);
  tap(VK_BACK, 60);
  CHECK(!plain.left && !plain.right);

  std::printf("a police car\n");
  g_driving = 1;
  frames(40);
  CHECK(g_notes.size() == 1 && g_notes[0].find("Q lights, LALT siren") != std::string::npos);
  CHECK(panelOff() && police.muted && blocked('Q') && blocked(VK_MENU) && !blocked('W'));
  shot(dir, "1-off");
  tap(VK_LMENU);
  CHECK(panelOff());
  tap('Q');
  CHECK(police.lights && police.muted && panelStandby());
  tap(VK_MENU); // as Windows names either Alt
  CHECK(sounds("WAIL"));
  tap('R');
  CHECK(sounds("YELP"));
  tap('Z');
  key('E', true), frames(20);
  CHECK(sounds("AIR HORN"));
  key('E', false), frames(2);
  CHECK(sounds("YELP"));
  tap('3');
  frames(40);
  CHECK(sounds("PIERCE"));
  tap(VK_OEM_MINUS);
  shot(dir, "2-siren");
  tap(VK_OEM_MINUS);
  // Alt+Tab is not the siren key.
  key(VK_LMENU, true), key(VK_TAB, true), frames(3), key(VK_TAB, false), key(VK_LMENU, false), frames(2);
  CHECK(sounds("PIERCE"));
  // The game's own siren button switched the lights off.
  sirenButton(3);
  CHECK(panelOff());
  tap('Q');
  CHECK(police.lights && panelStandby());
  key('R', true), frames(30);
  CHECK(sounds("WAIL"));
  key('R', false), frames(2);
  CHECK(panelStandby());
  // The game's horn button.
  CHECK(police.horn);
  g_hornControl = true, frames(3);
  CHECK(!sounds("AIR HORN") && !police.horn); // a tap is the game's siren switch
  frames(20);
  CHECK(sounds("AIR HORN"));
  g_hornControl = false, frames(2);
  CHECK(!sounds("AIR HORN"));

  std::printf("lock\n");
  tap('P');
  CHECK(panelLocked());
  for (int i = 0; i < 5; ++i)
    tap('Q');
  CHECK(police.lights && g_notes.size() == 2);
  tap('P');

  std::printf("menu\n");
  g_hour = 23;
  frames(70);
  tap(VK_OEM_5);
  CHECK(menu::open() && drawn("Siren box") && blocked(VK_UP) && !blocked('W'));
  shot(dir, "3-menu");
  tap(VK_DOWN), tap(VK_DOWN), tap(VK_RIGHT); // the manual tone
  CHECK(config::loadout(0x1111, config::Service::Police).manual == config::toneIndex("longwail"));
  tap(VK_UP), tap(VK_RETURN);
  CHECK(drawn("Siren tones"));
  tap(VK_DOWN), tap(VK_RIGHT);
  shot(dir, "4-tones");
  CHECK(config::loadout(0x1111, config::Service::Police).use[1] == control::Use::CycleOnly);
  tap(VK_BACK);
  CHECK(drawn("Siren box"));
  CHECK(!police.left);
  for (int i = 0; i < 11; ++i)
    tap(VK_DOWN);
  tap(VK_RETURN);
  CHECK(drawn("Keys"));
  shot(dir, "5-keys");
  // A new key for the lights: Enter, then K.
  tap(VK_RETURN);
  CHECK(input::capturing() && drawn("press a key"));
  tap('K');
  CHECK(!input::capturing() && drawn("K") && input::keyName(input::Lights) == "K");
  tap(VK_BACK), tap(VK_BACK);
  CHECK(!menu::open());
  tap('Q');
  CHECK(police.lights);
  tap('K');
  CHECK(!police.lights);
  tap('K');
  // Moving the panel.
  const float was = config::settings().panel.x;
  hud::startMoving();
  tap(VK_LEFT), tap(VK_LEFT);
  CHECK(config::settings().panel.x < was && hud::moving());
  shot(dir, "6-moving");
  tap(VK_RETURN);
  CHECK(!hud::moving());

  std::printf("pad\n");
  g_now += 1;
  g_pad.buttons = XINPUT_GAMEPAD_LEFT_SHOULDER, frames(2);
  g_pad.buttons |= XINPUT_GAMEPAD_DPAD_DOWN, frames(3);
  CHECK(sounds("WAIL") && (g_blockedAll & VH_BLOCK_PAD_NAV));
  g_pad.buttons = 0, frames(3);

  std::printf("left with the siren on, a trailer, an ambulance\n");
  police.trailer = 4;
  g_driving = 0;
  frames(5);
  CHECK(police.lights && police.muted && police.horn && g_drawn.empty());
  g_driving = 3;
  frames(40);
  tap('K'), tap(VK_LMENU);
  CHECK(g_cars[3].lights && sounds("WAIL"));
  tap('4');
  CHECK(drawn("CHIRP"));
  g_driving = 1;
  frames(5);
  CHECK(sounds("WAIL"));
  tap('K');
  CHECK(!police.lights && !g_cars[4].lights);
  tap('K');
  CHECK(g_cars[4].lights && g_cars[4].muted);
  g_driving = 0, frames(60 * 4); // past the moment VCLS keeps them as you left them
  police.lights = false, frames(3);
  CHECK(!police.muted); // the game has its siren back
  g_cars.erase(3);
  frames(3);

  std::printf("a plain car made an emergency vehicle\n");
  g_driving = 2;
  frames(40);
  tap(VK_OEM_5);
  CHECK(drawn("Emergency vehicle") && !drawn("Siren tones"));
  tap(VK_UP), tap(VK_RIGHT);
  frames(40);
  CHECK(drawn("Siren tones") && plain.muted);
  tap(VK_BACK);
  tap('K');
  CHECK(plain.lights);
  tap('K');

  // Should this build not answer for the button: getting out must not leave a siren on, or put the lights out.
  std::printf("getting out, its button not read\n");
  g_driving = 0, police.lights = police.muted = false, police.trailer = 0, police.speed = 0;
  frames(60 * 5);
  g_vcpdfr = true, g_vcpdfrStage = 0, g_vcpdfrCar = 0, g_vcpdfrIn = false;
  g_driving = 1, frames(40);
  tap('K'), frames(60);
  getOut(false), frames(60 * 6);
  CHECK(police.lights && police.muted);
  g_driving = 1, frames(40);
  CHECK(panelStandby());
  tap(VK_LMENU), frames(60);
  getOut(false), frames(60 * 6);
  CHECK(police.lights && police.muted);
  g_driving = 1, frames(40);
  tap('K'), frames(60);
  CHECK(!police.lights);

  // Once with VCPDFR's script between VCLS's two (as ViceHook loads them), once after both.
  for (int last = 0; last < 2; ++last)
  {
    std::printf("beside VCPDFR%s\n", last ? ", its script last" : "");
    // Its answer is undone in the same frame, or in the next one when its script runs last.
    const int late = last;
    g_vcpdfrLast = last != 0;
    g_driving = 0, police.lights = police.muted = false, police.trailer = 0;
    frames(60 * 5);
    g_vcpdfr = true, g_vcpdfrStage = 0, g_vcpdfrCar = 0, g_vcpdfrIn = false;
    g_driving = 1;
    frames(40);

    // Q on, Q off: on once, off once, no flash between.
    for (int i = 0; i < 5; ++i)
    {
      watchFrom(1);
      tap('K'), frames(20);
      CHECK(police.lights && g_changes == 1 && g_darkFrames <= 1);
      watchFrom(1);
      tap('K'), frames(70);
      CHECK(!police.lights && g_changes == 1 && g_litFrames <= 1 + late);
      CHECK(g_vcpdfrStage == 0 && panelOff());
      CHECK(g_factoryFrames == 0);
    }
    // On and off again as fast as a finger goes.
    watchFrom(1);
    for (int i = 0; i < 8; ++i)
      tap('K', 2);
    frames(70);
    CHECK(!police.lights && g_changes == 8);

    // VCLS's siren, with VCPDFR at lights only: off with the lights.
    tap('K'), tap(VK_LMENU), frames(60);
    CHECK(police.lights && police.muted && sounds("WAIL"));
    watchFrom(1);
    tap('K'), frames(90);
    CHECK(!police.lights && panelOff() && g_changes == 1 && g_factoryFrames == 0);

    // The game's siren button: lights, siren, off.
    police.speed = 15;
    watchFrom(1);
    sirenButton(40);
    CHECK(police.lights && panelStandby());
    sirenButton(10);
    CHECK(police.lights && panelStandby());
    frames(40);
    CHECK(police.lights && sounds("WAIL") && g_factoryFrames <= late);
    sirenButton(30);
    CHECK(!police.lights && panelOff());
    // A quick double tap is off, with no siren.
    sirenButton(40), sirenButton(8), sirenButton(12);
    CHECK(!police.lights && panelOff());
    frames(60);
    CHECK(!police.lights && panelOff());
    // The siren is already on from the keyboard: the button's next tap is off.
    sirenButton(40), tap(VK_LMENU), frames(40);
    CHECK(sounds("WAIL"));
    sirenButton(60);
    CHECK(!police.lights && panelOff());
    // Locked: the button starts no siren.
    tap('K'), frames(40), tap('P'), sirenButton(60);
    CHECK(police.lights && panelLocked());
    tap('P'), tap('K'), frames(60);
    CHECK(!police.lights);

    // Lights off, then out at once: VCPDFR would light the car again.
    tap('K'), frames(60), tap('K'), frames(30);
    CHECK(!police.lights);
    watchFrom(1);
    getOut();
    frames(60 * 6);
    CHECK(!police.lights && !police.muted && g_litFrames <= 11 * late);

    // Out with the lights and the siren on: both stay, and the box still shows it when you're back.
    g_driving = 1, frames(40);
    tap('K'), tap(VK_LMENU), frames(60);
    watchFrom(1);
    getOut();
    frames(60 * 6);
    CHECK(police.lights && police.muted && g_darkFrames <= 2 && g_factoryFrames == 0);
    g_driving = 1, frames(40);
    CHECK(sounds("WAIL"));
    // Lights only and out: no siren starts by itself.
    tap(VK_LMENU), frames(60);
    getOut();
    frames(60 * 6);
    g_driving = 1, frames(40);
    CHECK(police.lights && panelStandby());

    // On duty, a number with the right mouse button held is VCPDFR's.
    g_rightMouse = true, tap('3'), g_rightMouse = false;
    CHECK(panelStandby());
    tap('3');
    CHECK(sounds("PIERCE"));
    tap('K'), frames(60);
    CHECK(!police.lights);
  }

  std::printf("the panels stand clear of VCPDFR's radar\n");
  for (int style = 0; style < 2; ++style)
  {
    // radar.cpp: x 0.696 to 0.985, y 0.600 to 0.742 (0.747 with its shadow).
    config::settings().panel = fullPanel();
    config::settings().panel.backlight = 1;
    config::settings().panel.style = style;
    frames(2);
    float top = 1, bottom = 0;
    std::istringstream lines(g_drawn);
    for (std::string line; std::getline(lines, line);)
    {
      std::istringstream in(line);
      std::string kind, colour;
      in >> kind;
      float x, y, w, h;
      if ((kind == "rect" || kind == "image") && in >> x >> y >> w >> h)
        top = std::min(top, y), bottom = std::max(bottom, y + h);
      else if (kind == "poly" && in >> colour)
        while (in >> x >> y)
          top = std::min(top, y), bottom = std::max(bottom, y);
    }
    std::printf("  panel from %.3f to %.3f\n", top, bottom);
    // The plate card, there for a moment, ends at 0.849 when it is under an ID card: too low for the control head.
    CHECK(top > (style ? 0.849f : 0.7475f) && bottom < 0.99f);
    shot(dir, "7-panel-place");
  }

  gameSirens(dir);
  yourFiles(dir);
  controlHead(dir);
  panelKeys(dir);
  policeHorn(dir);

  std::printf("reload\n");
  tap('K'), tap(VK_LMENU), tap('R'), frames(30);
  CHECK(fakegame::sirens[1].state == 4 && !fakegame::untouched());
  g_unload();
  CHECK(police.horn && !police.muted && fakegame::untouched());
  CHECK(police.pattern == 1 && police.lamps == 0 && police.lights);
  frames(30);
  CHECK(fakegame::untouched() && !fakegame::torn);
  std::string saved;
  if (FILE* f = std::fopen("build/vcls/vcls.ini", "rb"))
  {
    char b[20000];
    saved.assign(b, std::fread(b, 1, sizeof(b), f));
    std::fclose(f);
  }
  CHECK(saved.find("lights=K") != std::string::npos && saved.find("models=0000000000002222") != std::string::npos);
  CHECK(saved.find("[vehicle.0000000000001111]") != std::string::npos);
  CHECK(g_unknown == 0);
  for (const std::string& l : g_log)
    std::printf("  log: %s\n", l.c_str());
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
