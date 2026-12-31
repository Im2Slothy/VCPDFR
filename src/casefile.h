#pragma once

// A detective's case, worked out in full before you get the call: who did it, who else could have, what each of them says and
// what there is to find. The stories are in casestories.inc. Nothing in here needs the game, so the tests can work thousands
// of cases and make sure every one can be solved (rules_test.cpp).
//
// What points where:
//   the trace    something left at the scene. Two are there: the culprit's, and one that has been there for days. Only the
//                lab tells them apart. In a planted case the fresh one was put there: it's wiped clean.
//   the trait    something the witness noticed: a smell, a habit, a way of talking. The culprit has it, and one other.
//   the reason   everybody has one. It opens doors (a judge wants to hear it), and proves nothing.
//   the check    where they really were. It clears the innocent, and it takes a while.
//   the search   what was taken, at the culprit's. Needs a judge.

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace casefile
{
#include "places.inc"

enum class Spot : unsigned char
{
  Home,
  Bar,
  Food,
  Park,
  Gym,
  Store,
  Gas
};

struct Suspect
{
  const char* role;
  const char* who;
  Spot spot;
  int sex; // 0 either, 1 a man, 2 a woman
  int ageLo, ageHi;
  const char *where, *knows, *motive, *motiveSays, *trace, *alibi, *alibiSays, *confess;
};
struct Story
{
  const char *id, *title, *crime, *charge, *question;
  std::vector<PlaceKind> places;
  bool away; // the victim can't speak: dead, or in hospital. VICTIM is then somebody who knows them
  const char* brief[3];
  const char *insight, *sceneThing, *sceneClue, *loot, *lootFound;
  const char* victim;
  int victimSex;
  const char *victimSays, *witness, *witnessSays;
  Suspect suspects[3];
};
#include "casestories.inc"
constexpr int kStoryCount = int(sizeof(kStories) / sizeof(kStories[0]));

// What the witness noticed, and how you notice it. A way of talking has no LOOK: you have to hear it in what they say.
struct Trait
{
  const char *heard, *look, *talk;
};
const Trait kTraits[] = {
    {"They smelled of cigarettes. Really strong.", "Cigarette smoke. It's in {his} clothes.", ""},
    {"They had perfume on, or cologne. Sweet, like oranges.", "A sweet smell, like oranges. Far too much of it.", ""},
    {"They were coughing. Trying not to, but coughing.", "{He} turns away to cough, twice, into {his} sleeve.", ""},
    {"They had a lot of keys on them. I heard every step.", "A big ring of keys on {his} belt. You hear it when {he} moves.", ""},
    {"They had paint on their hands. Or ink. Something blue.", "There's something blue under {his} fingernails.", ""},
    {"They kept cracking their knuckles.", "{He} cracks {his} knuckles, one after the other.", ""},
    {"They were chewing gum the whole time. Mint, I could smell it.", "{He}'s chewing gum. Mint.", ""},
    {"They had one of those watches that beeps on the hour.", "{His} watch beeps. {He} doesn't even notice.", ""},
    {"They said something to me. They called me \"my friend\".", "", "my friend"},
    {"They were talking to themselves. \"No problem, no problem.\"", "", "no problem"},
    {"They said \"God's honest truth\" about something. Who talks like that?", "", "God's honest truth"},
};
constexpr int kTraitCount = int(sizeof(kTraits) / sizeof(kTraits[0]));

enum class Shape : unsigned char
{
  Plain,
  Planted, // the culprit put somebody else's thing there
  Covered  // somebody says the culprit was with them
};

struct Person
{
  std::string first, last;
  bool woman = false;
  int age = 30;
  std::string name() const { return first + " " + last; }
};

struct Case
{
  int story = 0;
  uint64_t seed = 0;
  int culprit = 0, other = 1, third = 2; // OTHER left the old trace, THIRD has the culprit's trait
  int trait = 0;
  Shape shape = Shape::Plain;
  int place = 0;                 // of kPlaces
  int spots[3] = {-1, -1, -1};   // where each of them is
  std::string time;
  Person victim, speaker, witness, people[3]; // SPEAKER: who tells you about it (the victim, when they can)
  const Story& s() const { return kStories[story]; }
};

inline uint64_t mix(uint64_t x)
{
  x ^= x >> 30, x *= 0xBF58476D1CE4E5B9ull;
  x ^= x >> 27, x *= 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
// The same number for the same case and question every time.
inline int roll(uint64_t seed, int salt, int n)
{
  return int(mix(seed + 0x9E3779B97F4A7C15ull * uint64_t(salt + 1)) % uint64_t(n));
}

inline bool fits(Spot s, PlaceKind k)
{
  switch (s)
  {
  case Spot::Home: return k == PlaceKind::Home;
  case Spot::Bar: return k == PlaceKind::Bar;
  case Spot::Food: return k == PlaceKind::Food;
  case Spot::Park: return k == PlaceKind::Park;
  case Spot::Gym: return k == PlaceKind::Gym;
  case Spot::Store: return k == PlaceKind::Store;
  case Spot::Gas: return k == PlaceKind::Gas;
  }
  return false;
}
inline const char* spotWord(Spot s)
{
  static const char* const kWords[] = {"at home", "at a bar", "having something to eat", "in a park", "at the gym", "at a store", "at a gas station"};
  return kWords[int(s)];
}

const char* const kMen[] = {"Marcus", "Luis", "Kevin", "Andre", "Hector", "Raymond", "Wade", "Omar", "Travis", "Felix", "Dale", "Ramon", "Carlos",
                            "Derek", "Javier", "Shane", "Tony", "Malik", "Cody", "Eddie", "Victor", "Mason", "Walt", "Emilio", "Desmond", "Gus"};
const char* const kWomen[] = {"Elena", "Sofia", "Jasmine", "Brianna", "Monica", "Carmen", "Tamara", "Nadia", "Gabriela", "Heather", "Amber", "Rosa", "Yolanda",
                              "Marisol", "Keisha", "Crystal", "Ines", "Tiffany", "Daniela", "Megan", "Alexis", "Brenda", "Valeria", "Paola", "Dana", "June"};
const char* const kLasts[] = {"Alvarez", "Brooks", "Castillo", "Dawson", "Espinoza", "Fletcher", "Gomez", "Harper", "Ibarra", "Jenkins", "Keller", "Lozano",
                              "Mercer", "Navarro", "Owens", "Pruitt", "Quintana", "Reyes", "Sutton", "Torres", "Underwood", "Vega", "Whitaker", "Yates",
                              "Zamora", "Boone", "Delgado", "Ellison", "Fuentes", "Grady", "Holloway", "Pickett", "Salas", "Tolliver", "Varela", "Arceneaux"};

inline const char* timeOf(const char* id, uint64_t seed)
{
  const std::string s = id;
  if (s == "tenpastthree") return "3:10 a.m.";
  if (s == "friendlyvoice") return "2:30 p.m.";
  if (s == "nobodysaw") return "12:15 a.m.";
  if (s == "nightdeposit") return "8:50 p.m.";
  if (s == "threecars") return "7:20 p.m.";
  if (s == "hitrun") return "11:40 p.m.";
  static const char* const kTimes[] = {"9:20 p.m.", "10:05 p.m.", "10:45 p.m.", "11:30 p.m."};
  return kTimes[roll(seed, 5, 4)];
}

// Everything about a case but where it is.
inline Case cast(int story, uint64_t seed)
{
  Case c;
  c.story = story;
  c.seed = seed;
  c.culprit = roll(seed, 1, 3);
  c.other = (c.culprit + 1 + roll(seed, 2, 2)) % 3;
  c.third = 3 - c.culprit - c.other;
  c.trait = roll(seed, 3, kTraitCount);
  const int shape = roll(seed, 4, 10);
  c.shape = shape < 5 ? Shape::Plain : shape < 8 ? Shape::Planted : Shape::Covered;
  c.time = timeOf(kStories[story].id, seed);
  // Nobody shares a first or last name.
  std::vector<std::string> used;
  int salt = 100;
  auto person = [&](int sex, int lo, int hi) {
    Person p;
    p.woman = sex == 2 || (sex == 0 && roll(seed, salt++, 2));
    p.age = lo + roll(seed, salt++, hi - lo + 1);
    auto fresh = [&](const char* const* from, int n) {
      for (;;)
      {
        const std::string s = from[roll(seed, salt++, n)];
        bool taken = false;
        for (const std::string& u : used)
          taken = taken || u == s;
        if (taken)
          continue;
        used.push_back(s);
        return s;
      }
    };
    p.first = p.woman ? fresh(kWomen, int(sizeof(kWomen) / sizeof(kWomen[0]))) : fresh(kMen, int(sizeof(kMen) / sizeof(kMen[0])));
    p.last = fresh(kLasts, int(sizeof(kLasts) / sizeof(kLasts[0])));
    return p;
  };
  const Story& s = kStories[story];
  c.victim = person(s.victimSex, 24, 60);
  c.speaker = s.away ? person(0, 24, 60) : c.victim;
  c.witness = person(0, 20, 60);
  for (int i = 0; i < 3; ++i)
    c.people[i] = person(s.suspects[i].sex, s.suspects[i].ageLo, s.suspects[i].ageHi);
  return c;
}

// {S1}, {F2}, {V}, {P}, {T}, {he}... filled in. WHO: the suspect a line is about (-1: nobody).
inline std::string fill(const std::string& text, const Case& c, int who)
{
  static const Person kNobody;
  const Person& p = who >= 0 && who < 3 ? c.people[who] : kNobody;
  std::string out;
  for (size_t i = 0; i < text.size(); ++i)
  {
    const size_t end = text[i] == '{' ? text.find('}', i) : std::string::npos;
    if (end == std::string::npos)
    {
      out += text[i];
      continue;
    }
    const std::string k = text.substr(i + 1, end - i - 1);
    i = end;
    if (k == "V") out += c.victim.name();
    else if (k == "VF") out += c.victim.first;
    else if (k == "P") out += kPlaces[c.place].name;
    else if (k == "T")
    {
      out += c.time;
      if (i + 1 < text.size() && text[i + 1] == '.')
        ++i; // ("p.m." ends the sentence too)
    }
    else if (k.size() == 2 && (k[0] == 'S' || k[0] == 'F') && k[1] >= '1' && k[1] <= '3')
      out += k[0] == 'S' ? c.people[k[1] - '1'].name() : c.people[k[1] - '1'].first;
    else if (k == "he") out += p.woman ? "she" : "he";
    else if (k == "him") out += p.woman ? "her" : "him";
    else if (k == "his") out += p.woman ? "her" : "his";
    else if (k == "He") out += p.woman ? "She" : "He";
    else if (k == "His") out += p.woman ? "Her" : "His";
    else if (k == "vhe") out += c.victim.woman ? "she" : "he";
    else if (k == "vhim") out += c.victim.woman ? "her" : "him";
    else if (k == "vhis") out += c.victim.woman ? "her" : "his";
    else if (k == "vHe") out += c.victim.woman ? "She" : "He";
    else out += "{" + k + "}"; // (the tests look for these)
  }
  return out;
}

// ---- What there is to find out ----
// A fact's number says what it is; the suspect it's about is added to it.
enum Fact
{
  kBrief = 0,
  kScene = 1,
  kTraceNew = 2, // left that night (in a planted case: put there)
  kTraceOld = 3,
  kVictim = 4,
  kWitness = 5,
  kLabNew = 6,
  kLabOld = 7,
  kTip = 8,
  kLook = 10,
  kWhere = 20,
  kKnows = 30,
  kMotive = 40,
  kMotiveSays = 50,
  kCheck = 60,
  kAlibiSays = 70,
  kSearch = 80,
  kTraceSays = 90,
  kConfess = 100,
  kFactEnd = 110
};
inline int aboutOf(int fact) { return fact >= kLook ? fact % 10 : -1; }
inline int kindOf(int fact) { return fact >= kLook ? fact - fact % 10 : fact; }
inline bool valid(int fact) { return fact >= 0 && fact <= kTip ? true : fact >= kLook && fact < kFactEnd && fact % 10 < 3; }

// Whose thing lies at the scene, by what it is.
inline int traceNewOf(const Case& c) { return c.shape == Shape::Planted ? c.other : c.culprit; }
inline int traceOldOf(const Case& c) { return c.shape == Shape::Planted ? c.third : c.other; }
inline bool hasTrait(const Case& c, int i) { return i == c.culprit || i == c.third; }

inline std::string capital(std::string s)
{
  if (!s.empty())
    s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
  return s;
}

// On the board: a few words, and what it says in full.
inline std::string titleOf(const Case& c, int fact)
{
  const int i = aboutOf(fact);
  const std::string first = i >= 0 ? c.people[i].first : "";
  switch (kindOf(fact))
  {
  case kBrief: return "What happened";
  case kScene: return c.s().sceneThing;
  case kTraceNew: return capital(c.s().suspects[traceNewOf(c)].trace);
  case kTraceOld: return capital(c.s().suspects[traceOldOf(c)].trace);
  case kVictim: return "What " + c.speaker.first + " says";
  case kWitness: return "What the witness says";
  case kLabNew: return "Lab: " + std::string(c.s().suspects[traceNewOf(c)].trace);
  case kLabOld: return "Lab: " + std::string(c.s().suspects[traceOldOf(c)].trace);
  case kTip: return "An anonymous call";
  case kLook: return first + ", up close";
  case kWhere: return first + " says where";
  case kKnows: return first + " says how";
  case kMotive: return first + "'s reason";
  case kMotiveSays: return first + " explains";
  case kCheck: return "Where " + first + " was";
  case kAlibiSays: return first + " comes clean";
  case kSearch: return first + "'s place";
  case kTraceSays: return first + " on the evidence";
  case kConfess: return first + " confesses";
  }
  return "";
}

// The words of somebody with the habit of saying something have it in them.
inline std::string talks(const Case& c, int i, std::string line)
{
  const Trait& t = kTraits[c.trait];
  if (!*t.talk || !hasTrait(c, i))
    return line;
  const size_t dot = line.find_first_of(".?!");
  if (dot == std::string::npos || line[dot] == '?')
    return line + " " + char(std::toupper(static_cast<unsigned char>(*t.talk))) + (t.talk + 1) + ".";
  return line.substr(0, dot) + ", " + t.talk + line.substr(dot);
}

inline std::string textOf(const Case& c, int fact)
{
  const Story& s = c.s();
  const int i = aboutOf(fact);
  const Suspect* p = i >= 0 ? &s.suspects[i] : nullptr;
  const Trait& t = kTraits[c.trait];
  auto line = [&](const std::string& text, int who) { return fill(text, c, who); };
  switch (kindOf(fact))
  {
  case kBrief: return line(s.brief[0], 0) + " " + line(s.brief[1], 0) + " " + line(s.brief[2], 0);
  case kScene: return line(s.sceneClue, 0);
  case kTraceNew: return "At the scene: " + std::string(s.suspects[traceNewOf(c)].trace) + ". The lab can say how long it's been there.";
  case kTraceOld: return "At the scene: " + std::string(s.suspects[traceOldOf(c)].trace) + ". The lab can say how long it's been there.";
  case kVictim: return line(s.victimSays, 0);
  case kWitness: return line(s.witnessSays, 0) + " " + t.heard;
  case kLabNew:
    return c.shape == Shape::Planted
               ? "It was put there that night, and it's been wiped. Not one print on it. Who wipes their own things and then loses them? Somebody wants us to look at " +
                     c.people[c.other].first + "."
               : "It was dropped that night. There's nothing on top of it, and there are fresh prints on it: " + c.people[c.culprit].name() + "'s.";
  case kLabOld: return "It's been there for days. There's dust on it, and it has been stepped on more than once. It has nothing to do with that night.";
  case kTip:
  {
    const int who = roll(c.seed, 6, 10) < 6 ? c.culprit : c.other;
    return "Somebody who wouldn't give a name: \"Ask " + c.people[who].first + " where they were.\" A tip isn't evidence.";
  }
  case kLook:
    if (*t.look)
      return hasTrait(c, i) ? line(t.look, i) : line("Nothing like what the witness told you about. You're sure of it.", i);
    return "Nothing you can see. The witness noticed how they talk: listen for it.";
  case kWhere:
  {
    std::string w = line(p->where, i);
    if (c.shape == Shape::Covered && i == c.third)
      w += " And " + c.people[c.culprit].first + " was with me the whole time.";
    return talks(c, i, w);
  }
  case kKnows: return talks(c, i, line(p->knows, i));
  case kMotive: return line(p->motive, i);
  case kMotiveSays: return (i == c.culprit ? "So you've been digging. That's got nothing to do with it." : line(p->motiveSays, i));
  case kCheck:
    if (i != c.culprit)
      return line(p->alibi, i) + (c.shape == Shape::Covered && i == c.third ? " " + c.people[c.culprit].first + " wasn't there." : "");
    return line("Nothing backs up what {he} told you. {His} phone was switched off that night, twenty minutes before {T}, and on again an hour later.", i);
  case kAlibiSays:
    return line(p->alibiSays, i) +
           (c.shape == Shape::Covered && i == c.third ? " And " + c.people[c.culprit].first + " wasn't with me. " + (c.people[c.culprit].woman ? "She" : "He") + " asked me to say that." : "");
  case kSearch: return i == c.culprit ? line(s.lootFound, i) : line("You've been through everything. There's nothing here, and {F" + std::string(1, char('1' + i)) + "} watched you do it.", i);
  case kTraceSays:
    if (i == c.culprit)
      return talks(c, i, c.shape == Shape::Planted ? "That's not mine. That's obviously somebody else's, isn't it?" : "Never seen it before.");
    return talks(c, i, "That could be mine. I've lost one like it. I'm around there all the time.");
  case kConfess: return line(p->confess, i);
  }
  return "";
}

// ---- What you know, and what it's worth ----
struct Known
{
  std::vector<int> facts;
  bool has(int f) const
  {
    for (int x : facts)
      if (x == f)
        return true;
    return false;
  }
  bool add(int f)
  {
    if (!valid(f) || has(f))
      return false;
    facts.push_back(f);
    return true;
  }
};

inline bool cleared(const Case& c, const Known& k, int i) { return i != c.culprit && k.has(kCheck + i); }
// It can only be told from how they talk once you've heard them.
inline bool traitSeen(const Case& c, const Known& k, int i)
{
  return k.has(kWitness) && (*kTraits[c.trait].look ? k.has(kLook + i) : k.has(kWhere + i) || k.has(kKnows + i));
}

// How much points at somebody. What's worth nothing alone: a reason, a tip.
inline int points(const Case& c, const Known& k, int i)
{
  if (cleared(c, k, i))
    return -9;
  int n = 0;
  if (k.has(kTraceNew))
  {
    const bool planted = c.shape == Shape::Planted;
    if (traceNewOf(c) == i)
      n += !k.has(kLabNew) ? 1 : planted ? 0 : 3;
    else if (planted && k.has(kLabNew) && i == c.culprit && k.has(kTraceSays + i))
      n += 1; // (they knew at once that it was somebody else's)
  }
  if (k.has(kTraceOld) && traceOldOf(c) == i && !k.has(kLabOld))
    n += 1;
  if (traitSeen(c, k, i))
    n += hasTrait(c, i) ? 1 : -1;
  if (k.has(kCheck + i))
    n += 2; // (nothing backs up their story)
  if (c.shape == Shape::Covered && i == c.culprit && k.has(kAlibiSays + c.third))
    n += 1;
  if (k.has(kSearch + i) && i == c.culprit)
    n += 3;
  if (k.has(kConfess + i))
    n += 3;
  return n;
}

// For a judge: a reason, and two things that point at them. After a search that found nothing they want more.
inline bool judgeSigns(const Case& c, const Known& k, int i, int wrongBefore) { return k.has(kMotive + i) && !k.has(kSearch + i) && points(c, k, i) >= 2 + wrongBefore; }
inline std::string judgeWants(const Case& c, const Known& k, int i, int wrongBefore)
{
  if (cleared(c, k, i))
    return "They were somewhere else. No judge will sign that.";
  if (!k.has(kMotive + i))
    return "The judge wants to know why they'd do it. Look into them first.";
  return points(c, k, i) < 2 + wrongBefore ? "The judge wants more than that. Find something else that points at them." : "";
}

// How your case against somebody looks, in words.
inline const char* strength(int points)
{
  return points <= -9 ? "It wasn't them" : points <= 0 ? "Nothing yet" : points == 1 ? "A hunch" : points <= 3 ? "Looks bad for them" : points <= 5 ? "Strong" : "It'll hold up in court";
}

enum class Verdict
{
  Solid,   // it stands
  Plea,    // the right one, for less
  Thin,    // the right one, and not enough: they walk
  Innocent // not them
};
inline Verdict judge(const Case& c, const Known& k, int arrested)
{
  if (arrested != c.culprit)
    return Verdict::Innocent;
  const int n = points(c, k, arrested);
  return n >= 5 ? Verdict::Solid : n >= 3 ? Verdict::Plea : Verdict::Thin;
}

// Shown something, somebody gives a little. What counts: what really is against them, each thing once.
inline bool presses(const Case& c, const Known& k, int i, int fact)
{
  if (i != c.culprit)
    return false;
  switch (kindOf(fact))
  {
  case kTraceNew: return c.shape != Shape::Planted;
  case kLabNew: return true;
  case kWitness: return traitSeen(c, k, i);
  case kCheck: return aboutOf(fact) == i;
  case kSearch: return aboutOf(fact) == i;
  case kMotive: return aboutOf(fact) == i;
  case kScene: return true;
  case kAlibiSays: return c.shape == Shape::Covered && aboutOf(fact) == c.third;
  }
  return false;
}
inline int nerve(const Case& c) { return 3 + roll(c.seed, 7, 3); } // that many, and they tell you

// What an innocent says when you show them something, as a fact ("": just an answer).
inline int answerTo(const Case& c, int i, int fact)
{
  switch (kindOf(fact))
  {
  case kMotive: return aboutOf(fact) == i ? kMotiveSays + i : -1;
  case kCheck: return aboutOf(fact) == i && i != c.culprit ? kAlibiSays + i : -1;
  case kTraceNew:
  case kLabNew: return traceNewOf(c) == i || i == c.culprit ? kTraceSays + i : -1;
  case kTraceOld:
  case kLabOld: return traceOldOf(c) == i ? kTraceSays + i : -1;
  }
  return -1;
}

// What happens when you come for the one who did it, and what an innocent one may do with something to hide.
enum class Reaction
{
  Quiet,
  Runs,
  Drives,
  Fights
};
inline Reaction reaction(const Case& c, int i)
{
  const int r = roll(c.seed, 20 + i, 100);
  if (i != c.culprit)
    return r < 18 ? Reaction::Runs : Reaction::Quiet;
  const std::string charge = c.s().charge;
  const bool violent = c.s().away || charge.find("rm") != std::string::npos || charge.find("urder") != std::string::npos;
  return r < 40 ? Reaction::Quiet : r < 68 ? Reaction::Runs : r < 88 ? Reaction::Drives : violent ? Reaction::Fights : Reaction::Runs;
}

// A story you haven't had lately. LATELY: the last ones, oldest first.
inline int next(const std::vector<int>& lately, uint64_t seed)
{
  std::vector<int> free;
  const size_t keep = size_t(kStoryCount) * 2 / 3, from = lately.size() > keep ? lately.size() - keep : 0;
  for (int i = 0; i < kStoryCount; ++i)
  {
    bool had = false;
    for (size_t j = from; j < lately.size(); ++j)
      had = had || lately[j] == i;
    if (!had)
      free.push_back(i);
  }
  return free[size_t(roll(seed, 8, int(free.size())))];
}
} // namespace casefile
