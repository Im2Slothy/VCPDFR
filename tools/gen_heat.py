"""Draws the soft white shapes the helicopter's heat view puts over people and engines (assets/cards/heat_*.png)."""
from PIL import Image, ImageDraw, ImageFilter

def save(name, size, draw, blur):
    w, h = size
    big = Image.new('L', (w * 4, h * 4), 0)
    draw(ImageDraw.Draw(big), w * 4, h * 4)
    mask = big.resize(size, Image.LANCZOS)
    glow = mask.filter(ImageFilter.GaussianBlur(blur * 3)).point(lambda v: int(v * 0.45))
    core = mask.filter(ImageFilter.GaussianBlur(blur))
    a = Image.new('L', size)
    a.putdata([max(x, y) for x, y in zip(core.getdata(), glow.getdata())])
    out = Image.new('RGBA', size, (255, 250, 240, 255))
    out.putalpha(a)
    out.save(f'assets/cards/{name}.png', optimize=True)

def body(d, w, h):
    c = w / 2
    d.ellipse([c - w * .10, h * .14, c + w * .10, h * .29], fill=255)
    d.rounded_rectangle([c - w * .19, h * .29, c + w * .19, h * .56], radius=w * .10, fill=245)
    d.rounded_rectangle([c - w * .27, h * .31, c - w * .18, h * .56], radius=w * .04, fill=190)
    d.rounded_rectangle([c + w * .18, h * .31, c + w * .27, h * .56], radius=w * .04, fill=190)
    d.rounded_rectangle([c - w * .16, h * .53, c - w * .02, h * .86], radius=w * .06, fill=215)
    d.rounded_rectangle([c + w * .02, h * .53, c + w * .16, h * .86], radius=w * .06, fill=215)

def engine(d, w, h):
    d.ellipse([w * .22, h * .27, w * .78, h * .73], fill=235)

save('heat_body', (96, 160), body, 2.2)
save('heat_car', (128, 128), engine, 7)
