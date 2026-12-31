#include "jobs.h"
#include "unfinished.h"

#include "hud.h"
#include "police.h"

namespace jobs
{
using jobrules::Job;
namespace
{
bool g_loaded = false;
Job g_now = Job::Patrol;
int g_points[int(Job::Count)] = {};

std::wstring path()
{
  return core::dataDir() + L"jobs.ini";
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(path());
  const std::string was = ini.get("job", "patrol");
  for (int i = 0; i < int(Job::Count); ++i)
  {
    if (was == jobrules::key(Job(i)))
      g_now = Job(i);
    g_points[i] = std::max(0, ini.geti(std::string("points_") + jobrules::key(Job(i)), 0));
  }
}

void save()
{
  core::Ini ini;
  ini.load(path());
  ini.set("job", jobrules::key(g_now));
  for (int i = 0; i < int(Job::Count); ++i)
    ini.seti(std::string("points_") + jobrules::key(Job(i)), g_points[i]);
  ini.save(path());
}
} // namespace

Job now()
{
  load();
  return unfinished::on ? g_now : Job::Patrol;
}

bool is(Job j)
{
  return duty::on() && now() == j;
}

void choose(Job j)
{
  load();
  if (g_now == j)
    return;
  g_now = j;
  core::log("job: %s", jobrules::name(j));
  save();
}

void next(int by)
{
  const int n = int(Job::Count);
  choose(Job(((int(now()) + by) % n + n) % n));
}

int points(Job j)
{
  load();
  return g_points[int(j)];
}

int level(Job j)
{
  return jobrules::level(points(j));
}

std::string title()
{
  return jobrules::title(now(), level(now()));
}

void reward(Job j, int points, const std::string& why)
{
  load();
  const int before = level(j);
  g_points[int(j)] += std::max(0, points);
  save();
  core::log("job: %s +%d (%s): %d", jobrules::name(j), points, why.c_str(), g_points[int(j)]);
  if (level(j) > before)
    ui::toast(jobrules::title(j, level(j)), {"You're getting good at this.", core::fmt("%s, level %d of %d", jobrules::name(j), level(j) + 1, jobrules::kLevels)}, 8.0);
}

void rows(ui::Items& items)
{
  if (!unfinished::on)
    return;
  load();
  items.push_back(ui::section("Jobs"));
  for (int i = 0; i < int(Job::Count); ++i)
  {
    const Job j = Job(i);
    if (j == Job::Patrol)
      continue;
    const int l = level(j), p = points(j);
    const std::string value = l + 1 < jobrules::kLevels ? core::fmt("%d of %d", p, jobrules::need(l + 1)) : core::fmt("%d", p);
    ui::Item it = ui::info(jobrules::title(j, l), [value] { return value; }, jobrules::about(j));
    const float part = l + 1 < jobrules::kLevels ? float(p - jobrules::need(l)) / float(jobrules::need(l + 1) - jobrules::need(l)) : 1.f;
    it.bar = [part] { return part; };
    items.push_back(it);
  }
}
} // namespace jobs
