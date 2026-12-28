# West Station · The parcels line

## Route

Get beyond registration and come back through the baggage door. A phone
rings by the sorting office once the player has a way through the wicket.
It belongs to the station clock circuit. An early visitor can find the
wires but can't yet speak to the caller. The player can ignore the ring,
come back after leaving the map, or learn the signal through other leads.
Picking up grants the signal for **Two Knocks** once. A subsequent visit
to the red door in Stair C opens a specific conversation about those wires.

Use a fresh trip when testing. The parcel room has a new BSP revision,
graph and light probes. Older saves can refresh the local room state.

## Checks on the x64 preview

* Start at the claims window near (250, 127, 1), facing west. A continuous
  sidestep towards the office used to stop at Y=105 against the end of
  the counter. It now reaches Y=-21. The approaches at Y=92 and 163
  also allowed a return to the station. The clerk remains behind a fixed counter.
* The scene capture used a save inside the gate, near (290, -16, 1).
  Walk west to the office, turn south and use the receiver. Look for
  three subtitle beats, then the handset returning to its hook. Reusing
  the phone before and after a reload left one active quest.
* Use the station, square, Canal Nine and Stair C doors. At (835, -81,
  161) press the brass plate. The two knocks released the red door. Step
  into the flat and choose “I took your call”. The dialogue played
  scene 16. A further save and load preserved one living Malin at 40 HP,
  the invitation, the clock conversation and a completed Two Knocks.
  This was an instrumented test with position resets between entrances.
  A centred walk through the red door worked. The edge of the jamb
  still caught the player on an oblique approach.

## Two captures of the same call

Engine WAV output at volume 0.10, the same phone, speaker, save and room
ambience. Listener positions were (-175, 11.5) and (-179, 4.1). The
comparison film uses +17 dB on all clips, with each cut aligned to the
start of the voice. No external dialogue or ambience was mixed in.

| Measurement | Previous | Revised |
| --- | ---: | ---: |
| Quest start sample duration | 12 s | 0.23 s |
| Mono energy below 250 Hz in the first four seconds of speech | 99.02% | 16.16% |
| Correlation of the mixed call with its original voice track | 0.109 | 0.874 |

The old start sound was the completion effect. For the low band, sum
squared FFT magnitudes after a Hann window on the first four seconds
from voice onset, then divide by total spectral energy. The correlation
is a diagnostic for masking in this recording, not a listening score.
The server now checks for a dedicated start cue in the mod. Campaigns
without that file still receive a visual notification. The preview ships
its own short paper and stamp effects for all four HUD cues.
