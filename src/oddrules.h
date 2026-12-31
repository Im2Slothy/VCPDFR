#pragma once

// The odd calls: how a scene is written down (situations/*.txt, HOWTO.txt there) and how one is played, step by step. No game
// calls: the tests play every scene to its end, thousands of times (odd.cpp puts it in the street).

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace oddrules
{
inline uint64_t mix(uint64_t x)
{
  x ^= x >> 30, x *= 0xBF58476D1CE4E5B9ull;
  x ^= x >> 27, x *= 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
inline int roll(uint64_t seed, int salt, int n) { return n <= 0 ? 0 : int(mix(seed + 0x9E3779B97F4A7C15ull * uint64_t(salt + 1)) % uint64_t(n)); }

// Where a scene can be: the same order as SpotKind in spots.inc, then the named places (places.inc), then any street.
const char* const kSpotNames[] = {"porch", "lawn", "yard", "trailer", "tub", "dog", "camp", "graves", "beach", "dock", "farm", "golf", "busstop", "dumpster", "vending", "phone",
                                  "site", "court", "tents", "statue", "lookout", "bench", "store", "gas", "bar", "food", "bank", "street"};
constexpr int kSpotCount = int(sizeof(kSpotNames) / sizeof(kSpotNames[0])), kFirstNamed = 22, kStreet = kSpotCount - 1;
inline int spotOf(const std::string& s)
{
  for (int i = 0; i < kSpotCount; ++i)
    if (s == kSpotNames[i])
      return i;
  return -1;
}

const char* const kTopics[] = {"home", "neighbors", "animals", "parties", "strange", "beach", "country", "town", "crimes", "storm"};
inline const char* topicName(int t)
{
  static const char* const k[] = {"Trouble at home", "Neighbors", "Animals", "Parties and noise", "Strange ones", "Beach and water", "Out in the country", "Around town", "Crimes, more or less", "Hurricane"};
  return k[t < 0 || t > 9 ? 7 : t];
}
constexpr int kTopicCount = 10;

struct Need // {flag} or {!flag}
{
  std::string flag;
  bool want = true;
};
struct Line
{
  enum Kind
  {
    Say,    // WHO: text
    Note,   // ~ text
    Do,     // ! args
    Choice, // ? who text > to
    Go,     // > to
    End     // @good title | text
  };
  Kind kind = Say;
  int number = 0; // in its file
  std::vector<Need> needs;
  std::string who, text, to;
  std::vector<std::string> args;
  bool again = false, byHand = false; // ?+ (stays), [with your hands]
};
struct Beat
{
  std::string id;
  std::vector<Line> lines;
};
struct Role
{
  char kind = 'p'; // person, animal, thing, car
  std::string id, look, first, last, pose, with, crime;
  bool woman = false, hidden = false, armed = false, caller = false, fixed = false;
  float x = 0.f, y = 2.f, up = 0.f, face = 1e9f; // to its right, ahead of it; degrees (1e9: toward you)
  float bac = -1.f;
  int mood = -1;
  std::string name() const { return last.empty() ? first : first + " " + last; }
};
struct Roll // one of these is so, this time
{
  std::vector<std::string> flags;
};
struct Scene
{
  std::string id, title, when = "any"; // any, day, night, early
  std::vector<std::string> calls;      // what dispatch says
  std::vector<int> at;
  int code = 2, weight = 6, topic = 7;
  int storm = 0; // only in a hurricane: 1 on its way, 2 overhead, 3 just gone (stormrules.h)
  std::vector<Need> after; // what you remember from other scenes
  std::vector<Roll> rolls;
  std::vector<Role> cast;
  std::vector<Beat> beats;

  int beat(const std::string& b) const
  {
    for (size_t i = 0; i < beats.size(); ++i)
      if (beats[i].id == b)
        return int(i);
    return -1;
  }
  const Role* role(const std::string& r) const
  {
    for (const Role& c : cast)
      if (c.id == r)
        return &c;
    return nullptr;
  }
  std::vector<std::string> endings() const // their titles, in the order they're written
  {
    std::vector<std::string> out;
    for (const Beat& b : beats)
      for (const Line& l : b.lines)
        if (l.kind == Line::End && std::find(out.begin(), out.end(), l.who) == out.end())
          out.push_back(l.who);
    return out;
  }
};

// ---- Reading ----
inline std::string trim(const std::string& s)
{
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
    ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
    --b;
  return s.substr(a, b - a);
}
inline std::vector<std::string> split(const std::string& s, char by)
{
  std::vector<std::string> out;
  std::string cell;
  std::istringstream in(s);
  while (std::getline(in, cell, by))
    if (cell = trim(cell); !cell.empty())
      out.push_back(cell);
  return out;
}
inline std::vector<std::string> words(const std::string& s) // "Two words" in quotes are one
{
  std::vector<std::string> out;
  std::string w;
  bool quoted = false, any = false;
  for (char c : s)
  {
    if (c == '"')
      quoted = !quoted, any = true;
    else if (!quoted && std::isspace(static_cast<unsigned char>(c)))
    {
      if (any)
        out.push_back(w);
      w.clear(), any = false;
    }
    else
      w += c, any = true;
  }
  if (any)
    out.push_back(w);
  return out;
}
inline std::vector<Need> needs(const std::string& s)
{
  std::vector<Need> out;
  for (std::string f : split(s, ','))
  {
    Need n;
    if (f[0] == '!')
      n.want = false, f = trim(f.substr(1));
    n.flag = f;
    out.push_back(n);
  }
  return out;
}
inline bool number(const std::string& s, float* out)
{
  char* end = nullptr;
  *out = std::strtof(s.c_str(), &end);
  return !s.empty() && end == s.c_str() + s.size();
}

// The commands a scene can give, and how many words each takes at least.
struct Verb
{
  const char* name;
  int words;    // after it
  bool who;     // the first of them is somebody in the scene
  bool trigger; // "> beat" goes with it: what happens then
};
const Verb kVerbs[] = {
    {"pose", 2, true, false}, {"go", 3, true, false}, {"to", 2, true, false}, {"follow", 1, true, false}, {"stay", 1, true, false}, {"leave", 1, true, false},
    {"run", 1, true, false}, {"chase", 2, true, true}, {"fight", 2, true, true}, {"attack", 2, true, false}, {"cower", 1, true, false}, {"hands", 1, true, false},
    {"face", 2, true, false}, {"show", 1, true, false}, {"hide", 1, true, false}, {"arrest", 2, true, false}, {"ticket", 2, true, false}, {"warn", 1, true, false},
    {"carry", 1, true, false}, {"drop", 1, true, false}, {"catch", 1, true, true}, {"find", 1, true, true}, {"lead", 2, true, true}, {"near", 2, true, true},
    {"wait", 1, false, true}, {"steady", 1, false, true}, {"chance", 1, false, true}, {"temper", 1, false, true}, {"sound", 2, true, false}, {"cuffs", 2, true, false},
    {"ems", 0, false, false}, {"backup", 0, false, false}, {"radio", 1, false, false}, {"me", 1, false, false}, {"set", 1, false, false},
    {"unset", 1, false, false}, {"remember", 1, false, false}, {"forget", 1, false, false}, {"board", 2, true, false}, {"drive", 1, true, false}, {"arm", 1, true, false},
    {"pause", 1, false, false}, {"wander", 1, true, false},
};
inline const Verb* verb(const std::string& name)
{
  for (const Verb& v : kVerbs)
    if (name == v.name)
      return &v;
  return nullptr;
}
const char* const kSounds[] = {"bass", "chirp", "alarm", "blower", "crow", "bark", "bell", "horn", "drums", "off"};

// Reads scenes. What's wrong with it goes in ERRORS, "file:line: what"; a scene with something wrong is left out.
inline std::vector<Scene> read(const std::string& text, const std::string& file, std::vector<std::string>* errors)
{
  std::vector<Scene> out;
  Scene s;
  bool open = false;
  size_t wrong = 0;
  int n = 0;
  auto bad = [&](int line, const std::string& what) { errors->push_back(file + ":" + std::to_string(line) + ": " + what), ++wrong; };
  auto done = [&] {
    if (!open)
      return;
    if (s.at.empty())
      bad(n, s.id + ": no place (at ...)");
    if (s.calls.empty())
      bad(n, s.id + ": dispatch has nothing to say (call ...)");
    if (s.beat("start") < 0)
      bad(n, s.id + ": no beat called start");
    if (s.cast.empty())
      bad(n, s.id + ": nobody in it");
    std::set<std::string> known; // flags somebody sets
    for (const Roll& r : s.rolls)
      known.insert(r.flags.begin(), r.flags.end());
    for (const Need& a : s.after)
      known.insert(a.flag);
    for (const Beat& b : s.beats)
      for (const Line& l : b.lines)
        if (l.kind == Line::Do && (l.args[0] == "set" || l.args[0] == "remember"))
          known.insert(l.args[1]);
    for (const Beat& b : s.beats)
      for (const Line& l : b.lines)
      {
        for (const Need& w : l.needs)
          if (!known.count(w.flag))
            bad(l.number, "nothing ever sets {" + w.flag + "}");
        if (!l.to.empty() && s.beat(l.to) < 0)
          bad(l.number, "no beat called " + l.to);
        if ((l.kind == Line::Say || l.kind == Line::Choice) && l.who != "me" && l.who != "car" && !s.role(l.who))
          bad(l.number, "nobody called " + l.who);
        if (l.kind == Line::Do)
          if (const Verb* v = verb(l.args[0]); v->who && !s.role(l.args[1]))
            bad(l.number, "nobody called " + l.args[1]);
        if (l.kind == Line::Do && l.args[0] == "attack" && l.args.size() > 2 && !(s.role(l.args[2]) && s.role(l.args[2])->kind == 'p'))
          bad(l.number, "attack is for two people in the scene (against you: fight)");
      }
    for (const Role& r : s.cast)
      if (!r.with.empty() && !s.role(r.with))
        bad(n, r.id + " is with nobody called " + r.with);
    if (wrong == 0)
      out.push_back(s);
  };
  std::istringstream in(text);
  std::string raw;
  while (std::getline(in, raw))
  {
    ++n;
    std::string l = trim(raw);
    if (l.empty() || l[0] == '#')
      continue;
    if (l.rfind("==", 0) == 0)
    {
      done();
      s = Scene{}, open = true, wrong = 0;
      l = trim(l.substr(2));
      const size_t gap = l.find(' ');
      if (gap == std::string::npos)
      {
        bad(n, "a scene needs a name and a title");
        continue;
      }
      s.id = l.substr(0, gap), s.title = trim(l.substr(gap + 1));
      continue;
    }
    if (!open)
    {
      bad(n, "before the first scene (== name Title)");
      continue;
    }
    if (l.rfind("--", 0) == 0)
    {
      const std::string id = trim(l.substr(2));
      if (id.empty() || s.beat(id) >= 0)
        bad(n, id.empty() ? "a beat needs a name" : "two beats called " + id);
      s.beats.push_back({id, {}});
      continue;
    }
    if (s.beats.empty()) // what it is, and who's in it
    {
      const size_t gap = l.find(' ');
      const std::string key = l.substr(0, gap), rest = gap == std::string::npos ? "" : trim(l.substr(gap + 1));
      if (key == "call")
        s.calls.push_back(rest);
      else if (key == "at")
      {
        for (const std::string& w : words(rest))
          if (const int k = spotOf(w); k >= 0)
            s.at.push_back(k);
          else
            bad(n, "no kind of place called " + w);
      }
      else if (key == "when")
      {
        s.when = rest;
        if (rest != "any" && rest != "day" && rest != "night" && rest != "early")
          bad(n, "when is any, day, night or early");
      }
      else if (key == "topic")
      {
        s.topic = -1;
        for (int t = 0; t < kTopicCount; ++t)
          if (rest == kTopics[t])
            s.topic = t;
        if (s.topic < 0)
          bad(n, "no topic called " + rest);
      }
      else if (key == "code")
        s.code = std::atoi(rest.c_str()) == 3 ? 3 : 2;
      else if (key == "weight")
        s.weight = std::max(0, std::atoi(rest.c_str()));
      else if (key == "storm")
      {
        s.storm = rest == "watch" ? 1 : rest == "night" ? 2 : rest == "after" ? 3 : 0;
        if (!s.storm)
          bad(n, "storm is watch, night or after");
      }
      else if (key == "after")
        s.after = needs(rest);
      else if (key == "roll")
      {
        Roll r;
        r.flags = words(rest);
        if (r.flags.size() < 2)
          bad(n, "a roll needs two or more");
        s.rolls.push_back(r);
      }
      else if (key == "person" || key == "animal" || key == "thing" || key == "car")
      {
        Role r;
        r.kind = key[0];
        const std::vector<std::string> w = words(rest);
        size_t i = 0;
        if (w.size() < 3)
        {
          bad(n, key + " needs an id, a look and a name");
          continue;
        }
        r.id = w[i++];
        if (r.kind == 'p')
        {
          if (w[i] != "m" && w[i] != "f")
            bad(n, "a person is m or f");
          r.woman = w[i++] == "f";
        }
        if (w.size() < i + 2)
        {
          bad(n, key + " needs a look and a name");
          continue;
        }
        r.look = w[i++];
        r.first = w[i++];
        if (r.kind == 'p')
          if (const size_t sp = r.first.find(' '); sp != std::string::npos)
            r.last = r.first.substr(sp + 1), r.first.resize(sp);
        if (s.role(r.id))
          bad(n, "two called " + r.id);
        for (; i < w.size(); ++i)
        {
          auto next = [&](float* f) {
            if (i + 1 < w.size() && number(w[i + 1], f))
              ++i;
            else
              bad(n, "a number goes after " + w[i]);
          };
          auto text = [&](std::string* t) {
            if (i + 1 < w.size())
              *t = w[++i];
            else
              bad(n, "something goes after " + w[i]);
          };
          float f = 0;
          if (w[i] == "at")
          {
            if (i + 2 < w.size() && number(w[i + 1], &r.x) && number(w[i + 2], &r.y))
              i += 2;
            else
              bad(n, "at needs two numbers");
          }
          else if (w[i] == "face")
            next(&r.face);
          else if (w[i] == "up")
            next(&r.up);
          else if (w[i] == "bac")
            next(&r.bac);
          else if (w[i] == "mood")
            next(&f), r.mood = int(f);
          else if (w[i] == "pose")
            text(&r.pose);
          else if (w[i] == "with")
            text(&r.with);
          else if (w[i] == "crime")
            text(&r.crime);
          else if (w[i] == "hidden")
            r.hidden = true;
          else if (w[i] == "armed")
            r.armed = true;
          else if (w[i] == "caller")
            r.caller = true;
          else if (w[i] == "fixed")
            r.fixed = true;
          else
            bad(n, "don't know what " + w[i] + " is");
        }
        s.cast.push_back(r);
      }
      else
        bad(n, "don't know what " + key + " is");
      continue;
    }
    // A line of the scene itself.
    Line line;
    line.number = n;
    if (l[0] == '{')
    {
      const size_t end = l.find('}');
      if (end == std::string::npos)
      {
        bad(n, "no } after {");
        continue;
      }
      line.needs = needs(l.substr(1, end - 1));
      l = trim(l.substr(end + 1));
      if (l.empty())
      {
        bad(n, "nothing after the condition");
        continue;
      }
    }
    auto takeTo = [&] {
      const size_t gt = l.rfind(" > ");
      if (gt != std::string::npos)
        line.to = trim(l.substr(gt + 3)), l = trim(l.substr(0, gt));
    };
    if (l[0] == '~')
      line.kind = Line::Note, line.text = trim(l.substr(1));
    else if (l[0] == '>')
      line.kind = Line::Go, line.to = trim(l.substr(1));
    else if (l[0] == '@')
    {
      line.kind = Line::End;
      const size_t gap = l.find(' '), bar = l.find('|');
      line.to.clear();
      if (gap == std::string::npos || bar == std::string::npos || bar < gap)
      {
        bad(n, "an ending is @good Title | what became of it");
        continue;
      }
      line.args = {l.substr(1, gap - 1)};
      line.who = trim(l.substr(gap + 1, bar - gap - 1));
      line.text = trim(l.substr(bar + 1));
      if (line.args[0] != "good" && line.args[0] != "ok" && line.args[0] != "bad")
        bad(n, "an ending is good, ok or bad");
    }
    else if (l[0] == '?')
    {
      line.kind = Line::Choice;
      l = l.substr(1);
      if (!l.empty() && l[0] == '+')
        line.again = true, l = l.substr(1);
      l = trim(l);
      takeTo();
      const size_t gap = l.find(' ');
      if (gap == std::string::npos || line.to.empty())
      {
        bad(n, "a choice is ? WHO what you say > beat");
        continue;
      }
      line.who = l.substr(0, gap);
      line.text = trim(l.substr(gap + 1));
      if (line.text.size() > 2 && line.text[0] == '[' && line.text.back() == ']')
        line.byHand = true, line.text = line.text.substr(1, line.text.size() - 2);
    }
    else if (l[0] == '!')
    {
      line.kind = Line::Do;
      l = trim(l.substr(1));
      std::vector<std::string> after = split(l, '>'); // chase A "Theft" > caught > lost
      if (after.empty())
      {
        bad(n, "no command after !");
        continue;
      }
      line.args = words(after[0]);
      const Verb* v = verb(line.args[0]);
      if (!v)
      {
        bad(n, "no command called " + line.args[0]);
        continue;
      }
      if (int(line.args.size()) - 1 < v->words)
        bad(n, line.args[0] + " needs more");
      if (after.size() > 1)
      {
        if (!v->trigger)
          bad(n, line.args[0] + " leads nowhere");
        line.to = after[1];
      }
      if (after.size() > 2)
        line.who = after[2]; // the other way it can go
      const std::string& a = line.args[0];
      if ((a == "chase" || a == "fight" || a == "steady") && after.size() < 3)
        bad(n, a + " can go two ways: > one > other");
      if ((a == "catch" || a == "find" || a == "lead" || a == "near" || a == "wait" || a == "chance") && after.size() < 2)
        bad(n, a + " needs a beat to go to");
      if (a == "sound" && line.args.size() > 2 && std::find_if(std::begin(kSounds), std::end(kSounds), [&](const char* k) { return line.args[2] == k; }) == std::end(kSounds))
        bad(n, "no sound called " + line.args[2]);
    }
    else
    {
      const size_t colon = l.find(':');
      if (colon == std::string::npos || colon > 12 || l.substr(0, colon).find(' ') != std::string::npos)
      {
        bad(n, "don't know what this is: " + l.substr(0, 40));
        continue;
      }
      line.kind = Line::Say;
      line.who = l.substr(0, colon), line.text = trim(l.substr(colon + 1));
    }
    s.beats.back().lines.push_back(line);
  }
  done();
  return out;
}

// ---- Playing ----
struct Open // something you can say or do now
{
  int beat = 0, line = 0;
  const Line* l = nullptr;
};
struct Trigger // something that happens by itself, and where the story goes then
{
  std::string what, who; // "wait", "catch"...; about whom
  std::vector<std::string> args;
  int to = -1, other = -1;
};
struct Play
{
  const Scene* s = nullptr;
  int beat = 0, line = 0;
  bool idle = false, over = false; // IDLE: it's your turn
  const Line* ending = nullptr;
  std::set<std::string> flags;
  std::set<std::pair<int, int>> used;
  std::vector<Open> choices;
  std::vector<std::vector<Open>> before; // the choices those put away: they come back when these are used up
  std::vector<Trigger> triggers;
  int temper = -1, boil = -1; // 0 to 100, and what happens at 100
  uint64_t seed = 0;
  int rolls = 100;

  bool holds(const std::vector<Need>& n) const
  {
    for (const Need& a : n)
      if (flags.count(a.flag) != size_t(a.want ? 1 : 0))
        return false;
    return true;
  }
  std::vector<Open> offered() const
  {
    std::vector<Open> out;
    for (const Open& o : choices)
      if ((o.l->again || !used.count({o.beat, o.line})) && holds(o.l->needs))
        out.push_back(o);
    return out;
  }
  void go(int to) { beat = to, line = 0, idle = false; }
  void choose(const Open& o)
  {
    used.insert({o.beat, o.line});
    go(s->beat(o.l->to));
  }
  // A trigger went off (OTHER: the second way it could go). It's gone then.
  void fire(size_t i, bool other = false)
  {
    if (i >= triggers.size())
      return;
    const Trigger t = triggers[i];
    triggers.erase(triggers.begin() + std::ptrdiff_t(i));
    if (const int to = other ? t.other : t.to; to >= 0)
      go(to);
  }
  void heat(int by) // the tempers; at 100 it boils over
  {
    if (temper < 0 || over)
      return;
    temper = std::max(0, std::min(100, temper + by));
    if (temper >= 100 && boil >= 0)
    {
      const int to = boil;
      temper = -1, boil = -1;
      go(to);
    }
  }
  // The next line to act out: null when it's your turn, or over. What only changes the story is dealt with in here.
  const Line* next()
  {
    bool fresh = false;
    for (int guard = 0; guard < 4000; ++guard)
    {
      if (over)
        return nullptr;
      const std::vector<Line>& all = s->beats[size_t(beat)].lines;
      if (idle || line >= int(all.size()))
      {
        idle = true;
        while (!before.empty() && triggers.empty() && offered().empty())
        {
          choices.insert(choices.end(), before.back().begin(), before.back().end()); // (what you couldn't ask yet may come true)
          before.pop_back();
        }
        return nullptr;
      }
      const int at = line++;
      const Line& l = all[size_t(at)];
      if (l.kind == Line::Choice)
      {
        if (!fresh)
        {
          fresh = true;
          if (!choices.empty() && choices[0].beat != beat)
            before.push_back(choices);
          choices.clear();
          triggers.erase(std::remove_if(triggers.begin(), triggers.end(), [](const Trigger& t) { return t.what == "wait" || t.what == "near"; }), triggers.end());
          // (those written above the choices in this beat still count)
          for (int i = 0; i < at; ++i)
            if (const Line& up = all[size_t(i)]; up.kind == Line::Do && (up.args[0] == "wait" || up.args[0] == "near") && holds(up.needs))
              arm(up);
        }
        choices.push_back({beat, at, &l});
        continue;
      }
      if (!holds(l.needs))
        continue;
      if (l.kind == Line::Go)
      {
        go(s->beat(l.to));
        fresh = false;
        continue;
      }
      if (l.kind == Line::End)
      {
        ending = &l, over = true;
        return &l;
      }
      if (l.kind == Line::Do)
      {
        const std::string& a = l.args[0];
        if (a == "set" || a == "remember")
          flags.insert(l.args[1]);
        else if (a == "unset" || a == "forget")
          flags.erase(l.args[1]);
        else if (a == "chance")
        {
          if (roll(seed, ++rolls, 100) < std::atoi(l.args[1].c_str()))
          {
            go(s->beat(l.to));
            fresh = false;
          }
          continue;
        }
        else if (a == "temper")
        {
          const std::string& by = l.args[1];
          if (by == "off")
            temper = -1, boil = -1;
          else if (by[0] == '+' || by[0] == '-')
          {
            const int before = beat;
            heat(std::atoi(by.c_str()));
            if (beat != before)
              fresh = false;
          }
          else
            temper = std::atoi(by.c_str()), boil = l.to.empty() ? -1 : s->beat(l.to);
          continue;
        }
        else if (verb(a)->trigger)
          arm(l);
      }
      return &l;
    }
    over = true; // (a scene that goes round in circles)
    return nullptr;
  }
  void arm(const Line& l)
  {
    Trigger t;
    t.what = l.args[0], t.args = l.args;
    t.who = l.args.size() > 1 ? l.args[1] : "";
    t.to = s->beat(l.to), t.other = l.who.empty() ? -1 : s->beat(l.who);
    for (Trigger& was : triggers)
      if (was.what == t.what && (was.who == t.who || t.what == "wait"))
      {
        was = t;
        return;
      }
    triggers.push_back(t);
  }
};
inline Play begin(const Scene& s, uint64_t seed, const std::set<std::string>& remembered)
{
  Play p;
  p.s = &s, p.seed = seed;
  p.beat = s.beat("start");
  for (const Need& a : s.after)
    if (remembered.count(a.flag))
      p.flags.insert(a.flag);
  for (size_t i = 0; i < s.rolls.size(); ++i)
    p.flags.insert(s.rolls[i].flags[size_t(roll(seed, int(i), int(s.rolls[i].flags.size())))]);
  return p;
}

// ---- What you've seen, kept between games (oddcalls.txt) ----
struct Seen
{
  std::map<std::string, std::set<std::string>> ends; // of each scene: the endings you've had
  std::map<std::string, long long> last;             // when
  std::set<std::string> remembered;
};
inline std::string clean(std::string s)
{
  for (char& c : s)
    if (c == '|' || c == '\n' || c == '\r')
      c = ' ';
  return s;
}
inline std::string write(const Seen& v)
{
  std::string out;
  for (const auto& e : v.ends)
  {
    const auto at = v.last.find(e.first);
    out += "S|" + e.first + "|" + std::to_string(at == v.last.end() ? 0 : at->second);
    for (const std::string& t : e.second)
      out += "|" + clean(t);
    out += "\n";
  }
  for (const std::string& r : v.remembered)
    out += "R|" + clean(r) + "\n";
  return out;
}
inline Seen readSeen(const std::string& text)
{
  Seen v;
  std::istringstream in(text);
  std::string l;
  while (std::getline(in, l))
  {
    const std::vector<std::string> c = split(l, '|');
    if (c.size() >= 3 && c[0] == "S")
    {
      v.last[c[1]] = std::atoll(c[2].c_str());
      v.ends[c[1]].insert(c.begin() + 3, c.end());
    }
    else if (c.size() == 2 && c[0] == "R")
      v.remembered.insert(c[1]);
  }
  return v;
}
// Is it time for this one? Not one of the last few you had, not at the wrong hour.
inline bool hour(const std::string& when, int h)
{
  return when == "any" || (when == "day" && h >= 7 && h < 20) || (when == "night" && (h >= 20 || h < 5)) || (when == "early" && h >= 4 && h < 10);
}
inline bool remembers(const Scene& s, const Seen& v)
{
  for (const Need& a : s.after)
    if (v.remembered.count(a.flag) != size_t(a.want ? 1 : 0))
      return false;
  return true;
}
// Does it fit the weather? STORM: 0 none, else as in Scene::storm. Overhead, nobody has a barbecue.
inline bool weather(const Scene& s, int storm) { return s.storm == 0 ? storm != 2 : s.storm == storm; }
// Seen lately: more than half of the others have to come first.
inline bool lately(const Scene& s, const Seen& v, size_t all)
{
  const auto mine = v.last.find(s.id);
  if (mine == v.last.end())
    return false;
  size_t since = 0;
  for (const auto& o : v.last)
    since += o.second > mine->second ? 1 : 0;
  return since < all * 6 / 10;
}

inline int worth(const std::string& how) { return how == "good" ? 6 : how == "ok" ? 3 : 1; }

// ---- Holding something steady: a needle goes to and fro, you press while it's in the green ----
struct Steady
{
  double began = 0;
  int hits = 0, misses = 0, need = 3;
  float width = 0.26f; // of the green part
  float needle(double now) const
  {
    const double t = (now - began) * (0.55 + 0.14 * hits); // (faster each time)
    const double f = t - double((long long)(t));
    return float(f < 0.5 ? f * 2.0 : 2.0 - f * 2.0);
  }
  float green(uint64_t seed) const { return 0.12f + 0.5f * float(roll(seed, 700 + hits, 100)) / 100.f; } // where it starts
  bool press(double now, uint64_t seed)
  {
    const float at = needle(now), g = green(seed);
    const bool in = at >= g && at <= g + width;
    in ? ++hits : ++misses;
    return in;
  }
  bool won() const { return hits >= need; }
  bool lost() const { return misses >= 3; }
};
} // namespace oddrules
