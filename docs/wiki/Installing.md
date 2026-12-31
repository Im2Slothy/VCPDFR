# Installing

> [!IMPORTANT]
> **Get the newest [ViceHook](https://github.com/0x000NULL/vicehook/releases/latest) first, also when you're updating VCPDFR.** You need
> **0.36.0 or newer**, and it isn't in VCPDFR's zip.

## What you need
- GTA VI **Xbox Series build 1.0.2.1**, running on a PC. Any launcher that loads **ViceHook** works: Suspect, Vodka Continued,
  Tequila, larp and the others [below](#your-mods-folder).
- **[ViceHook](https://github.com/0x000NULL/vicehook/releases)**, the newest one: **0.36.0 or newer**. With an older
  one the menu and hints blink while a unit's car is being made (before 0.34), and the plate reader can't read the plates that
  are on the cars (before 0.21). It isn't in VCPDFR's zip.
- Windows 10 or 11. Voice commands use Windows' own English (US) speech recognition, which Windows includes.

## Install
There's nothing to run: you copy files into your **mods folder**. [Where is it?](#your-mods-folder)

1. Close the game.
2. Download `ViceHook-<version>-windows-x64.zip` from the
   [newest ViceHook release](https://github.com/0x000NULL/vicehook/releases/latest), and copy `bin\ViceHook.dll` from it into your
   mods folder, over the old one if there is one. (Have it already? The first line of `mods\ViceHook.log` says which version.)
3. Download `VCPDFR-<version>.zip` from the [releases page](https://github.com/Im2Slothy/VCPDFR/releases) and open it. Copy
   **everything inside its `mods` folder** into your mods folder.
4. Start the game and load story mode. VCPDFR starts by itself. Press **M**.

Your mods folder should now have these in it:

```
mods\
  ViceHook.dll
  VCPDFR.asi
  vcpdfr\
```

Use one police mod at a time: take the `.asi` of any other one out of the folder.

**Rather not copy by hand?** Unpack the whole zip and run `install.bat` instead of step 3. It looks for your mods folder, asks which one if
you have several, and copies the same files. It downloads nothing, and it's plain text, so you can read what it does.

## Your mods folder
In most launchers it's a folder named **`mods` next to the program that runs the game**. If there isn't one, make it. Paste a path
that starts with `%LOCALAPPDATA%` into File Explorer's address bar to open it.

| Launcher | Mods folder | Turn something on? |
| --- | --- | --- |
| **Suspect** | `%LOCALAPPDATA%\Suspect\mods` | No |
| **Vodka Continued** | `mods` next to `vodka-continued.exe` | **Mods** page: **Native mods** on |
| **Tequila** | `mods` next to `tequila.exe` | No |
| **larp (LarpCity)**, **larp-more-better** | `mods` next to `larp.exe`, or `%LOCALAPPDATA%\larp\mods` | No |
| **Darner** | `%LOCALAPPDATA%\darner\mods` | No |
| **Mandy** | `mods` next to `leonida.exe`, or `%LOCALAPPDATA%\leonida\mods` | No |
| **clancy-larp** | `mods` next to `clancy.exe`, or `%LOCALAPPDATA%\clancy\mods` | No |
| **VIctory** and foxhound | `%LOCALAPPDATA%\victory\mods` | No |
| **Bogdy's VIctory** | `mods` next to `victory-amd.exe`, `victory-nvidia.exe` or `victory-intel.exe` | No |
| **VODKA** (the first one) | `mods` next to `vodka.exe`, or `%LOCALAPPDATA%\VODKA\mods` | No |
| **Vodka RDNA** | `%APPDATA%\app.vglalala.vodka-rdna\mods` | No |
| **Nerr** | `mods` next to `larp.exe` | **Load local DLL and ASI mods** on |
| **Coroq** | Any folder you like | **Mods** tab, **Add a mod…**, pick that folder's `ViceHook.dll` |
| **Kelvaroq** | Any folder you like | It needs ViceHook's loader: [the steps](https://github.com/0x000NULL/vicehook/blob/main/docs/wiki/launchers.md#kelvaroq) |

**With two folders to choose from,** use the one that already has `ViceHook.dll` in it, and only that one.

**Yours isn't here?** If it runs ViceHook, it runs VCPDFR: put VCPDFR's files where `ViceHook.dll` is.
[ViceHook's own list](https://github.com/0x000NULL/vicehook/blob/main/docs/wiki/launchers.md) has more launchers.

**It won't work on** PengVIn (it only loads Linux mods), or on Vesper, Keystone and Leonida, which don't load `.asi` mods.

**Did it load?** After you've played, there's a `ViceHook.log` in the mods folder and a `vcpdfr.log` in `mods\vcpdfr`. No logs? It's the
wrong folder, or mods are off in the launcher.

We don't have every launcher here. The folders come from the launchers' own guides and code, and from ViceHook's list. If
one is wrong, [tell us](https://github.com/Im2Slothy/VCPDFR/issues).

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
Update ViceHook first (step 2 above), then copy the new zip's files over the old ones. Your `vcpdfr.ini` is kept. ViceHook can reload plugins while the game
runs, and VCPDFR picks up where it was.

## Removing
Delete `VCPDFR.asi`. Delete `mods\vcpdfr\` too if you don't want to keep your settings and stats.

## Works with
VCPDFR is tested alongside **Kerosene**, **GoreVI** and **BrutalFistfightsVI**. If you also run
**Lightbar** (VISE) or **CopHolster**, turn off VCPDFR's own version (`lightbar = 0`, `duty_holster = 0`)
so the two don't both react to the same button.
