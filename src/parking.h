#pragma once

// Finding a place for a car near you where it fits (parking.cpp): nobody and no car in the way, no wall, tree or post.

#include "game.h"
#include "roomrules.h"

#include <initializer_list>
#include <vector>

namespace parking
{
using roomrules::Room;

struct Spot
{
  Vector3 at{};
  float heading = 0.f;
  float cost = 0.f; // the wrong side of the road, a junction
};
struct Size
{
  float half = 3.0f, wide = 1.15f; // half the length and width of most police cars, with something to spare
};
Size sizeOf(uint64_t model); // the car's own, else that

// Everybody and every car near you right now.
struct Crowd
{
  struct One
  {
    Entity e;
    roomrules::Box box; // (a person: only its middle)
    bool car = false, still = false;
  };
  std::vector<One> all;
  std::vector<Entity> not_; // who doesn't count
};
Crowd look(std::initializer_list<Entity> leaveOut);

// What's in the way of a car there. SOLID: walls, trees and the ground too, which takes some twenty rays.
Room room(const Spot& s, const Size& z, const Crowd& c, bool solid);
// Empty cars of the game's standing in MINE are taken away. Not one somebody sits in. One that's kept (the car you came in)
// stays too, or goes to the nearest free curb when MOVE is on.
void clear(const roomrules::Box& mine, std::initializer_list<Entity> leaveOut, bool move = false);
// The same for every empty car of the game's within METRES of MINE: a clear view all round it. One that's kept is only moved
// when it's right beside it.
void clearAround(const roomrules::Box& mine, float metres, std::initializer_list<Entity> leaveOut);
// Something solid between the two: the map or an object. (The game not saying counts as nothing.)
bool between(Vector3 a, Vector3 b);
// The object on the line between the two, if one is (not the map).
bool objectOn(Vector3 a, Vector3 b, Entity* which);
// Somebody or a car within METRES of a spot on foot.
bool someoneAt(Vector3 at, float metres, const Crowd& c);

// The curbs of the roads between FROM and UPTO metres away, both sides.
std::vector<Spot> curbs(Vector3 around, float from, float upto);
// The nearest curb with room. UNSEEN: rather where you aren't looking. ARRIVED: when you were set down here (core::now()):
// the street is waited for then, it takes a few seconds to load. FALSE: there's none.
bool find(Vector3 around, const Size& z, std::initializer_list<Entity> leaveOut, bool unseen, Spot* out,
          double arrived = -1e9);
// CAR, from wherever it is, to such a curb near you, standing still there. Waits. FALSE: there's no room, or it didn't stay
// where it was put (take another one then).
bool bring(const Vehicle& car, double arrived);
} // namespace parking
