# Translating VCPDFR

VCPDFR can show its menus, cards, laptop, calls and subtitles in your language. A translation is a plain text file.
You don't need to build anything, and the file goes on working when VCPDFR is updated.

The voices, the voice commands and `vcpdfr.log` stay English.

## Using a translation
1. Put the `.tsv` file in `mods\vcpdfr\lang\`.
2. In the police menu, go to **Settings → Language** and pick it with left and right.

What the file doesn't have shows in English.

These are in the download already, so you only have to pick one:
- **简体中文** (Simplified Chinese) by [CSTG-XiaoAI](https://github.com/CSTG-XiaoAI):
  [zh-CN.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/zh-CN.tsv). The rest was done with AI, so a
  Chinese speaker will find things to fix. [Tell us](https://github.com/Im2Slothy/VCPDFR/issues).
- **Français** (French) by **authentik91**: [fr-FR.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/fr-FR.tsv)
- **Bahasa Indonesia** (Indonesian) by **Fahlevvys**: [id.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/id.tsv)
- **Español** (Spanish): [es.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/es.tsv)
- **Deutsch** (German): [de.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/de.tsv)
- **Português (Brasil)** (Brazilian Portuguese): [pt-BR.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/pt-BR.tsv)
- **Polski** (Polish): [pl.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/pl.tsv). Some of the stories are still in English.
- **Русский** (Russian): [ru.tsv](https://github.com/Im2Slothy/VCPDFR/raw/main/lang/ru.tsv). Some of the stories are still in English.

Spanish, German, Portuguese, Polish and Russian were translated with AI, and nobody who speaks them has read it all yet.
[Tell us](https://github.com/Im2Slothy/VCPDFR/issues) what sounds wrong, or send your own version.

## Making one
1. **Settings → Language → Start a new translation.** VCPDFR writes a file with every text it shows to
   `mods\vcpdfr\lang\` and starts using it. It's named after the language Windows is in (`zh-CN.tsv`), or
   `my-language.tsv` when that's English. You can rename it: pick it again in the menu afterwards.
2. **Open the folder** (on the same page) shows you the file. Open it in a text editor (Notepad is fine) or a spreadsheet.
3. Each line is the English, a tab, and your translation. Type yours after the tab:

   ```
   Settings	Ajustes
   Arrest %s	Arrestar a %s
   ```

4. Save. The game reads the file again within two seconds and tells you how much is done.

Fill in `@language` at the top with the language's own name (the menu shows that) and `@by` with yours. The sections
are in order: menus and what's on the screen come first, the stories behind calls last. Lines you leave empty stay
English, so you can do it bit by bit.

### Gaps
`%s`, `%d`, `%.1f` and `{place}` are gaps the game fills in: a name, a number, a place.

- Keep them. `Copy %s, K9 unit en route.` needs its `%s`, or the callsign is lost.
- To change their order, number them: `%s has %d arrests` can become `%2$d arrests: %1$s`.
- One that makes no sense in your language can go, like the `s` of `%d call%s`.
- `%%` is a percent sign.

A line with a gap the English doesn't have is left out. **Lines with a problem** on the Language page lists those, with
their line numbers.

### Finding what's left
Turn on **Note what the file doesn't have**. Texts you see in the game that your file has no line for are written to
a file ending in `.missing.tsv` beside it. Copy those lines into your file and translate them. Texts of plugins and
your own calls turn up there too.

The last section of the file, *Pieces of longer texts*, is optional. Some of those are only ever in the log. Do the
ones you see in English on the screen.

### After an update
When a new version of VCPDFR brings new texts, **Add new texts to this file** puts them into yours, without a
translation. Everything you did stays, and your file as it was is kept as `.tsv.bak`.

## Sharing it
Send the file in a [pull request](https://github.com/Im2Slothy/VCPDFR/pulls) (put it in `lang/`), or attach it to an
[issue](https://github.com/Im2Slothy/VCPDFR/issues). You're credited, by the name in `@by`.

`python tools/check_lang.py lang/zh-CN.tsv` checks a file the way the game reads it, and says how much of it is done.
`lang/template.tsv` is the empty file of the current source, if you'd rather start without the game.

## Good to know
- Save the file as **UTF-8**. Notepad does. From a spreadsheet, choose UTF-8 or Unicode text, separated by tabs.
- VCPDFR draws text with Windows' fonts. Chinese, Japanese, Korean and Cyrillic work. Languages written from right to
  left haven't been tried.
- People's names, street names, callsigns and license plates stay as they are.
- A drunk's slurred words show as the plain translation.
