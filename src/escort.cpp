// Holding someone in cuffs by the arm (escort.h, holding.h).
//
// The prisoner is fixed to the officer for as long as they're held, half a step ahead and to the left, and plays the game's
// own clips of someone walking with their hands cuffed behind them, at the speed they're really moving. The officer's legs
// are their own; only the left arm holds a pose: one moment of the game's own arrest, in which an officer has someone by the
// arm. The prisoner is then moved, every frame, so that their upper arm is in that hand wherever it really is: that always comes
// out, and the arm stays as natural as in the clip. (Don't have the hand reach for the arm instead: the game only ever uses
// SET_IK_TARGET for heads, and the hand ended up 10 cm off. And don't take an open hand, such as from someone catching
// something: the fingers went through them.)
// Nobody is ever put anywhere: from where they stand they walk over to their place, and round after you when you turn.
//
// vcpdfr.ini: escort_by_arm = 1 (0: they walk at your side by themselves).
#include "escort.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "anim.h"
#include "arrestscene.h"
#include "fleet.h"
#include "holding.h"
#include "police.h"

namespace escort
{
namespace
{
constexpr uint64_t kAttach = 0x54F86920946442C7ull;      // ATTACH_ENTITY_TO_ENTITY
constexpr uint64_t kClipTime = 0x61D7758C9D8ADFC7ull;    // GET_ENTITY_ANIM_CURRENT_TIME
constexpr uint64_t kMaxPace = 0xBD882D146BFE0D2Dull;     // SET_PED_MAX_MOVE_BLEND_RATIO
constexpr uint64_t kAnyPace = 0x213B0A1D34B279B2ull;     // (takes that off again)
constexpr uint64_t kFreeAiming = 0xB41E31626C906982ull;  // IS_PLAYER_FREE_AIMING(player)
constexpr uint64_t kAimCam = 0x46F61F889670BA90ull;      // IS_AIM_CAM_ACTIVE()
constexpr int kSolid = 1 | 2 | 16; // the map, vehicles and objects
constexpr float kHigh = 1.f;       // a person's own point is this far over the ground
constexpr float kJog = 1.7f;       // no faster than this with someone at your side (1 walks, 2 runs, 3 sprints)

const anim::Clip kClips[] = {
    {core::joaat("gameplay@locomotion@male_type@arrest@handcuffs@back@idle@stance_left"), core::joaat("idle")},
    {core::joaat("gameplay@locomotion@male_type@arrest@handcuffs@back@walk@stance_neutral"), core::joaat("move")},
    {core::joaat("gameplay@locomotion@male_type@arrest@handcuffs@back@run@stance_neutral"), core::joaat("move")}};
const anim::Clip kArm{core::joaat("gameplay@grapple@unarmed@chr_jason@arrest@combat"), core::joaat("trans_prone_arrest_v5_att")};
constexpr float kArmAt[] = {0.2385f, 0.2405f};        // of 15.3 s: the hand is closed round the arm there...
constexpr float kArmFrom = 0.2347f, kArmTo = 0.2445f; // ... and only there
constexpr float kArmRate = 0.0002f;                   // (as good as standing still)
constexpr int kArmTries = 3;
constexpr uint32_t kLeftArm = 0xB785E4BBu;  // leftarmonly_filter: collarbone to fingertips

// What nobody does with someone on their arm.
struct Busy
{
  uint64_t native;
  const char* what;
};
constexpr Busy kBusy[] = {
    {0x32F80E5ECB9E97D7ull, "shooting"},     {0xED6A4B3D621CD89Cull, "swimming"},
    {0xB74019DCAC1734B0ull, "climbing"},     {0x4972AD4AA69BCBDBull, "on a ladder"},
    {0x0A8CF4A1EE838F2Eull, "vaulting"},     {0x0E3B205C046D5EFDull, "falling"},
    {0xFF5F4068312543A6ull, "jumping"},      {0x0D0FF113D58B1E2Aull, "getting up"},
    {0xA8DDB87144F9D4D4ull, "getting into a vehicle"},
};

struct Hold
{
  Ped officer, prisoner;
  bool you = false;
  double asked = 0, since = 0; // (since 0: the clips aren't in memory yet)
  holding::At at;              // where they are, seen from the officer
  float way = 0.f;             // the way they face in the world
  float z = 0.f, wantZ = 0.f;
  holding::At put;             // as they were fixed last
  float putZ = 0.f;
  bool fixed = false, stiff = false;
  int spot = 0, clear = 0, moves = 0;
  Vector3 was{};
  float speed = 0.f, top = 0.f, walked = 0.f;
  holding::Gait gait = holding::Gait::Stand;
  float rate = 0.f;
  bool playing = false;
  double clipAt = 0, clipLost = 0, armAt = 0, armLost = 0, groundAt = 0, rayAt = 0;
  int clipAgain = 0, armPlays = 0, armAgain = 0;
  bool armUp = false;
  float armAtNow = 0.f; // how far in the clip is
  double armSeen = 0;
  holding::Fit fit;
  bool lost = false, told[3] = {}; // (standing, walking, running)
  double gaitAt = 0;
};

std::vector<Hold> g_holds;
bool g_loaded = false, g_enabled = true, g_missing = false, g_asked = false, g_capped = false;
double g_last = 0;

void load()
{
  if (g_loaded)
    return;
  g_loaded = true;
  core::Ini ini;
  ini.load(core::iniPath());
  g_enabled = ini.geti("escort_by_arm", 1) != 0;
  g_missing = false;
}

bool yes(uint64_t r)
{
  return (r & 0xFF) != 0;
}

bool clips()
{
  g_asked = true;
  bool all = anim::ready(kArm.dict);
  for (const anim::Clip& c : kClips)
    all &= anim::ready(c.dict);
  return all;
}

Hold* find(const Ped& prisoner)
{
  for (Hold& h : g_holds)
    if (h.prisoner == prisoner)
      return &h;
  return nullptr;
}

// Someone else shooting close by: an officer lets go and sees to that.
bool underFire(const Hold& h)
{
  for (const Ped& p : scene::attackers())
    if (!(p == h.prisoner) && scene::shootingLately(p) && game::dist(game::pos(p), game::pos(h.officer)) < 60.f)
      return true;
  return false;
}

// Why it can't go on ("" when it can).
const char* trouble(const Hold& h)
{
  const Ped &o = h.officer, &p = h.prisoner;
  if (!game::exists(o) || game::dead(o))
    return "the officer is down";
  if (!game::exists(p) || game::dead(p))
    return "the prisoner is down";
  if (game::inVehicle(o))
    return "the officer is in a vehicle";
  if (game::inVehicle(p))
    return "the prisoner is in a vehicle";
  if (game::ragdoll(o))
    return "the officer was knocked over";
  if (!h.fixed && game::ragdoll(p))
    return "the prisoner was knocked over";
  if (arrestscene::busy(o) || arrestscene::busy(p))
    return "there's something else to do with them";
  for (const Busy& b : kBusy)
    if (game::has(b.native) && yes(vh::invoke<uint64_t>(b.native, o)))
      return b.what;
  if (h.you)
  {
    if (scene::attacked()) // (a push of your own is no fight)
      return "in a fight";
    if (game::armed(o) && ((game::has(kFreeAiming) && yes(vh::invoke<uint64_t>(kFreeAiming, game::playerId()))) ||
                           (game::has(kAimCam) && yes(vh::invoke<uint64_t>(kAimCam)))))
      return "aiming";
  }
  else if (underFire(h))
    return "someone is shooting";
  return "";
}

// Your own pace back.
void uncap()
{
  if (!g_capped)
    return;
  g_capped = false;
  const Ped me = game::me();
  if (!game::exists(me))
    return;
  if (game::has(kAnyPace))
    vh::invoke<void>(kAnyPace, me);
  else if (game::has(kMaxPace))
    PED::SET_PED_MAX_MOVE_BLEND_RATIO(me, 3.f);
}

void stiffen(Hold& h, bool on)
{
  constexpr uint64_t kCanRagdoll = 0xA95AB1D54ED7C88Full; // SET_PED_CAN_RAGDOLL
  if (h.stiff == on || !game::has(kCanRagdoll))
    return;
  h.stiff = on;
  if (game::exists(h.prisoner))
    PED::SET_PED_CAN_RAGDOLL(h.prisoner, on ? FALSE : TRUE);
}

void end(Hold& h, const char* why)
{
  if (h.you)
    uncap();
  if (game::exists(h.officer) && h.armUp)
    anim::stop(h.officer, kArm);
  if (game::exists(h.prisoner))
  {
    const bool up = !game::dead(h.prisoner) && !game::inVehicle(h.prisoner);
    if (h.fixed)
      game::detach(h.prisoner);
    stiffen(h, false);
    if (h.playing)
      anim::stop(h.prisoner, kClips[int(h.gait)]);
    if (up && h.fixed)
      game::standStill(h.prisoner, -1);
  }
  const double now = core::now();
  core::log("escort %s: let go by %s after %.0f s: %s; %.0f m together, up to %.1f m/s, moved aside for a wall or a car %d time(s), clips "
            "begun again %d and %d time(s)",
            game::ref(h.prisoner).c_str(), h.you ? "you" : game::ref(h.officer).c_str(), h.since > 0 ? now - h.since : 0.0, why, h.walked,
            h.top, h.moves, h.clipAgain, h.armAgain);
}

// Something solid between the officer and a place beside them.
bool blocked(const Hold& h, int spot)
{
  const holding::Spot& s = holding::kSpots[spot];
  const float past = (std::hypot(s.x, s.y) + 0.24f) / std::hypot(s.x, s.y); // (their own width)
  return game::solidBetween(game::offset(h.officer, 0.f, 0.f, 0.1f), game::offset(h.officer, s.x * past, s.y * past, 0.1f), kSolid,
                            h.officer);
}

// Where there's room for them.
void choose(Hold& h, double now)
{
  if (now < h.rayAt)
    return;
  h.rayAt = now + 0.15;
  if (blocked(h, h.spot))
  {
    h.clear = 0;
    for (int i = 0; i < holding::kSpotCount; ++i)
      if (i != h.spot && !blocked(h, i))
      {
        h.spot = i;
        ++h.moves;
        return;
      }
    return;
  }
  if (h.spot != 0 && ++h.clear >= 3 && !blocked(h, 0)) // room again where they belong
    h.spot = 0, h.clear = 0;
}

void fix(Hold& h, float dt)
{
  const float heading = game::heading(h.officer);
  h.way = holding::follow(h.way, heading, dt);
  holding::At to = holding::behind(h.at, cuffing::turn(h.way - heading));
  to.x += h.fit.x, to.y += h.fit.y;
  h.z += holding::within(h.wantZ - h.z, -3.f * dt, 3.f * dt);
  ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(h.prisoner, h.officer, TRUE); // (this frame)
  if (h.fixed && game::attached(h.prisoner) && std::fabs(to.x - h.put.x) + std::fabs(to.y - h.put.y) < 0.004f &&
      std::fabs(cuffing::turn(to.yaw - h.put.yaw)) < 0.4f && std::fabs(h.z - h.putZ) < 0.004f)
    return;
  h.put = to, h.putZ = h.z, h.fixed = true;
  // (-1: to the officer themselves, not to a bone of theirs, which moves with every step.)
  ENTITY::ATTACH_ENTITY_TO_ENTITY(h.prisoner, h.officer, -1, game::vec(to.x, to.y, h.z), game::vec(0.f, 0.f, game::degreesToRot(to.yaw)),
                                  FALSE, FALSE, FALSE, FALSE, 2);
}

// Up and down with the ground under them.
void level(Hold& h, double now)
{
  if (now < h.groundAt)
    return;
  h.groundAt = now + 0.1;
  const Vector3 p = game::pos(h.prisoner), o = game::pos(h.officer);
  const float up = fleet::onGround(game::vec(p.x, p.y, o.z - kHigh)).z + kHigh - o.z;
  if (std::fabs(up) < 0.6f) // (a drop or a ledge there is nothing to stand on)
    h.wantZ = up;
}

// Their own walk, at the speed they really move.
void legs(Hold& h, double now, float dt)
{
  const Vector3 p = game::pos(h.prisoner);
  const float step = game::dist2d(p, h.was);
  h.was = p;
  if (dt > 0.001f && step < 2.f)
  {
    h.speed += (step / dt - h.speed) * std::min(1.f, dt * 8.f);
    h.walked += step;
    h.top = std::max(h.top, h.speed);
  }
  const holding::Pace want = holding::paceFor(h.speed, h.gait);
  const anim::Clip now_ = kClips[int(h.gait)];
  const bool on = h.playing && anim::playing(h.prisoner, now_);
  if (on)
    h.clipLost = 0;
  else if (h.playing && h.clipLost == 0)
    h.clipLost = now;
  const bool lost = h.playing && !on && now - h.clipLost > 0.2 && now - h.clipAt > 0.4;
  const bool other = want.gait != h.gait, faster = !other && h.gait != holding::Gait::Stand && holding::worthIt(h.rate, want.rate);
  if (h.playing && !lost && !(other && now - h.clipAt > 0.25) && !(faster && now - h.clipAt > 0.6))
    return;
  anim::How how;
  how.rate = want.rate;
  how.in = how.out = 0.25f;
  how.flags = anim::kLoop;
  if (!other && on && game::has(kClipTime)) // (goes on where it is, only faster or slower)
  {
    const float at = ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(h.prisoner, int(now_.dict), int(now_.name));
    if (std::isfinite(at) && at > 0.f && at < 1.f)
      how.from = at;
  }
  if (lost)
    ++h.clipAgain;
  if (other)
    h.gaitAt = now;
  h.gait = want.gait, h.rate = want.rate;
  h.clipAt = now, h.clipLost = 0;
  h.playing = true;
  anim::play(h.prisoner, kClips[int(h.gait)], how);
}

// The hand round their arm, kept there while the officer walks. (Down while they walk somewhere else than in reach of it.)
void arm(Hold& h, double now)
{
  if (h.spot != 0)
  {
    if (h.armUp)
      anim::stop(h.officer, kArm);
    h.armUp = false, h.armLost = 0;
    return;
  }
  bool gone = false;
  if (h.armUp && anim::playing(h.officer, kArm))
  {
    h.armLost = 0;
    if (now < h.armSeen || !game::has(kClipTime))
      return;
    h.armSeen = now + 1.0;
    h.armAtNow = ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(h.officer, int(kArm.dict), int(kArm.name));
    gone = std::isfinite(h.armAtNow) && h.armAtNow > 0.f && (h.armAtNow < kArmFrom || h.armAtNow > kArmTo) && h.armAgain < kArmTries; // (it went on after all)
    if (!gone)
      return;
  }
  if (h.armLost == 0)
    h.armLost = now;
  if (h.armUp && now - h.armAt < 0.6)
    return;
  anim::How how;
  how.from = kArmAt[h.armPlays % 2]; // (the game doesn't always begin the same thing twice)
  how.rate = kArmRate;               // held there
  how.in = 0.35f, how.out = 0.35f;
  how.filter = kLeftArm;
  how.flags = anim::kWhileWalking | anim::kLoop;
  anim::play(h.officer, kArm, how);
  h.armAt = now, h.armSeen = now + 1.0;
  ++h.armPlays;
  if (h.armUp)
    ++h.armAgain;
  h.armUp = true;
}

// The middle of the hand, and of their upper arm at that height.
struct Grip
{
  Vector3 hand, arm;
};
bool grip(const Hold& h, Grip* g)
{
  Vector3 k, f, t, up, low;
  if (!anim::bone(h.officer, "skel_l_finger20", &k) || !anim::bone(h.officer, "skel_l_finger22", &f) ||
      !anim::bone(h.officer, "skel_l_finger02", &t) || !anim::bone(h.prisoner, "skel_r_upperarm", &up) ||
      !anim::bone(h.prisoner, "skel_r_forearm", &low))
    return false;
  g->hand = game::vec((k.x + f.x + t.x) / 3.f, (k.y + f.y + t.y) / 3.f, (k.z + f.z + t.z) / 3.f);
  const float part = holding::partOf(up.z, low.z, g->hand.z - holding::kGripDown);
  g->arm = game::vec(up.x + part * (low.x - up.x), up.y + part * (low.y - up.y), up.z + part * (low.z - up.z));
  return true;
}

// A direction in the world as someone facing HEADING sees it (right, ahead, up).
Vector3 asSeen(const Vector3& v, float heading)
{
  const float r = -heading * 0.01745329f;
  return game::vec(v.x * std::cos(r) - v.y * std::sin(r), v.x * std::sin(r) + v.y * std::cos(r), v.z);
}

// Where the officer's shoulder, elbow, wrist, middle knuckle, middle fingertip and thumb are, for the log.
std::string pose(const Hold& h)
{
  static const char* const kBones[] = {"skel_l_upperarm", "skel_l_forearm", "skel_l_hand", "skel_l_finger20", "skel_l_finger22", "skel_l_finger02"};
  static const char* const log = "%s%.2f %.2f %.2f";
  const Vector3 o = game::pos(h.officer);
  const float heading = game::heading(h.officer);
  std::string all;
  for (const char* b : kBones)
  {
    Vector3 p;
    if (!anim::bone(h.officer, b, &p))
      return "?";
    p = asSeen(game::vec(p.x - o.x, p.y - o.y, p.z - o.z), heading);
    all += core::fmt(log, all.empty() ? "" : ", ", p.x, p.y, p.z);
  }
  return all;
}

// Their arm stays in the hand, wherever that goes.
void look(Hold& h, double now, float dt)
{
  if (h.lost || h.spot != 0 || !h.armUp || now - h.armAt < 0.35 || !holding::there(h.at, holding::kSpots[0].x, holding::kSpots[0].y) ||
      std::fabs(cuffing::turn(h.way - game::heading(h.officer))) > 4.f)
    return;
  Grip g;
  if (!grip(h, &g))
  {
    core::log("escort %s: the bones of the hand or the arm can't be found: the pose has to do", game::ref(h.prisoner).c_str());
    h.lost = true;
    return;
  }
  const Vector3 e = asSeen(game::vec(g.arm.x - g.hand.x, g.arm.y - g.hand.y, g.arm.z - g.hand.z), game::heading(h.officer));
  if (std::hypot(e.x, e.y) > 0.6f)
    return;
  holding::bring(h.fit, e.x, e.y, dt);
  if (h.fit.looks == 1)
    core::log("escort %s: at first their arm is %.2f m from the hand (%.2f right, %.2f ahead)", game::ref(h.prisoner).c_str(), h.fit.off, e.x, e.y);
  const int gait = int(h.gait);
  if (now - h.gaitAt < 1.0)
    h.fit.worst = 0.f;
  else if (!h.told[gait] && now - h.gaitAt > 4.0)
  {
    static const char* const kDoing[] = {"standing", "walking", "running"};
    h.told[gait] = true;
    core::log("escort %s: %s for a while: their arm is %.3f m from the hand, %.3f at most, %.2f higher; they stand %.2f to the side and %.2f "
              "ahead (moved %.2f and %.2f), %s; the officer's arm (clip at %.4f) and hand: %s",
              game::ref(h.prisoner).c_str(), kDoing[gait], h.fit.off, h.fit.worst, e.z, h.put.x, h.put.y, h.fit.x, h.fit.y,
              game::attached(h.prisoner) ? "held together" : "NOT held together", h.armAtNow, pose(h).c_str());
  }
}

// They're taken by the arm where they stand.
void begin(Hold& h, double now)
{
  const Vector3 o = game::pos(h.officer), p = game::pos(h.prisoner);
  const float heading = game::heading(h.officer), r = -heading * 0.01745329f, dx = p.x - o.x, dy = p.y - o.y;
  h.at = {dx * std::cos(r) - dy * std::sin(r), dx * std::sin(r) + dy * std::cos(r), cuffing::turn(game::heading(h.prisoner) - heading)};
  h.way = heading;
  h.z = h.wantZ = p.z - o.z;
  h.was = p;
  h.since = h.gaitAt = now;
  if (game::armed(h.officer)) // (a free hand)
    holster::emptyHands(h.officer);
  game::clearTasks(h.prisoner, false);
  stiffen(h, true);
  core::log("escort %s: %s take%s them by the arm from %.1f m off (%.1f right, %.1f ahead, turned %.0f degrees)", game::ref(h.prisoner).c_str(),
            h.you ? "you" : game::ref(h.officer).c_str(), h.you ? "" : "s", std::hypot(h.at.x, h.at.y), h.at.x, h.at.y, h.at.yaw);
}
} // namespace

bool take(const Ped& officer, const Ped& prisoner)
{
  load();
  if (Hold* h = find(prisoner))
  {
    if (h->officer == officer)
      return true;
    letGo(prisoner, "someone else takes them");
  }
  if (!g_enabled || g_missing || officer == prisoner)
    return false;
  for (const Hold& h : g_holds)
    if (h.officer == officer)
    {
      letGo(h.prisoner, "the hand is needed for someone else");
      break;
    }
  Hold h;
  h.officer = officer, h.prisoner = prisoner;
  h.you = officer == game::me();
  h.asked = core::now();
  const char* why = !anim::available() || !game::has(kAttach) ? "a game function is missing" : trouble(h);
  if (!*why)
  {
    const Vector3 o = game::pos(officer), p = game::pos(prisoner);
    why = game::dist2d(o, p) > holding::kReach ? "too far off" : std::fabs(o.z - p.z) > 0.9f ? "one stands higher than the other" : "";
  }
  if (*why)
  {
    core::log("escort %s: not taken by the arm by %s: %s", game::ref(prisoner).c_str(), h.you ? "you" : game::ref(officer).c_str(), why);
    return false;
  }
  clips();
  g_holds.push_back(h);
  return true;
}

void letGo(const Ped& prisoner, const char* why)
{
  for (size_t i = 0; i < g_holds.size(); ++i)
    if (g_holds[i].prisoner == prisoner)
    {
      Hold h = g_holds[i];
      g_holds.erase(g_holds.begin() + long(i));
      end(h, why);
      return;
    }
}

bool held(const Ped& prisoner)
{
  return find(prisoner) != nullptr;
}

bool settled(const Ped& prisoner)
{
  const Hold* h = find(prisoner);
  if (!h || h->since == 0)
    return false;
  const holding::Spot& s = holding::kSpots[h->spot];
  return holding::there(h->at, s.x, s.y) || core::now() - h->since > 2.5;
}

bool busy(const Ped& officer)
{
  return std::any_of(g_holds.begin(), g_holds.end(), [&](const Hold& h) { return h.officer == officer; });
}

Ped by(const Ped& prisoner)
{
  const Hold* h = find(prisoner);
  return h ? h->officer : Ped{};
}

// You have someone in cuffs on your arm, or right in front of you, and nothing in your hands: no punch and no push, or one
// wrong click knocked them away from you. Not while somebody goes for you.
void handsToYourself()
{
  const Ped me = game::me();
  if (!duty::on() || !game::exists(me) || game::inVehicle(me) || game::armed(me) || scene::attacked())
    return;
  bool close = busy(me);
  if (!close)
    for (const Ped& p : contacts::custody())
      close = close || (game::exists(p) && !game::inVehicle(p) && game::distTo(p) < 2.2f);
  if (!close)
    return;
  blockGameInput(VH_BLOCK_MOUSE);
  static const std::vector<uint32_t> kBlows = [] {
    std::vector<uint32_t> v;
    for (const char* n : {"INPUT_ATTACK", "INPUT_MELEE_ATTACK", "INPUT_MELEE_ATTACK_LIGHT", "INPUT_MELEE_ATTACK_HEAVY", "INPUT_MELEE_COUNTER",
                          "INPUT_MELEE_GRAPPLE", "INPUT_MELEE_GRAPPLE_ATTACK"})
      v.push_back(core::joaat(n));
    return v;
  }();
  constexpr uint64_t kDisable = 0xF863094301664992ull; // DISABLE_CONTROL_ACTION
  if (game::has(kDisable))
    for (uint32_t c : kBlows)
      vh::invoke<void>(kDisable, int32_t(0), c, TRUE);
}

void tick(double now)
{
  const float dt = float(std::max(0.0, std::min(0.1, now - g_last)));
  g_last = now;
  handsToYourself();
  for (size_t i = 0; i < g_holds.size();)
  {
    const char* why = trouble(g_holds[i]);
    if (!*why && g_holds[i].since == 0 && !clips() && now - g_holds[i].asked > 4.0)
    {
      why = "the clips didn't load";
      g_missing = true;
    }
    if (*why)
    {
      Hold gone = g_holds[i];
      g_holds.erase(g_holds.begin() + long(i));
      end(gone, why);
      continue;
    }
    Hold& h = g_holds[i++];
    if (h.since == 0)
    {
      if (!clips())
        continue;
      begin(h, now);
    }
    choose(h, now);
    const holding::Spot& s = holding::kSpots[h.spot];
    h.at = holding::toward(h.at, s.x, s.y, dt);
    level(h, now);
    look(h, now, dt);
    fix(h, dt);
    legs(h, now, dt);
    arm(h, now);
    if (h.you && game::has(kMaxPace))
    {
      PED::SET_PED_MAX_MOVE_BLEND_RATIO(h.officer, kJog);
      g_capped = true;
    }
  }
}

void clear()
{
  for (Hold& h : g_holds)
    end(h, "the shift is over");
  g_holds.clear();
  uncap();
  if (g_asked)
  {
    anim::drop(kArm.dict);
    for (const anim::Clip& c : kClips)
      anim::drop(c.dict);
    g_asked = false;
  }
}

void reload()
{
  g_loaded = false;
}
} // namespace escort
