"""The site's and README's pictures: the mod's own plates and licence, and a marked placeholder for each screenshot.
Run from the repository's folder: python tools/site_pictures.py. Needs Pillow."""
from pathlib import Path

from PIL import Image

OUT = Path("docs/shots")
PLATES = """LeonidaOranges ViceCityFlamingos LeonidaFlamingo WeGotGators ViceCityOceanarium StateTrooper
LeonidaClassicGreen ProtectMarineLife GlorianaDolphinWhite DonateBlood LeonidaBass LibertyCitySkyline""".split()
SHOTS = {  # file name: what the picture will show
    "third-eye": "The third eye: pointing at a driver",
    "traffic-stop": "A traffic stop",
    "mdt": "The Patrol CAD on the laptop",
    "vcls": "VCLS, lights and sirens",
    "duty": "Going on duty",
    "pursuit": "A pursuit with Air One overhead",
}


def plates():
    width, gap, across = 300, 16, 4
    pictures = [Image.open("assets/cards/plates/%s.png" % name).convert("RGBA") for name in PLATES]
    height = round(width * pictures[0].height / pictures[0].width)
    rows = -(-len(pictures) // across)
    sheet = Image.new("RGBA", (across * (width + gap) - gap, rows * (height + gap) - gap))
    for i, picture in enumerate(pictures):
        sheet.paste(picture.resize((width, height), Image.LANCZOS), (i % across * (width + gap), i // across * (height + gap)))
    sheet.save(OUT / "plates.webp", quality=86)


def placeholder(name, text):
    (OUT / (name + ".svg")).write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1280 720" role="img" aria-label="Screenshot coming: %s">'
        '<rect width="1280" height="720" fill="#120A1F"/><rect x="24" y="24" width="1232" height="672" rx="14" fill="none" '
        'stroke="#8B3DFF" stroke-width="3" stroke-dasharray="14 12"/><g font-family="Segoe UI,Arial,sans-serif" '
        'text-anchor="middle"><text x="640" y="350" font-size="44" font-weight="600" fill="#f3ecff">%s</text>'
        '<text x="640" y="405" font-size="28" fill="#b9a6d6">Screenshot coming</text></g></svg>\n' % (text, text),
        encoding="utf-8", newline="\n")


OUT.mkdir(exist_ok=True)
plates()
Image.open("assets/cards/license.png").convert("RGBA").resize((760, 480), Image.LANCZOS).save(OUT / "license.webp", quality=88)
Image.open("assets/brand/seal.png").convert("RGBA").resize((512, 512), Image.LANCZOS).save(OUT / "icon.png", optimize=True)
Image.open("assets/brand/logo.png").convert("RGBA").resize((600, 110), Image.LANCZOS).save(OUT / "logo.webp", quality=92)
Image.open("assets/brand/seal-white.png").convert("RGBA").resize((900, 900), Image.LANCZOS).save(OUT / "seal.webp", quality=90)
Image.open("assets/brand/social.png").convert("RGB").save(OUT / "social.png", optimize=True)
for name, text in SHOTS.items():
    placeholder(name, text)


def stamped(design, text, colour, out, scale=2):
    """A plate with a number on it, in the characters the mod stamps on them (80 by 152 each, a row a colour)."""
    letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-"
    glyphs = Image.open("assets/cards/glyphs.png").convert("RGBA")
    plate = Image.open("assets/cards/plates/%s.png" % design).convert("RGBA")
    plate = plate.resize((plate.width * scale, plate.height * scale), Image.LANCZOS)
    height = round(plate.height * 0.42)
    width, step = round(height * 80 / 152), round(height * 80 / 152 * 1.06)
    x, y = (plate.width - step * len(text)) // 2, round(plate.height * 0.335)
    for letter in text:
        i = letters.index(letter)
        glyph = glyphs.crop((i * 80, colour * 152, i * 80 + 80, colour * 152 + 152)).resize((width, height), Image.LANCZOS)
        plate.alpha_composite(glyph, (x, y))
        x += step
    plate.save(OUT / out, quality=90)


stamped("LeonidaClassicWhite", "VCPDFR", 1, "plate-vcpdfr.webp")

# Every plate, small, for the wall on the front page.
WALL = OUT / "wall"
WALL.mkdir(exist_ok=True)
for path in sorted(Path("assets/cards/plates").glob("*.png")):
    if path.stem != "Unknown":
        Image.open(path).convert("RGBA").resize((320, 160), Image.LANCZOS).save(WALL / (path.stem + ".webp"), quality=80)
