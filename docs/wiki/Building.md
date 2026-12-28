# Building from source

| Toolchain | Command |
| --- | --- |
| MinGW (MSYS2 `mingw-w64-x86_64-gcc`) | `./build-mingw.sh` |
| Visual Studio 2022 with "Desktop development with C++" | `build.bat` |

Both write `build\LPDFR.asi`. The ViceHook SDK is in `sdk\vicehook`.

`src/agency_recipes.inc` comes from the game's own vehicle data: how the game dresses each police model for each
department. A street police car is rolled from the model's base police record and the department's record; the file
holds, for each department and model, the slots of that look (the records it includes and chains followed, a factory
paint resolved to the paint parts a car holds) and a whole part list, which LPDFR hands to the game as one preset.
To make it again from your copy of the game, with [vicerpf](https://github.com/0x000NULL/vicerpf) (MIT):

```
vicerpf convert packs.rpf/packs/base/data/vehicles/vehicle_metadata.rpf/<model>/vehicleinfo.zmt -o <xml>/<model>
vicerpf convert packs.rpf/packs/base/data/vehicles/vehicle_metadata.rpf/common_vehicle.zmt -o <xml>/common_vehicle
python tools/gen_agency_recipes.py <xml> --check > src/agency_recipes.inc
```

Run these for every police model in `MODELS`. Entries are named `<model>/vehicleinfo` (give vicerpf a name list
with them). `--check` compares each recipe with the game's own police presets for that department, and
`--real <garagepolice.py>` (Save Garage's `engine/garagepolice.py`) with the part lists of cars the game itself put on
the street.

`src/undercover_cars.inc` is made from the same XML: the game's unmarked police cars and their paints.

```
python tools/gen_undercover.py <xml> > src/undercover_cars.inc
```

`src/wraith_art.inc` holds what the Wraith ARS 2X look is drawn from: the pictures and sounds of the original, and the
letters of three open fonts. It needs ffmpeg:

```
git clone https://github.com/WolfKnight98/wk_wars2x
python tools/gen_wraith.py wk_wars2x BarlowCondensed-SemiBold.ttf > src/wraith_art.inc
```

`tools/package.sh` makes the release zip, `build/LPDFR-<version>.zip`. It holds the installer, `LPDFR.asi`, the
pinned official ViceHook (downloaded once and checked against the release's SHA-256), the SDK and the licences.

## Source layout
| File | What it does |
| --- | --- |
| `main.cpp` | Startup, the main tick, the police menu, perf logging. |
| `duty.cpp` | Going on and off duty, stations, the patrol car, learning real police cars, relationships. |
| `uniform.cpp` | Uniforms (the character swap). |
| `shiftscreen.cpp` | The start of shift screen: finds a curb with a clear view, puts the officer and the car there, and starts the shift with them. |
| `parking.cpp`, `roomrules.h` | Finds a curb near you with room for a car: nobody and nothing in the way. |
| `shiftpanel.cpp`, `shiftstage.h` | How that screen looks, and where everything stands and what its cameras see. |
| `repair.cpp` | "You and your car" in the menu: the car repaired behind a dark screen, ammo and health refilled. |
| `armory.cpp`, `weaponparts.cpp`, `holster.cpp` | Duty weapons, the K17's weapon light, holster animations. |
| `contacts.cpp`, `persona.cpp`, `questions.cpp`, `records.cpp` | Stops, people, questions, records, arrests and booking. |
| `callouts.cpp` | Calls and the callouts API. |
| `cases.cpp`, `stories.inc` | Investigations: what really happened on a call, who says what, what there is to find. |
| `api.cpp` | The plugin API (`sdk/lpdfr/lpdfr.h`, [SDK](../SDK.md)): the function table, events, plugins' menu rows and callouts. |
| `pursuit.cpp` | Pursuits. |
| `backup.cpp`, `transport.cpp`, `tow.cpp`, `coroner.cpp` | Units. |
| `approach.cpp`, `pathdrive.h` | How units drive in along the road you came by, to their place behind your car. |
| `rolling.h` | When a unit's speed was taken off its car from one frame to the next, and is to be given back (used by `fleet.cpp`). |
| `safespot.h` | Follows the road ahead and finds a better place for a stopped driver: a side street, a lot, else further on; nothing of the game in it. |
| `menurows.h` | How the menu's rows are laid out: long texts go on over the next line, and the page scrolls by the rows' heights (used by `ui.cpp`). |
| `wayin.h` | Finds a drivable way over open ground (round trees, walls, water and steep banks) and drives a unit along it; nothing of the game in it. |
| `offroad.cpp` | Asks the game about the ground for `wayin.h` and steers backup, EMS, the K9, transport, the coroner and the tow truck in to you off the road, and out again. |
| `arrestscene.cpp`, `cuffing.h` | Cuffing, tackling, uncuffing and searching someone with the game's own clips, for you, backup, your partner and the tactical team; `cuffing.h` has where the two are through them, nothing of the game in it. |
| `caserules.h` | When the case of a call is over: what counts as something left to do, and as having left. |
| `escort.cpp`, `holding.h` | Walking a prisoner by the arm with the game's own clips, for you, backup and transport officers; `holding.h` has where the two stand and how they walk there, nothing of the game in it. |
| `k9partner.cpp`, `dogs.cpp`, `dogrules.h` | Your own police dog. `dogs.cpp` has a dog's moves (sitting, sniffing, a leap, in and out of a car), for the K9 unit too; `dogrules.h` its ways round and into a car, nothing of the game in it. |
| `airlight.cpp`, `lamprules.h` | Air One's searchlight: the game's own lamp, fitted to the helicopter and kept on the suspect; `lamprules.h` has what it points at and whether it really does. |
| `codefour.cpp`, `fourrules.h` | Four fingers up to Air One: the arm and the thumb from two of the game's clips at once, the crew's answer; `fourrules.h` has when it's offered and the timing. |
| `panelrules.h` | When the LT command panel stays shut (a foot chase), and when a press on it doesn't count; nothing of the game in it. |
| `wakerules.h` | Getting a prisoner who lies on the ground back on their feet: what comes next; nothing of the game in it. |
| `sobriety.cpp`, `sobrietyrules.h` | The field sobriety test and the breathalyzer with the game's own clips; `sobrietyrules.h` has where the two stand, where there's room for it and what a driver gets wrong, nothing of the game in it. |
| `gurney.h` | Where things go on the coroner's gurney and round it (the hands that push it, the body, its place beside a body); nothing of the game in it. |
| `anim.cpp` | Plays the game's own animation clips on a person or a thing. |
| `radar.cpp`, `platereader.cpp` | The traffic radar and the plate reader that comes on with it. |
| `wraith.cpp`, `wraithart.h`, `wraithstate.h` | The Wraith ARS 2X look: puts the two panels on the screen and plays their sounds; `wraithart.h` draws them into a picture, `wraithstate.h` is what they show, nothing of the game in either. |
| `panelsize.h` | Draws a panel at another size (the radar and the plate reader). |
| `plates.cpp`, `platetext.h` | What's on a car's license plate, read off the car through ViceHook. |
| `platerules.h` | Which plates the reader's cameras can see and what its windows show; nothing of the game in it. |
| `fleet.cpp`, `vparts.cpp`, `elights.cpp`, `lightbar.cpp` | Police vehicles: models, looks, parts, lights. |
| `scene.cpp` | Calm streets, shots fired, attackers, traffic control. |
| `voice.cpp` | Voice commands (SAPI). |
| `radio.cpp`, `radiofx.h`, `eleven.cpp`, `lines.cpp` | The radio, voices, what people say. |
| `outside.cpp`, `streetvoice.h`, `dryvoice.h` | People's voices from where they stand: `outside.cpp` knows where that is and plays them in stereo, `streetvoice.h` turns a recording into a voice in the street (tone, direction, distance, ground, walls), `dryvoice.h` first takes out the room it was recorded in; nothing of the game in the two headers. |
| `update.cpp`, `playing.cpp` | The check for a newer version; the count of people playing (its server is `server/count.py`). |
| `ui.cpp`, `input.cpp` | The overlay UI, button icons, input and bindings. |
| `padhold.h` | The game's own actions on the D-pad, A and B, switched off while LPDFR uses those buttons; nothing of the game in it. |
| `lang.cpp`, `langrules.h`, `lang_texts.inc` | Translations of what's on the screen: the files players write, how a text finds its line, and every text there is (collected by `tools/gen_lang.py`). |
| `game.cpp` | Wrappers around the game's natives. |

## Notes for contributors
- Code that calls the game's internal functions by address (`weaponparts.cpp`, `vparts.cpp`, `elights.cpp`)
  checks the game build and the functions' code bytes first, and reads memory only after checking it's
  readable: MinGW has no `__try`.
- Natives come from ScriptHook VI's database and VISE's research. Many are unnamed; comments say where each
  hash comes from.
- Keep per-frame work small: `perf:` lines show each part's cost.
- Added or changed a text players see? Run `python tools/gen_lang.py`: it collects them for translators. Text you draw
  goes through `lang::tr()` where it's measured and drawn, never where it's made or compared.
- A translation somebody sends in goes in `lang/`; `python tools/check_lang.py` checks it.
