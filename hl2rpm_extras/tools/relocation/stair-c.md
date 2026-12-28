# Stair C and older checkpoints

The door next to the two scratches is in the upper gallery of c27_landing.
The dormitory is separately locked. Always use a scratch copy of an older
slot when checking migration.

## Reproduce the two problems

1. On revision 5446598, answer the phone in baggage, go to Stair C and
   get the red door opened. Save inside Malin's flat after discussing
   the phone. Leave the dormitory locked.
2. Load that slot on revision 2380351. A full datamap restore put the
   door back at Y = -12 with an open yaw of -1. The new hinge sits at
   Y = 4 and the inward sweep ends at -44. At the dormitory the hinge
   moved from X = 170 to X = 182.
3. Walk from (823.2, 203.2, 160) at yaw -96.4 for 2.05 seconds.
   In the first collision pass (5467314), the player caught a lip
   between two triangular clips at (781, -14). With the continuous
   profile, the same input exited to (778, -115). These were direct
   movement commands after loading the same slot.
4. Save again on the gallery, then reload and use both doors. The
   flat stayed open and unlocked. The dormitory stayed closed and
   locked. Two Knocks stayed complete. Close the flat door and use
   the salvaged switch at X = 854 to hear the second knock.

## Coverage

The x64 game test used position resets at the start of independent
approaches. The six runs per doorway used straight movement in both
directions. The flat used X = 765, 789, 813. The dorm used Y = 375,
400, 425. All twelve traversed after opening. The dorm lock was tested
before a QA unlock for movement tests. The compiled human navigation
graph has edges across both openings. This is not an NPC path-following
test. Movement captures used fast lighting. Rebuild the GI cache and
five HDR slots per location against the packed final BSP.

## Compatibility

No checkpoint format change. A named, unparented rotating door that
moved keeps its latch and destination only if its class, model and
name identify one fixture. The new map supplies its hinge, travel and
outputs. A moving leaf finishes its travel without replaying triggers.
Ajar maps to open. Ambiguous or missing identities never move a door
to an old location. A tombstone cannot identify a moved door by name.
Doors still on their original anchors keep their normal full restore.

The small standalone C++17 door_checkpoint_test.cpp checks state,
lock, direction, unknown fields, truncated buffers and malformed records.
