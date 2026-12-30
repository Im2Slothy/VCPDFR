# Installing

> [!IMPORTANT]
> **Get the newest [ViceHook](https://github.com/0x000NULL/vicehook/releases/latest) first, also when you're updating VCPDFR.** You need
> **0.36.0 or newer**, and it isn't in VCPDFR's zip.

## What you need
- GTA VI **Xbox Series build 1.0.2.1**, running on PC through a port such as **VODKA** or **larp**.
- **[ViceHook](https://github.com/0x000NULL/vicehook/releases)**, the newest one: **0.36.0 or newer**. With an older
  one the menu and hints blink while a unit's car is being made (before 0.34), and the plate reader can't read the plates that
  are on the cars (before 0.21). It isn't in VCPDFR's zip.
- Windows 10 or 11. Voice commands use Windows' own English (US) speech recognition, which Windows includes.

## Install
1. Close the game. Download `ViceHook-<version>-windows-x64.zip` from the
   [newest ViceHook release](https://github.com/0x000NULL/vicehook/releases/latest), and copy `bin\ViceHook.dll` from it into the
   port's mods folder, over the old one if there is one. The first line of `mods\ViceHook.log` says which version you have.
2. Download `VCPDFR-<version>.zip` from the [releases page](https://github.com/Im2Slothy/VCPDFR/releases)
   and unpack it anywhere.
3. Run `install.bat` from the unpacked folder. (By hand: copy everything inside the zip's `mods` folder into the port's mods
   folder.)
4. If you have another police mod, like **LPDFR**, remove its `.asi` (the installer puts `LPDFR.asi` aside for you): two police mods fight over the same world. Your
   LPDFR settings and career stats are carried over the first time VCPDFR runs.
5. Start the game and load story mode. VCPDFR starts by itself and shows how to open its menu.

## Where VCPDFR keeps its files
Everything is in `mods\vcpdfr\`:

| File or folder | What it holds |
| --- | --- |
| `vcpdfr.ini` | Settings, key bindings, the police cars it copied, career stats. See [Settings](Settings.md). |
| `callouts.ini` | The calls dispatch can send (written on first run; edit freely). |
| `callouts\` | Extra callout packs (`*.ini`). |
| `plugins\` | VCPDFR plugins (`*.dll`). Settings > Plugins shows which ones loaded and turns each one on or off. To remove one, delete its file. |
| `cards\` | The pictures of the driver licence and the plates. |
| `voices\` | Saved ElevenLabs lines, if you use ElevenLabs. |
| `vcpdfr.log` | What VCPDFR did this session. Send it with bug reports. |

## Updating
Update ViceHook first (step 1 above), then run the new zip's `install.bat`. Your `vcpdfr.ini` is kept. ViceHook can reload plugins while the game
runs, and VCPDFR picks up where it was.

## Removing
Delete `VCPDFR.asi`. Delete `mods\vcpdfr\` too if you don't want to keep your settings and stats.

## Works with
VCPDFR is tested alongside **Kerosene**, **GoreVI** and **BrutalFistfightsVI**. If you also run
**Lightbar** (VISE) or **CopHolster**, turn off VCPDFR's own version (`lightbar = 0`, `duty_holster = 0`)
so the two don't both react to the same button.
