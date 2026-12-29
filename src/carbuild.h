#pragma once

// Your own patrol car, part by part: which pieces a car can have (car_parts.inc), which it has, and its part list with some
// of them put on or taken off. No game calls here, so it can be tested outside the game.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace carbuild
{
// The kinds of pieces, in the order of car_parts.inc's numbers.
enum Kind
{
  Bar,       // on the roof
  BarLights, // the two lights that go with it
  Push,      // the push bar
  Visor,     // behind the windscreen and in the rear window
  Grille,
  Front,     // lights in the front bumper
  Rear,      // lights in the rear bumper
  Sides,     // lights in the skirts
  Body,      // lights on the body
  Spot,
  Readers,   // plate readers
  Aerials,
  kKinds
};

struct Part
{
  const char* model;
  int kind;
  const char* name;
  uint32_t put[2];  // what it puts on (a light and the part that makes room for it)
  uint32_t also[2]; // others that count as the same
};
struct Clash
{
  const char* model;
  int kind;
  uint32_t part;
};
struct Bringer
{
  const char* model;
  uint32_t part;
};

// Your picks: for each kind the part's own number, 0 for none of it, or kAsBuilt.
constexpr uint32_t kAsBuilt = 0xFFFFFFFFu;
struct Setup
{
  uint32_t pick[kKinds];
  Setup() { std::fill(std::begin(pick), std::end(pick), kAsBuilt); }
  bool own() const { return std::any_of(std::begin(pick), std::end(pick), [](uint32_t p) { return p != kAsBuilt; }); }
};

using Parts = std::vector<uint32_t>;
inline bool in(const Parts& l, uint32_t p) { return p && std::find(l.begin(), l.end(), p) != l.end(); }
inline void drop(Parts* l, uint32_t p) { l->erase(std::remove(l->begin(), l->end(), p), l->end()); }

struct Table
{
  const Part* parts;
  int count;
  const Clash* clashes;
  int clashCount;
  const Bringer* bringers; // of the window lights
  int bringerCount;
  uint32_t noBarLights, barLights; // the light set with nothing for a roof bar, and one that has it

  std::vector<const Part*> of(const std::string& model, int kind) const
  {
    std::vector<const Part*> out;
    for (int i = 0; i < count; ++i)
      if (parts[i].kind == kind && model == parts[i].model)
        out.push_back(&parts[i]);
    return out;
  }
  bool knows(const std::string& model) const
  {
    return std::any_of(parts, parts + count, [&](const Part& p) { return model == p.model; });
  }
};

// What a car built from LIST has of a kind (0: nothing). A police interior brings the window lights, listed or not.
inline uint32_t has(const Table& t, const std::string& model, int kind, const Parts& list)
{
  const std::vector<const Part*> all = t.of(model, kind);
  if (kind == Visor)
    for (int i = 0; i < t.bringerCount; ++i)
      if (model == t.bringers[i].model && in(list, t.bringers[i].part))
        return all.empty() ? 0u : all.front()->put[0];
  for (const Part* p : all)
    if (in(list, p->put[0]) || in(list, p->put[1]) || in(list, p->also[0]) || in(list, p->also[1]))
      return p->put[0];
  return 0;
}

inline uint32_t now(const Table& t, const std::string& model, int kind, const Parts& built, const Setup& s)
{
  if (kind == BarLights && now(t, model, Bar, built, s) == 0)
    return 0; // (they hang under the bar)
  return s.pick[kind] == kAsBuilt ? has(t, model, kind, built) : s.pick[kind];
}

// The list with your picks in it. NEVER gets what has to come off and stay off (the game puts some lights on by itself with
// another part). LIGHTS: the agency's own light set, for a car that gets a roof bar (0: not known).
inline Parts apply(const Table& t, const std::string& model, const Parts& built, const Setup& s, uint32_t lights, Parts* never)
{
  Parts out = built;
  never->clear();
  auto off = [&](uint32_t p) {
    if (!p)
      return;
    drop(&out, p);
    if (!in(*never, p))
      never->push_back(p);
  };
  for (int k = 0; k < kKinds; ++k)
  {
    const uint32_t want = now(t, model, k, built, s);
    if (s.pick[k] == kAsBuilt && !(k == BarLights && want != has(t, model, k, built)))
      continue;
    const Part* on = nullptr;
    for (const Part* p : t.of(model, k))
    {
      for (uint32_t x : {p->put[0], p->put[1], p->also[0], p->also[1]})
        off(x);
      if (want && p->put[0] == want)
        on = p;
    }
    if (!on)
      continue;
    for (int i = 0; i < t.clashCount; ++i)
      if (t.clashes[i].kind == k && model == t.clashes[i].model)
        off(t.clashes[i].part);
    for (uint32_t x : on->put)
      if (x)
        out.push_back(x), drop(never, x);
  }
  // A roof bar only flashes with a light set that knows it.
  if (s.own() && now(t, model, Bar, built, s) != 0)
    for (uint32_t& p : out)
      if (p == t.noBarLights)
      {
        off(t.noBarLights);
        out.push_back(lights && lights != t.noBarLights ? lights : t.barLights);
        break;
      }
  return out;
}

// Everything that should be on the car with these picks, the lights the game puts on by itself included: those that come with
// a police interior, and with the part that makes room for them.
inline Parts whole(const Table& t, const std::string& model, const Parts& built, const Setup& s, uint32_t lights, Parts* never)
{
  Parts out = apply(t, model, built, s, lights, never);
  auto add = [&](uint32_t p) {
    if (p && !in(out, p) && !in(*never, p))
      out.push_back(p);
  };
  for (int k = 0; k < kKinds; ++k)
    for (const Part* p : t.of(model, k))
      if ((k == Visor && now(t, model, Visor, built, s) != 0) || (p->put[1] && (in(out, p->put[0]) || in(out, p->also[0]) || in(out, p->also[1]))))
        add(k == Visor ? p->put[0] : p->put[1]);
  // A list can have two parts that shut each other out (the Bison's bumper and its push bar): with the piece on, the other
  // one isn't, and it's back when the piece comes off.
  for (int i = 0; i < t.clashCount; ++i)
    if (model == t.clashes[i].model && now(t, model, t.clashes[i].kind, built, s) != 0)
      drop(&out, t.clashes[i].part);
  return out;
}

// What goes on and what comes off a finished car to get from one set of picks to another.
struct Change
{
  Parts on, off, all; // ALL: everything that's on it then
  Parts never;
};
inline Change between(const Table& t, const std::string& model, const Parts& built, const Setup& from, const Setup& to,
                      uint32_t lights)
{
  Change c;
  Parts before;
  const Parts was = whole(t, model, built, from, lights, &before);
  c.all = whole(t, model, built, to, lights, &c.never);
  for (uint32_t p : c.all)
    if (!in(was, p) && !in(c.on, p))
      c.on.push_back(p);
  for (uint32_t p : was)
    if (!in(c.all, p) && !in(c.off, p))
      c.off.push_back(p);
  return c;
}

// NEXT asked for while the last change was still going on: what's left of it, and the new one.
inline void then(Change* c, const Change& next)
{
  Parts on = next.on, off = next.off;
  for (uint32_t p : c->on)
    if (in(next.all, p) && !in(on, p))
      on.push_back(p);
  for (uint32_t p : c->off)
    if (!in(next.all, p) && !in(off, p))
      off.push_back(p);
  *c = next;
  c->on.swap(on), c->off.swap(off);
}

// The kind a part belongs to (-1: none).
inline int kindOf(const Table& t, const std::string& model, uint32_t part)
{
  for (int i = 0; i < t.count; ++i)
    if (model == t.parts[i].model)
      for (uint32_t x : {t.parts[i].put[0], t.parts[i].put[1], t.parts[i].also[0], t.parts[i].also[1]})
        if (x && x == part)
          return t.parts[i].kind;
  return -1;
}

// One step through a kind's choices: none, then each of them.
inline void step(const Table& t, const std::string& model, int kind, const Parts& built, Setup* s, int by)
{
  const std::vector<const Part*> all = t.of(model, kind);
  if (all.empty() || by == 0)
    return;
  const uint32_t cur = now(t, model, kind, built, *s);
  int at = 0;
  for (int i = 0; i < int(all.size()); ++i)
    if (all[size_t(i)]->put[0] == cur)
      at = i + 1;
  const int n = int(all.size()) + 1;
  at = ((at + by) % n + n) % n;
  const uint32_t want = at ? all[size_t(at - 1)]->put[0] : 0u;
  s->pick[kind] = want == has(t, model, kind, built) ? kAsBuilt : want;
}

// "2:96959320,9:0" and back. What this version doesn't know is left out.
inline std::string text(const Setup& s)
{
  std::string out;
  for (int k = 0; k < kKinds; ++k)
    if (s.pick[k] != kAsBuilt)
    {
      char b[24];
      std::snprintf(b, sizeof b, "%s%d:%X", out.empty() ? "" : ",", k, unsigned(s.pick[k]));
      out += b;
    }
  return out;
}

inline Setup read(const Table& t, const std::string& model, const std::string& from)
{
  Setup s;
  for (size_t at = 0; at < from.size();)
  {
    size_t end = from.find(',', at);
    if (end == std::string::npos)
      end = from.size();
    const std::string one = from.substr(at, end - at);
    at = end + 1;
    const size_t colon = one.find(':');
    if (colon == std::string::npos || colon == 0)
      continue;
    char* stop = nullptr;
    const long k = std::strtol(one.c_str(), &stop, 10);
    if (stop != one.c_str() + colon || k < 0 || k >= kKinds)
      continue;
    const unsigned long p = std::strtoul(one.c_str() + colon + 1, &stop, 16);
    if (stop == one.c_str() + colon + 1 || *stop)
      continue;
    const std::vector<const Part*> all = t.of(model, int(k));
    if (!all.empty() && (p == 0 || std::any_of(all.begin(), all.end(), [&](const Part* x) { return x->put[0] == uint32_t(p); })))
      s.pick[k] = uint32_t(p);
  }
  return s;
}
} // namespace carbuild
