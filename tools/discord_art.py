"""The pictures Discord Rich Presence shows (src/discord.cpp loads them by URL from docs/discord/) and the seal the game shows.

  python tools/discord_art.py     (needs Pillow)

vcpdfr.png, the big picture, is the logo itself (assets/brand). This draws the small round one in its corner, one for each
state, in the logo's own two colours: patrol (the seal's palm), call, scene, pursuit, stop, custody, badge (off duty).
Changed one? Raise kArtVersion in src/discord.cpp: Discord keeps what it once loaded from an address.
"""
import math
import os

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PURPLE, WHITE, K = (109, 40, 217, 255), (255, 255, 255, 255), 4  # drawn four times as big
seal = Image.open(os.path.join(ROOT, 'assets/brand/seal.png')).convert('RGBA')


def palm(d, im):
    # The white of the seal between the palm's top and its island, without the words beside the trunk.
    part = seal.crop((340, 285, 686, 694)).convert('RGB')
    mask = Image.new('L', part.size)
    mask.putdata([max(0, min(255, (p[1] - 40) * 255 // 215)) for p in part.get_flattened_data()])
    m = ImageDraw.Draw(mask)
    m.rectangle((0, 268, 135, 330), fill=0), m.rectangle((210, 268, 346, 330), fill=0)
    h = 372 * K
    w = h * part.width // part.height
    mask = mask.resize((w, h), Image.LANCZOS)
    im.paste(Image.new('RGBA', mask.size, PURPLE), ((512 * K - w) // 2, (512 * K - h) // 2 - 4 * K), mask)


def star(cx, cy, r):
    return [((cx + (r if i % 2 == 0 else r * .4) * math.sin(i * math.pi / 5)) * K, (cy - (r if i % 2 == 0 else r * .4) * math.cos(i * math.pi / 5)) * K)
            for i in range(10)]


def box(d, x0, y0, x1, y1, r=0, c=PURPLE):
    d.rounded_rectangle((x0 * K, y0 * K, x1 * K, y1 * K), r * K, fill=c)


def disc(d, x, y, r, c=PURPLE):
    d.ellipse(((x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K), fill=c)


def badge(d, im):
    d.polygon(star(256, 268, 170), fill=PURPLE)


def call(d, im):
    box(d, 176, 176, 316, 412, 26), box(d, 196, 92, 232, 200, 16), box(d, 204, 208, 288, 268, 10, WHITE)
    for r in (54, 100):
        d.arc(((318 - r) * K, (180 - r) * K, (318 + r) * K, (180 + r) * K), -58, 58, fill=PURPLE, width=24 * K)


def scene(d, im):
    disc(d, 256, 212, 112)
    d.polygon([(158 * K, 266 * K), (354 * K, 266 * K), (256 * K, 420 * K)], fill=PURPLE), disc(d, 256, 212, 46, WHITE)


def pursuit(d, im):
    box(d, 168, 176, 344, 400, 88), box(d, 168, 330, 344, 420, 0, WHITE)  # the dome, cut off flat
    box(d, 136, 348, 376, 396, 20)
    d.arc((204 * K, 212 * K, 308 * K, 316 * K), 185, 265, fill=WHITE, width=16 * K)
    for a in (-58, 0, 58):
        s, c = math.sin(math.radians(a)), math.cos(math.radians(a))
        for t in range(122, 160):
            disc(d, 256 + s * t, 262 - c * t, 12)


def stop(d, im):
    # A patrol car from the front, its bar on the roof.
    box(d, 206, 132, 306, 160, 12)
    d.rounded_rectangle((170 * K, 172 * K, 342 * K, 300 * K), 44 * K, fill=PURPLE)
    box(d, 196, 196, 316, 250, 20, WHITE)
    box(d, 134, 250, 378, 350, 36), box(d, 148, 320, 202, 384, 16), box(d, 310, 320, 364, 384, 16)
    disc(d, 180, 298, 17, WHITE), disc(d, 332, 298, 17, WHITE), box(d, 222, 290, 290, 306, 8, WHITE)


def custody(d, im):
    # Two cuffs on a slant, the chain between them.
    for x, y in ((176, 316), (336, 196)):
        disc(d, x, y, 76), disc(d, x, y, 50, WHITE)
    for t in (-1, 1):
        x, y = 256 + t * 19, 256 - t * 14
        disc(d, x, y, 21), disc(d, x, y, 8, WHITE)
    for x, y, t in ((176, 316, 1), (336, 196, -1)):  # the locks, where the chain meets the ring
        disc(d, x + t * 52, y - t * 39, 22)


out = os.path.join(ROOT, 'docs/discord')
for name, draw in (('patrol', palm), ('badge', badge), ('call', call), ('scene', scene), ('pursuit', pursuit), ('stop', stop), ('custody', custody)):
    im = Image.new('RGBA', (512 * K, 512 * K), (255, 255, 255, 0))
    d = ImageDraw.Draw(im)
    disc(d, 256, 256, 254, WHITE)
    draw(d, im)
    im.resize((512, 512), Image.LANCZOS).save(os.path.join(out, name + '.png'), optimize=True)
seal.resize((256, 256), Image.LANCZOS).save(os.path.join(ROOT, 'assets/cards/seal.png'), optimize=True)
