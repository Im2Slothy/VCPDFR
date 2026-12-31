#include "game.h"
#include "natives.h"
#include "../sdk/vcpdfr/vcpdfr.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <vector>

namespace game
{
namespace
{
// Names and hashes as VCPDFR uses them on build 1.0.2.1.
constexpr uint64_t kModel = 0x6DEF2C9A2589560Cull;         // GET_ENTITY_MODEL
constexpr uint64_t kClass = 0xB9A1D69F41F0839Eull;         // GET_VEHICLE_CLASS
constexpr uint64_t kPolice = 0x1A222320871FDED3ull;        // _IS_LAW_ENFORCEMENT_VEHICLE
constexpr uint64_t kSeatPed = 0x8F49AC9944BF22DDull;       // GET_PED_IN_VEHICLE_SEAT
constexpr uint64_t kLightsOn = 0x2BD8340A7E0612F6ull;      // IS_VEHICLE_SIREN_ON: the light bar
constexpr uint64_t kSpecialLights = 0x1B9107B9A2DDFF65ull; // _SET_VEHICLE_SPECIAL_LIGHTS
constexpr uint64_t kSiren = 0xBF8DB1700AE93DC1ull;         // SET_VEHICLE_SIREN
constexpr uint64_t kActAsSirenOn = 0x313396396BBC68B5ull;  // SET_VEHICLE_ACT_AS_IF_HAS_SIREN_ON
constexpr uint64_t kMuted = 0xA8F21F3C1960BF50ull;         // SET_VEHICLE_HAS_MUTED_SIRENS
constexpr uint64_t kSirenAudio = 0xC32047AEEAF9E21Bull;    // IS_VEHICLE_SIREN_AUDIO_ON
constexpr uint64_t kNoDriver = 0x4691430DE010F97Cull;      // SET_SIREN_WITH_NO_DRIVER
constexpr uint64_t kFullBeam = 0x9408EC238C9C66B2ull;      // SET_VEHICLE_FULLBEAM
constexpr uint64_t kHornEnabled = 0xF7A6B2F189297C3Eull;   // SET_HORN_ENABLED
constexpr uint64_t kIndicators = 0x1561A233A564614Aull;    // SET_VEHICLE_INDICATOR_LIGHTS
constexpr uint64_t kTrailer = 0x613CF8BE307985DCull;       // GET_VEHICLE_TRAILER_VEHICLE
constexpr uint64_t kPressed = 0x6A8DA5B50C5DE432ull;       // IS_CONTROL_PRESSED
constexpr uint64_t kLightSwitch = 0x4F5D183C846CFE99ull;   // (vehicle, 0 automatic / 1 off / 2 on / 3 parking, 0, 0)
constexpr uint64_t kSetPattern = 0x23E82748BCEE97B8ull;    // (vehicle, pattern, 0, 0)
constexpr uint64_t kHasPattern = 0xFC9D0AD97D30A03Cull;    // (vehicle, the pattern's hash)
constexpr uint64_t kDimensions = 0x2FAB58182347222Aull;    // GET_MODEL_DIMENSIONS
constexpr uint64_t kOffset = 0x4F1ED7B7E7660CD7ull;        // GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS
constexpr uint64_t kDrawLight = 0xF206D80B2D261FB3ull;     // DRAW_LIGHT_WITH_RANGE
constexpr uint64_t kControl = 0xACD84A9C13C36472ull;       // GET_CONTROL_NORMAL
constexpr uint64_t kDisable = 0xF863094301664992ull;       // DISABLE_CONTROL_ACTION
constexpr uint32_t kPatternIds[kPatterns + 1] = {0, 0x4033CB99u, 0xD3E033B7u, 0x30A142F2u, 0x4B149EA1u};
constexpr uint64_t kCamCoord = 0xF467A691A6ACDFDFull, kCamRot = 0xA7D6A859FDAD2D4Aull;
constexpr uint64_t kHours = 0x3D4E6E6637D30DF7ull;
// The joaat of the lower-case names INPUT_VEH_HORN and INPUT_VEH_EXIT. The four controls VCPDFR uses on this build
// (INPUT_VEH_HEADLIGHT, INPUT_VEH_MOVE_UD and its two halves) are made the same way.
constexpr uint32_t kHornControl = 0x63A0D258u, kExitControl = 0xFEFAB9B4u, kHeadlightControl = 0xF1301666u;
constexpr uint32_t kLookLeftRight = 0xA987235Fu, kLookUpDown = 0xD2047988u; // INPUT_LOOK_LR and _UD, made so too

struct Known
{
  uint64_t id;
  bool there;
};
std::vector<Known> g_known;

bool yes(uint64_t r)
{
  return (r & 0xFF) != 0;
}
}

void log(const char* f, ...)
{
  char b[600] = "[" MOD_NAME "] ";
  const size_t at = std::strlen(b);
  va_list ap;
  va_start(ap, f);
  std::vsnprintf(b + at, sizeof(b) - at, f, ap);
  va_end(ap);
  logLine(b);
}

#ifdef VCLS_TEST
double testNow();
double now()
{
  return testNow();
}
#else
double now()
{
  static const double period = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return 1.0 / double(f.QuadPart);
  }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return double(c.QuadPart) * period;
}
#endif

bool has(uint64_t id)
{
  for (const Known& k : g_known)
    if (k.id == id)
      return k.there;
  const bool there = nativeExists(id) != FALSE;
  g_known.push_back({id, there});
  if (!there)
    log("native %016llX is not in this game build", static_cast<unsigned long long>(id));
  return there;
}

bool ready()
{
  bool ok = true;
  for (uint64_t id : {kSeatPed, kLightsOn, kSpecialLights, kMuted, kModel})
    ok = has(id) && ok;
  return ok;
}

bool exists(const Entity& e)
{
  return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE;
}

bool dead(const Entity& e)
{
  return !exists(e) || ENTITY::IS_ENTITY_DEAD(e) != FALSE;
}

Vehicle driving()
{
  const Ped me = PLAYER::PLAYER_PED_ID();
  if (!exists(me) || PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) == FALSE)
    return {};
  const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
  if (dead(v) || vh::invoke<Entity>(kSeatPed, v, int32_t(-1)) != me)
    return {};
  return v;
}

uint64_t model(const Vehicle& v)
{
  return v.valid() ? vh::invoke<uint64_t>(kModel, v) : 0;
}

// The game's 64-bit name hash: MurmurHash3 (x64, 128 bits, seed 0), its first half, of the lower-case name.
uint64_t modelKey(const char* name)
{
  auto rotl = [](uint64_t x, int r) { return x << r | x >> (64 - r); };
  auto mix = [](uint64_t k) {
    k = (k ^ k >> 33) * 0xff51afd7ed558ccdull;
    k = (k ^ k >> 33) * 0xc4ceb9fe1a85ec53ull;
    return k ^ k >> 33;
  };
  const uint64_t c1 = 0x87c37b91114253d5ull, c2 = 0x4cf5ad432745937full;
  uint64_t h1 = 0, h2 = 0, k1 = 0, k2 = 0;
  const size_t len = std::strlen(name); // the names VCLS looks up are all shorter than one 16-byte block
  for (size_t i = 0; i < len && i < 15; ++i)
  {
    char c = name[i];
    if (c >= 'A' && c <= 'Z')
      c = char(c + 32);
    (i < 8 ? k1 : k2) |= uint64_t(uint8_t(c)) << (8 * (i & 7));
  }
  h2 ^= rotl(k2 * c2, 33) * c1;
  h1 ^= rotl(k1 * c1, 31) * c2;
  h1 ^= len, h2 ^= len;
  h1 += h2, h2 += h1;
  h1 = mix(h1), h2 = mix(h2);
  return h1 + h2;
}

int vehicleClass(const Vehicle& v)
{
  return has(kClass) ? int(vh::invoke<uint64_t>(kClass, v) & 0xFFFFFFFFu) : -1;
}

bool police(const Vehicle& v)
{
  return has(kPolice) && yes(vh::invoke<uint64_t>(kPolice, v));
}

float speed(const Vehicle& v)
{
  const float s = ENTITY::GET_ENTITY_SPEED(v);
  return std::isfinite(s) ? s : 0.f;
}

Vehicle trailer(const Vehicle& v)
{
  alignas(16) Entity got{};
  if (!has(kTrailer) || !yes(vh::invoke<uint64_t>(kTrailer, v, reinterpret_cast<Any>(&got))) || !exists(got))
    return {};
  return got;
}

// ---- VCPDFR: its station (sdk/vcpdfr/vcpdfr.h), looked up each time, since a reload builds a new one ----
#ifdef VCLS_TEST
bool testVcpdfr();
bool vcpdfr() { return testVcpdfr(); }
bool onDuty() { return testVcpdfr(); }
#else
bool vcpdfr() { return GetModuleHandleW(L"VCPDFR.asi") != nullptr; }
bool onDuty()
{
  const VcStation* s = vcStation();
  return s && s->shift->onDuty();
}
#endif

bool lightBar(const Vehicle& v, int* stage)
{
  const VcStation* s = vcStation();
  VcEntity car{0, 0};
  if (!s)
    return false;
  *stage = s->cars->lights(&car);
  return *stage >= 0 && car.a == v.a && car.b == v.b;
}

void setLightBar(int stage)
{
  if (const VcStation* s = vcStation())
    s->cars->setLights(stage);
}

void takeSiren(bool take)
{
  if (const VcStation* s = vcStation())
    s->cars->takeSiren(g_module, take);
}

int promptKey()
{
  const VcStation* s = vcStation();
  return s ? s->menu->promptKey() : 0;
}

void shareKey(int vk)
{
  if (const VcStation* s = vcStation())
    s->menu->share(g_module, vk);
}

bool policeMenuOpen()
{
  const VcStation* s = vcStation();
  return s && s->menu->open();
}

bool typing()
{
  const VcStation* s = vcStation();
  return s && s->menu->typing();
}

void closePoliceMenu()
{
  if (const VcStation* s = vcStation())
    s->menu->close();
}

bool callBackup(bool urgent)
{
  const VcStation* s = vcStation();
  if (!s || !s->shift->onDuty())
    return false;
  s->radio->send(urgent ? VC_UNIT_CODE3 : VC_UNIT_CODE2);
  return true;
}

int backup()
{
  const VcStation* s = vcStation();
  return s ? s->radio->unitsHere() : 0;
}

Vehicle patrolCar()
{
  Vehicle v;
  if (const VcStation* s = vcStation())
  {
    const VcEntity e = s->shift->car();
    v.a = e.a, v.b = e.b;
  }
  return v;
}

bool lights(const Vehicle& v)
{
  return yes(vh::invoke<uint64_t>(kLightsOn, v));
}

void setLights(const Vehicle& v, bool on, bool insist)
{
  vh::invoke<void>(kSpecialLights, v, on ? TRUE : FALSE);
  if (!insist)
    return;
  for (uint64_t id : {kSiren, kActAsSirenOn})
    if (has(id))
      vh::invoke<void>(id, v, on ? TRUE : FALSE);
}

void muteFactorySiren(const Vehicle& v, bool on)
{
  vh::invoke<void>(kMuted, v, on ? TRUE : FALSE);
}

bool factorySirenSounds(const Vehicle& v)
{
  return has(kSirenAudio) && yes(vh::invoke<uint64_t>(kSirenAudio, v));
}

void sirenWithNoDriver(const Vehicle& v, bool on)
{
  if (has(kNoDriver))
    vh::invoke<void>(kNoDriver, v, on ? TRUE : FALSE);
}

void highBeams(const Vehicle& v, bool on)
{
  if (has(kFullBeam))
    vh::invoke<void>(kFullBeam, v, on ? TRUE : FALSE);
}

void headlights(const Vehicle& v, Headlights to)
{
  if (has(kLightSwitch))
    vh::invoke<void>(kLightSwitch, v, int32_t(to == Headlights::Off ? 1 : 0), int32_t(0), int32_t(0));
}

bool headlightButton()
{
  return has(kPressed) && yes(vh::invoke<uint64_t>(kPressed, int32_t(0), kHeadlightControl));
}

bool hasPattern(const Vehicle& v, int n)
{
  return n >= 1 && n <= kPatterns && has(kHasPattern) && has(kSetPattern) &&
         yes(vh::invoke<uint64_t>(kHasPattern, v, uint64_t(kPatternIds[n])));
}

void setPattern(const Vehicle& v, int n)
{
  if (n >= 1 && n <= kPatterns && has(kSetPattern)) // 0 would switch the light bar off
    vh::invoke<void>(kSetPattern, v, int32_t(n), int32_t(0), int32_t(0));
}

extras::Body body(const Vehicle& v)
{
  extras::Body b;
  if (!has(kDimensions))
    return b;
  alignas(16) float lo[8] = {}, hi[8] = {};
  vh::invoke<void>(kDimensions, model(v), reinterpret_cast<Any>(lo), reinterpret_cast<Any>(hi));
  for (int i = 0; i < 3; ++i)
    if (!std::isfinite(lo[i]) || !std::isfinite(hi[i]) || hi[i] - lo[i] < 0.5f || hi[i] - lo[i] > 30.f)
      return b;
  return {lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]};
}

void light(const Vehicle& v, const extras::Lamp& l)
{
  if (!has(kOffset) || !has(kDrawLight))
    return;
  Vector3 from;
  from.x = l.x, from.y = l.y, from.z = l.z;
  const Vector3 at = vh::invoke<Vector3>(kOffset, v, from);
  vh::invoke<void>(kDrawLight, at, int32_t(l.r), int32_t(l.g), int32_t(l.b), l.range, l.power);
}

void look(float* x, float* y)
{
  float to[2] = {0, 0};
  if (has(kControl))
    for (int i = 0; i < 2; ++i)
    {
      const float v = vh::invoke<float>(kControl, int32_t(0), i ? kLookUpDown : kLookLeftRight);
      to[i] = std::isfinite(v) ? v : 0.f;
    }
  // The stick itself too, should the control read as nothing once it was held back.
  VhPad p{};
  if (getPadState(&p))
    for (int i = 0; i < 2; ++i)
    {
      const float v = float(i ? -p.thumbRY : p.thumbRX) / 32767.f;
      if (std::fabs(v) > 0.2f && std::fabs(v) > std::fabs(to[i]))
        to[i] = v;
    }
  if (has(kDisable))
    for (uint32_t c : {kLookLeftRight, kLookUpDown})
      vh::invoke<void>(kDisable, int32_t(0), c, TRUE);
  *x = to[0], *y = to[1];
}

void enableHorn(const Vehicle& v, bool on)
{
  if (has(kHornEnabled))
    vh::invoke<void>(kHornEnabled, v, on ? TRUE : FALSE);
}

bool hornButton()
{
  return has(kPressed) && yes(vh::invoke<uint64_t>(kPressed, int32_t(0), kHornControl));
}

bool exitButton()
{
  return has(kPressed) && yes(vh::invoke<uint64_t>(kPressed, int32_t(0), kExitControl));
}

void indicators(const Vehicle& v, bool left, bool right)
{
  if (!has(kIndicators))
    return;
  // Light 0 is the right side, 1 the left.
  vh::invoke<void>(kIndicators, v, int32_t(1), left ? TRUE : FALSE);
  vh::invoke<void>(kIndicators, v, int32_t(0), right ? TRUE : FALSE);
}

void heard(const Vehicle& v, float* distance, float* side)
{
  *distance = 5.f, *side = 0.f;
  if (!has(kCamCoord) || !has(kCamRot))
    return;
  const Vector3 at = ENTITY::GET_ENTITY_COORDS(v, FALSE), cam = vh::invoke<Vector3>(kCamCoord);
  const Vector3 rot = vh::invoke<Vector3>(kCamRot, int32_t(2));
  const float dx = at.x - cam.x, dy = at.y - cam.y, dz = at.z - cam.z;
  const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (!std::isfinite(d) || !std::isfinite(rot.z))
    return;
  *distance = d;
  // Radians in this build. A value past a full turn can only be degrees.
  static bool degrees = false;
  if (std::fabs(rot.z) > 6.4f)
    degrees = true;
  const float yaw = degrees ? rot.z * 0.01745329f : rot.z;
  if (d > 0.5f)
    *side = (dx * std::cos(yaw) + dy * std::sin(yaw)) / d;
}

int hour()
{
  return has(kHours) ? int(vh::invoke<uint64_t>(kHours) & 0xFF) : 12;
}

bool focused()
{
#ifdef VCLS_TEST
  return true;
#endif
  const HWND w = GetForegroundWindow();
  DWORD pid = 0;
  if (w)
    GetWindowThreadProcessId(w, &pid);
  return pid == GetCurrentProcessId();
}

namespace
{
float g_height = 1080.f;
}

float height()
{
  return g_height;
}

float aspect()
{
  static float s = 9.f / 16.f;
  static double next = 0;
#ifdef VCLS_TEST
  return s;
#endif
  if (now() >= next && focused())
  {
    next = now() + 2.0;
    RECT r{};
    if (GetClientRect(GetForegroundWindow(), &r) && r.right > 200 && r.bottom > 200)
      s = float(r.bottom) / float(r.right), g_height = float(r.bottom);
  }
  return s;
}
}
