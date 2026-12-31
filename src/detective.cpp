#include "detective.h"
#include "unfinished.h"

#include "casefile.h"
#include "dressing.h"
#include "fleet.h"
#include "history.h"
#include "hud.h"
#include "jobs.h"
#include "mdt.h"
#include "radio.h"

#include <ctime>
#include <sstream>

namespace detective
{
namespace
{
using namespace casefile;
constexpr int kSpeaker = 0, kWitnessMan = 1, kFirst = 2, kPeople = 5; // the suspects are 2, 3 and 4
constexpr float kMake = 135.f, kDrop = 260.f;

// ---- What's kept ----
struct Pending // the lab, the records, the judge: it comes in after a while
{
  int fact = -1;       // -1: the judge, about WHO
  int who = -1;
  double at = 0;
};
struct Open
{
  bool on = false;
  Case c;
  Known k;
  std::vector<int> unread;
  int wrong = 0, thin = 0;
  bool warrant[3] = {};
  Vector3 homes[3] = {};
  dressing::Notes looks[kPeople];
  std::vector<Pending> pending;
  int held = -1;          // the suspect the prosecutor is looking at
  double verdictAt = 0;
  double opened = 0;
} g;
std::vector<int> g_lately;
double g_next = 0;
bool g_loaded = false, g_dirty = false, g_unread = false;
double g_saveAt = 0;

// ---- Who's in the world ----
struct Actor
{
  Ped ped;
  bool making = false, mine = false, met = false;
  int fails = 0;
  double tryAt = 0, faceAt = 0;
  int blip = 0;
  // An arrest that isn't simple
  bool going = false;
  double goSince = 0;
  Vehicle car;
};
Actor g_people[kPeople];
struct Scene
{
  bool making = false, built = false, seen = false;
  Vehicle car;
  Ped officer;
  Vector3 at{}, clue[3] = {}; // what the place says, the fresh trace, the old one
  bool placed = false;
  double since = 0, tryAt = 0;
} g_scene;
int g_sceneBlip = 0, g_homeBlips[3] = {};
int g_gen = 0;
int g_searching = -1;
double g_searchUntil = 0;
double g_tipAt = 0;

std::wstring path()
{
  return core::dataDir() + L"detective.txt";
}

bool sane(Vector3 v)
{
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::fabs(v.x) < 30000.f && std::fabs(v.y) < 30000.f;
}

Vector3 placeAt(int i)
{
  const Place& p = kPlaces[i];
  return game::vec(p.x, p.y, p.z);
}

void save()
{
  if (g_unread)
    return;
  std::string s = "vcpdfr-case 1\nlately";
  for (int l : g_lately)
    s += core::fmt(" %s", kStories[l].id);
  s += "\n";
  if (g.on)
  {
    s += core::fmt("case %s %016llX %d %d %d %d\n", kStories[g.c.story].id, (unsigned long long)g.c.seed, g.c.place, g.c.spots[0], g.c.spots[1], g.c.spots[2]);
    s += "facts";
    for (int f : g.k.facts)
      s += core::fmt(" %d", f);
    s += "\n";
    s += core::fmt("state %d %d %d %d %d %d\n", g.wrong, g.thin, int(g.warrant[0]), int(g.warrant[1]), int(g.warrant[2]), g.held);
    for (int i = 0; i < 3; ++i)
      s += core::fmt("home %d %.1f %.1f %.1f\n", i, g.homes[i].x, g.homes[i].y, g.homes[i].z);
    for (const Pending& p : g.pending)
      s += core::fmt("pending %d %d\n", p.fact, p.who);
    for (int i = 0; i < kPeople; ++i)
      if (!g.looks[i].empty())
        s += core::fmt("look %d ", i) + dressing::text(g.looks[i]) + "\n";
  }
  core::writeText(path(), s);
  g_dirty = false;
}

int storyBy(const std::string& id)
{
  for (int i = 0; i < kStoryCount; ++i)
    if (id == kStories[i].id)
      return i;
  return -1;
}

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  std::string text;
  g_unread = !core::readText(path(), &text);
  std::istringstream in(text);
  std::string line;
  const double now = core::now();
  while (std::getline(in, line))
  {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    std::istringstream l(line);
    std::string what;
    l >> what;
    if (what == "lately")
    {
      for (std::string id; l >> id;)
        if (const int s = storyBy(id); s >= 0)
          g_lately.push_back(s);
    }
    else if (what == "case")
    {
      std::string id, seed;
      int place = -1, spots[3] = {-1, -1, -1};
      l >> id >> seed >> place >> spots[0] >> spots[1] >> spots[2];
      const int s = storyBy(id), n = int(std::size(kPlaces));
      if (!l || s < 0 || place < 0 || place >= n || std::any_of(spots, spots + 3, [n](int i) { return i < 0 || i >= n; }))
        continue; // (from another version: that case is gone, a new one comes)
      g.on = true;
      g.c = cast(s, std::strtoull(seed.c_str(), nullptr, 16));
      g.c.place = place;
      std::copy(spots, spots + 3, g.c.spots);
      g.opened = now;
    }
    else if (!g.on)
      continue;
    else if (what == "facts")
      for (int f; l >> f;)
        g.k.add(f);
    else if (what == "state")
    {
      int w[3] = {}, held = -1;
      l >> g.wrong >> g.thin >> w[0] >> w[1] >> w[2] >> held;
      for (int i = 0; i < 3; ++i)
        g.warrant[i] = w[i] != 0;
      if (l && held >= 0 && held < 3)
        g.held = held, g.verdictAt = now + 60.0;
    }
    else if (what == "home")
    {
      int i = -1;
      Vector3 v{};
      l >> i >> v.x >> v.y >> v.z;
      if (l && i >= 0 && i < 3 && sane(v))
        g.homes[i] = v;
    }
    else if (what == "pending")
    {
      Pending p;
      l >> p.fact >> p.who;
      if (l && (valid(p.fact) || (p.fact == -1 && p.who >= 0 && p.who < 3)))
        p.at = now + core::randFloat(25.f, 50.f), g.pending.push_back(p);
    }
    else if (what == "look")
    {
      int i = -1;
      std::string rest;
      l >> i;
      std::getline(l, rest);
      if (i >= 0 && i < kPeople)
        dressing::read(rest, &g.looks[i]);
    }
  }
  if (g.on)
    core::log("detective: \"%s\" goes on, %d things found out", g.c.s().title, int(g.k.facts.size()));
}

// On a shift as a detective: a case waits while you do another job.
bool working() { return duty::on() && jobs::is(jobrules::Job::Detective); }

void changed()
{
  g_dirty = true;
}

// ---- The case and its people ----
const Person& person(int i)
{
  return i == kSpeaker ? g.c.speaker : i == kWitnessMan ? g.c.witness : g.c.people[i - kFirst];
}

std::string crimeAt()
{
  return std::string(g.c.s().crime);
}

// The things worth going after next, in a few words.
std::string nextStep()
{
  if (g.held >= 0)
    return "The prosecutor is looking at your case";
  if (!g.k.has(kBrief))
    return "Go to the scene and talk to the officer there";
  if (!g.k.has(kVictim) && !g_people[kSpeaker].fails)
    return "Talk to " + g.c.speaker.first + ", who called it in";
  if (!g.k.has(kTraceNew) || !g.k.has(kTraceOld) || !g.k.has(kScene))
    return "Look for traces at the scene";
  for (int i = 0; i < 3; ++i)
    if (g.warrant[i] && !g.k.has(kSearch + i))
      return "You have a warrant: search " + g.c.people[i].first + "'s place";
  int best = 0;
  bool asked = false;
  for (int i = 0; i < 3; ++i)
  {
    best = std::max(best, points(g.c, g.k, i));
    asked = asked || g.k.has(kWhere + i);
  }
  if (best >= 5)
    return "You have enough. Make the arrest";
  if (!asked)
    return "Talk to the three who could have done it";
  return "Compare what they said, or look into them on the case board";
}

// Something new is known. SAY: with a card on screen.
void learn(int fact, bool show)
{
  if (!g.k.add(fact))
    return;
  changed();
  core::log("detective: found out %d (%s)", fact, titleOf(g.c, fact).c_str());
  if (show)
  {
    ui::toast(titleOf(g.c, fact), {textOf(g.c, fact)}, 11.0);
    radio::sfx(radio::Sfx::Plate);
  }
  else
    core::notify("Added to your case: %s", titleOf(g.c, fact).c_str());
  if (!show)
    return;
  g.unread.push_back(fact);
}

void send(int fact, int who, float lo, float hi)
{
  for (const Pending& p : g.pending)
    if (p.fact == fact && p.who == who)
      return;
  g.pending.push_back({fact, who, core::now() + core::randFloat(lo, hi)});
  changed();
}
bool waiting(int fact, int who)
{
  return std::any_of(g.pending.begin(), g.pending.end(), [&](const Pending& p) { return p.fact == fact && p.who == who; });
}

// ---- Where ----
int pickPlace(const std::function<bool(const Place&)>& want, Vector3 from, float lo, float hi, const std::vector<int>& taken)
{
  std::vector<int> fits;
  for (int i = 0; i < int(std::size(kPlaces)); ++i)
  {
    const float d = game::dist2d(placeAt(i), from);
    if (d < lo || d > hi || !want(kPlaces[i]))
      continue;
    bool close = false;
    for (int t : taken)
      close = close || t == i || game::dist2d(placeAt(t), placeAt(i)) < 90.f;
    if (!close)
      fits.push_back(i);
  }
  return fits.empty() ? -1 : fits[size_t(core::randInt(0, int(fits.size()) - 1))];
}

bool anyone(const Place& p) // somewhere you can meet anybody
{
  return p.kind != PlaceKind::Bank;
}

bool begin()
{
  const uint64_t seed = mix(uint64_t(std::time(nullptr)) * 1315423911ull + uint64_t(core::randInt(1, 1000000)));
  const Vector3 here = game::pos(game::me());
  // A story that has a place not too far from here; what you had lately comes last.
  for (int go = 0; go < 6; ++go)
  {
    const int story = next(g_lately, mix(seed + uint64_t(go)));
    const Story& s = kStories[story];
    const auto right = [&](const Place& p) { return std::find(s.places.begin(), s.places.end(), p.kind) != s.places.end(); };
    int at = -1;
    for (const auto& r : {std::pair<float, float>{260.f, 1500.f}, {260.f, 3200.f}, {150.f, 6000.f}})
      if (at < 0)
        at = pickPlace(right, here, r.first, r.second, {});
    if (at < 0)
      continue;
    Open o;
    o.c = cast(story, seed);
    o.c.place = at;
    std::vector<int> taken = {at};
    bool ok = true;
    for (int i = 0; i < 3 && ok; ++i)
    {
      const Spot want = s.suspects[i].spot;
      int spot = -1;
      for (const auto& r : {std::pair<float, float>{180.f, 1300.f}, {180.f, 2600.f}})
        if (spot < 0)
          spot = pickPlace([want](const Place& p) { return casefile::fits(want, p.kind); }, placeAt(at), r.first, r.second, taken);
      for (const auto& r : {std::pair<float, float>{150.f, 1800.f}, {100.f, 5000.f}})
        if (spot < 0)
          spot = pickPlace(anyone, placeAt(at), r.first, r.second, taken);
      ok = spot >= 0;
      if (ok)
        o.c.spots[i] = spot, taken.push_back(spot);
    }
    if (!ok)
      continue;
    o.on = true;
    o.opened = core::now();
    g = o;
    g_lately.push_back(story);
    if (g_lately.size() > 24)
      g_lately.erase(g_lately.begin());
    save();
    core::log("detective: new case \"%s\" at %s (%.0f m), the culprit is suspect %d, seed %016llX", s.title, kPlaces[at].name,
              game::dist2d(here, placeAt(at)), g.c.culprit + 1, (unsigned long long)g.c.seed);
    return true;
  }
  return false;
}

// ---- Models ----
uint64_t modelFor(int who)
{
  const Person& p = person(who);
  const uint64_t s = mix(g.c.seed + uint64_t(who) * 7919u);
  static const std::vector<const char*> kOldM = {"a_m_o_aa_genpopcuban_mixed_mixed_mid_00", "a_m_o_aa_genpopretireecasual_mixed_mixed_mid_00", "a_m_o_aa_activewear_casual_mixed_mid_00"},
      kOldF = {"a_f_o_aa_genpopcuban_mixed_mixed_mid_00", "a_f_o_aa_genpopretireecasual_mixed_mixed_mid_00", "a_f_o_aa_activewear_casual_mixed_mid_00"},
      kYoungM = {"a_m_y_aa_genpop_casual_mixed_mid_00", "a_m_y_aa_hipsterarty_casual_mixed_mid_00", "a_m_y_aa_streetwear_casual_mixed_mid_00", "a_m_y_aa_genpopcuban_casual_mixed_mid_00"},
      kYoungF = {"a_f_y_aa_genpop_casual_mixed_mid_00", "a_f_y_aa_hipsterarty_casual_mixed_mid_00", "a_f_y_aa_streetwear_casual_mixed_mid_00", "a_f_y_aa_hiphop_casual_mixed_mid_00"},
      kM = {"a_m_x_aa_genpop_casual_mixed_mid_00", "a_m_x_aa_daywear_casual_mixed_mid_00", "a_m_x_aa_genpop_mixed_mixed_mid_02", "a_m_x_aa_genpopcuban_casual_mixed_mid_00", "a_m_x_aa_localdaywear_casual_mixed_mid_00",
            "a_m_x_aa_genpoptowners_casual_mixed_low_00", "a_m_m_aa_corporate_formal_mixed_high_00", "a_m_x_aa_shopping_mixed_mixed_high_00"},
      kF = {"a_f_x_aa_genpop_casual_mixed_mid_00", "a_f_x_aa_daywear_casual_mixed_mid_00", "a_f_x_aa_genpop_mixed_mixed_mid_02", "a_f_x_aa_genpopcuban_casual_mixed_mid_00", "a_f_x_aa_localdaywear_casual_mixed_mid_00",
            "a_f_x_aa_genpoptowners_casual_mixed_low_00", "a_f_m_aa_corporate_formal_mixed_high_00", "a_f_x_aa_shopping_mixed_mixed_high_00"};
  const auto& v = p.age >= 56 ? (p.woman ? kOldF : kOldM) : p.age < 27 ? (p.woman ? kYoungF : kYoungM) : (p.woman ? kF : kM);
  return game::modelKey(v[size_t(s % v.size())]);
}

// ---- Making them ----
bool still(int gen)
{
  return gen == g_gen && g.on;
}

void drop(Actor& a, bool take)
{
  game::blipRemove(a.blip);
  if (a.ped.valid())
  {
    if (a.mine)
      game::unclaim(a.ped);
    if (game::exists(a.ped) && a.mine)
    {
      Ped p = a.ped;
      if (!take || game::inSight(p) || !game::removePed(p))
      {
        game::ignoreWorld(a.ped, false);
        game::clearTasks(a.ped, false);
        game::wander(a.ped);
        game::release(a.ped);
      }
    }
  }
  a = Actor{};
}

void buildPerson(int who, Vector3 at, float heading, int gen)
{
  Actor& a = g_people[who];
  const auto going = [gen] { return still(gen); };
  if (!going())
    return;
  const dressing::Notes looks = g.looks[who];
  Ped p = dressing::make(modelFor(who), at, heading, looks, going);
  if (!game::exists(p) || !going())
  {
    if (gen == g_gen)
      a.making = false, ++a.fails, a.tryAt = core::now() + 8.0;
    return;
  }
  const Person& me = person(who);
  persona::Override o;
  o.first = me.first, o.last = me.last, o.age = me.age;
  o.noWarrant = true;
  o.armed = who >= kFirst && who - kFirst == g.c.culprit && reaction(g.c, who - kFirst) == Reaction::Fights ? 1 : 0;
  o.attitude = who < kFirst ? 1 : roll(g.c.seed, 40 + who, 3);
  o.nerve = 80;
  persona::setOverride(p, o);
  persona::identify(p); // (you came to see them: you know who they are)
  a.ped = p, a.mine = true, a.making = false, a.fails = 0;
  core::log("detective: %s stands %.0f m from you", me.name().c_str(), game::distTo(p));
  if (looks.empty())
  {
    dressing::waitDressed(p, going);
    WAIT(600);
    dressing::Notes n;
    if (going() && game::exists(p) && g_people[who].ped == p && dressing::take(p, &n))
      g.looks[who] = n, changed();
  }
}

// Near a place: where somebody can stand on foot, REACH from it.
bool standNear(Vector3 at, float lo, float hi, Vector3* out)
{
  for (int i = 0; i < 10; ++i)
  {
    const float a = core::randFloat(0.f, 6.2831853f), r = core::randFloat(lo, hi);
    Vector3 s;
    if (fleet::footSpot(game::vec(at.x + std::cos(a) * r, at.y + std::sin(a) * r, at.z), &s) && game::dist2d(s, at) < hi + 25.f &&
        std::fabs(s.z - at.z) < 12.f)
    {
      *out = s;
      return true;
    }
  }
  return false;
}

float towards(Vector3 from, Vector3 to)
{
  return std::atan2(from.x - to.x, to.y - from.y) * 57.29578f;
}

void buildScene(int gen)
{
  const auto going = [gen] { return still(gen); };
  if (!going())
    return;
  const Vector3 at = placeAt(g.c.place);
  Vector3 road{}, foot{};
  float heading = 0.f;
  Scene s = g_scene;
  if (fleet::curbNear(at, &road) && game::dist2d(road, at) < 70.f)
  {
    Vector3 node;
    if (!fleet::roadAt(road, &node, &heading))
      heading = 0.f;
    const std::string key = duty::jurisdictionKey(), code = duty::jurisdictionCode();
    s.car = fleet::spawnVehicle(fleet::forDepartment(key, code, duty::jurisdiction().find("Sheriff") != std::string::npos), road, heading, key, code);
    if (game::exists(s.car))
    {
      game::keep(s.car);
      game::claim(s.car);
      fleet::holdUntilBuilt(s.car);
    }
  }
  if (going() && standNear(game::exists(s.car) ? road : at, 2.f, 7.f, &foot))
  {
    s.officer = fleet::spawnPed(duty::streetOfficers(duty::jurisdictionCode(), core::chance(0.5f)), foot, towards(foot, game::pos(game::me())));
    if (game::exists(s.officer))
    {
      game::keep(s.officer);
      game::claim(s.officer);
      game::ignoreWorld(s.officer, true);
      game::scenario(s.officer, game::scene::kNotebook);
    }
  }
  if (!going())
  {
    for (Entity e : {Entity(s.officer), Entity(s.car)})
      if (game::exists(e))
        game::unclaim(e);
    Ped o = s.officer;
    if (game::exists(o))
      game::removePed(o);
    if (game::exists(s.car))
      game::removeVehicle(s.car);
    return;
  }
  s.making = false, s.built = true, s.since = core::now();
  g_scene = s;
  core::log("detective: the scene stands: %s, %s", game::exists(s.car) ? "a patrol car" : "no car", game::exists(s.officer) ? "an officer" : "no officer");
}

void leaveScene()
{
  game::blipRemove(g_sceneBlip);
  Scene s = g_scene;
  g_scene = Scene{};
  if (game::exists(s.officer))
  {
    game::unclaim(s.officer);
    if (game::inSight(s.officer) || !game::removePed(s.officer))
    {
      game::ignoreWorld(s.officer, false);
      game::clearTasks(s.officer, false);
      if (game::exists(s.car))
        game::enterVehicle(s.officer, s.car, -1, 1.f);
      game::release(s.officer);
    }
  }
  if (game::exists(s.car))
  {
    game::unclaim(s.car);
    if (game::inSight(s.car) || !game::removeVehicle(s.car))
      game::release(s.car);
  }
}

void everybodyHome()
{
  ++g_gen;
  for (Actor& a : g_people)
    drop(a, true);
  leaveScene();
  for (int& b : g_homeBlips)
    game::blipRemove(b);
  g_searching = -1;
}

void close(const char* why)
{
  core::log("detective: \"%s\" is over: %s", g.c.s().title, why);
  everybodyHome();
  g = Open{};
  g_next = core::now() + core::randFloat(180.f, 360.f);
  save();
}

// ---- Talking ----
void says(int who, const std::string& asked, int fact, const std::string& else_ = "")
{
  if (radio::asking())
    return;
  const std::string text = fact >= 0 ? textOf(g.c, fact) : else_;
  const Ped p = g_people[who].ped;
  const std::string name = person(who).name();
  const uint64_t seed = g.c.seed;
  radio::youSay(asked, [=] {
    if (!g.on || g.c.seed != seed)
      return;
    if (p.valid() && game::exists(p) && !game::dead(p))
      radio::pedSay(p, text, true);
    std::vector<std::string> notes;
    const bool fresh = fact >= 0 && !g.k.has(fact);
    if (fresh)
      learn(fact, false);
    // What the witness told you, heard with your own ears.
    if (who >= kFirst && *kTraits[g.c.trait].talk && g.k.has(kWitness) && hasTrait(g.c, who - kFirst) && fact >= 0 && (kindOf(fact) == kWhere || kindOf(fact) == kKnows))
      notes.push_back("(That's how the witness said they talked.)");
    if (fresh && fact == kWitness)
      notes.push_back("(Remember that when you talk to the others.)");
    hud::dialogue(name, who < kFirst ? 1 : persona::of(p).attitude, text, asked, notes);
  });
}

void ask(int who, int fact)
{
  static const char* const kAskWhere[] = {"Where were you when it happened?", "Tell me about that night. Where were you?", "Walk me through your evening."};
  const Person& p = person(who);
  std::string q;
  switch (kindOf(fact))
  {
  case kVictim: q = g.c.s().away ? "I'm sorry. Can you tell me about " + g.c.victim.first + "?" : "I'm the detective on this. Tell me what happened."; break;
  case kWitness: q = "You saw something that night. Tell me about it."; break;
  case kWhere: q = p.first + "? " + kAskWhere[roll(g.c.seed, 50 + who, 3)]; break;
  case kKnows: q = "How do you know " + (g.c.s().away ? g.c.victim.first : std::string("the people here")) + "?"; break;
  default: q = "What can you tell me about this?"; break;
  }
  says(who, q, fact);
}

std::vector<int> g_shown[3];

// You put something on the table in front of them.
void showThem(int i, int fact)
{
  if (radio::asking())
    return;
  std::vector<int>& shown = g_shown[i];
  const bool again = std::find(shown.begin(), shown.end(), fact) != shown.end();
  if (!again)
    shown.push_back(fact);
  int hits = 0;
  for (int f : shown)
    hits += presses(g.c, g.k, i, f) ? 1 : 0;
  const int who = kFirst + i;
  const std::string about = titleOf(g.c, fact);
  const std::string q = kindOf(fact) == kMotive    ? "I know about it. " + textOf(g.c, fact)
                        : kindOf(fact) == kCheck   ? "I checked where you were."
                        : kindOf(fact) == kWitness ? "Somebody saw you. They told me exactly what they noticed."
                        : kindOf(fact) == kSearch  ? "I've been to your place. Do you want to tell me about it?"
                                                   : "Take a look at this. Do you know what it is?";
  core::log("detective: shows %s %s: %d against %d", person(who).first.c_str(), about.c_str(), hits, nerve(g.c));
  if (i == g.c.culprit && hits >= nerve(g.c) && points(g.c, g.k, i) >= 3)
    return says(who, q, kConfess + i);
  if (const int answer = answerTo(g.c, i, fact); answer >= 0)
    return says(who, q, answer);
  static const char* const kNo[] = {"I don't know what you want from me.", "That has nothing to do with me.", "Good for you. What am I supposed to say?", "Ask somebody else about that."};
  static const char* const kClose[] = {"I... I don't have to talk to you.", "Can I get some water?", "Stop looking at me like that."};
  const bool close = i == g.c.culprit && hits + 1 >= nerve(g.c);
  says(who, q, -1, close ? kClose[size_t(hits) % 3] : kNo[size_t(roll(g.c.seed, 60 + fact, 4))]);
}

void openShow(int i)
{
  ui::push({"Show " + g.c.people[i].first + "...", [i](ui::Items& items) {
              bool any = false;
              for (int f : g.k.facts)
              {
                const int k = kindOf(f), about = aboutOf(f);
                const bool thing = k == kTraceNew || k == kTraceOld || k == kLabNew || k == kLabOld || k == kWitness || k == kScene ||
                                   ((k == kMotive || k == kCheck || k == kSearch) && about == i) || (k == kAlibiSays && about != i);
                if (!thing)
                  continue;
                any = true;
                const bool shown = std::find(g_shown[i].begin(), g_shown[i].end(), f) != g_shown[i].end();
                ui::Item it = ui::action(titleOf(g.c, f), textOf(g.c, f), [i, f] {
                  ui::close();
                  showThem(i, f);
                });
                if (shown)
                  it.value = [] { return std::string("Shown"); };
                items.push_back(it);
              }
              if (!any)
                items.push_back(ui::info("Nothing to show yet", [] { return std::string(); }, "Look around the scene first, or look into them on the case board."));
            }});
}

// ---- The arrest ----
void letThemBe(Actor& a) // from here the arrest, the chase or the fight has them
{
  a.mine = false;
  game::unclaim(a.ped);
}

void charge(int i)
{
  const Ped p = g_people[kFirst + i].ped;
  std::vector<std::string>& extra = persona::conduct(p).extra;
  const std::string what = g.c.s().charge;
  if (std::find(extra.begin(), extra.end(), what) == extra.end())
    extra.push_back(what);
}

void arrest(int i)
{
  Actor& a = g_people[kFirst + i];
  const Ped p = a.ped;
  if (!game::exists(p) || game::dead(p) || a.going || contacts::inCustody(p))
    return;
  charge(i);
  Reaction r = reaction(g.c, i);
  if (g.k.has(kConfess + i))
    r = Reaction::Quiet; // (they've told you: it's over for them)
  Vehicle car;
  if (r == Reaction::Drives)
  {
    float best = 22.f;
    for (const Vehicle& v : game::nearbyVehicles(30.f, 16))
      if (!game::driverOf(v).valid() && !game::claimed(v) && !fleet::madeHere(v) && v != game::myVehicle() && game::seatFree(v, -1) &&
          game::dist(game::pos(v), game::pos(p)) < best)
        best = game::dist(game::pos(v), game::pos(p)), car = v;
    if (!car.valid())
      r = Reaction::Runs;
  }
  core::log("detective: arresting %s: %s", person(kFirst + i).name().c_str(),
            r == Reaction::Quiet ? "comes along" : r == Reaction::Runs ? "runs" : r == Reaction::Drives ? "for a car" : "fights");
  const std::string words = g.c.people[i].name() + ", you're under arrest: " + core::fmt("%s.", g.c.s().crime);
  radio::youSay(words, [i, p, r, car] {
    if (!g.on || !game::exists(p) || game::dead(p) || contacts::inCustody(p))
      return;
    Actor& a = g_people[kFirst + i];
    letThemBe(a);
    game::ignoreWorld(p, false);
    game::clearTasks(p, false);
    switch (r)
    {
    case Reaction::Quiet:
      radio::react(p, radio::Line::Arrested);
      contacts::stop(p, false, true);
      contacts::arrest(p);
      break;
    case Reaction::Runs: pursuit::start(p, "Suspect in your case"); break;
    case Reaction::Drives:
      core::notify("They're going for a car!");
      game::enterVehicle(p, car, -1, 3.f);
      a.going = true, a.goSince = core::now(), a.car = car;
      break;
    case Reaction::Fights:
      persona::conduct(p).fought = true;
      persona::conduct(p).extra.push_back("Assault on an officer");
      game::armBasic(p);
      contacts::addSuspect(p);
      game::fight(p, game::me());
      break;
    }
  });
}

// ---- The board ----
void phoneCall(int i) // they couldn't be put there, or you'd rather not drive
{
  says(kFirst + i, "This is the police. I have a few questions for you.", g.k.has(kWhere + i) ? kKnows + i : kWhere + i);
}

uint32_t strengthColor(int n)
{
  return n <= -9 ? ui::kGrey : n >= 4 ? ui::kGreen : n >= 2 ? ui::kAmber : 0;
}

void openSuspect(int i)
{
  ui::push({g.c.people[i].name(), [i](ui::Items& items) {
              if (!g.on)
                return;
              const Person& p = g.c.people[i];
              const Suspect& s = g.c.s().suspects[i];
              const std::string state = strength(points(g.c, g.k, i));
              items.push_back(ui::colored(ui::info("Your case against them", [state] { return state; }, core::fmt("%s, %d: %s.", s.role, p.age, fill(s.who, g.c, i).c_str())),
                                          strengthColor(points(g.c, g.k, i))));
              const int spot = g.c.spots[i];
              ui::Item go = ui::action("Set the route there", std::string("Now: ") + kPlaces[spot].name + ".", [spot] {
                game::setWaypoint(placeAt(spot));
                core::notify("The route is set.");
              });
              const std::string how = core::distance(game::dist2d(game::pos(game::me()), placeAt(spot)));
              go.value = [how] { return how; };
              items.push_back(go);
              if (g_people[kFirst + i].fails >= 3 && (!g.k.has(kWhere + i) || !g.k.has(kKnows + i)))
                items.push_back(ui::action("Call them", "They aren't out there right now. Ask your questions on the phone.", [i] {
                  ui::close();
                  phoneCall(i);
                }));
              // What you can have done
              auto job = [&](const char* label, const char* desc, int fact, float lo, float hi, const char* done) {
                if (g.k.has(fact))
                  return;
                const bool out = waiting(fact, i);
                ui::Item it = ui::action(label, desc, [=] {
                  if (waiting(fact, i))
                    return;
                  send(fact, i, lo, hi);
                  core::notify("%s", done);
                });
                if (out)
                  it.value = [] { return std::string("Under way"); };
                items.push_back(it);
              };
              job("Look into them", "Money, messages, old trouble: is there a reason?", kMotive + i, 25.f, 45.f, "Records are looking into them. They'll call you.");
              if (g.k.has(kWhere + i))
                job("Check where they were", "Cameras, phones, the people they named. It takes a while.", kCheck + i, 40.f, 70.f, "Somebody is checking it. You'll hear.");
              if (!g.k.has(kSearch + i) && !g.warrant[i])
              {
                const bool out = waiting(-1, i);
                ui::Item it = ui::action("Ask for a search warrant", "The judge wants a reason, and things that point at them.", [i] {
                  if (waiting(-1, i))
                    return;
                  send(-1, i, 15.f, 30.f);
                  core::notify("The judge is reading it.");
                });
                if (out)
                  it.value = [] { return std::string("With the judge"); };
                items.push_back(it);
              }
              if (g.warrant[i] && !g.k.has(kSearch + i))
              {
                const Vector3 at = g.homes[i];
                items.push_back(ui::colored(ui::action("Route to their place", "You have the warrant. Go and search it.", [at] {
                                              game::setWaypoint(at);
                                              core::notify("The route is set.");
                                            }), ui::kGreen));
              }
              // What you know about them
              bool any = false;
              for (int f : g.k.facts)
                if (aboutOf(f) == i || ((f == kLabNew) && traceNewOf(g.c) == i) || ((f == kLabOld) && traceOldOf(g.c) == i))
                {
                  if (!any)
                    items.push_back(ui::section("What you know"));
                  any = true;
                  items.push_back(ui::info(titleOf(g.c, f), [] { return std::string(); }, textOf(g.c, f)));
                }
            }});
}
} // namespace

void openBoard()
{
  load();
  ui::push({"Case board", [](ui::Items& items) {
              if (!g.on)
              {
                items.push_back(ui::info("No open case", [] { return std::string(); },
                                         jobs::now() == jobrules::Job::Detective ? "The next one is on its way to your desk." : "Start a shift as a detective to get one."));
                items.push_back(ui::info("Cases solved", [] { return core::fmt("%d", history::count(historyrules::Kind::Solved)); }));
                return;
              }
              g.unread.clear();
              const Story& s = g.c.s();
              items.push_back(ui::info(s.title, [] { return std::string(g.c.s().question); }, core::fmt("%s at %s. ", capital(s.crime).c_str(), kPlaces[g.c.place].name) + nextStep() + "."));
              if (g.k.has(kBrief))
              {
                items.push_back(ui::section("Who could have done it"));
                for (int i = 0; i < 3; ++i)
                {
                  const int n = points(g.c, g.k, i);
                  const std::string state = g.held == i ? "In custody" : strength(n);
                  ui::Item it = ui::link(g.c.people[i].name(), core::fmt("%s, %d: %s.", s.suspects[i].role, g.c.people[i].age, fill(s.suspects[i].who, g.c, i).c_str()), [i] { openSuspect(i); });
                  it.value = [state] { return state; };
                  items.push_back(ui::colored(it, strengthColor(n)));
                }
              }
              bool head = false;
              for (int f : g.k.facts)
                if (aboutOf(f) < 0)
                {
                  if (!head)
                    items.push_back(ui::section("What you have"));
                  head = true;
                  items.push_back(ui::info(titleOf(g.c, f), [] { return std::string(); }, textOf(g.c, f)));
                }
              for (const Pending& p : g.pending)
                if (p.fact == kLabNew || p.fact == kLabOld)
                  items.push_back(ui::info("At the lab", [] { return std::string("Under way"); }, titleOf(g.c, p.fact == kLabNew ? kTraceNew : kTraceOld)));
              items.push_back(ui::section(""));
              const int place = g.c.place;
              items.push_back(ui::action("Route to the scene", kPlaces[place].name, [place] {
                game::setWaypoint(placeAt(place));
                core::notify("The route is set.");
              }));
              items.push_back(ui::action("Give this case up", "It goes in the cold case drawer, and you get another one.", [] {
                history::add(historyrules::Kind::Cold, "", g.c.s().crime, kPlaces[g.c.place].name);
                close("given up");
                ui::pop();
              }));
            }});
}

void addRows(ui::Items& items)
{
  if (!unfinished::on)
    return;
  load();
  if (!working()) // (an open case waits for your next shift as a detective)
    return;
  const std::string value = g.on ? std::string(g.c.s().title) : std::string("No open case");
  ui::Item it = ui::link("Case board", g.on ? nextStep() + "." : "The next case is on its way.", [] { openBoard(); });
  it.value = [value] { return value; };
  items.push_back(ui::colored(it, g.unread.empty() ? 0 : ui::kAmber));
}

int badge()
{
  return working() ? int(g.unread.size()) : 0;
}

bool open()
{
  return g.on;
}

std::vector<callouts::Person> people()
{
  std::vector<callouts::Person> out;
  if (!g.on || !working())
    return out;
  const auto add = [&](const Ped& p, const char* tag, const char* sub, uint32_t colour) {
    if (p.valid() && game::exists(p) && !game::dead(p) && !contacts::known(p) && !pursuit::involves(p) && game::distTo(p) < 60.f)
      out.push_back({p, tag, sub, colour});
  };
  add(g_scene.officer, "OFFICER", g.k.has(kBrief) ? "Has the scene" : "Talk to them", 0x3D7BFFFF);
  add(g_people[kSpeaker].ped, g.c.s().away ? "FAMILY" : "VICTIM", g.k.has(kVictim) ? "You've talked" : "Talk to them", ui::kGreen);
  add(g_people[kWitnessMan].ped, "WITNESS", g.k.has(kWitness) ? "You've talked" : "Talk to them", ui::kGreen);
  for (int i = 0; i < 3; ++i)
    add(g_people[kFirst + i].ped, "YOUR CASE", g.c.s().suspects[i].role, ui::kAmber);
  return out;
}

std::vector<contacts::ContextAction> actions(const Ped& p)
{
  std::vector<contacts::ContextAction> out;
  if (!g.on || !working() || !p.valid() || contacts::inCustody(p) || pursuit::involves(p))
    return out;
  if (p == g_scene.officer)
  {
    out.push_back({"What have we got?", [] {
                     if (radio::asking())
                       return;
                     const Ped o = g_scene.officer;
                     const uint64_t seed = g.c.seed;
                     radio::youSay("What have we got?", [o, seed] {
                       if (!g.on || g.c.seed != seed)
                         return;
                       const std::string text = textOf(g.c, kBrief);
                       if (game::exists(o))
                         radio::pedSay(o, text, true);
                       hud::dialogue("Officer", -1, text, "What have we got?");
                       learn(kBrief, false);
                       const Story& s = g.c.s();
                       hud::todo(s.title, s.question,
                                 {"Talk to " + g.c.speaker.first, "Talk to the witness", "Look for traces: walk around", "Then the three names on your case board"}, 25.0);
                     });
                   }});
    return out;
  }
  if (p == g_people[kSpeaker].ped)
    out.push_back({"Tell me what happened", [] { ask(kSpeaker, kVictim); }});
  else if (p == g_people[kWitnessMan].ped)
    out.push_back({"What did you see?", [] { ask(kWitnessMan, kWitness); }});
  for (int i = 0; i < 3; ++i)
  {
    if (p != g_people[kFirst + i].ped)
      continue;
    if (!g.k.has(kWhere + i))
      out.push_back({"Where were you?", [i] { ask(kFirst + i, kWhere + i); }});
    if (!g.k.has(kKnows + i))
      out.push_back({"How are you connected to this?", [i] { ask(kFirst + i, kKnows + i); }});
    if (!g.k.has(kLook + i) && *kTraits[g.c.trait].look && g.k.has(kWitness))
      out.push_back({"Look them over", [i] { learn(kLook + i, true); }});
    out.push_back({"Show them something...", [i] { openShow(i); }});
    if (g.held < 0)
      out.push_back({"Arrest for " + crimeAt(), [i] { arrest(i); }});
  }
  return out;
}

bool statusLine(std::string* title, std::string* where)
{
  if (!g.on || !working())
    return false;
  *title = std::string(g.c.s().title) + "  \xC2\xB7  " + kPlaces[g.c.place].name;
  *where = g_searching >= 0 ? std::string("Searching the place") : nextStep();
  return true;
}

bool booked(const std::string& name)
{
  if (!unfinished::on)
    return false;
  if (!g.on || g.held >= 0)
    return false;
  for (int i = 0; i < 3; ++i)
    if (g.c.people[i].name() == name)
    {
      g.held = i;
      g.verdictAt = core::now() + core::randFloat(60.f, 110.f);
      g_people[kFirst + i] = Actor{};
      changed();
      core::log("detective: %s is booked, %d points", name.c_str(), points(g.c, g.k, i));
      radio::later(4.0, [] { core::notify("The prosecutor has your case. You'll hear soon."); });
      return true;
    }
  return false;
}

namespace
{
void verdict()
{
  const int i = g.held;
  const Person who = g.c.people[i];
  const Verdict v = judge(g.c, g.k, i);
  const std::string crime = g.c.s().crime, place = kPlaces[g.c.place].name;
  g.held = -1;
  changed();
  core::log("detective: verdict on %s: %d", who.name().c_str(), int(v));
  switch (v)
  {
  case Verdict::Solid:
  case Verdict::Plea:
  {
    const bool plea = v == Verdict::Plea;
    const int earned = career::evidence(plea ? 8 : 15, 1);
    std::vector<std::string> lines = {plea ? who.first + " took a deal: guilty, for less time." : "Charged and held. Your evidence stands."};
    if (!g.k.has(kConfess + i))
      lines.push_back(textOf(g.c, kConfess + i));
    if (earned > 0)
      lines.push_back(core::fmt("+%d career points.", earned));
    ui::toast("Case closed: " + std::string(g.c.s().title), lines, 14.0);
    history::add(historyrules::Kind::Solved, who.name(), crime, place);
    jobs::reward(jobrules::Job::Detective, (plea ? 18 : 30) + (g.wrong ? 0 : 5), "case closed");
    return close("solved");
  }
  case Verdict::Thin:
    ++g.thin;
    if (g.thin >= 2)
    {
      ui::toast("The case is dead", {who.first + " walks out a second time. The prosecutor won't touch it again."}, 12.0);
      history::add(historyrules::Kind::Cold, "", crime, place);
      return close("thrown out twice");
    }
    ui::toast("Released: " + who.name(), {"The prosecutor won't go to court with this. Find something that holds up: a search, the lab, a hole in their story."}, 12.0);
    return;
  case Verdict::Innocent:
    ++g.wrong;
    g.k.add(kCheck + i); // (it came out where they were)
    history::add(historyrules::Kind::WrongMan, who.name(), crime, place);
    if (g.wrong >= 2)
    {
      ui::toast("You're off the case", {textOf(g.c, kCheck + i), "That's the second one. Somebody else takes it from here."}, 12.0);
      history::add(historyrules::Kind::Cold, "", crime, place);
      return close("two wrong arrests");
    }
    ui::toast("It wasn't " + who.first, {textOf(g.c, kCheck + i), "They're free to go. One more like that and the case goes to somebody else."}, 13.0);
    return;
  }
}

void comeIn(double now)
{
  for (size_t n = 0; n < g.pending.size(); ++n)
  {
    if (now < g.pending[n].at)
      continue;
    const Pending p = g.pending[n];
    g.pending.erase(g.pending.begin() + std::ptrdiff_t(n));
    changed();
    if (p.fact >= 0)
      return learn(p.fact, true);
    const std::string no = judgeWants(g.c, g.k, p.who, g.wrong);
    if (!no.empty())
      return ui::toast("No warrant", {no}, 9.0);
    // Their place: a home if there is one near, else a street close to where you met them.
    const Vector3 from = placeAt(g.c.spots[p.who]);
    Vector3 at{};
    std::vector<int> taken = {g.c.place, g.c.spots[0], g.c.spots[1], g.c.spots[2]};
    const int home = pickPlace([](const Place& q) { return q.kind == PlaceKind::Home; }, from, 100.f, 1500.f, taken);
    if (home >= 0)
      at = placeAt(home);
    else
      at = from;
    g.warrant[p.who] = true, g.homes[p.who] = at;
    game::setWaypoint(at);
    radio::sfx(radio::Sfx::Plate);
    return ui::toast("Warrant signed", {"You may search " + g.c.people[p.who].first + "'s place. The route is set."}, 9.0);
  }
}

void sceneTick(double now)
{
  const Vector3 at = placeAt(g.c.place), me = game::pos(game::me());
  const float d = game::dist2d(me, at);
  const bool finished = g.k.has(kBrief) && g.k.has(kVictim) && g.k.has(kWitness) && g.k.has(kTraceNew) && g.k.has(kTraceOld) && g.k.has(kScene);
  if (finished)
  {
    if (d > kDrop && (g_scene.built || g_scene.making))
      leaveScene(), drop(g_people[kSpeaker], true), drop(g_people[kWitnessMan], true);
    game::blipRemove(g_sceneBlip);
    return;
  }
  if (!g_sceneBlip)
    g_sceneBlip = game::blipAdd(at, "blip_style_objective_minor", nullptr);
  if (d < kMake && !g_scene.built && !g_scene.making && now >= g_scene.tryAt)
  {
    g_scene.making = true;
    const int gen = g_gen;
    fleet::inBackground([gen] { buildScene(gen); });
  }
  if (d > kDrop && g_scene.built)
    leaveScene();
  if (!g_scene.built)
    return;
  if (!g_scene.placed && d < 90.f)
  {
    // Three spots around: which is which differs every time.
    g_scene.placed = true;
    const float turn = float(roll(g.c.seed, 30, 628)) / 100.f;
    for (int i = 0; i < 3; ++i)
    {
      const float a = turn + float(i) * 2.0944f;
      const float r = 7.f + float(roll(g.c.seed, 31 + i, 8));
      Vector3 s;
      if (!fleet::footSpot(game::vec(at.x + std::cos(a) * r, at.y + std::sin(a) * r, at.z), &s) || game::dist2d(s, at) > 45.f)
        s = game::exists(g_scene.officer) ? game::offset(g_scene.officer, 2.f + float(i) * 1.5f, 3.f, 0.f) : game::vec(at.x + float(i) * 2.f, at.y, at.z);
      g_scene.clue[i] = s;
    }
  }
  // Nobody could be put there: the officer tells you over the radio.
  if (d < 40.f && !g.k.has(kBrief) && !game::exists(g_scene.officer) && now - g_scene.since > 6.0)
    learn(kBrief, true), learn(kVictim, true), learn(kWitness, true);
  for (int who : {kSpeaker, kWitnessMan})
    if (g_people[who].fails >= 3 && d < 40.f)
      learn(who == kSpeaker ? kVictim : kWitness, true);
  if (d > 60.f || !g.k.has(kBrief) || game::inVehicle(game::me()))
    return;
  static const int kFactOf[3] = {kScene, kTraceNew, kTraceOld};
  for (int i = 0; i < 3; ++i)
  {
    if (!g_scene.placed || g.k.has(kFactOf[i]))
      continue;
    const Vector3 c = g_scene.clue[i];
    const float away = game::dist2d(me, c);
    if (away > 9.f || std::fabs(me.z - c.z) > 4.f)
      continue;
    if (away < 2.6f)
    {
      prompt::offer("Look closer", [i] {
        game::scenario(game::me(), game::scene::kKneelInspectGround);
        const uint64_t seed = g.c.seed;
        radio::later(3.0, [i, seed] {
          game::clearTasks(game::me(), false);
          if (!g.on || g.c.seed != seed)
            return;
          learn(kFactOf[i], true);
          if (i == 1)
            send(kLabNew, -1, 70.f, 120.f);
          else if (i == 2)
            send(kLabOld, -1, 70.f, 120.f);
          if (i > 0)
            radio::later(9.0, [] { core::notify("It's on its way to the lab."); });
        });
      });
      return;
    }
  }
}

void peopleTick(double now)
{
  const Vector3 me = game::pos(game::me());
  for (int who = 0; who < kPeople; ++who)
  {
    Actor& a = g_people[who];
    const bool suspect = who >= kFirst;
    const int i = who - kFirst;
    if (suspect && (g.held == i || !g.k.has(kBrief)))
    {
      game::blipRemove(a.blip);
      continue;
    }
    const Vector3 at = placeAt(suspect ? g.c.spots[i] : g.c.place);
    if (a.ped.valid())
    {
      const bool there = game::exists(a.ped);
      const bool busy = there && (contacts::known(a.ped) || pursuit::involves(a.ped));
      if (suspect && there && game::dead(a.ped))
      {
        const Person dead = g.c.people[i];
        game::noteCasualty(a.ped);
        drop(a, false);
        if (i == g.c.culprit)
        {
          ui::toast("Case closed: " + std::string(g.c.s().title), {dead.name() + " did it. There won't be a trial."}, 12.0);
          history::add(historyrules::Kind::Solved, dead.name(), g.c.s().crime, kPlaces[g.c.place].name);
          jobs::reward(jobrules::Job::Detective, 8, "case closed, no trial");
          return close("the culprit is dead");
        }
        ui::toast("You're off the case", {dead.name() + " is dead, and had nothing to do with it."}, 12.0);
        history::add(historyrules::Kind::Cold, "", g.c.s().crime, kPlaces[g.c.place].name);
        return close("an innocent suspect is dead");
      }
      if (!there || game::dead(a.ped))
      {
        drop(a, false);
        a.tryAt = now + 20.0;
        continue;
      }
      if (suspect && contacts::inCustody(a.ped))
        charge(i); // (cuffed the ordinary way: it's for the case all the same)
      if (a.going)
      {
        if (game::inVehicle(a.ped) || now - a.goSince > 9.0)
        {
          a.going = false;
          if (!contacts::inCustody(a.ped))
            pursuit::start(a.ped, "Suspect in your case");
        }
        continue;
      }
      if (busy)
      {
        game::blipRemove(a.blip);
        if (a.mine)
          letThemBe(a);
        continue;
      }
      if (!a.mine)
      {
        // Let go again (or lost for good): theirs is the street, and next time they're back where you met them.
        if (game::distTo(a.ped) > 120.f)
          a = Actor{}, g_people[who].tryAt = now + 30.0;
        else if (!contacts::isSuspect(a.ped))
        {
          a.mine = true;
          game::keep(a.ped), game::claim(a.ped);
          game::ignoreWorld(a.ped, true);
          game::standStill(a.ped, -1);
        }
        continue;
      }
      const float d = game::distTo(a.ped);
      if (d > kDrop && !game::inSight(a.ped))
      {
        drop(a, true);
        continue;
      }
      game::blipMove(a.blip, game::pos(a.ped));
      if (d < 9.f && now >= a.faceAt)
      {
        a.faceAt = now + 4.0;
        game::turnToFace(a.ped, game::me());
        if (!a.met)
        {
          a.met = true;
          game::speak(a.ped, game::speech::kGreet, game::me());
        }
      }
      if (suspect && !a.blip)
        a.blip = game::blipAdd(game::pos(a.ped), "blip_style_friendly", "blip_npc_target"), game::blipColour(a.blip, {"color_yellow", "color_orange"});
      continue;
    }
    if (suspect && !a.blip)
    {
      a.blip = game::blipAdd(at, "blip_style_friendly", "blip_npc_target");
      game::blipColour(a.blip, {"color_yellow", "color_orange"});
    }
    const bool needed = suspect || !g.k.has(who == kSpeaker ? kVictim : kWitness);
    if (!needed || a.making || a.fails >= 3 || now < a.tryAt || game::dist2d(me, at) > kMake || pursuit::active())
      continue;
    Vector3 spot;
    if (!standNear(at, 3.f, 12.f, &spot))
    {
      ++a.fails, a.tryAt = now + 5.0;
      if (a.fails == 3)
        core::log("detective: nowhere to stand for %s at %s", person(who).first.c_str(), kPlaces[suspect ? g.c.spots[i] : g.c.place].name);
      continue;
    }
    a.making = true;
    const int gen = g_gen;
    fleet::inBackground([=] { buildPerson(who, spot, towards(spot, me), gen); });
  }
}

void searchTick(double now)
{
  const Vector3 me = game::pos(game::me());
  for (int i = 0; i < 3; ++i)
  {
    const bool want = g.warrant[i] && !g.k.has(kSearch + i);
    if (!want)
    {
      game::blipRemove(g_homeBlips[i]);
      continue;
    }
    if (!g_homeBlips[i])
    {
      g_homeBlips[i] = game::blipAdd(g.homes[i], "blip_style_objective_minor", nullptr);
      game::blipColour(g_homeBlips[i], {"color_green"});
    }
    if (g_searching == i)
    {
      if (now >= g_searchUntil)
      {
        g_searching = -1;
        game::clearTasks(game::me(), false);
        learn(kSearch + i, true);
        if (i != g.c.culprit)
          ++g.wrong, g.wrong = std::min(g.wrong, 1); // (the judge remembers)
      }
      else if (game::dist2d(me, g.homes[i]) > 40.f)
        g_searching = -1;
      return;
    }
    if (g_searching < 0 && game::dist2d(me, g.homes[i]) < 22.f && std::fabs(me.z - g.homes[i].z) < 12.f && !game::inVehicle(game::me()) && !contacts::custodyCount())
    {
      const std::string first = g.c.people[i].first;
      prompt::offer("Search " + first + "'s place", [i] {
        g_searching = i;
        g_searchUntil = core::now() + 9.0;
        game::scenario(game::me(), game::scene::kNotebook);
        core::notify("You show the warrant and go through the place.");
      });
      return;
    }
  }
}
} // namespace

void tick(double now)
{
  static double s_next = 0;
  static double s_slow = 0;
  if (!unfinished::on)
    return;
  if (!working())
  {
    if (g_scene.built || g_scene.making || std::any_of(g_people, g_people + kPeople, [](const Actor& a) { return a.ped.valid() || a.making || a.blip; }))
      everybodyHome();
    g_next = 0;
    return;
  }
  load();
  if (g_dirty && now >= g_saveAt)
    g_saveAt = now + 3.0, save();
  if (!g.on)
  {
    if (!jobs::is(jobrules::Job::Detective) || now < s_slow)
      return;
    s_slow = now + 2.0;
    if (g_next == 0)
      g_next = now + core::randFloat(25.f, 45.f);
    if (now < g_next || callouts::active() || callouts::pending() || pursuit::active() || contacts::stoppedCount() > 0 || contacts::custodyCount() > 0 ||
        callouts::in1099() || dispatch::engaged() || ui::isOpen() || mdt::up())
      return;
    for (std::vector<int>& s : g_shown)
      s.clear();
    if (!begin())
    {
      g_next = now + 60.0;
      core::log("detective: no place for a case around here");
      return;
    }
    const Story& s = g.c.s();
    game::setWaypoint(placeAt(g.c.place));
    radio::say(core::fmt("%s, we need a detective at %s. %s. Officers are holding the scene.", radio::callsignSpoken().c_str(), kPlaces[g.c.place].name, s.crime), true);
    ui::toast("New case: " + std::string(s.title), {core::fmt("%s at %s. %s", capital(s.crime).c_str(), kPlaces[g.c.place].name, s.question), "The route is set. Take your time: they'll wait for you."}, 12.0);
    g_tipAt = 0;
    return;
  }
  // The prompts are asked for every frame; the rest a few times a second.
  if (!pursuit::active() && !callouts::hostiles().size())
    searchTick(now);
  if (!g.on)
    return;
  sceneTick(now);
  if (!g.on || now < s_next)
    return;
  s_next = now + 0.3;
  peopleTick(now);
  if (!g.on || ui::isOpen() || pursuit::active() || radio::asking())
    return;
  if (g.held >= 0)
  {
    if (now >= g.verdictAt)
      verdict();
    return;
  }
  static double s_lastIn = 0;
  if (now - s_lastIn > 13.0) // (one thing at a time on the screen)
  {
    const size_t before = g.pending.size();
    comeIn(now);
    if (g.on && g.pending.size() < before)
      s_lastIn = now;
  }
  if (g.on && g.k.has(kBrief) && !g.k.has(kTip))
  {
    if (g_tipAt == 0)
      g_tipAt = now + core::randFloat(240.f, 420.f);
    else if (now >= g_tipAt)
      learn(kTip, true);
  }
}

void clear()
{
  if (g_dirty)
    save();
  everybodyHome();
}
} // namespace detective
