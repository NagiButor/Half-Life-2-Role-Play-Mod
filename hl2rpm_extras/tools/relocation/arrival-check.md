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

## Car returns and an unpunched slip

1. Leave the coach walking, with the view seven degrees to the left of
   straight ahead. Pass the seat posts and the moving door without jumping.
   Take the public flight up past the yellow poster. Cross the iron gallery.
2. Leave the slip in your inventory. In front of the staff stair, turn to
   the desk. Walk up to it from the aisle at Y = -375. Face the paper by
   the lamp. The cabinets, chair and window must never offer the document.
   The duplication of 617 can be discovered without learning Mira's name.
3. Take the back stairs. Ask Zora about missing Control, then surrender
   the unpunched slip. The file becomes AMENDED. Check for a single file,
   no slip, no player registration, no bunk and no meal from this offer.
   Save during Mira's walk and reload. The file must stay on the desk.
   Only her actual entry into the hall should set `ws_mira_safe`. The
   correction adds 12 to trust once. Returning through the station doors
   must not add another 12.
4. In another slot, give Mira the slip in person and meet her by the kiosk
   after the transfer. This route adds 18. Take the book from the bench
   under the red shutter before taking a job. Make a fork save here.
5. With Intelligence below six, leave the dressmaker's case untouched.
   Ask Mira about the addresses, then ask where to fold the page. Tell Lev
   she made it. Let him grant shelter, open his sliding door and walk in.
   Confirm the tear at the brass boxes. Repeating Use must not yield a
   second receipt. Turn in only the stamp. The count should close with a
   single meal ticket and no list for the patrol.
6. Load the fork. Skip the fold and any alternative clues. The same boxes
   should leave the book intact. Hand it in whole. Check the ensuing risk
   to the people on the back page. On both paths return after visiting a
   second district and make sure the book stays gone.

## Observed in the x64 game, 29 December 2026

On the draft street the saved resident resumed walking from the east
yard. The night round trip preserved the amended allocation, kiosk access,
sleep state, clear weather and the clock near 00:10 after nine hours of
rest. In another run, crossing from an amended desk save and waiting at
the doors, samples of Mira's actual XY were (20,854), (-71,595),
(-218,322), (-395,67), (-505,-193). The arrival bit changed at the rail.
Repeat after a navigation rebuild. Explicit companions and interruptions
in combat need their own playthroughs.
