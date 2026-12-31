#include "input.h"
#include "config.h"
#include "game.h"

#include <xinput.h>

#include <algorithm>
#include <cstring>

namespace input
{
namespace
{
struct Binding
{
  const char *id, *title, *def;
  int vk = 0;
};
Binding g_keys[KeyCount] = {
    {"lights", "Emergency lights", "Q"},
    {"siren", "Siren on / off", "LALT"},
    {"cycle", "Next tone / manual", "R"},
    {"horn", "Air horn", "E"},
    {"aux", "Auxiliary siren", "Z"},
    {"lock", "Lock the siren box", "P"},
    {"takedown", "Takedown lights (high beams)", ";"},
    {"menu", "This menu", "\\"},
    {"panel", "Pointer on the panel", "U"},
    {"left", "Turn signal left", "-"},
    {"right", "Turn signal right", "="},
    {"hazard", "Hazard lights (hold)", "BACKSPACE"},
    {"hands_free", "Hands-free siren", "NONE"},
    {"radio", "Backup (hold: Code 3)", "NONE"},
    {"takedown_flash", "Flash the high beams", "NONE"},
    {"alley_left", "Alley light left", "NONE"},
    {"alley_right", "Alley light right", "NONE"},
    {"scene", "Scene lights", "NONE"},
    {"tracer_left", "Tracer, left side", "NONE"},
    {"tracer_rear", "Tracer, rear", "NONE"},
    {"inner_edge", "Inner edge lights", "NONE"},
    {"tail_cut", "Tail cut (blackout)", "NONE"},
    {"override", "Next flash pattern", "NONE"},
    {"tone1", "Tone 1", "1"},
    {"tone2", "Tone 2", "2"},
    {"tone3", "Tone 3", "3"},
    {"tone4", "Tone 4", "4"},
    {"tone5", "Tone 5", "5"},
    {"tone6", "Tone 6", "6"},
    {"tone7", "Tone 7", "7"},
    {"tone8", "Tone 8", "8"},
    {"tone9", "Tone 9", "9"},
    {"tone10", "Tone 10", "0"},
};

struct Name
{
  const char* name;
  int vk;
};
const Name kNames[] = {
    {"LALT", VK_LMENU},     {"RALT", VK_RMENU},      {"LCTRL", VK_LCONTROL}, {"RCTRL", VK_RCONTROL},
    {"LSHIFT", VK_LSHIFT},  {"RSHIFT", VK_RSHIFT},   {"SPACE", VK_SPACE},    {"TAB", VK_TAB},
    {"ENTER", VK_RETURN},   {"BACKSPACE", VK_BACK},  {"UP", VK_UP},          {"DOWN", VK_DOWN},
    {"LEFT", VK_LEFT},      {"RIGHT", VK_RIGHT},     {"HOME", VK_HOME},      {"END", VK_END},
    {"PAGEUP", VK_PRIOR},   {"PAGEDOWN", VK_NEXT},   {"DELETE", VK_DELETE},  {"CAPSLOCK", VK_CAPITAL},
    {"-", VK_OEM_MINUS},    {"=", VK_OEM_PLUS},      {"[", VK_OEM_4},        {"]", VK_OEM_6},
    {"\\", VK_OEM_5},       {";", VK_OEM_1},         {"'", VK_OEM_7},        {",", VK_OEM_COMMA},
    {".", VK_OEM_PERIOD},   {"/", VK_OEM_2},         {"`", VK_OEM_3},        {"NONE", 0},
};

// VCPDFR's keys, by their names in vcpdfr.ini. (tests/host/run.sh checks that none is missing here.)
struct Theirs
{
  const char *id, *def, *what;
  int vk = 0;
};
Theirs g_theirs[] = {
    {"key_menu", "M", "police menu"},     {"key_interact", "Y", "talk to someone"}, {"key_traffic", "B", "traffic stop"},
    {"key_radio", "T", "radio"},          {"key_action", "E", "answer a prompt"},   {"voice_key", "K", "radio"},
    {"talk_key", "N", "talk to someone"},
    {"radar_key", "J", "traffic radar"},  {"radar_lock_key", "L", "radar lock"},    {"lightbar_off_key", "O", "lights off"},
    {"mdt_key", "I", "MDT"},
};
// Its pad buttons: XInput's bits, and the triggers above them.
constexpr unsigned kLT = 0x10000, kRT = 0x20000;
constexpr int kTrigger = 110; // how far it's pulled when VCPDFR takes it for pressed
const struct
{
  const char* name;
  unsigned bit;
} kPadNames[] = {{"NONE", 0},        {"A", 0x1000},       {"B", 0x2000},         {"X", 0x4000},         {"Y", 0x8000},
                 {"LB", 0x0100},     {"RB", 0x0200},      {"LT", kLT},           {"RT", kRT},           {"LS", 0x0040},
                 {"RS", 0x0080},     {"VIEW", 0x0020},    {"MENU", 0x0010},      {"DPADUP", 0x0001},    {"DPADDOWN", 0x0002},
                 {"DPADLEFT", 0x0004}, {"DPADRIGHT", 0x0008}};
unsigned g_theirModifier = kLT, g_theirButtons = 0, g_theirPrompt = 0, g_theirVoice = 0;
const Theirs* volatile g_refused = nullptr; // set on the window's thread
constexpr const char* kLayout = "2";        // goes up when default keys move

constexpr double kModifierTap = 0.25; // a modifier held longer than this was held for something else
constexpr double kPadEcho = 0.25;    // VODKA turns some keys into pad buttons: pad presses this close to a key's
                                     // aren't a pad

bool g_down[256];
int g_presses[256], g_typed[256]; // since the last frame; typed counts the repeats of a held key too
double g_downAt[256];
bool g_spoiled[256]; // a modifier used together with Tab, F4 or Esc (Alt+Tab): not a tap
int g_taps[256];     // modifiers let go after a short press
double g_lastKey = -10;
int g_capture = -1;

bool g_hit[KeyCount], g_held[KeyCount];
Nav g_nav;
WORD g_pad = 0;
bool g_padCycle = false, g_padModifier = false;

bool modifier(int vk)
{
  return vk == VK_LMENU || vk == VK_RMENU || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LSHIFT ||
         vk == VK_RSHIFT;
}

int side(DWORD key, BYTE scan, BOOL extended)
{
  switch (key)
  {
  case VK_MENU: return extended ? VK_RMENU : VK_LMENU;
  case VK_CONTROL: return extended ? VK_RCONTROL : VK_LCONTROL;
  case VK_SHIFT: return scan == 0x36 ? VK_RSHIFT : VK_LSHIFT;
  default: return int(key);
  }
}

// -1: not a key VCLS knows by that name.
int parse(std::string s)
{
  for (char& c : s)
    if (c >= 'a' && c <= 'z')
      c = char(c - 32);
  for (const Name& n : kNames)
    if (s == n.name)
      return n.vk;
  if (s.size() == 1 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= '0' && s[0] <= '9')))
    return s[0];
  if (s.size() >= 2 && s[0] == 'F')
  {
    const int n = std::atoi(s.c_str() + 1);
    if (n >= 1 && n <= 12)
      return VK_F1 + n - 1;
  }
  if (s.size() == 4 && s.compare(0, 3, "NUM") == 0 && s[3] >= '0' && s[3] <= '9')
    return VK_NUMPAD0 + s[3] - '0';
  return -1;
}

// "" for a key that has no name here.
std::string nameOf(int vk)
{
  for (const Name& n : kNames)
    if (vk == n.vk)
      return vk ? n.name : "none";
  if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
    return std::string(1, char(vk));
  if (vk >= VK_F1 && vk <= VK_F12)
    return "F" + std::to_string(vk - VK_F1 + 1);
  if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    return "NUM" + std::to_string(vk - VK_NUMPAD0);
  return {};
}

// A key as VCPDFR writes it: "M", "Num5", "PageUp", 0x4D or 77. -1: none that VCLS could have too.
int theirKey(std::string s)
{
  s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
  for (char& c : s)
    if (c >= 'a' && c <= 'z')
      c = char(c - 32);
  if (s.size() > 2 && s[0] == '0' && s[1] == 'X')
    return int(std::strtol(s.c_str() + 2, nullptr, 16)) & 0xFF;
  if (s.size() > 1 && s.find_first_not_of("0123456789") == std::string::npos)
    return std::atoi(s.c_str()) & 0xFF;
  if (s.size() == 7 && s.compare(0, 6, "NUMPAD") == 0)
    s.erase(3, 3);
  return s == "RETURN" ? VK_RETURN : s == "BACK" ? VK_BACK : parse(s);
}

unsigned theirButton(const std::string& name, unsigned def)
{
  std::string s;
  for (char c : name)
    if (c != ' ' && c != '-' && c != '_')
      s += c >= 'a' && c <= 'z' ? char(c - 32) : c;
  for (const auto& b : kPadNames)
    if (s == b.name)
      return b.bit;
  return def;
}

// What VCPDFR does with VK. The air horn may be on the key that answers its prompts: that takes a short tap there.
const Theirs* theirs(int k, int vk)
{
  auto either = [](int v) {
    return v == VK_LMENU || v == VK_RMENU         ? VK_MENU
           : v == VK_LCONTROL || v == VK_RCONTROL ? VK_CONTROL
           : v == VK_LSHIFT || v == VK_RSHIFT     ? VK_SHIFT
                                                  : v;
  };
  for (const Theirs& t : g_theirs)
    if (vk && t.vk && either(t.vk) == either(vk) && !(k == Horn && std::strcmp(t.id, "key_action") == 0))
      return &t;
  return nullptr;
}

// The pad buttons that are VCPDFR's at this moment. It holds LT for them, which is the brake too: VCLS's LB doesn't count then.
WORD theirsNow(const VhPad& p)
{
  if (!game::vcpdfr())
    return 0;
  const unsigned down = p.buttons | (p.leftTrigger > kTrigger ? kLT : 0u) | (p.rightTrigger > kTrigger ? kRT : 0u);
  unsigned b = g_theirVoice;
  if (!g_theirModifier || (down & g_theirModifier))
    b |= g_theirButtons | (game::promptKey() ? g_theirPrompt : 0u);
  return WORD(b);
}

void bind(int k, int vk)
{
  g_keys[k].vk = vk;
  config::ini().set("keys", g_keys[k].id, nameOf(vk));
  config::touch();
}

#ifdef VCLS_TEST
}
bool testRightMouse();
namespace
{
bool rightMouse()
{
  return testRightMouse();
}
#else
bool rightMouse()
{
  return (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
}
#endif

void block(int vk)
{
  if (!vk)
    return;
  blockGameKey(vk);
  if (vk == VK_LMENU || vk == VK_RMENU)
    blockGameKey(VK_MENU);
  else if (vk == VK_LCONTROL || vk == VK_RCONTROL)
    blockGameKey(VK_CONTROL);
  else if (vk == VK_LSHIFT || vk == VK_RSHIFT)
    blockGameKey(VK_SHIFT);
}
}

void load()
{
  for (Binding& b : g_keys)
  {
    const std::string s = config::ini().get("keys", b.id, b.def);
    b.vk = parse(s.empty() ? "NONE" : s);
    if (b.vk < 0)
    {
      game::log("[keys] %s: \"%s\" isn't a key VCLS knows, using %s", b.id, s.c_str(), b.def);
      b.vk = parse(b.def);
    }
  }
}

void onKey(DWORD key, WORD, BYTE scan, BOOL extended, BOOL, BOOL, BOOL isUp)
{
  // Pad buttons come here too, as VK_GAMEPAD_*: the pad is read by itself, in tick.
  if (key >= 256 || (key >= 0xC3 && key <= 0xDA))
    return;
  const int vk = side(key, scan, extended);
  const double now = game::now();
  g_lastKey = now;
  if (isUp)
  {
    if (g_down[vk] && modifier(vk) && !g_spoiled[vk] && now - g_downAt[vk] < kModifierTap)
      ++g_taps[vk];
    g_down[vk] = false;
    return;
  }
  ++g_typed[vk];
  if (g_down[vk])
    return;
  g_down[vk] = true;
  g_downAt[vk] = now;
  g_spoiled[vk] = false;
  if (vk == VK_TAB || vk == VK_F4 || vk == VK_ESCAPE)
    for (int m : {VK_LMENU, VK_RMENU, VK_LCONTROL, VK_RCONTROL, VK_LSHIFT, VK_RSHIFT})
      g_spoiled[m] = true;
  if (g_capture >= 0)
  {
    if (vk == VK_DELETE)
      bind(g_capture, 0), g_capture = -1;
    else if (vk == VK_ESCAPE)
      g_capture = -1;
    else if (const Theirs* t = theirs(g_capture, vk))
      g_refused = t, g_capture = -1;
    else if (!nameOf(vk).empty())
      bind(g_capture, vk), g_capture = -1;
    g_typed[vk] = 0;
    return;
  }
  ++g_presses[vk];
}

void tick(bool menu)
{
  // Letters typed on VCPDFR's MDT are no keys of VCLS's, nor is the one that ended it. (The pad's buttons still are.)
  static bool typingWas = false;
  const bool typing = game::typing();
  if (!game::focused() || typing || typingWas)
  {
    // Keys let go in another window are never heard of.
    std::memset(g_down, 0, sizeof(g_down));
    std::memset(g_taps, 0, sizeof(g_taps));
    std::memset(g_presses, 0, sizeof(g_presses));
    std::memset(g_typed, 0, sizeof(g_typed));
  }
  typingWas = typing;
  g_nav = Nav{};
  if (menu)
  {
    g_nav.up = g_typed[VK_UP], g_nav.down = g_typed[VK_DOWN];
    g_nav.left = g_typed[VK_LEFT], g_nav.right = g_typed[VK_RIGHT];
    g_nav.ok = g_presses[VK_RETURN] > 0;
    g_nav.back = g_presses[VK_BACK] > 0 || g_presses[VK_ESCAPE] > 0;
    g_nav.okHeld = g_down[VK_RETURN];
  }
  for (int i = 0; i < KeyCount; ++i)
  {
    const int vk = g_keys[i].vk;
    g_hit[i] = vk && (modifier(vk) ? g_taps[vk] > 0 : g_presses[vk] > 0);
    // A tap that began and ended between two frames still counts as held for one.
    g_held[i] = vk && (g_down[vk] || g_presses[vk] > 0);
  }
  // On duty in VCPDFR, a number key with the right mouse button held is one of its commands.
  if (rightMouse() && game::onDuty())
    for (int k = Tone1; k <= Tone10; ++k)
      g_hit[k] = g_held[k] = false;
  std::memset(g_presses, 0, sizeof(g_presses));
  std::memset(g_typed, 0, sizeof(g_typed));
  std::memset(g_taps, 0, sizeof(g_taps));

  // The pad: LB with the d-pad, A or B; in the menu the d-pad, A and B alone.
  VhPad p{};
  if (!config::settings().pad || !getPadState(&p))
    p = VhPad{};
  const bool echo = game::now() - g_lastKey < kPadEcho;
  const WORD fresh = echo ? WORD(0) : WORD(p.buttons & ~g_pad & ~theirsNow(p));
  g_pad = p.buttons;
  g_padModifier = (p.buttons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0;
  if (menu && !g_padModifier)
  {
    g_nav.up += (fresh & XINPUT_GAMEPAD_DPAD_UP) != 0, g_nav.down += (fresh & XINPUT_GAMEPAD_DPAD_DOWN) != 0;
    g_nav.left += (fresh & XINPUT_GAMEPAD_DPAD_LEFT) != 0, g_nav.right += (fresh & XINPUT_GAMEPAD_DPAD_RIGHT) != 0;
    g_nav.ok = g_nav.ok || (fresh & XINPUT_GAMEPAD_A);
    g_nav.back = g_nav.back || (fresh & XINPUT_GAMEPAD_B);
    g_nav.okHeld = g_nav.okHeld || (p.buttons & XINPUT_GAMEPAD_A);
  }
  if (g_padModifier)
  {
    g_hit[Lights] = g_hit[Lights] || (fresh & XINPUT_GAMEPAD_DPAD_LEFT);
    g_hit[Siren] = g_hit[Siren] || (fresh & XINPUT_GAMEPAD_DPAD_DOWN);
    g_hit[Aux] = g_hit[Aux] || (fresh & XINPUT_GAMEPAD_DPAD_UP);
    g_hit[Menu] = g_hit[Menu] || (fresh & XINPUT_GAMEPAD_B);
    g_hit[Panel] = g_hit[Panel] || (fresh & XINPUT_GAMEPAD_A);
    if (fresh & XINPUT_GAMEPAD_DPAD_RIGHT)
      g_padCycle = true;
  }
  if (!(p.buttons & XINPUT_GAMEPAD_DPAD_RIGHT))
    g_padCycle = false;
  g_held[Cycle] = g_held[Cycle] || g_padCycle;
}

bool pressed(Key k)
{
  return g_hit[k];
}

bool held(Key k)
{
  return g_held[k];
}

double heldFor(Key k)
{
  const int vk = g_keys[k].vk;
  return vk && g_down[vk] ? game::now() - g_downAt[vk] : 0;
}

int code(Key k)
{
  return g_keys[k].vk;
}

const Nav& nav()
{
  return g_nav;
}

void keepFromGame(bool emergency, bool menu)
{
  if (emergency)
  {
    for (int k : {Lights, Siren, Cycle, Horn, Aux, Lock, Takedown, Menu, Panel})
      block(g_keys[k].vk);
    for (int k = HandsFree; k <= Tone10; ++k)
      block(g_keys[k].vk);
    if (g_padModifier)
      blockGameInput(VH_BLOCK_PAD_NAV);
  }
  if (menu)
  {
    // Only the menu's own keys: you can go on driving.
    for (int vk : {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_ESCAPE})
      blockGameKey(vk);
    blockGameInput(VH_BLOCK_PAD_NAV);
  }
  if (g_capture >= 0)
    blockGameInput(VH_BLOCK_KEYBOARD);
}

const char* title(Key k)
{
  return g_keys[k].title;
}

std::string keyName(Key k)
{
  return nameOf(g_keys[k].vk);
}

void capture(Key k)
{
  g_capture = k;
}

bool capturing(Key k)
{
  return g_capture == k;
}

bool capturing()
{
  return g_capture >= 0;
}

std::string clash(Key k)
{
  for (int i = 0; i < KeyCount; ++i)
    if (i != k && g_keys[k].vk && g_keys[i].vk == g_keys[k].vk)
      return g_keys[i].title;
  return {};
}

void vcpdfr(const std::string& settings)
{
  Ini s;
  s.parse(settings);
  for (Theirs& t : g_theirs)
  {
    std::string key = s.get("", t.id);
    const bool voice = std::strcmp(t.id, "voice_key") == 0;
    if (key.empty() || (voice && key.size() != 1))
      key = t.def; // as VCPDFR takes it
    const int vk = theirKey(key);
    t.vk = voice && s.get("", "voice") == "0" ? 0 : vk >= 0 ? vk : theirKey(t.def);
  }
  // Pad bindings from before its second layout are dropped by VCPDFR.
  const bool pad = std::atoi(s.get("", "pad_layout").c_str()) >= 2;
  auto button = [&](const char* id, unsigned def) { return pad ? theirButton(s.get("", id), def) : def; };
  g_theirModifier = button("pad_modifier", kLT);
  g_theirButtons = button("pad_menu", 0x0008) | button("pad_interact", 0x0001) | button("pad_traffic", 0x0004) | button("pad_radio", 0x0002);
  const std::string mdt = s.get("", "mdt_pad");
  g_theirButtons |= mdt.empty() ? 0x2000u : theirButton(mdt, 0x2000);
  g_theirPrompt = button("pad_action", 0x1000);
  g_theirVoice = s.get("", "voice") == "0" ? 0u : theirButton(s.get("", "voice_pad"), 0x0080);

  // Up to 1.5.1 two of VCLS's keys were VCPDFR's as well. Settings from then have them still: moved once.
  if (config::ini().get("keys", "layout") == kLayout)
    return;
  config::ini().set("keys", "layout", kLayout);
  config::touch();
  const struct
  {
    Key k;
    int was;
  } kMoved[] = {{Takedown, 'L'}, {Panel, 'K'}};
  for (const auto& m : kMoved)
    if (const Theirs* t = g_keys[m.k].vk == m.was ? theirs(m.k, m.was) : nullptr)
    {
      bind(m.k, parse(g_keys[m.k].def));
      if (!clash(m.k).empty())
        bind(m.k, 0);
      game::log("[keys] %s: %c is VCPDFR's (%s), now %s", g_keys[m.k].id, m.was, t->what, keyName(m.k).c_str());
    }
}

std::string policeHas(Key k)
{
  const Theirs* t = game::vcpdfr() ? theirs(k, g_keys[k].vk) : nullptr;
  return t ? t->what : "";
}

std::string policeClash()
{
  for (int k = 0; k < KeyCount; ++k)
  {
    const std::string what = policeHas(Key(k));
    if (!what.empty())
      return keyName(Key(k)) + " is a key of VCPDFR's (" + what + ") and of VCLS's (" + g_keys[k].title + ")";
  }
  if (game::vcpdfr() && (g_theirModifier == XINPUT_GAMEPAD_LEFT_SHOULDER || !g_theirModifier))
    return std::string("VCPDFR's pad buttons are ") + (g_theirModifier ? "held with LB, like" : "pressed alone, so they work with") + " VCLS's";
  return {};
}

std::string refused()
{
  const Theirs* t = g_refused;
  g_refused = nullptr;
  return t ? nameOf(t->vk) + " is VCPDFR's key (" + t->what + "). Pick another one for VCLS." : "";
}
}
