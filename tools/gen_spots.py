"""Builds src/spots.inc: porches, yards, docks, camps... for the odd calls (odd.cpp), found by what stands there: a mailbox and
a barbecue make a home's yard. Only coordinates and turns go in the mod.

It reads the map index LeonidaWalker (MIT, https://github.com/Atlantic1929/LeonidaWalker) makes of your own copy of the game
the first time it shows the world (~/.cache/openvi/world).

    python tools/gen_spots.py            writes src/spots.inc
"""
import json
import math
import re
from collections import Counter
from pathlib import Path

import numpy as np

WORLD = Path.home() / ".cache/openvi/world"
RECORD = np.dtype([("pos", "<f4", 3), ("rot", "<f4", 4), ("scale", "<f4", 2), ("lod", "<f4", 2), ("lo", "<f4", 3), ("hi", "<f4", 3),
                   ("model", "<i4"), ("kids", "<i4"), ("level", "<i4"), ("parent", "<i4")])
index = json.load(open(WORLD / "all.json", encoding="utf-8"))
things = np.memmap(WORLD / "all.bin", RECORD, "r", shape=(index["entities"],))
names = [m["path"].split("/")[-1] for m in index["models"]]
model, pos, rot = np.asarray(things["model"]), np.asarray(things["pos"], dtype=np.float64), np.asarray(things["rot"], dtype=np.float64)


def find(rx):
    r = re.compile(rx)
    return np.where(np.isin(model, [i for i, n in enumerate(names) if r.search(n)]))[0]


def yaw(i):  # (the index keeps turns the other way round: tried on double doors)
    return -2.0 * math.atan2(rot[i][2], rot[i][3])


class Grid:
    """Which of some points are near another."""

    def __init__(self, ids, cell=20.0):
        self.cell, self.at = cell, {}
        for i in ids:
            self.at.setdefault((int(pos[i][0] // cell), int(pos[i][1] // cell)), []).append(i)

    def near(self, p, r, dz=3.0):
        c, out = self.cell, []
        n = int(r // c) + 1
        a, b = int(p[0] // c), int(p[1] // c)
        for x in range(a - n, a + n + 1):
            for y in range(b - n, b + n + 1):
                for i in self.at.get((x, y), ()):
                    q = pos[i]
                    d = math.hypot(q[0] - p[0], q[1] - p[1])
                    if d <= r and abs(q[2] - p[2]) <= dz:
                        out.append((d, i))
        return sorted(out)


mail = find(r"^prop_am_mailbox_(res|rural)")
outdoor = Grid(np.concatenate([mail, find(r"^prop_am_(garden|bbq|lounger|bin_|streetlight|gnome|fence_|walllight|binbag|wateringcan|paddling|parasol|roadcone|utilitypole|doghouse|lawnmower)|^veg_(pot|bush)")]))
ground = Grid(np.concatenate([mail, find(r"^prop_am_(streetlight|bin_0|utilitypole_[^w]|electricbox|fence_|doghouse|garden|hydrant)|^veg_bush")]))
street = Grid(np.concatenate([mail, find(r"^prop_am_(streetlight|roadcone|hydrant|sign_)")]))
homes = Grid(np.concatenate([mail, find(r"^prop_am_door_res_|^prop_am_doghouse")]))
boxes = Grid(mail)
trailers = Grid(find(r"trailer\d*_|caravan|_rv_"))
spots, count = [], Counter()
streets = {}  # the lowest street furniture in every 60 m square: what's far above it is a roof or a tower's terrace
for i in find(r"^prop_am_(streetlight|roadcone|hydrant|mailbox|trafficdrum|dumpster)"):
    c = (int(pos[i][0] // 60), int(pos[i][1] // 60))
    streets[c] = min(streets.get(c, 1e9), pos[i][2])


def high(p):
    a, b = int(p[0] // 60), int(p[1] // 60)
    low = min(streets.get((x, y), 1e9) for x in (a - 1, a, a + 1) for y in (b - 1, b, b + 1))
    return low < 1e8 and p[2] - low > 7.0


def add(kind, p, heading, gap, limit=10 ** 9):
    if count[kind] >= limit or not (-8600 < p[0] < 2600 and -7000 < p[1] < 8800) or p[2] < 0.3 or high(p):
        return
    for s in spots:
        if s[0] == kind and abs(s[1] - p[0]) < gap and abs(s[2] - p[1]) < gap:
            return
    spots.append((kind, float(p[0]), float(p[1]), float(p[2]), heading % 360.0))
    count[kind] += 1


def towards(a, b):  # the game's heading from a to b
    return math.degrees(math.atan2(-(b[0] - a[0]), b[1] - a[1]))


rng = np.random.default_rng(6)


def shuffled(ids):
    ids = np.array(ids)
    rng.shuffle(ids)
    return ids


# A front door: which side of it is outside, by what stands there. The spot is a step out, facing away from the house.
for i in shuffled(find(r"^prop_am_door_res_\w*(_l|_r|a|b)$")):
    p, a = pos[i], yaw(i)
    if not boxes.near(p, 40) or not ground.near(p, 30, 1.8):
        continue
    side = 1.0 if names[model[i]].endswith("_l") else -1.0
    mid = (p[0] + side * 0.5 * math.cos(a), p[1] + side * 0.5 * math.sin(a))
    nx, ny = -math.sin(a), math.cos(a)
    votes = [0.0, 0.0]
    for d, k in outdoor.near((mid[0], mid[1], p[2]), 16, 2.5):
        dot = (pos[k][0] - mid[0]) * nx + (pos[k][1] - mid[1]) * ny
        if abs(dot) > 0.4:
            votes[int(dot > 0)] += 1.0 / (2.0 + d)
    out = votes[1] > votes[0]
    if max(votes) < 2.2 * min(votes) + 0.1:
        continue
    s = 1.0 if out else -1.0
    q = (mid[0] + nx * s * 0.9, mid[1] + ny * s * 0.9, p[2])
    add("Porch", q, math.degrees(math.atan2(-nx * s, ny * s)), 32)
# At the mailbox, facing the house (what stands round it, taken together).
for i in shuffled(mail):
    near = [k for d, k in homes.near(pos[i], 32) if d > 5] or [k for d, k in outdoor.near(pos[i], 25) if d > 4]
    if len(near) < 2:
        continue
    kind = "Trailer" if trailers.near(pos[i], 45) else "Lawn"
    add(kind, pos[i], towards(pos[i], np.mean([pos[k] for k in near], axis=0)), 38)
for i in shuffled(find(r"^prop_am_bbq_0|^prop_am_paddlingpool|^prop_am_clothes_horse|^prop_am_laundry_pole")):
    if homes.near(pos[i], 38) and ground.near(pos[i], 25, 1.8):
        add("Trailer" if trailers.near(pos[i], 40) else "Yard", pos[i], math.degrees(yaw(i)) + 180, 42)
for i in shuffled(find(r"^prefab_am_garden_hottub")):
    if street.near(pos[i], 70, 4.0) and ground.near(pos[i], 40, 2.0):  # (not up on a tower's terrace)
        add("Tub", pos[i], math.degrees(yaw(i)), 40)
for i in find(r"^prop_am_doghouse"):
    add("Dog", pos[i], math.degrees(yaw(i)) + 180, 25)


def simple(kind, rx, gap, limit, turn=0.0, need=None):
    for i in shuffled(find(rx)):
        if need and not need(i):
            continue
        add(kind, pos[i], math.degrees(yaw(i)) + turn, gap, limit)


camp = Grid(find(r"homeless_(tent|bed|cart)"))
graves = Grid(find(r"headstone|boxtomb"))
simple("Camp", r"homeless_tent", 45, 90, need=lambda i: len(camp.near(pos[i], 20)) >= 3)
simple("Graves", r"headstone", 40, 60, need=lambda i: len(graves.near(pos[i], 25)) >= 18)
simple("Beach", r"chair_lifeguard|^prop_am_surfboard|^prop_am_beach_cone|^prop_am_beachball", 70, 110)
simple("Dock", r"dock_electricbox", 45, 90)
simple("Farm", r"trough", 70, 90)
simple("Golf", r"^prop_am_golf_(flag|marker|tee)", 60, 60)
simple("BusStop", r"^prop_am_busstop", 40, 110)
simple("Dumpster", r"^prop_am_dumpster_0[127]", 170, 190, need=lambda i: bool(ground.near(pos[i], 30, 1.8)))
simple("Vending", r"^prop_am_(icebox|vending_(soda|water))", 80, 130, need=lambda i: bool(ground.near(pos[i], 30, 1.8)))
simple("Phone", r"^prop_am_phonebox", 130, 130)
simple("Site", r"cabin_portable|toilet_portable", 90, 70)
simple("Court", r"basketball_hoop", 60, 40)
simple("Tents", r"camping_tent", 60, 50)
simple("Statue", r"^prop_am_statue_(lion|classical|mermaid|horse|head|bird)", 60, 40)
simple("Lookout", r"^prop_am_viewingscope", 40, 40)
simple("ParkBench", r"^prop_am_bench_(garden|05|11|12|01)", 190, 200, need=lambda i: bool(ground.near(pos[i], 25, 1.8)))

KINDS = ["Porch", "Lawn", "Yard", "Trailer", "Tub", "Dog", "Camp", "Graves", "Beach", "Dock", "Farm", "Golf", "BusStop", "Dumpster",
         "Vending", "Phone", "Site", "Court", "Tents", "Statue", "Lookout", "ParkBench"]
spots.sort(key=lambda s: (KINDS.index(s[0]), s[1], s[2]))
out = ["// Generated by tools/gen_spots.py from the map's objects (found with LeonidaWalker): do not edit by hand.",
       "// {kind, heading (degrees), x, y, z}: porches facing out, mailboxes facing the house, the rest as the thing stands.",
       "enum class SpotKind : unsigned char { %s, Count };" % ", ".join(KINDS),
       "struct MapSpot { SpotKind kind; short heading; float x, y, z; };",
       "const MapSpot kSpots[] = {"]
for k, x, y, z, h in spots:
    out.append("    {SpotKind::%s, %d, %.1ff, %.1ff, %.1ff}," % (k, round(h) % 360, x, y, z))
out += ["};", ""]
Path(__file__).resolve().parent.parent.joinpath("src/spots.inc").write_text("\n".join(out), encoding="utf-8", newline="\n")
print(len(spots), dict((k, count[k]) for k in KINDS))
