"""Builds the website in docs/: index.html, the wiki as pages, and sitemap.xml. Run it after changing docs/wiki/*.md or
docs/site/index.template.html, from the repository's folder:

    pip install markdown-it-py
    python tools/site.py
"""
import html
import json
import re
from pathlib import Path

from markdown_it import MarkdownIt

SITE = "https://im2slothy.github.io/VCPDFR/"
REPO = "https://github.com/Im2Slothy/VCPDFR"
DISCORD = "https://discord.gg/Bcpfe7cdfY"
COUNT = "https://count.im2slothy.com/count"  # players on duty now
RELEASES = "https://api.github.com/repos/Im2Slothy/VCPDFR/releases?per_page=100"  # GitHub counts the downloads
RELEASED = True  # True once there's a public release: the Download button then leads to it

DOCS = Path("docs")
PAGES = [  # file, name in the menu
    ("Home", "Start"), ("FAQ", "Questions people ask"), ("Installing", "Installing"), ("Controls", "Controls"),
    ("Playing-a-Shift", "Playing a shift"), ("Backup-and-Units", "Backup and units"),
    ("First-Shift", "Your first shift"),
    ("Career-and-BOLOs", "Career and BOLOs"), ("Neighbourhood", "The neighbourhood"), ("Voice-Commands", "Voice commands"),
    ("On-Screen-UI", "On-screen UI"), ("Department-Vehicles", "Department vehicles"), ("Radio-and-Voices", "Radio and voices"),
    ("Customising", "Customising"), ("Translating", "Translating"), ("Settings", "Settings"),
    ("Troubleshooting", "Troubleshooting"), ("Building", "Building"), ("CALLOUTS", "Callout packs"), ("SDK", "SDK"),
    ("Credits", "Credits"),
    ("Jobs", "Detective, Air One, robberies"), ("Odd-Calls", "Odd calls"), ("Street-Crews", "Street crews"), ("Hurricane", "The hurricane"),
]
NAMES = dict(PAGES)
# What a search result says for a page: its title and description. People type "GTA 6", so that's in here.
# Pages that aren't listed use their own heading and first paragraph.
SEARCH = {
    "Home": ("VCPDFR wiki: guide to the GTA 6 police mod", "How to play as a cop in GTA 6 with VCPDFR: installing, controls, traffic stops, callouts, pursuits, evidence, K9 and career mode."),
    "FAQ": ("VCPDFR questions: the GTA 6 police mod explained", "Is VCPDFR free? Does it work on PS5 or Xbox? How do you pull someone over or arrest them? Short answers about the GTA 6 police mod."),
    "Installing": ("How to install VCPDFR, the GTA 6 police mod", "What you need and how to install VCPDFR on PC, step by step: the game build, ViceHook, the mods folder, updating and removing it."),
    "Controls": ("VCPDFR controls: keyboard and controller", "Every key and button in VCPDFR, the GTA 6 police mod, for keyboard and mouse or a controller, and how to change them."),
    "Playing-a-Shift": ("How to play as a cop in GTA 6: a VCPDFR shift", "A full police shift in GTA 6: go on duty, make traffic stops, answer 911 calls, investigate, arrest, chase and go to court."),
    "Backup-and-Units": ("Backup, SWAT, K9 and air support in VCPDFR", "Call patrol units, SWAT, a K9, a helicopter, EMS or a tow truck in VCPDFR, the GTA 6 police mod, and ride with a partner."),
    "Career-and-BOLOs": ("Police career mode in GTA 6: ranks and BOLOs in VCPDFR", "Rise from probationary officer to captain in VCPDFR, the GTA 6 police mod: points, ranks, repeat offenders and BOLOs."),
    "Neighbourhood": ("Life on the street in VCPDFR", "What happens around you on duty in VCPDFR, the GTA 6 police mod: people who come up to you, tips and trouble on the street."),
    "Jobs": ("Play as a detective in GTA 6: jobs in VCPDFR", "Work a case as a detective, run the camera of the police helicopter or stop a bank robbery in VCPDFR, the GTA 6 police mod."),
    "Odd-Calls": ("The strange 911 calls of Leonida in VCPDFR", "106 odd little calls in VCPDFR, the GTA 6 police mod: you decide how each one ends, and you can write your own."),
    "Voice-Commands": ("Voice commands in VCPDFR: talk to GTA 6 suspects", "Talk to suspects and dispatch with your own voice in VCPDFR, the GTA 6 police mod. All the phrases, and what to do if it can't hear you."),
    "On-Screen-UI": ("VCPDFR's screen, police laptop and MDT", "What's on your screen in VCPDFR, the GTA 6 police mod: the status bar, the police laptop (MDT), driver licenses, plates and the police menu."),
    "Department-Vehicles": ("GTA 6 police cars and departments in VCPDFR", "The police cars of every department in VCPDFR, the GTA 6 police mod: how they're made, undercover cars and customizing yours."),
    "Radio-and-Voices": ("Police radio and voices in VCPDFR", "Dispatch, callsigns and voices in VCPDFR, the GTA 6 police mod, and how to change who you hear."),
    "Customising": ("Customize VCPDFR: callouts, loadout and uniforms", "Change which callouts you get, what you carry and what you wear in VCPDFR, the GTA 6 police mod."),
    "Translating": ("Translate VCPDFR into your language", "Put VCPDFR, the GTA 6 police mod, in your own language with one plain text file. No programming needed."),
    "Settings": ("VCPDFR settings (vcpdfr.ini)", "Every setting of VCPDFR, the GTA 6 police mod, with what it does and what it starts at."),
    "Troubleshooting": ("VCPDFR not working? Fixes for the GTA 6 police mod", "Fixes for the common problems with VCPDFR, the GTA 6 police mod, where to find the log, and how to report a bug."),
    "Building": ("Build VCPDFR from source", "How to build VCPDFR, the open source GTA 6 police mod, and what each source file does."),
    "CALLOUTS": ("Make your own GTA 6 police callouts for VCPDFR", "Write callout packs for VCPDFR, the GTA 6 police mod, as plain text files or with the SDK."),
    "SDK": ("VCPDFR SDK: write plugins for the GTA 6 police mod", "Add callouts, menu rows and more to VCPDFR with a plugin: read what the player does, act on people and cars, start pursuits."),
}
# On the front page, and given to search engines as questions with answers. Keep every answer true.
QUESTIONS = [
    ("Can you be a cop in GTA 6?", "Not in the game by itself. With VCPDFR you can: go on duty in story mode, take 911 calls, pull people over and arrest them."),
    ("Is there an LSPDFR for GTA 6?", "LSPDFR is for GTA 5. VCPDFR is the same kind of police mod for GTA 6, made by other people."),
    ("Is it online police roleplay?", "No, it's single player. The people you stop talk, lie, ask for a lawyer and end up in court, so you can roleplay a whole shift on your own."),
    ("Does it work on PS5 or Xbox?", "No. It needs the game running on a PC. A PlayStation or Xbox controller works fine."),
    ("Is it free?", "Yes, all of it, and the code is open. It's an early test build, so expect rough edges."),
]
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
    better = SEARCH.get(name, (None, None))
    title, about = better[0] or title, better[1] or about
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
<meta property="og:type" content="article">
<meta property="og:site_name" content="VCPDFR">
<meta property="og:title" content="%(title)s">
<meta property="og:description" content="%(about)s">
<meta property="og:url" content="%(site)swiki/%(name)s.html">
<meta property="og:image" content="%(site)sshots/social.png">
<meta name="twitter:card" content="summary_large_image">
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


# The showcase on YouTube. Fill in all three once it's public, and it shows up under the top of the home page:
# the id is the part of the address after "watch?v=", the day is like 2026-12-31, the length like PT4M5S (4 min 5 s).
VIDEO, VIDEO_DAY, VIDEO_LENGTH = "wInDiTHsQ64", "2026-12-31T13:05:14-08:00", "PT3M"
VIDEO_TITLE = "GTA 6 Police Mod: One Night as a Cop in Story Mode (VCPDFR)"


def video():
    if not VIDEO:
        return ""
    return """<section class="video" id="video">
<h2>One night on duty.</h2>
<iframe src="https://www.youtube-nocookie.com/embed/%s?rel=0" title="%s" loading="lazy" referrerpolicy="strict-origin-when-cross-origin" allow="encrypted-media; picture-in-picture; fullscreen" allowfullscreen></iframe>
<p class="next">Everything you see is in the download: <a href="#soon">what's new</a>. <a href="https://www.youtube.com/watch?v=%s">Watch it on YouTube</a>.</p>
</section>
""" % (VIDEO, VIDEO_TITLE, VIDEO)


def data():
    """What the site is, in the form search engines read (schema.org)."""
    things = [
        {"@type": "WebSite", "name": "VCPDFR", "alternateName": "Vice City Police Department First Response", "url": SITE},
        {"@type": "SoftwareApplication", "name": "VCPDFR", "alternateName": "Vice City Police Department First Response",
         "description": "A free, open source police mod for GTA 6 (Grand Theft Auto VI) story mode on PC.", "url": SITE,
         "image": SITE + "shots/social.png", "applicationCategory": "GameApplication", "operatingSystem": "Windows 10, Windows 11",
         "license": "https://www.gnu.org/licenses/gpl-3.0.html", "sameAs": [REPO],
         "offers": {"@type": "Offer", "price": "0", "priceCurrency": "USD"}},
        {"@type": "FAQPage", "mainEntity": [
            {"@type": "Question", "name": ask, "acceptedAnswer": {"@type": "Answer", "text": answer}} for ask, answer in QUESTIONS]},
    ]
    if VIDEO:
        things.append({"@type": "VideoObject", "name": VIDEO_TITLE, "uploadDate": VIDEO_DAY, "duration": VIDEO_LENGTH,
                       "description": "Playing GTA 6 story mode as a cop with VCPDFR, a free, open source police mod for PC.",
                       "thumbnailUrl": "https://i.ytimg.com/vi/%s/maxresdefault.jpg" % VIDEO,
                       "embedUrl": "https://www.youtube.com/embed/" + VIDEO})
    return '<script type="application/ld+json">%s</script>' % json.dumps(
        {"@context": "https://schema.org", "@graph": things}, ensure_ascii=False).replace("</", "<\\/")


def index():
    live = '<p class="live" id="live" data-url="%s" data-releases="%s" hidden></p>' % (COUNT, RELEASES)
    plates = "\n".join('<img src="shots/wall/%s" alt="" width="320" height="160" loading="lazy">' % path.name
                       for path in sorted((DOCS / "shots" / "wall").glob("*.webp")))
    text = (DOCS / "site" / "index.template.html").read_text(encoding="utf-8")
    # Until there's a public release these lead to the project; count.js turns them into the download as soon as there is one.
    link = '<a%s href="' + REPO + ("/releases" if RELEASED else "") + '" data-get>%s</a>'
    text = text.replace("{{DOWNLOAD}}", link % (' class="button"', "<span>Download</span>" if RELEASED else "<span>Get it on GitHub</span>"))
    text = text.replace("{{VCPDFR}}", link % ("", "VCPDFR"))
    for name, value in {"DATA": data(), "QUESTIONS": "<dl>\n%s\n</dl>" % "\n".join(
                            "<dt>%s</dt><dd>%s</dd>" % (html.escape(ask, False), html.escape(answer, False)) for ask, answer in QUESTIONS),
                        "SITE": SITE, "REPO": REPO, "DISCORD_URL": DISCORD, "LIVE": live, "PLATES": plates,
                        "FOOTER": FOOTER % "wiki/",
                        "SCRIPT": '<script src="site/count.js" defer></script>'}.items():
        text = text.replace("{{%s}}" % name, value)
    text = text.replace("{{VIDEO}}\n", video())
    text = re.sub(r"\{\{PHOTO ([\w-]+)\}\}\n", photo, text)
    (DOCS / "index.html").write_text(text, encoding="utf-8", newline="\n")


for name in NAMES:
    page(name)
index()
(DOCS / "sitemap.xml").write_text(
    '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
    + "".join("<url><loc>%s</loc></url>\n" % address for address in
              [SITE] + ["%swiki/%s.html" % (SITE, name) for name in NAMES]) + "</urlset>\n", encoding="utf-8", newline="\n")
# The same list as plain text: Google says it can't fetch the .xml, though it's there and valid (2026-12-31).
(DOCS / "sitemap.txt").write_text(
    "".join(address + "\n" for address in [SITE] + ["%swiki/%s.html" % (SITE, name) for name in NAMES]), encoding="utf-8", newline="\n")
print("Built", len(NAMES) + 1, "pages")
