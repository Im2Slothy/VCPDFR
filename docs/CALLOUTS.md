# Making callouts for VCPDFR

There are two ways to add calls, and you can use both:

- **[A callout pack](#callout-packs):** an `.ini` file dropped into `mods\vcpdfr\callouts\`. No code.
- **[A mod](#calls-from-a-mod):** Lua, JavaScript or a plugin. It can make calls up while you play, offer them and hear how they end.

Both use the same call format.

## Where calls come from

VCPDFR reads its calls in this order. A later section with the same `[id]` replaces an earlier one:

1. VCPDFR's built-in calls (35 of them; their ids are listed at the end of this page).
2. `mods\vcpdfr\callouts.ini`, your own edits.
3. Every `.ini` in `mods\vcpdfr\callouts\`, in alphabetical order (name a pack `zz-...` to load it last).
4. Calls that mods add.

To turn off a built-in call, add its section with `enabled=0`. After editing the files, choose
**Settings → Reload callouts.ini** (or `vcpdfr reload` in the ViceHook console). Anything wrong (a key or
kind that doesn't exist, a twist that isn't understood, a call left out) is reported in `vcpdfr.log` and
`ViceHook.log` with the file and the line. Save the files as UTF-8.

## The call format

```ini
[burglary]
title=Burglary in progress|Break-in in progress
details=A homeowner hears someone breaking in.|Someone is climbing through a window in {district}.
on_scene=Clear the house.
kind=single
suspects=1-2
comply=20
flee=60
fight=20
armed=15
weight=8
code=3
event=near:20 30% -> flee:all
event=after:20 25% -> accomplice:flee
event=arrive -> radio:{callsign}, caller says the suspects are still inside.
```

| Key | What it does |
|---|---|
| `title` | What dispatch calls it. |
| `details` | What the caller reported (shown when you respond). |
| `on_scene` | Shown when you arrive (optional). |
| `kind` | `single` (people on foot), `assault` (an attacker and a victim), `group` (people fighting each other), `driver`, `racers` (two drivers), `officer` (someone attacking an officer), `fire` (a fire to deal with) |
| `place` | Where it happens, for people on foot: `store`, `gas`, `bar`, `food`, `bank`, `park`, `venue`, `home`, `gym` or `street`, one or several (`store,gas`). VCPDFR picks a named place of that kind at the right distance, or a street when there is none. Left out, VCPDFR's own calls go where they fit and others happen on a street. Driving calls always happen on the road. |
| `suspects` | How many people, for `single` and `group` calls: `2` or a range like `1-3` (up to 4). |
| `comply` / `flee` / `fight` | How likely each reaction is when you arrive (relative weights). |
| `armed` | Percent chance each suspect has a gun. |
| `warrant`, `drunk`, `stolen` | `1` gives the suspect a warrant, drink in their blood, or a stolen car. |
| `weight` | How often the call comes up compared with the others. `0`: only when a mod offers it. |
| `code` | `2` respond normally, `3` lights and siren. |
| `enabled` | `0` turns the call off. |
| `case` | The [investigation](wiki/Playing-a-Shift.md#investigating-a-call) it gets: another call's id (`case=roadrage`), or `none`. Left out: its own, or one that fits its kind. |

### Text variants and placeholders

`title`, `details`, `on_scene` and the text of `say`, `notify` and `radio` twists can hold
**variants** separated by `|`. One is picked each time the call comes up.

These placeholders are filled in:

| Placeholder | Becomes |
|---|---|
| `{district}` | The district of the call. |
| `{direction}` | Its direction from you. |
| `{distance}` | Its distance from you. |
| `{desc}` | Dispatch's description of the suspect ("no description yet" until there is one). |
| `{callsign}` | Your callsign. |
| `{place}` | The named place it happens at ("the scene" on a street). |

### Twists (`event=`)

Twists change a call while you're on it. Add as many `event=` lines as you like:

```
event=<when> [chance%] -> <what>[:<text>]
```

Each twist happens at most once per call, with its chance (100% if you leave it out).

**When:**

| When | Happens |
|---|---|
| `arrive` | When you arrive on scene. |
| `after:<seconds>` | That long after you arrive. |
| `near:<metres>` | When you come that close to a suspect. |
| `stopped` | When a suspect is stopped (they complied, or you stopped them). |

**What:**

| What | Does |
|---|---|
| `flee` | The suspect runs: a pursuit starts. |
| `fight` | The suspect attacks you. |
| `surrender` | Hands up. |
| `comply` | Stops and waits for you. |
| `arm` | The suspect has a gun after all. |
| `accomplice:<fight\|flee\|comply>` | A second suspect turns up and does that. |
| `victim_flee` | The victim runs away. |
| `say:<line>` | The suspect says it out loud. |
| `notify:<text>` | A message on screen. |
| `radio:<text>` | Dispatch says it. |
| `backup` | A Code 3 unit is sent to you. |
| `end:<outcome>` | The call ends with that outcome. |

Add `:all` to `flee`, `fight`, `surrender`, `comply` or `arm` to apply it to every suspect.
Otherwise it applies to the first suspect still in play.

A section that replaces one of VCPDFR's calls keeps the built-in twists unless it has `event=` lines
of its own. `event=none` removes them.

## Callout packs

A pack is an ini file of calls in `mods\vcpdfr\callouts\`, for example `mods\vcpdfr\callouts\my-pack.ini`.
See [examples/callouts/example-pack.ini](examples/callouts/example-pack.ini). To share a pack, share
the file.

## Calls from a mod

A plugin can run a call in code, with a scene of its own: see the [SDK](SDK.md#a-call-of-your-own). A Lua or JavaScript mod can
write calls in the format above while you play, and hear how they go. It talks to VCPDFR over ViceHook's event bus, with
`vh.emit` and `vh.on` in Lua (Lua mods need ViceMenu).

### What you ask

| Ask | With | Does |
|---|---|---|
| `vcpdfr.ask.calls.add` | `{"ini": "<sections>", "source": "My mod"}` | Puts calls on dispatch's board, or replaces them. They stay until the game closes, through a reload of the files too. |
| `vcpdfr.ask.calls.remove` | `{"id": "my_call"}` | Takes one off again. |
| `vcpdfr.ask.calls.offer` | `{"id": "my_call"}` | Dispatch offers it now, if you're on duty with no call. |
| `vcpdfr.ask.calls.end` | `{"outcome": "Handled"}` | Ends the call you're on. |
| `vcpdfr.ask.calls.list` | `{}` | You get a `vcpdfr.calls`. |

### What you hear

| Event | With |
|---|---|
| `vcpdfr.ready` | `version`, `sdk`. VCPDFR is open: add your calls now |
| `vcpdfr.calls.added` | `source`, `count` |
| `vcpdfr.calls` | `ids` |
| `vcpdfr.call.offered` | `id`, `title`, `district`, `distance`, `code` |
| `vcpdfr.call.refused` | `id`, `why` (off duty, busy, unknown id, no place for it here) |
| `vcpdfr.call.accepted` | `id`, `title` |
| `vcpdfr.call.arrived` | `id`, `title`, `x`, `y`, `z`, `suspects` |
| `vcpdfr.call.twist` | `id`, `event` (which `event=` line it was, the first is 0) |
| `vcpdfr.call.suspect` | `id`, `outcome` (arrested, escaped, neutralized...) |
| `vcpdfr.call.over` | `id`, `title`, `outcome`. Every offered call ends with one. `Cancelled`: declined, too late, or you died or went off duty |

### One in Lua

```lua
vh.on("vcpdfr.ready", function()
  vh.emit("vcpdfr.ask.calls.add", {source = "My mod", ini = [[
[my_iguana]
title=Iguana on a power line
details=Half of {district} is dark, and the caller says it's looking at them.
on_scene=Talk to the caller.
kind=single
comply=95
flee=5
fight=0
event=arrive -> radio:The power company says do not touch the iguana.
]]})
end)

vh.on("vcpdfr.call.over", function(_, v)
  vh.log(v.title .. ": " .. v.outcome)
end)
```

[Lookouts](examples/lua/vcpdfr-lookouts/main.lua) goes further: it makes a new call up every few minutes, offers it, and takes it
off the board again.

## Built-in call ids

suspicious, assault, armed, stolen, warrant, shots, drunk, shoplifter, reckless, dui, hitrun, fight,
domestic, trespass, racing, officer, burglary, robbery, carjacking, vandalism, noise, panhandler,
crisis, roadrage, wrongway, asleep, drugdeal, barfight, driveoff, felon, brandishing, getaway,
harassment, hitrunped, streettakeover
