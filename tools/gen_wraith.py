#!/usr/bin/env python3
"""Makes src/wraith_art.inc: what the Wraith ARS 2X look of the radar and the plate reader is drawn from (src/wraith.cpp).

    git clone https://github.com/WolfKnight98/wk_wars2x
    python tools/gen_wraith.py wk_wars2x BarlowCondensed-SemiBold.ttf > src/wraith_art.inc

The pictures and the sounds are Wraith ARS 2X's own (MIT, licenses/WraithARS2X-LICENSE.txt). The letters are outlines
from open fonts (licenses/Fonts-OFL.txt): Heebo and Segment7, which come with it, and Barlow Condensed for the plates
(fonts.google.com). Its own plate font isn't free to pass on, so it is not used. Needs ffmpeg and ffprobe.
"""
import struct
import subprocess
import sys
import zlib

ALPHABET = [chr(c) for c in range(33, 127) if chr(c) not in '"\\?'][:85]
HEEBO = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789raith."
SEGMENT = "0123456789HLd[]"
PLATE = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-"


def tables(b):
    n = struct.unpack(">H", b[4:6])[0]
    return {b[12 + 16 * i:16 + 16 * i].decode(): struct.unpack(">II", b[20 + 16 * i:28 + 16 * i]) for i in range(n)}


def cmap(b, at):
    n = struct.unpack(">H", b[at + 2:at + 4])[0]
    for i in range(n):
        o = at + struct.unpack(">HHI", b[at + 4 + 8 * i:at + 12 + 8 * i])[2]
        if struct.unpack(">H", b[o:o + 2])[0] != 4:
            continue
        seg = struct.unpack(">H", b[o + 6:o + 8])[0] // 2
        at_ = lambda k: o + 14 + 2 * seg * k + (2 if k else 0)
        get = lambda p: struct.unpack(">H", b[p:p + 2])[0]

        def find(ch):
            c = ord(ch)
            for s in range(seg):
                if c <= get(at_(0) + 2 * s):
                    start, delta, ro = get(at_(1) + 2 * s), get(at_(2) + 2 * s), get(at_(3) + 2 * s)
                    if c < start:
                        return 0
                    if not ro:
                        return (c + delta) & 0xFFFF
                    g = get(at_(3) + 2 * s + ro + 2 * (c - start))
                    return (g + delta) & 0xFFFF if g else 0
            return 0
        return find
    raise SystemExit("no character map")


def curve(out, p0, p1, p2, p3=None):
    n = 7
    for i in range(1, n + 1):
        t, u = i / n, 1 - i / n
        if p3 is None:
            out.append(tuple(u * u * a + 2 * u * t * c + t * t * d for a, c, d in zip(p0, p1, p2)))
        else:
            out.append(tuple(u ** 3 * a + 3 * u * u * t * c + 3 * u * t * t * d + t ** 3 * e for a, c, d, e in zip(p0, p1, p2, p3)))


def glyf(b, t, gid):
    long = struct.unpack(">h", b[t["head"][0] + 50:t["head"][0] + 52])[0]
    loca = t["loca"][0]
    a, z = struct.unpack(">II", b[loca + 4 * gid:loca + 4 * gid + 8]) if long else [2 * v for v in struct.unpack(">HH", b[loca + 2 * gid:loca + 2 * gid + 4])]
    if a == z:
        return []
    p = t["glyf"][0] + a
    n = struct.unpack(">h", b[p:p + 2])[0]
    p += 10
    if n < 0:
        out = []
        while True:
            flags, sub = struct.unpack(">HH", b[p:p + 4])
            p += 4
            if flags & 1:
                dx, dy = struct.unpack(">hh", b[p:p + 4])
                p += 4
            else:
                dx, dy = struct.unpack(">bb", b[p:p + 2])
                p += 2
            if flags & (8 | 64 | 128):
                raise SystemExit("a scaled part in a letter")
            out += [[(x + dx, y + dy) for x, y in c] for c in glyf(b, t, sub)]
            if not flags & 32:
                return out
    ends = struct.unpack(">%dH" % n, b[p:p + 2 * n])
    p += 2 * n
    p += 2 + struct.unpack(">H", b[p:p + 2])[0]
    count, flags = ends[-1] + 1, []
    while len(flags) < count:
        f = b[p]
        p += 1
        flags.append(f)
        if f & 8:
            flags += [f] * b[p]
            p += 1

    def axis(short, same):
        nonlocal p
        v, out = 0, []
        for f in flags:
            if f & short:
                v += b[p] if f & same else -b[p]
                p += 1
            elif not f & same:
                v += struct.unpack(">h", b[p:p + 2])[0]
                p += 2
            out.append(v)
        return out
    xs = axis(2, 16)
    ys = axis(4, 32)
    contours, first = [], 0
    for e in ends:
        pts = [((xs[i], ys[i]), flags[i] & 1) for i in range(first, e + 1)]
        first = e + 1
        full = []
        for i, (q, on) in enumerate(pts):
            full.append((q, on))
            r, on2 = pts[(i + 1) % len(pts)]
            if not on and not on2:
                full.append((((q[0] + r[0]) / 2, (q[1] + r[1]) / 2), 1))
        while not full[0][1]:
            full = full[1:] + full[:1]
        out, i = [full[0][0]], 1
        while i <= len(full):
            q, on = full[i % len(full)]
            if on:
                out.append(q)
                i += 1
            else:
                curve(out, out[-1], q, full[(i + 1) % len(full)][0])
                i += 2
        contours.append(out[:-1])
    return contours


def cff(b, at):
    """The letters of a CFF font without subroutine tricks beyond the plain ones."""
    def index(p):
        n = struct.unpack(">H", b[p:p + 2])[0]
        if not n:
            return [], p + 2
        s = b[p + 2]
        o = [int.from_bytes(b[p + 3 + s * i:p + 3 + s * i + s], "big") for i in range(n + 1)]
        base = p + 2 + s * (n + 1)
        return [b[base + o[i]:base + o[i + 1]] for i in range(n)], base + o[-1]

    def read(d):
        out, st, i = {}, [], 0
        while i < len(d):
            v = d[i]
            i += 1
            if v <= 21:
                if v == 12:
                    v = 1200 + d[i]
                    i += 1
                out[v], st = st, []
            elif v == 28:
                st.append(struct.unpack(">h", d[i:i + 2])[0])
                i += 2
            elif v == 29:
                st.append(struct.unpack(">i", d[i:i + 4])[0])
                i += 4
            elif v == 30:
                while (d[i] & 15) != 15 and d[i] >> 4 != 15:
                    i += 1
                i += 1
                st.append(0)
            elif v <= 246:
                st.append(v - 139)
            elif v <= 250:
                st.append((v - 247) * 256 + d[i] + 108)
                i += 1
            else:
                st.append(-(v - 251) * 256 - d[i] - 108)
                i += 1
        return out
    _, p = index(at + b[at + 2])
    tops, p = index(p)
    _, p = index(p)
    gsubr, p = index(p)
    top = read(tops[0])
    chars, _ = index(at + top[17][0])
    subr = []
    if 18 in top:
        size, off = top[18]
        priv = read(b[at + off:at + off + size])
        if 19 in priv:
            subr, _ = index(at + off + priv[19][0])
    bias = lambda s: 107 if len(s) < 1240 else 1131 if len(s) < 33900 else 32768

    def glyph(gid):
        out, st, pos, hints = [], [], [0, 0], [0]

        def move(dx, dy):
            pos[0] += dx
            pos[1] += dy
            out.append([tuple(pos)])

        def line(dx, dy):
            pos[0] += dx
            pos[1] += dy
            out[-1].append(tuple(pos))

        def bez(a, c, d, e, f, g):
            p0 = tuple(pos)
            p1 = (p0[0] + a, p0[1] + c)
            p2 = (p1[0] + d, p1[1] + e)
            p3 = (p2[0] + f, p2[1] + g)
            curve(out[-1], p0, p1, p2, p3)
            pos[:] = p3

        def run(d):
            i = 0
            while i < len(d):
                v = d[i]
                i += 1
                if v >= 32 or v == 28:
                    if v == 28:
                        st.append(struct.unpack(">h", d[i:i + 2])[0])
                        i += 2
                    elif v <= 246:
                        st.append(v - 139)
                    elif v <= 250:
                        st.append((v - 247) * 256 + d[i] + 108)
                        i += 1
                    elif v <= 254:
                        st.append(-(v - 251) * 256 - d[i] - 108)
                        i += 1
                    else:
                        st.append(struct.unpack(">i", d[i:i + 4])[0] / 65536)
                        i += 4
                    continue
                if v in (1, 3, 18, 23):
                    hints[0] += len(st) // 2
                elif v in (19, 20):
                    hints[0] += len(st) // 2
                    i += (hints[0] + 7) // 8
                elif v == 21:
                    move(*st[-2:])
                elif v == 22:
                    move(st[-1], 0)
                elif v == 4:
                    move(0, st[-1])
                elif v == 5:
                    for k in range(0, len(st), 2):
                        line(st[k], st[k + 1])
                elif v in (6, 7):
                    flat = v == 6
                    for k in st:
                        line(k, 0) if flat else line(0, k)
                        flat = not flat
                elif v == 8:
                    for k in range(0, len(st), 6):
                        bez(*st[k:k + 6])
                elif v in (30, 31):
                    flat, k = v == 31, 0
                    while len(st) - k >= 4:
                        a, c, d2, e = st[k:k + 4]
                        k += 4
                        last = st[k] if len(st) - k == 1 else 0
                        bez(a, 0, c, d2, last, e) if flat else bez(0, a, c, d2, e, last)
                        flat = not flat
                elif v == 10:
                    if run(subr[int(st.pop()) + bias(subr)]):
                        return True
                    continue
                elif v == 29:
                    if run(gsubr[int(st.pop()) + bias(gsubr)]):
                        return True
                    continue
                elif v == 11:
                    return False
                elif v == 14:
                    return True
                else:
                    raise SystemExit("a drawing command that isn't known: %d" % v)
                st.clear()
            return False
        run(chars[gid])
        return out
    return glyph


def font(path, letters):
    b = open(path, "rb").read()
    t = tables(b)
    upm = struct.unpack(">H", b[t["head"][0] + 18:t["head"][0] + 20])[0]
    find = cmap(b, t["cmap"][0])
    wide = struct.unpack(">H", b[t["hhea"][0] + 34:t["hhea"][0] + 36])[0]
    draw = cff(b, t["CFF "][0]) if "CFF " in t else lambda g: glyf(b, t, g)
    out = []
    for ch in letters:
        g = find(ch)
        if not g:
            raise SystemExit("%s has no %r" % (path, ch))
        adv = struct.unpack(">H", b[t["hmtx"][0] + 4 * min(g, wide - 1):][:2])[0]
        shape = [[(round(x * 1000 / upm), round(y * 1000 / upm)) for x, y in c] for c in draw(g)]
        clean = []
        for c in shape:
            c = [q for i, q in enumerate(c) if q != c[i - 1]]
            if len(c) >= 3:
                clean.append(c)
        out.append((ch, round(adv * 1000 / upm), clean))
    return out


def picture(path, frame):
    size = subprocess.check_output(["ffprobe", "-v", "error", "-show_entries", "stream=width,height", "-of", "csv=p=0", path], text=True)
    w, h = map(int, size.strip().split(",")[:2])
    d = subprocess.check_output(["ffmpeg", "-v", "error", "-threads", "1", "-i", path, "-f", "rawvideo", "-pix_fmt", "rgba", "-"])
    raw = bytearray(struct.pack("<HHB", w, h, 1 if frame else 0))
    grey = lambda i: (d[i] + d[i + 1] + d[i + 2]) / 3
    if not frame:  # its colour is one per line, only its light changes from dot to dot
        for y in range(h):
            row = range(4 * w * y, 4 * w * (y + 1), 4)
            mean = sum(grey(i) for i in row) / w
            raw += bytes(max(0, min(255, round(128 + 8 * (sum(d[i + c] for i in row) / w - mean)))) for c in range(3))
    for y in range(h):
        last = 0
        for x in range(w):
            v = round(grey(4 * (w * y + x)) / 2)
            raw.append((v - last) & 255)
            last = v
    if frame:
        for y in range(h):
            last = 0
            for x in range(w):
                v = d[4 * (w * y + x) + 3]
                raw.append((v - last) & 255)
                last = v
    return zlib.compress(bytes(raw), 9)[2:-4]


STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
        157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411,
        1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
        11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
SHIFT = [-1, -1, -1, -1, 2, 4, 6, 8]


def sound(path):
    d = subprocess.check_output(["ffmpeg", "-v", "error", "-threads", "1", "-i", path, "-f", "s16le", "-ac", "1", "-ar", "22050", "-"])
    s = struct.unpack("<%dh" % (len(d) // 2), d)
    pred, index, codes = 0, 0, []
    for v in s:
        step, diff = STEP[index], v - pred
        code = 8 if diff < 0 else 0
        diff = abs(diff)
        delta = step >> 3
        for bit, part in ((4, step), (2, step >> 1), (1, step >> 2)):
            if diff >= part:
                code |= bit
                diff -= part
                delta += part
        pred = max(-32768, min(32767, pred - delta if code & 8 else pred + delta))
        index = max(0, min(88, index + SHIFT[code & 7]))
        codes.append(code)
    codes += [0] * (len(codes) % 2)
    return struct.pack("<I", len(s)) + bytes(codes[i] | codes[i + 1] << 4 for i in range(0, len(codes), 2))


def text(name, data):
    data = struct.pack("<I", len(data)) + data
    data += b"\0" * (-len(data) % 4)
    out = []
    for i in range(0, len(data), 4):
        v = int.from_bytes(data[i:i + 4], "big")
        q = ""
        for _ in range(5):
            q = ALPHABET[v % 85] + q
            v //= 85
        out.append(q)
    whole = "".join(out)
    print("static const char* const %s[] = {" % name)
    for i in range(0, len(whole), 4000):
        part = whole[i:i + 4000]
        print("\n".join('    "%s"' % part[k:k + 115] for k in range(0, len(part), 115)) + ",")
    print("    nullptr};")


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(newline="\n", encoding="utf-8")
    nui = sys.argv[1] + "/nui/"
    print("// Made by tools/gen_wraith.py: don't edit. The pictures and sounds of Wraith ARS 2X, Copyright (c) 2020-2021 WolfKnight,\n"
          "// MIT (licenses/WraithARS2X-LICENSE.txt); outlines of letters from Heebo, Segment7 and Barlow Condensed, SIL Open Font\n"
          "// License 1.1 (licenses/Fonts-OFL.txt).")
    points, glyphs = [], []
    for k, (path, letters) in enumerate(((nui + "fonts/Heebo-Bold.ttf", HEEBO), (nui + "fonts/Segment7Standard.otf", SEGMENT), (sys.argv[2], PLATE))):
        for ch, adv, shape in font(path, letters):
            glyphs.append("{%d, '%s', %d, %d, %d}" % (k, ch, adv, len(points), len(shape)))
            for c in shape:
                points.append(len(c))
                for q in c:
                    points += q
    print("static const short kOutlines[] = {")
    for i in range(0, len(points), 26):
        print("    " + ",".join(map(str, points[i:i + 26])) + ",")
    print("};\nstatic const GlyphData kGlyphs[] = { // font, letter, how far to the next, where its outlines start, how many")
    for i in range(0, len(glyphs), 5):
        print("    " + ", ".join(glyphs[i:i + 5]) + ",")
    print("};")
    for name, f, frame in (("kFrame", "frame", 1), ("kBack", "bg", 0), ("kBackLeft", "bg_left", 0), ("kBackRight", "bg_right", 0),
                           ("kReaderFrame", "pr_frame", 1), ("kReaderBack", "pr_bg", 0)):
        text(name, picture(nui + "images/%s.png" % f, frame))
    for name, f in (("kSoundOn", "xmit_on"), ("kSoundOff", "xmit_off"), ("kSoundBeep", "beep"), ("kSoundFront", "front"),
                    ("kSoundRear", "rear"), ("kSoundClosing", "closing"), ("kSoundAway", "away"), ("kSoundHit", "plate_hit")):
        text(name, sound(nui + "sounds/%s.ogg" % f))


main()
