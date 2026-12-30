#!/usr/bin/env python3
# Writes src/car_parts.inc: what you can put on each police car or take off it on the go-on-duty screen (carsetup.cpp),
# read from the same XML as tools/gen_agency_recipes.py (see there for how to get it).
#
#   python tools/gen_car_parts.py <xml dir> > src/car_parts.inc
#
# What the data says:
#   * Roof bars, searchlights, plate readers and police aerials are shared parts; the police kit (feee5072) rolls them on
#     every patrol model. Only what the game rolls itself for police cars is offered.
#   * Push bars are each model's own. Its off-road ones take the front bumper off: left out.
#   * The lights in the grille, the bumpers, the skirts and on the body are one shared part each, in a slot that is closed
#     until a part of the model's own opens it (rule 3). That part brings the lights along (rule 0); it has no shape itself.
#   * The bars behind the windscreen and in the rear window come with every police interior (rule 0).
#   * The light set eceabcd5 has no pattern for any lamp of a roof bar: a car with one needs a department's set.
import glob, os, re, sys
import xml.etree.ElementTree as ET
import gen_agency_recipes as g

MODELS = ['stanierg2', 'buffalo6', 'lowline', 'montagne', 'bison1800', 'gauntlet4', 'granger', 'landstalker2']
AERIALS = {'buffalo6': 3, 'lowline': 3, 'landstalker2': 1, 'granger': 1, 'montagne': 1}  # how many of the three it rolls
BAR, BAR_LIGHTS, PUSH, VISOR, GRILLE, FRONT, REAR, SIDES, BODY, SPOT, READERS, AERIAL = range(12)
SLOT = {BAR: 0x3B15E7E2, BAR_LIGHTS: 0x3DAFD9EE, PUSH: 0x7057084C, VISOR: 0x89FF4ACF, GRILLE: 0xC8027E7E, FRONT: 0x1B69FD33,
        REAR: 0x42A54BA9, SIDES: 0xAACA74E4, BODY: 0x290F4879, SPOT: 0xA3F3538A, READERS: 0x3932473B, AERIAL: 0xEE6777A4}
LIGHT = {GRILLE: 0xA8B17BE4, FRONT: 0xF9678BE7, REAR: 0x17B64888, SIDES: 0xD114C808, BODY: 0xC3700961}
LIGHT_SET, FULL_SET = 0xECEABCD5, 0x7E6C0562


def joaat(s):
    v = 0
    for c in s.lower().encode():
        v = (v + c) & 0xFFFFFFFF
        v = (v + (v << 10)) & 0xFFFFFFFF
        v ^= v >> 6
    v = (v + (v << 3)) & 0xFFFFFFFF
    v ^= v >> 11
    return (v + (v << 15)) & 0xFFFFFFFF


def H(t):
    return int(t, 16) if t and t.startswith('0x') else joaat(t) if t else 0


def read(path):
    """name -> (text name, slot, rules [(type, slot or part)])"""
    rules, parts = {}, {}
    for _, e in ET.iterparse(path, events=('end',)):
        t = e.get('type') if e.tag == 'Item' else None
        if t == '_0x51AAB7C1':
            rules.setdefault(H(e.findtext('name')), []).append((int(e.findtext('type') or -1), H(e.findtext('_0x5EB5E655') or e.findtext('data'))))
            e.clear()
        elif t == '_0x0CAEF606':
            parts[H(e.findtext('name'))] = (e.findtext('name'), H(e.findtext('slot')), [H(i.text) for i in e.findall('_0x61E1E572/Item')])
            e.clear()
    return rules, parts


def lists(name, pattern):
    out = {}
    text = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', name), encoding='utf-8').read()
    for m in re.finditer(pattern, text):
        out.setdefault(m['model'], []).append({int(x, 16) for x in re.findall(r'0x([0-9A-F]{8})u', m['parts'])})
    return out


def main():
    root = sys.argv[1]
    crules, cparts = read(glob.glob(os.path.join(root, 'common_vehicle', '**', 'common_vehicle.zmt.xml'), recursive=True)[0])
    marked = lists('agency_recipes.inc', r'\{"[^"]+", "(?P<model>[^"]+)", 0x\w+u, 0x\w+u, \d+, \{[^}]*\}, \d+, \{(?P<parts>[^}]*)\}\}')
    hidden = lists('undercover_cars.inc', r'\{"(?P<model>\w+)", "[^"]+", 0x\w+u, \d+, \{(?P<parts>[^}]*)\}\}')
    rows, clashes, brings = [], [], []
    for model in MODELS:
        mrules, mparts = read(glob.glob(os.path.join(root, model, '**', '*.zmt.xml'), recursive=True)[0])
        parts, rules = {**cparts, **mparts}, {**crules, **mrules}
        of = lambda p: [r for f in parts[p][2] for r in rules.get(f, [])]
        built = [x for x in marked[model] + hidden[model] if x]
        mine = []
        def add(group, name, put, also=()):
            for p in list(put) + list(also):
                assert p in parts, (model, name, hex(p))
            assert any(parts[p][1] == SLOT[group] for p in put), (model, name)
            mine.append((group, name, list(put), list(also)))
        for part, name in [('cmn_siren_roofbar1_01', 'Style 1'), ('cmn_siren_roofbar1_02', 'Style 2'),
                           ('cmn_siren_roofbar1_02_tinted_rb', 'Style 2, tinted'), ('cmn_siren_roofbar1_03', 'Style 3')]:
            add(BAR, name, [joaat(part)])
        add(BAR_LIGHTS, 'On', [0x105DBED7])
        assert (3, SLOT[BAR_LIGHTS]) in of(joaat('cmn_siren_roofbar1_02'))
        # Push bars: the one the marked cars have most first, its other makes after it, then the plainer and heavier ones.
        bars = [p for p, v in mparts.items() if v[1] == SLOT[PUSH] and '_offr_' not in v[0]]
        count = {p: sum(p in x for x in marked[model]) for p in bars}
        first = max(bars, key=lambda p: (count[p], not mparts[p][0].startswith('0x')))
        style = 1
        for p in sorted(bars, key=lambda p: (p != first, not mparts[p][0].startswith('0x'), mparts[p][0])):
            text = mparts[p][0]
            if p == first:
                name = 'Police'
            elif text.startswith('0x'):
                style += 1
                name = f'Police, style {style}'
            else:
                name = 'Light' if '_light_' in text else 'Heavy'
            shuts = [x for t, x in of(p) if t == 2]
            if shuts:
                print(f"{model} {text}: takes off what's in {', '.join(f'{x:08X}' for x in shuts)}", file=sys.stderr)
            if 0xE7A4B1F5 in shuts and not count[p]:
                continue  # (the bumper: it wouldn't come back with the bar off)
            add(PUSH, name, [p])
        add(VISOR, 'On', [0x5497BF7D])
        for group, light in LIGHT.items():
            opens = [p for p, v in mparts.items() if (3, SLOT[group]) in of(p) and (0, light) in of(p)]
            if not opens:
                if any(light in x for x in built):  # (its slot is open as the car comes)
                    add(group, 'On', [light])
                continue
            best = max(opens, key=lambda p: sum(p in x for x in built))
            add(group, 'On', [best, light], [p for p in opens if p != best])
        add(SPOT, 'Style 1', [0x454727A6])
        add(SPOT, 'Style 2', [0x342A056C])
        add(READERS, 'Two', [0xE367C789])
        add(READERS, 'Two, other place', [0x8D5B9A64])
        add(READERS, 'Four', [0x02BEEEEE])
        for name, p in [('Two', 'cmn_pol_aerial_01_x2'), ('Four', 'cmn_pol_aerial_x4'), ('Six', 'cmn_pol_aerial_x6')][:AERIALS.get(model, 0)]:
            add(AERIAL, name, [joaat(p)])
        # Whatever the cars VCPDFR builds have in one of these slots is on offer too.
        known = {p for _, _, put, also in mine for p in put + also}
        for x in built:
            for p in x:
                assert p not in parts or parts[p][1] not in SLOT.values() or p in known, (model, hex(p))
        # A part of the car as it's built that shuts one of these slots (the Bison's off-road bumper and its push bar).
        for p in sorted({p for x in built for p in x if p in parts and p not in known}):
            clashes += [(model, group, p) for group, slot in SLOT.items() if (2, slot) in of(p)]
            brings += [(model, p)] if (0, joaat('cmn_sirens_interior')) in of(p) else []
        rows += [(model,) + m for m in mine]
        print(f"{model}: {len(mine)} choices, {len({m[0] for m in mine})} kinds", file=sys.stderr)
    print("// Generated by tools/gen_car_parts.py from the game's own vehicle data (vehicle_metadata.rpf, build 1.0.2.1, read")
    print("// with vicerpf); do not edit by hand. {model, kind (carbuild.h), name, {the parts it puts on}, {others of its kind}}.")
    print('const carbuild::Part kCarParts[] = {')
    for model, group, name, put, also in rows:
        two = lambda x: ', '.join(f'0x{p:08X}u' for p in (x + [0, 0])[:2])
        assert len(put) <= 2 and len(also) <= 2, (model, name)
        print(f'    {{"{model}", {group}, "{name}", {{{two(put)}}}, {{{two(also)}}}}},')
    print('};')
    print('// {model, kind, a part of the car that has to go for any of that kind}')
    print('const carbuild::Clash kCarClashes[] = {')
    for model, group, p in clashes:
        print(f'    {{"{model}", {group}, 0x{p:08X}u}},')
    print('};')
    print('// {model, a part of its lists that brings the lights behind the windscreen and in the rear window: a police interior}')
    print('const carbuild::Bringer kCarBringers[] = {')
    for model, p in brings:
        print(f'    {{"{model}", 0x{p:08X}u}},')
    print('};')
    print(f'constexpr uint32_t kNoBarLightSet = 0x{LIGHT_SET:08X}u, kFullLightSet = 0x{FULL_SET:08X}u;')


main()
