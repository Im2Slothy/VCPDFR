// A cell phone in somebody's hand (phone.h). The clips are the game's own for people with a phone
// (ambient@iteminteraction@cellphone), on the upper body only, so they can walk and turn meanwhile; the phone is one of the
// game's props, on the bone those clips move for whatever is held.
#include "phone.h"

#include "anim.h"
#include "fleet.h"

#include <algorithm>

namespace phone
{
namespace
{
constexpr uint64_t kBoneIndex = 0x3893EDB145357016ull; // GET_ENTITY_BONE_INDEX_BY_NAME
constexpr uint32_t kUpperBody = 0xA2D3A818u;           // upperbodynomover
constexpr uint32_t kBase = 0x44E21C90u, kPullOut = 0xDEFE787Du, kPutAway = 0x8E17B20Cu; // base, pullout, putaway
constexpr const char* kProp = "prop_am_cell_phone_01a";
constexpr const char* kHand = "ph_r_hand";
constexpr double kShown = 0.45; // seconds into taking it out that the phone is in the hand
constexpr double kOutIn = 1.7;  // ...and that it's held up, should the clip not say
constexpr double kGone = 0.55;  // seconds into putting it away

constexpr const char* kDicts[] = {"", "ambient@iteminteraction@cellphone@rh@portrait@camera@spectate",
                                  "ambient@iteminteraction@cellphone@rh@portrait@generic",
                                  "ambient@iteminteraction@cellphone@rh@voicecallurgent"};
const char* const kLogUse[] = {"put away", "filming", "looking at it", "calling"};

enum class Part
{
  Waiting, // for the clips and the phone
  Out,
  Held,
  Away
};
struct Holder
{
  int id = 0;
  Ped p;
  Use want = Use::None, now = Use::None;
  Part part = Part::Waiting;
  Entity prop;
  bool made = false, shown = false, measured = false;
  double since = 0, at = 0, check = 0;
  int again = 0;
};
std::vector<Holder> g_list;
int g_ids = 0;
double g_next = 0;

uint32_t dict(Use u)
{
  return core::joaat(kDicts[int(u)]);
}

Holder* find(const Ped& p)
{
  for (Holder& h : g_list)
    if (h.p == p)
      return &h;
  return nullptr;
}

void play(const Ped& p, Use u, uint32_t clip, bool loop)
{
  anim::How how;
  how.in = loop ? 0.3f : 0.2f;
  how.out = 0.3f;
  how.filter = kUpperBody;
  how.flags = anim::kWhileWalking | (loop ? anim::kLoop : 0u);
  anim::play(p, {dict(u), clip}, how);
}

void stopAll(const Ped& p)
{
  for (int i = 1; i < 4; ++i)
    for (uint32_t clip : {kBase, kPullOut, kPutAway})
      anim::stop(p, {dict(Use(i)), clip});
}

void show(Holder& h, bool on)
{
  if (h.shown == on || !game::exists(h.prop))
    return;
  h.shown = on;
  game::unseen(h.prop, !on);
}

void lose(Holder& h)
{
  if (game::exists(h.prop))
    game::removeObject(h.prop);
  h.prop = Entity{};
  h.shown = false;
}

// Made beside them and out of sight, then in the hand.
void make(Holder& h)
{
  h.made = true;
  const int id = h.id;
  const Ped who = h.p;
  fleet::inBackground([id, who] {
    const uint64_t key = game::modelKey(kProp);
    const bool loaded = game::loadModel(key, 4000);
    Entity made;
    const bool ok = loaded && game::exists(who) && game::createObject(key, game::offset(who, 0.3f, 0.f, -0.2f), &made);
    game::releaseModel(key);
    Holder* mine = nullptr;
    for (Holder& one : g_list)
      if (one.id == id)
        mine = &one;
    if (!ok || !mine)
    {
      if (game::exists(made))
        game::removeObject(made);
      if (!ok)
        core::log("phone: %s's couldn't be made (model loaded %d)", game::ref(who).c_str(), loaded ? 1 : 0);
      return;
    }
    const int bone = game::has(kBoneIndex) ? vh::invoke<int>(kBoneIndex, who, core::joaat(kHand)) : -1;
    ENTITY::ATTACH_ENTITY_TO_ENTITY(made, who, bone, game::vec(0.f, 0.f, 0.f), game::vec(0.f, 0.f, 0.f), FALSE, FALSE, FALSE, FALSE, 2);
    game::unseen(made, true);
    mine->prop = made;
    mine->shown = false;
  });
}

void to(Holder& h, Part part, double now)
{
  h.part = part;
  h.at = now;
  h.check = now + 0.4;
  h.again = 0;
}

// FALSE: done with, forget them.
bool step(Holder& h, double now)
{
  if (!game::exists(h.p) || game::dead(h.p) || game::ragdoll(h.p))
  {
    lose(h);
    return false;
  }
  switch (h.part)
  {
  case Part::Waiting:
    if (h.want == Use::None || now - h.since > 12.0) // (nothing out yet)
    {
      if (h.want != Use::None)
        core::log("phone: %s's clips would not load", game::ref(h.p).c_str());
      lose(h);
      return false;
    }
    if (!h.made)
      make(h);
    if (!anim::ready(dict(h.want)) || (!game::exists(h.prop) && now - h.since < 5.0))
      return true;
    h.now = h.want;
    play(h.p, h.now, kPullOut, false);
    to(h, Part::Out, now);
    return true;
  case Part::Out:
    if (now - h.at > kShown)
      show(h, true);
    if (now - h.at > kOutIn || (now > h.check && !anim::playing(h.p, {dict(h.now), kPullOut})))
    {
      show(h, true);
      play(h.p, h.now, kBase, true);
      to(h, Part::Held, now);
    }
    return true;
  case Part::Held:
    if (h.want == Use::None)
    {
      play(h.p, h.now, kPutAway, false);
      to(h, Part::Away, now);
      return true;
    }
    if (h.want != h.now)
    {
      if (!anim::ready(dict(h.want)))
        return true;
      anim::stop(h.p, {dict(h.now), kBase});
      h.now = h.want;
      play(h.p, h.now, kBase, true);
      to(h, Part::Held, now);
      return true;
    }
    if (now > h.check)
    {
      h.check = now + 1.0;
      // (Being told to walk somewhere else can end it.)
      if (!anim::playing(h.p, {dict(h.now), kBase}) && ++h.again < 40)
        play(h.p, h.now, kBase, true);
      Vector3 hand, head;
      if (!h.measured && now - h.at > 0.8 && game::exists(h.prop) && anim::bone(h.p, "skel_r_hand", &hand) && anim::bone(h.p, "skel_head", &head))
      {
        h.measured = true;
        const Vector3 at = game::pos(h.prop);
        core::log("phone: %s %s: %.2f m from the wrist, %.2f m from the head, clip playing %d", game::ref(h.p).c_str(), kLogUse[int(h.now)],
                  game::dist(at, hand), game::dist(at, head), anim::playing(h.p, {dict(h.now), kBase}) ? 1 : 0);
      }
    }
    return true;
  case Part::Away:
    if (now - h.at > kGone)
      lose(h);
    if (now - h.at > 1.8 || (now > h.check && !anim::playing(h.p, {dict(h.now), kPutAway})))
    {
      lose(h);
      stopAll(h.p);
      return false;
    }
    return true;
  }
  return false;
}
} // namespace

void use(const Ped& p, Use u)
{
  if (!game::exists(p) || !anim::available())
    return;
  Holder* h = find(p);
  if (!h)
  {
    if (u == Use::None)
      return;
    Holder n;
    n.id = ++g_ids;
    n.p = p;
    n.want = u;
    n.since = core::now();
    g_list.push_back(n);
    core::log("phone: %s takes one out: %s", game::ref(p).c_str(), kLogUse[int(u)]);
    return;
  }
  if (h->want == u)
    return;
  h->want = u;
  core::log("phone: %s: %s", game::ref(p).c_str(), kLogUse[int(u)]);
  if (h->part == Part::Away && u != Use::None) // (out again)
  {
    if (!game::exists(h->prop))
      h->made = false;
    h->since = core::now();
    to(*h, Part::Waiting, h->since);
  }
}

bool out(const Ped& p)
{
  const Holder* h = find(p);
  return h && h->part == Part::Held && h->want != Use::None;
}

void drop(const Ped& p)
{
  for (size_t i = 0; i < g_list.size(); ++i)
    if (g_list[i].p == p)
    {
      lose(g_list[i]);
      if (game::exists(p) && !game::dead(p))
        stopAll(p);
      g_list.erase(g_list.begin() + long(i));
      return;
    }
}

void tick(double now)
{
  if (g_list.empty() || now < g_next)
    return;
  g_next = now + 0.05;
  for (size_t i = 0; i < g_list.size();)
    if (step(g_list[i], now))
      ++i;
    else
      g_list.erase(g_list.begin() + long(i));
}

void clear()
{
  while (!g_list.empty())
    drop(Ped(g_list.back().p));
}
} // namespace phone
