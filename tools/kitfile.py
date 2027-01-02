"""Reads the game's clothing lists (.zkit, unpacked with vicerpf). One list is one kind of person: every piece they can wear
and the outfits the game dresses them in. The file is named after the ped model (its 64-bit name hash).

The file describes itself: a table of record layouts, a table of blocks, and references into those blocks."""
import struct

MASK = (1 << 64) - 1
BASE = 0x50000000
WIDTH = {0x11: 1, 0x60: 1, 0x14: 4, 0x15: 4, 0x21: 4, 0x4A: 4, 0x65: 4, 0x4F: 8, 0x07: 8, 0x5C: 16, 0x71: 24}


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def name64(s):
    """The game's 64-bit name hash (MurmurHash3 x64 128, the low half): game::modelKey in src/game.cpp."""
    d = s.lower().encode()
    a, b, c1, c2 = 0, 0, 0x87C37B91114253D5, 0x4CF5AD432745937F
    rot = lambda x, r: ((x << r) | (x >> (64 - r))) & MASK
    whole = len(d) // 16 * 16
    for i in range(0, whole, 16):
        x, y = struct.unpack_from('<QQ', d, i)
        a ^= rot(x * c1 & MASK, 31) * c2 & MASK
        a = ((rot(a, 27) + b) * 5 + 0x52DCE729) & MASK
        b ^= rot(y * c2 & MASK, 33) * c1 & MASK
        b = ((rot(b, 31) + a) * 5 + 0x38495AB5) & MASK
    x, y = struct.unpack('<QQ', d[whole:].ljust(16, b'\0'))
    b ^= rot(y * c2 & MASK, 33) * c1 & MASK
    a ^= rot(x * c1 & MASK, 31) * c2 & MASK
    a, b = a ^ len(d), b ^ len(d)
    a = (a + b) & MASK
    b = (b + a) & MASK

    def mix(k):
        k = (k ^ k >> 33) * 0xFF51AFD7ED558CCD & MASK
        k = (k ^ k >> 33) * 0xC4CEB9FE1A85EC53 & MASK
        return k ^ k >> 33
    return (mix(a) + mix(b)) & MASK


def look(a):
    """The materials and textures of a piece: two pieces with the same model and the same of these look the same."""
    return repr((a.get(0xD689B17F), a.get(0x9D1000D8), a.get(0xB70A22C1)))


class Kit:
    def __init__(self, data):
        self.d = d = data
        if d[0x10:0x14] != b'0DRP':
            raise ValueError('not a clothing list')
        root, = struct.unpack_from('<I', d, 0x20)
        layouts, _, blocks = struct.unpack_from('<QQQ', d, 0x28)
        n_layouts, _, n_blocks = struct.unpack_from('<HHH', d, 0x48)
        self.layout = {}
        for i in range(n_layouts):
            o = layouts - BASE + i * 32
            at, size = struct.unpack_from('<QI', d, o + 16)
            count, = struct.unpack_from('<H', d, o + 30)
            fields = []
            for k in range(count):
                q = at - BASE + k * 16
                name, offset, kind = struct.unpack_from('<IIB', d, q)
                other, extra = struct.unpack_from('<HI', d, q + 10)
                fields.append((name, offset, kind, other, extra))
            self.layout[struct.unpack_from('<I', d, o)[0]] = (size, fields)
        self.block = [struct.unpack_from('<IIQ', d, blocks - BASE + i * 16) for i in range(n_blocks)]
        kind, _, at = self.block[root - 1]
        root = self.record(kind, at - BASE)
        # marks: what tells an agency's own version of a piece apart (its patches).
        # item -> (parent item, slot, tags, [(pack, tint, model hash, what it looks like)])
        self.pieces, self.outfits, self.marks = {}, [], {}
        for group in root.get(0x05269A03, []):
            for p in group[0x593BC9C3]:
                looks = [(r[0x3EADDCD7], r[0x46D26D93], r[0xE7CB9E1B][0x41ACF8EB], look(r[0xE7CB9E1B])) for r in p[0xEBACF18C]]
                self.pieces[p[0x65121749]] = (p[0x080EEC39], p[0xB53667BE], p[0x12F85293], looks)
                self.marks[p[0x65121749]] = p[0xE13EBAF8]
        for group in root.get(0x9BCF5F90, []):
            for o in group[0x593BC9C3]:
                self.outfits.append((o[0x65121749], [(e[0x65121749], e[0x3EADDCD7]) for e in o[0xFB5BB20D]], o.get(0x3CBA3FE6)))

    def where(self, ref):
        i = (ref & 0xFFFFF) - 1
        if not ref or not 0 <= i < len(self.block):
            return None, None
        return self.block[i][0], self.block[i][2] - BASE + (ref >> 20)

    def record(self, kind, o):
        fields = self.layout[kind][1]
        return {f[0]: self.value(f, o + f[1], fields) for f in fields if f[0] != 0x100}

    def width(self, f):
        return self.layout[f[4]][0] if f[2] == 0x05 else WIDTH[f[2]]

    def value(self, f, o, fields):
        d, (_, _, kind, other, extra) = self.d, f
        if kind == 0x05:
            return self.record(extra, o)
        if kind in (0x50, 0x5C):
            e = fields[other]
            count, at = extra, o
            if kind == 0x5C:
                count, _, ref = struct.unpack_from('<IIQ', d, o)
                at = self.where(ref)[1]
            return [] if at is None else [self.value(e, at + k * self.width(e), fields) for k in range(count)]
        if kind == 0x71:
            ref, count = struct.unpack_from('<QH', d, o + 8)
            t, at = self.where(ref)
            return [] if at is None else [self.record(t, at + k * self.layout[t][0]) for k in range(count)]
        if kind == 0x07:
            t, at = self.where(struct.unpack_from('<Q', d, o)[0])
            return self.record(t, at) if t in self.layout else None
        if kind in (0x11, 0x60):
            return d[o]
        return struct.unpack_from({0x4F: '<Q', 0x14: '<i', 0x21: '<f'}.get(kind, '<I'), d, o)[0]
