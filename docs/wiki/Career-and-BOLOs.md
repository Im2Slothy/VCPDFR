# Criminals, BOLOs, other units and your career

## Persistent criminals and BOLOs
Everyone you arrest, cite or lose is kept on file (`mods\vcpdfr\criminals.txt`), with their history.

- A suspect who **gets away** (lost, or you call the pursuit off) is **wanted**, and stays wanted until
  someone brings them in (the BOLO lapses after 14 days).
- An **arrested** suspect is locked up for a real-time sentence, from about 20 minutes to many hours,
  depending on the charges. If the court drops the case, or it ends in a fine or probation, they're out. The verdict is on
  their file.
- Once out, or while still wanted, they can **turn up again** on foot near you, looking the same. Wanted
  ones are called in as a possible sighting. Get close and you recognise each other; a wanted one may run.
- **Looking for someone.** BOLOs on suspects who got away, and calls about a wanted person or a stolen car, come with a
  description: age, hair, clothes and their colors, or the car and its plate. The map shows a **circle to search**, not the
  person. New sightings move it and make it smaller. Get close enough to see them and they're marked. If a call's search
  drags on, a caller stays with the suspect and dispatch marks them for you. `search_areas = 0` in `vcpdfr.ini` turns the
  circles off. (Clothes need ViceHook 0.28.1 or newer.)
- **Police computer > BOLOs and criminal files** lists who is wanted and what everyone has done.

## Other units
Other officers work their own calls at places around the map, and you hear them on the radio. Some
turn into a call for help or a pursuit.

- **Radio menu > Respond** sets your route. You can also just drive there.
- **Help call:** get close and the officer and suspects are there. Walk up: each suspect gives up, runs
  or turns on you.
- **Pursuit:** get close and a driver near you becomes their suspect, and the chase is yours.

## Career
**Police menu > My shift > Career** (off duty it's on the first page). It shows your rank and what's left to the next, today's goal,
your training, and your last report card. Gear and cars, courses and commendations, and a transfer are one step further.

**Today's goal.** Every shift has one, small enough to do while you play: finish three calls, write two tickets that hold up, book somebody
with proof. It's worth 25 points, and 5 more for each shift in a row you make it, up to 45. Once a shift you can ask for another one.

**Your report card.** After a shift of ten minutes or more the sergeant grades it, A to D: how much you did, whether there was proof behind
your arrests and tickets, whether you read people their rights, and complaints. An A earns 30 points, a B 18, a C 8. A bad one costs
nothing. Your last twenty are under **Report cards**.

Career mode is **your choice each time you go on duty** (the *Career mode* row on the *Start of shift* screen, also
shown in the station locker room; your last choice is remembered). With it off there are no ranks, certification
perks, hearings, suspensions or transfers, all equipment and units are open, and nothing you do that shift counts toward
your career. Criminals, BOLOs and other units work either way.

- **What counts.** A **shift** counts after ten minutes on duty. A **pursuit** counts when somebody was caught, not when you
  lost them or called it off. An **arrest** counts when there's something behind at least one charge.
- **What earns points:**

  | What | Points |
  | --- | --- |
  | An arrest | 10. With only your word behind it: 4 now, 6 more if they're convicted. |
  | Someone who was wanted | 25 more. Not in the first half hour after you called off their chase yourself. |
  | Helping another unit | 20 |
  | A stolen car found | 10 |
  | A call handled | 8 |
  | A pursuit | 6 |
  | A ticket | 3 |
  | A warning | 2 |
  | A stop | 1 |

  Ten stops, and eight tickets and warnings together, earn points in any 45 minutes. More than that still go on your record.
- **It's all kept when you quit,** in `mods\vcpdfr`: your record in `career.ini`, court cases in `court.txt`, your evidence bags in
  `evidence.txt`. Your settings are another file, `vcpdfr.ini`: you can delete that and keep your career.
- **Equipment and units you unlock.** They open with your record and stay yours. A hearing can
  withhold some of them for a few shifts:

  | What | Opens at |
  | --- | --- |
  | Spike strips | 3 pursuits |
  | PIT maneuver | 6 pursuits |
  | Plate reader | 10 stops |
  | Roadblocks | 10 pursuits |
  | K9 unit | 10 arrests |
  | K9 partner | 15 arrests |
  | Air support | 15 pursuits |
  | SWAT | 20 calls |

- **Evidence tools go by your rank.** The **fingerprint scanner** comes with Officer, your own **crime lab** on the laptop with
  Senior Officer. Until then the county lab analyzes your evidence, which takes three minutes. Lose the rank and you lose them.
- **Good evidence earns points,** once it leads to somebody you dealt with, for three bags a person at most:

  | What | Points |
  | --- | --- |
  | Shell casings, a dropped weapon, blood of somebody who got away, something left at the scene | 5 |
  | Fingerprints off a car, gunshot residue | 3 |
  | Something illegal you seized | 2 |
  | A conviction your evidence stood behind | 10 |

  There are commendations for 10 and for 50 good finds.
- **Cars go by your rank,** marked and [unmarked](Department-Vehicles.md#undercover-cars). Lose the rank and you lose the car:

  | Rank | Marked cars | Undercover cars |
  | --- | --- | --- |
  | Probationary Officer | Stanier | |
  | Officer | Montagne, Lowline | Stanier |
  | Senior Officer | Granger, Bison, Landstalker | Lowline, Montagne |
  | Corporal | Buffalo | Buffalo, Landstalker |
  | Sergeant | Gauntlet, Blast | Granger, Bison 1800 |
  | Lieutenant | Riot | Gauntlet |

  You only get your own department's marked cars. Where none of them is a Stanier, the lowest one on its list is open from
  the first day (the Landstalker in Capri, the Montagne in the Highway Patrol). **Career** (police menu, My shift) lists your
  department's cars and the rank each takes. The motor pool officer goes by your rank too; a police car you find on the
  street or on a lot you can always get into.

  Until then they're grey in the menus, with how far you are; the Career page lists them all. Patrol backup, medics, the fire
  department, transport, tow trucks, your partner, the MDT and the radar are always there, and dispatch still sends the
  helicopter by itself to look for a suspect who got out of sight. A career from before this keeps what its record has earned.
- **Ranks**, from Probationary Officer to Captain, earned by points and shifts worked. A career from
  before this feature counts.
- **Certifications**, each with an effect:

  | Certification | Effect |
  | --- | --- |
  | Pursuit driving | Three units join your pursuits instead of two. |
  | Crisis negotiation | Suspects give up more often when you order them to. |
  | Tactical operations | Your SWAT officers shoot more accurately. |
  | Investigations | Your cases are half as likely to be dropped in court, and your word counts for more. |

- **Commendations** for what you do on the street.
- **Discipline:** somebody has to report you, and you can see them do it. [More below](#discipline).
- **Charges you add yourself** need something behind them: what you found on them or in their car, what the call was
  about, whether they ran, fought or hurt someone. The menu tells you how each one stands.
  - Backed up (green): it stands.
  - Only your word (amber): fine for one small thing, less likely to stand with every further one.
  - Nothing behind it (red): the judge throws it out. A serious one, like murder or robbery, is always reported to
    Internal Affairs; a lesser one now and then.
- **Transfers:** ask for another department (from the rank of Officer). If approved, the go-on-duty page
  starts you there.

### Discipline
Hurt a bystander, or kill someone who was no threat, and the people who can see it are real witnesses:

- Some take their **phone out and film you**. They keep you in the picture, walk after you and stop when you're gone or
  they've had enough. A plate over their head shows how long the video is. Then they stand still and send it.
- Some **call it in**, the phone at their ear. Somebody you hurt may do that too, once they're back on their feet.
- What's on the video is what you did in that time: your gun out, the ambulance there, you driving off.
- Nobody there: nobody reports it. A death is still looked into, and now and then traced to you.

Until it's sent you can talk to them, with the same panel as for anybody else:

| You say | What it does |
| --- | --- |
| *Tell them what happened* | They may let it go, more often when an ambulance is on its way. If not, it still counts for you. |
| *Give your badge number* | Counts for you at the hearing. |
| *Ask them to step back* | They film you from further off. |
| *Take the phone* | The video is gone. They report that you took it, and that is worse than most things on it. |

Aim at a witness and it's on the video, as a complaint of its own. That goes for the people who follow you around with a
phone, too. You're also reported for booking someone with nothing to charge them with, and for charges a judge finds
nothing behind.

**The hearing.** Every complaint goes on your file: the MDT's **More > Discipline**, or *Police menu > My shift > Career > Discipline*.
Three points and Internal Affairs opens a case, a few minutes later dispatch calls you. **You attend on the MDT**: park a
police car, open the laptop and pick *Attend the hearing*. The board reads each allegation and shows you the evidence,
and you answer:

| Your answer | |
| --- | --- |
| *Own up to it* | Always held against you, but for less than anything else. |
| *Say it was justified* | They look at what you did afterwards: an ambulance and a word with the witness help, leaving or aiming at them doesn't. |
| *Deny it* | Can work when it's one person's word against yours. Against a video it makes it worse. |
| *No comment* | They go by the evidence. |

The board waits ten minutes. Time on a call, a stop or a chase doesn't count, and what's left is kept for your next
shift. Don't turn up, or leave before it's over, and they decide without you, harder.

**What it costs you:**

| | |
| --- | --- |
| Written reprimand | 50 points, and no promotion for 2 shifts. It comes off your file after 5 clean shifts. |
| Suspension | **Your shift ends there and then.** No new one in career mode for 10 minutes (longer each time), 200 points, and 3 shifts on probation. |
| Demotion | 200 points. You lose a rank, every special unit and the undercover cars for 5 shifts, and you're on a final warning. |
| Dismissal | Only on a final warning. Your career starts over: rank, record and everything you unlocked. The old file is kept beside the new one in `mods\vcpdfr`. |

On **probation** there's no promotion and no transfer, any complaint goes straight to the board, and what the misconduct was
about is withheld: SWAT, the K9 and your K9 partner for force; PIT, spikes and the undercover cars for driving; the plate
reader for paperwork; and the certificates that go with them. A shift counts after ten minutes on duty; the one
you were sentenced in doesn't.

With career mode off none of this happens. While you're suspended you can still play: turn the *Career mode* row off, on the
*Start of shift* screen or at the top of the **Career** page, and go on duty.

Settings for all of this are in [Settings](Settings.md).
