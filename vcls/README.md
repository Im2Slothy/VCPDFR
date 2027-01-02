# Vice City Lights & Sirens (VCLS)

A siren controller for GTA VI story mode, built to work and sound like the ones in Florida patrol cars. It's an add-on for
[VCPDFR](https://github.com/Im2Slothy/VCPDFR) that you install yourself, and it can be used without it.

- **Tap Q** for the lights and **tap R** for the siren, which stays on. Tap R again for the next tone, or hold it to sound
  the siren only while you hold.
- Wail, yelp, pierce and warble, a low rumbler and an air horn. The tones are made by the mod, tuned to published US siren
  figures, and stop at once. Your own sound files work too.
- The panel of Luxart Vehicle Control, as FiveM players know it. A bigger one with every key, laid out like the control heads
  in real patrol cars, is a choice in the menu.
- Every key, look and tone can be changed in game: press `\`.

An early test build. It needs [ViceHook](https://github.com/0x000NULL/vicehook/releases).

## Build
Run `build.bat` (Visual Studio 2022 or its Build Tools, C++ workload). `build.bat tests` and `build.bat world` run the tests.

## Credits
VCLS is a changed version of [6LS](https://github.com/LPDFRMOD/6LS) 1.5.4 by LPDFRMOD, changed since December 2026. The siren
panel's pictures and the button sounds are those of [Luxart Vehicle Control](https://github.com/TrevorBarns/luxart-vehicle-control),
unchanged: coded by Lt. Caine, ELS clicks by Faction, additional modification by TrevorBarns.
Licensed under the GPL-3.0, like the original: see [LICENSE](LICENSE).
