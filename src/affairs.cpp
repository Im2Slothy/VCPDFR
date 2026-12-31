// Internal Affairs (affairs.h). A complaint is on its way for a while, then it's on your file. Enough of them and the board
// sits: dispatch calls you, and you attend on the MDT of a parked police car. The board reads each allegation and shows what
// there is, you answer, and they decide: mostly on the evidence and on what you did afterwards (iarules.h). Don't turn up in
// the time you're given, on duty and with no call or chase on your hands, and they decide without you.
//
// What it costs you is real: points off your record, no promotion or transfer for a while, equipment and units withheld until
// you've served your probation, a rank, and on a final warning your job. From a suspension up, the shift ends then and there.
//
// It's all kept in career.ini. vcpdfr.ini: career_discipline = 0 turns it off, career_dismissal = 0 never costs you your job.
#include "affairs.h"
#include "unfinished.h"

#include "mdt.h"
#include "radio.h"
#include "shiftcard.h"
#include "townrules.h"

#include <ctime>

namespace affairs
{
namespace
{
using careerrules::Cert;
using careerrules::Kit;
using iarules::Allegation;
using iarules::Answer;
using iarules::Evidence;
using iarules::Finding;
using iarules::Kind;
using iarules::Sanction;
using iarules::Why;

struct OnTheWay
{
  long long due = 0;
  Allegation what;
};
struct Record // a hearing that's been
{
  long long when = 0;
  Sanction sanction = Sanction::None;
  std::string what;
};
struct State
{
  std::vector<OnTheWay> coming;
  std::vector<Allegation> open; // the case
  std::vector<Record> past;
  long long sitsAt = 0;         // when the board sits (0: no hearing called)
  int left = iarules::kWindow;  // seconds you have to turn up, once it does
  int reprimands = 0, lastTrouble = 0; // the shift of the last complaint
  int probation = 0, hold = 0, top = 0; // shifts left; the highest rank meanwhile
  int suspensions = 0;
  bool finalWarning = false;
  unsigned kits = 0, certs = 0; // withheld
  long long suspendedUntil = 0;
} g;
bool g_on = true, g_dismissal = true;
bool g_told = false;
int g_warned = 0;           // of the time left
double g_shift = 0, g_last = 0, g_saveAt = 0; // seconds of this shift
bool g_served = false;

enum class Stage
{
  None,
  Opening,
  Asking,
  Answering, // you're speaking, or they are
  Deciding,
  Verdict
};
struct Hearing
{
  Stage stage = Stage::None;
  std::string chair, line; // who presides, and what they said last
  size_t at = 0;
  std::vector<Answer> answers;
  std::vector<Finding> found;
  std::vector<Allegation> all;
  std::vector<std::string> means; // what it costs you
  Sanction sanction = Sanction::None;
  double next = 0, awayFrom = 0;
  bool warned = false;
} g_h;

struct Relief // sent home
{
  bool on = false;
  double since = 0, ask = 0, tell = 0;
} g_relief;

const char* const kLogKind[] = {"killed", "run down", "prisoner killed", "hurt", "struck by the car", "gun on a witness", "phone taken", "no charges",
                                "bogus charges", "other"};
const char* const kLogEvidence[] = {"a statement", "a video", "the court's file", "traced"};
const char* const kLogAnswer[] = {"no comment", "owned up", "justified it", "denied it", "wasn't there"};
const char* const kLogSanction[] = {"cleared", "reprimand", "suspension", "demotion", "dismissal"};

long long wall()
{
  return (long long)std::time(nullptr);
}

std::string clock(int seconds)
{
  return core::fmt("%d:%02d", seconds / 60, seconds % 60);
}
std::string shifts(int n)
{
  return n == 1 ? std::string("1 shift") : core::fmt("%d shifts", n);
}

int points()
{
  int n = 0;
  for (const Allegation& a : g.open)
    n += a.points;
  return n;
}

std::string upper(std::string s)
{
  if (!s.empty())
    s[0] = char(toupper(static_cast<unsigned char>(s[0])));
  return s;
}

// ---- Words for what there is on you ----
std::string evidenceText(const Allegation& a)
{
  switch (a.evidence)
  {
  case Evidence::Video: return core::fmt("Video, %s", clock(a.seconds).c_str());
  case Evidence::Judge: return "The court's file";
  case Evidence::Traced: return "Worked out afterwards";
  default: return a.people > 1 ? core::fmt("%d witnesses", a.people) : std::string("One person's word");
  }
}

const char* shotText(iarules::Shot s)
{
  switch (s)
  {
  case iarules::Shot::Start: return "Somebody is down, and you're there";
  case iarules::Shot::Again: return "Somebody else gets hurt";
  case iarules::Shot::Weapon: return "Your gun is out";
  case iarules::Shot::Medics: return "The ambulance is there";
  case iarules::Shot::Aimed: return "You aim at whoever is filming";
  case iarules::Shot::Explained: return "You tell them what happened";
  case iarules::Shot::Badge: return "You give your name and badge number";
  case iarules::Shot::Drove: return "You get into your car";
  case iarules::Shot::Left: return "You're gone";
  }
  return "";
}

std::string aboutIt(const Allegation& a)
{
  std::string s = a.by.empty() ? std::string("Nobody came forward.") : core::fmt("Reported by %s.", a.by.c_str());
  if (a.people > 1)
    s += core::fmt(" %d people came forward.", a.people);
  if (!a.where.empty())
    s += core::fmt(" It was in %s, %s.", a.where.c_str(), townrules::ago(wall() - a.when).c_str());
  return s;
}

std::string onFilm(const Allegation& a)
{
  std::string s;
  for (const auto& f : iarules::footage(a.footage))
    s += (s.empty() ? "" : " ") + clock(f.first) + "  " + shotText(f.second) + ".";
  return s;
}

std::string whyText(const Finding& f)
{
  switch (f.why)
  {
  case Why::Owned: return "You owned up to it, and that counted for you.";
  case Why::Lied: return "You denied what's there for everyone to see. That made it worse.";
  case Why::Believed: return "It was your word against theirs, and they believed you.";
  case Why::Disbelieved: return "They didn't believe you.";
  case Why::Reasonable: return "What you did afterwards spoke for you.";
  case Why::Unreasonable: return "Nothing in the file backs that up.";
  case Why::Proven: return "The evidence was enough by itself.";
  case Why::Thin: return "There wasn't enough to go on.";
  case Why::NotThere: return "You weren't there to answer it.";
  }
  return "";
}

const char* sanctionName(Sanction s)
{
  switch (s)
  {
  case Sanction::None: return "Cleared";
  case Sanction::Reprimand: return "Written reprimand";
  case Sanction::Suspension: return "Suspended";
  case Sanction::Demotion: return "Demoted";
  case Sanction::Dismissal: return "Dismissed";
  }
  return "";
}

// What's withheld that you'd have otherwise, in words.
std::vector<std::string> missing()
{
  std::vector<std::string> out;
  bool cars = false;
  for (int i = 0; i < int(Kit::Count); ++i)
  {
    if (!((g.kits >> i) & 1) || !career::earned(Kit(i)))
      continue;
    if (!careerrules::isUndercover(Kit(i)))
      out.push_back(careerrules::issue(Kit(i)).name);
    else if (!cars)
      cars = true, out.push_back("Undercover cars");
  }
  for (int i = 0; i < int(Cert::Count); ++i)
    if (((g.certs >> i) & 1) && career::certified(Cert(i)))
      out.push_back(core::fmt("Certificate: %s", careerrules::course(Cert(i)).name));
  return out;
}

std::string joined(const std::vector<std::string>& list)
{
  std::string s;
  for (size_t i = 0; i < list.size(); ++i)
    s += (i == 0 ? "" : ", ") + list[i];
  return s;
}

// ---- What the board does to you ----
void carryOut(double now)
{
  const Sanction s = g_h.sanction;
  const iarules::Terms t = iarules::terms(s, g.suspensions);
  std::vector<std::string>& means = g_h.means;
  means.clear();
  std::string what;
  for (size_t i = 0; i < g_h.all.size(); ++i)
    if (g_h.found[i].sustained && what.empty())
      what = g_h.all[i].what;
  g.past.insert(g.past.begin(), Record{wall(), s, what.empty() ? g_h.all.front().what : what});
  if (g.past.size() > 8)
    g.past.resize(8);
  g.open.clear();
  g.sitsAt = 0;
  g.left = iarules::kWindow;
  g_told = false;
  g_warned = 0;
  if (s == Sanction::None)
  {
    means.push_back("Nothing goes on your file.");
    career::store();
    return;
  }
  const int rankBefore = career::rankIndex();
  ++g.reprimands;
  g.lastTrouble = career::thisShift();
  g_served = true; // (the shift you were sentenced in isn't one served)
  if (s == Sanction::Dismissal)
  {
    const std::string dept = career::homeDepartment();
    g.reprimands = g.probation = g.hold = g.suspensions = g.lastTrouble = 0;
    g.finalWarning = false;
    g.kits = g.certs = 0;
    g.coming.clear();
    g.suspendedUntil = wall() + t.minutes * 60;
    career::dismissed();
    means.push_back(core::fmt("Your career with %s is over.", dept.empty() ? "the department" : dept.c_str()));
    means.push_back("Your rank, your record and everything you unlocked are gone.");
    means.push_back(core::fmt("Another department may take you on in %d minutes, as a Probationary Officer.", t.minutes));
    g_relief = {true, now, 0, 0};
    career::store();
    return;
  }
  // Held at your rank, or the one below it, for as long as there's no promotion.
  g.hold = std::max(g.hold, t.hold);
  g.top = s == Sanction::Demotion ? std::max(0, rankBefore - 1) : rankBefore;
  career::sanctioned(t.points);
  const int rank = career::rankIndex();
  if (s == Sanction::Demotion && rank < rankBefore)
    means.push_back(core::fmt("You're back to %s.", careerrules::rank(rank).name));
  means.push_back(core::fmt("%d points off your record.", t.points));
  g.top = rank;
  if (s == Sanction::Reprimand)
  {
    means.push_back(core::fmt("No promotion for %s.", shifts(g.hold).c_str()));
    means.push_back(core::fmt("The reprimand comes off your file after %d clean shifts.", iarules::kCleanShifts));
    career::store();
    return;
  }
  const iarules::Withheld w = iarules::withheld(s, g_h.all, g_h.found);
  g.kits |= w.kits;
  g.certs |= w.certs;
  g.probation = std::max(g.probation, t.probation);
  g.finalWarning = g.finalWarning || s == Sanction::Demotion;
  g.suspendedUntil = std::max(g.suspendedUntil, wall() + t.minutes * 60);
  ++g.suspensions;
  means.push_back(core::fmt("Your shift ends now, and there's no new one for %d minutes.", t.minutes));
  means.push_back(core::fmt("You're on probation for %s: no promotion, no transfer.", shifts(g.probation).c_str()));
  if (const std::vector<std::string> gone = missing(); !gone.empty())
    means.push_back(core::fmt("Withheld until then: %s.", joined(gone).c_str()));
  means.push_back(g.finalWarning ? (g_dismissal ? "This is your final warning: the next serious one costs you your job."
                                                : "This is your final warning.")
                                 : "Any complaint while you're on probation goes straight to the board.");
  g_relief = {true, now, 0, 0};
  career::store();
}

iarules::Past past()
{
  iarules::Past p;
  p.reprimands = g.reprimands;
  p.probation = g.probation;
  p.finalWarning = g.finalWarning;
  p.mayDismiss = g_dismissal;
  return p;
}

void decide(double now)
{
  g_h.found.clear();
  for (size_t i = 0; i < g_h.all.size(); ++i)
  {
    g_h.found.push_back(iarules::weigh(g_h.all[i], g_h.answers[i], core::randFloat(0.f, 1.f)));
    core::log("affairs: %s (%d points, %s, %d s, %d people, facts %u): %s: %s, %.2f", kLogKind[int(g_h.all[i].kind)], g_h.all[i].points,
              kLogEvidence[int(g_h.all[i].evidence)], g_h.all[i].seconds, g_h.all[i].people, g_h.all[i].facts, kLogAnswer[int(g_h.answers[i])],
              g_h.found[i].sustained ? "sustained" : "not sustained", g_h.found[i].weight);
  }
  g_h.sanction = iarules::sanction(g_h.all, g_h.found, past());
  core::log("affairs: %d reprimand(s), probation %d, final warning %d: %s", g.reprimands, g.probation, g.finalWarning ? 1 : 0,
            kLogSanction[int(g_h.sanction)]);
  carryOut(now);
}

void says(const std::string& text)
{
  g_h.line = text;
  radio::unit(g_h.chair, text);
}

const char* pick(const char* const (&lines)[3], size_t i)
{
  return lines[i % 3];
}

void begin()
{
  if (g.open.empty() || g_h.stage != Stage::None)
    return;
  static const char* const kChairs[] = {"Captain Ruiz", "Lieutenant Hale", "Captain Okafor", "Commander Brandt"};
  g_h = Hearing{};
  g_h.chair = kChairs[size_t(g.open.front().id % 4 + 4) % 4];
  g_h.all = g.open;
  g_h.answers.assign(g_h.all.size(), Answer::None);
  g_h.stage = Stage::Opening;
  g_h.next = core::now() + 6.5;
  core::log("affairs: the hearing begins, %d allegation(s), %d s left", int(g_h.all.size()), g.left);
  says(core::fmt("This is a disciplinary hearing. There %s before the board. Answer each one for the record.",
                 g_h.all.size() == 1 ? "is one allegation" : core::fmt("are %d allegations", int(g_h.all.size())).c_str()));
}

void read()
{
  const Allegation& a = g_h.all[g_h.at];
  g_h.stage = Stage::Asking;
  says(core::fmt("%s: %s.%s", g_h.all.size() == 1 ? "The allegation" : g_h.at == 0 ? "First" : g_h.at + 1 == g_h.all.size() ? "Last" : "Next", a.what.c_str(),
                 a.evidence == Evidence::Video ? " There is video of it." : a.evidence == Evidence::Judge ? " The judge sent us the file." : ""));
}

void answer(Answer what)
{
  if (g_h.stage != Stage::Asking || radio::asking())
    return;
  static const char* const kAdmit[3] = {"That's what happened. It's on me.", "Yes. That was me, and it was wrong.", "I won't argue with that one. I own it."};
  static const char* const kJustify[3] = {"I did what I had to do. Look at what I did right after.", "There was a reason for it, and it's in the file.",
                                          "Given what I knew right then, I'd do the same again."};
  static const char* const kDeny[3] = {"That's not how it happened.", "No. That isn't what I did.", "I don't know what they saw, but it wasn't that."};
  static const char* const kNothing[3] = {"No comment.", "I'd rather not answer that.", "I have nothing to say on that one."};
  const size_t i = g_h.at;
  g_h.answers[i] = what;
  g_h.stage = Stage::Answering;
  g_h.next = core::now() + 14.0; // (should the voice never finish)
  radio::youSay(what == Answer::Admit ? pick(kAdmit, i) : what == Answer::Justify ? pick(kJustify, i) : what == Answer::Deny ? pick(kDeny, i) : pick(kNothing, i),
                [i, what] {
                  if (g_h.stage != Stage::Answering || g_h.at != i)
                    return;
                  const Evidence e = g_h.all[i].evidence;
                  says(what == Answer::Admit     ? "Noted. Thank you for being straight with us."
                       : what == Answer::Justify ? "We'll look at what you did, and what you did after that."
                       : what == Answer::None    ? "Then we go by what's in the file."
                       : e == Evidence::Video    ? "There's a video. Everybody in this room has seen it."
                       : e == Evidence::Judge    ? "The judge put it in writing."
                                                 : "That isn't what we were told. Noted.");
                  g_h.next = core::now() + 4.5;
                });
}

void verdict(double now)
{
  decide(now);
  g_h.stage = Stage::Verdict;
  g_h.next = now + 75.0;
  switch (g_h.sanction)
  {
  case Sanction::None: says("The board finds no misconduct. You're free to go."); break;
  case Sanction::Reprimand: says("The board gives you a written reprimand. It goes on your file. That's all."); break;
  case Sanction::Suspension: says("You're suspended, starting now. Hand in your badge and your gun."); break;
  case Sanction::Demotion: says("The board takes your rank, and this is your final warning. You're suspended, starting now."); break;
  case Sanction::Dismissal: says("The board has lost its confidence in you. You're dismissed from the department."); break;
  }
}

// They've waited long enough.
void without(double now)
{
  const bool started = g_h.stage != Stage::None;
  if (!started)
  {
    g_h = Hearing{};
    g_h.all = g.open;
    g_h.answers.assign(g_h.all.size(), Answer::Absent);
  }
  else
    for (size_t i = g_h.at; i < g_h.answers.size(); ++i)
      if (g_h.stage != Stage::Answering || i > g_h.at)
        g_h.answers[i] = Answer::Absent;
  core::log("affairs: the board decides without you%s", started ? " (you left)" : "");
  decide(now);
  std::vector<std::string> lines = {started ? "You left before it was over: the board decided without you." : "You didn't turn up: the board decided without you."};
  lines.insert(lines.end(), g_h.means.begin(), g_h.means.end());
  ui::toast(core::fmt("Hearing: %s", sanctionName(g_h.sanction)), lines, 16.0);
  radio::say(core::fmt("%s, the board has decided your case without you. Check your file.", radio::callsignSpoken().c_str()), true);
  g_h = Hearing{};
}

void hearingTick(double now)
{
  if (g_h.stage == Stage::None)
    return;
  if (!mdt::up())
  {
    if (g_h.stage == Stage::Verdict)
    {
      g_h = Hearing{};
      return;
    }
    if (g_h.awayFrom == 0)
      g_h.awayFrom = now;
    if (!g_h.warned && now - g_h.awayFrom > 4.0)
    {
      g_h.warned = true;
      core::notify("The hearing isn't over. Open the MDT again: the board waits %s.", clock(g.left).c_str());
    }
    if (g_h.stage == Stage::Opening || g_h.stage == Stage::Answering)
      g_h.next = std::max(g_h.next, now + 1.5); // (they wait with you)
    return;
  }
  g_h.awayFrom = 0;
  if (now < g_h.next)
    return;
  switch (g_h.stage)
  {
  case Stage::Opening: read(); break;
  case Stage::Answering:
    if (++g_h.at < g_h.all.size())
      read();
    else
    {
      g_h.stage = Stage::Deciding;
      g_h.next = now + 7.0;
      says("That's all of them. Give us a moment.");
    }
    break;
  case Stage::Deciding: verdict(now); break;
  case Stage::Verdict:
    mdt::close();
    g_h = Hearing{};
    break;
  default: break;
  }
}

// ---- Relieved of duty: out of the car, and the shift is over ----
void reliefTick(double now)
{
  if (!g_relief.on || g_h.stage != Stage::None || mdt::up())
    return;
  if (pursuit::active() || scene::gunfight() || now < g_relief.ask)
    return;
  g_relief.ask = now + 1.0;
  const Ped me = game::me();
  if (game::dead(me) || game::ragdoll(me))
    return;
  if (game::inVehicle(me))
  {
    if (game::speed(game::myVehicle()) < 1.5f)
    {
      g_relief.ask = now + 5.0;
      game::leaveVehicle(me);
    }
    else if (now >= g_relief.tell)
    {
      g_relief.tell = now + 45.0;
      radio::say(core::fmt("%s, you're relieved of duty. Pull over and hand in your badge.", radio::callsignSpoken().c_str()), true);
    }
    return;
  }
  core::log("affairs: relieved of duty, %.0f s after the board decided", now - g_relief.since);
  duty::clockOut();
  g_relief = Relief{};
}

// ---- Complaints ----
void arrive(const Allegation& a, double now)
{
  for (Allegation& had : g.open)
    if (had.id == a.id)
    {
      iarules::merge(&had, a);
      core::notify("Somebody else has come forward: %s.", a.what.c_str());
      career::store();
      return;
    }
  g.open.push_back(a);
  g.lastTrouble = career::thisShift();
  core::log("affairs: on file: %s (%d points, %s by %s, facts %u, film \"%s\"); %d points now", kLogKind[int(a.kind)], a.points,
            kLogEvidence[int(a.evidence)], a.by.empty() ? "nobody" : a.by.c_str(), a.facts, a.footage.c_str(), points());
  ui::toast("Complaint against you",
            {core::fmt("%s.", upper(a.what).c_str()),
             a.by.empty() ? evidenceText(a) + "." : core::fmt("From %s. %s.", a.by.c_str(), evidenceText(a).c_str())},
            9.0);
  if (g.sitsAt == 0 && iarules::caseOpens(points(), g.probation))
  {
    g.sitsAt = wall() + core::randInt(90, 150);
    g.left = iarules::kWindow;
    g_told = false;
    g_warned = 0;
    core::notify("Internal Affairs has opened a case on you. You'll be called to a hearing.");
  }
  career::store();
  (void)now;
}

void complaints(double now)
{
  if (g_h.stage != Stage::None)
    return; // (one thing at a time)
  for (size_t i = 0; i < g.coming.size(); ++i)
    if (wall() >= g.coming[i].due)
    {
      const Allegation a = g.coming[i].what;
      g.coming.erase(g.coming.begin() + long(i));
      return arrive(a, now);
    }
}

// The board sits, and waits for you while you have the time to come.
void waiting(double now, double dt)
{
  if (g.sitsAt == 0 || wall() < g.sitsAt || g.open.empty() || g_relief.on)
    return;
  if (!g_told)
  {
    if (pursuit::active() || scene::gunfight())
      return;
    g_told = true;
    core::notify("Attend on the MDT of a parked police car, under Discipline. The board waits %s.", clock(g.left).c_str());
    radio::say(core::fmt("%s, Internal Affairs wants you for a hearing. Attend on your computer when you're clear.", radio::callsignSpoken().c_str()), true);
  }
  // Not while you're busy, and not while you're there.
  static double s_part = 0;
  if (pursuit::active() || callouts::active() || scene::gunfight() || contacts::stoppedCount() > 0 || (g_h.stage != Stage::None && mdt::up()))
    return;
  s_part += dt;
  if (s_part < 1.0)
    return;
  g.left -= int(s_part);
  s_part -= double(int(s_part));
  if (now >= g_saveAt)
    g_saveAt = now + 30.0, career::store();
  for (int i = g_warned; i < 3; ++i)
  {
    static const int kAt[3] = {300, 120, 30};
    if (g.left > kAt[i])
      break;
    g_warned = i + 1;
    if (g.left > 5 && (i == 2 || g.left > kAt[i + 1]))
      core::notify("Your hearing: the board waits another %s. Attend on the MDT of a parked police car.", clock(g.left).c_str());
  }
  if (g.left <= 0)
    without(now);
}

void served()
{
  g_served = true;
  if (g.probation == 0 && g.hold == 0)
    return;
  if (g.hold > 0)
    --g.hold;
  if (g.probation > 0 && --g.probation == 0)
  {
    const std::vector<std::string> back = missing();
    g.kits = g.certs = 0;
    g.finalWarning = false;
    ui::toast("Probation served", {back.empty() ? std::string("You're off probation.") : core::fmt("You have these back: %s.", joined(back).c_str())}, 10.0);
  }
  else if (g.probation > 0)
    core::notify("This shift counts toward your probation: %s left.", shifts(g.probation).c_str());
  core::log("affairs: a shift served: probation %d, promotions held %d", g.probation, g.hold);
  career::store();
}

// ---- The pages ----
void line(ui::Items& items, const std::string& name, const std::string& value, const std::string& desc, uint32_t color)
{
  items.push_back(ui::colored(ui::info(name, [value] { return value; }, desc), color));
}

void factRows(ui::Items& items, const Allegation& a)
{
  const std::string film = onFilm(a);
  line(items, "Evidence", evidenceText(a), film.empty() ? aboutIt(a) : film, a.evidence == Evidence::Video || a.evidence == Evidence::Judge ? ui::kRed : ui::kAmber);
  line(items, "Reported by", a.by.empty() ? std::string("Nobody") : a.by, aboutIt(a), 0u);
  if (a.facts & iarules::kMedics)
    line(items, "You got them an ambulance", "", "It speaks for you.", ui::kGreen);
  if (a.facts & iarules::kExplained)
    line(items, "You told the witness what happened", "", "It speaks for you.", ui::kGreen);
  if (a.facts & iarules::kBadge)
    line(items, "You gave your name and badge number", "", "It speaks for you.", ui::kGreen);
  if (a.facts & iarules::kLeft)
    line(items, "You left without getting help", "", "It counts against you.", ui::kRed);
  if (a.facts & iarules::kAimed)
    line(items, "You aimed at a witness", "", "It counts against you.", ui::kRed);
}

void hearingPage(ui::Items& items)
{
  if (g_h.stage == Stage::None)
    return line(items, "The hearing is over", "", "It's in your file, under Discipline.", ui::kGrey);
  if (g_h.stage != Stage::Verdict)
    line(items, g_h.chair + ": " + g_h.line, "", "The board hears you out, then decides. Leave, and they go on without you.", ui::kBlue);
  switch (g_h.stage)
  {
  case Stage::Asking:
  case Stage::Answering:
  {
    const Allegation& a = g_h.all[g_h.at];
    items.push_back(ui::section(core::fmt("Allegation %d of %d", int(g_h.at) + 1, int(g_h.all.size()))));
    line(items, upper(a.what), "", aboutIt(a), ui::kRed);
    factRows(items, a);
    items.push_back(ui::section("Your answer"));
    if (g_h.stage == Stage::Answering)
      return line(items, "Noted for the record", "", "", ui::kGrey);
    items.push_back(ui::action("Own up to it", "It's held against you, but less than anything else would be.", [] { answer(Answer::Admit); }));
    items.push_back(ui::action("Say it was justified", "They look at what you did afterwards. An ambulance and a word with the witnesses help. Leaving, or aiming at them, doesn't.",
                               [] { answer(Answer::Justify); }));
    items.push_back(ui::action("Deny it", "It can work when it's one person's word against yours. With a video, or a judge's file, it only makes it worse.",
                               [] { answer(Answer::Deny); }));
    items.push_back(ui::action("No comment", "They decide on the evidence alone.", [] { answer(Answer::None); }));
    return;
  }
  case Stage::Deciding: return line(items, "The board is deciding", "", "", ui::kGrey);
  case Stage::Verdict:
    items.push_back(ui::section(core::fmt("%s: %s", g_h.chair.c_str(), g_h.line.c_str())));
    line(items, "The board's decision", sanctionName(g_h.sanction), "What it means for you is below.",
         g_h.sanction == Sanction::None ? ui::kGreen : g_h.sanction == Sanction::Reprimand ? ui::kAmber : ui::kRed);
    for (size_t i = 0; i < g_h.all.size(); ++i)
      line(items, upper(g_h.all[i].what), g_h.found[i].sustained ? "Sustained" : "Not sustained", whyText(g_h.found[i]),
           g_h.found[i].sustained ? ui::kRed : ui::kGreen);
    items.push_back(ui::section("What it means"));
    for (const std::string& m : g_h.means)
      line(items, m, "", "", 0u);
    items.push_back(ui::colored(ui::action("Leave the hearing", g_relief.on ? "You step out of the car, and your shift is over." : "Back to work.",
                                           [] {
                                             mdt::close();
                                           }),
                                ui::kGreen));
    return;
  default: return;
  }
}

void openHearing()
{
  ui::push({"Disciplinary hearing", hearingPage});
}

void attendRow(ui::Items& items)
{
  if (g_h.stage != Stage::None)
  {
    if (mdt::up())
      items.push_back(ui::colored(ui::action("Back to the hearing", "The board is waiting.", openHearing), ui::kGreen));
    else
      line(items, "The hearing isn't over", clock(g.left), "Open the MDT again: the board is waiting.", ui::kRed);
    return;
  }
  if (wall() < g.sitsAt)
    return line(items, "The board sits in", clock(int(g.sitsAt - wall())), "Dispatch calls you when it does.", ui::kAmber);
  if (!duty::on())
    return line(items, "Hearing", "Waiting for you", "You attend it on duty, on the MDT of a police car.", ui::kAmber);
  if (mdt::up())
  {
    ui::Item it = ui::action("Attend the hearing", "The board reads what's on file, you answer, and they decide. Dispatch holds your calls.", [] {
      begin();
      openHearing();
    });
    it.value = [] { return clock(g.left); };
    items.push_back(ui::colored(it, ui::kGreen));
    return;
  }
  line(items, "Attend on the MDT", clock(g.left), "Park a police car and open the MDT: it's under Discipline. After that the board decides without you.", ui::kRed);
  if (mdt::usable())
    items.push_back(ui::colored(ui::action("Open the MDT", "The laptop in this car.", [] { mdt::openAt("Discipline"); }), ui::kGreen));
}
} // namespace

bool on()
{
  return career::enabled() && g_on;
}

iarules::Allegation make(Kind kind, Vector3 at, const std::string& by, const std::string& what)
{
  static long long s_last = 0;
  Allegation a;
  a.id = s_last = std::max(s_last + 1, wall() * 10);
  a.when = wall();
  a.kind = kind;
  a.points = iarules::about(kind).points;
  a.what = what.empty() ? iarules::about(kind).text : what;
  a.by = by;
  a.where = radio::district(at);
  return a;
}

void file(const Allegation& a, double delay)
{
  if (!on())
    return;
  for (OnTheWay& c : g.coming)
    if (c.what.id == a.id)
    {
      iarules::merge(&c.what, a);
      return career::store();
    }
  if (g.coming.size() >= 8)
    return;
  core::log("affairs: %s, %s by %s: with Internal Affairs in %.0f s", kLogKind[int(a.kind)], kLogEvidence[int(a.evidence)],
            a.by.empty() ? "nobody" : a.by.c_str(), delay);
  g.coming.push_back({wall() + (long long)delay, a});
  shiftcard::complaint();
  career::store();
}

int withheld(Kit k)
{
  return unfinished::on && g.probation > 0 && ((g.kits >> int(k)) & 1) ? g.probation : 0;
}

int withheld(Cert c)
{
  return unfinished::on && g.probation > 0 && ((g.certs >> int(c)) & 1) ? g.probation : 0;
}

int hold()
{
  return unfinished::on ? g.hold : 0;
}

int topRank()
{
  return hold() > 0 ? g.top : careerrules::kRanks - 1;
}

int reprimands()
{
  return g.reprimands;
}

int probation()
{
  return unfinished::on ? g.probation : 0;
}

bool caseOpen()
{
  return unfinished::on && g.sitsAt != 0;
}

int suspendedSeconds()
{
  return unfinished::on ? int(std::max(0ll, g.suspendedUntil - wall())) : 0;
}

bool hearing()
{
  return g_h.stage != Stage::None;
}

bool relieved()
{
  return g_relief.on;
}

bool statusLine(std::string* title, std::string* where)
{
  if (hearing())
    *title = "Disciplinary hearing", *where = "Internal Affairs";
  else if (relieved())
    *title = "Relieved of duty", *where = "Pull over: your shift is over";
  else
    return false;
  return true;
}

int badge()
{
  return on() && g.sitsAt != 0 && wall() >= g.sitsAt && !g.open.empty() ? 1 : 0;
}

void rows(ui::Items& items)
{
  if (!g_on)
    return;
  ui::Item it = ui::link("Discipline", "Complaints against you, your hearing, and what the board has taken from you.", [] { open(); });
  const std::string value = hearing() || badge() ? "Hearing" : g.sitsAt ? "Case open" : g.finalWarning ? "Final warning" : g.probation ? "Probation"
                            : g.reprimands ? "Reprimand" : "Clean";
  it.value = [value] { return value; };
  items.push_back(ui::colored(it, hearing() || badge() || g.sitsAt || g.finalWarning ? ui::kRed : g.probation || g.reprimands ? ui::kAmber : ui::kGreen));
}

void open()
{
  ui::push({"Internal Affairs", [](ui::Items& items) {
              if (!career::enabled())
                return line(items, "Career mode is off", "", "Complaints and hearings are part of career mode.", ui::kGrey);
              if (!g_on)
                return line(items, "Discipline is off", "", "It's switched off in vcpdfr.ini (career_discipline).", ui::kGrey);
              const std::string standing = g.finalWarning      ? "Final warning"
                                           : g.probation > 0   ? "On probation"
                                           : g.reprimands > 0  ? core::fmt("%d on file", g.reprimands)
                                                               : std::string("Clean");
              std::string about = g.reprimands > 0 ? core::fmt("Reprimands on file: %d. One comes off after %d clean shifts.", g.reprimands, iarules::kCleanShifts)
                                                   : std::string("Nothing on file.");
              if (g.hold > 0)
                about += core::fmt(" No promotion for %s.", shifts(g.hold).c_str());
              line(items, "Your file", standing, about, g.finalWarning ? ui::kRed : g.probation || g.reprimands ? ui::kAmber : ui::kGreen);
              if (g.probation > 0)
              {
                line(items, "Probation", core::fmt("%s left", shifts(g.probation).c_str()),
                     "A shift counts after ten minutes on duty. Until it's over there's no promotion and no transfer, and any complaint goes straight to the board.",
                     ui::kAmber);
                for (const std::string& m : missing())
                  line(items, m, "Withheld", "You get it back when your probation is over.", ui::kGrey);
              }
              if (g.sitsAt != 0)
              {
                items.push_back(ui::section("Hearing"));
                attendRow(items);
              }
              items.push_back(ui::section(g.sitsAt != 0 ? "The case against you" : "Complaints"));
              if (g.open.empty())
                line(items, "None", "", "Hurt somebody who's no threat, or book people for nothing, and those who saw it can report you.", ui::kGrey);
              for (const Allegation& a : g.open)
                items.push_back(ui::colored([&] {
                                  ui::Item it = ui::link(upper(a.what), aboutIt(a), [a] {
                                    ui::push({"Complaint", [a](ui::Items& rows) {
                                                line(rows, upper(a.what), "", aboutIt(a), ui::kRed);
                                                factRows(rows, a);
                                              }});
                                  });
                                  const std::string value = evidenceText(a);
                                  it.value = [value] { return value; };
                                  return it;
                                }(), ui::kRed));
              if (!g.open.empty() && g.sitsAt == 0)
                line(items, "Points", core::fmt("%d of %d", points(), careerrules::kHearingAt), "At that many there's a hearing.", ui::kAmber);
              if (g.past.empty())
                return;
              items.push_back(ui::section("Hearings before"));
              for (const Record& r : g.past)
                line(items, sanctionName(r.sanction), townrules::ago(wall() - r.when), upper(r.what) + ".", r.sanction == Sanction::None ? ui::kGreen : ui::kGrey);
            }});
}

void load(core::Ini& settings, core::Ini& c)
{
  g_on = unfinished::on && settings.geti("career_discipline", 1) != 0;
  g_dismissal = settings.geti("career_dismissal", 1) != 0;
  g = State{};
  const auto big = [&](const char* key) { return std::atoll(c.get(key, "0").c_str()); };
  g.reprimands = std::max(0, c.geti("reprimands", 0));
  g.lastTrouble = c.geti("infraction_shift", 0);
  g.suspendedUntil = big("suspended_until");
  g.sitsAt = big("hearing_at");
  g.left = std::max(20, std::min(iarules::kWindow, c.geti("hearing_left", iarules::kWindow)));
  g.probation = std::max(0, c.geti("probation", 0));
  g.hold = std::max(0, c.geti("promotions_held", 0));
  g.top = c.geti("rank_held", 0);
  g.suspensions = std::max(0, c.geti("suspensions", 0));
  g.finalWarning = c.geti("final_warning", 0) != 0;
  g.kits = unsigned(std::max(0, c.geti("withheld", 0)));
  g.certs = unsigned(std::max(0, c.geti("withheld_certs", 0)));
  for (const std::string& one : iarules::cut(c.get("case"), '|'))
    if (Allegation a; iarules::read(one, &a))
      g.open.push_back(a);
  for (const std::string& one : iarules::cut(c.get("reports"), '|'))
  {
    const size_t at = one.find('~');
    if (Allegation a; at != std::string::npos && iarules::read(one.substr(at + 1), &a))
      g.coming.push_back({std::atoll(one.c_str()), a});
  }
  for (const std::string& one : iarules::cut(c.get("hearings"), '|'))
  {
    const std::vector<std::string> f = iarules::cut(one, '~');
    if (f.size() == 3)
      g.past.push_back({std::atoll(f[0].c_str()), Sanction(std::max(0, std::min(4, std::atoi(f[1].c_str())))), f[2]});
  }
  // A case from before there was a file on it: only points, and words.
  const int old = c.geti("points", 0);
  if (g.open.empty() && old > 0)
  {
    int leftOver = old;
    for (std::string what : iarules::cut(c.get("log"), ';'))
    {
      what.erase(0, what.find_first_not_of(' ') == std::string::npos ? what.size() : what.find_first_not_of(' '));
      if (what.empty())
        continue;
      Allegation a = make(iarules::kindOf(what), game::vec(0.f, 0.f, 0.f), "a witness", what);
      a.where.clear();
      g.open.push_back(a);
      leftOver -= a.points;
    }
    if (g.open.empty())
    {
      Allegation a = make(Kind::Other, game::vec(0.f, 0.f, 0.f), "a witness");
      a.where.clear();
      g.open.push_back(a), leftOver -= 1;
    }
    if (leftOver > 0)
      g.open.front().points = std::min(5, g.open.front().points + leftOver);
    core::log("affairs: a case from an older version: %d points, %d allegation(s)", old, int(g.open.size()));
  }
  if (g.open.empty())
    g.sitsAt = 0;
  else if (g.sitsAt == 0 && iarules::caseOpens(points(), g.probation))
    g.sitsAt = wall() + 60;
}

void save(core::Ini& c)
{
  c.seti("reprimands", g.reprimands), c.seti("infraction_shift", g.lastTrouble);
  c.set("suspended_until", std::to_string(g.suspendedUntil));
  c.set("hearing_at", std::to_string(g.sitsAt));
  c.seti("hearing_left", g.left);
  c.seti("probation", g.probation), c.seti("promotions_held", g.hold), c.seti("rank_held", g.top);
  c.seti("suspensions", g.suspensions), c.seti("final_warning", g.finalWarning ? 1 : 0);
  c.seti("withheld", int(g.kits)), c.seti("withheld_certs", int(g.certs));
  c.seti("points", points());
  std::string open, coming, past;
  for (const Allegation& a : g.open)
    open += iarules::write(a) + "|";
  for (const OnTheWay& o : g.coming)
    coming += std::to_string(o.due) + "~" + iarules::write(o.what) + "|";
  for (const Record& r : g.past)
    past += std::to_string(r.when) + "~" + std::to_string(int(r.sanction)) + "~" + iarules::plain(r.what) + "|";
  c.set("case", open), c.set("reports", coming), c.set("hearings", past);
  c.set("complaints", ""), c.set("log", ""); // (an older version's)
}

void tick(double now)
{
  const double dt = std::max(0.0, std::min(1.0, now - g_last));
  g_last = now;
  if (!g_on)
    return;
  g_shift += dt;
  if (!g_served && g_shift >= double(iarules::kServed))
    served();
  complaints(now);
  hearingTick(now);
  waiting(now, dt);
  reliefTick(now);
  // A clean stretch: an old reprimand comes off the file.
  if (g.reprimands > 0 && career::shiftsDone() - g.lastTrouble >= iarules::kCleanShifts)
  {
    --g.reprimands;
    g.lastTrouble = career::shiftsDone();
    career::store();
    core::notify("A reprimand has been removed from your file.");
  }
}

void shiftStarted()
{
  g_h = Hearing{};
  g_relief = Relief{};
  g_told = false;
  g_warned = 0;
  g_shift = 0;
  g_served = false;
  if (!on())
    return;
  if (g.probation > 0)
  {
    std::vector<std::string> lines = {core::fmt("%s left. It counts after ten minutes on duty.", shifts(g.probation).c_str())};
    if (const std::vector<std::string> gone = missing(); !gone.empty())
      lines.push_back(core::fmt("Withheld: %s.", joined(gone).c_str()));
    if (g.finalWarning)
      lines.push_back("You're on a final warning.");
    ui::toast("You're on probation", lines, 12.0);
  }
}

void shiftEnded()
{
  g_h = Hearing{};
  g_relief = Relief{};
}
} // namespace affairs
