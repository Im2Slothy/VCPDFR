"""Draws the newspaper's five photographs as halftone prints (assets/cards/paper_*.png): black dots, see-through between them."""
import math, random
from PIL import Image, ImageDraw, ImageFilter
W, H = 1160, 660          # drawn at twice the size they're kept at
random.seed(7)

def sky(top, low):
    im = Image.new('L', (W, H)); d = ImageDraw.Draw(im)
    for y in range(H):
        d.line([0, y, W, y], fill=int(top + (low - top) * (y / H) ** 1.3))
    return im
def palm(d, x, y, h, c, lean=0.12):
    pts = [(x + lean * h * (t / 20) ** 2, y - h * t / 20) for t in range(21)]
    for i in range(20):
        d.line([pts[i], pts[i + 1]], fill=c, width=max(3, int(h * .035 * (1.3 - i / 26))))
    tx, ty = pts[-1]
    for k in range(9):
        a = math.radians(-200 + k * 27.5); L = h * .38
        mid = (tx + math.cos(a) * L * .55, ty + math.sin(a) * L * .5 - L * .10)
        end = (tx + math.cos(a) * L, ty + math.sin(a) * L * .55 + L * .30)
        n = 14
        for i in range(n + 1):
            t = i / n
            px = (1-t)**2*tx + 2*(1-t)*t*mid[0] + t*t*end[0]; py = (1-t)**2*ty + 2*(1-t)*t*mid[1] + t*t*end[1]
            leaf = h * .085 * math.sin(math.pi * min(1, t * .9 + .1))
            d.line([px, py, px + leaf * .35, py + leaf], fill=c, width=max(2, int(h * .012)))
            d.line([px, py, px - leaf * .35, py + leaf], fill=c, width=max(2, int(h * .012)))
def skyline(d, base, c, lo, hi, lit=None, seed=3):
    r = random.Random(seed); x = -20
    while x < W:
        w = r.randint(50, 120); h = r.randint(lo, hi)
        d.rectangle([x, base - h, x + w, base], fill=c)
        if r.random() < .3: d.rectangle([x + w * .4, base - h - 30, x + w * .45, base - h], fill=c)
        if lit:
            for yy in range(int(base - h) + 12, int(base) - 10, 18):
                for xx in range(int(x) + 8, int(x + w) - 8, 14):
                    if r.random() < .33: d.rectangle([xx, yy, xx + 6, yy + 8], fill=lit)
        x += w + r.randint(-4, 14)
def car(d, x, y, s, body, glass, police=True):
    """Side view, X/Y: the front wheel's ground point's left end, S: the length."""
    p = lambda a, b: (x + a * s, y - b * s)
    d.polygon([p(0, .07), p(0, .17), p(.04, .2), p(.24, .215), p(.36, .315), p(.66, .315), p(.79, .22), p(.97, .205), p(1, .17), p(1, .07)], fill=body)
    d.polygon([p(.275, .215), p(.375, .295), p(.505, .295), p(.505, .215)], fill=glass)
    d.polygon([p(.525, .215), p(.525, .295), p(.65, .295), p(.75, .215)], fill=glass)
    if police:
        d.polygon([p(.27, .195), p(.76, .195), p(.76, .085), p(.27, .085)], fill=235)
        d.rectangle([*p(.45, .345), *p(.60, .315)], fill=250)
    for wx in (.2, .8):
        for r, c in ((.085, 15), (.048, 150), (.015, 40)):
            d.ellipse([*p(wx - r, .07 + r), *p(wx + r, .07 - r)], fill=c)
    d.ellipse([*p(.005, .185), *p(.045, .145)], fill=250)
def person(d, x, y, h, c, cap=False, arms='down'):
    d.ellipse([x - h * .062, y - h, x + h * .062, y - h * .86], fill=c)
    if cap:
        d.rounded_rectangle([x - h * .078, y - h * 1.02, x + h * .078, y - h * .945], h * .02, fill=c); d.rectangle([x - h * .1, y - h * .955, x + h * .05, y - h * .94], fill=c)
    d.rounded_rectangle([x - h * .12, y - h * .845, x + h * .12, y - h * .46], h * .05, fill=c)
    d.polygon([(x - h * .11, y - h * .5), (x + h * .11, y - h * .5), (x + h * .1, y), (x + h * .025, y), (x, y - h * .4), (x - h * .025, y), (x - h * .1, y)], fill=c)
    w = max(3, int(h * .062))
    for sgn in (-1, 1):
        if arms == 'up': d.line([(x + sgn * h * .11, y - h * .8), (x + sgn * h * .2, y - h * .92), (x + sgn * h * .15, y - h * 1.1)], fill=c, width=w, joint='curve')
        elif arms == 'hip': d.line([(x + sgn * h * .11, y - h * .8), (x + sgn * h * .22, y - h * .64), (x + sgn * h * .1, y - h * .5)], fill=c, width=w, joint='curve')
        else: d.line([(x + sgn * h * .125, y - h * .8), (x + sgn * h * .155, y - h * .43)], fill=c, width=w)

def court():
    im = sky(150, 225); d = ImageDraw.Draw(im); base = 560
    d.rectangle([0, base, W, H], fill=150)
    skyline(d, base, 178, 60, 190)
    d.rectangle([210, 240, 950, base], fill=196)
    d.polygon([(180, 240), (580, 95), (980, 240)], fill=228); d.polygon([(260, 226), (580, 118), (900, 226)], fill=170)
    d.rectangle([180, 236, 980, 268], fill=240); d.rectangle([180, 268, 980, 276], fill=110)
    d.rectangle([530, 330, 630, base], fill=45)
    for i in range(7):
        x = 226 + i * 107
        d.rectangle([x, 276, x + 58, base], fill=236); d.rectangle([x + 40, 276, x + 58, base], fill=150); d.rectangle([x - 8, 276, x + 66, 292], fill=245)
        if i != 3: d.rectangle([x + 62, 350, x + 100, 450], fill=80)
    for i in range(5): d.rectangle([170 - i * 28, base + i * 16, 990 + i * 28, base + 16 + i * 16], fill=240 - i * 14); d.line([170 - i * 28, base + 16 + i * 16, 990 + i * 28, base + 16 + i * 16], fill=110, width=3)
    palm(d, 90, 620, 330, 35); palm(d, 1060, 625, 380, 30, -.1)
    for x, h, c in ((470, 120, 25), (520, 128, 30), (700, 118, 40)): person(d, x, 622, h, c)
    return im
def tape():
    im = sky(40, 120); d = ImageDraw.Draw(im); base = 520
    skyline(d, base, 26, 120, 330, 190, 5)
    d.rectangle([0, base, W, H], fill=88)
    glow = Image.new('L', (W, H), 0); g = ImageDraw.Draw(glow); g.ellipse([620, 250, 1080, 560], fill=170)
    im = Image.composite(Image.new('L', (W, H), 235), im, glow.filter(ImageFilter.GaussianBlur(70))); d = ImageDraw.Draw(im)
    car(d, 640, 565, 430, 35, 90)
    person(d, 330, 590, 285, 18, True, 'hip'); person(d, 470, 575, 250, 22, True)
    palm(d, 150, 570, 430, 14)
    for y, sl in ((430, -26), (500, 20)):
        d.polygon([(0, y), (W, y + sl), (W, y + sl + 40), (0, y + 40)], fill=248)
        for x in range(-20, W, 78): 
            yy = y + sl * x / W; d.polygon([(x, yy + 2), (x + 30, yy + 2), (x + 14, yy + 38), (x - 16, yy + 38)], fill=20)
    return im
def bank():
    im = sky(170, 235); d = ImageDraw.Draw(im); base = 520
    skyline(d, base, 188, 100, 300, None, 9)
    d.rectangle([150, 150, 1010, base], fill=214); d.rectangle([130, 130, 1030, 168], fill=240); d.rectangle([130, 168, 1030, 176], fill=95)
    from PIL import ImageFont
    f = ImageFont.truetype('C:/Windows/Fonts/ROCKB.TTF', 74); d.text((580, 224), 'BANK', font=f, fill=30, anchor='mm')
    for i in range(6):
        if i in (2, 3): continue
        x = 185 + i * 138; d.rectangle([x, 290, x + 104, 450], fill=70); d.polygon([(x, 450), (x + 60, 290), (x + 90, 290), (x + 30, 450)], fill=120); d.line([x + 52, 290, x + 52, 450], fill=230, width=5)
    d.rectangle([478, 280, 682, base], fill=40); d.line([580, 280, 580, base], fill=220, width=6); d.rectangle([466, 268, 694, 282], fill=245)
    d.rectangle([0, base, W, H], fill=130); d.rectangle([0, base, W, base + 14], fill=225)
    for x in (515, 580, 648): person(d, x, 548, 150, 14, False, 'up')
    car(d, 40, 640, 440, 28, 80); car(d, 690, 645, 450, 24, 80)
    person(d, 610, 640, 205, 10, True, 'hip')
    palm(d, 1085, 560, 420, 40, -.1)
    return im
def chase():
    im = sky(60, 215); d = ImageDraw.Draw(im); hz = 300
    d.ellipse([500, 150, 760, 410], fill=248)
    skyline(d, hz, 52, 40, 170, None, 13)
    d.rectangle([0, hz, W, H], fill=66); d.rectangle([0, hz, W, hz + 26], fill=150)
    d.polygon([(500, hz + 26), (680, hz + 26), (1500, H), (-300, H)], fill=100)
    for i in range(5):
        a, b = (i / 5) ** 2, ((i + .5) / 5) ** 2; Y = lambda t: hz + 30 + t * (H - hz - 30); wd = lambda t: 3 + t * 22
        d.polygon([(590 - wd(a), Y(a)), (590 + wd(a), Y(a)), (590 + wd(b), Y(b)), (590 - wd(b), Y(b))], fill=235)
    im = im.filter(ImageFilter.GaussianBlur(1.5)); d = ImageDraw.Draw(im)
    car(d, 60, 560, 380, 215, 60, False)
    car(d, 560, 625, 540, 22, 90)
    for x, y, L in ((455, 500, 90), (450, 530, 140), (1110, 560, 60)): d.line([x, y, x + L, y], fill=225, width=5)
    palm(d, 60, 380, 290, 16); palm(d, 1050, 390, 340, 16, -.1)
    return im
def air():
    im = sky(24, 96); d = ImageDraw.Draw(im); base = 600
    beam = Image.new('L', (W, H), 0); ImageDraw.Draw(beam).polygon([(500, 235), (520, 235), (760, 640), (250, 640)], fill=205)
    skyline(d, base, 14, 110, 280, 205, 21)
    im = Image.composite(Image.new('L', (W, H), 240), im, beam.filter(ImageFilter.GaussianBlur(9)).point(lambda v: int(v * .72))); d = ImageDraw.Draw(im)
    d.rectangle([0, base, W, H], fill=30); d.ellipse([240, 590, 770, 655], fill=242)
    person(d, 505, 628, 92, 8)
    c = 236
    d.ellipse([410, 130, 640, 238], fill=c); d.polygon([(590, 150), (900, 140), (905, 158), (620, 210)], fill=c); d.polygon([(880, 90), (925, 90), (915, 170), (890, 165)], fill=c)
    d.ellipse([890, 105, 945, 160], outline=200, width=5)
    d.polygon([(425, 180), (460, 142), (510, 136), (510, 188)], fill=50); d.polygon([(522, 136), (575, 140), (580, 188), (522, 188)], fill=50)
    d.rectangle([522, 100, 542, 134], fill=c); d.polygon([(260, 92), (800, 100), (800, 108), (260, 100)], fill=215)
    d.line([440, 262, 640, 262], fill=c, width=7); d.line([470, 232, 462, 262], fill=c, width=5); d.line([600, 228, 606, 262], fill=c, width=5)
    palm(d, 95, 640, 380, 8); palm(d, 1060, 645, 330, 8, -.1)
    return im

def storm():
    im = sky(70, 175); d = ImageDraw.Draw(im); base = 520; r = random.Random(11)
    for i in range(26):                                   # torn clouds, blown to the left
        x, y, w = r.randint(-100, W), r.randint(0, 230), r.randint(180, 460)
        d.polygon([(x, y), (x + w, y - 26), (x + w * .8, y + r.randint(20, 60)), (x + w * .2, y + 34)], fill=r.randint(38, 92))
    im = im.filter(ImageFilter.GaussianBlur(12)); d = ImageDraw.Draw(im)
    skyline(d, base, 62, 60, 190, None, 9)
    d.rectangle([0, base, W, H], fill=128)
    for i in range(46):                                   # the water in the street
        x, y = r.randint(-60, W), r.randint(base + 8, H); L = r.randint(60, 240)
        d.line([x, y, x + L, y - 4], fill=r.choice((60, 90, 205, 225)), width=r.randint(3, 7))
    def bent(x, y, h, c):                                 # a palm in the wind
        pts = [(x - h * .62 * (t / 20) ** 2, y - h * .92 * (t / 20) ** .9) for t in range(21)]
        for i in range(20): d.line([pts[i], pts[i + 1]], fill=c, width=max(4, int(h * .042 * (1.3 - i / 26))))
        tx, ty = pts[-1]
        for k in range(9):
            a = math.radians(150 + k * 11); L = h * r.uniform(.34, .5)
            for i in range(15):
                t = i / 14; px, py = tx + math.cos(a) * L * t, ty - math.sin(a) * L * t * .6 + L * .32 * t * t
                d.line([px, py, px - h * .05, py + h * .07 * math.sin(math.pi * min(1, t + .1))], fill=c, width=max(3, int(h * .016)))
    bent(1000, 610, 470, 14); bent(520, 560, 300, 26)
    d.line([(150, 575), (236, 250)], fill=18, width=12)   # a leaning stop sign
    cx, cy, R = 246, 214, 58
    d.polygon([(cx + R * math.cos(math.radians(22.5 + 15 + 45 * k)), cy + R * math.sin(math.radians(22.5 + 15 + 45 * k))) for k in range(8)], fill=28, outline=235)
    d.line([cx - 32, cy - 9, cx + 30, cy + 8], fill=240, width=13)
    d.polygon([(560, 600), (900, 588), (858, 648), (610, 650)], fill=242); d.polygon([(600, 598), (880, 588), (872, 604), (606, 612)], fill=70)  # a boat where the road was
    d.polygon([(690, 594), (700, 540), (790, 536), (806, 590)], fill=214); d.polygon([(712, 584), (718, 552), (776, 549), (784, 582)], fill=60)
    for i in range(210):                                  # rain, nearly sideways
        x, y = r.randint(-40, W + 100), r.randint(-20, H); L = r.randint(26, 74)
        d.line([x, y, x - L, y + L * .42], fill=r.choice((205, 230, 245)), width=2)
    return im

def halftone(im, name, lift):
    im = im.filter(ImageFilter.GaussianBlur(1.2)).point(lambda v: int(255 * (v / 255) ** lift))
    S = 2; big = Image.new('L', (W * S, H * S), 0); d = ImageDraw.Draw(big); px = im.load()
    step = 6.4; a = math.radians(45); ca, sa = math.cos(a), math.sin(a); R = int(math.hypot(W, H) / step) + 2
    for i in range(-R, R):
        for j in range(-R, R):
            u, v = i * step, j * step; x, y = u * ca - v * sa + W / 2, u * sa + v * ca + H / 2
            if -4 < x < W + 4 and -4 < y < H + 4:
                g = px[min(W - 1, max(0, int(x))), min(H - 1, max(0, int(y)))]
                r = math.sqrt(max(0, 1 - g / 255)) * step * .66
                if r > .5: d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=238)
    a_ = big.resize((W // 2, H // 2), Image.LANCZOS)
    out = Image.new('RGBA', a_.size, (26, 24, 22, 255)); out.putalpha(a_); out.save(f'assets/cards/paper_{name}.png', optimize=True)
for n, f, lift in (('court', court, 1.0), ('tape', tape, .5), ('bank', bank, .85), ('chase', chase, .55), ('air', air, .55), ('storm', storm, .7)): halftone(f(), n, lift)
