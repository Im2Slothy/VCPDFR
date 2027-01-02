# Writes src/officer_pieces.inc: what your officer can wear, piece by piece (src/officerlook.h).
#
#   1. Unpack the game's clothing lists with vicerpf (the game folder is only read):
#        vicerpf extract "<game>/packs.rpf/packs/base/data/character_kits_streamed.rpf" -o kits
#        vicerpf convert "<game>/packs.rpf/packs/base/data/character_kits_streamed.zmt" -o always
#   2. python tools/gen_officerlook.py kits always names.json...
#
# The uniform: what the game's own officers of each agency wear, so nobody walks round in another agency's shirt. The
# person: hair, beards and their colours from the list the game always has loaded. names.json: any files with the names of
# the game's clothing models in them (Kerosene's lists, https://github.com/ACDevkit/Kerosene, MIT); only words made from them
# are kept. No models, no pictures.
import collections
import glob
import json
import os
import re
import sys

from kitfile import Kit, joaat, name64

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'src', 'officer_pieces.inc')
BASE = joaat('base')
ROWS = ['Hat', 'Glasses', 'Shirt', 'Pants', 'Boots', 'Belt', 'Holster', 'Badge', 'NameTag', 'Vest', 'Gloves', 'Watch',
        'Headset', 'Mask', 'Hair', 'Beard', 'Mustache', 'HairColour']
SLOT = {joaat(n) if isinstance(n, str) else n: r for n, r in {
    'hats': 'Hat', 'helmets': 'Hat', 'shades': 'Glasses', 0xAA762282: 'Glasses', 'goggles': 'Glasses', 'shirts': 'Shirt',
    'tshirts': 'Shirt', 'fullbody': 'Shirt', 'neckwear': 'Shirt', 'pants': 'Pants', 'shorts': 'Pants', 'boots': 'Boots',
    'shoes': 'Boots', 0xCB9390D3: 'Belt', 'holstersleg': 'Holster', 'holstersshoulder': 'Holster', 'badges': 'Badge',
    0xF964BFB7: 'NameTag', 'armortorso': 'Vest', 0x62835DE4: 'Vest', 'patches': 'Vest', 'gilets': 'Vest',
    'gloves': 'Gloves', 'watches': 'Watch', 'headphones': 'Headset', 'wraps': 'Mask', 'hair': 'Hair',
    0x44D2709F: 'Beard', 0x1A19EE85: 'Mustache', 0x83BC550A: 'HairColour', 0x435C1AA9: 'HairColour'}.items()}
FULLBODY = joaat('fullbody')
COLOUR, STYLE, LENGTH, HAIRCOLOUR, SHADE, WHO = 0xE60617AE, 0xA9473AB4, 0xFE330559, 0x7B0E292D, 0xB28C2B3F, 0x3A57A0FC
COLOURS = ['', 'black', 'white', 'gray', 'red', 'blue', 'navy blue', 'green', 'olive', 'khaki', 'brown', 'beige', 'yellow',
           'orange', 'pink', 'purple', 'gold', 'silver']
COLOUR_OF = {joaat(c): c for c in COLOURS if c}
COLOUR_OF.update({joaat('grey'): 'gray', joaat('navy'): 'navy blue', joaat('heather_grey'): 'gray'})
# What a model is called, by the start of its name.
NAMES = [('hatcampaign', 'Campaign hat'), ('hatcapcasual', 'Cap'), ('helmetmotor', 'Motorcycle helmet'),
         ('helmettactical_mr1_002', 'Flight helmet'), ('helmettactical', 'Tactical helmet'), ('shadesaviators', 'Aviators'),
         ('shadeswrap', 'Wraparounds'), ('shadessquare', 'Square sunglasses'), ('shadesround', 'Round sunglasses'),
         ('shadessport', 'Sport sunglasses'), ('shades', 'Sunglasses'), ('specs', 'Glasses'), ('goggles', 'Goggles'),
         ('shirtduty_mr1_007', 'Riding shirt'), ('shirtduty', 'Duty shirt'), ('shirttactical', 'Combat shirt'),
         ('tshirtpolo', 'Polo shirt'), ('tshirt', 'T-shirt'), ('fullbodyflightsuit', 'Flight suit'),
         ('fullbodyboilersuit', 'Flight coveralls'), ('pantscargo', 'Cargo pants'), ('pantsduty', 'Duty pants'),
         ('pantstactical', 'Tactical pants'), ('shorts', 'Shorts'), ('bootsbiker', 'Riding boots'), ('bootswork', 'Work boots'),
         ('bootshiking', 'Hiking boots'), ('boots', 'Tactical boots'), ('shoes', 'Duty shoes'), ('beltattachmentpolice', 'Duty belt'),
         ('beltattachment', 'Tactical belt'), ('holstersleg', 'Leg holster'), ('holstersshoulder', 'Shoulder holster'),
         ('badge', 'Badge'), ('tagname', 'Name tag'), ('armortorsolaw', 'Light vest'), ('armortorsoswat_mr1_000', 'Heavy vest'),
         ('armortorsoswat', 'Patrol vest'), ('gilet', 'Life vest'), ('glovessports', 'Riding gloves'), ('gloves', 'Tactical gloves'),
         ('watchsports', 'Sports watch'), ('watch', 'Watch'), ('wrapneck', 'Neck gaiter'), ('wrap', 'Balaclava')]
ONLY = {'Badge': 'Badge', 'NameTag': 'Name tag', 'Headset': 'Headset', 'Watch': 'Watch'} # when the model has no name
HAIRS = {'buzzcut': 'Buzz cut', 'crew': 'Crew cut', 'caesar': 'Caesar cut', 'flattop': 'Flat top', 'quiff': 'Quiff', 'spiky': 'Spiky',
         'curtains': 'Curtains', 'pompadour': 'Pompadour', 'flow': 'Swept back', 'eartuck': 'Behind the ears', 'mullet': 'Mullet',
         'afro': 'Afro', 'cornrows': 'Cornrows', 'dreadlocks': 'Dreadlocks', 'boxbraid': 'Box braids', 'mohawk': 'Mohawk',
         'fohawk': 'Fauxhawk', 'topknot': 'Topknot', 'ponytail': 'Ponytail', 'bun': 'Bun', 'halfbun': 'Half bun', 'bob': 'Bob',
         'lob': 'Long bob', 'pixie': 'Pixie cut', 'pigtails': 'Pigtails', 'dutchbraid': 'Dutch braid', 'frenchbraid': 'French braid'}
BEARDS = {'goatee': 'Goatee', 'stubble': 'Stubble', 'full': 'Full beard', 'stache': 'Mustache and stubble', 'box': 'Boxed beard',
          'ducktail': 'Ducktail beard', 'vandyke': 'Van Dyke', 'bandholz': 'Long beard', 'imperial': 'Imperial', 'pencil': 'Thin beard'}
STACHES = {'chevron': 'Chevron', 'horseshoe': 'Horseshoe', 'hungarian': 'Hungarian'}
SHADES = [('black', 'Black', 4), ('brunette', 'Brunette', 10), ('blonde', 'Blond', 8), ('redhead', 'Ginger', 6), ('grey', 'Gray', 6)]
HAIR_OF = {joaat(a): b for a, b in HAIRS.items()}
BEARD_OF = {joaat(a): b for a, b in {**BEARDS, **STACHES}.items()}
WOMEN = {0x6D155A1B, 0x5C0BDD1F, 0x581034CE}
MEN = {0x1C2B2213, 0x69BF94F9, 0xEC8426CF}
# Cut for either and in the list that's always loaded: for the agencies that have none of their own. (sex, row, item, name)
EXTRA = [('f', 'Shirt', 0x77DA5FFB, 'Flight coveralls'), ('m', 'Shirt', 0x7354430C, 'Flight coveralls'),
         ('f', 'Vest', 0xF6B59A13, 'Light vest'), ('f', 'Vest', 0x4336720C, 'Patrol vest'), ('m', 'Vest', 0x32E13DF1, 'Light vest'),
         ('f', 'Headset', 0x2AF7EA55, 'Pilot headset'), ('m', 'Headset', 0x2095C5CD, 'Pilot headset'),
         ('f', 'Gloves', 0x14AB9757, 'Tactical gloves'), ('m', 'Gloves', 0x6798C8E9, 'Tactical gloves')]
TROOPERS = {0xCA1803977EEBCB17: ('hp', 'm', 'hp_m'), 0xB647837703BBC0BB: ('hp', 'f', 'hp_f')}


def always(path):
    """The list that's always loaded: item -> (parent, slot, tags, [(pack, tint, model hash, what it looks like)])."""
    text = open(path, encoding='utf-8').read()
    text = text[:text.index('<_0x9BCF5F90')]
    number = lambda s: int(s, 16) if s.startswith('0x') else int(s) if s.isdigit() else joaat(s)
    get = lambda name, s: re.search(r'<_0x%s[^>]*>(.*?)<' % name, s).group(1)
    out = {}
    for b in text.split('<Item type="_0xF795E8BA">')[1:]:
        looks = []
        for r in b.split('<Item type="_0x37E52277">')[1:]:
            model = int.from_bytes(bytes.fromhex(get('41ACF8EB', r)), 'little')
            looks.append((number(get('3EADDCD7', r)), number(get('46D26D93', r)), model,
                          repr((get('D689B17F', r), get('9D1000D8', r), re.search(r'<_0xB70A22C1.*?<_0x1D52BC91', r, re.S).group(0)))))
        tail = b[b.rfind('</_0xEBACF18C>') + 1:]
        tags = {}
        for k, v in re.findall(r'<_0x6098A50E>(.*?)</_0x6098A50E>\s*<_0x063FA3F2 n="\d+">(.*?)</_0x063FA3F2>', tail, re.S):
            tags[number(k)] = [number(x) for x in re.findall(r'<Item>(.*?)</Item>', v)]
        out[number(get('65121749', b))] = (number(get('080EEC39', b)), number(get('B53667BE', b)), tags, looks)
    return out


def plain(k):
    """A Kit's pieces with their tags as {tag: [values]}. One without a slot of its own goes where its parent goes."""
    def slot(i, deep=0):
        p, s = k.pieces[i][:2]
        return s if s or p not in k.pieces or deep > 8 else slot(p, deep + 1)
    return {i: (p, slot(i), {t[0x6098A50E]: t[0x063FA3F2] for t in tags}, looks) for i, (p, s, tags, looks) in k.pieces.items()}


def tone(argb):
    """The word for a piece's own colour."""
    r, g, b = argb >> 16 & 255, argb >> 8 & 255, argb & 255
    high, low = max(r, g, b), min(r, g, b)
    if high - low < 14:
        return 'black' if high < 62 else 'gray' if high < 190 else 'white'
    if b == high:
        return 'navy blue' if high < 100 else 'blue'
    if g == high:
        return 'olive' if high < 110 else 'green'
    if g < (r + b) / 2 - 8:
        return 'red'
    return 'brown' if high < 105 else 'khaki'


def family(item, all_):
    seen = []
    while item in all_ and item not in seen:
        seen.append(item)
        item = all_[item][0]
    return seen


def holder(item, pack, all_):
    """The item that has the piece's look: itself, or the parent it only recolours."""
    return next((i for i in family(item, all_) if any(l[0] == pack for l in all_[i][3])), item)


def describe(item, pack, all_, names):
    """(the model's name, its colour, what makes it different) or None: nothing to see."""
    tint = model = 0
    style = None
    colour = ''
    for i in family(item, all_):
        _, _, tags, looks = all_[i]
        if not colour and tags.get(COLOUR):
            colour = COLOUR_OF.get(tags[COLOUR][0], '')
        for l in looks:
            if l[0] == pack and not model:
                tint, model, style = tint or l[1], l[2], style or l[3]
    if not model:
        return None
    if not tint: # (its colour may be with another of its looks)
        tint = next((l[1] for i in family(item, all_) for l in all_[i][3] if l[1] & 0xFFFFFF), 0)
    if colour == 'yellow': # the stripe, not the cloth
        colour = ''
    if tint:
        if tint & 0xFFFFFF:
            colour = tone(tint)
    return names.get(model, ''), colour, (model, tint, style if not tint else '')


def called(row, model):
    name = next((n for start, n in NAMES if model.startswith(start)), ONLY.get(row))
    if name in ('Duty shirt', 'T-shirt', 'Combat shirt') and re.search('_long|_roll|_mid', model):
        name += ', long sleeves' if '_long' in model else ', rolled sleeves'
    return name


def main(kits, loaded, name_files):
    names = {}
    for f in name_files:
        for n in set(re.findall(r'[a-z0-9_]+_[mf][a-z]1_\d{3}[a-z0-9_]*', open(f, encoding='utf-8').read())):
            names[name64(n)] = n
    world = always(next(p for p in glob.glob(os.path.join(loaded, '**', '*'), recursive=True) if os.path.isfile(p)))
    src = open(os.path.join(HERE, '..', 'src', 'duty.cpp'), encoding='utf-8').read()
    models = {}
    for m in sorted(set(re.findall(r'"(s_[mf]_x_([a-z]{2})_[a-z]+_00)"', src))):
        if re.search('police|tactical', m[0]):
            models[name64(m[0])] = (m[1], m[0][2], m[0])
    models.update(TROOPERS)
    found = {}
    for p in glob.glob(os.path.join(kits, '**', '*.zkit'), recursive=True):
        key = int(os.path.basename(p)[:16], 16)
        if key in models:
            found[key] = Kit(open(p, 'rb').read())
    order = sorted(found, key=lambda k: models[k][2])
    pieces = {k: plain(found[k]) for k in order}
    # (sex, row, parts) -> the look
    looks = {}
    for k in order:
        dept, sex, _ = models[k]
        all_ = pieces[k]
        for _, worn, _ in found[k].outfits:
            by = collections.defaultdict(list)
            for item, pack in worn:
                if pack and item in all_ and all_[item][1] in SLOT:
                    by[SLOT[all_[item][1]]].append((item, pack))
            for row in ROWS[:14]:
                parts = tuple(sorted(by.get(row, []), key=lambda x: (all_[x[0]][1] != joaat('armortorso'), x)))
                if not parts:
                    continue
                main_ = parts[0]
                if row == 'Shirt':
                    main_ = max(parts, key=lambda x: ['neckwear', 'tshirts', 'shirts', 'fullbody'].index(
                        next(s for s in ('neckwear', 'tshirts', 'shirts', 'fullbody') if joaat(s) == all_[x[0]][1])))
                d = describe(main_[0], main_[1], all_, names)
                if not d or not called(row, d[0]):
                    continue
                # What goes with a shirt: the badge and the name tag sit where that shirt has them, a pair of pants with it.
                extra = tuple(x for r in ('Badge', 'NameTag', 'Pants') for x in by.get(r, [])[:1]) if row == 'Shirt' else ()
                # The same to look at, whichever of its ids it goes by; a shirt has its agency's badge with it.
                sig = (sex, row, dept if row == 'Shirt' else '',
                       tuple((describe(i, p, all_, names) or (0, 0, i))[1:] + (found[k].marks.get(i),) for i, p in parts))
                e = looks.setdefault(sig, {'sex': sex, 'row': row, 'name': called(row, d[0]), 'colour': d[1], 'parts': parts,
                                           'with': extra, 'slots': {i: (all_[i][1], holder(i, p, all_)) for i, p in parts + extra}, 'depts': set(), 'n': 0})
                e['depts'].add(dept)
                e['n'] += 1
                if len(extra) > len(e['with']) and e['parts'] == parts:
                    e['with'] = extra
                    e['slots'].update({i: (all_[i][1], holder(i, p, all_)) for i, p in extra})
    depts = sorted({m[0] for k, m in models.items() if k in found})
    for sex, row, item, name in EXTRA:
        pack = BASE
        d = describe(item, pack, world, names)
        looks[(sex, row, item)] = {'sex': sex, 'row': row, 'name': name, 'colour': d[1] if d else '', 'parts': ((item, pack),), 'with': (),
                                   'slots': {item: (world[item][1], holder(item, pack, world))}, 'depts': set(depts), 'n': 0}
    # The person: from the list that's always loaded.
    def person(row, sex, item, name, parts=None):
        parts = parts or ((item, BASE),)
        looks[(sex, row, item)] = {'sex': sex, 'row': row, 'name': name, 'colour': '', 'parts': parts, 'with': (),
                                   'slots': {i: (world[i][1], holder(i, p, world)) for i, p in parts}, 'depts': set(depts), 'n': 0}
    seen = set()
    shades = collections.defaultdict(dict)
    for item, (parent, slot, tags, ls) in world.items():
        row = SLOT.get(slot)
        ls = [l for l in ls if l[0] == BASE]
        if not ls or row not in ('Hair', 'Beard', 'Mustache', 'HairColour'):
            continue
        if row == 'HairColour':
            for s in tags.get(SHADE, []):
                if s not in (joaat('hair'), slot, 0x44D2709F):
                    shades[s].setdefault(slot, (item, tags))
            continue
        who = set(tags.get(WHO, []))
        style = next((s for s in tags.get(STYLE, []) if s in HAIR_OF or s in BEARD_OF), 0)
        name = HAIR_OF.get(style) if row == 'Hair' else BEARD_OF.get(style)
        if not name or not ls[0][2]:
            continue
        for sex, marks in (('m', MEN), ('f', WOMEN)):
            if who & marks and (sex != 'f' or row == 'Hair') and (sex, row, ls[0][2]) not in seen:
                seen.add((sex, row, ls[0][2]))
                person(row, sex, item, name)
    for word, name, most in SHADES:
        n = 0
        for s in sorted(shades):
            both = shades[s]
            hair = both.get(0x83BC550A)
            if hair and 0x435C1AA9 in both and joaat(word) in hair[1].get(HAIRCOLOUR, []) and n < most:
                n += 1
                for sex in 'mf':
                    parts = ((hair[0], BASE),) + (((both[0x435C1AA9][0], BASE),) if sex == 'm' else ())
                    person('HairColour', sex, hair[0], name, parts)
    # In the order they're gone through: by row, by name.
    rank = {n: i for i, n in enumerate(list(HAIRS.values()) + ['Stubble', 'Mustache and stubble', 'Thin beard', 'Goatee', 'Van Dyke',
                                       'Boxed beard', 'Full beard', 'Ducktail beard', 'Imperial', 'Long beard'] + [s[1] for s in SHADES])}
    rows = sorted(looks.values(), key=lambda e: (e['sex'] != 'm', ROWS.index(e['row']), rank.get(e['name'], 0), e['name'], e['colour'], -e['n'], e['parts']))
    count = collections.Counter()
    with open(OUT, 'w', encoding='utf-8', newline='\n') as o:
        o.write('// Made by tools/gen_officerlook.py from the game\'s own clothing lists: see officerlook.h.\n')
        o.write('const char* const kAgencies[] = {%s};\n' % ', '.join('"%s"' % d for d in depts))
        o.write('// The officers, and whose list has which piece loaded.\nconst Officer kOfficers[] = {\n')
        for k in order:
            o.write('    {0x%016Xull, "%s", %s}, // %s\n' % (k, models[k][0], 'true' if models[k][1] == 'f' else 'false', models[k][2]))
        o.write('};\nconst Piece kPieces[] = {\n')
        at, lines = 0, []
        for e in rows:
            parts = e['parts'] + e['with']
            if len(e['parts']) > 4:
                raise SystemExit('too many parts: %r' % e)
            masks = []
            for i, pack in parts:
                mask = [0, 0]
                for b, k in enumerate(order):
                    if i in pieces[k] or i in world:
                        mask[b // 64] |= 1 << b % 64
                masks.append((i in world, mask))
                o.write('    {0x%08X, 0x%08X, 0x%08X, 0x%08X, 0x%Xull, 0x%Xull},\n' % ((i, pack) + e['slots'][i] + (mask[0], mask[1])))
            bits = sum(1 << depts.index(d) for d in e['depts'])
            lines.append('    {Row::%s, %s, 0x%X, %d, %d, %d, "%s", "%s"},\n' % (
                e['row'], 'true' if e['sex'] == 'f' else 'false', bits, at, len(e['parts']), len(e['with']), e['name'], e['colour'].capitalize()))
            at += len(parts)
            count[(e['sex'], e['row'])] += 1
        o.write('};\nconst Look kLooks[] = {\n' + ''.join(lines) + '};\n')
        stray = sorted({(i, pieces[k][i][1]) for k in order for i, p in found[k].pieces.items() if not p[1] and pieces[k][i][1] in SLOT})
        o.write('// Pieces the game gives no slot of their own.\nconst Stray kStrays[] = {\n')
        o.write(''.join('    {0x%08X, 0x%08X},\n' % x for x in stray) + '};\n')
    print(len(order), 'officers,', len(rows), 'looks,', at, 'pieces')
    for s in 'mf':
        print(s, {r: count[(s, r)] for r in ROWS})


main(sys.argv[1], sys.argv[2], sys.argv[3:])
