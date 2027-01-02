<p align="center">
  <img src="assets/brand/banner.gif" alt="VCPDFR: Vice City Police Department First Response" width="100%">
</p>

<h1 align="center">VCPDFR: a free police mod for GTA 6</h1>

<p align="center"><b>Play GTA VI story mode as a cop</b><br><sub>Forked from <a href="https://github.com/LPDFRMOD/LPDFR">LPDFR</a> by LPDFRMOD</sub></p>

<p align="center">
  <a href="https://im2slothy.github.io/VCPDFR/"><b>Website</b></a> ·
  <a href="https://github.com/Im2Slothy/VCPDFR/releases"><b>Download</b></a> ·
  <a href="#install">Install</a> ·
  <a href="#what-you-can-do">Features</a> ·
  <a href="#new-in-021">New in 0.2.1</a> ·
  <a href="#controls">Controls</a> ·
  <a href="docs/wiki/Home.md">Wiki</a> ·
  <a href="docs/wiki/FAQ.md">Questions</a> ·
  <a href="https://discord.gg/Bcpfe7cdfY"><b>Discord</b></a> ·
  <a href="https://github.com/Im2Slothy/VCPDFR/issues">Report a bug</a>
</p>

<p align="center">
  <a href="https://github.com/Im2Slothy/VCPDFR/releases"><img src="https://img.shields.io/github/downloads/Im2Slothy/VCPDFR/total?label=downloads&color=6D28D9" alt="Downloads"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL--3.0-120A1F" alt="Licence: GPL-3.0"></a>
</p>

<p align="center"><b>Like it? Press the star at the top of this page.</b> It helps other players find the mod.</p>

<p align="center"><a href="https://www.youtube.com/watch?v=wInDiTHsQ64"><img src="https://i.ytimg.com/vi/wInDiTHsQ64/maxresdefault.jpg" alt="Watch the video: one night as a cop in GTA 6 with VCPDFR (3 minutes, YouTube)" width="90%"></a></p>
<p align="center"><b><a href="https://www.youtube.com/watch?v=wInDiTHsQ64">One night on duty (3 minutes, YouTube)</a></b><br><sub>Everything you see is in the download: <a href="#new-in-020">what's new</a>.</sub></p>

Clock in at any department in Leonida, take calls, pull people over, talk to them, chase the ones who run and book the
ones who don't. It's in the spirit of LSPDFR, for keyboard and mouse or a controller.

> [!IMPORTANT]
> **This is an early test build.** Most of what's new here hasn't been tested much in the game yet. Expect rough edges, and
> please [tell us what breaks](https://github.com/Im2Slothy/VCPDFR/issues).
>
> It needs GTA VI **Xbox Series build 1.0.2.1** running on a PC, and **[ViceHook](https://github.com/0x000NULL/vicehook/releases/latest) 0.36.0 or newer**.

## Why I forked LPDFR

I'm Im2Slothy. VCPDFR started with [LPDFR](https://github.com/LPDFRMOD/LPDFR) 0.9.11. The LPDFRMOD team and the
contributors to the [earlier VCPDFR](https://github.com/TheLinuxChoiceee/VCPDFR) built the foundation I get to work
with today. I love what they've made.

This is the version I play and the place I try my own ideas. I'll keep building out things like the evidence system
and mouse interactions. VCPDFR goes its own way from here, and so does LPDFR.

That's what I like about open source. Play whichever version feels right to you. If that's LPDFR, go play LPDFR.
If you've got your own take, fork either project and build on it under the [GPL-3.0-or-later license](LICENSE).
Thanks to everyone who made it possible to pick this up and make it my own. [Full credits](docs/wiki/Credits.md)

## The third eye

**Look at it, right-click, done.** Hold **Alt** and an eye opens in the middle of your screen. Point it at a person or a
car, press the **right mouse button**, and pick what to do from a short list that fits the moment: ask for ID, run the
plate, order them out, cuff them, search the car.

No menu to dig through and no list of keys to learn. You don't have to use it, because everything has a key, a button or a
menu too, but we highly recommend it.

<p align="center"><img src="docs/shots/third-eye.webp" alt="Holding Alt at a bus stop: the eye points at a man, a short list opens, Ask for ID is picked and his Leonida licence slides in" width="90%"></p>

## What you can do

VCPDFR builds on LPDFR 0.9.11 for patrol, traffic stops, dispatch, AI backup, the in-car MDT, and career mode.
The sections below highlight what VCPDFR adds and changes. [Full credits](docs/wiki/Credits.md)

### Go on duty
Work for any of Leonida's **16 agencies**, from the Vice City police to the Highway Patrol, in their uniform and their cars.
Pick your officer, your car and the parts on it, then start at the station or right where you are.

<p align="center"><img src="docs/shots/duty.webp" alt="A Vice-Dale patrol car and a Vice City one parked by a painted wall" width="90%"></p>

### Pull people over
Get behind a car, signal it, and the driver finds a safe place to stop. Ask questions out loud or from a list, run them
through the sobriety tests, search the car, then write a ticket, give a warning or make an arrest.

VCPDFR adds new **Leonida driver licence artwork** and about **100 fitted plate designs** to the existing ID and plate checks.
Ask for ID to see the driver's details, or run the plate to see the design on the car.

<p align="center"><img src="docs/shots/traffic-stop.webp" alt="A traffic stop in the rain: the pickup's flamingo plate on a card, the radio call and the siren box" width="90%"></p>

<p align="center">
  <img src="docs/shots/license.webp" alt="The mod's blank Leonida driver licence" width="44%">
  <img src="docs/shots/plates.webp" alt="Twelve of the mod's licence plate designs" width="54%">
</p>
<p align="center"><sub>The mod's own art. In the game the licence is filled in.</sub></p>

### Talk
Hold **N** to speak to the person in front of you, and **K** to speak on the radio. Two keys, so a question to a driver never
goes out to dispatch. No microphone? Every line is in the menus too.

Want real conversations? Add your own free **Google Gemini** key and say anything you like: people answer in their own words,
remember what was said, lie when they have something to hide, and do what you tell them. It's off until you add a key.
*New, and still being tested.*

### Evidence and prints
After a shooting or a fight, look for what was left behind: casings, a dropped gun, blood. In the dark you need your **flashlight**.
Bag what you find, take it to
your laptop and run the analysis. Scan a stranger's **fingerprint** when they won't say who they are, test hands for gunshot
residue, dust a car's door, and have the car impounded. *New, and still being tested.*

<p align="center"><img src="docs/shots/evidence.webp" alt="Left: a numbered yellow marker where a shell casing fell. Right: the fingerprint scanner with a match, a name and no warrants" width="92%"></p>

<p align="center"><img src="docs/shots/lab.webp" alt="Fingerprints from a car door on the laptop: the bar fills, a match comes up with a name, and a button opens their page" width="90%"></p>

### Breathalyzer
Hold it up to a driver and it comes up on **your** screen, drawn after the yellow one real officers carry. They blow, a bar
fills, and **you take the sample** at the right moment. Too soon and they blow again. Over 0.08 goes in your evidence.
*New, and still being tested.*

<p align="center"><img src="docs/shots/breath.webp" alt="The yellow breathalyzer in three steps: held up and ready, the bar at the mark to take the sample, then .123 and over the limit" width="92%"></p>

### Add-on: lights and sirens (VCLS)
Your siren button works without this. Want the whole panel? **Vice City Lights & Sirens** is a download of its own: take
`VCLS-<version>.zip` from the [same page](https://github.com/Im2Slothy/VCPDFR/releases/latest) and copy its `mods` folder in the same way.
(In 0.2.0 it still came with the mod.) It has the panel you know from FiveM: the one of
[Luxart Vehicle Control](https://github.com/TrevorBarns/luxart-vehicle-control), by Lt. Caine, Faction and TrevorBarns. Lights in
stages, siren tones you step through, a manual siren and an air horn. The wail, yelp, piercer and horn are **recordings of a real
Whelen siren box**, by Jefflix. It's also made to work without VCPDFR.

<p align="center"><img src="docs/shots/vcls.webp" alt="Luxart Vehicle Control's panel on the screen: a slider for the lights, siren, horn, take down and lock buttons, with the wail on" width="55%"></p>

### Patrol CAD
Patrol CAD redesigns and extends LPDFR's in-car MDT with mouse controls, expanded records, and evidence views.
Run a name and one wide line says it first: **WARRANT**,
**CAUTION** or **NO WANTS**. Plates look like the real ones, and evidence like its bag's label. Set your status with one press,
take calls and send for units.

<p align="center"><img src="docs/shots/mdt.webp" alt="The laptop in the patrol car starts up, then a plate is run: Leonida's orange plate, the owner, and nothing on file" width="90%"></p>

<p align="center"><img src="docs/shots/mdt-pages.webp" alt="Patrol CAD on the laptop. Left: a person's page with a red WARRANT line, photo, license, arrests and car. Right: an evidence bag shown as its label, with a match" width="90%"></p>

### Take calls
Respond to **59 core callout types** inherited from LPDFR. Question witnesses, look over the scene, and find out what
happened. VCPDFR 0.2.0 adds a separate set of **106 odd calls**.

Write your own calls in a [text file](docs/CALLOUTS.md).

### New to the job?
[Sergeant Whitlock](docs/wiki/First-Shift.md) rides along on your first shift, if you like: five short lessons, each one done for real.

### Chase, and get help
Tackle runners, lay spike strips, ask for a PIT or call a roadblock. Backup, SWAT, EMS, a K9 and a tow truck come when you
ask. LPDFR's AI Air One can keep its light on whoever you lost. VCPDFR adds a playable Air One role with camera and
spotlight controls. It also adds a named training partner and changes how pursuits track escapes and count completed
chases.

<p align="center"><img src="docs/shots/pursuit.webp" alt="A patrol car chases a suspect under a highway bridge, with the police helicopter overhead calling out the way they went" width="90%"></p>

<p align="center"><img src="docs/shots/rights.webp" alt="An officer reads a handcuffed driver their rights, and the driver answers" width="90%"></p>

### Build a career, or don't
Turn on career mode to earn ranks, cars, units, the fingerprint scanner and your own crime lab, and meet the same criminals again.
Leave it off and everything is open from the start.

Career mode, court cases, and Internal Affairs carry over from LPDFR. VCPDFR adds evidence-based progression and updates
how disciplinary outcomes count toward shifts and promotions.

**Also in it:** traffic radar and plate reader, a partner or your own K9, shift reports, translations, and a Discord status
that shows what you're doing.

## New in 0.2.1
- **Your officer.** Dress your own officer piece by piece, men and women, in every department and in the air unit. Your look stays.
- **Backup in a chase with one press.** The radio button sends the helicopter or more cars, without a menu.
- **Five more languages:** German, Brazilian Portuguese, Indonesian, Polish and Russian. Simplified Chinese is finished, French and
  Spanish are up to date. [Most were made with AI](docs/wiki/Translating.md): tell us what sounds wrong.
- **Traffic goes round your stop**, or waits behind it, and the suspect's car can be searched and towed after they've been taken away.
- **The siren panel is an add-on now**, a [download of its own](https://github.com/Im2Slothy/VCPDFR/releases/latest).

And a lot of bugs are gone: [the whole list](https://github.com/Im2Slothy/VCPDFR/releases/tag/v0.2.1).

## New in 0.2.0

See the new scenarios in [the video](https://www.youtube.com/watch?v=wInDiTHsQ64).
[Report bugs](https://github.com/Im2Slothy/VCPDFR/issues) as you try them.

<table>
  <tr>
    <td width="50%" valign="top"><img src="docs/shots/detective.webp" alt="At night, an officer in uniform crouches next to a numbered yellow evidence marker" width="100%"><br><b>Detective</b><br>Whole cases instead of single calls. Search the scene, talk to people who lie to you, and find the one who did it.</td>
    <td width="50%" valign="top"><img src="docs/shots/air-one.webp" alt="Air One's heat camera over the rooftops: three people show up bright white" width="100%"><br><b>Air One</b><br>You're up in the helicopter, at the camera. Zoom in, switch to heat, find them, and send the units on the ground.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="docs/shots/robbery.webp" alt="An officer walks a handcuffed man in a white shirt past a blue van" width="100%"><br><b>Bank robberies</b><br>A crew with a car and a plan. Wait for them outside, go in loud, or call and talk when they have people inside.</td>
    <td width="50%" valign="top"><img src="docs/shots/crews.webp" alt="Watching a street from a parked car: a card says you have the picture, and what you have on The Valets" width="100%"><br><b>Street crews</b><br>Three crews work the city. Follow tips, watch from a distance, take the picture. With enough on them, you go and get them all.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="docs/shots/rooster.webp" alt="An officer carries a white rooster through a back yard" width="100%"><br><b>Odd calls</b><br>More than 100 little stories you won't hear on a normal shift. One of them is a rooster named Lieutenant Cluckers.</td>
    <td width="50%" valign="top"><img src="docs/shots/ledger.webp" alt="The Leonida Ledger's front page next to a street in Vice City: Good night, Lieutenant" width="100%"><br><b>The Leonida Ledger</b><br>Do something worth writing about, and it's on the front page at the start of your next shift.</td>
  </tr>
</table>

- **[Hurricanes](docs/wiki/Hurricane.md).** Clear the streets before it hits, take the emergencies while it's overhead, and help clean up the morning after.

More about [the detective, Air One and robberies](docs/wiki/Jobs.md), [street crews](docs/wiki/Street-Crews.md) and
[odd calls](docs/wiki/Odd-Calls.md). You pick your job, patrol, detective or Air One, on the start-of-shift screen.

## Install

There's nothing to run. You copy files into your game's `mods` folder. It works with every launcher that loads ViceHook: Suspect,
Vodka Continued, Tequila, larp, Darner and more. [Where's my mods folder?](docs/wiki/Installing.md#your-mods-folder)

1. Close the game.
2. Get the newest [ViceHook](https://github.com/0x000NULL/vicehook/releases/latest) and copy `bin\ViceHook.dll` from its zip into
   your `mods` folder, over the old one if there is one.
3. Download `VCPDFR-<version>.zip` from the [releases page](https://github.com/Im2Slothy/VCPDFR/releases) and copy everything inside
   its `mods` folder into yours. (Or unpack it and run `install.bat`, which does the same.)
4. Start the game and load story mode. VCPDFR starts by itself. Press **M**.

**Coming from LPDFR?** Take `LPDFR.asi` out of the mods folder: VCPDFR stays off while both are there. It starts
fresh, with its own settings and career. Plugins made for LPDFR don't load here: ours have [an SDK of their own](docs/SDK.md).

More in [Installing](docs/wiki/Installing.md) and [Troubleshooting](docs/wiki/Troubleshooting.md).

## Controls

| | Keyboard and mouse | Controller |
| --- | :---: | :---: |
| Third eye | hold **Alt**, then **right-click** | |
| Police menu | **M** | **LT + D-pad →** |
| Pull a car over | **B** | **LT + D-pad ←** |
| Talk to the person near you, by voice | hold **N** | hold **R3** |
| Talk on the radio, by voice | hold **K** | hold **R3** |
| Talk to someone, from a list | **Y** | **LT + D-pad ↑** |
| Radio page: calls and backup | **T** | **LT + D-pad ↓** |
| Patrol CAD, parked | **I** | **LT + B** |
| Radar and plate reader | **J** | radio page |

Change any of them in the police menu under **Controls**. [All the controls](docs/wiki/Controls.md).

## Your first shift

Press **M**, choose **Go on duty** and pick your car. Then wait for dispatch and press **T** to take the call, or go and find
trouble yourself. [Playing a shift](docs/wiki/Playing-a-Shift.md) takes you through all of it.

## Make it yours

- **Plugins** go in `mods\vcpdfr\plugins\`. Write your own with the [SDK](docs/SDK.md).
- **Calls** are plain text files: [make a callout pack](docs/CALLOUTS.md).
- **Your language** needs no programming: [translate VCPDFR](docs/wiki/Translating.md).

### Do whatever you want with it

I'm the main developer of this version, but there's no team to join and you don't have to ask me first.

- **Make your own.** [Fork it](https://github.com/Im2Slothy/VCPDFR/fork), change anything, give it your own name.
- **Make this one better.** Fixed or added something? [Send a pull request](https://github.com/Im2Slothy/VCPDFR/pulls).
  Small ones count. [How to build it](docs/wiki/Building.md).
- **Just want to talk?** Say hello on [our Discord](https://discord.gg/Bcpfe7cdfY).

The one rule comes from the [GPL-3.0-or-later license](LICENSE): if you share your version, share its code under the same
license and keep the credits.

## Credits

VCPDFR is a fork of [LPDFR](https://github.com/LPDFRMOD/LPDFR) by LPDFRMOD (from version 0.9.11), and carries on from the
[earlier VCPDFR](https://github.com/TheLinuxChoiceee/VCPDFR) that LPDFR grew out of. VCLS is based on
[6LS](https://github.com/LPDFRMOD/6LS), and its panel and button sounds are
[Luxart Vehicle Control](https://github.com/TrevorBarns/luxart-vehicle-control)'s. All four are GPL-3.0. Thank you to everyone who made them, and to the other projects
listed in [Credits](docs/wiki/Credits.md).

Licensed under [GPL-3.0-or-later](LICENSE). Not made, endorsed or supported by Rockstar Games or Take-Two Interactive.
