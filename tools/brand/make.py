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

PURPLE, DEEP, INK, WHITE = "#6D28D9", "#3B1380", "#120A1F", "#FFFFFF"

DEFS = f"""<defs>
<style>@font-face{{font-family:B;src:url(data:font/woff2;base64,{FONT})}}.t{{font-family:B;font-weight:700}}</style>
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


def word(first=WHITE, last="#8B3DFF", edge=INK):
    """The six letters, from 0,0; about 975 x 127. EDGE None: no outline."""
    clip = '<clipPath id="box"><rect x="-40" y="-13.5" width="1100" height="127"/></clipPath><clipPath id="ebox"><rect x="-60" y="-24" width="1160" height="156"/></clipPath>'
    d = [(LETTERS[c], i * STEP + (14 if i > 3 else 0), i > 3) for i, c in enumerate("VCPDFR")]

    def layer(width, paint, down=0):
        return "".join(f'<path transform="translate({x + down * .4} {down})" d="{p}" fill="none" stroke="{paint(l)}" stroke-width="{width}"/>' for p, x, l in d)

    back = f'<g clip-path="url(#ebox)">{layer(47, lambda l: edge)}{layer(47, lambda l: edge, 7)}</g>' if edge else ""
    return f'<defs>{clip}</defs><g transform="skewX(-14)">{back}<g clip-path="url(#box)">{layer(27, lambda l: last if l else first)}</g></g>'


# ---- The picture in the seal: a palm in front of the evening sun, over the bay. ----
def frond(x, y, dx, dy, lift, size, colour):
    """One leaf the way an engraver cuts it: a bent spine, and a thin leaflet at a time off both sides of it."""
    cx, cy, bx, by = x + dx * .45, y + dy * .45 - lift, x + dx, y + dy
    n, out = 21, []
    for i in range(1, n + 1):
        t = i / n
        px = (1 - t) ** 2 * x + 2 * t * (1 - t) * cx + t * t * bx
        py = (1 - t) ** 2 * y + 2 * t * (1 - t) * cy + t * t * by
        tx, ty = 2 * (1 - t) * (cx - x) + 2 * t * (bx - cx), 2 * (1 - t) * (cy - y) + 2 * t * (by - cy)
        l = math.hypot(tx, ty)
        tx, ty = tx / l, ty / l
        w = size * (math.sin(math.pi * (.10 + .86 * t)) ** .6)
        for side in (-1, 1):
            nx, ny = -ty * side, tx * side
            ex, ey = px + tx * w * .72 + nx * w * .62, py + ty * w * .72 + ny * w * .62 + w * .20  # they hang a little
            q = 2.5
            out.append(f"M{px - tx * q:.1f} {py - ty * q:.1f}Q{(px + ex) / 2 + nx * w * .16:.1f} {(py + ey) / 2 + ny * w * .16:.1f} {ex:.1f} {ey:.1f}"
                       f"Q{(px + ex) / 2 + nx * w * .02:.1f} {(py + ey) / 2 + ny * w * .02 + 1:.1f} {px + tx * q:.1f} {py + ty * q:.1f}Z")
    spine = f'<path d="M{x} {y}Q{cx:.1f} {cy:.1f} {bx} {by}" fill="none" stroke="{colour}" stroke-width="4" stroke-linecap="round"/>'
    return f'<path d="{"".join(out)}" fill="{colour}"/>{spine}'


def palm(colour, cut):
    """A coconut palm, its crown at 0,-70 and its foot at 0,190. CUT: the colour behind, for the rings of the trunk."""
    x, y = 0, -70
    leaves = [(-150, 62, 84, 34), (150, 62, 84, 34), (-158, -14, 66, 34), (158, -14, 66, 34), (-112, -84, 44, 32), (112, -84, 44, 32),
              (-40, -122, 20, 28), (44, -120, 18, 28), (-92, 124, 78, 30), (92, 124, 78, 30)]
    s = f'<path d="M-9 {y}C-7 0 -15 110 -26 192H22C12 110 10 0 9 {y}Z" fill="{colour}"/>'
    for i in range(9):
        t = i / 9
        yy, w = -34 + t * 208, 11 + t * 14
        s += f'<path d="M{-w - 3 - t * 3:.1f} {yy:.1f}Q0 {yy + 9:.1f} {w + 3 - t * 2:.1f} {yy:.1f}" fill="none" stroke="{cut}" stroke-width="3.4"/>'
    s += "".join(frond(x, y, *l, colour) for l in leaves)
    return s + "".join(f'<circle cx="{a}" cy="{y + b}" r="11" fill="{colour}" stroke="{cut}" stroke-width="3"/>' for a, b in ((-13, 13), (13, 13), (0, 21)))


def shore(colour, r):
    """Short engraved lines of water either side of a strip of sand."""
    s = f'<path d="M-104 200Q0 164 104 200Z" fill="{colour}"/>'
    for y, spans in ((214, ((-186, -70), (-52, 60), (78, 190))), (230, ((-160, -20), (2, 96), (114, 164))), (246, ((-120, -40), (-20, 112))), (262, ((-70, 60),))):
        for a, b in spans:
            s += f'<path d="M{a} {y}H{b}" stroke="{colour}" stroke-width="5" stroke-linecap="round"/>'
    return s


def star(x, y, r, colour):
    p = [(x + (r if i % 2 == 0 else r * .42) * math.sin(i * math.pi / 5), y - (r if i % 2 == 0 else r * .42) * math.cos(i * math.pi / 5)) for i in range(10)]
    return f'<path d="M{"L".join(f"{a:.1f} {b:.1f}" for a, b in p)}Z" fill="{colour}"/>'


def seal(ground=PURPLE, line=WHITE):
    """Two colours, like the one on a city hall door. Radius 500 round 0,0."""
    n = 96
    rope = "".join(f'<path transform="rotate({i * 360 / n})" d="M-9 -496Q2 -484 11 -470" fill="none" stroke="{line}" stroke-width="7" stroke-linecap="round"/>' for i in range(n))
    return (f'<circle r="500" fill="{ground}"/><circle r="497" fill="none" stroke="{line}" stroke-width="5"/>{rope}<circle r="463" fill="none" stroke="{line}" stroke-width="6"/>'
            f'<circle r="318" fill="none" stroke="{line}" stroke-width="6"/><circle r="306" fill="none" stroke="{line}" stroke-width="2.5"/>'
            f'<path id="up" d="M-357 40 A359 359 0 1 1 357 40" fill="none"/><path id="down" d="M-420 0 A420 420 0 0 0 420 0" fill="none"/>'
            f'<text class="t" font-size="86" letter-spacing="4" fill="{line}" text-anchor="middle"><textPath href="#up" startOffset="50%">VICE CITY POLICE DEPARTMENT</textPath></text>'
            f'<text class="t" font-size="86" letter-spacing="12" fill="{line}" text-anchor="middle"><textPath href="#down" startOffset="50%">FIRST RESPONSE</textPath></text>'
            + star(-368, 134, 25, line) + star(368, 134, 25, line)
            + f'<g transform="translate(0 -22)">{palm(line, ground)}{shore(line, 300)}</g>'
            + "".join(f'<text class="t" x="{x}" y="88" font-size="54" letter-spacing="3" fill="{line}" text-anchor="middle">{w}</text>' for x, w in ((-184, "EST."), (186, "2026"))))


def svg(w, h, inside, box=None):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{box or f"0 0 {w} {h}"}">{DEFS}{inside}</svg>'


def banner(w, h, seal_size, word_width, sub):
    """The seal and the name on plain dark, nothing behind them."""
    k = word_width / 985
    gap = seal_size * .16
    left = (w - seal_size - gap - word_width) / 2
    wy = h / 2 - 127 * k / 2 - (34 * k if sub else 0)
    s = f'<rect width="{w}" height="{h}" fill="{INK}"/><rect y="{h - h * .022}" width="{w}" height="{h * .022}" fill="{PURPLE}"/>'
    s += f'<g transform="translate({left + seal_size / 2} {h / 2}) scale({seal_size / 1000})">{seal()}</g>'
    s += f'<g transform="translate({left + seal_size + gap + 32 * k} {wy + 13.5 * k}) scale({k})">{word(edge=None)}</g>'
    if sub:
        s += f'<text class="t" x="{left + seal_size + gap}" y="{wy + 127 * k + 78 * k}" font-size="{57 * k}" letter-spacing="{1.4 * k}" fill="#C9BEDD">{sub}</text>'
    return svg(w, h, s)


def icon():
    """For small sizes, and cut to a circle: the palm and the name, no small letters."""
    return svg(1024, 1024, f'<rect width="1024" height="1024" fill="{PURPLE}"/><g transform="translate(512 512)"><circle r="488" fill="none" stroke="{WHITE}" stroke-width="16"/>'
               f'<g transform="translate(0 -128) scale(1.42)">{palm(WHITE, PURPLE)}</g>'
               f'<path d="M-520 92H520V304H-520Z" fill="{INK}"/><path d="M-520 92H520M-520 304H520" stroke="{WHITE}" stroke-width="10"/>'
               f'<g transform="translate(-411 151) scale(.89)">{word(edge=None)}</g></g>')


FILES = {
    "logo": (1200, 220, svg(1200, 220, f'<g transform="translate(130 60)">{word()}</g>')),
    "seal": (1024, 1024, svg(1024, 1024, f"{seal()}", "-512 -512 1024 1024")),
    "icon": (1024, 1024, icon()),
    # For Discord and anything else that cuts a circle out of a square.
    "discord-icon": (1024, 1024, svg(1024, 1024, f'<rect width="1024" height="1024" fill="{PURPLE}"/><g transform="translate(512 512) scale(1.012)">{seal()}</g>')),
    # A Discord bot's banner. Its round picture covers the bottom left corner, so everything sits clear of that.
    "bot-banner": (680, 240, svg(680, 240, f'<rect width="680" height="240" fill="{INK}"/><rect y="235" width="680" height="5" fill="{PURPLE}"/>'
                                           f'<g transform="translate(196 96) scale(.156)">{seal()}</g><g transform="translate(305 75.6) scale(.355)">{word(edge=None)}</g>')),
    "seal-white": (1024, 1024, svg(1024, 1024, seal("#FFFFFF", PURPLE), "-512 -512 1024 1024")),
    "banner": (1920, 480, banner(1920, 480, 380, 1020, "Vice City Police Department First Response")),
    "social": (1280, 640, banner(1280, 640, 360, 700, "A police mod for GTA VI story mode")),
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
