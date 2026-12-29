# Window Three

The housing office has one staffed window. Two people are arguing about
the line at the adjacent shutter. Judit works nights and has to prove she
can share a bunk with a day worker. Start her conversation at the shutter
marked 3 in the ticket hall, opposite the telephones.

## Play checks

Use an independent save at the shutter, before making a promise. Leave
time running. The return is tied to Judit's route, not a dialogue timer.

| Action | Observable result |
| --- | --- |
| Hold the place | Judit walks past the pillars, reaches the telephones and comes back. The case latch sounds there. She gives a relief call only after the player answers her at the window. |
| Wait with Viktor's greeting open | The line about holding her place changes to “Look behind you.” as she reaches the window. |
| Wait on the price | The six-token option and refusal both disappear, without a new greeting. Press 1 to hear his acknowledgement. No money changes hands. |
| Take the money in time | Gain six tokens once. Viktor moves up. Judit returns to the back of the queue. She asks whether six tokens paid for a bed. No relief call. |
| Walk off after she sets out | Same change of places without a sale. Judit remembers the broken promise. No credit or call. |
| Fetch the card instead | The brown case under the phones gives one card. Return it to Judit. The swap consumes the card and awards one call. Viktor has no offer. |

Save while she is crossing the hall, then reload and leave the offer open.
A restore must not count as walking away. After receiving the call,
restore again. Judit gives directions instead of restarting the job.
The station staff gate must still be usable.

## Local verification

West Station draft revision 9544076 had 99 AI nodes and 252 links in
the checked human graph. Tested the walk, sale, abandonment, return and
fetch branches in the x64 client. On the revised server, replayed from
the waiting save at the greeting and the price, then repeated the sale
and reloaded after the reward. Across those three returns the game logged
one grant of `c27_call` and one payment. The client played Viktor's
scene 19 after the offer lapsed and Judit's scene 22 after restoring the
completed save. The terminal cases for a level transfer and repeated
use of the empty case are covered by `test_story.py`.

The English build at this point exported 18 actors, 120 events, 9 quests
and 260 lip-synced scenes. The new actors use original synthetic English
voices. The tests above do not cover the train journey, final lighting
or performance in the finished station.
