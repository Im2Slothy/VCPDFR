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
        '<rect width="1280" height="720" fill="#150b24"/><rect x="24" y="24" width="1232" height="672" rx="14" fill="none" '
        'stroke="#7B2FF7" stroke-width="3" stroke-dasharray="14 12"/><g font-family="Segoe UI,Arial,sans-serif" '
        'text-anchor="middle"><text x="640" y="350" font-size="44" font-weight="600" fill="#f3ecff">%s</text>'
        '<text x="640" y="405" font-size="28" fill="#b9a6d6">Screenshot coming</text></g></svg>\n' % (text, text),
        encoding="utf-8", newline="\n")


OUT.mkdir(exist_ok=True)
plates()
Image.open("assets/cards/license.png").convert("RGBA").resize((760, 480), Image.LANCZOS).save(OUT / "license.webp", quality=88)
Image.open("assets/brand/icon.png").resize((256, 256), Image.LANCZOS).save(OUT / "icon.png", optimize=True)
for name, text in SHOTS.items():
    placeholder(name, text)
