#include "emsstretcher.h"

#include "anim.h"
#include "fleet.h"
#include "gurney.h"

namespace emsstretcher
{
namespace
{
constexpr uint64_t kAttach = 0x54F86920946442C7ull, kFreeze = 0x294E68AB82610485ull;
constexpr uint64_t kAttachedTo = 0x6B68FAC1EAB5C3ADull;
constexpr uint64_t kDoorOpen = 0x5B98DBEDAAF31C6Dull, kDoorShut = 0xE02F15F695C3DB46ull;
constexpr uint32_t kStretcher = 0x67D5C514u, kUpperBody = 0xA2D3A818u;
constexpr anim::Clip kPush{kStretcher, 0x615E042Du}, kLie{kStretcher, 0xDEF67818u};

struct Scene
{
  Vehicle ambulance;
  Entity bed;
  Ped patient, pusher;
  bool carryingPatient = false;
  int marker = 0, seat = -1;
  double started = 0, pushPoseAt = 0, patientPoseAt = 0, rollAt = 0;
  int pushBone = -1;
  gurney::Place carried{}, patientFrom{};
  Vector3 start{}, finish{}, ambulanceAt{};
  float ambulanceHeading = 0.f, startHeading = 0.f;
};

Scene g;
State g_state = State::Empty;
unsigned g_generation = 0;

bool usable(const Entity& entity)
{
  return game::exists(entity) && !game::dead(entity);
}

bool within(const Entity& a, const Entity& b, float distance)
{
  return game::exists(a) && game::exists(b) && game::dist(game::pos(a), game::pos(b)) <= distance;
}

bool attachedTo(const Entity& child, const Entity& parent)
{
  return game::exists(child) && game::exists(parent) && game::has(kAttachedTo) &&
         ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(child, parent);
}

void freeze(const Entity& e, bool on)
{
  if (game::exists(e) && game::has(kFreeze))
    ENTITY::FREEZE_ENTITY_POSITION(e, on ? TRUE : FALSE);
}

void attach(const Entity& child, const Entity& parent, int bone, const gurney::Place& place)
{
  freeze(child, false);
  ENTITY::ATTACH_ENTITY_TO_ENTITY(child, parent, bone, game::vec(place.x, place.y, place.z),
                                  game::vec(game::degreesToRot(place.pitch), 0.f, game::degreesToRot(place.yaw)),
                                  FALSE, FALSE, FALSE, FALSE, 2);
}

// Express the patient's current position in the stretcher's frame before sliding them aboard.
gurney::Place patientPosition()
{
  const Vector3 origin = game::pos(g.bed), point = game::pos(g.patient);
  const Vector3 delta = game::vec(point.x - origin.x, point.y - origin.y, point.z - origin.z);
  auto project = [&](Vector3 axis) {
    return (axis.x - origin.x) * delta.x + (axis.y - origin.y) * delta.y + (axis.z - origin.z) * delta.z;
  };
  return {project(game::offset(g.bed, 1.f, 0.f, 0.f)), project(game::offset(g.bed, 0.f, 1.f, 0.f)),
          project(game::offset(g.bed, 0.f, 0.f, 1.f)), gurney::turn(game::heading(g.patient) - game::heading(g.bed)), 0.f};
}

void followGround(double now)
{
  if (now < g.rollAt || !attachedTo(g.bed, g.pusher))
    return;
  g.rollAt = now + .12;
  auto height = [&](float wheel, float* z) {
    const Vector3 point = game::offset(g.pusher, 0.f, gurney::kInHands.y - wheel, .35f);
    return fleet::groundBelow(point, z);
  };
  float front = 0.f, back = 0.f;
  if (!height(gurney::kNearWheels, &front) || !height(gurney::kFarWheels, &back) ||
      std::fabs(front - back) > .45f)
    return;
  float z = 0.f, pitch = 0.f;
  gurney::onWheels(front, back, &z, &pitch);
  z -= game::pos(g.pusher).z;
  if (std::fabs(z - gurney::kInHands.z) > .55f)
    return;
  const auto targetZ = gurney::towards(g.carried.z, z, .13f);
  const auto targetPitch = gurney::towards(g.carried.pitch, pitch, 6.f);
  if (std::fabs(g.carried.z - targetZ) < .02f && std::fabs(g.carried.pitch - targetPitch) < 1.f)
    return;
  g.carried.z = targetZ;
  g.carried.pitch = targetPitch;
  attach(g.bed, g.pusher, g.pushBone, g.carried);
}

void goToGround(const Entity& bed)
{
  Vector3 point = game::pos(bed);
  const float heading = game::heading(bed);
  game::detach(bed);
  float z = 0.f;
  if (fleet::groundBelow(game::vec(point.x, point.y, point.z + 1.f), &z) && std::fabs(z - point.z) < 1.5f)
    point.z = z;
  game::teleport(bed, point);
  game::setHeading(bed, heading);
  freeze(bed, true);
}

void stopPush()
{
  if (game::exists(g.pusher))
    anim::stop(g.pusher, kPush);
  g.pusher = {};
}

void park()
{
  stopPush();
  if (game::exists(g.bed))
    goToGround(g.bed);
  g_state = State::Parked;
}

void doors(bool open)
{
  if (!game::exists(g.ambulance) || !game::has(open ? kDoorOpen : kDoorShut))
    return;
  for (int door : {2, 3})
  {
    if (open)
      VEHICLE::SET_VEHICLE_DOOR_OPEN(g.ambulance, door, FALSE, FALSE);
    else
      VEHICLE::SET_VEHICLE_DOOR_SHUT(g.ambulance, door, FALSE);
  }
}

void removeScene(Scene& scene, bool removeAmbulance)
{
  if (game::exists(scene.patient))
  {
    game::detach(scene.patient);
    game::unclaim(scene.patient);
    if (!game::removePed(scene.patient))
      game::release(scene.patient);
  }
  if (game::exists(scene.bed))
  {
    freeze(scene.bed, false);
    game::detach(scene.bed);
    if (!game::removeObject(scene.bed))
      game::release(scene.bed);
  }
  if (game::exists(scene.ambulance))
  {
    game::unclaim(scene.ambulance);
    // A built ambulance may already be in use when the shift is cancelled.
    if (!removeAmbulance || !game::removeVehicle(scene.ambulance))
      game::release(scene.ambulance);
  }
  game::blipRemove(scene.marker);
}

bool clearSite(Vector3 point, const Entity& except)
{
  const Ped player = game::me();
  if (!game::exists(player) || game::dist(point, game::pos(player)) < 1.5f ||
      game::dist(point, game::pos(player)) > 58.f)
    return false;
  const Vehicle own = game::myVehicle();
  if (game::exists(own) && own != except && game::dist(point, game::pos(own)) < 3.f)
    return false;
  for (const Vehicle& car : game::nearbyVehicles(65.f, 32))
    if (car != except && game::exists(car) && game::dist(point, game::pos(car)) < 2.5f)
      return false;
  for (const Ped& ped : game::nearbyPeds(65.f, 32))
    if (game::exists(ped) && game::dist(point, game::pos(ped)) < 1.5f)
      return false;
  return true;
}

void build(unsigned generation, Vector3 nearPlayer)
{
  if (generation != g_generation)
    return;
  Scene next;
  Vector3 road{};
  float heading = 0.f;
  if (fleet::awaySpot(nearPlayer, 14.f, 42.f, 10.f, &road, &heading) && clearSite(road, Entity{}))
    next.ambulance = fleet::spawnVehicle({fleet::ambulance()}, road, heading, "ems-training");
  if (usable(next.ambulance))
  {
    game::keep(next.ambulance);
    game::claim(next.ambulance);
    const float half = game::halfLength(next.ambulance, 2.8f);
    Vector3 bedAt = game::offset(next.ambulance, 0.f, -half - 2.f, 0.f);
    float z = 0.f;
    Vector3 patientAt{};
    if (fleet::groundBelow(game::vec(bedAt.x, bedAt.y, bedAt.z + 1.f), &z) && clearSite(bedAt, next.ambulance) &&
        fleet::footSpot(game::offset(next.ambulance, 3.f, -half - 5.f, 0.f), &patientAt) &&
        game::dist(patientAt, bedAt) > 2.5f && game::dist(patientAt, bedAt) < 14.f && clearSite(patientAt, Entity{}))
    {
      bedAt.z = z;
      const uint64_t model = game::modelKey("prop_am_gurney_01a");
      if (game::loadModel(model, 3000))
        game::createObject(model, bedAt, &next.bed);
      game::releaseModel(model);
      if (game::exists(next.bed))
      {
        game::keep(next.bed);
        game::setHeading(next.bed, heading);
        freeze(next.bed, true);
        next.patient = fleet::spawnPed({"s_m_x_aa_concessionstaff_00", "s_f_x_aa_concessionstaff_00",
                                       "s_m_x_aa_postalworker_00"}, patientAt, heading);
      }
    }
  }
  if (generation != g_generation || !usable(next.ambulance) || !game::exists(next.bed) || !usable(next.patient))
  {
    removeScene(next, true);
    if (generation == g_generation)
    {
      g_state = State::Failed;
      core::notify("EMS practice scene could not be set up. Try another quiet curb.");
    }
    return;
  }
  game::keep(next.patient);
  game::claim(next.patient);
  game::ignoreWorld(next.patient, true);
  game::standStill(next.patient, -1);
  next.marker = game::blipAdd(game::pos(next.ambulance), "blip_style_friendly", "blip_car");
  g = next;
  g_state = State::Parked;
  core::notify("EMS practice scene ready. Find the stretcher behind the ambulance.");
}

int rearSeat()
{
  const int seats = game::passengerSeats(g.ambulance);
  // The front passenger is seat 0. Never assume an unknown layout has a rear seat.
  for (int seat = 1; seat < seats; ++seat)
    if (game::seatFree(g.ambulance, seat))
      return seat;
  return -1;
}

bool atRear()
{
  if (!usable(g.ambulance) || !game::exists(g.bed) || game::speed(g.ambulance) > .25f)
    return false;
  const float half = game::halfLength(g.ambulance, 2.8f);
  const Vector3 rear = game::offset(g.ambulance, 0.f, -half - .8f, 0.f);
  return game::dist2d(game::pos(g.bed), rear) < 1.35f &&
         std::fabs(game::pos(g.bed).z - rear.z) < 1.5f;
}

void setPose(const Ped& ped, anim::Clip clip, const anim::How& how, double now, double& retryAt)
{
  if (now < retryAt || anim::playing(ped, clip))
    return;
  if (anim::ready(kStretcher))
    anim::play(ped, clip, how);
  retryAt = now + .35;
}

void backToBed()
{
  doors(false);
  if (usable(g.patient) && game::exists(g.bed))
  {
    attach(g.patient, g.bed, 0, gurney::kLying);
    g.carryingPatient = true;
  }
  g.seat = -1;
  park();
}
} // namespace

State state() { return g_state; }

void setup()
{
  if (g_state != State::Empty && g_state != State::Failed)
    return;
  if (!game::has(kAttach) || !game::has(kAttachedTo) || !game::has(kFreeze))
  {
    g_state = State::Failed;
    core::notify("This runner lacks the native calls needed for EMS stretcher practice.");
    return;
  }
  g_state = State::SettingUp;
  const unsigned generation = ++g_generation;
  const Vector3 at = game::pos(game::me());
  fleet::inBackground([generation, at] { build(generation, at); });
}

void clear()
{
  ++g_generation;
  if (g_state == State::Loading)
    doors(false);
  if (g_state == State::Pushing || g_state == State::Placing)
    park();
  stopPush();
  removeScene(g, false);
  g = {};
  g_state = State::Empty;
}

bool byPatient()
{
  return usable(g.patient) && within(game::me(), g.patient, 3.f) && !game::inVehicle(game::me());
}

int passengerSeat() { return g.seat; }

Action available(bool treated)
{
  const Ped me = game::me();
  if (!usable(me) || !usable(g.patient) || !game::exists(g.bed) || game::inVehicle(me) || game::ragdoll(me))
    return Action::None;
  if (g_state == State::Pushing)
    return g.carryingPatient && attachedTo(g.patient, g.bed) && atRear() && rearSeat() >= 0 ? Action::LoadAmbulance : Action::Park;
  if (g_state == State::Parked && within(me, g.bed, 2.6f))
  {
    if (!g.carryingPatient && treated && byPatient() && within(g.patient, g.bed, 2.4f))
      return Action::PlacePatient;
    return Action::Push;
  }
  return Action::None;
}

const char* label(Action action)
{
  switch (action)
  {
  case Action::Push: return "Push stretcher";
  case Action::Park: return "Park stretcher";
  case Action::PlacePatient: return "Place patient on stretcher";
  case Action::LoadAmbulance: return "Load patient into ambulance";
  case Action::None: return "";
  }
  return "";
}

bool perform(Action action, bool treated)
{
  if (action == Action::None || action != available(treated))
    return false;
  const double now = core::now();
  switch (action)
  {
  case Action::Push:
  {
    g.pusher = game::me();
    g.carried = gurney::kInHands;
    g.pushBone = -1;
    attach(g.bed, g.pusher, g.pushBone, g.carried);
    g.started = now;
    g.pushPoseAt = g.rollAt = 0;
    g_state = State::Pushing;
    return true;
  }
  case Action::Park:
    park();
    return true;
  case Action::PlacePatient:
    if (!anim::ready(kStretcher))
    {
      core::notify("Loading the stretcher animation. Try again in a moment.");
      return false;
    }
    g.patientFrom = patientPosition();
    game::clearTasks(g.patient, true);
    attach(g.patient, g.bed, 0, g.patientFrom);
    g.started = now;
    g.patientPoseAt = 0;
    g_state = State::Placing;
    return true;
  case Action::LoadAmbulance:
  {
    const int seat = rearSeat();
    if (seat < 0)
      return false;
    g.seat = seat;
    g.ambulanceAt = game::pos(g.ambulance);
    g.ambulanceHeading = game::heading(g.ambulance);
    g.startHeading = game::heading(g.bed);
    g.start = game::pos(g.bed);
    g.finish = game::offset(g.ambulance, 0.f, -game::halfLength(g.ambulance, 2.8f) + .25f, 0.f);
    g.finish.z = g.start.z + .33f;
    stopPush();
    game::detach(g.bed);
    freeze(g.bed, true);
    doors(true);
    g.started = now;
    g_state = State::Loading;
    return true;
  }
  case Action::None:
    return false;
  }
  return false;
}

void tick(double now)
{
  if (g_state == State::Empty || g_state == State::SettingUp || g_state == State::Failed)
    return;
  if (!usable(g.ambulance) || !usable(g.patient) || (g_state != State::Loaded && !game::exists(g.bed)))
  {
    clear();
    g_state = State::Failed;
    core::notify("EMS practice ended because the ambulance, stretcher, or patient was lost.");
    return;
  }

  if (g_state == State::Pushing)
  {
    if (!usable(g.pusher) || g.pusher != game::me() || game::inVehicle(g.pusher) || game::ragdoll(g.pusher))
    {
      park();
      return;
    }
    if (now - g.started > .35 && !attachedTo(g.bed, g.pusher))
    {
      if (g.pushBone != -1)
      {
        park();
        core::notify("The stretcher did not stay attached. Try pushing again.");
        return;
      }
      // Some runners release root-relative attachments on the player skeleton.
      g.pushBone = 0;
      attach(g.bed, g.pusher, g.pushBone, g.carried);
      g.started = now;
    }
    followGround(now);
    anim::How push;
    push.from = 4.5f / 19.9f;
    push.rate = .002f;
    push.filter = kUpperBody;
    push.flags = anim::kWhileWalking | anim::kLoop;
    setPose(g.pusher, kPush, push, now, g.pushPoseAt);
  }

  if (g_state == State::Placing || (g.carryingPatient && g_state != State::Loaded))
  {
    if (attachedTo(g.patient, g.bed))
    {
      anim::How lie;
      lie.flags = anim::kLoop;
      setPose(g.patient, kLie, lie, now, g.patientPoseAt);
      if (g_state == State::Placing)
      {
        const float progress = std::min(1.f, float((now - g.started) / .75));
        attach(g.patient, g.bed, 0, gurney::between(g.patientFrom, gurney::kLying, progress));
        if (progress >= 1.f)
        {
          g.carryingPatient = true;
          g_state = State::Parked;
        }
      }
    }
    else if (now - g.started > .45)
    {
      if (g_state == State::Loading)
        doors(false);
      anim::stop(g.patient, kLie);
      game::detach(g.patient);
      game::standStill(g.patient, -1);
      g.carryingPatient = false;
      park();
      core::notify("The patient did not stay on the stretcher. Set it beside them and try again.");
      return;
    }
  }

  if (g_state != State::Loading)
    return;
  if (game::speed(g.ambulance) > .25f || game::dist(game::pos(g.ambulance), g.ambulanceAt) > .45f ||
      std::fabs(gurney::turn(game::heading(g.ambulance) - g.ambulanceHeading)) > 12.f || !game::seatFree(g.ambulance, g.seat))
  {
    backToBed();
    core::notify("Loading stopped. Keep the ambulance parked with a rear seat free.");
    return;
  }
  const float progress = gurney::ease(float((now - g.started - .25) / .85));
  game::teleport(g.bed, game::vec(g.start.x + (g.finish.x - g.start.x) * progress,
                                g.start.y + (g.finish.y - g.start.y) * progress,
                                g.start.z + (g.finish.z - g.start.z) * progress));
  const float turn = gurney::turn(g.ambulanceHeading + 180.f - g.startHeading);
  game::setHeading(g.bed, gurney::turn(g.startHeading + turn * progress));
  if (progress < 1.f)
    return;

  anim::stop(g.patient, kLie);
  game::detach(g.patient);
  if (!game::seatIn(g.patient, g.ambulance, g.seat))
  {
    backToBed();
    core::notify("The rear seat did not take the patient. Stretcher kept for another attempt.");
    return;
  }
  doors(false);
  g.carryingPatient = false;
  freeze(g.bed, false);
  if (!game::removeObject(g.bed))
    game::release(g.bed);
  g.bed = {};
  g_state = State::Loaded;
  core::log("ems training: living patient verified in ambulance rear seat %d", g.seat);
}
} // namespace emsstretcher
