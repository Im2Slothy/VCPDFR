#pragma once

// What VCLS asks of the game and tells it to do. Script fiber only.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "extras.h"
#include "main.h"

#include <cstdint>
#include <string>

// Vice City Lights & Sirens, made from 6LS 1.5.4 (GPL-3.0, github.com/LPDFRMOD/6LS) and changed since December 2026.
#define MOD_NAME "Vice City Lights & Sirens"
#define MOD_VERSION "0.1.0"

extern HMODULE g_module;

namespace game
{
void log(const char* f, ...);
double now(); // seconds
bool has(uint64_t native);
// FALSE when this game build lacks something VCLS can't do without.
bool ready();

bool exists(const Entity& e);
bool dead(const Entity& e);
Vehicle driving(); // the vehicle you're at the wheel of
uint64_t model(const Vehicle& v);
uint64_t modelKey(const char* name);
int vehicleClass(const Vehicle& v);
bool police(const Vehicle& v); // the game's own word for a law enforcement vehicle
float speed(const Vehicle& v);
Vehicle trailer(const Vehicle& v);
Vehicle patrolCar(); // VCPDFR builds patrol cars the game takes for plain ones
bool vcpdfr();             // VCPDFR is loaded
bool onDuty();

// What VCPDFR has for a plugin that works the siren (after its 0.9.6). In an older one, or with none, there is no light
// bar to go by, no prompt and no menu.
bool lightBar(const Vehicle& v, int* stage); // FALSE: VCPDFR has no say in V's lights. 0 off, 1 lights, 2 with siren
void setLightBar(int stage);
void takeSiren(bool take);
int promptKey();        // the key that answers the prompt on screen, 0 with none
void shareKey(int vk);  // held for VCLS: VCPDFR takes it only as a short tap
bool policeMenuOpen();
bool typing(); // a name or a plate is being typed on its MDT
bool callBackup(bool urgent); // FALSE: you aren't on duty in VCPDFR
int backup();                 // how many units are with you
void closePoliceMenu();

bool lights(const Vehicle& v);
void setLights(const Vehicle& v, bool on, bool insist);
void muteFactorySiren(const Vehicle& v, bool on);
bool factorySirenSounds(const Vehicle& v);
void sirenWithNoDriver(const Vehicle& v, bool on); // the game's siren goes on when you're out
void highBeams(const Vehicle& v, bool on);
enum class Headlights
{
  Automatic, // by day and night, as the game has it
  Off
};
void headlights(const Vehicle& v, Headlights to); // and the tail lamps
bool headlightButton();                           // the game's own
// The light bar's flash patterns, 1 to kPatterns: a car has some of them. Setting one switches the lights on.
constexpr int kPatterns = 4;
bool hasPattern(const Vehicle& v, int n);
void setPattern(const Vehicle& v, int n);
extras::Body body(const Vehicle& v);
void light(const Vehicle& v, const extras::Lamp& l); // drawn for one frame
void enableHorn(const Vehicle& v, bool on);
bool hornButton(); // the game's own, on the pad or the keyboard
bool exitButton(); // the game's own for getting out
void indicators(const Vehicle& v, bool left, bool right);
// The way the mouse or the right stick turns the camera now, -1 to 1: to the right, and down. Then it stays where it is
// for this frame.
void look(float* x, float* y);

// How a vehicle is heard: how far the camera is from it, and how much to the right (-1 to 1).
void heard(const Vehicle& v, float* distance, float* side);
int hour();
bool focused();
float aspect(); // the window's height over its width
float height(); // of the window, in pixels
}
