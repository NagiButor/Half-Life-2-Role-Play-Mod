# West Station to the newspaper kiosk

Use a new campaign slot. Keep a second save before the release desk. The
editor simulator can test replies but cannot detect a citizen joining a
player squad or getting stuck in a doorway.

1. Take the allocation from control. Have Zora reassign it to the other
   passenger. Watch Mira cross the hall, or go through the main door first.
   Use the paired door rather than loading the destination with `map`.
2. Wait at the top of the steps. A departing passenger enters through the
   street side, comes down the steps independently and turns towards the
   customer rail. Moving east instead must not divert her into following
   you. With `rpm_world_dump`, check the actual actor location. Only
   entering the rail zone sets `sq_arrived`. `ws_mira_safe` can be true earlier.
3. Tell Lev, accept shelter and open the side door. Rest across midnight.
   Return inside, save to another slot, load it and go back out. Check
   the clock, `ws_amended`, `sq_cot`, `sq_slept`, `sq_arrived` and the
   actual actor count. One Mira should remain outside, none in the hall.
4. Separately load an affected old save with a friendly resident already
   following the player in the east yard. She should leave the squad and
   walk back to her own destination. Do not advance a quest or move the
   NPC with console commands.

## Observed in the x64 game, 29 December 2026

On the draft street the saved resident resumed walking from the east
yard. The night round trip preserved the amended allocation, kiosk access,
sleep state, clear weather and the clock near 00:10 after nine hours of
rest. In another run, crossing from an amended desk save and waiting at
the doors, samples of Mira's actual XY were (20,854), (-71,595),
(-218,322), (-395,67), (-505,-193). The arrival bit changed at the rail.
Repeat after a navigation rebuild. Explicit companions and interruptions
in combat need their own playthroughs.
