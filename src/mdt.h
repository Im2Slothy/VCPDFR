#pragma once

// The MDT on your patrol car's laptop (mdt.cpp); its own pages, names and plates, are in mdtpages.cpp.

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "game.h"
#include "ui.h"

namespace mdt
{
struct Tab
{
  std::string name;
  std::function<void()> open;  // pushes the tab's page (the menu's pages were just dropped)
  std::function<int()> count;  // the number beside its name (none: 0 or no function)
  std::vector<Tab> more = {};  // a tab of tabs: its page lists these
};
void setTabs(std::vector<Tab> tabs);

// The bar along the top.
struct Step // a button of the row under the bar: what you're doing
{
  std::string name;
  bool on = false;             // it's that now
  std::function<void()> press; // none: it lights up by itself
  bool ask = false;            // it's waiting for you to press it
};
struct Header
{
  std::string unit, department, callsign, shift, state;
  uint32_t color = 0x2FBF71FF; // the state's
  std::vector<Step> steps;
};
void setHeader(const Header& h);

void open();
void openAt(const std::string& tab); // on this tab
void close();
bool up();     // open, or its camera is on its way there or back (not while it's out of the way of your gun)
bool usable(); // parked at the wheel of a police car, and closed
int key();     // its key (0: none)
std::string padName(); // its buttons on a pad, "LT + B" ("" none)

void tick(double now); // before ui::tick, which draws it
void after();          // after ui::tick
void redraw();         // the last picture again, while the main script waits
void clear();
void reload();

// ---- Its own pages ----
void openPeople();
void openPlates();
void openPerson(const std::string& name); // their page when they're with you, else what's on file under that name
void openCar(const Vehicle& v);
// Somebody who isn't here: what's on file, as a page.
void openKept(const std::string& name, std::shared_ptr<const Card> card);
// What the state has on someone right now, to keep (records.cpp).
std::shared_ptr<const Card> cardNow(const Ped& p);
} // namespace mdt
