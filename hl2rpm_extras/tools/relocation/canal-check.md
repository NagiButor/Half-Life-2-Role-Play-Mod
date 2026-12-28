# Canal Nine play check

Date 2026-12-28. Local x64 client and single-player server, GTX 960M.
Maps are subdivisions of the new campaign. This check used game
input, console state dumps and an isolated save tree. It is a test of
specific interactions, not a continuous playthrough or a timing run.

## House and canal

The run used c27_landing revision 5446598 (102 navigation nodes, 282
links) and c27_nine revision 12901885 (181 nodes, 601 links). Both
used full VIS, VRAD, two reflection captures and the local GI grid.
Oskar, Hana and Malin spawned. The player was given the berth tag,
blue stub, two bottles of water and twelve tokens for the check.
Repositioning between floors isolated the door and furniture tests.

* The tag was consumed at Oskar's counter. The dormitory unlocked
  and the lower berth rest marker appeared. Walking through the door
  and facing locker 617 showed Open. Facing the mattress from its
  long side gave Rest.
* Taking the one letter started Two Knocks. One bottle went into the
  locker. Sleeping passed midnight and set `ls_night`. Hana took the
  blue stub and issued one serving of bean soup.
* Exit via Canteen, walk west along the frontage and re-enter through
  Stair C. Times below are the matching server values at each end.
  The weather preset was 14 throughout.

| Landmark | Arrival coordinates | Yaw | Hour at exit and entry |
| --- | --- | --- | --- |
| rpm_d_canteen | 208, -1276, -47.9 | 90 | 4.933 |
| rpm_d_stairc | 0, 524, 0.1 | 270 | 5.021 |

The returned inventory had one bottle, one letter, twelve tokens and
one serving of soup. The locker had the other bottle. Retrieving it
restored the count of two. The key remained set and the quest was
active. Using the plate fired both the invitation and second sound
events. The door opened and speaking to Malin completed Two Knocks.
Audio playback was muted on the test client. The English dialogue
recordings were auditioned separately. The timing of the two knocks
was checked via events only.

## Pump house

In a separate run on revision 13992902 the player entered the low
aisle, used the red wheel before speaking to Emil and collected the
gear. The steam cleared. Emil greeted the player about the closed
vent. Asking about the middle switch gave the address for Two Knocks.
A low repair skill rejected the gear. Selecting Riser C lit the two
green indicators. The log showed `pw_house` and Cold Tap in state 2.
A second switch could not change the outcome. Save and restore kept
the lit indicators and both quest states. The room test used console
repositioning for the office and switchboard.

The alternate circuits, the different patrol outcomes and ticket
expiration are covered in the logic tests. They require their own
in-game checks, including transitions and interrupted conversations.
