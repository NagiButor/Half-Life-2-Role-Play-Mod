# West Station, passenger aisle and exchange

The waiting mark for a passenger carrying both halves of 617 is now in the
recess beside the staff screen. The character is still solid. From there she
can walk to the hall once the papers have cleared.

## In-game checks

Used the x64 client with scripted input, map c27_station, 1440 by 810. The
test skips character creation, gives Mira the slip through her dialogue and
waits until she has actually stopped. The initial walk from her train can
otherwise produce a false pass. Start at x = -493, face east and walk forward
for 3.94 seconds without strafing or sprinting. Positions are in Hammer units.

| Starting y | Old final x | New final x | Obstruction |
| ---: | ---: | ---: | --- |
| -244 | -215.0 | 118.3 | Cleared |
| -293 | -215.0 | 113.8 | Cleared |
| -321 | -121.1 | -121.1 | Reader at the inspection desk |

Loading a slot from revision 6092486 at the start of the first walk also
reached x = 116.1. There was one Mira, 40 HP, waiting at (-203, -376). The
updated BSP is revision 16572915 with 94 AI nodes and 238 links. Five HDR
probes each have five Deferred time-of-day captures. All 25 passed validation.

## Directory

Use the phone with the receiver beside the exit. Its directory points to
Left Luggage. The static housing and the handset use the same model origin.
The second phone has no handset. A small task light is fitted under the
shelf so the card can be read from the use position.

Checked the pickup at (-511, -1054) in the ticket hall. The receiver came
off its hook, then returned. Two uses gave one clue. A pre-update save also
spawns the button and handset, and the clue fired there. The event grants
neither the clerk's dialogue flag nor knowledge of Malin's address. Those
paths are covered in test_story.py. See [Party line](party-line.md) for the
working line and the actual call.
