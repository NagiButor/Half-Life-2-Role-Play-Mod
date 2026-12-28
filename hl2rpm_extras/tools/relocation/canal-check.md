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

## Two Knocks and the canteen deadline

This check used a fresh local stage. Test movement placed the character at the
cart, counters and doors. The use key, dialogue keys, physical door transitions
and .rpmsav loads went through the game. The game clock was held at 05:55
(5.920 hours) and then advanced manually for the expiry checks.

The player took the book from the cart, gave Bela the whole book and received
one meal ticket. The paid job reached state 2. The route crossed the towpath
and Stair C. A save before answering the patrol supplied the same starting
point for both runs.

* **Confirm the name.** The patrol paid seven tokens. Lev offered to warn the
  other households. After two more crossings each way, the door remained
  locked with no letter. Repeating the knock after save and reload left
  `ls_confirm`, `ls_admitted` and `ls_others` set, one ticket, seven tokens
  and the finished quest. Oskar described the patrol asking for the key.
* **Show a berth tag.** Restoring the same save, this time with a test tag
  added, sent the patrol away. Lev gave the escape route. On return, Oskar
  mentioned the laundry. The envelope at the door was visible and using the
  plate ran `ls_evacuated`. Back at the kiosk, Lev confirmed Malin's arrival.
  At 06:00 Bela confirmed the van had left. Trading the late ticket at the
  canteen, then saving and loading, left one ration and the tag. No patrol
  payment or ticket remained.

The early and late tickets were also checked with the same save from the
first run. The alternate pump circuits and other arrival choices require
their own play checks.

## Reply refresh during a conversation

Before the UI change, showing the meal ticket at 05:59 then setting the
clock to 06:00 left the old option on screen. Pressing 1 still sent option
id 1. The server refused it and retained the ticket.

Repeat on the rebuilt x64 client and server with the same isolated save,
seven credits and one ticket. The client included an input driver for this
check. Use the canteen window and select the first response to Hana.

1. At 5.99 game hours, stay on the second line. Set the clock to 6.00
   while the answers are visible. The first row changes to the expired
   ticket (id 2). The log contains one scene start for line 10. Choosing
   the new answer and leaving the ticket pays one ration and no soup.
2. Reload and change to 6.00 while line 10 is still playing. The new row
   appears after speech. Escape keeps the ticket and gives no ration.
3. Reload and stay at 5.99. The early ticket (id 1) gives one bean soup
   and no ration. The seven credits survive all three checks.

Only lists with a time, day, deadline or weather condition are watched.
Nodes with a chance condition keep their initial roll. The server still
checks the chosen reply at selection. The check above exercises deadlines.
