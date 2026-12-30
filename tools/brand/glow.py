"""The banners with a glow on VCPD that comes up and fades: bot-banner.gif (Discord) and banner.gif (the README).
Run make.py first: it draws the still pictures these start from."""
import math, os
from PIL import Image, ImageChops, ImageFilter

B = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "brand", "")


def light(m, colour, k):
    return Image.merge("RGB", [m.point(lambda v, c=c: min(255, round(v * k * c / 255))) for c in colour])


def glow(name, size, box, frames=48, ms=60):
    """box: where the four white letters are, in the finished picture."""
    base = Image.open(B + name + ".png").convert("RGB").resize(size, Image.Resampling.LANCZOS)
    x0, y0, x1, y1 = box
    white = Image.new("L", size, 0)
    letters = base.getchannel("G").crop(box).point(lambda v: max(0, min(255, (v - 80) * 2)))
    white.paste(letters, (x0, y0))
    tall = y1 - y0
    near, far = white.filter(ImageFilter.GaussianBlur(tall * .11)), white.filter(ImageFilter.GaussianBlur(tall * .37))
    still = Image.new("L", size, 0)
    # The seal stays as it is; the glow thins out on its way there, so it has no edge.
    a, b = x0 - round(tall * .85), x0 - 2
    still.paste(255, (0, 0, a, size[1]))
    for x in range(a, b):
        still.paste(round(255 * (1 - (x - a) / (b - a)) ** 1.5), (x, 0, x + 1, size[1]))
    out = []
    lit = frames - 10
    for i in range(frames):
        k = math.sin(math.pi * i / lit) ** 2 if i < lit else 0.0
        f = ImageChops.add(ImageChops.add(base, light(far, (139, 61, 255), 1.5 * k)), light(near, (150, 90, 255), .75 * k))
        f.paste(base, (0, 0), white)
        f.paste(base, (0, 0), still)
        out.append(f)
    strip = Image.new("RGB", (size[0], size[1] * 4))
    for n in range(4):
        strip.paste(out[lit * n // 6], (0, size[1] * n))
    pal = strip.quantize(255, method=Image.Quantize.MEDIANCUT)
    small = [f.quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG) for f in out]
    small[0].save(B + name + ".gif", save_all=True, append_images=small[1:], duration=ms, loop=0, optimize=False, disposal=1)
    print(name, size, os.path.getsize(B + name + ".gif") // 1000, "KB")


if __name__ == "__main__":
    glow("bot-banner", (680, 240), (297, 60, 519, 125))
    glow("banner", (1280, 320), (450, 88, 885, 184), frames=40, ms=70)
