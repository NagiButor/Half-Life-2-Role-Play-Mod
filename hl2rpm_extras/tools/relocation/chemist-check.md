# Under the Counter play checks

These are observations on a local x64 build of the opening chapter. The
test server adds movement controls and logging to the same game objects.
The distributable DLLs do not contain the controller. The original gameplay
recordings used a 1440 × 810 window. They include loading and capture
overhead and are unsuitable as performance runs.

## Finding the delivery yard at night

Replay from the square at 23:30, walk east to (-981, -1508), look at
the return wall and enter through ROOMS. Follow the sign into the yard
and walk up to the bench. Inspect the lettering from the street and
check that the neighbouring windows stay dark.

In two 1600 × 900 captures of the same view, the sign region (495, 323)
to (935, 517) went from 72.85% to 12.59% of pixels below luma 12
after adding the wall light. Median luma went from 3.2 to 26.7 on
a 0–255 scale. These numbers describe the captured frames. Readability
was also checked on the approach. The door took 3.45 seconds on this
recorded run, with the clock still at 23:30 after arrival. The process
working set went from about 694 to 751 MiB. Repeat without recording
for performance comparisons.

## Two ways through

* Walked from Stair C to Lida upstairs and down to the service yard.
  Carried the loose battery to the tray. Both shutters rose. Barta
  accepted delivery to Window Two with the headcrab still alive.
* Loaded before entering the shop. Took the pipe, used the latch and
  killed the headcrab. The player lost two health. Walked behind the
  counter and chose to leave the case with Barta.
* Left by the front door, returned via the square and talked to him
  again. One pipe equipped, no second pipe or live crab in the room.
  The night bell was visible. The clock advanced from 15.799 to
  15.833 across re-entry. The weather preset remained 2. A cold exit
  took about 17 s in this recording, a repeat about 2 s. These are
  individual samples, including the time spent waiting for the next
  logged position.
* At zero tokens the paid dose was unavailable. Granted six tokens in
  the test session and bought the dose. The balance fell to zero.
  One full vial survived saving and reloading.

## What the old item handler lost

* At 98 health, using soup from a stack of three deleted all three.
  The same save and grant with the corrected handler left two at 100
  health. A subsequent attempt to use soup, a health vial or a medkit
  at 100 consumed nothing.
* Using the purchased dose at 98 health restored two points and left
  one empty vial after loading. Granted one more empty, dropped the
  stack and tried to collect it twice. Two returned.

## Two runs from the same square save

With this revision of the square, the west return door chose the
timed cubemap at (-1412, -1484, 24) from seven positions. The older
layout chose (80, -1204, 37). Walked up to the cabinet, used it twice
and saved. The first interaction exchanged the only empty for one
token. The second reported the price. Granted two more empties.
Another use left one vial and two tokens. Reloading the earlier save
restored one token, as expected.

For the following replay the test-state loader supplied the two book
flags, and a console grant supplied a single empty. Both branches used
the actual doors, level changes and use input.

| Book handed over | In the shop | Back on the square | After using the drawer |
| --- | --- | --- | --- |
| No warning | Seizure notice, night bell hidden | Price hidden, bolted | 1 token, 1 empty |
| Warned in time | Stock hidden, night bell visible | Price visible | 2 tokens, 0 empties |

Time between the last position record in one cell and the first in the
other was 17.24 s on first exit. The next two round trips took 2.11
and 2.07 s, then 2.04 and 2.02 s per change. The large initial stall
still needs work. The first exit retained hour 16.110 and preset 2.

The package passed 954 file hashes including eight BSPs with AI graphs
and GI grids, 265 timed reflections and 231 matched English voice and
scene pairs. These checks do not cover the entire story, prove that
every AI link is walkable or establish a frame-rate guarantee.
