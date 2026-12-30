# One per Address

The public baths on the station bank still have a water account.
The new unit guards a tank outside them. On the residential bank
the porter knows two shifts share a room which is missing from the
house register. Lajos takes the same footbridge the player does.

## Checks on the quay

* Look for the green bath doors. Reading the suspended number is separate
  from passing Intelligence 6 at the cart. Speech 35, three tokens in
  the second exchange and a prior favour with Civil Protection provide
  other ways to have an address accepted. None of them stacks a second
  allowance. Try the valve twice and return after a save.
* At two in the morning, watch the unit walk around the barrier. The
  hour only starts the inspection. Sneak 30 works after the unit actually
  reaches the seal. A dead guard leaves the cart unattended. That does
  not replenish a used tank.
* Ask about the tenants, decline, and visit the officer. Confirming the
  report is a separate decision. Turning back from the second question
  withholds the location. The tenants lose trust if you confirm. The
  porter hears of the check when the unit reaches the bridge.
* With no trip to the cart, bring a purchased bottle or run the house
  main from the pump works. The yard circuit supplies a different pipe.
  The first bottle by the working street tap can be taken once. Refilling
  a bottle after drinking or decanting costs an empty one.

## Death, presence and two doors

The journal tracks the player's decision. The walk that follows is
a separate event. Giving Lajos water does not award access to a bed.
He needs to reach the door alive. If he dies on the way, the water is
lost. If he dies before the handover the active job fails. The pump and
the provision for a numbered bunk still work independently.

Keep both `c27_nine` and `c27_landing` in the test. Simulating conditions
in the editor alone misses a difference between entity lifetime and
residency. The resident can still be alive with the map unloaded.
The officer has to be physically present at the bridge for `ld_cordon`
to fire. Oskar can discuss the posting from a different map as long
as that officer is alive.

## x64 play checks on 30 December 2026

Used separate save copies for each choice. Test input included aiming,
attacking and following the carrier on foot. Repositioning between
encounters and setting time or skill levels accelerated the branch
checks.

* With the job active, visiting the house previously fired `ld_loss`
  even though Lajos was alive. Repeating the same door use after the
  server change left the job open. The carrier at the cart still
  offered the follow-up on return.
* Lajos died before handover on a separate run. The journal recorded
  failure. Shooting the carrier mid-route kept the jar from arriving.
  With clear sight on the bridge the unit witnessed the kill and
  gave chase. A blocked view behind the cart produced no witness.
* With the inspection reported and the officer in position, Oskar
  explained the empty line. On a separate run the officer died on
  the bridge. The body remained on reload and the offer at Oskar's
  desk disappeared. The occupants still kept the laundry inside.
* The handover route and the cordon route were checked in the same
  room. The delivered jar stood between the shoes. The cordon left
  the pulley cord outside and filled the second rack inside.
* Repeated the two routes on the lit house. The porter offered a clean
  sheet and the room key flag survived a manual save. On the report
  branch the post was manned, the porter explained the inspection,
  and the shoes and coat were missing after a manual save and reload.
* Used the dry tap, bled the main at the pump works, chose the house
  line and opened the tap twice. The inventory had one bottle. After
  drinking it, one empty survived a save and reload. Two more turns of
  the handle and another reload left exactly one full bottle.

The campaign uses the same water item for bought, pumped and issued
water. The character models, posters and fabric textures come from
mounted game content. The jar, numbered tag, cot, jacket, racks and
water risers are built from the Blender sources in this directory.
The quest adds 31 English takes with the corresponding scripted scenes.
