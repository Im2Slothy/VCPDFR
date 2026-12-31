#pragma once

#include "config.h"

namespace menu
{
// The vehicle you drive, as the menu may change it.
struct Vehicle
{
  bool any = false, emergency = false, added = false; // added: only because you said so
  uint64_t model = 0;
  config::Service service = config::Service::Police;
  control::Loadout* loadout = nullptr;
};
// Where the sirens folder is, for the menu to say.
void setSirensFolder(const std::string& path);

bool open();
void toggle();
void close();
// Once a frame while it is open: works its keys and draws it.
void tick(const Vehicle& v);
// TRUE once after "every vehicle's tones may have changed": read the loadouts again.
bool changedAll();
}
