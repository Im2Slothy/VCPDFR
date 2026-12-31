// The notebook. What a plugin can hear, and how it draws.
//
// Every officer keeps one. This one fills itself in: who you stopped, who you booked and for what, what you bagged, with the
// time beside it. The last lines are on screen while you're on foot. It's kept in the plugins folder, so it's there tomorrow.
//
// Build it with sdk\vcpdfr\build.bat notebook, and put Notebook.dll in mods\vcpdfr\plugins.
#include "natives.h" // ViceHook's: drawRect, drawTextFont, the game's own functions

#include "../../vcpdfr.hpp"

#include <cstdio>
#include <deque>
#include <fstream>

using namespace vcpdfr;

static std::deque<std::string> page; // the last lines, newest at the back
static bool open_ = true;
static const size_t kLines = 5;

// The folder is UTF-8, as every text of VCPDFR's. Windows wants its own.
static std::wstring file(const char* name)
{
  const std::string s = folder() + name;
  std::wstring w(s.size(), L'\0');
  w.resize(size_t(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &w[0], int(w.size()))));
  return w;
}

static void write(const std::string& what)
{
  SYSTEMTIME t;
  GetLocalTime(&t);
  char when[16];
  snprintf(when, sizeof(when), "%02d:%02d  ", t.wHour, t.wMinute);
  page.push_back(when + what);
  if (page.size() > kLines)
    page.pop_front();
  std::ofstream(file("notebook.txt"), std::ios::app) << page.back() << "\n";
}

static void draw()
{
  if (!open_ || page.empty() || !shift::on() || menu::open() || PED::IS_PED_IN_ANY_VEHICLE(PLAYER::PLAYER_PED_ID(), FALSE, FALSE, FALSE))
    return;
  const float x = 0.016f, y = 0.30f, line = 0.021f, high = 0.040f + line * float(page.size());
  drawRect(x, y, 0.215f, high, 0xF3ECCFE8);            // paper
  drawRect(x + 0.010f, y, 0.0012f, high, 0xC4545480);  // its margin
  drawTextFont(shift::callsign().c_str(), x + 0.016f, y + 0.008f, 0.0165f, 0x6D28D9FF, 0, 2);
  for (size_t i = 0; i < page.size(); ++i)
    drawTextFont(page[i].c_str(), x + 0.016f, y + 0.032f + line * float(i), 0.0160f, 0x22222CFF, 0, 3);
}

VCPDFR_PLUGIN("Notebook", "1.0", "VCPDFR", "Writes down who you stopped, booked and ticketed, and what you bagged.")
{
  open_ = !std::ifstream(file("notebook-closed.txt"));

  listen("shift.start", [](const Event& e) { write("On duty. " + e.text("department")); });
  listen("person.stopped", [](const Event& e) { write((e.yes("driving") ? "Pulled over " : "Stopped ") + e.text("name")); });
  listen("person.ticket", [](const Event& e) { write("Ticket: " + e.text("name") + ", " + e.text("for") + (e.yes("signed") ? "" : " (wouldn't sign)")); });
  listen("person.booked", [](const Event& e) {
    const std::vector<std::string> charges = e.list("charges");
    write("Booked " + e.text("name") + (charges.empty() ? "" : ": " + charges.front()) + (charges.size() > 1 ? " and more" : ""));
  });
  listen("evidence.bagged", [](const Event& e) { write("Bag " + e.text("bag") + ": " + e.text("what")); });
  listen("call.over", [](const Event& e) { write(e.text("title") + ": " + e.text("outcome")); });
  listen("storm", [](const Event& e) { if (e.text("stage") == "overhead") write("It's here. Everybody inside."); });

  Row("Notebook", "What you did, on a page beside the road.").value([] { return open_ ? "OPEN" : "CLOSED"; }).press([] {
    open_ = !open_;
    if (open_)
      DeleteFileW(file("notebook-closed.txt").c_str());
    else
      std::ofstream(file("notebook-closed.txt")) << "closed\n";
  });

  everyFrame(draw);
  return true;
}
