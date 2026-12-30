#!/usr/bin/env python3
# Writes src/carlooks.inc: what the game calls each car, and the plain word for the colour of each body paint, so VCPDFR can
# say "White Buffalo" (carlook.cpp). Both from the game's own data (build 1.0.2.1), read with vicerpf 0.16:
#
#   vicerpf catalog export <game> -o <dir>                       vehicle.json: each model's key and name
#   vicerpf convert ".../vehicle_metadata.rpf/common_vehicle.zmt" -o <dir>/x      the parts and their colour records
#   vicerpf convert ".../vehicle_metadata.rpf/_common/paint1_premix.zmt" -o <dir>/x
#   vicerpf convert ".../vehicle_metadata.rpf/_common/albedopalettes.zmt" -o <dir>/x   the colours themselves
#   python tools/gen_carlooks.py <dir> [common_vehicle.zmt.xml] > src/carlooks.inc
#
# A body's paint is a part in slot FDB508CB (or a set of parts in 6111A819 that has one): the part names a record, the record
# a palette entry, and that has the colour. Checked against the eight paints of the unmarked police cars, whose names are known.
import json
import math
import os
import re
import sys
import xml.etree.ElementTree as ET

# What isn't a car, truck, bus or motorcycle on the road, by the kind each model's own record (vehicleinfo) gives it: the
# plate reader and the radar leave these alone.
NOT_ROAD = set("""
baletrailer flatdeck freighttrailer graintrailer muckspreader quadtrailer sprayer spreader traileradvert trailerbaggage1
trailerbaggage2 trailerboats1 trailerboats2 trailerboats3 trailerboats4 trailerboats5 trailerbox trailercar trailerfood
trailerfuel trailergenerator trailergooseneck trailerjetfuel trailerlivestock trailermotorbike trailers trailersmall
trailersmoker trailertip traileruld1 traileruld2 trailerwyman
airgator bombora calder coastguard cretacean dibnah dinghy inflatableflamingo inflatabletowring kayak lurepredator marquis
nepa pontoon seacab seaenchantress seashark sedna shasa skivvy speeder700gt squalo torlan yakuruna
216cstreamer buzzard cargobob crake dodo duster duster2 dzy200 dzy80 jet jet2 lazer mallard mammatus maverick nimbus polmav
seasparrow shamal supervolito swift valkyrie volatus
airmule freight freightcar freightgrain metromule metrotrain2 tankercar train traincar2
bmx cruiser crusher erode lombike scorcher tribike mobilityscooter wheelchair
airtug apc bulldozer caddy caddy2 crane digger dump forklift golfcarthotrod rhino ripley telehandler tractor2
""".split())
BODY = ("0xFDB508CB", "0x6111A819")
WORDS = ["Black", "Dark gray", "Gray", "Silver", "White", "Dark red", "Red", "Pink", "Orange", "Brown", "Beige", "Yellow",
         "Dark green", "Green", "Light green", "Teal", "Dark blue", "Blue", "Light blue", "Purple"]


def lab(rgb):
    def lin(c):
        c /= 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    r, g, b = (lin((rgb >> s) & 255) for s in (16, 8, 0))
    x, y, z = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.9505, 0.2126 * r + 0.7152 * g + 0.0722 * b, (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.089
    f = [t ** (1 / 3) if t > 0.008856 else 7.787 * t + 16 / 116 for t in (x, y, z)]
    return 116 * f[1] - 16, 500 * (f[0] - f[1]), 200 * (f[1] - f[2])


# A part's number. (vicerpf writes a name instead where one it knows happens to have the same number.)
def number(text):
    if text.startswith("0x"):
        return int(text, 16)
    h = 0
    for c in text.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


# The word a witness would use.
def word(rgb):
    l, a, b = lab(rgb)
    c, h = math.hypot(a, b), math.degrees(math.atan2(b, a)) % 360
    if c < 7 or (c < 11 and l > 60):
        return "Black" if l < 13 else "Dark gray" if l < 36 else "Gray" if l < 60 else "Silver" if l < 81 else "White"
    if l < 6 and c < 12:
        return "Black"
    if 48 <= h < 112 and c < 30 and l >= 48:
        return "Beige" if l < 90 else "White"
    if h >= 325 and c >= 30 and l >= 35:
        return "Pink"
    if h >= 340 or h < 14:
        return "Pink" if l >= 45 else "Dark red" if l < 27 else "Red"
    if h < 46:
        return "Pink" if l >= 62 else "Brown" if c < 26 and l >= 14 else "Dark red" if l < 30 else "Red"
    if h < 72:
        return "Orange" if (l >= 50 and c >= 45) or (l >= 42 and c >= 62) else "Brown"
    if h < 106:
        return "Yellow" if l >= 58 else "Brown"
    if h < 178:
        return "Dark green" if l < 32 else "Light green" if l >= 72 else "Green"
    if h < 232:
        return "Dark green" if l < 24 else "Light blue" if l >= 55 and h >= 205 else "Teal"
    if h < 300:
        return "Dark blue" if l < 27 else "Light blue" if l >= 60 else "Blue"
    return "Purple"


def read(folder, common):
    base = os.path.join(folder, "x", "packs.rpf", "packs", "base", "data", "vehicles", "vehicle_metadata.rpf")
    found = [os.path.join(base, f) for f in os.listdir(base) if f.endswith(".xml")]
    if common:
        found.append(common)
    palette, records, parts, sets = {}, {}, {}, {}
    for path in found:
        for it in ET.parse(path).getroot().iter("Item"):
            kind, name = it.get("type"), it.find("name")
            if name is None:
                continue
            if kind == "_0xF1379639":  # red in the low byte
                x = int(it.find("_0x5BDC13E3").text) & 0xFFFFFF
                palette[name.text] = (x & 255) << 16 | x & 0xFF00 | x >> 16
            elif kind == "_0xC328E66E":
                records[name.text] = it.find("_0xC8D27281").text
            elif kind == "_0x0CAEF606":
                parts[name.text] = (it.find("slot").text, [x.text for x in it.find("_0x61E1E572")])
            elif kind == "_0xF5E9D7DF":
                sets[name.text] = [x.text for x in it.find("_0xBF340AAB")]

    def colour(part, deep=0):
        for r in parts.get(part, ("", []))[1]:
            if records.get(r) in palette:
                return palette[records[r]]
            for x in sets.get(r, []) if deep < 2 else []:
                if parts.get(x, ("",))[0] == BODY[0]:
                    return colour(x, deep + 1)
        return None

    return {p: colour(p) for p, (slot, _) in parts.items() if slot in BODY and colour(p) is not None}


def main():
    folder = sys.argv[1]
    paints = read(folder, sys.argv[2] if len(sys.argv) > 2 else None)
    # "'19 Buffalo" is a Buffalo to anybody looking for it.
    models = json.load(open(os.path.join(folder, "vehicle.json"), encoding="utf-8"))
    gone = NOT_ROAD - {v["id"] for v in models}
    if gone:
        sys.exit("not a vehicle of this game: " + ", ".join(sorted(gone)))
    cars = sorted((v["key"], re.sub(r"^'\d\d ", "", v["name"]), v["id"] not in NOT_ROAD) for v in models
                  if v["name"] or v["id"] in NOT_ROAD)
    out = ["// Generated by tools/gen_carlooks.py from the game's own data (build 1.0.2.1, read with vicerpf); do not edit by hand.",
           "// What the game calls each vehicle, by its model's number, in order of the numbers; road: a car, truck, bus or motorcycle,",
           "// not a trailer, boat, train, aircraft, bicycle or machine.",
           "struct CarName { uint64_t model; const char* name; bool road; };", "const CarName kCarNames[] = {"]
    out += ['    {0x%sull, "%s", %s},' % (k.upper(), n.replace('"', '\\"'), "true" if road else "false") for k, n, road in cars]
    out += ["};", "// The plain word for each body paint (an index into kColours), in order of the parts. %s: the car's name.",
            "const char* const kColours[] = {" + ", ".join('"%s %%s"' % w for w in WORDS) + "};",
            "struct BodyPaint { uint32_t part; uint8_t colour; };", "const BodyPaint kBodyPaints[] = {"]
    line = "   "
    for p in sorted(paints, key=number):
        item = " {0x%08Xu, %d}," % (number(p), WORDS.index(word(paints[p])))
        if len(line) + len(item) > 124:
            out.append(line)
            line = "   "
        line += item
    out += [line, "};"]
    sys.stdout.reconfigure(encoding="utf-8", newline="\n")
    print("\n".join(out))


if __name__ == "__main__":
    main()
