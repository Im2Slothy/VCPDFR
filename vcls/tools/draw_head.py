"""Draws the siren control head: assets/head/{big,small}/*.png, and where each picture goes, src/headlayout.h.

    python tools/draw_head.py            (needs Pillow and numpy, and Windows' Arial Black)
    python tools/draw_head.py lever t3   only these again, where they are

Coordinates are pixels of a head 1052 wide, its corner at (X0, Y0). Everything is drawn here, nothing is a photo."""
import os
import pathlib
import sys
from multiprocessing import Pool

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
CASE = (118, 102, 1060, 564)  # the case, and a margin of 4
S = 3  # drawn this much larger, then made smaller
FONT = "C:/Windows/Fonts/ariblk.ttf"


def use(x, y, w, h):
    """What is drawn from now on is this part of the head: small parts are drawn alone, which is much faster."""
    global X0, Y0, W, H, xx, yy
    X0, Y0, W, H = x, y, w, h
    yy, xx = np.mgrid[0:H * S, 0:W * S].astype(np.float32)
    xx, yy = (xx + 0.5) / S + X0, (yy + 0.5) / S + Y0


def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def inside(x0, y0, x1, y1, r):
    """How far inside a round-cornered rectangle each pixel is (negative: outside)."""
    qx = np.abs(xx - (x0 + x1) / 2) - ((x1 - x0) / 2 - r)
    qy = np.abs(yy - (y0 + y1) / 2) - ((y1 - y0) / 2 - r)
    return r - (np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0))


def cover(d):
    return np.clip(d * S + 0.5, 0, 1)


class Canvas:
    def __init__(self):
        self.at = X0, Y0
        self.rgb = np.zeros((H * S, W * S, 3), np.float32)
        self.a = np.zeros((H * S, W * S), np.float32)

    def put(self, mask, colour, opacity=1.0):
        """COLOUR (a number, a triple or an array) over what is there, where MASK (0 to 1) says."""
        m = np.clip(mask * opacity, 0, 1)
        c = np.asarray(colour, np.float32)
        if c.ndim == 2:
            c = c[..., None]
        a = m + self.a * (1 - m)
        w = np.where(a > 0, m / np.maximum(a, 1e-6), 0)[..., None]
        self.rgb = self.rgb * (1 - w) + c * w
        self.a = a

    def add(self, part):
        """A smaller canvas over this one, where it belongs."""
        l, t = (part.at[0] - self.at[0]) * S, (part.at[1] - self.at[1]) * S
        h, w = part.a.shape
        m = part.a[..., None]
        here = self.rgb[t:t + h, l:l + w]
        here[:] = here * (1 - m) + part.rgb * m

    def image(self):
        return Image.fromarray(np.dstack([np.clip(self.rgb, 0, 255), self.a * 255]).astype(np.uint8), "RGBA")


def drawn(paint):
    """A mask PAINT draws with an ImageDraw, given a function from head coordinates to its own."""
    im = Image.new("L", (W * S, H * S), 0)
    paint(ImageDraw.Draw(im), lambda *p: [((x - X0) * S, (y - Y0) * S) for x, y in zip(p[::2], p[1::2])])
    return np.asarray(im, np.float32) / 255


def blurred(mask, r):
    return np.asarray(Image.fromarray((np.clip(mask, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r * S)),
                      np.float32) / 255


def polygon(*p):
    return drawn(lambda d, at: d.polygon(at(*p), fill=255))


def line(width, *p, closed=False):
    def paint(d, at):
        q = at(*p)
        if closed:
            q += q[:2]
        d.line(q, fill=255, width=round(width * S), joint="curve")
        for x, y in (q[0], q[-1]):
            r = width * S / 2
            d.ellipse((x - r, y - r, x + r, y + r), fill=255)
    return drawn(paint)


def words(text, cx, cy, size=17.0, most=70):
    """TEXT on the line CY, its middle at CX, squeezed when it is wider than MOST."""
    font = ImageFont.truetype(FONT, round(size * S))
    w, up, low = round(font.getlength(text)), round(size * S), round(size * S * 0.3)
    im = Image.new("L", (w + 2 * S, up + low), 0)
    ImageDraw.Draw(im).text((S, up), text, fill=255, font=font, anchor="ls")
    if w > most * S:
        im = im.resize((most * S, im.height), Image.LANCZOS)
    out = Image.new("L", (W * S, H * S), 0)
    out.paste(im, (round((cx - X0) * S - im.width / 2), round((cy - Y0) * S) - up))
    return np.asarray(out, np.float32) / 255


def curve(*p, n=24):
    """Points along cubic Bezier curves through p0 c c p1 c c p2..."""
    p = np.array(p, float).reshape(-1, 2)
    out = [tuple(p[0])]
    for i in range(0, len(p) - 1, 3):
        a, b, c, d = p[i:i + 4]
        for t in np.linspace(0, 1, n)[1:]:
            out.append(tuple(a * (1 - t) ** 3 + 3 * b * t * (1 - t) ** 2 + 3 * c * t * t * (1 - t) + d * t ** 3))
    return [v for q in out for v in q]


# ---- What is printed on the keys, as masks around a key's middle ----
def two(a, b):
    return lambda x, y: np.maximum(words(a, x, y - 3.5), words(b, x, y + 21))


def one(a):
    return lambda x, y: words(a, x, y + 6.5)


def under(icon, a):
    return lambda x, y: np.maximum(icon(x, y - 10), words(a, x, y + 26))


def antenna(x, y):
    m = line(2.4, x, y - 16, x, y + 6)
    for i, w in enumerate((2.6, 4.6, 6.4)):
        m = np.maximum(m, line(2.4, x - w, y - 8 + 5 * i, x + w, y - 8 + 5 * i))
    m = np.maximum(m, np.maximum(line(2.2, x, y + 5, x - 5.5, y + 15), line(2.2, x, y + 5, x + 5.5, y + 15)))
    for i in range(3):
        for way in (-1, 1):
            p = [v for t in np.linspace(-1, 1, 16) for v in (x + way * (12.5 + 4.8 * i - (3 + i) * t * t), y - 3 + (8 + 2.4 * i) * t)]
            m = np.maximum(m, line(2.3, *p))
    return m


def handsfree(x, y):
    p = curve(-10, 16, -11, 10, -12, 7, -14, 3, -17, -3, -20, -6, -20, -9, -18, -11, -15, -8, -13, -4, -13, -8, -15, -13, -12, -14,
              -9, -14, -9, -9, -7, -6, -7, -10, -8, -17, -4, -17, 0, -17, -1, -10, 0, -6, 1, -10, 1, -16, 5, -15,
              8, -14, 6, -8, 6, -4, 10, -7, 15, -11, 18, -7, 18, -4, 10, 2, 8, 8, 7, 12, 6, 14, 6, 16, 1, 17, -5, 17, -10, 16)
    p = [v + (x, y)[i % 2] for i, v in enumerate(p)]
    gap = line(6, x - 19, y - 14, x + 18, y + 12)
    return np.maximum(line(2.4, *p, closed=True) * (1 - gap), line(2.8, x - 19, y - 14, x + 18, y + 12))


def wail(x, y):
    t = np.linspace(0, 1, 90)
    up = np.tanh(1.5 * np.sin(-0.35 + t * (4 * np.pi + 0.55))) / np.tanh(1.5)
    return line(3.0, *[v for a, b in zip(t, up) for v in (x - 29 + 58 * a, y - 11.5 * b)])


def yelp(x, y):
    m = np.zeros_like(xx)
    for i in range(3):
        l = x - 28 + 19 * i
        m = np.maximum(m, line(2.8, *curve(l, y + 10, l + 10, y + 12, l + 16, y, l + 17, y - 12), l + 17, y + 9))
    return m


def pointing(x, y):
    hand = [-8.7, -12.3, -5.5, -14, -1.3, -13, 6.3, -7.3, 14.7, -8, 20.7, -3.3, 22, 3.7, 15.6, 8, 15.6, 13.3, 11.3, 17.7, 4.7, 17.7,
            -0.3, 14.7, -4.7, 9.3, -6, 5.3, -1.3, 2, 0.7, -1.3, -7.7, -9]
    m = line(2.4, *[v + (x, y)[i % 2] for i, v in enumerate(hand)], closed=True)
    for a, b, c, d in ((-4.5, 7.5, 6, 1.5), (-2.5, 11.5, 10, 4.8), (1.5, 15.5, 13.5, 8.6)):
        m = np.maximum(m, line(2.0, *curve(x + a, y + b, x + a + 4, y + b - 5, x + c - 3, y + d - 1, x + c, y + d)))
    for i in range(2):
        m = np.maximum(m, line(3.2, x - 19 + 6 * i, y - 13, x - 18.5 + 6 * i, y - 5))
    return m


def bugle(x, y):
    m = polygon(*[v + (x, y)[i % 2] for i, v in enumerate(
        [-24, -15] + curve(-24, -15, -17, -5, -10, -4, 0, -4) + [20, -4, 20, -6, 24, -6, 24, 4, 20, 4, 20, 2, 0, 2] +
        curve(0, 2, -10, 2, -17, 4, -24, 15))])
    return np.maximum(m, line(3.4, *[v for t in np.linspace(0, 2 * np.pi, 40) for v in (x + 1 + 13 * np.cos(t), y + 6 + 7 * np.sin(t))]))


def beam(x, y, way):
    lamp = polygon(*[v for t in np.linspace(-np.pi / 2, np.pi / 2, 30) for v in (x + way * (2 + 27 * np.cos(t)), y + 15 * np.sin(t))])
    face = line(2.2, *[v for t in np.linspace(-1, 1, 20) for v in (x - way * (3.5 + 3 * (1 - t * t)), y + 14.5 * t)])
    m = np.maximum(lamp, face)
    for i in range(5):
        m = np.maximum(m, line(2.2, x - way * 26, y - 14 + 7 * i, x - way * (7 if i in (0, 4) else 9), y - 14 + 7 * i))
    return m


def beams(x, y):
    m = np.zeros_like(xx)
    for c in (x - 15.5, x + 15):
        m = np.maximum(m, polygon(*[v for t in np.linspace(0, np.pi, 30) for v in (c + 12 * np.cos(t), y + 1 + 21 * np.sin(t) ** 0.85)]))
        m = np.maximum(m, line(2.0, *[v for t in np.linspace(-1, 1, 20) for v in (c + 11.5 * t, y - 3.5 + 1.8 * t * t)]))
        for i in range(5):
            m = np.maximum(m, line(2.4, c - 11 + 5.5 * i, y - 20, c - 11 + 5.5 * i, y - 7))
    return m


def arrow(x, y, way):
    return polygon(*[v + (x, y)[i % 2] for i, v in enumerate(
        [way * -19, 0, way * -3, -17, way * -3, -9, way * 19, -9, way * 19, 9, way * -3, 9, way * -3, 17])])


def flash(x, y):
    m = polygon(*[v + (x, y)[i % 2] for i, v in enumerate(
        [-35, 0, -17, -17, -17, -10, 17, -10, 17, -17, 35, 0, 17, 17, 17, 10, -17, 10, -17, 17])])
    return m * (1 - words("FLASH", x, y + 5.4, 15.0, 49))


# ---- Keys: name, middle, size, print ----
SMALL, LARGE = (98, 84), (154, 84)
KEYS = [("standby", 226, 212.5, SMALL, two("STAND", "BY")), ("rad", 347, 212.5, SMALL, under(antenna, "RAD")),
        ("hf", 468.5, 212.5, SMALL, under(handsfree, "HF")), ("wail", 590, 212.5, SMALL, under(wail, "WAIL")),
        ("yelp", 710, 212.5, SMALL, under(yelp, "YELP")), ("t3", 831, 212.5, SMALL, one("T3")),
        ("man", 952, 212.5, SMALL, under(pointing, "MAN")), ("horn", 1072.5, 212.5, SMALL, under(bugle, "HORN")),
        ("takedown", 590, 339, SMALL, beams), ("alley1", 710, 339, SMALL, lambda x, y: beam(x + 1, y + 1, 1)),
        ("alley2", 829.5, 339, SMALL, lambda x, y: beam(x - 1, y + 1, -1)), ("tdflash", 949, 339, SMALL, two("TD", "FLASH")),
        ("scene", 1069, 339, SMALL, one("SCENE")),
        ("tracer1", 590, 449, SMALL, two("TRACER", "LEFT")), ("tracer2", 709, 449, SMALL, two("TRACER", "REAR")),
        ("inner", 829, 449, SMALL, two("INNER", "EDGE")), ("tail", 949, 449, SMALL, two("TAIL", "CUT")),
        ("override", 1069, 449, SMALL, two("OVER", "RIDE")),
        ("left", 635.5, 576.5, LARGE, lambda x, y: arrow(x + 5, y, 1)),
        ("right", 832.5, 576.5, LARGE, lambda x, y: arrow(x + 5, y, -1)), ("flash", 1028.5, 576.5, LARGE, flash)]
LIT = tuple(k[0] for k in KEYS)
RED = {"wail", "yelp", "t3", "man", "horn"}  # a siren sounds; the others light up amber
PRINT = {}


def key(c, name, x, y, size, print_, look):
    w, h = size
    x0, y0, x1, y1 = x - w / 2, y - h / 2, x + w / 2, y + h / 2
    rim, cap = inside(x0, y0, x1, y1, 7), inside(x0 + 9.5, y0 + 8, x1 - 9.5, y1 - 8, 1.5)
    v = (yy - y0) / h
    lit = look == "lit"
    if lit:
        look = "red" if name in RED else "amber"
    if lit:  # its light on the panel around it
        c.put(blurred(cover(rim), 7) * 0.75, {"red": (255, 40, 30), "amber": (255, 150, 20)}[look])
    c.put(cover(rim + 2.5), 14)
    # The clear rim: bright where it turns, darker along its walls, a clip in the middle of two sides.
    shade = 122 + 60 * smooth(5, 0, np.abs(rim - 1.5)) - 45 * smooth(3, 0, np.abs(rim - 6.5)) + 26 * (1 - v)
    if size == SMALL:
        clip = smooth(11, 8, np.abs(yy - y)) * smooth(11, 8, w / 2 - np.abs(xx - x))
    else:
        clip = smooth(11, 8, np.abs(np.abs(xx - x) - 31)) * smooth(10, 7, h / 2 - np.abs(yy - y))
    shade += clip * (38 * np.sin((yy + xx) * 1.1))
    tone = {"day": (1, 1, 1.01), "night": (0.62, 0.68, 0.78), "red": (1.25, 0.42, 0.38), "amber": (1.25, 0.82, 0.36)}[look]
    c.put(cover(rim), np.dstack([shade * t for t in tone]))
    c.put(cover(cap + 1.2), {"day": 92, "night": 70, "red": (120, 14, 10), "amber": (120, 66, 8)}[look])
    # The cap: a light strip, then the sky's reflection that ends in the middle.
    ramp = np.where(v < 0.20, 0.96, np.where(v < 0.50, 0.55 + 0.6 * (v - 0.2), 0.80 + 0.22 * (v - 0.5)))
    ends = {"day": ((184, 200, 219), (236, 242, 248)), "night": ((206, 224, 246), (246, 251, 255)),
            "red": ((255, 58, 40), (255, 142, 112)), "amber": ((255, 168, 32), (255, 218, 128))}[look]
    c.put(cover(cap), np.dstack([a + (b - a) * ramp for a, b in zip(*ends)]))
    if name not in PRINT:
        PRINT[name] = print_(x, y)
    ink = (52 + 62 * smooth(0.40, 0.72, v)) if not lit else 16 + 0 * v
    c.put(PRINT[name], np.dstack([ink, ink, ink + (3 if not lit else -8)]))


LAMPS = [(232 + 59 * i, 395) for i in range(4)]
DOTS = [(242.5 + 43.5 * i, 579) for i in range(6)]


def lamp(c, x, y, glow=None, core=None):
    d = 12.2 - np.hypot(xx - x, yy - y)
    if glow:
        c.put(np.exp(-np.maximum(-d, 0) ** 2 / 75) * 0.62, glow)
        c.put(cover(d), np.dstack([k + (g - k) * smooth(3, 12, d) for g, k in zip(core, glow)]))
    else:
        c.put(cover(d), 78 + 8 * smooth(6, -8, yy - y))


def end(c, way, glow=None, core=None):
    x = 196 if way < 0 else 506.5
    m = blurred(polygon(x + way * 14, 575.5, x + way * 14, 582.5, x - way * 14, 590, x - way * 14, 568), 1.3)
    m = smooth(0.35, 0.65, m)
    if glow:
        c.put(blurred(m, 6), glow)
        c.put(m, core)
    else:
        c.put(m, 82)


def one_lamp(x, y, glow=None, core=None):
    use(int(x) - 32, int(y) - 32, 66, 66)
    c = Canvas()
    lamp(c, x, y, glow, core)
    return c


def one_end(way, glow=None, core=None):
    use((196 if way < 0 else 506) - 34, 549, 70, 60)
    c = Canvas()
    end(c, way, glow, core)
    return c


def case(night):
    use(*CASE)
    c = Canvas()
    d = inside(122, 106, 1173, 661, 50)
    # Which way the round edge faces, for its light: from above, and from both sides low.
    gy, gx = np.gradient(d)
    n = np.maximum(np.hypot(gx, gy), 1e-6)
    up, side, down = np.maximum(gy / n, 0) ** 2, (gx / n) ** 2, np.maximum(-gy / n, 0) ** 2
    top = 26 + 78 * smooth(6, 40, d) - 30 * smooth(0, 6, d) * smooth(14, 6, d)
    sides = 24 + 78 * smooth(0, 9, d) * smooth(34, 12, d) * smooth(150, 330, yy)
    low = 24 + 40 * smooth(2, 16, d)
    c.put(cover(d), np.where(d < 60, top * up + sides * side + low * down, 50))
    # The face, set in.
    f = inside(152, 152.5, 1145, 633, 26)
    c.put(cover(f + 3), 18)
    c.put(cover(f + 1) * (1 - cover(f)), 96, 0.35)
    grain = np.asarray(Image.fromarray(np.random.default_rng(6).normal(128, 26, (H, W)).clip(0, 255).astype(np.uint8)).resize(
        (W * S, H * S), Image.BICUBIC), np.float32) - 128
    c.put(cover(f), 54 + 5 * smooth(300, 640, yy) + 0.05 * grain)
    for x in (469.5, 928.5, 952.5, 976):  # slots in the top edge
        s = inside(x - 4.5, 126, x + 4.5, 151, 4.5)
        c.put(cover(s), 10)
        c.put(cover(s - 2.6) * smooth(130, 140, yy), 92)
    # The raised tray of the middle rows: over the case's right edge.
    t = inside(514, 270.5, 1163, 521.5, 20)
    c.put(blurred(cover(t), 3), 8, 0.8)
    c.put(cover(t), 16)
    body = 44 - 22 * smooth(26, 6, t) * smooth(330, 280, yy) - 16 * smooth(22, 4, t) * smooth(545, 525, xx)
    body += 62 * np.exp(-((yy - 505) / 5.5) ** 2) * smooth(524, 545, xx) * smooth(1158, 1140, xx)
    c.put(cover(t - 1.6), body)
    c.put(cover(t - 1.6) * (1 - cover(t - 2.8)) * smooth(290, 270, yy), 84, 0.6)
    # The lever's housing: a barrel with a drum in it.
    bow = 9 * np.clip(1 - ((xx - 295) / 67) ** 2, 0, 1)
    b = np.minimum(np.minimum(xx - 228, 362 - xx), np.minimum(yy - 428 + bow, 493 + bow - yy))
    c.put(blurred(cover(b), 3), 10, 0.7)
    c.put(cover(b), 92)
    c.put(cover(b - 1.6), 24 + 52 * smooth(446, 424, yy) + 34 * smooth(484, 500, yy))
    r = np.minimum(np.minimum(xx - 238, 350 - xx), np.minimum(yy - 443 + bow * 0.4, 484 + bow * 0.3 - yy))
    c.put(cover(r + 2), 6)
    c.put(cover(r), 26 + 34 * np.exp(-((xx - 300) / 34) ** 2))
    here = X0, Y0, W, H
    for x, y in LAMPS + DOTS:
        c.add(one_lamp(x, y))
    c.add(one_end(-1)), c.add(one_end(1))
    use(*here)
    if night:
        c.rgb *= 0.62
        spill = np.zeros_like(xx)  # of the backlight, around the keys
        for _, x, y, (w, h), _ in KEYS:
            l, t = round((x - w / 2 - X0) * S), round((y - h / 2 - Y0) * S)
            spill[t:t + h * S, l:l + w * S] = 1
        c.put(blurred(spill, 6) * c.a, (150, 185, 235), 0.42)
    for k in KEYS:
        c.add(one_key(k, "night" if night else "day"))
    return c


def one_key(k, look):
    (x, y), (w, h) = k[1:3], k[3]
    use(int(x - w / 2) - 20, int(y - h / 2) - 20, w + 42, h + 42)
    c = Canvas()
    key(c, *k, look)
    return c


LEVER = (208, 471.5)  # its middle, all the way to the left


def lever():
    use(156, 432, 104, 78)
    c = Canvas()
    x, y = LEVER
    d = inside(x - 39, y - 25, x + 39, y + 25, 8)
    c.put(blurred(cover(d), 4), 0, 0.85)
    c.put(cover(d), 12)
    u = xx - x
    ribs = 0.5 + 0.5 * np.cos((u + 4) * 2 * np.pi / 7.6)
    round_ = 0.55 + 0.45 * np.cos(np.clip(u / 39, -1, 1) * 1.25)
    c.put(cover(d - 1.4), (22 + 44 * ribs ** 1.6) * round_ + 78 * np.exp(-((yy - y + 21) / 3.2) ** 2) * ribs)
    c.put(cover(d - 0.4) * (1 - cover(d - 1.8)) * smooth(-30, -39, u), 150, 0.7)
    return c


def logo():
    use(184, 284, 302, 66)
    # The red letters on their white edge, traced as outlines.
    letters = [
        (322, 808, 377, 817, 411, 905, 440, 826, 482, 833, 496, 905, 513, 839, 566, 849, 524, 985, 470, 985, 452, 915, 424, 985, 377, 985),
        (593, 853, 641, 861, 641, 905, 679, 907, 679, 868, 727, 877, 727, 985, 679, 985, 679, 936, 641, 936, 641, 985, 593, 985),
        (749, 879, 835, 887, 835, 910, 796, 908, 796, 920, 831, 921, 831, 941, 796, 941, 796, 957, 835, 957, 835, 984, 749, 984),
        (866, 886, 915, 879, 915, 956, 967, 956, 967, 984, 866, 984),
        (990, 862, 1139, 839, 1139, 867, 1042, 881, 1042, 898, 1139, 887, 1139, 923, 1042, 921, 1042, 937, 1139, 953, 1139, 984, 990, 984),
        (1170, 836, 1226, 827, 1306, 925, 1306, 812, 1361, 803, 1361, 984, 1311, 984, 1222, 880, 1222, 984, 1170, 984)]
    c = Canvas()
    m = np.zeros_like(xx)
    for p in letters:
        m = np.maximum(m, polygon(*[(115, 95)[i % 2] + v / 4 for i, v in enumerate(p)]))
    edge = Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(2 * round(3.6 * S) + 1))
    c.put(np.asarray(edge, np.float32) / 255, (238, 232, 230))
    c.put(m, (229, 38, 44))
    x, y = 471.5, 297.5
    r = np.hypot(xx - x, yy - y)
    c.put(np.clip((1.1 - np.abs(r - 8.6)) * S + 0.5, 0, 1), (226, 222, 220))
    c.put(words("R", x, y + 4.4, 12.0), (226, 222, 220))
    return c


AMBER = (255, 140, 10)
PARTS = {"day": lambda: case(False), "night": lambda: case(True), "logo": logo, "lever": lever,
         "lamp": lambda: one_lamp(*LAMPS[0], (255, 24, 18), (255, 196, 180)), "dot": lambda: one_lamp(*DOTS[0], AMBER, (255, 232, 170)),
         "end1": lambda: one_end(-1, AMBER, (255, 214, 130)), "end2": lambda: one_end(1, AMBER, (255, 214, 130))}


def make(name):
    """Draws one picture, saves it in both sizes and says where it goes."""
    c = PARTS[name]() if name in PARTS else one_key(next(k for k in KEYS if k[0] == name), "lit")
    # The small one is half the size: its corner on a whole pixel there too.
    x, y = c.at[0] - CASE[0], c.at[1] - CASE[1]
    a = np.dstack([c.rgb.clip(0, 255), c.a * 255]).astype(np.float32)
    a = np.pad(a, ((y % 2 * S, 0), (x % 2 * S, 0), (0, 0)))
    x, y = x - x % 2, y - y % 2
    a = np.pad(a, ((0, a.shape[0] // S % 2 * S), (0, a.shape[1] // S % 2 * S), (0, 0)))
    w, h = a.shape[1] // S, a.shape[0] // S
    # Premultiplied while it shrinks, so that nothing's dark outside bleeds into its edge.
    a[..., :3] *= a[..., 3:] / 255
    for size, by in (("big", 1), ("small", 2)):
        p = np.dstack([np.asarray(Image.fromarray(a[..., i]).resize((w // by, h // by), Image.BOX if by == 1 else Image.LANCZOS))
                       for i in range(4)])
        al = np.clip(p[..., 3:], 0, 255)
        out = np.concatenate([np.clip(p[..., :3] / np.maximum(al / 255, 1e-3), 0, 255) * (al > 0.5), al], 2)
        f = ROOT / "assets/head" / size / (name + ".png")
        f.parent.mkdir(parents=True, exist_ok=True)
        Image.fromarray(np.rint(out).astype(np.uint8), "RGBA").save(f, optimize=True)
    return name, x, y, w, h


def main():
    names = ["day", "night", "logo", *LIT, "lamp", "dot", "end1", "end2", "lever"]
    some = sys.argv[1:]
    with Pool(max(2, (os.cpu_count() or 4) // 2)) as pool:
        rows = pool.map(make, some or names, 1)
    if some:
        return
    out = ["#pragma once", "", "// Made by tools/draw_head.py: the control head's pictures and where they go on it, in its pixels.", "",
           "namespace head", "{", f"constexpr float kW = {CASE[2]}.f, kH = {CASE[3]}.f;", "struct Picture", "{", "  const char* name;",
           "  float x, y, w, h;", "};", "enum Id", "{"]
    out += ["  " + r[0].capitalize() + "," for r in rows] + ["  kPictures", "};", "constexpr Picture kPicture[kPictures] = {"]
    out += [f'    {{"{n}", {x}.f, {y}.f, {w}.f, {h}.f}},' for n, x, y, w, h in rows]
    out += ["};", "// Lamp and Dot stand for the first of theirs; the lever's way is from off to all the way right.",
            f"constexpr float kLampStep = {(LAMPS[3][0] - LAMPS[0][0]) / 3:.2f}f, kDotStep = {DOTS[1][0] - DOTS[0][0]:.1f}f, kLeverWay = 174.f;", "}"]
    (ROOT / "src/headlayout.h").write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
