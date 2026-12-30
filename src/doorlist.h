#pragma once

// The game's list of world doors (gates and garage doors too), read from its memory and never written to. Where things are
// in it comes from VISE (letilav0/VISE, MIT: core/src/door_natives.cpp, docs/re-deep/world-doors-1.0.2.1.md), and holds for
// game build 1.0.2.1 only: gates.cpp checks that first. Nothing of the game in here, so it can be tried without it.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace doorlist
{
constexpr uint64_t kTable = 0x07C22880, kObjects = 0x0ABBE2E8; // from the start of the game's image
constexpr uint32_t kNoObject = 0x1FFFF;                        // the door isn't in the world right now
constexpr uint32_t kLocked = 1, kForGood = 0x01000001;         // flags: locked; locked and never to be opened

struct Door
{
  uint64_t id = 0;
  uint32_t flags = 0;
  float x = 0.f, y = 0.f, z = 0.f;
};

// READ(address, out, size) -> bool: false for an address that can't be read.
template <class Read> std::vector<Door> near_(uint64_t image, float x, float y, float z, float within, Read&& read)
{
  std::vector<Door> out;
  struct Head
  {
    uint32_t groups, doors;
    uint64_t at;
  } head{};
  static_assert(sizeof(Head) == 16, "");
#pragma pack(push, 1)
  struct PoolRaw
  {
    uint64_t storage;       // 0x00
    uint32_t stride, capacity, used, a[5]; // 0x08 to 0x28
    uint64_t slots;         // 0x28
    uint32_t mask;          // 0x30
  };
  struct Group
  {
    uint8_t mark[16];
    struct
    {
      uint64_t id, record;
    } slot[16];
  };
#pragma pack(pop)
  static_assert(sizeof(PoolRaw) == 0x34 && sizeof(Group) == 0x110, "");
  if (!read(image + kTable, &head, sizeof(head)) || !head.groups || head.groups > 1024 || (head.groups & (head.groups - 1)) || head.at < 0x10000 ||
      head.doors > head.groups * 16)
    return out;
  uint64_t poolAt = 0;
  PoolRaw pool{};
  if (!read(image + kObjects, &poolAt, 8) || poolAt < 0x10000 || !read(poolAt, &pool, sizeof(pool)) || pool.storage < 0x10000 ||
      pool.slots < 0x10000 || pool.stride < 0x80 || pool.stride > 0x4000 || !pool.capacity || pool.capacity > 65536)
    return out;
  std::vector<Group> groups(head.groups);
  if (!read(head.at, groups.data(), groups.size() * sizeof(Group)))
    return out;
  for (const Group& g : groups)
    for (int i = 0; i < 16; ++i)
    {
      const uint64_t id = g.slot[i].id, at = g.slot[i].record;
      if ((g.mark[i] & 0x80) || g.mark[i] != (id & 0x7F) || !id || at < 0x10000)
        continue;
      uint8_t r[0x38];
      if (!read(at, r, sizeof(r)))
        continue;
      uint64_t own = 0;
      uint32_t object = 0, state = 0;
      Door d;
      d.id = id;
      std::memcpy(&own, r + 0x10, 8), std::memcpy(&object, r + 0x2C, 4), std::memcpy(&d.flags, r + 0x34, 4);
      const uint32_t n = object & 0x1FFFF;
      if (own != id || object == kNoObject || n >= pool.capacity || !read(pool.slots + n * 4ull, &state, 4) ||
          (state & pool.mask) != pool.mask || (state & 0x07FE0000) != (object & 0xFFFE0000))
        continue;
      uint8_t e[0x80];
      if (!read(pool.storage + uint64_t(n) * pool.stride, e, sizeof(e)) || e[0x30] != 4) // 4: an object
        continue;
      int16_t sx = 0, sy = 0; // the square of 32 m it's in
      std::memcpy(&d.x, e + 0x70, 4), std::memcpy(&d.y, e + 0x74, 4), std::memcpy(&d.z, e + 0x78, 4);
      std::memcpy(&sx, e + 0x7C, 2), std::memcpy(&sy, e + 0x7E, 2);
      d.x += 32.f * float(sx), d.y += 32.f * float(sy);
      const float dx = d.x - x, dy = d.y - y, dz = d.z - z, away = dx * dx + dy * dy + dz * dz;
      if (std::isfinite(away) && away <= within * within)
        out.push_back(d);
    }
  return out;
}
} // namespace doorlist
