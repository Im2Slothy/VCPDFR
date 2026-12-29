# Writes src/pedlooks.inc: what the pieces people wear look like in words ("red tank top"), for BOLOs and dispatch.
#
#   1. Unpack the game's clothing lists with vicerpf (the game folder is only read):
#        vicerpf extract "<game>/packs.rpf/packs/base/data/character_kits_streamed.rpf" -o kits
#   2. python tools/gen_pedlooks.py kits
#
# A list has every piece one kind of person can wear: its id, the slot it goes in and the game's own tags for it, which
# name its style and its main colour. Only the words are kept: no models, no pictures.
import collections
import glob
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'src', 'pedlooks.inc')
UNPACK = struct.unpack_from


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


# ---- Reading a list ----
def pieces(b):
    """(id, slot, {tag: [values]}) of every piece."""
    head = UNPACK('<24I', b)
    blocks, i = [], head[14] & 0xFFFFFFF
    while len(blocks) < 64:
        kind, size, at = UNPACK('<IIQ', b, i)
        if not 0x50000000 <= at < 0x60000000 or not size:
            break
        blocks.append((kind, size, at & 0xFFFFFFF))
        i += 16

    def where(p):
        k = p & 0xFFFFF
        return blocks[k - 1][2] + (p >> 20) if 0 < k <= len(blocks) else None

    for kind, size, at in blocks:
        if kind != 0xF795E8BA:
            continue
        for r in range(at, at + size, 88):
            tags, m = {}, where(UNPACK('<Q', b, r + 48)[0])
            for e in range(UNPACK('<H', b, r + 56)[0] if m is not None else 0):
                key, _, count = UNPACK('<III', b, m + e * 24)
                v = where(UNPACK('<Q', b, m + e * 24 + 16)[0])
                tags[key] = list(UNPACK('<%dI' % count, b, v)) if v is not None and count < 4096 else []
            yield UNPACK('<I', b, r)[0], UNPACK('<I', b, r + 24)[0], tags


# ---- The words ----
# Where on the body, and which piece is said when several are worn there (the highest: a jacket hides the shirt).
AREAS = ['Skip', 'Top', 'Bottom', 'Whole', 'Feet', 'Hat', 'Eyes', 'Mask', 'Bag', 'Hair', 'HairColour', 'Beard', 'Head',
         'Hands', 'Under']
KINDS = []       # (area, rank, words)
KIND_AT = {}


def kind(area, rank, words):
    k = (area, rank, words)
    if k not in KIND_AT:
        KIND_AT[k] = len(KINDS)
        KINDS.append(k)
    return KIND_AT[k]


# slot: (area, rank, words when the style isn't in the list, {style: words or (rank, words)}). '' = nothing is said.
SLOTS = {
    'gilets': ('Top', 90, 'vest', {'lifevest': 'life vest', 'biker': 'biker vest', 'hivis': 'high-visibility vest',
                                   'tactical': 'tactical vest'}),
    'jackets': ('Top', 80, 'jacket', {
        'suit': 'suit jacket', 'denim': 'denim jacket', 'blazer': 'blazer', 'cardigan': 'cardigan',
        'track': 'track jacket', 'bomber': 'bomber jacket', 'biker': 'biker jacket', 'robe': 'robe',
        'baseball': 'baseball jacket'}),
    'hoodies': ('Top', 70, 'hoodie', {}),
    'sweatshirts': ('Top', 60, 'sweatshirt', {'turtleneck': 'turtleneck'}),
    'shirts': ('Top', 50, 'shirt', {'dress': 'dress shirt', 'blouse': 'blouse', 'crop': 'cropped shirt',
                                    'cropped': 'cropped shirt'}),
    'tshirts': ('Top', 40, 't-shirt', {'polo': 'polo shirt', 'crop': 'crop top', 'offshoulder': 'off-shoulder top',
                                       'blouse': 'blouse', 'scrubs': 'scrubs top'}),
    'tanktops': ('Top', 30, 'tank top', {'cropped': 'crop top'}),
    'basetops': ('Top', 20, 'sports top', {'tights': 'tight top', 'crew': 'undershirt', 'casual': 'undershirt'}),
    'bras': ('Top', 10, '', {'bikini': 'bikini top', 'sports': 'sports bra'}),
    'pants': ('Bottom', 50, 'pants', {
        'jeans': 'jeans', 'dress': 'dress pants', 'track': 'track pants', 'cargo': 'cargo pants',
        'leggings': 'leggings', 'tactical': 'tactical pants', 'work': 'work pants', 'scrubs': 'scrubs'}),
    'shorts': ('Bottom', 40, 'shorts', {'swim': 'swim shorts', 'jeans': 'denim shorts', 'cargo': 'cargo shorts',
                                        'board': 'board shorts', 'hotpants': 'hot pants'}),
    'skirts': ('Bottom', 45, 'skirt', {}),
    'undies': ('Bottom', 10, '', {'swimming': 'swimsuit bottoms'}),
    'dress': ('Whole', 50, 'dress', {'jumpsuit': 'jumpsuit', 'romper': 'romper', 'hospital': 'hospital gown'}),
    'swimsuit': ('Whole', 20, 'one-piece swimsuit', {}),
    'fullbody': ('Whole', 60, '', {'overalls': 'overalls', 'romper': 'romper', 'scuba': 'wetsuit',
                                   'bodysuit': 'bodysuit'}),
    'shoes': ('Feet', 50, 'shoes', {'sneakers': 'sneakers', 'canvas': 'sneakers', 'flipflops': 'flip-flops',
                                    'sandals': 'sandals', 'loafers': 'loafers', 'clogs': 'clogs',
                                    'slippers': 'slippers', 'tactical': 'boots'}),
    'boots': ('Feet', 60, 'boots', {'cowboy': 'cowboy boots', 'work': 'work boots'}),
    'hats': ('Hat', 50, 'hat', {'capcasual': 'cap', 'visor': 'visor', 'bucket': 'bucket hat', 'beanie': 'beanie',
                                'fedora': 'fedora', 'cowboy': 'cowboy hat', 'flatcap': 'flat cap', 'sun': 'sun hat',
                                'safety': 'hard hat', 'boater': 'straw hat'}),
    'helmets': ('Hat', 60, 'helmet', {}),
    'bandanas': ('Hat', 30, 'headband', {'pirate': 'bandana'}),
    'wraps': ('Mask', 50, '', {'bandana': 'bandana', 'balaclava': 'balaclava', 'neckgaiter': 'neck gaiter'}),
    'masks': ('Mask', 60, 'mask', {'surgical': 'surgical mask', 'gas': 'gas mask', 'diving': 'diving mask'}),
    'shades': ('Eyes', 50, 'sunglasses', {}),
    0xAA762282: ('Eyes', 40, 'glasses', {'safety': 'safety glasses'}),
    'goggles': ('Eyes', 60, 'goggles', {}),
    'backpacks': ('Bag', 60, 'backpack', {}),
    0xCB9390D3: ('Bag', 40, '', {'fannypack': 'fanny pack'}),
    'hair': ('Hair', 50, 'hair', {
        'ponytail': 'ponytail', 'dreadlocks': 'dreadlocks', 'bun': 'bun', 'halfbun': 'bun', 'topknot': 'topknot',
        'afro': 'afro', 'mullet': 'mullet', 'cornrows': 'cornrows', 'buzzcut': 'buzz cut', 'pigtails': 'pigtails',
        'mohawk': 'mohawk', 'bob': 'bob', 'receding': 'receding hair'}),
    'haircaps': ('Hair', 10, '', {}),
    'haircolor': ('HairColour', 50, 'colour', {}),
    'beard': ('Beard', 50, 'beard', {'full': 'full beard', 'goatee': 'goatee', 'stubble': 'stubble'}),
    'chops': ('Beard', 30, 'sideburns', {}),
    'stubble': ('Beard', 20, 'stubble', {}),
    'heads': ('Head', 50, 'head', {}),
}
MUSTACHE = 'mustache'
SLOTS[MUSTACHE] = ('Beard', 40, 'mustache', {})
STYLE, KIND, COLOUR = joaat('style'), 0x2D497CDB, 0xE60617AE
MOTIF, WHAT, HAIRCOLOUR, LENGTH, HEAD, RACE = 0x0D59B0CA, 0x002F77D9, 0x7B0E292D, 0xFE330559, 0x4BFD27DD, joaat('ethnicity')
WHO = 0x3A57A0FC
COLOURS = ['', 'black', 'white', 'gray', 'red', 'blue', 'navy blue', 'green', 'olive', 'khaki', 'brown', 'beige',
           'cream', 'yellow', 'orange', 'pink', 'purple', 'gold', 'silver']
COLOUR_OF = {joaat(c): i for i, c in enumerate(COLOURS) if c}
COLOUR_OF.update({joaat('grey'): 3, joaat('heather_grey'): 3, joaat('navy'): 6})
HAIR = ['', 'black', 'brown', 'blond', 'red', 'gray', 'dyed', 'bleached']
HAIR_OF = {joaat(n): i for n, i in (('black', 1), ('brunette', 2), ('blonde', 3), ('redhead', 4), ('grey', 5),
                                    ('dyed', 6), ('bleached', 7))}
RACES = ['', 'white', 'Black', 'Hispanic', 'Asian', 'Middle Eastern']
RACE_OF = {joaat(n): i for n, i in (('cau', 1), ('caucasian', 1), ('afr', 2), ('lat', 3), ('latino', 3), ('asi', 4),
                                    ('asian', 4), ('mea', 5))}
LENGTHS = {joaat('short'): 1, joaat('medium'): 2, joaat('long'): 3, joaat('shaved'): 4}
PATTERNED, STRIPED, CAMO = 0x20, 0x40, 0x80


def heads(names):
    """hash of a head's name -> (race, age): head_mr1_cau_083_y_full is a young white man's."""
    out = {}
    for race, r in (('cau', 1), ('afr', 2), ('lat', 3), ('asi', 4), ('mea', 5), ('ind', 0), ('gen', 0)):
        for body in ('mr1', 'fr1', 'mo1', 'fo1'):
            for n in range(400):
                for age, a in (('y', 1), ('m', 2), ('o', 3)):
                    out[joaat('head_%s_%s_%03d_%s_full' % (body, race, n, age))] = (r, a)
    return out


def main():
    lists = sorted(glob.glob(os.path.join(sys.argv[1], '**', '*.zkit'), recursive=True))
    slots = {(s if isinstance(s, int) else joaat(s)): v for s, v in SLOTS.items()}
    named = heads(None)
    animal = {joaat('animal')}
    table, count, other = {}, collections.Counter(), collections.Counter()
    for f in lists:
        with open(f, 'rb') as h:
            b = h.read()
        for item, slot, tags in pieces(b):
            if item in table or slot not in slots or set(tags.get(WHO, [])) == animal:
                continue
            area, rank, words, styles = slots[slot]
            by = {joaat(s): w for s, w in styles.items()}
            style = [by[s] for s in tags.get(STYLE, []) if s in by]
            words = style[0] if style else words
            first = lambda t, m: next((m[v] for v in tags.get(t, []) if v in m), 0)
            look = first(COLOUR, COLOUR_OF)
            if area == 'Eyes' and slot == 0xAA762282 and joaat('sunglasses') in tags.get(WHAT, []):
                words = 'sunglasses'
            if area in ('Eyes', 'Beard'):
                look = 0
            elif area == 'HairColour':
                look = first(HAIRCOLOUR, HAIR_OF)
            elif area == 'Hair':
                look = first(LENGTH, LENGTHS)
            elif area == 'Head':
                race, age = next((named[v] for v in tags.get(HEAD, []) if v in named), (0, 0))
                look = (race or first(RACE, RACE_OF) or first(STYLE, RACE_OF)) | age << 3
            else:
                motif = tags.get(MOTIF, [])
                if joaat('camouflage') in tags.get(WHAT, []):
                    look |= CAMO
                elif joaat('striped') in motif:
                    look |= STRIPED
                elif joaat('patterned') in motif:
                    look |= PATTERNED
            table[item] = (kind(area, rank, words), look)
            count[area] += 1
            other[area] += look != 0
    # A piece that isn't in the lists is still known by the slot it's worn in, without a colour.
    plain = sorted((slot, kind(area, rank, words)) for slot, (area, rank, words, _) in slots.items())
    with open(OUT, 'w', newline='\n', encoding='utf-8') as o:
        o.write('// Written by tools/gen_pedlooks.py from the game\'s own clothing lists: change that, not this.\n')
        o.write('// %d pieces people can wear.\n' % len(table))
        o.write('const char* const kColours[] = {%s};\n' % ', '.join('"%s"' % c for c in COLOURS))
        o.write('const char* const kHairColours[] = {%s};\n' % ', '.join('"%s"' % c for c in HAIR))
        o.write('const char* const kRaces[] = {%s};\n' % ', '.join('"%s"' % c for c in RACES))
        o.write('const Kind kKinds[] = {\n')
        for area, rank, words in KINDS:
            o.write('    {Area::%s, %d, "%s"},\n' % (area, rank, words))
        o.write('};\n// What a piece that isn\'t listed is called, by the slot it is worn in.\n')
        o.write('const Slot kSlots[] = {%s};\n' % ', '.join('{0x%08Xu, %d}' % x for x in plain))
        o.write('// The piece, its kind, its colour (a head: background and age).\nconst Piece kPieces[] = {\n')
        row = ''
        for item in sorted(table):
            cell = '{0x%08Xu, %d, %d},' % ((item,) + table[item])
            if len(row) + len(cell) > 116:
                o.write('    ' + row.strip() + '\n')
                row = ''
            row += ' ' + cell
        o.write('    ' + row.strip() + '\n};\n')
    print(len(lists), 'lists,', len(table), 'pieces,', len(KINDS), 'kinds')
    print({a: '%d of %d with a colour' % (other[a], count[a]) for a in count})


main()
