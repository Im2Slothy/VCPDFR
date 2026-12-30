"""The bot banner with a glow on VCPD that comes up and fades: assets/brand/bot-banner.gif, from bot-banner.svg's picture."""
import math, os
from PIL import Image, ImageChops, ImageFilter
B = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "brand", "")
base = Image.open(B + "bot-banner.png").convert("RGB")
# The four white letters: what is bright right of the seal.
mask = base.convert("L").point(lambda v: 255 if v > 150 else round(v * 1.1))
mask.paste(0, (0, 0, 285, 240)); mask.paste(0, (0, 230, 680, 240))
r, g, b = base.split(); white = ImageChops.subtract(g, Image.new("L", g.size, 80)).point(lambda v: min(255, v * 2)); white.paste(0, (0, 0, 285, 240)); white.paste(0, (0, 230, 680, 240))
near, far = white.filter(ImageFilter.GaussianBlur(5)), white.filter(ImageFilter.GaussianBlur(17))
def light(m, colour, k): return Image.merge("RGB", [m.point(lambda v, c=c: min(255, round(v * k * c / 255))) for c in colour])
frames = []
N = 48
for i in range(N):
    k = max(0.0, math.sin(math.pi * i / 38)) ** 2 if i < 38 else 0.0
    f = ImageChops.add(ImageChops.add(base, light(far, (139, 61, 255), 1.5 * k)), light(near, (150, 90, 255), .75 * k))
    f.paste(base, (0, 0), white)
    f.paste(base.crop((0, 0, 285, 240)), (0, 0), None) if k == 0 else None
    frames.append(f)
strip = Image.new("RGB", (680, 240 * 4))
for n, i in enumerate((0, 10, 19, 28)): strip.paste(frames[i], (0, 240 * n))
pal = strip.quantize(255, method=Image.Quantize.MEDIANCUT)
out = [f.quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG) for f in frames]
out[0].save(B + "bot-banner.gif", save_all=True, append_images=out[1:], duration=60, loop=0, optimize=False, disposal=1)
print(os.path.getsize(B + "bot-banner.gif") // 1000, "KB", len(out), "frames")
view = Image.new("RGB", (1360, 480))
for n, i in enumerate((0, 9, 19, 29)): view.paste(out[i].convert("RGB"), (n % 2 * 680, n // 2 * 240))
view.save("C:/Games/gta/third-eye/glow-look.png") if os.path.isdir("C:/Games/gta/third-eye") else None
