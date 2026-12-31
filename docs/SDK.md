# The VCPDFR SDK

VCPDFR is a police station, and your mod can walk in. It has eleven desks: ask at the one you need, and it's done. The one
at the back is the wire, where everything that happens is called out as it happens.

| You write | Use | Your mod goes in |
|---|---|---|
| **C++** | `sdk/vcpdfr/vcpdfr.hpp` | `mods\vcpdfr\plugins\` (a DLL) |
| **C**, or anything that can load a C header | `sdk/vcpdfr/vcpdfr.h` | the same |
| **Lua or JavaScript** | [the wire](#the-wire) and [asking](#asking-over-the-wire) | your script mod's folder |
| **No code at all** | [a callout pack](CALLOUTS.md) | `mods\vcpdfr\callouts\` |

Want to see one first? They're all short:

- [Boat for sale](../sdk/vcpdfr/examples/boat-seller/boat-seller.cpp): a call from start to finish. Dale is selling a boat that
  isn't Dale's.
- [Notebook](../sdk/vcpdfr/examples/notebook/notebook.cpp): a page at the side of the screen that writes down your shift.
- [The storm desk](../sdk/vcpdfr/examples/lua-storm-desk/main.lua) (Lua): somebody at the county who stays up for hurricanes.
- [Lookouts](examples/lua/vcpdfr-lookouts/main.lua) (Lua): makes up a new call every few minutes.

## Your first plugin

You need the free Visual Studio Build Tools, with *Desktop development with C++*.

1. Make a folder, `my-plugin`, with one file in it, `my-plugin.cpp`:

   ```cpp
   #include "vcpdfr.hpp"
   using namespace vcpdfr;

   VCPDFR_PLUGIN("My plugin", "1.0", "Your name", "Says good morning.")
   {
     Row("Good morning", "Dispatch says it back.").press([] { radio::say("Good morning, " + shift::callsign() + "."); });
     return true;
   }
   ```

2. Run `sdk\vcpdfr\build.bat` with the folder behind it:

   ```
   sdk\vcpdfr\build.bat C:\code\my-plugin
   ```

3. Put `sdk\vcpdfr\build\myplugin.dll` in `mods\vcpdfr\plugins\`.
4. Start the game, or press **Insert** if it's running. **Settings > Plugins** shows your plugin and turns it on and off.
   Your row is in the police menu (**M**).

You can replace the DLL while the game runs: VCPDFR loads a copy. Press **Insert** and the new one is in.

The game's own functions (natives) come from ViceHook's SDK in `sdk/vicehook`: include `natives.h` before `vcpdfr.hpp`. A
`Person` turns into a `Ped` and a `Car` into a `Vehicle` by themselves.

## A call of your own

You make the scene. Dispatch, the way there, the blip, the menu and closing the call are VCPDFR's work.

```cpp
class BoatForSale : public Call
{
  Person dale;

  bool setup() override                     // you're 170 m away: make the scene
  {
    dale = suspect(2, 0);                   // somebody local, 2 m to the right of the spot
    dale.papers().name("Dale", "Pruitt").warrant("Theft of a vessel").nervous().file();
    return bool(dale);                      // false: there's nothing there, the call ends
  }
  void arrived() override
  {
    radio::say("The caller says it's their boat in the pictures.");
    after(12, [this] { if (!dale.stopped() && chance(45)) dale.chase("Ran from a boat sale"); });
  }
};

VCPDFR_PLUGIN("Boat for sale", "1.0", "You", "Somebody is selling a boat that isn't theirs.")
{
  add<BoatForSale>(CallCard("boats_seller", "Boat for sale", "The caller found their own boat for sale in {district}.").often(5));
  return true;
}
```

One object is made for each call that's offered, and it's gone when the call is over, so your members start fresh every time.

| Write | When it runs |
|---|---|
| `place(at, heading)` | Before it's offered. Fill both in and return `true`, or leave it out: VCPDFR finds a street. |
| `offered()`, `accepted()` | Dispatch has it for you; you took it. |
| `setup()` | You're 170 m away. The only one you have to write. |
| `arrived()` | You're there. |
| `frame()` | Every frame, from `setup()` to the end. |
| `over(how)` | Always the last one. Declined calls get it too. |

Inside a call: `suspect(right, ahead)`, `person(right, ahead)` and `car(right, ahead)` make somebody or something, in metres from
the spot. `after(seconds, ...)` does a thing later, if the call is still going. `end("Code 4")` ends it. When it's over, everybody
who wasn't a suspect goes back to being a person in the city.

On the card: `.arrival("...")` is what comes up when you get there, `.code3()` means lights and siren, `.often(6)` is how often
it comes up (ours are 2 to 12), `.onlyWhenOffered()` keeps it off dispatch's list until you call `offer("boats_seller")`,
`.youEndIt()` keeps it open when the suspects are dealt with, `.when(...)` decides if it's possible now.

No scene to build? `addText()` takes calls in the [callouts.ini format](CALLOUTS.md).

## The desks

In C++ they are namespaces (`radio::say("...")`) and things people can do (`man.arrest()`). In C you ask the station
(`station->radio->say("...")`). The names are the same, and `vcpdfr.h` has a line about each.

| Desk | What it does |
|---|---|
| **shift** | On duty or not, what you're doing (`VC_PATROL`, `VC_EN_ROUTE`, `VC_CHASE`...), patrol, detective or air, your callsign, department, district, car and partner. |
| **radio** | Dispatch says something, a notice, a card with lines, more units. |
| **people** | Stop, arrest, let go, charge. Whether somebody is stopped, in cuffs or a suspect. What their papers say. |
| **cars** | What the plate and a search turn up. The light bar on your car, and taking over the siren's sound. In C++: `Car` and `siren::`. |
| **chase** | Start one, end one, is there one. |
| **calls** | Calls of your own, the one you're on, one more suspect for it. |
| **evidence** | Put something in a bag, how many bags stand against somebody, is there news from the lab. |
| **career** | Your rank, how far the next one is, today's goal. To read only: points are earned on the street. |
| **city** | Make people and cars, give them back. The hurricane: `VC_STORM_NONE`, `_COMING`, `_OVERHEAD`, `_GONE`. |
| **menu** | A row in the police menu, closing it, keys you share with VCPDFR. |
| **wire** | Hear what happens. |

**A row** can have a value on the right and hide itself:

```cpp
Row("Notebook", "What you did today.").value([] { return open_ ? "OPEN" : "CLOSED"; }).shown([] { return shift::on(); }).press([] { open_ = !open_; });
```

**Something every frame**, like drawing: `everyFrame([] { ... });`. **Settings** go in `folder()`, which is
`mods\vcpdfr\plugins\`. Don't look beside your own DLL: it's running from a copy somewhere else.

## House rules

- **Stay on the game's thread.** Your script, a key handler, or whatever VCPDFR calls. Never a thread of your own.
- **`city::person` and `city::car` wait a few frames**, while the game loads the model. Use them in a call or in your own script, not
  while you're listening to the wire.
- **You don't have to clean up.** When your plugin is turned off, VCPDFR takes away your rows, calls, scripts and everything you
  listen to, and removes the people and cars you made. Only undo what it can't know about, with `whenStopped([] { ... })`: key
  handlers, threads, files you keep open.
- **If your plugin crashes** while VCPDFR is calling it, it's turned off with a note on screen, and the shift goes on. `vcpdfr.log`
  says where it was. (A crash in your own `everyFrame` is ViceHook's to catch.)
- **Leave the light bar's car to VCPDFR.** Ask for `siren::set(...)`, and take the siren with `siren::take()` if you make the sound.
- **Newer and older versions.** Desks only grow at the end. In C, `VC_HAS(station->city, storm)` tells you if the running VCPDFR
  has something. A plugin made for a newer SDK than the one that's running is told no at the door.

## The wire

Everything VCPDFR does goes out on ViceHook's event bus, as an event with a name and JSON text. Any mod can listen.

```cpp
listen("person.booked", [](const Event& e) { log(e.text("name") + ", " + std::to_string(e.list("charges").size()) + " charge(s)"); });
```
```lua
vh.on("vcpdfr.person.booked", function(_, v) vh.log(v.name .. ", " .. #v.charges .. " charge(s)") end)
```

`person.*` hears everything about people. A `person` in an event is a text like `"1A2B:3C4D"`: `e.person()` reads it in C++, and in
Lua you hand it back as it is. You hear it at the start of the next frame.

| Event | With |
|---|---|
| `vcpdfr.ready` | `version`, `sdk`. VCPDFR is open, and again after every reload: add your calls when you hear it |
| `vcpdfr.shift.start` | `department`, `department_key`, `callsign`, `job` (patrol, detective, air) |
| `vcpdfr.shift.end` | |
| `vcpdfr.status` | `code` (`VcStatus`), `status`, `on_duty`, `free`, `job`, `callsign`, `department`, `department_key`, `district`, `units`, `prisoners` |
| `vcpdfr.person.stopped` | `person`, `name`, `driving` |
| `vcpdfr.person.released` | `person`, `name`, `cited` |
| `vcpdfr.person.arrested` | `person`, `name`, `by_officer` (another one than you) |
| `vcpdfr.person.booked` | `name`, `charges` (a list), `how` |
| `vcpdfr.person.ticket` | `person`, `name`, `for`, `fine`, `court`, `signed` |
| `vcpdfr.evidence.bagged` | `bag` (its number), `what`, `district`, `from` |
| `vcpdfr.chase.start` | `person`, `reason`, `driving` |
| `vcpdfr.chase.end` | `outcome` |
| `vcpdfr.units.sent` | `unit` |
| `vcpdfr.shots_fired` | `district` |
| `vcpdfr.street.crime` | `kind`, `suspect`: something you saw happen |
| `vcpdfr.court.verdict` | `name`, `outcome`, `detail` |
| `vcpdfr.career.goal` | `goal`, `points`: today's goal is done |
| `vcpdfr.career.rank` | `rank`, `before`, `next` |
| `vcpdfr.storm` | `stage` (none, coming, overhead, gone), `line` |
| `vcpdfr.call.*`, `vcpdfr.calls.*` | [Calls](CALLOUTS.md#what-you-hear) |

## Asking over the wire

A Lua or JavaScript mod can't walk in, so it asks. In Lua: `vh.emit("vcpdfr.ask.say", {text = "Good morning."})`. (Lua mods need
ViceMenu.)

| Ask | With | |
|---|---|---|
| `vcpdfr.ask.status` | | You get a `vcpdfr.status` |
| `vcpdfr.ask.say` | `text` | Dispatch says it |
| `vcpdfr.ask.notice` | `text` | A line on the right |
| `vcpdfr.ask.card` | `title`, `lines` (one text, parted by `\n`), `colour` (`0xRRGGBBAA`, or leave it out) | |
| `vcpdfr.ask.units` | `unit`: `code2`, `code3`, `swat`, `air`, `ems`, `transport`, `k9`, `tow` | |
| `vcpdfr.ask.stop`, `vcpdfr.ask.arrest` | `person` | |
| `vcpdfr.ask.let_go` | `person`, `ticket` (true or false) | |
| `vcpdfr.ask.suspect` | `person`, `yes` | How other officers treat them |
| `vcpdfr.ask.charge` | `person`, `with` | |
| `vcpdfr.ask.evidence` | `person`, `what`, `where` | A bag with their name on it |
| `vcpdfr.ask.chase` | `person`, `why` | |
| `vcpdfr.ask.chase.end` | `how` | |
| `vcpdfr.ask.calls.suspect` | `person` | One more suspect for the call you're on |
| `vcpdfr.ask.calls.*` | | [Calls](CALLOUTS.md#what-you-ask) |

Desks that only answer questions (your rank, bags against somebody) are for plugins. Lua hears about them on the wire.

## From an .asi of your own

A mod that also works without VCPDFR can sit in the `mods` folder and look for the station itself, in C with `vcStation()`, in C++
with `station()`. It's empty while VCPDFR isn't there. Ask every time you need it and don't keep the answer: a reload builds a new
station. `vcpdfr.ready` says when it opens.

Nobody cleans up after an `.asi` that is taken out while the game runs, so take away your own rows and calls then.

## Building it another way

`build.bat` is a few lines around Microsoft's compiler: a DLL, C++17, with `sdk/vicehook/inc` in the include path and a
`ViceHook.lib` made from `ViceHook.def`. Other compilers for 64-bit Windows should do as well, but we haven't tried them.

A plugin in plain C exports what `VCPDFR_PLUGIN` does for you: `VcpdfrPluginStart`, and if you like `VcpdfrPluginBadge` and
`VcpdfrPluginStop`. The top of [vcpdfr.h](../sdk/vcpdfr/vcpdfr.h) shows one.

Plugins made for other police mods don't load here. VCPDFR says so in **Settings > Plugins** and leaves them alone.

## Licence

VCPDFR is GPL-3.0. `vcpdfr.h` and `vcpdfr.hpp` may also be used under the MIT licence, so your plugin can have any licence you like.
