#pragma once

// Keys and pad buttons. Keys come from ViceHook's handler, which keeps getting them while they're kept from the game.

#include "main.h"

#include <string>

namespace input
{
enum Key
{
  Lights,
  Siren,
  Cycle,
  Horn,
  Aux,
  Lock,
  Takedown,
  Menu,
  Panel, // the pointer on it
  Left,
  Right,
  Hazard,
  HandsFree,
  Radio,
  TakedownFlash,
  AlleyLeft,
  AlleyRight,
  Scene,
  TracerLeft,
  TracerRear,
  InnerEdge,
  TailCut,
  Override,
  Tone1,
  Tone10 = Tone1 + 9,
  KeyCount
};

struct Nav
{
  int up = 0, down = 0, left = 0, right = 0;
  bool ok = false, back = false;
  bool okHeld = false; // Enter or A still is
};

void load(); // the bindings, from the settings
void onKey(DWORD key, WORD repeats, BYTE scan, BOOL extended, BOOL alt, BOOL wasDown, BOOL isUp);
// Once a frame, before anything asks. MENU: the arrows, Enter and Backspace work the menu.
void tick(bool menu);
bool pressed(Key k);
bool held(Key k);
double heldFor(Key k); // seconds its key has been down, 0 when it's up
int code(Key k);       // its virtual-key code, 0 for none
const Nav& nav();
// Keeps from the game what VCLS uses: every frame.
void keepFromGame(bool emergency, bool menu);

const char* title(Key k);
std::string keyName(Key k);
void capture(Key k); // the next key pressed becomes K's; Esc leaves it, Delete takes it away
bool capturing(Key k);
bool capturing();
std::string clash(Key k); // what else in VCLS has the same key, "" nothing

// VCPDFR's keys and pad buttons, from the text of its settings (vcpdfr.ini; what isn't in it has VCPDFR's default). None of
// its keys can be given to VCLS after that, and its pad buttons are left to it.
void vcpdfr(const std::string& settings);
std::string policeHas(Key k);  // what VCPDFR does with K's key, "" nothing
std::string policeClash();     // the first key both have, in words, "" none
std::string refused();        // a key of VCPDFR's was pressed for one of VCLS's: said once
}
