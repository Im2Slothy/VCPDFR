// The VCPDFR SDK for C++17, on top of vcpdfr.h. One header, nothing to link for it. docs/SDK.md is the guide.
//
//   #include "natives.h"    // ViceHook's, for the game's own functions
//   #include "vcpdfr.hpp"
//   using namespace vcpdfr;
//
//   class BoatSeller : public Call
//   {
//     bool setup() override
//     {
//       Person man = suspect(2, 0);                                  // somebody local, 2 m from the spot
//       man.papers().name("Dale", "Pruitt").nervous().file();
//       after(20, [=] { if (chance(40)) man.chase("Ran from a boat sale"); });
//       return bool(man);
//     }
//     void arrived() override { radio::say("He's the one next to the trailer."); }
//   };
//
//   VCPDFR_PLUGIN("Boat seller", "1.0", "You", "Somebody sells boats that aren't theirs.")
//   {
//     add<BoatSeller>(CallCard("boats_seller", "Boat for sale", "It's the caller's own boat, in {district}."));
//     return true;
//   }
//
// Everything in here is safe with no VCPDFR around: it does nothing, or says no.
//
// Part of VCPDFR (GPL-3.0). This file may also be used under the MIT licence.
#pragma once

#include "vcpdfr.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace vcpdfr
{
inline const VcStation* station() { return vcStation(); }

namespace detail
{
inline HMODULE& me()
{
  static HMODULE m = nullptr;
  return m;
}
inline std::vector<std::function<void()>>& atStop()
{
  static std::vector<std::function<void()>> all;
  return all;
}
// A text from one of the desks' (buf, cap) functions.
template <class Ask>
std::string text(Ask ask)
{
  std::string s(128, '\0');
  int n = ask(&s[0], int(s.size()));
  if (n >= int(s.size()))
  {
    s.assign(size_t(n) + 1, '\0');
    n = ask(&s[0], int(s.size()));
  }
  s.resize(size_t(n > 0 ? n : 0));
  return s;
}
inline double seconds() { return double(GetTickCount64()) / 1000.0; }
// A value for the right of a row, or anything else that is written to a buffer.
inline int give(const std::string& s, char* buf, int cap)
{
  if (!buf || cap <= 0)
    return 0;
  const size_t n = s.size() < size_t(cap - 1) ? s.size() : size_t(cap - 1);
  memcpy(buf, s.data(), n);
  buf[n] = 0;
  return int(n);
}
} // namespace detail

inline HMODULE self() { return detail::me(); } // your plugin
inline bool chance(int percent)                // chance(35): 35 times in a hundred
{
  static std::mt19937 dice{std::random_device{}()};
  return int(dice() % 100) < percent;
}

// ---- People and cars ----
// Both turn into ViceHook's Ped and Vehicle by themselves: TASK::TASK_WANDER_STANDARD(man, 10.f, 0).
class Thing
{
protected:
  VcEntity e_{0, 0};

public:
  Thing() = default;
  Thing(VcEntity e) : e_(e) {}
  template <class E, class = std::enable_if_t<sizeof(E) == sizeof(VcEntity) && std::is_trivially_copyable<E>::value && !std::is_base_of<Thing, E>::value>>
  Thing(const E& e) { memcpy(&e_, &e, sizeof(e_)); }
  template <class E, class = std::enable_if_t<sizeof(E) == sizeof(VcEntity) && std::is_trivially_copyable<E>::value && !std::is_base_of<Thing, E>::value>>
  operator E() const
  {
    E out{};
    memcpy(&out, &e_, sizeof(e_));
    return out;
  }
  VcEntity raw() const { return e_; }
  explicit operator bool() const { return vcSomebody(e_) != 0; }
  bool operator==(const Thing& o) const { return e_.a == o.e_.a && e_.b == o.e_.b; }
  bool operator!=(const Thing& o) const { return !(*this == o); }

  void handBack() const { if (auto s = station()) s->city->handBack(e_); } // to the city: it wanders off
  void remove() const { if (auto s = station()) s->city->remove(e_); }     // gone, now
  void adopt() const { if (auto s = station()) s->city->adopt(self(), e_); } // made some other way: tidied up like the rest
};

// What running somebody shows. Say what you know, file() it; the rest is up to VCPDFR.
class Papers
{
  VcEntity who_;
  std::string first_, last_, warrant_;
  bool named_ = false, wanted_ = false;
  float alcohol_ = -1.f;
  int gun_ = -1, mood_ = -1, licence_ = -1;

public:
  explicit Papers(VcEntity who) : who_(who) {}
  Papers& name(std::string first, std::string last) { return first_ = std::move(first), last_ = std::move(last), named_ = true, *this; }
  Papers& warrant(std::string what) { return warrant_ = std::move(what), wanted_ = true, *this; }
  Papers& noWarrant() { return warrant(""); }
  Papers& alcohol(float bac) { return alcohol_ = bac, *this; }
  Papers& gun(bool yes = true) { return gun_ = yes, *this; }
  Papers& calm() { return mood_ = VC_CALM, *this; }
  Papers& nervous() { return mood_ = VC_NERVOUS, *this; }
  Papers& hostile() { return mood_ = VC_HOSTILE, *this; }
  Papers& licence(VcLicence l) { return licence_ = l, *this; }
  void file() const
  {
    const VcStation* s = station();
    if (!s)
      return;
    VcPapers p{};
    p.size = sizeof(p);
    p.first = named_ ? first_.c_str() : nullptr;
    p.last = named_ ? last_.c_str() : nullptr;
    p.warrant = wanted_ ? warrant_.c_str() : nullptr;
    p.alcohol = alcohol_, p.gun = gun_, p.mood = mood_, p.licence = licence_;
    s->people->setPapers(who_, &p);
  }
};

class Person : public Thing
{
public:
  using Thing::Thing;
  Person() = default;
  std::string name() const
  {
    const VcStation* s = station();
    return s ? detail::text([&](char* b, int n) { return s->people->name(e_, b, n); }) : std::string();
  }
  Papers papers() const { return Papers(e_); }
  bool stopped() const { auto s = station(); return s && s->people->stopped(e_); }
  bool inCuffs() const { auto s = station(); return s && s->people->inCuffs(e_); }
  bool suspect() const { auto s = station(); return s && s->people->suspect(e_); }
  bool chased() const { auto s = station(); return s && s->chase->chased(e_); }
  int evidence() const { auto s = station(); return s ? s->evidence->against(e_) : 0; } // bags against them

  void stop() const { if (auto s = station()) s->people->stop(e_); }
  void arrest() const { if (auto s = station()) s->people->arrest(e_); }
  void letGo(bool ticket = false) const { if (auto s = station()) s->people->letGo(e_, ticket); }
  void treatAsSuspect(bool yes = true) const { if (auto s = station()) s->people->treatAsSuspect(e_, yes); }
  void charge(const std::string& with) const { if (auto s = station()) s->people->charge(e_, with.c_str()); }
  void chase(const std::string& why) const { if (auto s = station()) s->chase->start(e_, why.c_str()); }
  void bag(const std::string& what, const std::string& where) const { if (auto s = station()) s->evidence->bag(e_, what.c_str(), where.c_str()); }
};

class Car : public Thing
{
public:
  using Thing::Thing;
  Car() = default;
  void papers(bool stolen, bool contraband = false) const { if (auto s = station()) s->cars->setPapers(e_, stolen, contraband); }
};

// ---- The desks ----
namespace shift
{
inline bool on() { auto s = station(); return s && s->shift->onDuty(); }
inline VcStatus status() { auto s = station(); return s ? VcStatus(s->shift->status()) : VC_OFF_DUTY; }
inline bool freeForCalls() { auto s = station(); return s && s->shift->freeForCalls(); }
inline VcJob job() { auto s = station(); return s ? VcJob(s->shift->job()) : VC_JOB_PATROL; }
inline std::string callsign() { auto s = station(); return s ? detail::text(s->shift->callsign) : ""; }
inline std::string department() { auto s = station(); return s ? detail::text(s->shift->department) : ""; }
inline std::string departmentKey() { auto s = station(); return s ? detail::text(s->shift->departmentKey) : ""; }
inline std::string district(VcPoint at) { auto s = station(); return s ? detail::text([&](char* b, int n) { return s->shift->district(at, b, n); }) : ""; }
inline Car car() { auto s = station(); return s ? Car(s->shift->car()) : Car(); }
inline Person partner() { auto s = station(); return s ? Person(s->shift->partner()) : Person(); }
} // namespace shift

namespace radio
{
inline void say(const std::string& t) { if (auto s = station()) s->radio->say(t.c_str()); }
inline void notice(const std::string& t) { if (auto s = station()) s->radio->notice(t.c_str()); }
inline void card(const std::string& title, const std::vector<std::string>& lines, uint32_t colour = 0)
{
  std::string all;
  for (const std::string& l : lines)
    all += (all.empty() ? "" : "\n") + l;
  if (auto s = station())
    s->radio->card(title.c_str(), all.c_str(), colour);
}
inline void send(VcUnit unit) { if (auto s = station()) s->radio->send(unit); }
inline int unitsHere() { auto s = station(); return s ? s->radio->unitsHere() : 0; }
} // namespace radio

namespace chase
{
inline bool on() { auto s = station(); return s && s->chase->on(); }
inline void end(const std::string& how) { if (auto s = station()) s->chase->end(how.c_str()); }
} // namespace chase

namespace siren
{
inline int lights(Car* car = nullptr) // VcLights, -1: no light bar
{
  const VcStation* s = station();
  VcEntity e{0, 0};
  const int now = s ? s->cars->lights(&e) : -1;
  if (car)
    *car = Car(e);
  return now;
}
inline bool set(VcLights to) { auto s = station(); return s && s->cars->setLights(to); }
inline void take(bool yes = true) { if (auto s = station()) s->cars->takeSiren(self(), yes); }
} // namespace siren

namespace career
{
inline bool on() { auto s = station(); return s && s->career->on(); }
inline std::string rank() { auto s = station(); return s ? detail::text(s->career->rank) : ""; }
inline std::string next(float* part = nullptr) { auto s = station(); return s ? detail::text([&](char* b, int n) { return s->career->next(b, n, part); }) : ""; }
struct Goal
{
  std::string what; // "" none today
  int have = 0, need = 0;
};
inline Goal goal()
{
  Goal g;
  if (auto s = station())
    g.what = detail::text([&](char* b, int n) { return s->career->goal(b, n, &g.have, &g.need); });
  return g;
}
} // namespace career

namespace city
{
inline uint64_t model(const std::string& name) { auto s = station(); return s ? s->city->model(name.c_str()) : 0; }
inline uint64_t localLook() { auto s = station(); return s ? s->city->localLook() : 0; }
inline uint64_t localCar() { auto s = station(); return s ? s->city->localCar() : 0; }
// These wait a few frames. LOOK 0: like somebody nearby.
inline Person person(VcPoint at, float heading = 0.f, uint64_t look = 0)
{
  const VcStation* s = station();
  if (!s)
    return {};
  if (!look && !(look = s->city->localLook()))
    look = s->city->model("a_m_y_downtown_01");
  return Person(s->city->person(self(), look, at, heading));
}
inline Car car(VcPoint at, float heading = 0.f, uint64_t look = 0)
{
  const VcStation* s = station();
  if (!s || (!look && !(look = s->city->localCar())))
    return {};
  return Car(s->city->car(self(), look, at, heading));
}
inline VcStorm storm() { auto s = station(); return s ? VcStorm(s->city->storm()) : VC_STORM_NONE; }
inline std::string stormLine() { auto s = station(); return s ? detail::text(s->city->stormLine) : ""; }
} // namespace city

namespace menu
{
inline bool open() { auto s = station(); return s && s->menu->open(); }
inline void close() { if (auto s = station()) s->menu->close(); }
inline bool typing() { auto s = station(); return s && s->menu->typing(); }
inline int promptKey() { auto s = station(); return s ? s->menu->promptKey() : 0; }
inline void share(int key) { if (auto s = station()) s->menu->share(self(), key); }
inline void remove(int number) { if (auto s = station()) s->menu->remove(number); }
} // namespace menu

inline void log(const std::string& t) { if (auto s = station()) s->log(self(), t.c_str()); }
inline std::string folder() { auto s = station(); return s ? detail::text(s->folder) : ""; } // for your settings

// ---- A row in the police menu ----
//   Row("Boat patrol", "Looks at trailers.").value([] { return on ? "ON" : "OFF"; }).press([] { on = !on; });
// It's there once it has a press.
class Row
{
  struct Kept
  {
    std::string label, about;
    std::function<std::string()> value;
    std::function<bool()> shown;
    std::function<void()> press;
  };
  std::unique_ptr<Kept> k_{new Kept};

public:
  Row(std::string label, std::string about = "") { k_->label = std::move(label), k_->about = std::move(about); }
  Row& value(std::function<std::string()> f) { return k_->value = std::move(f), *this; }
  Row& shown(std::function<bool()> f) { return k_->shown = std::move(f), *this; }
  int press(std::function<void()> f) // its number, for menu::remove
  {
    const VcStation* s = station();
    if (!s || !k_)
      return 0;
    static std::vector<std::unique_ptr<Kept>> all; // kept while the plugin is loaded
    k_->press = std::move(f);
    all.push_back(std::move(k_));
    Kept* k = all.back().get();
    VcRow r{};
    r.size = sizeof(r);
    r.label = k->label.c_str(), r.about = k->about.c_str(), r.ctx = k;
    r.press = [](void* c) { static_cast<Kept*>(c)->press(); };
    if (k->value)
      r.value = [](char* b, int n, void* c) { return detail::give(static_cast<Kept*>(c)->value(), b, n); };
    if (k->shown)
      r.shown = [](void* c) -> int { return static_cast<Kept*>(c)->shown(); };
    return s->menu->add(self(), &r);
  }
};

// ---- The wire ----
// What happened, read once: e.text("name"), e.number("distance"), e.yes("cited"), e.person("person"), e.list("charges").
class Event
{
  std::vector<std::pair<std::string, std::vector<std::string>>> fields_;

  // The text whose opening quote is at I; I ends up behind the closing one.
  static std::string quoted(const std::string& j, size_t& i)
  {
    std::string out;
    auto hex = [&](size_t at) { return at + 4 <= j.size() ? strtoul(j.substr(at, 4).c_str(), nullptr, 16) : 0ul; };
    for (++i; i < j.size() && j[i] != '"'; ++i)
    {
      if (j[i] != '\\' || i + 1 >= j.size())
      {
        out += j[i];
        continue;
      }
      const char c = j[++i];
      if (c != 'u')
      {
        const char* const at = strchr("n\nt\tr\rb\bf\f", c);
        out += at && c >= 'a' ? at[1] : c;
        continue;
      }
      unsigned long u = hex(i + 1);
      i += 4;
      if (u >= 0xD800 && u < 0xDC00 && i + 2 < j.size() && j[i + 1] == '\\' && j[i + 2] == 'u')
        u = 0x10000 + ((u - 0xD800) << 10) + ((hex(i + 3) - 0xDC00) & 0x3FF), i += 6;
      if (u < 0x80)
        out += u ? char(u) : '?';
      else
      {
        const int more = u < 0x800 ? 1 : u < 0x10000 ? 2 : 3;
        out += char((more == 1 ? 0xC0 : more == 2 ? 0xE0 : 0xF0) | (u >> (6 * more)));
        for (int k = more - 1; k >= 0; --k)
          out += char(0x80 | ((u >> (6 * k)) & 0x3F));
      }
    }
    ++i;
    return out;
  }
  const std::vector<std::string>* find(const std::string& key) const
  {
    for (const auto& f : fields_)
      if (f.first == key)
        return &f.second;
    return nullptr;
  }

public:
  std::string what; // "vcpdfr.person.booked"

  Event(std::string name, const std::string& j) : what(std::move(name))
  {
    // Our events are flat: "key": value, where a value is a text, a word, a number or a list of those.
    bool key = true, list = false;
    for (size_t i = 0; i < j.size();)
    {
      const char c = j[i];
      if (c == '"' && key)
        fields_.push_back({quoted(j, i), {}}), key = false;
      else if (c == '"')
        fields_.back().second.push_back(quoted(j, i));
      else if (c == '[' || c == ']')
        list = c == '[', ++i;
      else if (c == ',')
        key = !list, ++i;
      else if (strchr("{}: \t\r\n", c))
        ++i;
      else
      {
        const size_t end = j.find_first_of(",]} \t\r\n", i);
        if (!key)
          fields_.back().second.push_back(j.substr(i, end == std::string::npos ? end : end - i));
        i = end == std::string::npos ? j.size() : end;
      }
    }
  }
  bool has(const std::string& key) const { return find(key) != nullptr; }
  std::vector<std::string> list(const std::string& key) const { auto f = find(key); return f ? *f : std::vector<std::string>(); }
  std::string text(const std::string& key) const { auto f = find(key); return f && !f->empty() ? f->front() : std::string(); }
  double number(const std::string& key) const { return atof(text(key).c_str()); }
  bool yes(const std::string& key) const { const std::string t = text(key); return t == "true" || t == "1"; }
  Person person(const std::string& key = "person") const
  {
    VcEntity e{0, 0};
    return vcReadEntity(text(key).c_str(), &e) ? Person(e) : Person();
  }
};

// "vcpdfr." may be left out: listen("person.booked", [](const Event& e) { ... }). "person.*" hears all of those.
// Its number, for stopListening.
inline int listen(const std::string& what, std::function<void(const Event&)> heard)
{
  const VcStation* s = station();
  if (!s)
    return 0;
  static std::vector<std::unique_ptr<std::function<void(const Event&)>>> all; // kept while the plugin is loaded
  all.push_back(std::make_unique<std::function<void(const Event&)>>(std::move(heard)));
  return s->wire->listen(self(), (what.compare(0, 7, "vcpdfr.") == 0 ? what : "vcpdfr." + what).c_str(),
                         [](const char* name, const char* json, void* ctx) {
                           (*static_cast<std::function<void(const Event&)>*>(ctx))(Event(name ? name : "", json ? json : ""));
                         },
                         all.back().get());
}
inline void stopListening(int number) { if (auto s = station()) s->wire->stop(number); }

// ---- A call of your own ----
// One of these is made for each call that's offered, and gone when it's over. Make people and cars with person(), suspect()
// and car(): those that aren't suspects are handed back to the city when the call ends.
class Call
{
  friend struct CallPlumbing;
  struct Later
  {
    double at;
    std::function<void()> what;
  };
  VcCallInfo info_{};
  std::vector<Later> later_;
  std::vector<Thing> made_;

public:
  virtual ~Call() = default;
  virtual bool place(VcPoint& at, float& heading) { return (void)at, (void)heading, false; } // true: here. Else VCPDFR finds a street
  virtual void offered() {}
  virtual void accepted() {}
  virtual bool setup() = 0;  // the player is 170 m away: make the scene. false: nothing there
  virtual void arrived() {}
  virtual void frame() {}    // every frame from setup to the end
  virtual void over(const std::string& how) { (void)how; }

protected:
  const VcCallInfo& info() const { return info_; }
  VcPoint scene() const { return info_.scene; }
  VcPoint beside(float right, float ahead) const // metres from the spot, with the road
  {
    const float a = info_.heading * 0.01745329f, c = cosf(a), n = sinf(a);
    return {info_.scene.x + right * c - ahead * n, info_.scene.y + right * n + ahead * c, info_.scene.z};
  }
  Person person(float right, float ahead, uint64_t look = 0)
  {
    const Person p = city::person(beside(right, ahead), info_.heading + 180.f, look);
    if (p)
      made_.push_back(p);
    return p;
  }
  Person suspect(float right, float ahead, uint64_t look = 0) // blipped; the call knows what becomes of them
  {
    const Person p = city::person(beside(right, ahead), info_.heading + 180.f, look);
    if (auto s = p ? station() : nullptr)
      s->calls->addSuspect(p.raw());
    return p;
  }
  Car car(float right, float ahead, uint64_t look = 0)
  {
    const Car c = city::car(beside(right, ahead), info_.heading, look);
    if (c)
      made_.push_back(c);
    return c;
  }
  // In so many seconds, if the call is still going by then.
  void after(double seconds, std::function<void()> what) { later_.push_back({detail::seconds() + seconds, std::move(what)}); }
  void end(const std::string& how) { if (auto s = station()) s->calls->end(how.c_str()); }
};

struct CallCard
{
  std::string id, title, details, atScene;
  int code = 2, rate = 6;
  bool byItself = true;
  std::function<bool()> possible;

  CallCard(std::string id, std::string title, std::string details = "") : id(std::move(id)), title(std::move(title)), details(std::move(details)) {}
  CallCard& arrival(std::string text) { return atScene = std::move(text), *this; }
  CallCard& code3() { return code = 3, *this; }
  CallCard& often(int n) { return rate = n, *this; }  // ours are 2 to 12
  CallCard& onlyWhenOffered() { return rate = 0, *this; }
  CallCard& youEndIt() { return byItself = false, *this; } // not over when the suspects are dealt with: end() it
  CallCard& when(std::function<bool()> f) { return possible = std::move(f), *this; }
};

// What stands between VCPDFR and your Call.
struct CallPlumbing
{
  std::function<std::unique_ptr<Call>()> make;
  std::function<bool()> possible;
  std::unique_ptr<Call> now;
  std::vector<std::unique_ptr<Call>> done; // over, though one of their functions may still be running
  int inside = 0;

  struct Step // while one of its functions runs; the last one out clears the finished calls away
  {
    CallPlumbing& p;
    explicit Step(void* ctx) : p(*static_cast<CallPlumbing*>(ctx)) { ++p.inside; }
    ~Step()
    {
      std::vector<std::unique_ptr<Call>> gone;
      if (--p.inside == 0)
        gone.swap(p.done);
    }
    Step(const Step&) = delete;
    Step& operator=(const Step&) = delete;
    Call* call(const VcCallInfo* i)
    {
      if (!p.now)
        p.now = p.make();
      if (i)
        p.now->info_ = *i;
      return p.now.get();
    }
  };

  static void frame(const VcCallInfo* i, void* ctx)
  {
    Step step(ctx);
    Call* const c = step.call(i);
    const double t = detail::seconds();
    for (size_t k = 0; k < c->later_.size();)
      if (c->later_[k].at <= t)
      {
        const std::function<void()> what = std::move(c->later_[k].what);
        c->later_.erase(c->later_.begin() + long(k));
        what();
        if (step.p.now.get() != c)
          return; // it ended the call
        k = 0;
      }
      else
        ++k;
    c->frame();
  }
  static void over(const VcCallInfo* i, const char* how, void* ctx)
  {
    Step step(ctx);
    if (!step.p.now)
      return;
    Call* const c = step.call(i);
    step.p.done.push_back(std::move(step.p.now));
    c->over(how ? how : "");
    for (const Thing& t : c->made_)
      t.handBack();
  }
  static int place(VcPoint* at, float* heading, void* ctx)
  {
    Step step(ctx);
    if (step.p.now)
      step.p.done.push_back(std::move(step.p.now));
    return step.call(nullptr)->place(*at, *heading); // a new call, a new object
  }
};

// Puts your call on dispatch's board.
template <class T>
bool add(const CallCard& card)
{
  static_assert(std::is_base_of<Call, T>::value, "a call is a class made from vcpdfr::Call");
  static std::vector<std::unique_ptr<CallPlumbing>> all; // kept while the plugin is loaded
  const VcStation* s = station();
  if (!s)
    return false;
  std::unique_ptr<CallPlumbing> p(new CallPlumbing);
  p->make = [] { return std::unique_ptr<Call>(new T()); };
  p->possible = card.possible;
  VcCall c{};
  c.size = sizeof(c);
  c.id = card.id.c_str(), c.title = card.title.c_str(), c.details = card.details.c_str(), c.arrival = card.atScene.c_str();
  c.code = card.code, c.often = card.rate, c.endsItself = card.byItself, c.ctx = p.get();
  c.possible = [](void* ctx) -> int { auto* k = static_cast<CallPlumbing*>(ctx); return !k->possible || k->possible(); };
  c.place = &CallPlumbing::place;
  c.offered = [](const VcCallInfo* i, void* ctx) { CallPlumbing::Step step(ctx); step.call(i)->offered(); };
  c.accepted = [](const VcCallInfo* i, void* ctx) { CallPlumbing::Step step(ctx); step.call(i)->accepted(); };
  c.setup = [](const VcCallInfo* i, void* ctx) -> int { CallPlumbing::Step step(ctx); return step.call(i)->setup(); };
  c.arrived = [](const VcCallInfo* i, void* ctx) { CallPlumbing::Step step(ctx); step.call(i)->arrived(); };
  c.frame = &CallPlumbing::frame;
  c.over = &CallPlumbing::over;
  if (!s->calls->add(self(), &c))
    return false;
  all.push_back(std::move(p));
  return true;
}
// Calls written the callouts.ini way: how many there were.
inline int addText(const std::string& text, const std::string& from) { auto s = station(); return s ? s->calls->addText(self(), text.c_str(), from.c_str()) : 0; }
// Dispatch offers it now. "" it does (or it's on its way: the wire says how it went), else why not.
inline std::string offer(const std::string& id)
{
  const VcStation* s = station();
  char why[128] = "VCPDFR isn't running";
  return s && s->calls->offer(id.c_str(), why, int(sizeof(why))) ? std::string() : std::string(why);
}

// ---- Code of your own, every frame ----
// It may draw and call natives. All of them share one script, which ViceHook runs and VCPDFR ends with your plugin.
inline void everyFrame(std::function<void()> what)
{
  static std::vector<std::function<void()>> all;
  all.push_back(std::move(what));
  if (all.size() > 1)
    return;
  const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
  if (const auto start = hook ? reinterpret_cast<void (*)(HMODULE, void (*)())>(GetProcAddress(hook, "scriptRegister")) : nullptr)
    start(self(), [] {
      const auto wait = reinterpret_cast<void (*)(DWORD)>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "scriptWait"));
      for (;;)
      {
        for (size_t i = 0; i < all.size(); ++i)
          all[i]();
        wait(0);
      }
    });
}

// For what VCPDFR can't undo for you: key handlers, threads, files to write.
inline void whenStopped(std::function<void()> what) { detail::atStop().push_back(std::move(what)); }
} // namespace vcpdfr

// The whole outside of a plugin. What follows it, in braces, runs once when the plugin is loaded: true to stay.
#define VCPDFR_PLUGIN(NAME, VERSION, AUTHOR, ABOUT)                                    \
  static bool vcpdfrPluginStarts();                                                    \
  VC_EXPORT void VcpdfrPluginBadge(VcBadge* b)                                         \
  {                                                                                    \
    b->name = NAME, b->version = VERSION, b->author = AUTHOR, b->about = ABOUT;        \
  }                                                                                    \
  VC_EXPORT int VcpdfrPluginStart(const VcStation*, HMODULE self)                      \
  {                                                                                    \
    vcpdfr::detail::me() = self;                                                       \
    return vcpdfrPluginStarts();                                                       \
  }                                                                                    \
  VC_EXPORT void VcpdfrPluginStop()                                                    \
  {                                                                                    \
    for (const std::function<void()>& what : vcpdfr::detail::atStop())                 \
      what();                                                                          \
  }                                                                                    \
  static bool vcpdfrPluginStarts()
