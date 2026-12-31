"""Builds the website in docs/: index.html, the wiki as pages, and sitemap.xml. Run it after changing docs/wiki/*.md or
docs/site/index.template.html, from the repository's folder:

    pip install markdown-it-py
    python tools/site.py
"""
import html
import re
from pathlib import Path

from markdown_it import MarkdownIt

SITE = "https://im2slothy.github.io/VCPDFR/"
REPO = "https://github.com/Im2Slothy/VCPDFR"
DISCORD = "https://discord.gg/hUNj5nTa9g"
COUNT = "https://count.im2slothy.com/count"  # players on duty now
RELEASES = "https://api.github.com/repos/Im2Slothy/VCPDFR/releases?per_page=100"  # GitHub counts the downloads
RELEASED = False  # True once there's a public release: the Download button then leads to it

DOCS = Path("docs")
PAGES = [  # file, name in the menu
    ("Home", "Start"), ("FAQ", "Questions people ask"), ("Installing", "Installing"), ("Controls", "Controls"),
    ("Playing-a-Shift", "Playing a shift"), ("Backup-and-Units", "Backup and units"), ("Jobs", "Jobs"), ("Odd-Calls", "Odd calls"),
    ("First-Shift", "Your first shift"), ("Street-Crews", "Street crews"), ("Hurricane", "The hurricane"),
    ("Career-and-BOLOs", "Career and BOLOs"), ("Neighbourhood", "The neighbourhood"), ("Voice-Commands", "Voice commands"),
    ("On-Screen-UI", "On-screen UI"), ("Department-Vehicles", "Department vehicles"), ("Radio-and-Voices", "Radio and voices"),
    ("Customising", "Customising"), ("Translating", "Translating"), ("Settings", "Settings"),
    ("Troubleshooting", "Troubleshooting"), ("Building", "Building"), ("CALLOUTS", "Callout packs"), ("SDK", "SDK"),
    ("Credits", "Credits"),
]
NAMES = dict(PAGES)
FOOTER = """<footer>
<p>Free and open source, GPL-3.0. <a href="%sCredits.html">Credits</a></p>
<p>Not made, endorsed or supported by Rockstar Games or Take-Two Interactive.</p>
</footer>"""


def slug(text):
    """The same address GitHub gives a heading. The Discord bot links to these too."""
    return re.sub(r"[^\w\- ]", "", text.lower()).strip().replace(" ", "-")


def link(target, folder):
    """Where a link in a .md file goes on the site. folder: the .md file's own."""
    if re.match(r"[a-z]+:|#", target):
        return target
    path, _, anchor = target.partition("#")
    full = (folder / path).resolve().relative_to(Path.cwd().resolve())
    anchor = "#" + anchor if anchor else ""
    if full.suffix == ".md" and full.stem in NAMES and full.parts[0] == "docs":
        return full.stem + ".html" + anchor
    if full.parts[0] == "docs" and full.suffix in (".svg", ".png", ".jpg", ".webp"):
        return "../" + full.relative_to("docs").as_posix()
    return "%s/blob/main/%s%s" % (REPO, full.as_posix(), anchor)


def render(source):
    markdown = MarkdownIt("commonmark", {"html": True}).enable(["table", "strikethrough"])
    text = source.read_text(encoding="utf-8")
    text = re.sub(r"^> \[!\w+\]\n", "", text, flags=re.M)  # GitHub's coloured boxes: a plain quote here
    tokens, used, title, about = markdown.parse(text), {}, source.stem, ""
    for i, token in enumerate(tokens):
        if token.type == "heading_open":
            words = "".join(part.content for part in tokens[i + 1].children if part.type in ("text", "code_inline"))
            if token.tag == "h1":
                title = words
            else:
                name = slug(words)
                used[name] = used.get(name, -1) + 1
                token.attrSet("id", name + ("-%d" % used[name] if used[name] else ""))
        elif token.type == "inline":
            if not about and tokens[i - 1].type == "paragraph_open" and tokens[i - 1].level == 0:
                about = " ".join("".join(" " if part.type == "softbreak" else part.content for part in token.children
                                         if part.type in ("text", "code_inline", "softbreak")).split())
            for part in token.children:
                if part.type == "link_open":
                    part.attrSet("href", link(part.attrGet("href"), source.parent))
    body = markdown.renderer.render(tokens, markdown.options, {})
    body = re.sub(r'(<img[^>]*src=")([^"]+)', lambda m: m[1] + link(m[2], source.parent), body)
    body = body.replace("<table>", '<div class="scroll"><table>').replace("</table>", "</table></div>")
    return title, about, body


def page(name):
    source = DOCS / (name + ".md") if name in ("CALLOUTS", "SDK") else DOCS / "wiki" / (name + ".md")
    title, about, body = render(source)
    if len(about) > 155:
        about = about[:155].rsplit(" ", 1)[0] + "…"
    menu = "".join('<li><a href="%s.html"%s>%s</a></li>' % (file, ' aria-current="page"' if file == name else "", label)
                   for file, label in PAGES)
    (DOCS / "wiki" / (name + ".html")).write_text("""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>%(title)s</title>
<meta name="description" content="%(about)s">
<link rel="canonical" href="%(site)swiki/%(name)s.html">
<meta name="theme-color" content="#6d28d9">
<link rel="icon" href="../shots/icon.png">
<link rel="stylesheet" href="../site/style.css">
</head>
<body>
<a class="skip" href="#main">Skip to the content</a>
<header class="top">
<a class="brand" href="../"><img src="../shots/logo.webp" alt="VCPDFR" width="600" height="110"></a>
<nav aria-label="Main"><a href="../#install">Install</a><a href="../#keys">Keys</a><a href="Home.html" aria-current="true">Wiki</a><a href="%(discord)s">Discord</a><a href="%(repo)s">GitHub</a></nav>
</header>
<div class="wiki">
<nav class="side" aria-label="Wiki pages"><details open><summary>Wiki pages</summary><ul>%(menu)s</ul></details></nav>
<main class="page" id="main">
%(body)s</main>
</div>
%(footer)s
<script>if (innerWidth < 832) document.querySelector(".side details").open = false</script>
</body>
</html>
""" % {"title": html.escape("%s · VCPDFR" % title if "VCPDFR" not in title else title), "about": html.escape(about),
       "site": SITE, "discord": DISCORD, "repo": REPO, "name": name, "menu": menu, "body": body, "footer": FOOTER % ""},
        encoding="utf-8", newline="\n")


def webp_size(data):
    """A WebP picture's width and height, so the page keeps room for it while it loads."""
    if data[12:16] == b"VP8X":
        return 1 + int.from_bytes(data[24:27], "little"), 1 + int.from_bytes(data[27:30], "little")
    if data[12:16] == b"VP8L":
        bits = int.from_bytes(data[21:25], "little")
        return 1 + (bits & 0x3FFF), 1 + (bits >> 14 & 0x3FFF)
    return int.from_bytes(data[26:28], "little") & 0x3FFF, int.from_bytes(data[28:30], "little") & 0x3FFF


def photo(match):
    """The picture docs/shots/NAME.webp with its description in NAME.txt. Nothing until it's there.
    If it moves, NAME-still.webp is for people who have animations turned off."""
    file = DOCS / "shots" / (match[1] + ".webp")
    if not file.exists():
        return ""
    words = file.with_suffix(".txt")
    alt = words.read_text(encoding="utf-8").strip() if words.exists() else "VCPDFR in the game"
    image = '<img src="shots/%s" alt="%s" width="%d" height="%d" loading="lazy">' % (
        file.name, html.escape(alt), *webp_size(file.read_bytes()))
    still = file.with_name(match[1] + "-still.webp")
    if still.exists():
        image = '<source media="(prefers-reduced-motion:reduce)" srcset="shots/%s">%s' % (still.name, image)
    return '<picture class="photo">%s</picture>\n' % image


def index():
    live = '<p class="live" id="live" data-url="%s" data-releases="%s" hidden></p>' % (COUNT, RELEASES)
    plates = "\n".join('<img src="shots/wall/%s" alt="" width="320" height="160" loading="lazy">' % path.name
                       for path in sorted((DOCS / "shots" / "wall").glob("*.webp")))
    text = (DOCS / "site" / "index.template.html").read_text(encoding="utf-8")
    link = '<a%s href="' + REPO + '/releases">%s</a>'
    text = text.replace("{{DOWNLOAD}}", link % (' class="button"', "Download") if RELEASED else
                        '<span class="button soon">Download coming soon</span>')
    text = text.replace("{{VCPDFR}}", link % ("", "VCPDFR") if RELEASED else "VCPDFR (coming soon)")
    for name, value in {"SITE": SITE, "REPO": REPO, "DISCORD_URL": DISCORD, "LIVE": live, "PLATES": plates,
                        "FOOTER": FOOTER % "wiki/",
                        "SCRIPT": '<script src="site/count.js" defer></script>'}.items():
        text = text.replace("{{%s}}" % name, value)
    text = re.sub(r"\{\{PHOTO ([\w-]+)\}\}\n", photo, text)
    (DOCS / "index.html").write_text(text, encoding="utf-8", newline="\n")


for name in NAMES:
    page(name)
index()
(DOCS / "sitemap.xml").write_text(
    '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
    + "".join("<url><loc>%s</loc></url>\n" % address for address in
              [SITE] + ["%swiki/%s.html" % (SITE, name) for name in NAMES]) + "</urlset>\n", encoding="utf-8", newline="\n")
print("Built", len(NAMES) + 1, "pages")
