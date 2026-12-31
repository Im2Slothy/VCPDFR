#!/usr/bin/env python3
"""Checks translation files before they're merged: python tools/check_lang.py [lang/zh-CN.tsv ...] (all of lang/ without).

Problems (the line would be left out, or the file not read): not UTF-8, no tab, a gap (%s, %d, {place}) the English
hasn't got. Worth a look: a gap that was dropped, a backslash written twice, an invisible character, a line of an
older version, how much is done.
"""
import glob
import os
import re
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_lang  # noqa: E402

INVISIBLE = re.compile("[\u0000-\u0008\u000b-\u001f\u200b-\u200f\u202a-\u202e\u2060-\u2064\ufeff]")
GAP = re.compile(r"%(?:(\d+)\$)?[-+#0]*[\d*.]*(?:hh|h|ll|l|z)?([diuxXfFgGeEsc])|\{([A-Za-z0-9_]+)\}")


def unquoted(s):
    if len(s) > 1 and s[0] == s[-1] == '"' and '"' not in s[1:-1].replace('""', ""):
        return s[1:-1].replace('""', '"')
    return s


def unescaped(s):
    """\\n, \\t and \\\\ in a field, as the game reads them (langrules.h)."""
    return re.sub(r"\\([nt\\])", lambda m: {"n": "\n", "t": "\t", "\\": "\\"}[m.group(1)], s)


def gaps(s):
    return [(m.group(1), m.group(2), m.group(3)) for m in GAP.finditer(s.replace("%%", "  "))]


def check(path, texts, counted):
    name = os.path.basename(path)
    try:
        lines = open(path, encoding="utf-8-sig", newline="").read().replace("\r\n", "\n").split("\n")
    except UnicodeDecodeError as e:
        print("%s: not saved as UTF-8 (%s)" % (name, e))
        return 1
    bad, dropped, odd, old, done = [], [], [], 0, set()
    for i, line in enumerate(lines, 1):
        if not line.strip() or line.startswith(("#", "@")):
            continue
        if "\t" not in line:
            bad.append((i, "no tab between the English and the translation"))
            continue
        cells = line.split("\t")
        english, said = unescaped(unquoted(cells[0])).strip(), unescaped(unquoted(cells[1].strip())).strip()
        if english not in texts:
            old += 1
        if not said:
            continue
        have, use = gaps(english), gaps(said)
        plain = [g for g in have if not g[2]]
        names = {g[2] for g in have if g[2]}
        unnumbered = 0
        ok = True
        for number, _, named in use:
            if named and named.isdigit():
                ok = ok and 1 <= int(named) <= len(have)
            elif named:
                ok = ok and named in names
            elif number:
                ok = ok and 1 <= int(number) <= len(have)
            else:
                unnumbered += 1
        if not ok or unnumbered > len(plain):
            bad.append((i, "a gap the English hasn't got: %s" % said))
            continue
        if len(use) < len(have):
            dropped.append((i, english, said))
        if "\\\\" in said:
            odd.append((i, "shows two backslashes for one: %s" % said))
        if INVISIBLE.search(said):
            odd.append((i, "has an invisible character in it: %s" % said))
        done.add(english)
    n = len(done & counted)
    print("%s: %d of %d texts (%d%%), %d problem(s), %d with a gap dropped, %d this version has none of"
          % (name, n, len(counted), 100 * n // max(1, len(counted)), len(bad), len(dropped), old))
    for i, why in bad + odd:
        print("  line %d: %s" % (i, why))
    if "-v" in sys.argv:
        for i, e, s in dropped:
            print("  line %d drops a gap: %s -> %s" % (i, e, s))
    return 1 if bad else 0


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    sections = gen_lang.collect()
    texts = {t for _, rows in sections for t in rows}
    counted = {t for title, rows in sections if title not in (gen_lang.PIECES, gen_lang.ODD) for t in rows}
    files = [a for a in sys.argv[1:] if not a.startswith("-")] or [
        f for f in sorted(glob.glob(os.path.join(gen_lang.ROOT, "lang", "*.tsv"))) if os.path.basename(f) != "template.tsv"]
    if not files:
        print("no translations in lang/ yet")
    return max([check(f, texts, counted) for f in files], default=0)


if __name__ == "__main__":
    sys.exit(main())
