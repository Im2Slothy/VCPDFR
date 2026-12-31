# Odd calls

> **Not in 0.1.0.** This comes in a later version.

106 little stories that come up between the usual calls. Some are silly, a few are serious (a neighbor hears a fight next
door), and none of them are about a stolen bag. Well, one is.

They happen at real places on the map: porches, back yards, trailer parks, hot tubs, docks, farms, graveyards, bus stops,
building sites and more. Another 19 only come with [a hurricane](Hurricane.md).

## How they play
- **Talk.** Walk up to somebody and press the key on the screen. Pick what you say.
- **Use your hands.** Things you can do something with have a small mark: look under it, unplug it, carry it.
- **Watch the bar.** When tempers rise, a bar shows how close it is to boiling over.
- **Hold it steady.** Press the key while the needle is in the green.
- **Sneak, search, lead.** Some things run when you run, some people hide, and some only talk when you take them aside.

Every story has at least two endings, and what's behind it isn't always the same. Some people remember you and call again.

To pick one yourself: menu, **Choose a callout**, **Odd calls**. The list shows how many of its endings you've had.

To turn them off: `odd_calls=0` in `vcpdfr.ini`. You can still pick them yourself.

## Write your own
A story is a text file. Put yours in `mods\vcpdfr\situations\` and go on duty. This is a whole one:

```
== lostcat Up a tree
call A cat has been in a tree since noon. The caller has too, for ten minutes.
at yard lawn
topic animals
person C m husband "Neil Archer" at 1 4 pose stand_stressed caller

-- start
C: Don't laugh. She jumped down when I got up.
? C Do you need a hand? > hand
? C Shall I call the fire department? > fire

-- hand
! steady "Hold the ladder" > down > fall

-- down
@good Both feet on the ground | The cat watched from the kitchen window.

-- fall
@ok Soft landing | He landed in the hydrangeas. He's fine. They aren't.

-- fire
@ok Ladder 9 | It took six people. They all took a picture.
```

[How a scene is written](../../situations/HOWTO.txt) has every word you can use, and the
[built-in ones](https://github.com/Im2Slothy/VCPDFR/tree/main/situations) are there to copy from. If there's a mistake in yours, it's left out
and `vcpdfr.log` says in which line.
