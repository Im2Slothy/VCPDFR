// The MDT: the laptop in your patrol car. Parked at the wheel, press I (mdt_key) or pick it in the police menu: the
// camera goes from your eyes to the laptop's screen and VCPDFR draws a working computer on it. Its tabs are the menu's own
// pages (ui.h's Host), so whatever they do, they do here too: calls, names, plates, BOLOs, units, prisoners, court.
//
// The arrows, Enter, Esc and Tab work it, and so do the mouse and a pad (the d-pad, A and B, the right stick for the
// pointer, letters on the screen to type with). Everything else is still yours: the gas, the siren, the radio, VCPDFR's
// other keys. Only while the highlight is on a search box does the keyboard type. Reach for your gun and it gets out of
// the way: you have your own view back, and the MDT comes back when you let go, unless you fired.
//
// Where the screen is in each car is in mdtcam.h, read from the game's models. The picture is checked once the camera is
// there: the display's corners are looked up on screen and the MDT is drawn between them. In a car without a laptop, or
// should the camera not do as it's told, the MDT comes up as a panel over the normal view.
//
// vcpdfr.ini: mdt_key = I (none: only from the menu), mdt_pad = B (with LT held; none), mdt_camera = 1 (0: always the panel).

#include "mdt.h"
#include "cards.h"
#include "mdtcard.h"

#include "affairs.h"
#include "fleet.h"
#include "hud.h"
#include "lang.h"
#include "mdtcam.h"
#include "menurows.h"
#include "police.h"
#include "radio.h"

#include <unordered_map>

namespace mdt
{
namespace
{
using mdtcam::Pose;
using mdtcam::Rect;
using mdtcam::V;

enum class State
{
  Closed,
  Opening, // the camera is on its way
  On,
  Closing,
  Aside // you have your gun out: the view and every control are the game's, and the pages wait
};
constexpr double kThere = 0.65, kBack = 0.45; // seconds the camera takes
constexpr double kFade = 0.16;
constexpr double kBoot = 0.9;       // the first time in a shift
constexpr float kStopped = 1.5f;    // m/s: you can open it
constexpr float kDriving = 3.f;     // m/s: it closes
constexpr float kTitleH = 0.046f, kStepsH = 0.052f, kTrailH = 0.036f, kFootH = 0.028f, kRowH = 0.0350f, kLineH = 0.0225f; // of a 0.70 high screen
constexpr float kButtonH = 0.042f;
// Segoe UI's letters stand low in their line: up by this much of their size, and they're in the middle of what they're on.
constexpr float kLow = 0.224f;
constexpr float kText = 0.0190f, kSide = 0.140f, kList = 0.60f; // the tabs' share of the width; the rows' of the rest
constexpr size_t kLongest = 24;     // typed
constexpr double kAfterGun = 0.8;   // seconds after you let go of it that the MDT comes back
constexpr double kGunLongest = 20.0; // aiming for longer than this: it stays away

// The look: dark, one accent, the same colour always meaning the same thing.
constexpr uint32_t kWhite = 0xFFFFFFFF, kInk = 0xE3EAEFFF, kSoft = 0xA9BAC6FF, kDim = 0x8FA1AFFF, kAccent = 0x19A7B8FF, kOnAccent = 0x04191CFF;
constexpr uint32_t kBase = 0x0D141BFF, kBar = 0x0A1016FF, kPane = 0x121B24FF, kSideBar = 0x0F171FFF, kLine = 0x22303CFF, kPick = 0x1B3A4BFF,
                   kButton = 0x1C2934FF, kField = 0x0B1117FF, kGreen = 0x2E9D62FF, kAmber = 0xF0A93BFF, kRed = 0xD8413AFF;

constexpr uint64_t kBoneIndex = 0x3893EDB145357016ull;   // GET_ENTITY_BONE_INDEX_BY_NAME
constexpr uint64_t kBonePos = 0xCB97E35A7D305AF1ull;     // GET_WORLD_POSITION_OF_ENTITY_BONE
constexpr uint64_t kControlNormal = 0xACD84A9C13C36472ull; // GET_CONTROL_NORMAL
constexpr uint64_t kDisableControl = 0xF863094301664992ull; // DISABLE_CONTROL_ACTION
constexpr uint64_t kNearClip = 0x8D59EC9B56DBFD7Dull;    // SET_CAM_NEAR_CLIP
constexpr uint64_t kHoldControl = 0x045C4FA1175DA798ull; // SET_CONTROL_VALUE_NEXT_FRAME
constexpr uint64_t kFreeAiming = 0xB41E31626C906982ull;  // IS_PLAYER_FREE_AIMING
constexpr uint64_t kDriveBy = 0xE4070D404D3F7933ull;     // IS_PED_DOING_DRIVEBY
constexpr uint64_t kShooting = 0x32F80E5ECB9E97D7ull;    // IS_PED_SHOOTING
constexpr uint32_t kCarAim = 0x6777B840u, kGas = 0x5B9FD4E2u; // INPUT_VEH_CAR_AIM, INPUT_VEH_ACCELERATE
constexpr uint32_t kLookLeftRight = 0xA987235Fu, kLookUpDown = 0xD2047988u;
constexpr uint32_t kDefaultCamera = 0x019286A9u;         // DEFAULT_SCRIPTED_CAMERA
constexpr uint32_t kGlow = 0x6AE7842Cu;                  // screenglow_2

bool g_loaded = false, g_useCamera = true;
int g_key = 'I';
std::vector<Tab> g_tabs;
constexpr int kNoTab = -1000;
int g_tab = 0, g_wantTab = kNoTab; // the one you're going to: from the next frame on (a page can't be swapped while it's worked)
std::string g_wantMore; // the one of its own tabs to open with it
Header g_header;

State g_state = State::Closed;
double g_since = 0;             // when this state began
double g_drawnFrom = -1;        // when the picture came up (-1: not yet)
bool g_booted = false;          // this shift
double g_bootAt = 0;
Vehicle g_car;
mdtcam::Car g_spot;             // this car's laptop
bool g_flat = true;             // the panel, not the laptop
int g_cam = -1;
Pose g_from;                    // where the camera started, in the car's space
float g_correct = 1.f;          // the field of view's, once measured
int g_settled = 0;              // frames the camera has stood still
bool g_measured = false, g_corrected = false;
Rect g_rect;                    // where the screen is in the window

// The pointer.
float g_px = 0.5f, g_py = 0.4f, g_mouseX = 0.f, g_mouseY = 0.f;
bool g_seen = false, g_moved = false, g_free = false, g_wasDown = true, g_showPointer = false;
int g_away = 0, g_wheel = 0;
double g_lastInput = 0;

bool g_hosting = false;  // the menu's pages are drawn here
int g_menuOpened = 0;    // ui::opened() when that began
std::string g_page;      // the page of the last frame: a new one starts on its first row, not in its search box

// The letters on the screen, for a pad: ten to a row, and SPACE and DONE under them.
constexpr const char* kBoard[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL'", "ZXCVBNM-.\b"};
constexpr int kDoneFrom = 6; // the last row: SPACE left of this, DONE from it on
bool g_board = false;
int g_kx = 4, g_ky = 2, g_boardHold = 0;
double g_boardAt = 0;

enum class What
{
  Row,
  Less,
  More,
  Tab,
  Step, // the row of what you're doing
  Back,
  Close,
  Key // of the letters: its row * 10 + its place
};
struct Hit
{
  float x, y, w, h;
  What what;
  int index;
};
std::vector<Hit> g_hits, g_nextHits;
int g_over = -1; // of g_hits
int g_depth = 1; // pages open in this tab
bool g_drew = false; // this frame

// ---- Drawing: everything goes through these, so that it can be drawn again while the main script waits ----
struct Cmd
{
  enum Kind
  {
    kRect,
    kText,
    kPoly,
    kLine,
    kPicture, // of cards.cpp, by its name
    kPlate    // a license plate: what's on it, and its design
  } kind;
  float a = 0, b = 0, c = 0, d = 0, e = 0;
  uint32_t color = 0;
  int align = 0, font = 0;
  std::string text, design;
  std::vector<float> points;
};
std::vector<Cmd> g_cmds;
float g_alpha = 1.f, g_k = 1.f; // the fade; the screen's height over 0.70

void run(const Cmd& c)
{
  switch (c.kind)
  {
  case Cmd::kRect: drawRect(c.a, c.b, c.c, c.d, c.color); break;
  case Cmd::kText:
    if (c.font)
      drawTextFont(c.text.c_str(), c.a, c.b, c.c, c.color, c.align, c.font);
    else
      drawText(c.text.c_str(), c.a, c.b, c.c, c.color, c.align);
    break;
  case Cmd::kPoly: drawPoly(c.points.data(), int(c.points.size() / 2), c.color); break;
  case Cmd::kLine: drawLine(c.a, c.b, c.c, c.d, c.e, c.color); break;
  case Cmd::kPicture: cards::picture(c.text, c.a, c.b, c.c, c.d, float(c.color & 0xFF) / 255.f); break;
  case Cmd::kPlate:
  {
    hud::PlateCard p;
    p.text = c.text, p.design = c.design;
    if (cards::plate(p, c.a, c.b, c.c, c.d, c.e, float(c.color & 0xFF) / 255.f))
      break;
    // Without its pictures: the letters on white.
    const uint32_t alpha = c.color & 0xFF;
    drawRect(c.a, c.b, c.c, c.d, 0xF2F4F500u | alpha);
    drawTextFont(c.text.c_str(), c.a + c.c * 0.5f, c.b + c.d * 0.24f, c.d * 0.55f, 0x1D6B3C00u | alpha, 1, 2);
    break;
  }
  }
}

void put(Cmd c)
{
  const uint32_t alpha = uint32_t(float(c.color & 0xFF) * g_alpha);
  if (!alpha)
    return;
  c.color = (c.color & 0xFFFFFF00u) | alpha;
  run(c);
  g_cmds.push_back(std::move(c));
}

void rect(float x, float y, float w, float h, uint32_t color)
{
  Cmd c{Cmd::kRect};
  c.a = x, c.b = y, c.c = w, c.d = h, c.color = color;
  put(std::move(c));
}

void text(const std::string& s, float x, float y, float size, uint32_t color, int align = 0, int font = 0)
{
  if (s.empty())
    return;
  Cmd c{Cmd::kText};
  c.a = x, c.b = y, c.c = size, c.color = color, c.align = align, c.font = font, c.text = s;
  put(std::move(c));
}

void poly(std::vector<float> points, uint32_t color)
{
  Cmd c{Cmd::kPoly};
  c.points = std::move(points), c.color = color;
  put(std::move(c));
}

void line(float x1, float y1, float x2, float y2, float width, uint32_t color)
{
  Cmd c{Cmd::kLine};
  c.a = x1, c.b = y1, c.c = x2, c.d = y2, c.e = width, c.color = color;
  put(std::move(c));
}

float windowAspect() // width over height
{
  static float s_aspect = 16.f / 9.f;
  static double s_next = 0;
  const double now = core::now();
  if (now >= s_next)
  {
    s_next = now + 1.0;
    DWORD pid = 0;
    const HWND fg = GetForegroundWindow();
    if (fg)
      GetWindowThreadProcessId(fg, &pid);
    RECT r{};
    if (fg && pid == GetCurrentProcessId() && GetClientRect(fg, &r) && r.right > 0 && r.bottom > 0)
      s_aspect = float(r.right) / float(r.bottom);
  }
  return s_aspect;
}

void rounded(float x, float y, float w, float h, float r, uint32_t color)
{
  const float rw = std::min(r / windowAspect(), w * 0.5f), rh = std::min(r, h * 0.5f);
  const float cx[4] = {x + w - rw, x + rw, x + rw, x + w - rw}, cy[4] = {y + rh, y + rh, y + h - rh, y + h - rh};
  std::vector<float> p;
  p.reserve(40);
  for (int i = 0; i < 20; ++i)
  {
    const float a = 1.5707963f * float(i / 5) + 1.5707963f * float(i % 5) / 4.f;
    p.push_back(cx[i / 5] + std::cos(a) * rw);
    p.push_back(cy[i / 5] - std::sin(a) * rh);
  }
  poly(std::move(p), color);
}

// ---- Text, measured once ----
struct Measured
{
  std::unordered_map<std::string, float> words;
  std::unordered_map<std::string, menurows::Row> rows;
  std::unordered_map<std::string, std::vector<std::string>> texts;
  float check = -1.f;
};
Measured g_text;

float measure(const std::string& s, float size)
{
  const std::string key = core::fmt("%.5f|", size) + s;
  const auto it = g_text.words.find(key);
  if (it != g_text.words.end())
    return it->second;
  const float w = getTextWidth(s.c_str(), size);
  return g_text.words[key] = w > 0.f ? w : langrules::width(s) * size * 0.31f;
}

menurows::Measure measureAt(float size)
{
  return [size](const std::string& s) { return measure(s, size); };
}

void measuredTick()
{
  const float now = getTextWidth("Leonida 0123", kText);
  if (std::fabs(now - g_text.check) > 1e-6f || g_text.words.size() > 5000 || g_text.rows.size() > 600 || g_text.texts.size() > 300)
    g_text = Measured{};
  g_text.check = now;
}

const std::vector<std::string>& wrapped(const std::string& s, float size, float width)
{
  const std::string key = core::fmt("%.5f|%.4f|", size, width) + s;
  const auto it = g_text.texts.find(key);
  return it != g_text.texts.end() ? it->second : g_text.texts[key] = menurows::wrap(s, width, measureAt(size));
}

const menurows::Row& rowOf(const std::string& label, const std::string& value, float fixed, float room, float size)
{
  const std::string key = core::fmt("%.4f|%.4f|%.5f|", fixed, room, size) + label + '\x1f' + value;
  const auto it = g_text.rows.find(key);
  return it != g_text.rows.end() ? it->second
                                 : g_text.rows[key] = menurows::row(label, value, fixed, room, 0.010f, measureAt(size));
}

// On one line, shortened when it has to be, on whole characters.
std::string fit(std::string s, float size, float width)
{
  if (measure(s, size) <= width)
    return s;
  while (!s.empty() && measure(s + "...", size) > width)
  {
    size_t n = s.size() - 1;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80)
      --n;
    s.erase(n);
  }
  return s + "...";
}

// ---- The camera ----
V of(Vector3 v)
{
  return {v.x, v.y, v.z};
}

struct Axes
{
  V at, right, ahead, up;
};
Axes axesOf(const Vehicle& v)
{
  Axes a;
  a.at = of(game::offset(v, 0.f, 0.f, 0.f));
  a.right = of(game::offset(v, 1.f, 0.f, 0.f)) - a.at;
  a.ahead = of(game::offset(v, 0.f, 1.f, 0.f)) - a.at;
  a.up = of(game::offset(v, 0.f, 0.f, 1.f)) - a.at;
  return a;
}
V outOf(const Axes& a, V d) // a direction, from the car's space to the world's
{
  return a.right * d.x + a.ahead * d.y + a.up * d.z;
}
V into(const Axes& a, V d)
{
  return {mdtcam::dot(d, a.right), mdtcam::dot(d, a.ahead), mdtcam::dot(d, a.up)};
}

bool cameraThere()
{
  static int ok = -1;
  if (ok < 0)
  {
    ok = 1;
    for (uint64_t h : {0x15B993B9A8320786ull, 0x9EC7FF3778D6A435ull, 0x611B6219061182BEull, 0xF52878E69C20597Eull,
                       0x77262BD6D89991A6ull, 0x1B6BD1B0CCD7EE98ull, 0x2802AEBAB1981F49ull, 0x3AC92C60BBEA0759ull,
                       0xE391F2AC5DB3E2CBull, 0xF467A691A6ACDFDFull, 0xA7D6A859FDAD2D4Aull, 0x311391AF095691A5ull})
      if (!game::has(h))
        ok = 0;
    if (!ok)
      core::log("mdt: a camera function is missing: the MDT is always the panel");
  }
  return ok == 1;
}

void aim(const Pose& p)
{
  if (g_cam < 0 || !game::exists(g_car))
    return;
  const Axes a = axesOf(g_car);
  const V at = a.at + outOf(a, p.at);
  Pose w;
  w.fwd = mdtcam::unit(outOf(a, p.fwd));
  w.up = mdtcam::unit(outOf(a, p.up));
  const V r = mdtcam::angles(w);
  static const bool s_radians = [] {
    const float f = CAM::GET_GAMEPLAY_CAM_FOV();
    core::log("mdt: the game's own field of view reads %.2f", f);
    return f > 0.f && f < 3.2f;
  }();
  CAM::SET_CAM_COORD(g_cam, game::vec(at.x, at.y, at.z), FALSE);
  CAM::SET_CAM_ROT(g_cam, game::vec(game::degreesToRot(r.x), game::degreesToRot(r.y), game::degreesToRot(r.z)), 2, FALSE);
  CAM::SET_CAM_FOV(g_cam, s_radians ? p.fov * 0.01745329f : p.fov);
}

// Your eyes as the game shows them in first person, else the driver's.
Pose startPose()
{
  Pose p = mdtcam::eyes(g_spot);
  const float before = p.fov;
  game::camForward(); // (the game's unit for angles is learned from it)
  if (!CAM::IS_FIRST_PERSON_CAMERA_ACTIVE(TRUE, TRUE, FALSE))
    return p;
  const Axes a = axesOf(g_car);
  const V at = into(a, of(CAM::GET_GAMEPLAY_CAM_COORD()) - a.at);
  if (mdtcam::length(at - p.at) > 0.6f)
    return p; // that isn't the driver's head
  const Vector3 rot = CAM::GET_GAMEPLAY_CAM_ROT(2);
  const float rad = 0.01745329f, pitch = game::rotToDegrees(rot.x) * rad, yaw = game::rotToDegrees(rot.z) * rad;
  const V fwd{-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
  const V right = mdtcam::unit(mdtcam::cross(fwd, V{0.f, 0.f, 1.f}));
  p.at = at;
  p.fwd = mdtcam::unit(into(a, fwd));
  p.up = mdtcam::unit(into(a, mdtcam::cross(right, fwd)));
  float fov = CAM::GET_GAMEPLAY_CAM_FOV();
  fov = fov > 0.f && fov < 3.2f ? fov * 57.29578f : fov;
  p.fov = fov > 15.f && fov < 100.f ? fov : before;
  return p;
}

bool startCamera()
{
  const mdtcam::Car* spot = g_useCamera ? mdtcam::car(game::model(g_car)) : nullptr;
  if (!spot || !cameraThere())
  {
    core::log("mdt: %s: shown as a panel", !g_useCamera ? "the camera is off in vcpdfr.ini" : !spot ? "no laptop known in this car" : "no camera");
    return false;
  }
  g_spot = *spot;
  // Where the laptop really is, should the game tell.
  if (game::has(kBoneIndex) && game::has(kBonePos))
  {
    const int bone = vh::invoke<int>(kBoneIndex, g_car, kGlow);
    if (bone < 0)
    {
      core::log("mdt: this car has no laptop in it: shown as a panel");
      return false;
    }
    {
      const Axes a = axesOf(g_car);
      const V off = into(a, of(vh::invoke<Vector3>(kBonePos, g_car, int32_t(bone))) - a.at) - g_spot.bone;
      core::log("mdt: the laptop's own bone is %.0f cm from where it should be", mdtcam::length(off) * 100.f);
      if (mdtcam::length(off) > 0.01f && mdtcam::length(off) < 0.3f)
        g_spot.middle = g_spot.middle + off;
    }
  }
  g_from = startPose();
  g_cam = CAM::CREATE_CAMERA(kDefaultCamera, FALSE);
  if (g_cam < 0)
  {
    core::log("mdt: the game made no camera: shown as a panel");
    return false;
  }
  aim(g_from);
  if (game::has(kNearClip))
    CAM::SET_CAM_NEAR_CLIP(g_cam, 0.05f);
  CAM::SET_CAM_ACTIVE(g_cam, TRUE);
  CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
  core::log("mdt: at the laptop of a %s: camera %d, from %.2f %.2f %.2f to %.2f %.2f %.2f of the car", g_spot.name, g_cam,
            g_from.at.x, g_from.at.y, g_from.at.z, mdtcam::facing(g_spot).at.x, mdtcam::facing(g_spot).at.y,
            mdtcam::facing(g_spot).at.z);
  return true;
}

void endCamera()
{
  if (g_cam < 0)
    return;
  CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
  CAM::SET_CAM_ACTIVE(g_cam, FALSE);
  CAM::DESTROY_CAM(g_cam, FALSE);
  g_cam = -1;
}

// The panel: as big as the laptop's screen will be.
Rect panelRect()
{
  Rect r;
  r.h = mdtcam::kFill;
  r.w = std::min(0.96f, r.h * mdtcam::kWide / mdtcam::kTall / windowAspect());
  r.x = 0.5f - r.w * 0.5f;
  r.y = mdtcam::kMiddle - r.h * 0.5f;
  return r;
}

// The camera is there: where is the display on screen? TRUE once that's settled one way or the other.
bool measureScreen()
{
  const Rect want = panelRect();
  const Axes a = axesOf(g_car);
  V corner[4];
  mdtcam::corners(g_spot, corner);
  float x[4], y[4];
  bool seen = true;
  for (int i = 0; i < 4; ++i)
  {
    const V w = a.at + outOf(a, corner[i]);
    seen = game::screenPos(game::vec(w.x, w.y, w.z), &x[i], &y[i]) && seen;
  }
  const bool rendering = CAM::IS_CAM_RENDERING(g_cam) != FALSE;
  float off = 1.f;
  const Rect r = seen ? mdtcam::upright(x, y, &off) : Rect{};
  core::log("mdt: the screen is at x %.3f..%.3f y %.3f..%.3f (should be %.3f..%.3f, %.3f..%.3f), %.3f out of square, camera %s",
            r.x, r.x + r.w, r.y, r.y + r.h, want.x, want.x + want.w, want.y, want.y + want.h, off,
            rendering ? "showing" : "not showing");
  const bool sane = seen && off < 0.03f && r.w > 0.2f && r.h > 0.25f && r.x > -0.02f && r.y > -0.02f && r.x + r.w < 1.02f &&
                    r.y + r.h < 1.02f;
  const float size = r.h / mdtcam::kFill;
  if (seen && off < 0.06f && !g_corrected && size > 0.2f && size < 4.f && std::fabs(size - 1.f) > 0.04f)
  {
    g_corrected = true;
    g_correct = size;
    core::log("mdt: it's %.2f times the size it should be: the field of view is corrected", size);
    g_settled = 0;
    return false;
  }
  if (sane)
    g_rect = r;
  else
  {
    core::log("mdt: that can't be right: shown as a panel");
    endCamera();
    g_flat = true;
    g_rect = want;
  }
  return true;
}

// ---- Opening and closing ----
// Why it can't be used now ("" when it can). OPEN: it's up already.
std::string blocked(bool open)
{
  const Ped me = game::me();
  if (!duty::on())
    return "Go on duty first to use the MDT.";
  if (!game::exists(me) || game::dead(me))
    return "You're down.";
  const Vehicle car = game::inVehicle(me) ? game::vehicleOf(me) : Vehicle{};
  if (!game::exists(car) || !(lightbar::policeCar(car) || fleet::madeHere(car) || car == duty::patrolCar()) ||
      game::driverOf(car) != me)
    return "The MDT is the laptop in your patrol car: sit at the wheel to use it.";
  if (open && car != g_car)
    return "You changed cars.";
  if (game::speed(car) > (open ? kDriving : kStopped))
    return "Stop the car to use the MDT.";
  return "";
}

void showTab(int i)
{
  if (g_tabs.empty())
    return;
  g_tab = (i % int(g_tabs.size()) + int(g_tabs.size())) % int(g_tabs.size());
  g_page.clear();
  ui::dropPages();
  const Tab& tab = g_tabs[size_t(g_tab)];
  if (tab.more.empty())
    return tab.open();
  ui::push({tab.name, [i = g_tab](ui::Items& items) {
              for (const Tab& t : g_tabs[size_t(i)].more)
              {
                ui::Item it = ui::link(t.name, "", t.open);
                const int n = t.count ? t.count() : 0;
                if (n > 0)
                  it.value = [n] { return std::to_string(n); };
                items.push_back(it);
              }
            }});
  if (g_wantMore.empty())
    return;
  for (const Tab& t : tab.more)
    if (t.name == g_wantMore)
      t.open();
  g_wantMore.clear();
}

void start(State s, double now)
{
  g_state = s;
  g_since = now;
}

void hostOn(bool on);

// At once: no camera on its way back.
void drop()
{
  if (g_state == State::Closed)
    return;
  endCamera();
  if (g_hosting && ui::isOpen())
    ui::close();
  hostOn(false);
  ui::dropParked();
  g_cmds.clear();
  g_hits.clear();
  g_state = State::Closed;
}

// MENU: the police menu was just opened, and stays.
void shut(const std::string& why, double now, bool menu = false)
{
  if (g_state == State::Aside)
  {
    core::log("mdt: closed: %s", why.c_str());
    return drop();
  }
  if (g_state != State::Opening && g_state != State::On)
    return;
  core::log("mdt: closed: %s", why.c_str());
  hostOn(false);
  if (!menu && ui::isOpen())
    ui::close();
  g_hits.clear();
  if (g_cam < 0)
  {
    g_cmds.clear();
    g_state = State::Closed;
    return;
  }
  start(State::Closing, now);
}

// ---- Your gun ----
struct Gun
{
  bool right = false;    // the right mouse button
  bool aiming = false;   // the game says so
  bool shooting = false;
  bool fire = false;     // RB, which fires in a car
  bool wheel = false;    // LB, the weapon wheel
  bool chord = false;    // the d-pad, A or B: with LT or LB held that's a command, of VCPDFR's or another plugin's
  bool trigger = false;  // you pulled it, as far as that can be told
};
Gun gun()
{
  Gun g;
  auto yes = [](uint64_t v) { return (v & 0xFF) != 0; };
  const Ped me = game::me();
  g.aiming = (game::has(kFreeAiming) && yes(vh::invoke<uint64_t>(kFreeAiming, game::playerId()))) ||
             (game::has(kDriveBy) && yes(vh::invoke<uint64_t>(kDriveBy, me)));
  g.shooting = game::has(kShooting) && yes(vh::invoke<uint64_t>(kShooting, me));
  VhMouse m{};
  m.size = sizeof(m);
  const bool mouse = getMouseState(&m) && m.inside;
  g.right = mouse && (m.buttons & 2);
  VhPad p{};
  if (!input::keyboardEcho() && getPadState(&p)) // (VODKA turns keys into pad buttons too)
  {
    g.fire = (p.buttons & 0x0200) != 0;
    g.wheel = (p.buttons & 0x0100) != 0;
    g.chord = (p.buttons & 0x300F) != 0;
  }
  g.trigger = g.shooting || g.fire || (g.right && (m.buttons & 1));
  return g;
}

// Something that has to be on for a while, from when it's switched on: what was on already doesn't count.
struct Held
{
  double at = -2; // -1: off, -2: on, not counted
  bool tick(bool on, double now, double seconds)
  {
    if (!on)
      at = -1;
    else if (at == -1)
      at = now;
    return at >= 0 && now - at >= seconds;
  }
};
struct Reach
{
  Held right, aiming, shooting, fire, wheel;
} g_reach;

// You reach for it: with what (nullptr: no).
const char* reaching(double now)
{
  const Gun g = gun();
  if (g.chord)
    g_reach.aiming.at = g_reach.wheel.at = -2; // LT or LB is held for that
  const bool right = g_reach.right.tick(g.right, now, 0), shooting = g_reach.shooting.tick(g.shooting, now, 0);
  const bool fire = g_reach.fire.tick(g.fire, now, 0), aiming = g_reach.aiming.tick(g.aiming, now, 0.25);
  const bool wheel = g_reach.wheel.tick(g.wheel, now, 0.35);
  return right ? "the right mouse button" : fire ? "you fire" : shooting ? "you're shooting" : aiming ? "you aim"
         : wheel ? "the weapon wheel" : nullptr;
}

double g_gunAt = 0;       // the last time it was in use
bool g_fired = false, g_holdAim = false, g_saidAim = false;

// The game's own view at once. The MDT's camera goes a moment later: the game glides away from it.
void stepAside(const char* why, double now)
{
  core::log("mdt: out of your way: %s", why);
  ui::park();
  hostOn(false);
  g_hits.clear();
  g_cmds.clear();
  g_gunAt = now;
  g_fired = g_saidAim = false;
  g_holdAim = gun().right;
  if (g_cam >= 0)
    CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 150, TRUE, FALSE, 0);
  start(State::Aside, now);
}

void begin(double now);

void aside(double now)
{
  if (g_cam >= 0 && now - g_since > 0.3)
  {
    CAM::SET_CAM_ACTIVE(g_cam, FALSE);
    CAM::DESTROY_CAM(g_cam, FALSE);
    g_cam = -1;
  }
  const Gun g = gun();
  // The press that got you here was kept from the game like every click on the MDT, so it doesn't know the button is down:
  // aiming is held for it until you let go.
  g_holdAim = g_holdAim && g.right;
  if (g_holdAim && game::has(kHoldControl))
    vh::invoke<void>(kHoldControl, int32_t(0), kCarAim, 1.f);
  if (g.right || g.aiming || g.fire || g.wheel || g.shooting)
    g_gunAt = now;
  g_fired = g_fired || g.trigger;
  if (!g_saidAim && now - g_since > 0.5)
  {
    g_saidAim = true;
    core::log("mdt: half a second later the game says you're %s", g.aiming ? "aiming" : "not aiming");
  }
  const std::string why = blocked(false);
  if (!why.empty())
    shut(why, now);
  else if (ui::isOpen())
    shut("the police menu was opened", now, true);
  else if (now - g_since > kGunLongest)
    shut("you still have your gun out", now);
  else if (now - g_gunAt > kAfterGun)
  {
    if (g_fired)
      shut("you fired", now);
    else if (ui::unpark())
    {
      core::log("mdt: back");
      begin(now);
    }
    else
      shut("its pages are gone", now);
  }
}

bool drivingOff()
{
  if (!game::has(kControlNormal) || game::speed(g_car) < 0.8f)
    return false;
  const float gas = vh::invoke<float>(kControlNormal, int32_t(0), kGas);
  return std::isfinite(gas) && gas > 0.3f;
}

// ---- What you do ----
void lookAxes(float* x, float* y)
{
  float to[2] = {0.f, 0.f};
  if (game::has(kControlNormal))
    for (int i = 0; i < 2; ++i)
    {
      const float v = vh::invoke<float>(kControlNormal, int32_t(0), i ? kLookUpDown : kLookLeftRight);
      to[i] = std::isfinite(v) ? v : 0.f;
    }
  // A pad's stick: slow near its middle to hit a row, quick when it's pushed over.
  VhPad p{};
  if (getPadState(&p))
  {
    const float x = float(p.thumbRX) / 32767.f, y = float(-p.thumbRY) / 32767.f, l = std::sqrt(x * x + y * y);
    if (l > 0.2f)
    {
      const float t = std::min(1.f, (l - 0.2f) / 0.75f), speed = 0.12f + 1.25f * t * t;
      to[0] = x / l * speed, to[1] = y / l * speed;
    }
  }
  if (game::has(kDisableControl))
    for (uint32_t c : {kLookLeftRight, kLookUpDown})
      vh::invoke<void>(kDisableControl, int32_t(0), c, TRUE);
  *x = to[0], *y = to[1];
}

// The pointer goes by the mouse's own cursor, or (while the game holds that in the middle) by the camera's controls.
// Returns the wheel's notches; *moved: it did; *click: the button went down.
int pointer(double now, bool* moved, bool* click)
{
  const float dt = float(std::max(0.0, std::min(0.1, now - g_lastInput)));
  g_lastInput = now;
  float lx, ly;
  lookAxes(&lx, &ly);
  VhMouse m{};
  m.size = sizeof(m);
  int notches = 0;
  bool cursor = false;
  *moved = *click = false;
  if (getMouseState(&m))
  {
    cursor = g_seen && m.inside && std::fabs(m.x - g_mouseX) + std::fabs(m.y - g_mouseY) > 0.0005f;
    g_moved = g_moved || cursor;
    const float off = std::fabs(m.x - 0.5f) + std::fabs(m.y - 0.5f);
    if (off < 0.01f)
      g_away = 0, g_free = g_free && !cursor; // put back in the middle: it's held (or you're only passing)
    else if (g_moved && m.inside && off > 0.1f && ++g_away >= 3 && !g_free)
      g_free = cursor = true;
    if (g_seen)
      notches = m.wheel / 120 - g_wheel;
    g_seen = true;
    g_mouseX = m.x, g_mouseY = m.y, g_wheel = m.wheel / 120;
    const bool down = (m.buttons & 1) != 0;
    *click = down && !g_wasDown;
    g_wasDown = down;
  }
  if (g_free && cursor)
    g_px = m.x, g_py = m.y, *moved = true;
  else if (!g_free && std::fabs(lx) + std::fabs(ly) > 0.01f)
  {
    g_px += std::max(-1.4f, std::min(1.4f, lx)) * dt / windowAspect();
    g_py += std::max(-1.4f, std::min(1.4f, ly)) * dt;
    *moved = true;
  }
  g_px = std::max(g_rect.x, std::min(g_rect.x + g_rect.w - 0.0005f, g_px));
  g_py = std::max(g_rect.y, std::min(g_rect.y + g_rect.h - 0.0005f, g_py));
  g_showPointer = g_showPointer || *moved || *click;
  return notches;
}

void removeLast(std::string* s)
{
  while (!s->empty())
  {
    const bool more = (static_cast<unsigned char>(s->back()) & 0xC0) == 0x80;
    s->pop_back();
    if (!more)
      break;
  }
}

bool ready(double now) // up and running
{
  return g_state == State::On && g_drawnFrom >= 0 && now - g_bootAt >= (g_booted ? 0.0 : kBoot);
}

// One letter, digit or '\b' into a box.
void type(std::string* s, char c)
{
  if (c == '\b')
    return removeLast(s);
  const bool plain = std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '\'' || c == '.';
  if (plain && s->size() < kLongest && !(c == ' ' && s->empty()))
    *s += char(std::toupper(static_cast<unsigned char>(c)));
}

// The first row after I that isn't a heading (I: there's none).
int rowAfter(const ui::Items& items, int i)
{
  for (int k = i + 1; k < int(items.size()); ++k)
    if (!items[size_t(k)].header)
      return k;
  return i;
}

void pressKey(int key, const ui::Items& items, int* sel)
{
  g_ky = key / 10, g_kx = key % 10;
  if (g_ky < 4)
    type(items[size_t(*sel)].text, kBoard[g_ky][g_kx]);
  else if (g_kx < kDoneFrom)
    type(items[size_t(*sel)].text, ' ');
  else
  {
    g_board = false;
    *sel = rowAfter(items, *sel); // what it found
  }
  radio::sfx(radio::Sfx::Move);
}

// The d-pad on the letters. Sideways goes on while it's held, as up and down do by themselves.
void boardKeys(const VhPad& pad, double now, input::Nav* in)
{
  int dx = int(in->right) - int(in->left);
  const int hold = (pad.buttons & 0x0008) || pad.thumbLX > 20000 ? 1 : (pad.buttons & 0x0004) || pad.thumbLX < -20000 ? -1 : 0;
  if (!hold || hold != g_boardHold)
    g_boardHold = hold, g_boardAt = now + 0.35;
  else if (now >= g_boardAt)
    dx = hold, g_boardAt = now + 0.09;
  const int dy = in->downN - in->upN;
  if (dx || dy)
    radio::sfx(radio::Sfx::Move);
  g_ky = ((g_ky + dy) % 5 + 5) % 5;
  if (g_ky == 4 && dx)
    g_kx = g_kx < kDoneFrom ? 8 : 2; // SPACE and DONE, the two there are
  else
    g_kx = ((g_kx + dx) % 10 + 10) % 10;
  in->up = in->down = in->left = in->right = false;
  in->upN = in->downN = 0;
}

void onInput(const ui::Items& items, int* sel, input::Nav* in)
{
  const double now = core::now();
  const std::string typed = input::typed();
  const bool key = input::keyPressed(g_key);
  int turn = int(input::keyPressed(VK_TAB)) + int(input::keyPressed(VK_NEXT)) - int(input::keyPressed(VK_PRIOR));
  VhPad pad{};
  getPadState(&pad);
  if (!ready(now))
  {
    const bool back = in->back;
    *in = input::Nav{};
    input::setTyping(false);
    if (back || (key && g_state == State::On))
      shut("you closed it", now);
    return;
  }
  auto isBox = [&](int i) { return i >= 0 && i < int(items.size()) && items[size_t(i)].text; };
  if (in->pad && (pad.buttons & 0x0100))
    *in = input::Nav{}; // LB and the d-pad, A or B: a siren plugin's
  const std::string page = std::to_string(g_tab) + "|" + ui::pageTitle();
  if (page != g_page)
  {
    g_page = page;
    if (isBox(*sel))
      *sel = rowAfter(items, *sel); // your keys stay yours until you go to the box
  }
  g_board = g_board && isBox(*sel);
  if (!isBox(*sel) && key)
    return shut("you closed it", now);
  // The letters for a pad.
  if (g_board)
  {
    if (in->up || in->down || in->left || in->right)
      g_showPointer = false;
    boardKeys(pad, now, in);
    if (in->back)
      g_board = in->back = false, radio::sfx(radio::Sfx::Back);
  }
  if (in->up || in->down || in->left || in->right)
    g_showPointer = false;
  if (isBox(*sel))
    for (char c : typed)
      type(items[size_t(*sel)].text, c);

  // The mouse.
  bool moved = false, click = false;
  const int wheel = pointer(now, &moved, &click);
  g_over = -1;
  for (int i = int(g_hits.size()) - 1; i >= 0 && g_over < 0; --i)
  {
    const Hit& h = g_hits[size_t(i)];
    if (g_showPointer && g_px >= h.x && g_px < h.x + h.w && g_py >= h.y && g_py < h.y + h.h)
      g_over = i;
  }
  const Hit* over = g_over >= 0 ? &g_hits[size_t(g_over)] : nullptr;
  // A on a pad clicks what its pointer is on; without the pointer it's for the highlighted row, or letter.
  const bool thumb = in->ok && in->pad;
  if (thumb && over)
    click = true, in->ok = false;
  else if (in->ok && g_board)
  {
    in->ok = false;
    pressKey(g_ky * 10 + g_kx, items, sel);
  }
  else if (in->ok && isBox(*sel))
  {
    in->ok = false;
    if (thumb)
      g_board = true, radio::sfx(radio::Sfx::Select);
    else
      *sel = rowAfter(items, *sel), radio::sfx(radio::Sfx::Move);
  }
  const bool row = over && (over->what == What::Row || over->what == What::Less || over->what == What::More) &&
                   over->index < int(items.size()) && !items[size_t(over->index)].header;
  if (row && ((moved && !g_board) || click))
    *sel = over->index;
  if (over && over->what == What::Key && moved)
    g_ky = over->index / 10, g_kx = over->index % 10;
  if (click && over)
    switch (over->what)
    {
    case What::Row:
      if (row && !items[size_t(over->index)].text)
      {
        if (items[size_t(over->index)].select)
          in->ok = true;
        else if (items[size_t(over->index)].adjust)
          in->right = true;
      }
      else if (row && thumb)
        g_board = true, radio::sfx(radio::Sfx::Select);
      break;
    case What::Key:
      if (g_board && isBox(*sel))
        pressKey(over->index, items, sel);
      break;
    case What::Less: in->left = row; break;
    case What::More: in->right = row; break;
    case What::Tab: g_wantTab = over->index; break;
    case What::Step:
      if (over->index < int(g_header.steps.size()))
        if (const auto press = g_header.steps[size_t(over->index)].press)
          press(), radio::sfx(radio::Sfx::Select);
      break;
    case What::Back: in->back = g_depth > 1; break;
    case What::Close: return shut("you closed it", now);
    }
  if (wheel > 0 && !g_board)
    in->up = true, in->upN += wheel;
  else if (wheel < 0 && !g_board)
    in->down = true, in->downN -= wheel;

  // Left and right change the tab, or the row's own value; left goes back from a page further in.
  const bool own = *sel >= 0 && *sel < int(items.size()) && items[size_t(*sel)].adjust;
  if (!own && (in->left || in->right))
  {
    if (g_depth <= 1)
      turn += in->right ? 1 : -1;
    else if (in->left)
      in->back = true;
    in->left = in->right = false;
  }
  if (turn)
    g_wantTab = g_tab + (turn > 0 ? 1 : -1);
  input::setTyping(isBox(*sel) && !in->up && !in->down && !turn);
}

// A click on the screen mustn't fire your gun, and these keys and buttons work the pages. Everything else is yours.
void block()
{
  blockGameInput(VH_BLOCK_MOUSE | (input::typing() ? VH_BLOCK_KEYBOARD : 0));
  input::keepPad();
  if (!input::typing())
    for (int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_ESCAPE, VK_TAB, VK_PRIOR, VK_NEXT, VK_NUMPAD0,
                   VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD8, g_key})
      if (vk)
        blockGameKey(vk);
}

// ---- The picture ----
void hit(float x, float y, float w, float h, What what, int index = 0)
{
  g_nextHits.push_back({x, y, w, h, what, index});
}

bool overIt(What what, int index)
{
  return g_over >= 0 && g_over < int(g_hits.size()) && g_hits[size_t(g_over)].what == what && g_hits[size_t(g_over)].index == index;
}

void background(const Rect& r)
{
  const float edge = 0.006f, ew = edge / windowAspect();
  if (g_flat)
  {
    rounded(r.x - ew * 2.f + 0.004f, r.y - edge * 2.f + 0.008f, r.w + ew * 4.f, r.h + edge * 5.f, 0.014f, 0x00000080);
    rounded(r.x - ew * 2.f, r.y - edge * 2.f, r.w + ew * 4.f, r.h + edge * 5.f, 0.014f, 0x15181DFF);
  }
  else
    rect(r.x - ew * 0.5f, r.y - edge * 0.5f, r.w + ew, r.h + edge, 0x050608FF);
  rect(r.x, r.y, r.w, r.h, kBase);
}

// Light on the glass, over everything.
void glass(const Rect& r)
{
  poly({r.x + r.w * 0.56f, r.y, r.x + r.w * 0.80f, r.y, r.x + r.w * 0.52f, r.y + r.h, r.x + r.w * 0.28f, r.y + r.h}, 0xFFFFFF05);
  poly({r.x + r.w * 0.84f, r.y, r.x + r.w * 0.90f, r.y, r.x + r.w * 0.62f, r.y + r.h, r.x + r.w * 0.56f, r.y + r.h}, 0xFFFFFF04);
}

void bootScreen(const Rect& r, double now)
{
  const float k = g_k, t = std::min(1.f, float((now - g_bootAt) / kBoot));
  const float cx = r.x + r.w * 0.5f, y = r.y + r.h * 0.38f;
  text(lang::tr(g_header.department), cx, y, 0.034f * k, kWhite, 1, 2);
  text(lang::tr("Mobile data terminal"), cx, y + 0.044f * k, 0.0175f * k, kSoft, 1);
  const float w = r.w * 0.26f;
  rounded(cx - w * 0.5f, y + 0.086f * k, w, 0.005f * k, 0.0025f * k, kLine);
  rounded(cx - w * 0.5f, y + 0.086f * k, std::max(0.004f, w * t), 0.005f * k, 0.0025f * k, kAccent);
  text(lang::tr(t < 0.5f ? "Connecting to " + g_header.unit + " dispatch" : "Signed in as " + g_header.callsign), cx, y + 0.104f * k, 0.0155f * k, kDim, 1);
}

void titleBar(const Rect& r)
{
  const float k = g_k, h = kTitleH * k, y = r.y, size = 0.0170f * k, ty = y + (h - size) * 0.5f - size * kLow;
  rect(r.x, y, r.w, h, kBar);
  // From the right: close, the shift's clock, your status when it's none of the buttons'.
  const std::string closing = lang::tr("Close");
  const float bw = measure(closing, size) + 0.018f, bx = r.x + r.w - bw - 0.007f;
  rounded(bx, y + 0.008f * k, bw, h - 0.016f * k, 0.006f * k, overIt(What::Close, 0) ? kRed : kButton);
  text(closing, bx + bw * 0.5f, ty, size, kWhite, 1);
  hit(bx - 0.004f, y, r.x + r.w - bx + 0.004f, h, What::Close);
  float right = bx - 0.012f;
  text(g_header.shift, right, ty, size, kInk, 2);
  right -= measure(g_header.shift, size) + 0.006f;
  const std::string on = lang::tr("On duty");
  text(on, right, ty, size, kDim, 2);
  right -= measure(on, size) + 0.014f;
  bool lit = false;
  for (const Step& s : g_header.steps)
    lit = lit || s.on || s.ask;
  if (!lit && !g_header.state.empty())
  {
    const std::string state = lang::tr(g_header.state);
    const float cs = 0.0150f * k, cw = measure(state, cs) + 0.014f, ch = 0.025f * k;
    rounded(right - cw, y + (h - ch) * 0.5f, cw, ch, 0.005f * k, g_header.color);
    text(state, right - cw * 0.5f, y + (h - cs) * 0.5f - cs * kLow, cs, 0x08101FFF, 1);
    right -= cw + 0.012f;
  }
  const float x = r.x + 0.011f, ds = 0.0205f * k, cw = measure(g_header.callsign, size);
  const std::string dept = fit(lang::tr(g_header.department), ds, std::max(0.f, right - x - cw - 0.012f));
  text(dept, x, y + (h - ds) * 0.5f - ds * kLow, ds, kWhite);
  text(g_header.callsign, x + measure(dept, ds) + 0.012f, ty, size, kDim);
}

// What you're doing, as buttons: the one it is now is lit, and the ones you can press stand out from the rest.
void steps(const Rect& r)
{
  const float k = g_k, h = kStepsH * k, y = r.y + kTitleH * k, size = 0.0175f * k;
  rect(r.x, y, r.w, h, kPane);
  rect(r.x, y + h - 0.0010f, r.w, 0.0010f, kLine);
  const int n = int(g_header.steps.size());
  if (!n)
    return;
  const float gap = 0.0045f, left = r.x + 0.011f, w = (r.w - 0.022f - gap * float(n - 1)) / float(n);
  for (int i = 0; i < n; ++i)
  {
    const Step& s = g_header.steps[size_t(i)];
    const float x = left + (w + gap) * float(i), by = y + 0.008f * k, bh = h - 0.017f * k;
    const bool over = s.press && overIt(What::Step, i);
    const uint32_t fill = s.on ? (s.name == "Busy" ? kAmber : kGreen) : s.ask ? kAmber : over ? kPick : s.press ? 0x26394AFF : 0x16212BFF;
    rounded(x, by, w, bh, 0.006f * k, fill);
    const uint32_t ink = fill == kAmber ? 0x201400FF : s.on || s.press ? kWhite : 0x71838FFF;
    text(fit(lang::tr(s.ask ? "Take the call" : s.name), size, w - 0.010f), x + w * 0.5f, by + (bh - size) * 0.5f - size * kLow, size, ink, 1);
    if (s.press)
      hit(x, y, w, h, What::Step, i);
  }
}

void tabs(const Rect& r)
{
  const float k = g_k, w = r.w * kSide, top = r.y + (kTitleH + kStepsH) * k, h = 0.0440f * k;
  rect(r.x, top, w, r.h - (kTitleH + kStepsH) * k, kSideBar);
  rect(r.x + w - 0.0008f, top, 0.0008f, r.h - (kTitleH + kStepsH) * k, kLine);
  float y = top + 0.006f * k;
  for (int i = 0; i < int(g_tabs.size()); ++i)
  {
    const bool on = i == g_tab;
    if (on || overIt(What::Tab, i))
      rounded(r.x + 0.005f, y + 0.002f * k, w - 0.010f, h - 0.004f * k, 0.006f * k, on ? kPick : 0x182532FF);
    const float size = 0.0180f * k;
    text(lang::tr(g_tabs[size_t(i)].name), r.x + 0.012f, y + (h - size) * 0.5f - size * kLow, size, on ? kWhite : 0xB9C7D1FF);
    const int n = g_tabs[size_t(i)].count ? g_tabs[size_t(i)].count() : 0;
    if (n > 0)
    {
      const std::string c = std::to_string(n);
      const float cs = 0.0140f * k, cw = std::max(0.022f * k / windowAspect(), measure(c, cs) + 0.008f), ch = 0.022f * k;
      rounded(r.x + w - 0.012f - cw, y + (h - ch) * 0.5f, cw, ch, ch * 0.5f, kRed);
      text(c, r.x + w - 0.012f - cw * 0.5f, y + (h - cs) * 0.5f - cs * kLow, cs, kWhite, 1);
    }
    hit(r.x, y, w, h, What::Tab, i);
    y += h;
  }
}

// The page's name after the ones it was opened from.
void trail(const Rect& r, const ui::View& v, float x, float w, float y)
{
  const float k = g_k, h = kTrailH * k, size = 0.0180f * k, ty = y + (h - size) * 0.5f - size * kLow;
  rect(x, y, w, h, kPane);
  float at = x + 0.010f;
  if (v.path.size() > 1)
  {
    const float bw = 0.034f * k / windowAspect() * 1.2f;
    rounded(x + 0.005f, y + 0.0045f * k, bw, h - 0.009f * k, 0.006f * k, overIt(What::Back, 0) ? kPick : kButton);
    const float cx = x + 0.005f + bw * 0.46f, cy = y + h * 0.5f, d = 0.0055f * k, dx = d / windowAspect();
    line(cx + dx * 0.6f, cy - d, cx - dx * 0.6f, cy, 0.0024f * k, kWhite);
    line(cx - dx * 0.6f, cy, cx + dx * 0.6f, cy + d, 0.0024f * k, kWhite);
    hit(x, y, bw + 0.010f, h, What::Back);
    at = x + bw + 0.013f;
  }
  const std::string title = fit(v.path.empty() ? std::string() : lang::tr(v.path.back()), size, x + w - 0.010f - at);
  std::string before;
  for (size_t i = 0; i + 1 < v.path.size(); ++i)
    before += lang::tr(v.path[i]) + "  \xE2\x80\xBA  ";
  if (!before.empty() && measure(before, size) + measure(title, size) <= x + w - 0.010f - at)
  {
    text(before, at, ty, size, kDim);
    at += measure(before, size);
  }
  text(title, at, ty, size, kWhite);
}

// A bag in the list: what it is, its number under it.
bool tile(const ui::Item& it)
{
  return it.card && it.card->kind == Card::Kind::Bag;
}

void rows(const ui::View& v, float x, float w, float top, float room, double now)
{
  const ui::Items& items = *v.items;
  const int n = int(items.size());
  const float k = g_k, rowH = kRowH * k, lineH = kLineH * k, size = kText * k;
  struct Shown
  {
    std::string value;
    bool toggle = false, link = false, both = false; // both: ‹ value ›
    const menurows::Row* row = nullptr;
  };
  std::vector<Shown> shown(items.size());
  std::vector<float> heights(items.size(), rowH);
  std::vector<bool> headings(items.size(), false);
  float all = 0.f;
  for (int i = 0; i < n; ++i)
  {
    const ui::Item& it = items[size_t(i)];
    Shown& s = shown[size_t(i)];
    headings[size_t(i)] = it.header;
    if (it.text)
      heights[size_t(i)] = rowH * 1.35f;
    else if (tile(it))
      heights[size_t(i)] = 0.0640f * k;
    else if (!it.header)
    {
      s.value = it.value ? it.value() : std::string();
      s.toggle = s.value == "ON" || s.value == "OFF";
      s.link = s.value == ">";
      if (s.value.size() > 4 && s.value.front() == '<' && s.value.back() == '>')
        s.value = s.value.substr(2, s.value.size() - 4), s.both = true;
      if (!s.toggle && !s.link)
        s.value = lang::tr(s.value);
      std::string label = lang::tr(it.label);
      for (const char* dots : {"...", "\xE2\x80\xA6"}) // ("…": a translation's)
        while (it.select && label.size() > 3 && label.compare(label.size() - 3, 3, dots) == 0)
          label.resize(label.size() - 3);
      s.row = &rowOf(label, s.toggle || s.link ? std::string() : s.value, s.toggle ? 0.040f : s.link ? 0.012f : 0.f,
                     w - 0.030f - (s.both ? 0.024f : 0.f), size);
      heights[size_t(i)] = std::min(room, rowH + lineH * float(s.row->lines - 1));
    }
    all += heights[size_t(i)];
  }
  const int count = menurows::window(heights, headings, v.sel, room, v.scroll);
  float y = top;
  for (int i = *v.scroll; i < *v.scroll + count; ++i)
  {
    const ui::Item& it = items[size_t(i)];
    const Shown& s = shown[size_t(i)];
    const float h = heights[size_t(i)], ty = y + (rowH - size) * 0.5f - size * kLow;
    const bool sel = i == v.sel;
    const bool button = it.select && !it.header && !it.text && !s.toggle && (s.value.empty() || s.link); // something to do, not something to read
    if (it.header)
    {
      const std::string caps = lang::upper(lang::tr(it.label));
      const float hs = 0.0138f * k;
      text(caps, x + 0.010f, y + rowH - hs * 1.55f, hs, 0x6CC3CEFF);
      const float from = x + 0.010f + (caps.empty() ? 0.f : measure(caps, hs) + 0.006f);
      rect(from, y + rowH - hs * 0.85f, x + w - 0.010f - from, 0.0010f, kLine);
      y += h;
      continue;
    }
    if (it.text)
    {
      // A box to type in: its name, what's in it, and a blinking line.
      const std::string name = lang::tr(it.label);
      const float lw = measure(name, size) + 0.010f, bx = x + 0.010f + lw, bw = w - 0.020f - lw, bh = h - 0.008f * k;
      text(name, x + 0.010f, y + (h - size) * 0.5f - size * kLow, size, sel ? kWhite : kInk);
      rounded(bx, y + 0.004f * k, bw, bh, 0.006f * k, sel ? kAccent : 0x344755FF);
      rounded(bx + 0.0010f, y + 0.0058f * k, bw - 0.0020f, bh - 0.0036f * k, 0.005f * k, kField);
      const float ts = size * 1.08f, by = y + (h - ts) * 0.5f - ts * kLow;
      if (it.text->empty())
      {
        // How to get to typing, while you aren't.
        const bool pad = input::device() == input::Device::Pad;
        const std::string how = sel ? (pad && !g_board ? "Press " + input::promptOk() + " to type" : it.hint)
                                    : pad ? "Go up here to search" : "Click here to type";
        text(fit(lang::tr(how), ts * 0.92f, bw - 0.016f), bx + 0.010f, by, ts * 0.92f, 0x748795FF);
      }
      else
        text(*it.text, bx + 0.007f, by, ts, kWhite);
      if (sel && std::fmod(now, 1.0) < 0.55)
        rect(bx + 0.007f + (it.text->empty() ? 0.f : measure(*it.text, ts) + 0.0012f), y + h * 0.24f, 0.0011f, h * 0.52f, kAccent);
      hit(x, y, w, h, What::Row, i);
      y += h;
      continue;
    }
    if (tile(it))
    {
      const Card& c = *it.card;
      const float tx = x + 0.008f, tw = w - 0.018f, th = h - 0.0055f * k, ss = 0.0165f * k;
      rounded(tx, y, tw, th, 0.007f * k, sel ? kPick : 0x182430FF);
      if (sel)
        rounded(tx, y, 0.0028f, th, 0.003f * k, kAccent);
      const std::string state = lang::tr(c.state);
      text(state, tx + tw - 0.008f, y + (th - ss) * 0.5f - ss * kLow, ss, it.color ? it.color : kSoft, 2);
      text(fit(lang::tr(c.item), 0.0195f * k, tw - 0.030f - measure(state, ss)), tx + 0.010f, y + 0.0085f * k, 0.0195f * k, kWhite);
      text(core::fmt(lang::tr("Bag %d").c_str(), c.number), tx + 0.010f, y + 0.0325f * k, 0.0158f * k, sel ? kSoft : kDim);
      hit(x, y, w, h, What::Row, i);
      y += h;
      continue;
    }
    if (sel)
      rounded(x + 0.004f, y + 0.0018f * k, w - 0.008f - 0.004f, h - 0.0036f * k, 0.007f * k, kPick);
    else if (button)
      rounded(x + 0.004f, y + 0.0018f * k, w - 0.012f, h - 0.0036f * k, 0.006f * k, kButton);
    if (it.color)
      rounded(x + 0.004f, y + 0.0018f * k, 0.0022f, h - 0.0036f * k, 0.001f, it.color);
    const uint32_t ink = sel ? kWhite : it.color ? it.color : kInk;
    for (size_t l = 0; l < s.row->label.size(); ++l)
      text(s.row->label[l], x + 0.010f, ty + lineH * float(l), size, ink);
    float right = x + w - 0.014f;
    hit(x, y, w, h, What::Row, i);
    if (s.toggle)
    {
      const bool on = s.value == "ON";
      const float pw = 0.034f, ph = 0.020f * k, py = y + (h - ph) * 0.5f, ps = 0.0125f * k;
      rounded(right - pw, py, pw, ph, ph * 0.5f, on ? kGreen : 0x33434FFF);
      text(lang::tr(s.value), right - pw * 0.5f, py + (ph - ps) * 0.5f - ps * kLow, ps, on ? kWhite : kSoft, 1);
    }
    else if (s.link)
    {
      const float cx = right - 0.002f, cy = y + h * 0.5f, d = 0.0055f * k, dx = d / windowAspect();
      line(cx - dx, cy - d, cx, cy, 0.0022f * k, sel ? kWhite : kDim);
      line(cx, cy, cx - dx, cy + d, 0.0022f * k, sel ? kWhite : kDim);
    }
    else if (it.bar)
    {
      const float bw = w * 0.52f, bh = 0.0115f * k, by = y + (h - bh) * 0.5f, full = std::max(0.f, std::min(1.f, it.bar()));
      rounded(right - bw, by, bw, bh, bh * 0.5f, 0x33434FFF);
      if (full > 0.03f)
        rounded(right - bw, by, bw * full, bh, bh * 0.5f, kAccent);
    }
    else
    {
      float vw = 0.f;
      for (const std::string& l : s.row->value)
        vw = std::max(vw, measure(l, size));
      if (s.both)
      {
        // Arrows either side, to click.
        const float cy = y + h * 0.5f, d = 0.0055f * k, dx = d / windowAspect(), aw = 0.012f;
        const float lx = right - vw - aw * 1.6f, rx = right - 0.002f;
        line(lx + dx, cy - d, lx, cy, 0.0022f * k, sel ? kWhite : kDim);
        line(lx, cy, lx + dx, cy + d, 0.0022f * k, sel ? kWhite : kDim);
        line(rx - dx, cy - d, rx, cy, 0.0022f * k, sel ? kWhite : kDim);
        line(rx, cy, rx - dx, cy + d, 0.0022f * k, sel ? kWhite : kDim);
        hit(lx - 0.004f, y, aw, h, What::Less, i);
        hit(rx - aw + 0.004f, y, aw, h, What::More, i);
        right -= aw * 0.8f;
      }
      for (size_t l = 0; l < s.row->value.size(); ++l)
        text(s.row->value[l], right, ty + lineH * float(s.row->valueFrom + int(l)), size, sel ? kWhite : kSoft, 2);
    }
    if (!sel && !button && i + 1 != v.sel && i + 1 < *v.scroll + count && !items[size_t(i + 1)].header)
      rect(x + 0.010f, y + h, w - 0.024f, 0.0008f, kLine);
    y += h;
  }
  if (count < n)
  {
    float above = 0.f, seen = 0.f;
    for (int i = 0; i < *v.scroll; ++i)
      above += heights[size_t(i)];
    for (int i = *v.scroll; i < *v.scroll + count; ++i)
      seen += heights[size_t(i)];
    const float th = std::max(0.02f, room * seen / all);
    rect(x + w - 0.0045f, top, 0.0022f, room, kLine);
    rounded(x + w - 0.0050f, top + (room - th) * above / std::max(0.001f, all - seen), 0.0032f, th, 0.002f, 0x4A6679FF);
  }
  if (n == 0)
    text(lang::tr("Nothing here"), x + 0.010f, top + 0.010f * k, size, kDim);
}

// ---- Cards: a person, a car, a bag, a call (mdtcard.h) ----
void button(const std::string& s, float x, float y, float w, bool main, int row)
{
  const float k = g_k, size = 0.0185f * k;
  rounded(x, y, w, kButtonH * k, 0.007f * k, main ? kAccent : overIt(What::Row, row) ? kPick : 0x223240FF);
  text(fit(lang::tr(s), size, w - 0.010f), x + w * 0.5f, y + (kButtonH * k - size) * 0.5f - size * kLow, size, main ? kOnAccent : kWhite, 1);
  hit(x, y, w, kButtonH * k, What::Row, row);
}

// The wide line on top. Returns where the rest starts.
float verdict(const Card& c, float x, float y, float w)
{
  if (c.verdict == Card::Verdict::None)
    return y;
  const float k = g_k, h = 0.050f * k, big = 0.0250f * k, size = 0.0195f * k;
  const bool dark = c.verdict == Card::Verdict::Caution;
  rounded(x, y, w, h, 0.007f * k, c.verdict == Card::Verdict::Stop ? kRed : dark ? kAmber : 0x24513DFF);
  const uint32_t ink = dark ? 0x201400FF : kWhite;
  const std::string word = fit(lang::tr(c.word), big, w - 0.022f);
  text(word, x + 0.011f, y + (h - big) * 0.5f - big * 0.14f, big, ink, 0, 2);
  const float at = x + 0.011f + measure(word, big) + 0.014f, room = x + w - 0.010f - at;
  if (room > 0.03f)
    text(fit(lang::tr(c.why), size, room), at, y + (h - size) * 0.5f - size * kLow, size, ink);
  return y + h + 0.014f * k;
}

// Several lines of text; returns where they end.
float words(const std::string& s, float x, float y, float w, float size, uint32_t color, float end)
{
  for (const std::string& l : wrapped(lang::tr(s), size, w))
  {
    if (y + size > end)
      break;
    text(l, x, y, size, color);
    y += size * 1.28f;
  }
  return y;
}

// A drawn face, until there's a real one. Returns how wide it is.
float photo(const Card& c, float x, float y, float h)
{
  const float w = h * 0.80f / windowAspect();
  rounded(x, y, w, h, 0.008f * g_k, 0xC9D3DAFF);
  Cmd p{Cmd::kPicture};
  p.a = x + w * 0.04f, p.b = y + h * 0.06f, p.c = w * 0.92f, p.d = h * 0.94f, p.color = kWhite, p.text = c.woman ? "woman_cut" : "man_cut";
  put(std::move(p));
  return w;
}

// Plates are 512 by 256. Returns how wide it is.
float plateOn(const hud::PlateCard& c, float x, float y, float h)
{
  Cmd p{Cmd::kPlate};
  p.a = x, p.b = y, p.c = h * 2.f / windowAspect(), p.d = h, p.e = 1.f / windowAspect(), p.color = kWhite, p.text = c.text, p.design = c.design;
  const float w = p.c;
  put(std::move(p));
  return w;
}

// One fact: a small name, what it is, and a line under it. Returns its height.
float fact(const Card::Fact& f, float x, float y, float w)
{
  const float k = g_k, size = 0.0195f * k, small = 0.0160f * k;
  text(fit(lang::upper(lang::tr(f.label)), 0.0135f * k, w), x, y, 0.0135f * k, kDim);
  float at = y + 0.019f * k;
  const std::string value = lang::tr(f.value);
  if (f.chip)
  {
    const std::string s = fit(value, 0.0165f * k, w - 0.012f);
    rounded(x, at, measure(s, 0.0165f * k) + 0.012f, 0.029f * k, 0.006f * k, f.chip);
    text(s, x + 0.006f, at + 0.0055f * k, 0.0165f * k, f.chip == kAmber ? 0x201400FF : kWhite);
    at += 0.035f * k;
  }
  else
  {
    text(fit(value, size, w), x, at + 0.001f * k, size, kWhite);
    at += 0.027f * k;
  }
  if (!f.under.empty())
  {
    text(fit(lang::tr(f.under), small, w), x, at, small, kSoft);
    at += 0.022f * k;
  }
  return at - y;
}

// A person, a car or a call over the whole page. Returns where it ends.
float across(const Card& c, float x, float y, float w, float end, const ui::Items* rows = nullptr)
{
  const float k = g_k;
  y = verdict(c, x, y, w);
  float ix = x, bottom = y;
  if (c.kind == Card::Kind::Person)
    ix += photo(c, x, y, 0.205f * k) + 0.016f, bottom = y + 0.205f * k;
  else if (c.kind == Card::Kind::Car && !c.plate.text.empty())
    ix += plateOn(c.plate, x, y, 0.150f * k) + 0.016f, bottom = y + 0.150f * k;
  const float iw = x + w - ix;
  text(fit(c.title, 0.0320f * k, iw), ix, y - 0.002f * k, 0.0320f * k, kWhite, 0, 2);
  float iy = y + 0.040f * k;
  for (size_t i = 0; i < c.lines.size(); ++i)
    iy = words(c.lines[i], ix, iy, iw, 0.0190f * k, i ? kSoft : kInk, end);
  iy += 0.012f * k;
  // The facts side by side, three to a line.
  const float each = iw / 3.f;
  float tall = 0.f;
  for (size_t i = 0; i < c.facts.size(); ++i)
  {
    if (i && i % 3 == 0)
      iy += tall + 0.008f * k, tall = 0.f;
    if (iy + 0.045f * k > end)
      break;
    const Card::Fact& f = c.facts[i];
    const float fx = ix + each * float(i % 3), fh = fact(f, fx, iy, each - 0.010f);
    tall = std::max(tall, fh);
    for (int r = 0; rows && !f.opens.empty() && r < int(rows->size()); ++r)
      if (!(*rows)[size_t(r)].header && (*rows)[size_t(r)].label == f.opens)
        hit(fx, iy, each - 0.010f, fh, What::Row, r);
  }
  y = std::max(bottom, iy + tall);
  if (!c.log.empty() && y + 0.060f * k < end)
  {
    y += 0.016f * k;
    text(lang::upper(lang::tr("History")), x, y, 0.0138f * k, kDim);
    y += 0.021f * k;
    for (const std::string& l : c.log)
    {
      if (y + 0.0180f * k > end)
        break;
      rounded(x, y + 0.0060f * k, 0.0060f * k / windowAspect(), 0.0060f * k, 0.0030f * k, kSoft);
      text(fit(l, 0.0172f * k, w - 0.012f), x + 0.010f, y, 0.0172f * k, kInk);
      y += 0.0232f * k;
    }
  }
  return y;
}

// A bag as its label, how far it is, and what came of it.
void bagCard(const Card& c, float x, float w, float y, float end)
{
  const float k = g_k, h = 0.252f * k, in = 0.010f;
  const uint32_t ink = 0x1B1F23FF, pale = 0x6B6455FF;
  rounded(x, y, w, h, 0.006f * k, 0xF1ECDDFF);
  rect(x, y + 0.009f * k, w, 0.034f * k, 0xB9302AFF);
  text(lang::upper(lang::tr("Evidence")), x + in, y + 0.0145f * k, 0.0230f * k, kWhite, 0, 2);
  text(core::fmt(lang::tr("Bag %d").c_str(), c.number), x + w - in, y + 0.0165f * k, 0.0190f * k, kWhite, 2);
  float ty = y + 0.053f * k;
  auto field = [&](const char* name, const std::string& value, float fx, float fw) {
    text(lang::upper(lang::tr(name)), fx, ty, 0.0130f * k, pale);
    text(fit(lang::tr(value), 0.0182f * k, fw), fx, ty + 0.0145f * k, 0.0182f * k, ink);
    rect(fx, ty + 0.0370f * k, fw, 0.0010f, 0xB9B09AFF);
  };
  const float half = (w - in * 3.f) * 0.5f, second = x + in * 2.f + half;
  field("Item", c.item, x + in, half), field("Case", c.caseNumber, second, half);
  ty += 0.046f * k;
  field("Found", c.found, x + in, w - in * 2.f);
  ty += 0.046f * k;
  field("Where", c.where, x + in, half), field("When", c.when, second, half);
  ty += 0.047f * k;
  // The bar code: the case and the bag's number, so each has its own.
  uint32_t bits = 2166136261u;
  for (char ch : c.caseNumber + std::to_string(c.number))
    bits = (bits ^ uint8_t(ch)) * 16777619u;
  for (float bx = x + in; bx < x + in + half - 0.002f;)
  {
    bits = bits * 1664525u + 1013904223u;
    const float t = 0.0006f * float(1 + (bits >> 29) % 3);
    rect(bx, ty, t, 0.040f * k, ink);
    bx += t + 0.0006f * float(1 + (bits >> 25) % 3);
  }
  text(fit(core::fmt(lang::tr("Collected by %s").c_str(), c.by.empty() ? g_header.callsign.c_str() : c.by.c_str()), 0.0158f * k, half), x + w - in,
       ty + 0.013f * k, 0.0158f * k, ink, 2);

  // How far it is.
  float sy = y + h + 0.020f * k;
  const int n = int(c.steps.size());
  if (n > 0 && sy + 0.05f * k < end)
  {
    const float each = w / float(n), d = 0.0235f * k, dx = d / windowAspect();
    for (int i = 0; i + 1 < n; ++i)
      rect(x + each * (float(i) + 0.5f), sy + d * 0.5f - 0.0014f * k, each, 0.0028f * k, i + 1 < c.done ? kGreen : 0x33434FFF);
    for (int i = 0; i < n; ++i)
    {
      const float cx = x + each * (float(i) + 0.5f);
      const bool done = i < c.done, now = i == c.done && c.progress >= 0.f;
      rounded(cx - dx * 0.5f, sy, dx, d, d * 0.5f, done ? kGreen : now ? kAccent : 0x33434FFF);
      if (done)
      {
        line(cx - dx * 0.22f, sy + d * 0.52f, cx - dx * 0.04f, sy + d * 0.70f, 0.0028f * k, kWhite);
        line(cx - dx * 0.04f, sy + d * 0.70f, cx + dx * 0.25f, sy + d * 0.32f, 0.0028f * k, kWhite);
      }
      text(fit(lang::tr(c.steps[size_t(i)]), 0.0160f * k, each), cx, sy + 0.029f * k, 0.0160f * k, done || now ? kInk : kDim, 1);
    }
    sy += 0.060f * k;
  }
  // What came of it.
  const float bh = 0.078f * k;
  if (!c.result.empty() && sy + bh < end)
  {
    rounded(x, sy, w, bh, 0.007f * k, c.good ? 0x17352AFF : 0x182430FF);
    text(fit(lang::tr(c.result), 0.0215f * k, w - 0.022f), x + 0.011f, sy + 0.010f * k, 0.0215f * k, c.good ? 0x7BE0AAFF : kWhite, 0, 2);
    if (c.progress >= 0.f)
    {
      const float full = std::max(0.f, std::min(1.f, c.progress)), bw = w - 0.022f, by = sy + 0.050f * k, thick = 0.010f * k;
      rounded(x + 0.011f, by, bw, thick, thick * 0.5f, 0x33434FFF);
      if (full > 0.02f)
        rounded(x + 0.011f, by, bw * full, thick, thick * 0.5f, kAccent);
    }
    else
      words(c.about, x + 0.011f, sy + 0.036f * k, w - 0.022f, 0.0162f * k, kInk, sy + bh);
  }
}

// The picked row's card, at the right of the list.
void aside(const Card& c, int row, float x, float w, float top, float end)
{
  const float k = g_k;
  if (!c.next.empty())
  {
    end -= kButtonH * k;
    button(c.next, x, end, w, true, row);
    end -= 0.008f * k;
  }
  if (c.kind == Card::Kind::Bag)
    return bagCard(c, x, w, top, end);
  float y = verdict(c, x, top, w), ix = x;
  if (c.kind == Card::Kind::Person)
    ix += photo(c, x, y, 0.120f * k) + 0.010f;
  else if (c.kind == Card::Kind::Car && !c.plate.text.empty())
    plateOn(c.plate, x, y, 0.100f * k), y += 0.110f * k;
  float iy = y;
  for (const std::string& l : wrapped(c.title, 0.0235f * k, x + w - ix))
    text(l, ix, iy, 0.0235f * k, kWhite, 0, 2), iy += 0.0290f * k;
  for (size_t i = 0; i < c.lines.size(); ++i)
  {
    iy = words(c.lines[i], ix, iy, x + w - ix, 0.0168f * k, i ? kSoft : kInk, end);
    if (c.kind == Card::Kind::Call)
      iy += 0.005f * k;
  }
  if (c.kind == Card::Kind::Person)
    y += 0.120f * k;
  y = std::max(y, iy) + 0.012f * k;
  const float each = w * 0.5f;
  float tall = 0.f;
  for (size_t i = 0; i < c.facts.size(); ++i)
  {
    if (i && i % 2 == 0)
      y += tall + 0.006f * k, tall = 0.f;
    if (y + 0.045f * k > end)
      break;
    tall = std::max(tall, fact(c.facts[i], x + each * float(i % 2), y, each - 0.008f));
  }
}

// The page's first heading has a card: it's the page.
bool whole(const ui::View& v)
{
  return !v.items->empty() && v.items->front().header && v.items->front().card;
}

// That card over the page, the cards under it as strips, and the rest as buttons along the bottom.
void wholePage(const ui::View& v, float x, float w, float top, float room)
{
  const ui::Items& items = *v.items;
  const float k = g_k, gap = 0.006f, bottom = top + room - 0.010f * k;
  rect(x, top, w, room, kPane);
  x += 0.012f, w -= 0.024f;
  std::vector<int> strips, buttons;
  for (int i = 1; i < int(items.size()); ++i)
    if (!items[size_t(i)].header)
      (items[size_t(i)].card ? strips : buttons).push_back(i);
  const int n = int(buttons.size()), across3 = std::max(1, std::min(3, n)), lines = (n + 2) / 3;
  const float line = (kButtonH + 0.008f) * k, by = bottom - line * float(lines) + 0.008f * k, bw = (w - gap * float(across3 - 1)) / float(across3);
  for (int i = 0; i < n; ++i)
    button(items[size_t(buttons[size_t(i)])].label, x + (bw + gap) * float(i % 3), by + line * float(i / 3), bw, buttons[size_t(i)] == v.sel, buttons[size_t(i)]);
  float y = across(*items.front().card, x, top + 0.012f * k, w, by - 0.010f * k, &items) + 0.014f * k;
  for (int i : strips)
  {
    const ui::Item& it = items[size_t(i)];
    const Card& c = *it.card;
    const float h = 0.060f * k, small = 0.0165f * k;
    if (y + 0.020f * k + h > by - 0.006f * k)
      break;
    text(lang::upper(lang::tr(it.label)), x, y, 0.0138f * k, kDim);
    y += 0.020f * k;
    const bool sel = i == v.sel;
    rounded(x, y, w, h, 0.007f * k, sel ? kPick : 0x182430FF);
    float at = x + 0.008f;
    if (c.kind == Card::Kind::Car && !c.plate.text.empty())
      at += plateOn(c.plate, at, y + 0.006f * k, h - 0.012f * k) + 0.010f;
    else if (c.kind == Card::Kind::Person)
      at += photo(c, at, y + 0.005f * k, h - 0.010f * k) + 0.010f;
    const std::string open = lang::tr(c.next);
    const float ow = measure(open, small) + 0.018f, tw = x + w - ow - at;
    text(fit(c.title, 0.0192f * k, tw), at, y + 0.009f * k, 0.0192f * k, kWhite);
    text(fit(lang::tr(c.word.empty() ? (c.lines.empty() ? std::string() : c.lines.front()) : c.why.empty() ? c.word : c.word + ": " + c.why), small, tw), at,
         y + 0.034f * k, small, c.verdict == Card::Verdict::Stop ? 0xF27B75FF : c.verdict == Card::Verdict::Caution ? kAmber : kSoft);
    text(open, x + w - 0.011f, y + (h - 0.0180f * k) * 0.5f, 0.0180f * k, sel ? kWhite : kAccent, 2);
    hit(x, y, w, h, What::Row, i);
    y += h + 0.012f * k;
  }
}

// How much of the width the rows get: less where what's beside them is a card.
float listShare(const ui::Items& items)
{
  for (const ui::Item& it : items)
    if (it.card)
      return it.card->kind == Card::Kind::Bag ? 0.40f : 0.55f;
  return kList;
}

// The highlighted row in full.
void detail(const ui::View& v, float x, float w, float top, float room)
{
  const float k = g_k;
  rect(x, top, w, room, kBase);
  rect(x, top, 0.0008f, room, kLine);
  if (v.sel < 0 || v.sel >= int(v.items->size()))
    return;
  const ui::Item& it = (*v.items)[size_t(v.sel)];
  if (it.header)
    return;
  if (it.card)
    return aside(*it.card, v.sel, x + 0.011f, w - 0.022f, top + 0.010f * k, top + room - 0.010f * k);
  const float in = 0.010f, ts = 0.0235f * k, ds = 0.0178f * k;
  float y = top + 0.012f * k;
  const float end = top + room - 0.006f * k;
  for (const std::string& l : wrapped(lang::tr(it.label), ts, w - in * 2.f))
  {
    if (y + ts > end)
      return;
    text(l, x + in, y, ts, it.color ? it.color : kWhite);
    y += ts * 1.25f;
  }
  const std::string value = it.value ? it.value() : std::string();
  if (value.size() > 1 && value != "ON" && value != "OFF" && value.front() != '<')
    for (const std::string& l : wrapped(lang::tr(value), ds, w - in * 2.f))
    {
      if (y + ds > end)
        return;
      text(l, x + in, y, ds, kSoft);
      y += ds * 1.25f;
    }
  y += 0.005f * k;
  rect(x + in, y, w - in * 2.f, 0.0010f, kLine);
  y += 0.009f * k;
  // A sentence to a line: records read as a list that way.
  std::string part;
  const std::string d = lang::tr(it.desc);
  for (size_t i = 0; i <= d.size(); ++i)
  {
    const bool stop = i == d.size() || (d[i] == ' ' && i > 0 && d[i - 1] == '.' && part.size() > 12);
    // (Chinese has no space after its full stop.)
    const bool full = !stop && part.size() > 12 && part.compare(part.size() - 3, 3, "\xE3\x80\x82") == 0;
    if (full)
      --i; // this character starts the next one
    if (!stop && !full)
    {
      part += d[i];
      continue;
    }
    for (const std::string& l : wrapped(part, ds, w - in * 2.f))
    {
      if (y + ds > end)
        return;
      if (!l.empty())
        text(l, x + in, y, ds, kInk);
      y += ds * 1.28f;
    }
    y += ds * 0.35f;
    part.clear();
  }
}

// The letters, under the rows.
constexpr float kBoardH = 0.216f, kKeyH = 0.041f;
void board(float x, float w, float y)
{
  const float k = g_k, left = x + 0.010f, keyW = (w - 0.024f) / 10.f, h = kKeyH * k;
  rect(x, y, w, kBoardH * k, kSideBar);
  rect(x, y, w, 0.0008f, kLine);
  auto key = [&](int row, int from, int to, const std::string& label, float size) {
    const bool on = g_ky == row && g_kx >= from && g_kx < to;
    const float kx = left + keyW * float(from), kw = keyW * float(to - from), ky = y + 0.006f * k + h * float(row);
    rounded(kx + 0.0012f, ky + 0.002f * k, kw - 0.0024f, h - 0.004f * k, 0.006f * k, on ? kAccent : kButton);
    text(label, kx + kw * 0.5f, ky + (h - size) * 0.5f - size * kLow, size, on ? kOnAccent : kInk, 1);
    hit(kx, ky, kw, h, What::Key, row * 10 + from);
  };
  for (int row = 0; row < 4; ++row)
    for (int i = 0; i < 10; ++i)
      if (kBoard[row][i] == '\b')
        key(row, i, i + 1, lang::tr("DEL"), 0.0140f * k);
      else
        key(row, i, i + 1, std::string(1, kBoard[row][i]), 0.0195f * k);
  key(4, 0, kDoneFrom, lang::tr("SPACE"), 0.0150f * k);
  key(4, kDoneFrom, 10, lang::tr("DONE"), 0.0150f * k);
}

void foot(const Rect& r, const ui::View& v, float x, float w)
{
  const float k = g_k, h = kFootH * k, y = r.y + r.h - h, size = 0.0142f * k;
  rect(x, y, w, h, kSideBar);
  rect(x, y, w, 0.0008f, kLine);
  const bool pad = input::device() == input::Device::Pad;
  bool box = false; // there's one to type in
  for (const ui::Item& it : *v.items)
    box = box || it.text;
  const bool in = v.sel >= 0 && v.sel < int(v.items->size()) && (*v.items)[size_t(v.sel)].text;
  const char* const out = v.path.size() > 1 ? "back" : "close";
  std::vector<std::pair<std::string, std::string>> help;
  if (g_board)
    help = {{pad ? input::promptOk() : "Enter", "type"}, {pad ? input::promptBack() : "Esc", "done"}, {"Right stick", "pointer"}};
  else if (pad)
    help = {{input::promptOk(), in ? "type" : "select"}, {input::promptBack(), out},
            {"D-pad \xE2\x80\xB9 \xE2\x80\xBA", v.path.size() > 1 ? "back" : "tabs"}, {"Right stick", "pointer"}};
  else if (in)
    help = {{"A-Z", "type"}, {"Enter", "to the list"}, {"Esc", out}, {"Tab", "next tab"}};
  else
  {
    help = {{"Enter", "select"}, {"Esc", out}, {"Tab", "next tab"}};
    if (box)
      help.push_back({"Up", "search"});
  }
  float at = x + 0.010f;
  for (auto& e : help)
  {
    e.first = lang::tr(e.first), e.second = lang::tr(e.second);
    const float kw = measure(e.first, size) + 0.009f, ew = measure(e.second, size);
    if (at + kw + 0.004f + ew > x + w - 0.006f)
      break;
    rounded(at, y + 0.005f * k, kw, h - 0.010f * k, 0.004f * k, 0x26343FFF);
    text(e.first, at + kw * 0.5f, y + (h - size) * 0.5f - size * kLow, size, kInk, 1);
    text(e.second, at + kw + 0.004f, y + (h - size) * 0.5f - size * kLow, size, kSoft);
    at += kw + 0.004f + ew + 0.014f;
  }
}

void arrow()
{
  if (!g_showPointer)
    return;
  const float h = 0.030f, w = h / windowAspect(), x = g_px, y = g_py;
  const std::vector<float> body = {x, y, x + w * 0.70f, y + h * 0.66f, x + w * 0.32f, y + h * 0.70f, x, y + h * 0.95f};
  std::vector<float> edge = {x - w * 0.07f, y - h * 0.10f, x + w * 0.88f, y + h * 0.74f, x + w * 0.36f, y + h * 0.80f, x - w * 0.07f, y + h * 1.12f};
  poly(edge, 0x000000D0);
  poly(body, kWhite);
}

void onDraw(const ui::View& v)
{
  const double now = core::now();
  g_drew = true;
  g_cmds.clear();
  g_nextHits.clear();
  g_depth = int(v.path.size());
  if (g_state != State::On || g_drawnFrom < 0)
    return; // the camera is on its way: the laptop's screen is dark, as the game shows it
  measuredTick();
  const Rect r = g_rect;
  g_k = r.h / 0.70f;
  g_alpha = std::max(0.f, std::min(1.f, float((now - g_drawnFrom) / kFade)));
  background(r);
  if (!ready(now))
    bootScreen(r, now);
  else
  {
    g_booted = true;
    const float side = r.w * kSide, x = r.x + side, w = r.w - side, top = r.y + (kTitleH + kStepsH + kTrailH) * g_k;
    const float room = r.h - (kTitleH + kStepsH + kTrailH + kFootH) * g_k, list = w * listShare(*v.items);
    rect(x, top, list, room, kPane);
    titleBar(r);
    steps(r);
    tabs(r);
    trail(r, v, x, w, r.y + (kTitleH + kStepsH) * g_k);
    const float letters = g_board ? kBoardH * g_k : 0.f;
    if (whole(v))
      wholePage(v, x, w, top, room);
    else
    {
      rows(v, x, list, top + 0.004f * g_k, room - 0.008f * g_k - letters, now);
      if (g_board)
        board(x, list, top + room - letters);
      detail(v, x + list, w - list, top, room);
    }
    foot(r, v, x, w);
    arrow();
  }
  glass(r);
  g_alpha = 1.f;
  g_hits.swap(g_nextHits);
}

void hostOn(bool on)
{
  static const ui::Host s_host{onInput, onDraw, block};
  ui::setHost(on ? &s_host : nullptr);
  g_hosting = on;
  g_board = false;
  input::setTyping(false); // until you go to a box
  hud::underLaptop(on);
}

// The camera goes to the laptop, for the pages that are open.
void begin(double now)
{
  g_settled = 0;
  g_drawnFrom = -1;
  g_seen = g_moved = g_free = g_showPointer = false;
  g_wasDown = true; // a button that is down already isn't a click
  g_away = 0;
  g_over = -1;
  g_wantTab = kNoTab;
  g_lastInput = now;
  g_reach = Reach{};
  g_hits.clear();
  g_flat = !startCamera();
  if (g_flat || !g_measured)
    g_rect = panelRect();
  g_px = g_rect.x + g_rect.w * 0.5f, g_py = g_rect.y + g_rect.h * 0.5f;
  hostOn(true);
  g_menuOpened = ui::opened();
  for (int vk : {VK_TAB, VK_NEXT, VK_PRIOR, g_key}) // pressed before it was open
    input::keyPressed(vk);
  start(State::Opening, now);
}

void loadSettings()
{
  core::Ini ini;
  ini.load(core::iniPath());
  const std::string key = ini.get("mdt_key", "I");
  g_key = std::max(0, input::parseKey(key));
  input::setExtraPad(ini.get("mdt_pad", "B"));
  g_useCamera = ini.geti("mdt_camera", 1) != 0;
  g_loaded = true;
}
} // namespace

void setTabs(std::vector<Tab> tabs)
{
  g_tabs = std::move(tabs);
}

void setHeader(const Header& h)
{
  g_header = h;
}

bool up()
{
  return g_state != State::Closed && g_state != State::Aside;
}

std::string padName()
{
  if (!g_loaded)
    loadSettings();
  return input::extraName();
}

int key()
{
  if (!g_loaded)
    loadSettings();
  return g_key;
}

bool usable()
{
  return !up() && blocked(false).empty();
}

void open()
{
  if (!g_loaded)
    loadSettings();
  if (g_state == State::Aside)
    shut("opened again", core::now());
  if (g_state != State::Closed || g_tabs.empty())
    return;
  const std::string why = blocked(false);
  if (!why.empty())
  {
    core::log("mdt: not opened: %s", why.c_str());
    return core::notify("%s", why.c_str());
  }
  const double now = core::now();
  g_car = game::vehicleOf(game::me());
  g_correct = 1.f;
  g_corrected = g_measured = false;
  begin(now);
  if (callouts::pending())
    g_tab = 0;
  else
    for (int i = 0; i < int(g_tabs.size()); ++i) // (your hearing is on)
      if (affairs::badge() && g_tabs[size_t(i)].name == "Discipline")
        g_tab = i;
  showTab(g_tab);
  radio::sfx(radio::Sfx::Open);
}

void openAt(const std::string& tab)
{
  open();
  for (int i = 0; i < int(g_tabs.size()) && up(); ++i)
  {
    if (g_tabs[size_t(i)].name == tab && g_tab != i)
      g_wantTab = i;
    for (const Tab& t : g_tabs[size_t(i)].more)
      if (t.name == tab)
        g_wantTab = i, g_wantMore = tab;
  }
}

void close()
{
  shut("asked to", core::now());
}

void tick(double now)
{
  g_drew = false;
  if (!g_loaded)
    loadSettings();
  if (!duty::on())
    g_booted = false;
  // Its button on a pad is only taken from the game where the MDT can be used.
  static double s_nextLook = 0;
  static bool s_usable = false;
  if (now >= s_nextLook)
    s_nextLook = now + 0.25, s_usable = usable();
  input::enableExtra(up() || s_usable);
  const bool pad = input::extraPressed();
  if (!up())
  {
    if ((input::keyPressed(g_key) || pad) && !ui::isOpen() && duty::on() && game::gameFocused())
      open();
    if (g_state == State::Closed)
      return;
  }
  if (g_state == State::Opening || g_state == State::On)
  {
    const std::string why = blocked(true);
    if (!why.empty())
    {
      const bool here = game::exists(g_car) && game::inVehicle(game::me()) && !game::dead(game::me());
      shut(why, now);
      if (!here)
        drop(); // you're out of the car (or down): straight back to your own view
    }
    else if (!ui::isOpen())
      shut("the menu closed", now);
    else if (ui::opened() != g_menuOpened)
      shut("the police menu was opened", now, true);
    else if (pad && now - g_since > 0.1)
      shut("you closed it", now);
    else if (input::pressed(input::Action::Menu))
    {
      shut("the police menu instead", now);
      ui::toggle();
    }
    else if (drivingOff())
      shut("you drive off", now);
    else if (const char* with = reaching(now))
      stepAside(with, now);
  }
  switch (g_state)
  {
  case State::Closed: break;
  case State::Opening:
    if (g_cam >= 0)
      aim(mdtcam::blend(g_from, mdtcam::facing(g_spot, g_correct), mdtcam::smooth(float((now - g_since) / kThere))));
    if (g_flat || now - g_since >= kThere)
      start(State::On, now);
    break;
  case State::On:
    if (g_cam >= 0)
      aim(mdtcam::facing(g_spot, g_correct));
    if (!g_flat && !g_measured && ++g_settled >= 5)
      g_measured = measureScreen();
    if (g_drawnFrom < 0 && (g_flat || g_measured))
    {
      g_drawnFrom = g_bootAt = now;
      g_px = g_rect.x + g_rect.w * 0.5f, g_py = g_rect.y + g_rect.h * 0.5f;
    }
    if (g_flat)
      g_rect = panelRect();
    if (g_wantTab != kNoTab)
    {
      showTab(g_wantTab);
      radio::sfx(radio::Sfx::Move);
    }
    g_wantTab = kNoTab;
    break;
  case State::Aside: aside(now); break;
  case State::Closing:
  {
    // The click or the key that closed it isn't the game's while it's still down; everything else is.
    VhMouse m{};
    m.size = sizeof(m);
    if (getMouseState(&m) && (m.buttons & 1))
      blockGameInput(VH_BLOCK_MOUSE);
    if (g_key)
      blockGameKey(g_key);
    if (g_cam < 0 || !game::exists(g_car) || now - g_since >= kBack || game::speed(g_car) > kDriving * 2.f || reaching(now))
    {
      drop();
      break;
    }
  }
    aim(mdtcam::blend(mdtcam::facing(g_spot, g_correct), g_from, mdtcam::smooth(float((now - g_since) / kBack))));
    break;
  }
}

// A page that was just opened or left draws from the next frame on: the picture stays until then.
void after()
{
  if (g_state == State::On && !g_drew)
    redraw();
}

void redraw()
{
  for (const Cmd& c : g_cmds)
    run(c);
}

void clear()
{
  drop();
  g_booted = false;
}

void reload()
{
  g_loaded = false;
}
} // namespace mdt
