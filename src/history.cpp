#include "history.h"

#include "core.h"

#include <ctime>

namespace history
{
namespace
{
std::vector<historyrules::Event> g_all;
bool g_loaded = false, g_unread = false;

std::wstring path()
{
  return core::dataDir() + L"history.txt";
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  std::string text;
  g_unread = !core::readText(path(), &text);
  g_all = historyrules::read(text);
}

void save()
{
  historyrules::prune(g_all);
  if (g_unread) // (there, but it couldn't be read: never written over)
    return;
  std::string text;
  for (const historyrules::Event& e : g_all)
    text += historyrules::write(e);
  core::writeText(path(), text);
}
} // namespace

void add(historyrules::Kind kind, const std::string& who, const std::string& what, const std::string& where)
{
  load();
  historyrules::Event e;
  e.at = static_cast<long long>(std::time(nullptr));
  e.kind = kind, e.who = who, e.what = what, e.where = where;
  g_all.push_back(e);
  save();
}

const std::vector<historyrules::Event>& all()
{
  load();
  return g_all;
}

void printed(size_t i)
{
  load();
  if (i < g_all.size() && !g_all[i].printed)
    g_all[i].printed = true, save();
}

bool knows(const std::string& who)
{
  load();
  for (const historyrules::Event& e : g_all)
    if (!who.empty() && e.who == who)
      return true;
  return false;
}

int count(historyrules::Kind kind)
{
  load();
  int n = 0;
  for (const historyrules::Event& e : g_all)
    n += e.kind == kind ? 1 : 0;
  return n;
}
} // namespace history
