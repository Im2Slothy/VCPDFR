# Releasing VCPDFR

How every release is made and written, so they all look the same. For whoever does it next, person or AI.

## The rules
- **Copying files comes first.** People install by copying the zip's `mods` folder into theirs. Never make a program or script the only
  way. `install.bat` is the extra for who wants it easier.
- **It works on every launcher that loads ViceHook.** Always link the
  [mods folder list](https://im2slothy.github.io/VCPDFR/wiki/Installing.html#your-mods-folder). A new popular launcher goes in
  [Installing](wiki/Installing.md) *and* in `tools/installer/install.ps1`.
- **Questions go to the Discord.** The link is in every release.
- **The notes are about VCPDFR.** No comparing with other mods. Who made what is on the Credits page, linked at the bottom.
- **Only what's in the zip.** Check that each thing in the notes is in the commit it was built from.
- Plain words, short lines, no hype. The Install part stays the same every time, only the version changes.
- Publishing waits for Im2Slothy's OK: the Discord bot announces it to everyone within 5 minutes.

## Version numbers
- **0.1.0, 0.2.0, 0.3.0**: new things to do in the game.
- **0.1.1, 0.1.2**: only fixes.
- Publish them as full releases. PortWatch, Americas Launcher's Install button and GitHub's *Latest* skip a *pre-release*, so tick that
  only for a real test build.
- PortWatch and the website find the new version by themselves. Nothing to submit again.

## Steps
1. Set `MOD_VERSION` in `src/core.h`, build it on your PC as always, and play it. If the siren changed, put its source in `vcls/`.
2. Commit and push. Tag that commit: `git tag v<version> <commit>`, then `git push origin v<version>`.
3. GitHub builds it from the code in this repository ([Actions](https://github.com/Im2Slothy/VCPDFR/actions), a few minutes) and puts
   `VCPDFR-<version>.zip`, `OneClick-VCPDFR-<version>.zip`, `VCLS-<version>.zip` and `VCLS-<version>-source.zip` in a **draft** release. Nobody sees a draft.
4. Take the zip **from the draft** and start it once in the game: that's the file people get, not the one from your PC. Look in it:
   `INSTALL.txt`, `install.bat`, `install.ps1` and a `mods` folder with `VCPDFR.asi` and `vcpdfr`, and no `VCLS.dll`: that one is an add-on people choose themselves, in its own zip. Scan it for viruses.
5. Write the notes in the draft: the format below. Leave *pre-release* off, unless it's a test build.
6. Get the OK, publish, then download the zip once from the public page and compare its SHA-256.

Something wrong before it's published? Delete the draft and the tag, fix it, tag again. Once it's published, never change a file or move
the tag: make a new version.

GitHub down? `tools/package.sh build/VCPDFR.asi vcls` makes the same four files on your PC, after `build.bat` and `vcls\build.bat`. Say in the notes
that this one was built by hand.

**Is this file really built from this code?** Anybody can check, with [GitHub's own tool](https://cli.github.com/):
`gh attestation verify VCPDFR-<version>.zip --repo Im2Slothy/VCPDFR`. It works for `VCPDFR.asi` and `VCLS.dll` too. 0.1.0 was still built by hand.

The website needs nothing: its Download button finds the newest release by itself, as long as the zip is named `VCPDFR-<version>.zip`.

## The format

```markdown
One or two sentences: what this is, or what this update is about.

## Install
There's nothing to run. You copy files into your game's `mods` folder.

1. Close the game.
2. Get the newest **[ViceHook](https://github.com/0x000NULL/vicehook/releases/latest)** (0.36.0 or newer) and copy `bin\ViceHook.dll` from its zip into your `mods` folder.
3. Download **`VCPDFR-<version>.zip`** below, open it, and copy everything inside its `mods` folder into yours.
4. Start story mode and press **M**.

**Where's my mods folder?** Usually a folder named `mods` next to the program that runs the game. [Here it is for every launcher](https://im2slothy.github.io/VCPDFR/wiki/Installing.html#your-mods-folder): Suspect, Vodka Continued, Tequila, larp, Darner and more.

**Want it easier?** Unpack the zip and run `install.bat`. It finds the folder and copies the same files.

**Updating?** Copy the new files over the old ones, or run `install.bat` again. Your settings and career stay.

**Stuck?** Ask on [Discord](https://discord.gg/Bcpfe7cdfY).

## What's new
- **The thing**: what you can do now, in one line.

## Still being tested
What's newest and may have bugs. Leave this part out if there's nothing.

---
For GTA VI Xbox Series build 1.0.2.1 on a PC, story mode only. `VCLS-<version>.zip` is an add-on, a siren panel: you don't need it to play. `VCLS-<version>-source.zip` is its source code. `OneClick-VCPDFR-<version>.zip` is for launchers that install mods by themselves. Who made what: [Credits](https://im2slothy.github.io/VCPDFR/wiki/Credits.html).
```
