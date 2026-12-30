# Voice commands

Hold **K** (controller: click and hold the right stick, **R3**) and speak. Let go when you're done. VCPDFR
uses Windows' own speech recognition, offline, and only listens while you hold the button. (Only if you add a Gemini key does
what you say leave your PC: see [Say anything](#say-anything-gemini-optional).)

## Talking to dispatch
"I need backup" (Code 3), "send a unit code two", "get me SWAT", "get a bird up", "roll an ambulance",
"I have one in custody" (transport), "send a wrecker", "shots fired" / "officer needs assistance",
"show me ten six" / "ten eight", "code four", "cancel backup", "show me en route", "decline the call",
"on scene", "I'm in pursuit", "give me a traffic break" / "open the road", "show me on a traffic stop",
"run a plate", "run a name", "ten four", "radar on" / "radar off", "lock it" (the radar's front target).

On a call you can also ask to search the scene, have dispatch call the person who reported it back, or open your
case notes ([Investigating a call](Playing-a-Shift.md)).

## Talking to the person in front of you
"License and registration", "step out of the car", "keys on the dash", "hands where I can see them", "get on
the ground", "drop the weapon", "turn around", "hands on the hood", "you're under arrest", "blow into this",
"follow the pen with your eyes", "walk in a straight line" (the field sobriety test),
"sit on the curb", "follow me", "watch your head", "I'm writing you a ticket", "I'll let you off with a
warning", "drive safe", and every question on their **Ask questions** page, in their words or yours
("do you know why I pulled you over", "where you headed", "any weapons in the car", "you been drinking").

With your [K9 partner](Backup-and-Units.md#your-own-k9-partner) there, it listens too, with its name in front or without:
"get them", "sniff the car", "stay", "heel".

From your police car, over its **loudspeaker**, to a driver you've stopped (up to 80 m): "move to a safer place", "pull into
the next parking lot", "you can't stop here", "pull a little further ahead", "follow my directions" (they copy your car), and once they're moving "stop right there".

Any of these can start with "dispatch", "control", "sir", "ma'am" or "hey" and end with "please", "over" or
"right now". Well over a thousand wordings are understood.

## Free speech and roleplay
With **Free speech** on, anything you say is also written down and matched to the nearest command, so your
own wording works too. Anything that isn't a command counts as **roleplay**:
- the person you're talking to answers in kind, by what you said (a greeting, "how's your day", thanks, a
  question...) and by their mood (calm, nervous or hostile);
- with nobody in front of you, dispatch acknowledges on the radio.

"Didn't catch that" shows when it couldn't make out what you said.

## Say anything (Gemini, optional)
With a key for Google's **Gemini**, you can talk to people and to dispatch in your own words. They know who they are, what they're
hiding, what happened at the call and what you both said before. Tell them to do something, however you word it, and they do it.

1. Go to [aistudio.google.com](https://aistudio.google.com/apikey), sign in and make a key. You don't need a payment method.
2. Copy it.
3. In the game: **Settings → Talk in your own words (Gemini) → Use the key I copied**.

- **Your voice goes to Google.** What you say while you hold the button is sent as sound, with a description of the person in
  the game. On the free plan, Google may use it to improve its products. Don't say anything private while you hold the button.
- **It's free up to a limit per day**, which Google sets and changes. When it's used up, or there's no connection, voice commands
  work as they do without a key. If you've turned on billing for that key's project at Google, Google can charge you.
- Plain commands Windows is sure of are done at once and aren't sent.
- The key is stored in `vcpdfr.ini` on your PC, as readable text. Don't share that file.

## Settings
- **Settings → Voice commands → Microphone:** any Windows recording device. It switches at once.
- **Settings → Voice commands → Free speech:** on or off.
- In [`vcpdfr.ini`](Settings.md): `voice`, `voice_key`, `voice_pad`, `voice_mic`, `voice_free_speech`,
  `voice_min_confidence`.

## If it doesn't hear you
- Check the microphone in the setting above (or in Windows' sound settings, for "Windows default").
- Windows needs its English (US) speech recognizer: **Settings → Time & language → Speech**.
- `vcpdfr.log` shows `voice: ready, microphone: ...` at start, and each `voice: heard ...` line.
