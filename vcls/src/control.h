#pragma once

// What the siren box does when its buttons are pressed. Only rules: no game, no sound, no drawing, so the tests can
// press every button.

#include "synth.h"

#include <vector>

namespace control
{
// What the keys of a panel do.
enum class Fn
{
  None,
  Off,    // the lever: all the way left
  Lights, // lights, no siren
  LightsSiren,
  LightsKey, // on and off
  Siren,
  Aux,
  Lock,
  Standby,
  Wail,
  Yelp,
  T3,
  Manual, // while it is held
  Horn,   // and this
  HandsFree,
  Radio,
  Takedown,
  TakedownFlash,
  AlleyLeft,
  AlleyRight,
  Scene,
  TracerLeft,
  TracerRear,
  InnerEdge,
  TailCut,
  Override,
  Left,
  Right,
  Hazard,
  Count
};

// How a tone may be reached.
enum class Use
{
  CycleAndKey, // the cycle button and its own number key
  CycleOnly,
  KeyOnly,
  Off,
  Count
};

// The tones of one vehicle, as indexes into the list of all tones (-1: none).
struct Loadout
{
  std::vector<int> tones;
  std::vector<Use> use; // one for each of tones
  int horn = -1, manual = -1, manualHorn = -1, aux = -1;
  int source = 0;        // config::Source
  bool gameSiren = true; // the vehicle has a siren the game can sound

  int next(int tone) const; // the next one the cycle button reaches after TONE (-1: from the start)
  bool cycles(int tone) const;
  bool setUse(size_t i, Use u); // false, and nothing changed, when no tone would be left to cycle
};

struct Rules
{
  bool standby = true;       // the siren starts on the first tone again; off: on the one used last
  bool hornCutsSiren = true; // the siren pauses while the air horn sounds
  bool parkKill = false;     // the siren stops when you get out
  bool tapStarts = false;    // the cycle button tapped with only the lights on: the siren, and it stays on
  double tapFor = 0.3;       // seconds that tap may last; held longer it sounds while it's held
  bool clickHorn = false, clickManual = false;
  double remindEvery = 0;    // seconds with lights on and no siren between two reminders; 0 none
  bool handsFree = false;    // a tap of the horn button is the next tone (the game's, after the last one: all off)
  int lockFirst = 5, lockEvery = 10; // presses on a locked box until the first reminder, and between later ones
};

// The buttons this frame.
struct Buttons
{
  bool lights = false, siren = false, aux = false, lock = false; // pressed
  bool cycle = false, horn = false;                              // held
  int tone = -1;                                                 // number key pressed: 0 is the first tone
  bool manual = false; // held: the manual tone, over a siren too
  bool next = false;   // pressed: a siren, its next tone, and after the last one none
  bool nextOff = false; // the same, but after the last one everything goes off: the lights too
  int pick = -1;       // pressed: this one of all tones, or off when it is on. The lights come on for it
  int stage = -1;      // the lever was put there: 0 off, 1 lights, 2 lights and siren
  bool other = false;  // another key was pressed, which is nothing to the siren
};

// One vehicle's siren box.
struct Box
{
  bool lights = false;
  int main = -1, aux = -1, air = -1; // tones on (-1: off)
  int last = -1;                     // the main tone used last
  bool mainPaused = false;           // under the air horn
  bool cycleHeld = false, hornHeld = false;
  bool manual = false;               // the cycle button is being held as a manual siren
  double tryAt = -1;                 // when the cycle button started the siren, while it's still held
  bool man = false;                  // the manual siren's own key is
  double quietSince = 0;

  int sounding() const { return mainPaused ? -1 : main; }
  bool onManual() const { return (manual || man) && air >= 0; }
};

struct Outcome
{
  int lights = -1; // 1 switch them on, 0 off
  bool lockToggled = false, lockedReminder = false;
  std::vector<synth::Click> clicks;
};

class Panel
{
public:
  bool locked = false;
  // LIGHTSON: what the game says of the car's lights now (its own siren button works them too).
  Outcome step(Box& b, const Loadout& l, const Rules& r, const Buttons& now, bool lightsOn, double time);
  // You got out.
  static void leave(Box& b, const Rules& r);
  // The lights went off, or the car is gone: every siren stops.
  static void silence(Box& b);

private:
  int m_lockedPresses = 0;
};

// A button that is one thing when it's tapped, and another when it's held.
struct TapOrHold
{
  enum What
  {
    Nothing,
    Tapped, // it was let go in time
    Held    // it no longer is a tap: said once
  };
  explicit TapOrHold(double most = 0.25) : m_most(most) {} // seconds a tap lasts
  What step(bool down, double time);
  bool holding() const { return m_long; }

private:
  double m_most, m_since = -1;
  bool m_long = false;
};

// Turn signals and hazards.
struct Signals
{
  enum State
  {
    None,
    Left,
    Right,
    Hazard
  };
  State state = None;
  double hazardHold = 0.75;  // seconds the hazard button is held
  double cancelAfter = 3.0;  // a turn signal goes off after this long above cancelSpeed
  float cancelSpeed = 6.f;   // m/s
  // TRUE when state changed.
  bool step(bool left, bool right, bool hazardHeld, float speed, double time, std::vector<synth::Click>* clicks);
  void hazard(std::vector<synth::Click>* clicks); // on or off, at once

private:
  double m_heldSince = -1, m_fastSince = -1;
  bool m_answered = false;
};
}
