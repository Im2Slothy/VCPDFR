"""Draws the overlay frames build/world.exe wrote (build/frames/*.txt) as pictures, to look at the panel and the menu."""
import sys, pathlib
from multiprocessing import Pool
from PIL import Image, ImageDraw, ImageFont

W, H, S = 1920, 1080, 2
FONTS = {0: "seguisb.ttf", 1: "impact.ttf", 3: "bahnschrift.ttf"}


def rgba(s):
    return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4, 6))


def frame(path, back=(58, 66, 74, 255)):
    img = back if isinstance(back, Image.Image) else Image.new("RGBA", (W * S, H * S), back)
    for line in path.read_text(encoding="utf-8").splitlines():
        f = line.split("\t")
        # Only the part of the screen the thing covers is blended: the whole of it for each took minutes.
        def blend(l, t, r, b, put):
            l, t, r, b = max(0, int(l) - 2), max(0, int(t) - 2), min(img.width, int(r) + 3), min(img.height, int(b) + 3)
            if r <= l or b <= t:
                return
            layer = Image.new("RGBA", (r - l, b - t), (0, 0, 0, 0))
            put(layer, ImageDraw.Draw(layer), l, t)
            img.paste(Image.alpha_composite(img.crop((l, t, r, b)), layer), (l, t))
        if f[0] == "rect":
            x, y, w, h = map(float, f[1:5])
            x, y, w, h = x * W * S, y * H * S, w * W * S, h * H * S
            blend(x, y, x + w, y + h, lambda i, d, l, t: d.rectangle([x - l, y - t, x + w - l, y + h - t], fill=rgba(f[5])))
        elif f[0] == "image":
            x, y, w, h = map(float, f[1:5])
            pic = Image.open(f[6]).convert("RGBA").resize((round(w * W * S), round(h * H * S)), Image.LANCZOS)
            x, y = round(x * W * S), round(y * H * S)
            blend(x, y, x + pic.width, y + pic.height, lambda i, d, l, t: i.paste(pic, (x - l, y - t)))
        elif f[0] == "poly":
            p = list(map(float, f[2:]))
            p = [(p[i] * W * S, p[i + 1] * H * S) for i in range(0, len(p), 2)]
            xs, ys = [a for a, _ in p], [b for _, b in p]
            blend(min(xs), min(ys), max(xs), max(ys),
                  lambda i, d, l, t: d.polygon([(a - l, b - t) for a, b in p], fill=rgba(f[1])))
        else:
            x, y, size = map(float, f[1:4])
            font = ImageFont.truetype(FONTS.get(int(f[6]), FONTS[0]), max(6, int(size * H * S * 0.75)))
            anchor = {"0": "la", "1": "ma", "2": "ra"}[f[5]]
            x, y = x * W * S, y * H * S
            blend(*(a + b for a, b in zip((x, y, x, y), font.getbbox(f[7], anchor=anchor))),
                  lambda i, d, l, t: d.text((x - l, y - t), f[7], fill=rgba(f[4]), font=font, anchor=anchor))
    return img


def picture(path):
    img = frame(path)
    menu = any(k in path.stem for k in ("menu", "tones", "keys", "panel-left"))
    box = (0, 0.0, 0.40, 0.80) if menu else (0.76, 0.72, 1.0, 1.0) if "head" in path.stem else (0.78, 0.82, 1.0, 0.98)
    img.crop([int(box[0] * W * S), int(box[1] * H * S), int(box[2] * W * S), int(box[3] * H * S)]).convert("RGB").save(
        path.with_suffix(".png"))
    return path.with_suffix(".png")


if __name__ == "__main__":
    with Pool(4) as pool:
        for made in pool.imap(picture, sorted(pathlib.Path(sys.argv[1]).glob("*.txt"))):
            print(made)
