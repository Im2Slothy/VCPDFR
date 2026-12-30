#!/usr/bin/env python3
"""Draws VCPDFR's logo, seal, Discord icon and banner: SVG files, and PNGs of them made by Chrome.

    python make.py [chrome.exe]      writes to assets/brand

Everything is drawn here from scratch. The seal's lettering is Barlow Condensed (OFL), built into the file.
"""
import base64
import math
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
OUT = ROOT / "assets" / "brand"
CHROME = sys.argv[1] if len(sys.argv) > 1 else r"C:\Program Files\Google\Chrome\Application\chrome.exe"
FONT = base64.b64encode((HERE / "barlow-condensed-700.woff2").read_bytes()).decode()

NIGHT, INK, CREAM = "#160B2B", "#0C0618", "#FFF4E6"
PURPLE, PINK, SUN = "#7B2FF7", "#F72FA4", "#FFB03A"

DEFS = f"""<defs>
<style>@font-face{{font-family:B;src:url(data:font/woff2;base64,{FONT})}}.t{{font-family:B;font-weight:700}}</style>
<linearGradient id="fr" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#A24BFF"/><stop offset="1" stop-color="{PINK}"/></linearGradient>
<linearGradient id="white" x1="0" y1="0" x2="0" y2="1"><stop offset=".45" stop-color="#fff"/><stop offset="1" stop-color="#D9CFEA"/></linearGradient>
<linearGradient id="sun" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFD25E"/><stop offset=".55" stop-color="#FF7A59"/><stop offset="1" stop-color="{PINK}"/></linearGradient>
<linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2A0F5C"/><stop offset="1" stop-color="#7A2BD0"/></linearGradient>
<linearGradient id="ring" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{PURPLE}"/><stop offset="1" stop-color="{PINK}"/></linearGradient>
</defs>"""

# ---- The wordmark: wide block letters, 120 x 100 along the middle of a 27 wide stroke, slanted. ----
LETTERS = {
    "V": "M-9 -20 L48 100 H66 L125 -20",
    "C": "M122 0 H24 Q0 0 0 24 V76 Q0 100 24 100 H118",
    "P": "M0 130 V0 H96 Q118 0 118 20 V44 Q118 64 96 64 H26",
    "D": "M0 0 H86 Q118 0 118 32 V68 Q118 100 86 100 H0 Z",
    "F": "M0 130 V0 H122 M26 55 H104",
    "R": "M0 130 V0 H96 Q118 0 118 20 V42 Q118 62 96 62 H26 M66 62 L122 130",
}
STEP = 158


def word(paint_first="url(#white)", paint_last="url(#fr)", edge=INK):
    """The six letters, from 0,0; about 975 x 127."""
    clip = f'<clipPath id="box"><rect x="-40" y="-13.5" width="1100" height="127"/></clipPath>'
    d = [(LETTERS[c], i * STEP + (14 if i > 3 else 0), i > 3) for i, c in enumerate("VCPDFR")]

    def layer(width, paint):
        s = ""
        for path, x, last in d:
            colour = paint(last)
            s += f'<path transform="translate({x} 0)" d="{path}" fill="none" stroke="{colour}" stroke-width="{width}" stroke-linejoin="miter"/>'
        return s

    # A stroke's own box has no height for a flat bar, so the gradients go on through a mask instead.
    masks = "".join(
        f'<mask id="m{k}" maskUnits="userSpaceOnUse" x="-60" y="-40" width="1140" height="190">'
        f'<g clip-path="url(#box)">' + "".join(
            f'<path transform="translate({x} 0)" d="{p}" fill="none" stroke="#fff" stroke-width="27"/>' for p, x, last in d if last == k)
        + "</g></mask>" for k in (False, True))
    edge_box = '<clipPath id="ebox"><rect x="-60" y="-23" width="1140" height="150"/></clipPath>'
    return (f'<defs>{clip}{edge_box}{masks}</defs><g transform="skewX(-14)">'
            f'<g clip-path="url(#ebox)">{layer(46, lambda last: edge)}</g>'
            f'<rect x="-40" y="-13.5" width="700" height="127" fill="{paint_first}" mask="url(#mFalse)"/>'
            f'<rect x="600" y="-13.5" width="460" height="127" fill="{paint_last}" mask="url(#mTrue)"/></g>')


# ---- The picture in the seal: a palm in front of the evening sun, over the bay. ----
def frond(x, y, dx, dy, lift, size):
    """One leaf: a bent spine with leaflets hanging off it, ending in a point."""
    ax, ay, cx, cy, bx, by = x, y, x + dx * .5, y + dy * .5 - lift, x + dx, y + dy
    top, low = [], []
    n = 11
    for i in range(n + 1):
        t = i / n
        px = (1 - t) ** 2 * ax + 2 * t * (1 - t) * cx + t * t * bx
        py = (1 - t) ** 2 * ay + 2 * t * (1 - t) * cy + t * t * by
        tx, ty = 2 * (1 - t) * (cx - ax) + 2 * t * (bx - cx), 2 * (1 - t) * (cy - ay) + 2 * t * (by - cy)
        l = math.hypot(tx, ty)
        nx, ny = -ty / l, tx / l
        if ny < 0:
            nx, ny = -nx, -ny
        w = size * math.sin(math.pi * min(1, .16 + t * .84)) ** .7
        top.append((px - nx * w * .28, py - ny * w * .28))
        low.append((px + nx * w * .32, py + ny * w * .32))
        if i < n:
            low.append((px + nx * w + tx / l * size * .55, py + ny * w + ty / l * size * .55))
    pts = top + low[::-1]
    return "M" + "L".join(f"{a:.1f} {b:.1f}" for a, b in pts) + "Z"


def palm(colour):
    x, y = 6, -62
    leaves = [(-120, 34, 62, 25), (118, 40, 62, 25), (-104, -34, 38, 23), (102, -30, 38, 23), (-58, -84, 16, 20),
              (56, -82, 16, 20), (-76, 92, 62, 22), (80, 94, 62, 22)]
    s = "".join(f'<path d="{frond(x, y, *l)}"/>' for l in leaves)
    trunk = f'<path d="M{x - 8} {y} C{x - 6} {y + 80} {x - 22} {y + 150} {x - 44} {y + 222} L{x - 4} {y + 222} C{x + 8} {y + 150} {x + 12} {y + 80} {x + 8} {y} Z"/>'
    return f'<g fill="{colour}">{trunk}{s}<circle cx="{x - 9}" cy="{y + 9}" r="9"/><circle cx="{x + 9}" cy="{y + 10}" r="9"/></g>'


def scene(r):
    """Fills a circle of radius r round 0,0."""
    k = r / 200
    bars = "".join(f'<rect x="-150" y="{y}" width="300" height="{h}" fill="#5a1fa8"/>' for y, h in ((4, 5), (24, 8), (47, 11)))
    waves = ""
    for i, c in enumerate(("#3B1A8C", "#2A1069", "#1B0A47")):
        y, step = 84 + i * 32, 50
        waves += f'<path d="M-250 {y} ' + "".join(f"q{step / 4} -11 {step / 2} 0 t{step / 2} 0 " for _ in range(10)) + f'V240 H-250 Z" fill="{c}"/>'
    return (f'<clipPath id="disc"><circle r="{r}"/></clipPath><g clip-path="url(#disc)"><circle r="{r}" fill="url(#sky)"/>'
            f'<g transform="scale({k})"><circle cy="-18" r="118" fill="url(#sun)"/><clipPath id="round"><circle cy="-18" r="118"/></clipPath><g clip-path="url(#round)">{bars}</g>{waves}{palm(INK)}'
            f'<path d="M-130 215 Q-24 92 82 215 Z" fill="{INK}"/></g></g>')


def star(x, y, r, colour):
    p = [(x + (r if i % 2 == 0 else r * .42) * math.sin(i * math.pi / 5), y - (r if i % 2 == 0 else r * .42) * math.cos(i * math.pi / 5)) for i in range(10)]
    return f'<path d="M{"L".join(f"{a:.1f} {b:.1f}" for a, b in p)}Z" fill="{colour}"/>'


def seal():
    """Radius 500 round 0,0."""
    ticks = "".join(f'<circle cx="{480 * math.cos(a):.1f}" cy="{480 * math.sin(a):.1f}" r="4.5" fill="{CREAM}"/>' for a in (i * math.tau / 90 for i in range(90)))
    return (f'<circle r="500" fill="url(#ring)"/>{ticks}<circle r="461" fill="{NIGHT}"/><circle r="452" fill="none" stroke="{CREAM}" stroke-width="5"/>'
            f'<circle r="326" fill="{CREAM}"/>{scene(316)}'
            f'<path id="up" d="M-358 40 A360 360 0 1 1 358 40" fill="none"/><path id="down" d="M-424 0 A424 424 0 0 0 424 0" fill="none"/>'
            f'<text class="t" font-size="88" letter-spacing="3" fill="{CREAM}" text-anchor="middle"><textPath href="#up" startOffset="50%">VICE CITY POLICE DEPARTMENT</textPath></text>'
            f'<text class="t" font-size="98" letter-spacing="14" fill="#FF8ACB" text-anchor="middle"><textPath href="#down" startOffset="50%">FIRST RESPONSE</textPath></text>'
            + star(-372, 132, 25, SUN) + star(372, 132, 25, SUN))


def svg(w, h, inside, box=None):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{box or f"0 0 {w} {h}"}">{DEFS}{inside}</svg>'


def skyline(w, base, seed, colour, low, high):
    x, s, n = 0, f'<path d="M0 {base + 400} V{base} ', seed
    while x < w:
        n = (n * 1103515245 + 12345) & 0x7FFFFFFF
        step, tall = 46 + n % 70, low + (n >> 9) % (high - low)
        s += f"L{x} {base - tall} H{x + step} "
        x += step
    return s + f'L{w} {base + 400} Z" fill="{colour}"/>'


def banner(w, h, seal_size, word_width, sub):
    k = word_width / 985
    total = seal_size + 56 + word_width
    left = (w - total) / 2
    wy = h / 2 - 127 * k / 2 - (28 * k if sub else 0)
    s = f'<rect width="{w}" height="{h}" fill="url(#sky)"/><circle cx="{w * .5}" cy="{h * .74}" r="{h * .5}" fill="url(#sun)" opacity=".5"/>'
    s += skyline(w, h * .86, 7, "#3A1583", int(h * .1), int(h * .42)) + skyline(w, h * .98, 23, "#1E0B49", int(h * .06), int(h * .3))
    s += f'<rect width="{w}" height="{h}" fill="{INK}" opacity=".34"/>'
    s += f'<g transform="translate({left + seal_size / 2} {h / 2}) scale({seal_size / 1000})">{seal()}</g>'
    s += f'<g transform="translate({left + seal_size + 56 + 32 * k} {wy + 13.5 * k}) scale({k})">{word()}</g>'
    if sub:
        s += f'<text class="t" x="{left + seal_size + 56}" y="{wy + 127 * k + 74 * k}" font-size="{60 * k}" letter-spacing="{2.2 * k}" fill="{CREAM}">{sub}</text>'
    return svg(w, h, s)


def icon():
    """For small sizes, and cut to a circle: no small letters."""
    return svg(1024, 1024, f'<rect width="1024" height="1024" fill="url(#ring)"/><g transform="translate(512 512)">{scene(478)}'
               f'<path d="M-520 78 H520 V286 H-520 Z" fill="{INK}"/><rect x="-520" y="78" width="1040" height="12" fill="{PINK}"/><rect x="-520" y="274" width="1040" height="12" fill="{PINK}"/>'
               f'<g transform="translate(-411 136) scale(.89)">{word()}</g></g>')


FILES = {
    "logo": (1200, 220, svg(1200, 220, f'<g transform="translate(130 60)">{word()}</g>')),
    "seal": (1024, 1024, svg(1024, 1024, f"{seal()}", "-512 -512 1024 1024")),
    "icon": (1024, 1024, icon()),
    "banner": (1920, 480, banner(1920, 480, 400, 1060, "Vice City Police Department First Response")),
    "social": (1280, 640, banner(1280, 640, 380, 740, "A police mod for GTA VI story mode")),
    "discord-banner": (960, 540, banner(960, 540, 250, 560, "")),
}


def picture(item):
    name, (w, h, text) = item
    (OUT / f"{name}.svg").write_text(text, encoding="utf-8", newline="\n")
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
        page = pathlib.Path(home) / "p.html"
        page.write_text(f"<!doctype html><style>*{{margin:0}}html{{background:transparent}}svg{{display:block}}</style>{text}", encoding="utf-8")
        subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--hide-scrollbars", f"--user-data-dir={home}/u", "--default-background-color=00000000",
                        f"--window-size={w},{h}", "--virtual-time-budget=1500", f"--screenshot={OUT / (name + '.png')}", page.as_uri()],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(3) as pool:
        list(pool.map(picture, FILES.items()))
    print("drawn:", ", ".join(FILES))
