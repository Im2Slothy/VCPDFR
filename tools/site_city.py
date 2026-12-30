"""Draws the city at the top of the website: docs/shots/city.svg. Run from the project folder: python tools/site_city.py"""
import math
import random
from pathlib import Path

W, H = 1600, 700
rnd = random.Random(6)
out = []
add = out.append


def windows(x, y, w, h, colours, chance, step=(9, 10), size=(4.6, 3.6), soft=False):
    """Lit windows, gathered into one path for each colour."""
    paths = {}
    nx, ny = int((w - 8) // step[0]), int((h - 10) // step[1])
    left = x + (w - nx * step[0] + step[0] - size[0]) / 2
    for row in range(ny):
        busy = chance * rnd.choice([.5, .9, 1, 1.35])
        for col in range(nx):
            if rnd.random() < busy:
                paths.setdefault(rnd.choice(colours), []).append(
                    "M%.0f %.0fh%gv%gh-%gz" % (left + col * step[0], y + 8 + row * step[1], size[0], size[1], size[0]))
    for colour, parts in paths.items():
        add('<path fill="%s"%s d="%s"/>' % (colour, ' opacity=".55"' if soft else "", "".join(parts)))


WARM = ["#ffd9a0", "#ffc36e", "#fff0d2"]
COOL = ["#cfe6ff", "#e9f4ff", "#9fc4ff"]
PINK = ["#ff9ad5", "#ffd9a0", "#d9b8ff"]


def tower(x, top, w, base, colour, lights, chance=.45, crown=None, mast=0, side=.28, strips=False):
    """A tower: a lit face, a darker side, and perhaps a glowing crown or a mast."""
    h = base - top
    add('<path fill="%s" d="M%g %gh%gv%gh-%gz"/>' % (colour, x, top, w, h, w))
    add('<path fill="#0d0620" opacity=".45" d="M%g %gh%gv%gh-%gz"/>' % (x + w * (1 - side), top, w * side, h, w * side))
    if mast:
        add('<path fill="%s" d="M%g %gh3v%gh-3z"/><circle class="blink" cx="%g" cy="%g" r="2.6" fill="#ff4d6d"/>' % (
            colour, x + w / 2 - 1.5, top - mast, mast, x + w / 2, top - mast))
    if strips:
        for y in range(int(top) + 10, int(base) - 6, 9):
            add('<path stroke="%s" stroke-width="2.4" opacity="%g" d="M%g %dH%g"/>' % (
                rnd.choice(lights), rnd.choice([.35, .7, .9]), x + 5, y, x + w * (1 - side) - 3))
    else:
        windows(x, top, w * (1 - side), h, lights, chance)
        windows(x + w * (1 - side), top, w * side, h, lights, chance * .6, soft=True)
    if crown:
        add('<path fill="%s" d="M%g %gh%gv4h-%gz"/>' % (crown, x, top, w, w))


add('''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d">
<title>Vice City at dusk</title>
<defs>
<linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#6d28d9" stop-opacity="0"/><stop offset=".45" stop-color="#a02fce"/><stop offset=".75" stop-color="#e8569f"/><stop offset="1" stop-color="#ff9d76"/></linearGradient>
<linearGradient id="sea" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#c8559f"/><stop offset=".16" stop-color="#6b2f94"/><stop offset=".55" stop-color="#351a5c"/><stop offset=".95" stop-color="#120a1f"/></linearGradient>
<linearGradient id="b1" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#7de8ff" stop-opacity=".95"/><stop offset="1" stop-color="#7de8ff" stop-opacity="0"/></linearGradient>
<linearGradient id="b2" x1="0" y1="1" x2="0" y2="0"><stop offset="0" stop-color="#a48bff" stop-opacity=".95"/><stop offset="1" stop-color="#a48bff" stop-opacity="0"/></linearGradient>
<linearGradient id="land" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2a1546"/><stop offset="1" stop-color="#160b28"/></linearGradient>
</defs>
<style>
.blink{animation:b 2.4s steps(1) infinite}@keyframes b{50%%{opacity:.15}}
.wheel{transform-origin:118px 372px;animation:w 90s linear infinite}@keyframes w{to{transform:rotate(360deg)}}
.one{transform-origin:1012px 590px;animation:s 11s ease-in-out infinite alternate}.two{transform-origin:1150px 600px;animation:s 14s ease-in-out infinite alternate-reverse}
@keyframes s{from{transform:rotate(-7deg)}to{transform:rotate(7deg)}}
.plane{animation:p 70s linear infinite}@keyframes p{from{transform:translateX(500px)}to{transform:translateX(-1300px)}}
.east{stroke-dasharray:5 38;animation:e 5s linear infinite}@keyframes e{to{stroke-dashoffset:-172}}
.west{stroke-dasharray:5 31;animation:v 6s linear infinite}@keyframes v{to{stroke-dashoffset:144}}
@media (prefers-reduced-motion:reduce){*{animation:none!important}}
</style>''' % (W, H))
add('<path fill="url(#sky)" d="M0 0h1600v232H0z"/>')
# Long flat clouds, low in the sky.
for x, y, w, h, o in [(-60, 120, 330, 16, .5), (40, 142, 420, 11, .4), (1180, 92, 460, 18, .5), (1010, 116, 330, 10, .38), (560, 158, 380, 8, .3), (300, 178, 260, 6, .3)]:
    add('<rect x="%d" y="%d" width="%d" height="%d" rx="%g" fill="#5b2596" opacity="%g"/>' % (x, y, w, h, h / 2, o))
add('<path fill="url(#sea)" d="M0 228h1600v472H0z"/>')
# The far shore.
add('<path fill="#4a2270" d="M0 236V226h70v-4h60v-6h90v4h180v-7h200v5h260v-6h300v5h450v19z"/>')

# The plane and the helicopter.
add('<g class="plane"><path fill="#efe3ff" d="M1068 46l58 6 12-12h7l-4 14 6 3-3 3-32 1-12 9h-7l5-10-28-3q-10-4-2-11z"/></g>')
add('<g fill="#1c0f33"><path d="M46 150h34v2H46zM52 155q10-6 20 0l22 1v3l-20 1q-10 8-22 1z"/><circle class="blink" cx="94" cy="157" r="2" fill="#ff4d6d"/></g>')

# Behind: a hazy row of buildings, to fill the gaps.
x = 150
while x < 1600:
    w = rnd.randint(24, 52)
    top = rnd.randint(168, 238) if x < 560 else rnd.randint(118, 215)
    add('<path fill="#54287f" d="M%d %dh%dV290h-%dz"/>' % (x, top, w, w))
    windows(x, top, w, 285 - top, ["#e7a5d8", "#ffc99a"], .22, soft=True)
    x += w + rnd.choice([0, 0, 5, 12])

# The waterfront.
add('<path fill="url(#land)" d="M430 276l170-4h1000v248H380l20-40 130-24 60-34 40-60-50-32-150-14z"/>')
add('<path fill="url(#land)" d="M100 268h500v14H120zM0 408l150-8 34 12-60 14H0z"/>')

# In front: the towers of the view, from left to right.
D, P, V = "#26143f", "#321a54", "#3d2163"
tower(160, 132, 66, 262, P, WARM, .35)
tower(232, 95, 44, 262, D, COOL, .5, crown="#cbb2ff", strips=True)
tower(340, 112, 74, 278, D, WARM, .14)
add('<g stroke="#26143f" stroke-width="3" fill="none"><path d="M402 112V70M366 78h60M337 118V82M402 70l-28 8M402 70l20 8"/></g><circle class="blink" cx="402" cy="69" r="2.6" fill="#ff4d6d"/>')
tower(456, 168, 70, 276, V, PINK, .3)
tower(522, 108, 82, 284, D, COOL, .28, crown="#d8fff5")
tower(544, 156, 60, 290, "#6a2a78", PINK, .6, crown="#ff7ccb")
add('<path fill="#ff5fb8" opacity=".8" d="M568 290l5-46 5 46z"/>')
tower(616, 104, 72, 286, D, COOL, .3, crown="#bfffe6")
tower(690, 110, 60, 284, D, WARM, .3)
tower(698, 137, 64, 290, "#5d3550", WARM, .85, crown="#ffe2a8")
tower(764, 126, 30, 282, P, COOL, .3)
tower(812, 42, 54, 292, "#2d1748", WARM, .6, mast=26, side=.34)
tower(868, 98, 62, 290, V, WARM, .35)
tower(916, 69, 40, 280, "#1c0f33", COOL, .1)
tower(862, 146, 66, 300, P, WARM, .7, crown="#ffe7c2")
tower(904, 208, 74, 314, V, COOL, .55)
tower(966, 138, 42, 300, "#1c0f33", PINK, .15)
tower(1022, 104, 60, 310, "#1a0e30", COOL, .06)
tower(964, 236, 80, 322, "#472a78", COOL, .5)
tower(1080, 176, 80, 324, P, WARM, .4)
tower(1146, 120, 34, 300, V, COOL, .5, crown="#8fe8ff")
tower(1156, 190, 62, 330, D, PINK, .4)
tower(1172, 132, 46, 330, P, ["#7dffb0", "#d7ffe4"], .4, crown="#4dff9a")
tower(1230, 100, 134, 338, "#2b2350", ["#e2fff0", "#ffe7c2", "#a9ffd0"], .5, crown="#4dff9a")
for x, y in [(1246, 124), (1300, 118), (1340, 128), (1262, 160), (1312, 156)]:
    add('<circle cx="%d" cy="%d" r="5" fill="#4dff9a" opacity=".85"/>' % (x, y))
tower(1370, 88, 116, 352, "#3a2c6e", COOL, .5, crown="#fff")
add('<path fill="#fff" opacity=".9" d="M1404 92h5v104h-5z"/>')
tower(1356, 196, 146, 446, "#1f2a52", ["#dff6ff", "#fffbe8", "#9fe0ff"], .62, strips=True)
tower(1226, 330, 124, 424, "#5a3a3a", ["#ffd27a", "#b6ff8a", "#ffe9b8"], .8)
tower(1504, 176, 74, 470, V, WARM, .4)
tower(1552, 92, 60, 500, "#1c0f33", ["#ffb36e", "#ffe2b8"], .42, mast=20)

# Streets, low roofs and street lights on the land.
for x, y, w, h in [(650, 316, 70, 22), (735, 330, 90, 26), (640, 356, 60, 20), (716, 374, 110, 24), (842, 338, 60, 34), (1010, 336, 96, 28),
                   (1120, 344, 80, 30), (1060, 372, 50, 18), (1236, 452, 90, 40), (1350, 456, 120, 44), (690, 412, 80, 24)]:
    add('<path fill="#38205e" d="M%d %dh%dv%dh-%dz"/><path fill="#4d2f7c" d="M%d %dl8-7h%dl8 7z"/>' % (x, y, w, h, w, x, y, w - 16))
    windows(x, y, w, h, WARM, .6)
for d in ["M600 300Q900 318 1240 440T1610 520", "M690 520Q720 400 930 312", "M1200 520Q1240 440 1500 420"]:
    add('<path stroke="#ffb765" stroke-width="7" opacity=".16" fill="none" d="%s"/><path stroke="#ffdca3" stroke-width="2.6" stroke-dasharray="3 11" opacity=".9" fill="none" d="%s"/>' % (d, d))
for _ in range(330):
    x, y = rnd.randint(600, 1595), rnd.randint(300, 500)
    add('<path fill="%s" opacity="%g" d="M%d %dh%dv2h-%dz"/>' % (*[(rnd.choice(WARM + ["#ff8a5c", "#d9b8ff"])), rnd.choice([.5, .8, 1])], x, y, *([rnd.choice([2, 3, 5])] * 2)))


def palm(x, y, s=1.0):
    add('<path fill="#0f0720" d="M%g %gl%g-%gh%gl%g %gz"/>' % (x, y, 1.5 * s, 22 * s, 2 * s, 1.5 * s, 22 * s))
    for a in (-160, -125, -90, -55, -20, 15, 165):
        r = math.radians(a)
        tx, ty = x + 2.5 * s, y - 22 * s
        add('<path stroke="#0f0720" stroke-width="%g" fill="none" d="M%g %gq%.1f %.1f %.1f %.1f"/>' % (
            3 * s, tx, ty, 7 * s * math.cos(r), 9 * s * math.sin(r) - 2 * s, 14 * s * math.cos(r), 10 * s * math.sin(r) + 5 * s))


for _ in range(54):
    x = rnd.randint(660, 1590)
    palm(x, rnd.randint(495, 512) if x > 1200 else rnd.randint(350, 385), rnd.uniform(.7, 1.1))

# The marina: a round pavilion, jetties and boats.
add('<ellipse cx="376" cy="352" rx="66" ry="14" fill="#1c0f33"/><path fill="#ffd9a0" d="M314 340h124l-6 12H320z"/><path fill="#5b3a86" d="M308 340q68-28 136 0z"/>')
for y, x0, x1 in [(384, 250, 530), (400, 180, 500), (436, 30, 360)]:
    add('<path stroke="#1c0f33" stroke-width="5" d="M%d %dH%d"/>' % (x0, y, x1))
    for x in range(x0 + 6, x1 - 8, 13):
        add('<path fill="%s" d="M%d %dl10-1-3 6h-6z"/>' % (rnd.choice(["#e8dcff", "#bfa6e8", "#8b6bc0"]), x, y + rnd.choice([-7, 4])))

# The big wheel.
add('<path stroke="#cbb2ff" stroke-width="4" fill="none" d="M96 420l22-48 22 48"/><g class="wheel" fill="none" stroke="#fff" stroke-width="2">')
add('<circle cx="118" cy="372" r="46" stroke-width="3.5"/><circle cx="118" cy="372" r="38" opacity=".6"/>')
for i in range(12):
    a = math.radians(i * 30)
    add('<path opacity=".8" d="M118 372L%.1f %.1f"/><circle cx="%.1f" cy="%.1f" r="3" fill="#ffd9a0" stroke="none"/>' % (
        118 + 46 * math.cos(a), 372 + 46 * math.sin(a), 118 + 49 * math.cos(a), 372 + 49 * math.sin(a)))
add('</g>')

# The red dome and the arena.
add('<path fill="#ff5d5d" d="M616 446a23 23 0 0 1 46 0z"/><path fill="#ffb09a" opacity=".6" d="M622 440q16-22 32 0z"/><path fill="#1c0f33" d="M590 446h210v30H590z"/>')
add('<path fill="#5b3f8c" d="M790 418q206-54 412 0l-14 84q-190 26-384 0z"/><path fill="#33205a" d="M784 414q0-34 212-34t212 34-212 26-212-26z"/><path fill="#472e78" d="M850 408q0-18 146-18t146 18-146 14-146-14z"/>')
line = "M806 436l40 58M846 494l28-50M874 444l44 60M866 460l60-14M926 446l-24 56M926 446l44 60M970 506l22-60M992 446l46 60M948 474l70 8M1038 506l18-62M1056 444l36 58M1092 502l26-64M1118 438l30 60M1072 474l58-10M1148 498l30-66"
add('<path stroke="#ffd9a0" stroke-width="3.2" stroke-linecap="round" fill="none" d="%s"/><path stroke="#fff" stroke-width="1" fill="none" d="%s"/>' % (line, line))
add('<path fill="#ffe7c2" d="M940 498h110v10H940z"/>')

# The bridge, with traffic, and its piers in the water.
road = "M-10 540Q420 500 830 532T1610 548"
add('<path stroke="#0f0720" stroke-width="30" fill="none" d="%s" transform="translate(0 8)"/><path stroke="#43265f" stroke-width="22" fill="none" d="%s"/>' % (road, road))
add('<path stroke="#ffb765" stroke-width="2" opacity=".75" fill="none" d="%s" transform="translate(0 -11)"/>' % road)
add('<path class="east" stroke="#fff3d6" stroke-width="3.4" fill="none" d="%s" transform="translate(0 -4)"/><path class="west" stroke="#ff5470" stroke-width="3.4" fill="none" d="%s" transform="translate(0 5)"/>' % (road, road))
for x, y in [(236, 536), (440, 532), (680, 536)]:
    add('<path fill="#1c0f33" d="M%d %dh28v54h-28z"/><path fill="#ff4fd0" d="M%d %dh28v5h-28zM%d %dh28v4h-28z"/><path fill="#ff4fd0" opacity=".28" d="M%d %dh20l-4 46h-12z"/>' % (x, y, x, y + 6, x, y + 46, x + 4, y + 54))
for x in range(30, 1600, 78):
    y = 505 + 22 * abs(math.sin(x / 520 - 1.2)) if x > 700 else 498 + 18 * abs((x - 440) / 440)
    add('<path fill="#1c0f33" d="M%d %.0fh2v26h-2z"/><circle cx="%d" cy="%.0f" r="3.4" fill="#ffdca3"/>' % (x, y, x + 1, y))

# Light on the water, a police boat with its wake, and the floating lamps.
for _ in range(90):
    x, y = rnd.randint(0, 760), rnd.randint(290, 660)
    if x < 420 or y > 580:
        add('<path fill="%s" opacity="%.2f" d="M%d %dh%dv1.6h-60z"/>' % (rnd.choice(["#ff9ad5", "#ffb48a", "#b48bff"]), rnd.uniform(.12, .4), x, y, rnd.randint(16, 60)))
add('<path fill="#d9c2ff" opacity=".35" d="M104 612L30 690h22l55-66 14 66h20z"/><path fill="#fff" d="M96 612q8-24 16 0l-2 12H98z"/><circle class="blink" cx="101" cy="606" r="3" fill="#ff3b5c"/><circle cx="107" cy="606" r="3" fill="#4d8bff"/>')
for x, y, c in [(276, 652, "#c65bff"), (364, 624, "#ff5a3c"), (370, 654, "#ffb14a"), (428, 604, "#ff7a6b"), (488, 642, "#c65bff"), (510, 622, "#ff5a3c")]:
    add('<path fill="%s" d="M%d %dq8-24 16 0l4 10h-24z"/><path fill="%s" opacity=".3" d="M%d %dh20l-5 18h-10z"/>' % (c, x, y, c, x - 2, y + 12))

# The roof the searchlights stand on.
add('<path fill="#0f0720" d="M760 588h600l70 112H720z"/>')
for i in range(9):
    add('<path stroke="#3a2360" stroke-width="2" d="M%d %dH%d"/>' % (756 - i * 4, 598 + i * 12, 1364 + i * 8))
for i in range(13):
    add('<path stroke="#3a2360" stroke-width="2" d="M%d 588L%d 700"/>' % (770 + i * 49, 734 + i * 57))
add('<path fill="#1f1235" d="M960 592h240l12 50H950z"/>')
add('<path class="one" fill="url(#b1)" d="M1008 592L1064 0h76L1016 592z"/><path class="two" fill="url(#b2)" d="M1146 602L960 0h70L1154 602z"/>')
add('<circle cx="1012" cy="592" r="6" fill="#d6f9ff"/><circle cx="1150" cy="602" r="6" fill="#e4dcff"/>')
# The bottom runs into the page.
add('<linearGradient id="end" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#120a1f" stop-opacity="0"/><stop offset="1" stop-color="#120a1f"/></linearGradient><path fill="url(#end)" d="M0 600h1600v101H0z"/></svg>')
Path("docs/shots/city.svg").write_text("\n".join(out), encoding="utf-8", newline="\n")
