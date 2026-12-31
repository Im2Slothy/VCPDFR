"""Draws the README's pictures (docs/images) from what the mod showed in the made-up game:

    build/world.exe --readme build/readme && python tools/draw_readme.py
"""
import pathlib
import re
from multiprocessing import Pool

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import draw_frames

ROOT = pathlib.Path(__file__).resolve().parent.parent
SHOTS, OUT = ROOT / "build/readme", ROOT / "docs/images"
DARK, PALE, GREY = (15, 18, 22), (240, 243, 246), (150, 160, 171)
RED, BLUE, AMBER, WHITE, GREEN = (235, 52, 62), (64, 116, 255), (255, 178, 62), (214, 226, 240), (92, 214, 140)
SCENE_BOX = (0.76, 0.72, 1.0, 1.0)


def font(name, size):
    return ImageFont.truetype(name, size)


def rect(shot, picture):
    """Where PICTURE is on the screen, as fractions of it."""
    for line in (SHOTS / f"{shot}.txt").read_text(encoding="utf-8").splitlines():
        f = line.split("\t")
        if f[0] == "image" and f[6].replace("\\", "/").endswith("/" + picture):
            x, y, w, h = map(float, f[1:5])
            return x, y, x + w, y + h
    raise KeyError(f"{picture} isn't in {shot}")


def cutout(shot, box=None, scale=3):
    """A shot with nothing behind it: drawn on black and on white, which tells what is see-through."""
    draw_frames.S = scale
    w, h = draw_frames.W * scale, draw_frames.H * scale
    crop = [round(v * s) for v, s in zip(box or (0, 0, 1, 1), (w, h, w, h))]
    on = [np.asarray(draw_frames.frame(SHOTS / f"{shot}.txt", back).crop(crop).convert("RGB"), np.float32)
          for back in ((0, 0, 0, 255), (255, 255, 255, 255))]
    alpha = 1 - np.clip((on[1] - on[0]).mean(2), 0, 255) / 255
    rgb = on[0] / np.maximum(alpha, 1 / 255)[..., None]
    img = Image.fromarray(np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8), "RGBA")
    return img if box else img.crop(img.getbbox())


def wide(img, w):
    return img.resize((w, round(img.height * w / img.width)), Image.LANCZOS)


def put(canvas, img, x, y, shadow=26):
    if shadow:
        dark = Image.new("RGBA", (img.width + 4 * shadow, img.height + 4 * shadow), (0, 0, 0, 0))
        dark.paste((0, 0, 0, 170), (2 * shadow, 2 * shadow + shadow // 2), img.getchannel("A"))
        canvas.alpha_composite(dark.filter(ImageFilter.GaussianBlur(shadow * 0.7)), (x - 2 * shadow, y - 2 * shadow))
    canvas.alpha_composite(img, (x, y))


def night(w, h, glows):
    """Dark, with light falling in: each glow is x, y, radius, colour, strength."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    c = np.zeros((h, w, 3), np.float32) + DARK
    for gx, gy, r, colour, k in glows:
        c += (k * np.exp(-((x - gx) ** 2 + (y - gy) ** 2) / (2 * r * r)))[..., None] * np.array(colour, np.float32)
    c += np.random.default_rng(6).normal(0, 1.1, (h, w, 1)) # no steps in the dark parts
    return Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)).convert("RGBA")


def banner():
    img = night(1600, 600, [(560, 120, 260, RED, 0.62), (1560, 470, 300, BLUE, 0.62), (1050, 640, 420, (70, 60, 110), 0.25)])
    d = ImageDraw.Draw(img)
    d.text((76, 118), "6LS", font=font("impact.ttf", 218), fill=PALE)
    d.rectangle([80, 372, 239, 379], fill=RED), d.rectangle([240, 372, 399, 379], fill=BLUE)
    d.text((80, 402), "Siren control for GTA VI", font=font("bahnschrift.ttf", 38), fill=PALE)
    d.text((80, 454), "VCPDFR plugin or standalone", font=font("bahnschrift.ttf", 28), fill=(176, 186, 198))
    head = wide(cutout("head", rect("head", "night.png"), 4), 930)
    put(img, head, 612, (600 - head.height) // 2, 34)
    img.convert("RGB").save(OUT / "banner.jpg", quality=92, subsampling=0)


def cap(d, x, y, text, size=22):
    """A key of the keyboard; gives back where it ends."""
    f = font("bahnschrift.ttf", size)
    w = max(d.textlength(text, font=f) + size, size * 1.8)
    d.rounded_rectangle([x, y, x + w, y + size * 1.75], 7, fill=(8, 10, 12), outline=(92, 102, 114), width=2)
    d.rounded_rectangle([x + 3, y + 3, x + w - 3, y + size * 1.75 - 7], 5, fill=(44, 51, 59))
    d.text((x + w / 2, y + size * 0.76), text, font=f, fill=PALE, anchor="mm")
    return x + w


def scene_frame(line):
    name, key, does = line.split("\t")
    img = Image.new("RGBA", (880, 578), DARK + (255,))
    img.alpha_composite(cutout(name, SCENE_BOX, 2).resize((880, 578), Image.LANCZOS))
    if key:
        d = ImageDraw.Draw(img)
        end = cap(d, 36, 516, key)
        d.text((end + 14, 516 + 17), does, font=font("bahnschrift.ttf", 23), fill=PALE, anchor="lm")
    return img.convert("RGB")


def scene(pool):
    frames = pool.map(scene_frame, (SHOTS / "scene.txt").read_text(encoding="utf-8").splitlines())
    # One palette for all of them, or the colours swim.
    # The lamps are few beside all that grey: they get half of it to themselves.
    dots = np.concatenate([np.asarray(f)[::2, ::2].reshape(-1, 3) for f in frames[::5]])
    lit = dots.max(1).astype(int) - dots.min(1) > 40
    colours = []
    for some in (dots[lit], dots[~lit]):
        some = some[: len(some) // 256 * 256].reshape(-1, 256, 3)
        colours += Image.fromarray(some).quantize(128, Image.Quantize.MEDIANCUT).getpalette()[: 128 * 3]
    palette = Image.new("P", (1, 1))
    palette.putpalette(colours)
    small = [f.quantize(palette=palette, dither=Image.Dither.NONE) for f in frames]
    small[0].save(OUT / "panel.gif", save_all=True, append_images=small[1:], duration=100, loop=0, optimize=False, disposal=1)


def keys():
    """What the keys are for, written around the head."""
    layout = {m[0]: tuple(map(float, m[1:])) for m in re.findall(
        r'\{"(\w+)", ([\d.]+)f, ([\d.]+)f, ([\d.]+)f, ([\d.]+)f\}', (ROOT / "src/headlayout.h").read_text(encoding="utf-8"))}
    img = Image.new("RGBA", (1600, 800), DARK + (255,))
    head = wide(cutout("off", rect("off", "day.png"), 4), 1060)
    left, top = 262, 150
    put(img, head, left, top)
    d = ImageDraw.Draw(img)
    text = font("bahnschrift.ttf", 27)

    def box(*names, grow=-13):
        r = [layout[n] for n in names]
        return (left + min(a[0] for a in r) - grow, top + min(a[1] for a in r) - grow,
                left + max(a[0] + a[2] for a in r) + grow, top + max(a[1] + a[3] for a in r) + grow)

    def ring(colour, *names, grow=-13):
        b = box(*names, grow=grow)
        d.rounded_rectangle(b, 13, outline=colour, width=5)
        return b

    def above(colour, words, *names):
        b = ring(colour, *names)
        x = (b[0] + b[2]) / 2
        d.line([x, b[1], x, 132], fill=colour, width=3)
        d.multiline_text((x, 122), words, font=text, fill=PALE, anchor="md", align="center", spacing=4)

    def beside(colour, words, y, *names):
        b = ring(colour, *names)
        d.line([b[2], y, 1346, y], fill=colour, width=3)
        d.multiline_text((1356, y), words, font=text, fill=PALE, anchor="lm", spacing=4)

    above(AMBER, "Lights,\nno siren", "standby"), above(GREEN, "Call\nbackup", "rad"), above(GREEN, "Hands\nfree", "hf")
    above(RED, "Siren tones", "wail", "yelp", "t3"), above(RED, "Manual\nsiren", "man"), above(RED, "Air\nhorn", "horn")
    middle = lambda n: (box(n)[1] + box(n)[3]) / 2
    beside(WHITE, "High beams,\nwhite light left,\nright, all around", middle("scene"), "takedown", "alley1", "alley2", "tdflash", "scene")
    beside(BLUE, "Warning lights,\nblackout,\nflash patterns", middle("override"), "tracer1", "tracer2", "inner", "tail", "override")
    beside(AMBER, "Turn signals\nand hazards", middle("flash"), "left", "right", "flash")
    for colour, words, names, grow in ((GREY, "Lock the\nsiren box", ("logo",), 8), (GREEN, "Off, lights,\nsiren", ("lever",), 8)):
        b = box(*names, grow=grow)
        b = (b[0], b[1], b[2] + (92 if names == ("lever",) else 0), b[3]) # the lever's whole way
        d.rounded_rectangle(b, 13, outline=colour, width=5)
        y = (b[1] + b[3]) / 2
        d.line([222, y, b[0], y], fill=colour, width=3)
        d.multiline_text((212, y), words, font=text, fill=PALE, anchor="rm", align="right", spacing=4)
    img.convert("RGB").save(OUT / "keys.png", optimize=True)


def looks():
    img = Image.new("RGBA", (1600, 600), DARK + (255,))
    d = ImageDraw.Draw(img)
    text = font("bahnschrift.ttf", 28)
    head = wide(cutout("head", rect("head", "night.png"), 4), 880)
    put(img, head, 50, 40), d.text((490, 556), "Control head", font=text, fill=PALE, anchor="mm")
    lux = wide(cutout("luxart", rect("luxart", "background.png"), 4), 560)
    put(img, lux, 990, 40), d.text((1270, 40 + lux.height + 38), "Luxart's panel", font=text, fill=PALE, anchor="mm")
    read = wide(cutout("readout", None, 4), 560)
    y = 508 - read.height
    put(img, read, 990, y), d.text((1270, 556), "Readout", font=text, fill=PALE, anchor="mm")
    img.convert("RGB").save(OUT / "looks.png", optimize=True)


def menu():
    pages = []
    for name in ("menu", "menu-keys"):
        page = cutout(name, (0, 0, 0.5, 1), 3)
        pages.append(wide(page.crop(page.getbbox()), 620))
    img = Image.new("RGBA", (1400, max(p.height for p in pages) + 80), DARK + (255,))
    for x, page in zip((50, 730), pages):
        put(img, page, x, 40)
    img.convert("RGB").save(OUT / "menu.png", optimize=True)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    with Pool(6) as pool:
        jobs = [pool.apply_async(f) for f in (banner, keys, looks, menu)]
        scene(pool)
        for j in jobs:
            j.get()
    for p in sorted(OUT.iterdir()):
        print(p.relative_to(ROOT), Image.open(p).size, f"{p.stat().st_size / 1024:.0f} KB")
