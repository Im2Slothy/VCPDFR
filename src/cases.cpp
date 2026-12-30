// The investigation behind a call. Every call has a story (stories.inc): what really happened, who did it, what each
// person says about it (true or not), a witness, things to find at the scene, on people and on their cars, and a caller
// dispatch can ring back. You put it together: ask everyone, look things over, put what you found to whoever it points
// at, then arrest, ticket or let go. When the call is over you're told what really happened and how you did.
// vcpdfr.ini: investigations = 0 turns it off (calls as they were before).
#include "caserules.h"
#include "hud.h"
#include "lang.h"
#include "police.h"
#include "radio.h"

namespace cases
{
namespace
{
constexpr int kA = 1, kB = 2;
constexpr int kPressed = 1000; // Question::fact of what you found, put to them

enum class Fit
{
  None,  // nobody did wrong
  Cite,  // a ticket
  Arrest,
  Help   // they need help, not handcuffs
};
struct Said
{
  char who;
  const char* question;
  const char* answer;
  const char* note;
  char against;
};
struct Clue
{
  char where;
  const char* text;
  char against;
};
struct Press
{
  const char* say = nullptr;
  const char* admit = nullptr;
  const char* deny = nullptr;
};
struct Story
{
  const char* call;
  int guilt;
  Fit fit;
  const char* charge;
  float bac;
  const char* truth;
  const char* update;
  const char* shoutA;
  const char* shoutB;
  std::vector<Said> said;
  std::vector<Clue> clues;
  Press a, b;
};

#include "stories.inc"

struct Case
{
  const Story* story = nullptr;
  std::string call, title;
  int serial = 0;
  bool cast = false;   // the people are there
  bool moving = false; // everyone's driving: nothing to find at the scene, no witness
  Vector3 scene{};
  Ped a, witness;
  std::vector<Ped> b;
  bool bVictim = false; // B is the victim, not a suspect
  std::string nameA, nameB;
  std::vector<char> heard, found; // by index into the story's questions and clues
  std::vector<std::string> statements, evidence;
  bool admittedA = false, admittedB = false, toldA = false, toldB = false;
  int refusedA = 0, refusedB = 0; // what you had on them when they last stuck to their story
  Deal dealA = Deal::None, dealB = Deal::None;
  bool groundsA = false, groundsB = false; // other grounds to arrest them (a warrant, they fought you...)
  std::vector<Ped> gone;                   // ran off: no longer there to talk to
  bool updated = false, waved = false, rang = false;
  double searchUntil = 0, nextTend = 0;
  caserules::Linger linger;
  // Where the witness and the victim wait for you: they go back there when something has driven them off.
  struct Post
  {
    Vector3 at{};
    bool back = false;
    double next = 0;
    int blip = 0; // on your map for as long as they have something to tell you
  } postW, postB;
  bool saidDone = false; // that there's nothing more here
};
Case g;
int g_serial = 0;

bool has(const char* s)
{
  return s && *s;
}

char roleIn(const Ped& p)
{
  if (!g.story || !g.cast || !p.valid())
    return 0;
  if (p == g.a)
    return 'A';
  if (p == g.witness)
    return 'W';
  return std::find(g.b.begin(), g.b.end(), p) != g.b.end() ? 'B' : 0;
}

bool guiltyRole(char r)
{
  return g.story && ((r == 'A' && (g.story->guilt & kA)) || (r == 'B' && (g.story->guilt & kB)));
}

std::string fillIn(std::string s)
{
  const std::pair<const char*, std::string> keys[] = {
      {"{A}", g.nameA.empty() ? std::string("The suspect") : g.nameA},
      {"{B}", g.nameB.empty() ? std::string("the other one") : g.nameB},
      {"{John}", g.a.valid() && !persona::male(g.a) ? "Jane" : "John"}, // (the name they make up)
      {"{place}", callouts::placeName()}};
  for (const auto& k : keys)
    for (size_t at = s.find(k.first); at != std::string::npos; at = s.find(k.first, at + k.second.size()))
      s.replace(at, strlen(k.first), k.second);
  if (!s.empty())
    s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
  return s;
}

// How your notebook calls them: by name once you know it.
std::string label(char r)
{
  if (r == 'W')
    return g.witness.valid() && persona::identified(g.witness) ? persona::name(g.witness) : "Witness";
  const Ped p = r == 'A' ? g.a : g.b.empty() ? Ped{} : g.b.front();
  if (p.valid() && persona::identified(p))
    return persona::name(p);
  if (r == 'B' && g.bVictim)
    return "Victim";
  return g.b.empty() || g.bVictim ? "Suspect" : r == 'A' ? "First suspect" : "Second suspect";
}

// The same in the middle of a sentence: "the witness", or their name.
std::string named(char r)
{
  std::string s = label(r);
  for (const char* k : {"Witness", "Victim", "Suspect", "First suspect", "Second suspect"})
    if (s == k)
    {
      s[0] = char(std::tolower(s[0]));
      return "the " + s;
    }
  return s;
}

bool there(const Ped& p)
{
  return game::exists(p) && !game::dead(p) && std::find(g.gone.begin(), g.gone.end(), p) == g.gone.end();
}

// Anyone of that role you can still talk to.
bool present(char r)
{
  if (r == 'A')
    return there(g.a);
  if (r == 'W')
    return there(g.witness);
  return std::any_of(g.b.begin(), g.b.end(), [](const Ped& p) { return there(p); });
}

// Part of this call at all (B may not be there, a call on the move has no scene and no witness).
bool applies(char where)
{
  switch (where)
  {
  case 'A': case 'a': case 'D': return true;
  case 'B': case 'b': return !g.b.empty() && !callouts::officerCall();
  case 'W': return g.witness.valid();
  default: return !g.moving;
  }
}

// They've had their rights read and won't answer anything: nothing more to ask them. (All of them, when there are several.)
bool mute(char r)
{
  if (r == 'A')
    return g.a.valid() && questions::silent(g.a);
  return r == 'B' && !g.bVictim && !g.b.empty() && std::all_of(g.b.begin(), g.b.end(), [](const Ped& p) { return questions::silent(p); });
}

bool heardAny(char r)
{
  for (size_t i = 0; i < g.heard.size(); ++i)
    if (g.heard[i] && g.story->said[i].who == r)
      return true;
  return false;
}

// What you have that points at them, and all there is to have.
int proof(char r, bool all = false)
{
  int n = 0;
  for (size_t i = 0; i < g.heard.size(); ++i)
    n += g.story->said[i].against == r && (all ? applies(g.story->said[i].who) : g.heard[i] != 0) ? 1 : 0;
  for (size_t i = 0; i < g.found.size(); ++i)
    n += g.story->clues[i].against == r && (all ? applies(g.story->clues[i].where) : g.found[i] != 0) ? 1 : 0;
  return n;
}

bool admitted(char r)
{
  return r == 'A' ? g.admittedA : g.admittedB;
}

const Press& pressOf(char r)
{
  return r == 'A' ? g.story->a : g.story->b;
}

// You have something (new) to put to them, and they've given you their side.
bool canPress(char r)
{
  return (r == 'A' || r == 'B') && has(pressOf(r).say) && !admitted(r) && heardAny(r) && !mute(r) &&
         proof(r) > (r == 'A' ? g.refusedA : g.refusedB);
}

// They fold when there's enough against them (someone of little nerve sooner).
bool folds(const Ped& p, char r)
{
  const int have = proof(r);
  return guiltyRole(r) && has(pressOf(r).admit) &&
         (have >= 3 || have >= proof(r, true) || (have >= 2 && persona::of(p).nerve < 75) || persona::of(p).nerve < 25);
}

bool established(char r)
{
  return guiltyRole(r) && (admitted(r) || proof(r) >= 3 || (proof(r) > 0 && proof(r) >= proof(r, true)));
}

// The next clue of that kind you haven't found: -1 none.
int nextClue(char where)
{
  for (size_t i = 0; i < g.found.size(); ++i)
    if (!g.found[i] && g.story->clues[i].where == where)
      return int(i);
  return -1;
}

// After something new: it may be time to put it to somebody.
void pointOut(std::vector<std::string>* notes)
{
  for (char r : {'A', 'B'})
  {
    bool& told = r == 'A' ? g.toldA : g.toldB;
    if (told || !canPress(r) || !present(r))
      continue;
    told = true;
    notes->push_back("(You have something to put to " + label(r) + " now: ask them again.)");
  }
}

void addClue(int i, const std::string& from)
{
  g.found[size_t(i)] = 1;
  g.linger.news = core::now();
  const std::string text = fillIn(g.story->clues[size_t(i)].text);
  g.evidence.push_back(from + ": " + text);
  core::log("case %s: %s: %s", g.call.c_str(), from.c_str(), text.c_str());
  std::vector<std::string> lines{text};
  pointOut(&lines);
  ui::toast(from, lines, 9.0);
}

// They haven't been asked everything yet.
bool moreToTell(char r)
{
  if (mute(r))
    return false;
  for (size_t i = 0; i < g.heard.size(); ++i)
    if (!g.heard[i] && g.story->said[i].who == r)
      return true;
  return false;
}

// A suspect you hold (stopped or in cuffs) you aren't through with.
bool openWith(char r, float* off)
{
  if (!applies(r) || !(moreToTell(r) || canPress(r) || nextClue(char(std::tolower(r))) >= 0))
    return false;
  bool any = false;
  auto look = [&](const Ped& p) {
    if (there(p) && (contacts::inCustody(p) || contacts::isStopped(p)))
      any = true, *off = std::min(*off, game::distTo(p));
  };
  if (r == 'A')
    look(g.a);
  else
    for (const Ped& p : g.b)
      look(p);
  return any;
}

caserules::Left whatsLeft(float* off)
{
  caserules::Left l;
  float held = 1e9f;
  const Ped victim = g.bVictim && !g.b.empty() ? g.b.front() : Ped{};
  l.people = (applies('W') && there(g.witness) && !game::inVehicle(g.witness) && moreToTell('W')) ||
             (applies('B') && there(victim) && !game::inVehicle(victim) && moreToTell('B'));
  l.scene = applies('S') && nextClue('S') >= 0;
  l.suspect = openWith('A', &held);
  l.suspect = (!g.bVictim && openWith('B', &held)) || l.suspect;
  *off = l.people || l.scene ? game::dist2d(game::pos(game::me()), g.scene) : held;
  return l;
}

// What there is still to do. WRAPPING: the suspects are dealt with, only what can still be done counts.
std::vector<std::string> leads(bool wrapping = false)
{
  std::vector<std::string> out;
  if (!g.story || !g.cast)
    return out;
  auto reachable = [&](char r) {
    float off = 1e9f;
    return present(r) && (!wrapping || r == 'W' || (r == 'B' && g.bVictim) || openWith(r, &off));
  };
  for (char r : {'A', 'B', 'W'})
  {
    if (!applies(r) || !reachable(r))
      continue;
    if (!heardAny(r) && !mute(r))
      out.push_back("Get " + named(r) + "'s side of it");
    else if (canPress(r))
      out.push_back("Put what you found to " + named(r));
    else if (moreToTell(r))
      out.push_back("Ask " + named(r) + " what else they know");
  }
  if (applies('S') && nextClue('S') >= 0)
    out.push_back(game::dist2d(g.scene, game::pos(game::me())) > 20.f ? "Go back to the scene and search it for clues" : "Search the scene for clues");
  if (nextClue('a') >= 0 && reachable('A'))
    out.push_back("Check " + named('A') + (g.moving ? " and their car" : "'s hands and clothes"));
  if (applies('b') && nextClue('b') >= 0 && reachable('B'))
    out.push_back("Check " + named('B') + (g.moving ? " and their car" : "'s hands and clothes"));
  if (!g.rang && !wrapping)
    out.push_back("Have dispatch call the caller back");
  return out;
}

void counts(int* have, int* all)
{
  *have = *all = 0;
  for (size_t i = 0; i < g.heard.size(); ++i)
    if (applies(g.story->said[i].who))
      ++*all, *have += g.heard[i] ? 1 : 0;
  for (size_t i = 0; i < g.found.size(); ++i)
    if (applies(g.story->clues[i].where))
      ++*all, *have += g.found[i] ? 1 : 0;
}

std::string verdict(char r)
{
  const std::string who = r == 'A' ? g.nameA : g.nameB;
  const Deal d = r == 'A' ? g.dealA : g.dealB;
  const Fit fit = g.story->fit;
  if (guiltyRole(r))
    switch (d)
    {
    case Deal::Arrested:
      return fit == Fit::Arrest ? "You arrested " + who + ": it holds up." : "You arrested " + who + ": a ticket would have done.";
    case Deal::Cited:
      return fit == Fit::Arrest ? "You only ticketed " + who + ": this was worth an arrest." : "You ticketed " + who + ": about right.";
    case Deal::LetGo: return "You let " + who + " go, and they did it.";
    case Deal::Gone: return who + " got away.";
    case Deal::Dead: return who + " didn't survive.";
    default: return who + " was never dealt with.";
    }
  switch (d)
  {
  case Deal::Arrested:
    return (r == 'A' ? g.groundsA : g.groundsB) ? who + " didn't do this, but you had other grounds to arrest them."
                                                : "You arrested " + who + ", who hadn't done it.";
  case Deal::Cited: return "You ticketed " + who + ", who hadn't done it.";
  case Deal::LetGo:
    return fit == Fit::Help ? "You saw that " + who + " needed help, not handcuffs."
                            : "You let " + who + " go: they'd done nothing wrong.";
  default: return std::string();
  }
}
} // namespace

void open(const std::string& call, const std::string& kind, const std::string& title)
{
  g = Case{};
  g.serial = ++g_serial;
  core::Ini ini;
  ini.load(core::iniPath());
  if (!ini.geti("investigations", 1) || call == "none")
    return;
  std::vector<const Story*> fit;
  for (const std::string& id : {call, kind})
    if (fit.empty())
      for (const Story& s : kStories)
        if (id == s.call)
          fit.push_back(&s);
  if (fit.empty())
    return;
  // Not the same one twice running.
  static std::vector<const Story*> s_recent;
  std::vector<const Story*> fresh;
  for (const Story* s : fit)
    if (std::find(s_recent.begin(), s_recent.end(), s) == s_recent.end())
      fresh.push_back(s);
  if (fresh.empty())
  {
    s_recent.erase(std::remove_if(s_recent.begin(), s_recent.end(),
                                  [&](const Story* s) {
                                    return s != s_recent.back() && std::find(fit.begin(), fit.end(), s) != fit.end();
                                  }),
                   s_recent.end());
    for (const Story* s : fit)
      if (fit.size() == 1 || s != s_recent.back())
        fresh.push_back(s);
  }
  g.story = fresh[size_t(core::randInt(0, int(fresh.size()) - 1))];
  s_recent.push_back(g.story);
  g.call = call;
  g.title = title;
  g.heard.assign(g.story->said.size(), 0);
  g.found.assign(g.story->clues.size(), 0);
  core::log("case %s: story %d of %d for it", call.c_str(),
            int(std::find(fit.begin(), fit.end(), g.story) - fit.begin()) + 1, int(fit.size()));
}

bool wantsWitness()
{
  return g.story && std::any_of(g.story->said.begin(), g.story->said.end(), [](const Said& s) { return s.who == 'W'; });
}

void setCast(const std::vector<Ped>& suspects, const Ped& victim, const Ped& witness, bool moving, Vector3 scene)
{
  if (!g.story || suspects.empty())
    return;
  g.cast = true;
  g.moving = moving;
  g.scene = scene;
  g.a = suspects[0];
  g.b.assign(suspects.begin() + 1, suspects.end());
  if (g.b.empty() && game::exists(victim))
    g.b.push_back(victim), g.bVictim = true;
  g.witness = witness;
  if (game::exists(witness))
    g.postW.at = game::pos(witness);
  if (g.bVictim)
    g.postB.at = game::pos(victim);
  g.nameA = persona::realName(g.a);
  if (!g.b.empty())
    g.nameB = callouts::officerCall() ? "the officer" : persona::realName(g.b.front());
  if (g.story->bac >= 0.f)
  {
    persona::Override o;
    o.bac = g.story->bac;
    persona::setOverride(g.a, o);
  }
  if (witness.valid())
  {
    persona::Override o;
    o.attitude = 0, o.bac = 0.f, o.noWarrant = true;
    persona::setOverride(witness, o);
  }
}

void enRoute(double sinceAccepted)
{
  if (!g.story || g.updated || sinceAccepted < 14.0)
    return;
  g.updated = true;
  std::string text = g.story->update ? g.story->update : "";
  if (callouts::parkedScene())
    text += std::string(text.empty() ? "" : " ") + "Both cars have pulled over now, and the drivers are out arguing.";
  if (text.empty())
    return;
  g.statements.push_back("Dispatch: " + text);
  radio::say(core::fmt("%s, update on your call. %s", radio::callsignSpoken().c_str(), text.c_str()));
}

void arrived()
{
  if (!g.story || !g.cast)
    return;
  const int serial = g.serial;
  auto shout = [serial](double wait, const Ped& p, const char* line) {
    if (!has(line))
      return;
    const std::string text = line;
    radio::later(wait, [serial, p, text] {
      if (g.serial == serial && there(p) && !game::inVehicle(p) && !pursuit::involves(p) && !contacts::inCustody(p) &&
          game::distTo(p) < 40.f)
        radio::pedSay(p, text, true);
    });
  };
  shout(2.0, g.a, g.story->shoutA);
  if (!g.b.empty() && !callouts::officerCall())
    shout(5.0, g.b.front(), g.story->shoutB);
  static bool s_told = false;
  if (!s_told)
    core::notify("Work the call: ask everyone what happened, look them and the scene over, then put what you found to "
                 "them. Your case notes are on the radio page.");
  s_told = true;
}

bool active()
{
  return g.story && g.cast;
}

bool part(const Ped& p)
{
  return roleIn(p) != 0;
}

Ped witness()
{
  return g.witness;
}

bool spokenTo(const Ped& p)
{
  const char r = roleIn(p);
  return r && heardAny(r);
}

std::vector<questions::Question> questionsFor(const Ped& p)
{
  std::vector<questions::Question> out;
  const char r = roleIn(p);
  if (!r)
    return out;
  if (canPress(r))
  {
    const Press& pr = pressOf(r);
    const bool refused = (r == 'A' ? g.refusedA : g.refusedB) > 0;
    questions::Question q;
    q.text = (refused ? "Let's try that again. " : "") + fillIn(pr.say);
    q.answer = fillIn(folds(p, r) ? pr.admit : has(pr.deny) ? pr.deny : pr.admit);
    q.topic = 4;
    q.fact = kPressed;
    out.push_back(q);
  }
  bool first = true;
  for (size_t i = 0; i < g.story->said.size(); ++i)
  {
    const Said& s = g.story->said[i];
    if (s.who != r)
      continue;
    questions::Question q;
    q.text = fillIn(s.question);
    q.answer = fillIn(s.answer);
    q.topic = first && r != 'W' ? 0 : -1;
    q.fact = int(i);
    first = false;
    out.push_back(q);
  }
  return out;
}

std::vector<std::string> heard(const Ped& p, int fact)
{
  std::vector<std::string> notes;
  const char r = roleIn(p);
  if (!r)
    return notes;
  g.linger.news = core::now();
  if (fact == kPressed)
  {
    if (!canPress(r))
      return notes;
    if (folds(p, r))
    {
      (r == 'A' ? g.admittedA : g.admittedB) = true;
      g.statements.push_back(label(r) + " admitted it.");
      notes.push_back(g.story->fit == Fit::Arrest ? "(They admit it: enough for an arrest.)" : "(They admit it.)");
      core::log("case %s: %c admits it (%d of %d against them)", g.call.c_str(), r, proof(r), proof(r, true));
    }
    else
    {
      (r == 'A' ? g.refusedA : g.refusedB) = proof(r);
      if (proof(r) < proof(r, true))
        notes.push_back("(They stick to it. Something more to go on would help.)");
      core::log("case %s: %c doesn't budge (%d of %d against them)", g.call.c_str(), r, proof(r), proof(r, true));
    }
    return notes;
  }
  if (fact < 0 || fact >= int(g.heard.size()) || g.heard[size_t(fact)])
    return notes;
  g.heard[size_t(fact)] = 1;
  g.statements.push_back(label(r) + " " + g.story->said[size_t(fact)].note + ".");
  pointOut(&notes);
  return notes;
}

const char* lookLabel()
{
  return g.moving ? "Check them and their car" : "Check hands and clothes";
}

bool canLook(const Ped& p)
{
  const char r = roleIn(p);
  return (r == 'A' || r == 'B') && applies(r) && nextClue(char(std::tolower(r))) >= 0 &&
         (!game::inVehicle(p) || contacts::isStopped(p));
}

void look(const Ped& p)
{
  if (!canLook(p))
    return;
  if (game::inVehicle(game::me()))
    return core::notify("Get out of your car first.");
  if (game::distTo(p) > 5.f)
    return core::notify("Walk up to them first.");
  const char r = roleIn(p);
  addClue(nextClue(char(std::tolower(r))), "You check " + named(r) + (g.moving ? " and their car" : "'s hands and clothes"));
}

void searchScene()
{
  if (!active())
    return core::notify("There's no scene to search.");
  if (g.moving)
    return core::notify("Nothing to search here: talk to the drivers and check their cars.");
  if (g.searchUntil != 0)
    return;
  if (game::inVehicle(game::me()))
    return core::notify("Get out of your car to search the scene.");
  if (!callouts::hostiles().empty())
    return core::notify("Not now: the scene isn't safe yet.");
  const float d = game::dist2d(game::pos(game::me()), g.scene);
  if (d > 20.f)
    return core::notify("Go to the scene first (%s, marked on your map), then search it.", core::distance(d).c_str());
  if (nextClue('S') < 0)
    return core::notify("You've been over the scene already. Nothing more here.");
  game::scenario(game::me(), game::scene::kKneelInspectGround);
  g.searchUntil = core::now() + 5.0;
}

int traces(Vector3* scene, Ped* whose)
{
  if (!active() || !g.cast || g.moving)
    return 0;
  int n = 0;
  for (size_t i = 0; i < g.found.size(); ++i)
    if (!g.found[i] && g.story->clues[i].where == 'S')
    {
      const char r = g.story->clues[i].against;
      if (!n++)
        *whose = r == 'A' ? g.a : r == 'B' && !g.b.empty() ? g.b.front() : Ped{};
    }
  *scene = g.scene;
  return n;
}

std::string takeTrace()
{
  const int i = active() ? nextClue('S') : -1;
  if (i < 0)
    return "Something from the scene";
  addClue(i, "At the scene");
  return fillIn(g.story->clues[size_t(i)].text);
}

void callBack()
{
  if (!g.story)
    return core::notify("You're not on a call.");
  if (g.rang)
    return core::notify("Dispatch: the caller has told us all they know.");
  g.rang = true;
  radio::call("can you get the caller back on the line?");
  const int serial = g.serial;
  radio::later(double(core::randFloat(7.f, 11.f)), [serial] {
    if (g.serial != serial || !g.story)
      return;
    const int i = nextClue('D');
    if (i < 0)
      return radio::say(core::fmt("%s, no answer from the caller.", radio::callsignSpoken().c_str()));
    radio::say(core::fmt("%s, go ahead for your caller. %s", radio::callsignSpoken().c_str(),
                         fillIn(g.story->clues[size_t(i)].text).c_str()));
    addClue(i, "Dispatch");
  });
}

void openNotes()
{
  if (!g.story)
    return core::notify("You have no case open.");
  ui::push({"Case notes", [](ui::Items& items) {
              auto none = [] { return std::string(); };
              if (!g.story)
              {
                items.push_back(ui::info("The case is closed", none));
                return;
              }
              const std::vector<std::string> todo = leads();
              if (!todo.empty())
                items.push_back(ui::section("Still to do"));
              for (const std::string& s : todo)
                items.push_back(ui::colored(ui::info(s, none), ui::kAmber));
              items.push_back(ui::section("What you've been told"));
              if (g.statements.empty())
                items.push_back(ui::info("Nothing yet", none, "Ask the people there what happened."));
              for (const std::string& s : g.statements)
                items.push_back(ui::info(s, none));
              items.push_back(ui::section("What you've found"));
              if (g.evidence.empty())
                items.push_back(ui::info("Nothing yet", none, "Search the scene, and check the people and their cars."));
              for (const std::string& s : g.evidence)
                items.push_back(ui::info(s, none));
            }});
}

void addRows(ui::Items& items)
{
  if (!g.story)
    return;
  items.push_back(ui::link("Case notes...", "What you've been told, what you've found and what's left to do.",
                           [] { openNotes(); }));
  if (g.cast && !g.moving && nextClue('S') >= 0)
    items.push_back(ui::action("Search the scene for clues", "Look for anything left behind (on foot, where it happened).", [] {
      ui::close();
      searchScene();
    }));
  if (!g.rang)
    items.push_back(ui::action("Call the caller back", "Dispatch rings the caller and asks what else they saw.",
                               [] { callBack(); }));
}

std::string charge(const Ped& p)
{
  const char r = roleIn(p);
  if (r != 'A' && r != 'B')
    return std::string();
  if (guiltyRole(r))
    return has(g.story->charge) ? g.story->charge : callouts::chargeFor(g.call);
  return callouts::chargeFor(callouts::reasonFor(p)); // a suspect of the call all the same
}

int grounds(const Ped& p, std::string* why)
{
  const char r = roleIn(p);
  if (!r || !established(r))
    return 0;
  *why = admitted(r) ? "They admitted it." : "Everything you found points at them.";
  return g.story->fit == Fit::Arrest ? 2 : 1;
}

void dealt(const Ped& p, Deal d)
{
  const char r = roleIn(p);
  if (r)
    g.linger.news = core::now();
  if ((r == 'W' || (r == 'B' && g.bVictim)) && (d == Deal::LetGo || d == Deal::Cited))
    left(p); // (sent on their way)
  if (r != 'A' && r != 'B')
    return;
  Deal& now = r == 'A' ? g.dealA : g.dealB;
  if ((d == Deal::Gone || d == Deal::Dead) && now != Deal::None)
    return; // you'd dealt with them before
  now = d;
  if (d == Deal::Arrested)
  {
    const persona::Conduct& c = persona::conduct(p);
    (r == 'A' ? g.groundsA : g.groundsB) = !persona::of(p).warrant.empty() || c.fled || c.fledVehicle || c.fought ||
                                           c.drunkDriving() || c.weaponFound || c.contrabandFound || c.stolenVehicle;
  }
  if (d == Deal::LetGo || d == Deal::Cited)
    left(p);
}

void left(const Ped& p)
{
  if (roleIn(p))
    g.gone.push_back(p);
}

// The suspects are dealt with: is there more to do, and are you still at it?
bool unfinished(double now)
{
  if (!active())
    return false;
  float off = 0.f;
  const caserules::Left l = whatsLeft(&off);
  if (!l.any())
    off = game::dist2d(game::pos(game::me()), g.scene);
  if (l.any())
    g.saidDone = false;
  else if (!g.saidDone)
  {
    g.saidDone = true;
    core::log("case %s: nothing left to find out: open until your code 4", g.call.c_str());
  }
  const Vehicle mine = game::myVehicle();
  const bool driving = game::exists(mine) && game::speed(mine) > 3.f;
  switch (caserules::step(g.linger, l, off, driving, now))
  {
  case caserules::Turn::Begins:
  case caserules::Turn::Remind:
  {
    std::vector<std::string> lines = leads(true);
    if (lines.size() > 3)
      lines.resize(3);
    if (lines.size() > 1) // (a single one is on the status card)
      hud::todo("Still open", "Code 4 to close", lines, 12.0);
    core::log("case %s: the suspects are dealt with, still open: people %d, scene %d, suspect %d, %.0f m off", g.call.c_str(), l.people,
              l.scene, l.suspect, off);
    return true;
  }
  case caserules::Turn::Open: return true;
  case caserules::Turn::DroveOff:
    core::log("case %s: you drove off, %.0f m away: still open", g.call.c_str(), off);
    core::notify("Your call is still open: call Code 4 when you're done with it.");
    return true;
  case caserules::Turn::Forgotten:
    core::log("case %s: nothing happened for a long time: closed", g.call.c_str());
    core::notify("Nothing has happened on this call for ten minutes: dispatch closes it.");
    return false;
  }
  return true;
}

std::string nextStep()
{
  if (!active())
    return {};
  const Vector3 me = game::pos(game::me());
  auto with = [&](const char* what, const Ped& p) {
    const float d = game::dist(game::pos(p), me);
    return d < 4.f ? std::string(what) : std::string(what) + "  \xC2\xB7  " + core::distance(d);
  };
  if (applies('W') && there(g.witness) && moreToTell('W'))
    return with("Talk to the witness", g.witness);
  if (g.bVictim && applies('B') && !g.b.empty() && there(g.b.front()) && !game::inVehicle(g.b.front()) && moreToTell('B'))
    return with("Talk to the victim", g.b.front());
  if (applies('S') && nextClue('S') >= 0)
  {
    const float d = game::dist2d(g.scene, me);
    if (d > 20.f)
      return "Go to the scene, then search it  \xC2\xB7  " + core::distance(d);
    return game::inVehicle(game::me()) ? "Get out and search the scene" : "Search the scene: look for the markers on the ground";
  }
  float off = 0.f;
  if (whatsLeft(&off).suspect)
    return "Question the suspect";
  return "Nothing left to find: call Code 4 when you're done";
}

bool nothingLeft()
{
  return active() && g.saidDone;
}

bool wayBack(Vector3* at)
{
  if (!active() || g.moving)
    return false;
  float off = 0.f;
  const caserules::Left l = whatsLeft(&off);
  *at = g.scene;
  return l.people || l.scene;
}

void tick(double now)
{
  if (g.searchUntil != 0 && now >= g.searchUntil)
  {
    g.searchUntil = 0;
    if (!game::inVehicle(game::me()))
      game::clearTasks(game::me(), false);
    const int i = active() ? nextClue('S') : -1;
    if (i >= 0)
      addClue(i, "At the scene");
  }
  if (!active() || now < g.nextTend)
    return;
  g.nextTend = now + 3.0;
  // The witness and the victim wait for you and look at you when you're close (not while somebody's still fighting).
  if (!callouts::hostiles().empty())
    return;
  std::vector<std::pair<Ped, Case::Post*>> waiting;
  if (g.witness.valid())
    waiting.push_back({g.witness, &g.postW});
  if (g.bVictim && !callouts::officerCall())
    waiting.push_back({g.b.front(), &g.postB});
  const Ped self = game::me();
  for (const auto& w : waiting)
  {
    const Ped p = w.first;
    Case::Post& post = *w.second;
    const bool tells = there(p) && !contacts::known(p) && !game::inVehicle(p) && moreToTell(p == g.witness ? 'W' : 'B');
    if (tells && !post.blip)
    {
      post.blip = game::blipAdd(game::pos(p), "blip_style_friendly", "blip_npc_target");
      game::blipColour(post.blip, {"color_green"});
    }
    else if (tells)
      game::blipMove(post.blip, game::pos(p));
    else if (post.blip)
      game::blipRemove(post.blip);
    if (!there(p) || contacts::known(p) || game::inVehicle(p) || game::ragdoll(p) || backup::medicsWith(p))
      continue;
    const float d = game::distTo(p), off = game::dist2d(game::pos(p), post.at);
    if (d < 12.f)
      post.at = game::pos(p), post.back = false; // (you're with them: here will do)
    else if (off > (post.back ? 2.5f : 7.f))
    {
      // Driven off by the fight, or away with a medic: they come back, or you'd have nobody to ask.
      if (!post.back)
        core::log("case %s: the %s is %.0f m from where they were: they come back", g.call.c_str(), p == g.witness ? "witness" : "victim",
                  off);
      post.back = true;
      if (now >= post.next)
      {
        post.next = now + 6.0;
        game::keep(p);
        game::ignoreWorld(p, true);
        if (!game::moveTo(p, post.at, off > 25.f ? 2.f : 1.f))
          post.at = game::pos(p); // (no way to send them back: they wait where they are)
      }
      continue;
    }
    else if (post.back)
      post.back = false, post.next = 0;
    if (d > 45.f)
    {
      // You're after someone: they wait.
      if (now >= post.next)
      {
        post.next = now + 15.0;
        game::keep(p);
        game::standStill(p, 25000);
      }
      continue;
    }
    const Vector3 me = game::pos(self), at = game::pos(p), fwd = game::offset(p, 0.f, 1.f, 0.f);
    const float len = std::max(0.1f, game::dist2d(me, at));
    const float facing = ((me.x - at.x) * (fwd.x - at.x) + (me.y - at.y) * (fwd.y - at.y)) / len;
    if (d < 12.f && !game::inVehicle(self) && facing < 0.6f)
      game::turnToFace(p, self);
    else
      game::standStill(p, 8000);
    if (p == g.witness && !g.waved && d < 14.f && !game::inVehicle(self))
    {
      g.waved = true;
      static const char* const kHey[] = {"Officer! Over here. I saw what happened.", "Officer? I'm the one who called.",
                                         "Excuse me, officer. I saw the whole thing."};
      if (!heardAny('W'))
        radio::pedSay(p, kHey[core::randInt(0, 2)], true);
    }
  }
}

bool worked()
{
  return active() && (std::any_of(g.heard.begin(), g.heard.end(), [](char c) { return c != 0; }));
}

void debrief(const char* how)
{
  if (!active())
    return;
  int have = 0, all = 0;
  counts(&have, &all);
  std::vector<std::string> lines;
  if (how && *how)
    lines.push_back(std::string(how) + ".");
  lines.push_back(fillIn(g.story->truth));
  lines.push_back(core::fmt("You found out %d of %d things.", have, all));
  for (char r : {'A', 'B'})
    if (applies(r))
    {
      const std::string v = verdict(r);
      if (!v.empty())
        lines.push_back(v);
    }
  for (const std::string& s : lines)
    core::log("case %s closed: %s", g.call.c_str(), s.c_str());
  hud::report("Case closed: " + g.title, lines, 14.0, hud::kBrand);
}

void clear()
{
  if (g.searchUntil != 0 && !game::inVehicle(game::me()))
    game::clearTasks(game::me(), false);
  game::blipRemove(g.postW.blip);
  game::blipRemove(g.postB.blip);
  g = Case{};
}
} // namespace cases
