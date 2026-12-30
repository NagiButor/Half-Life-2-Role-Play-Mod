# Seam Allowance

Two shifts share one coat. A household got a food parcel for identifying
a tenant. The sewing room has a public work board. The blue returns box
is at the other green door, across the outside landing. The board and
the box can both start the investigation. No conversation is required.

## Play the route

From the towpath enter Stair C and take the two flights on the left.
Walk under the fanlight, turn right and follow the iron rail past the
chimney. The day card hangs beside the shears. A warm bulb picks out
the clip. The night collector works under a colder lamp at the opposite
end of the same wall. The metal stair there leads back to the canteen.

* At 05.30 Agnes leaves the washroom for the board. At 17.30 she goes
  inside and Marta takes the night shift. Neither change is immediate.
  During a bridge inspection both stay inside. Reporting a name alone
  does not put an officer on the bridge.
* Try the slot with empty hands at Intelligence 5. Read the card and
  ask Agnes about the night shift. Speech 35 or an earlier delivery of
  water can get her to explain the catch. Try Intelligence 6 or bring an
  alterations receipt instead. Only an uninformed player without those
  alternatives needs to break a hairpin. The second press pays the cost.
* If Agnes has died, read the board again. A sketch beneath the clip
  shows how the slot opens. Marta can still be approached. If both
  women die, their empty workstations and the kiosk still matter.

## A single piece of evidence

Save with the collector's copy and compare the outcomes.

| Decision | What to check |
| --- | --- |
| Leave it with Agnes | She keeps it safe and explains how to split the kiosk form. |
| Tear it up in front of Marta | She teaches the same trick. On a later visit she offers two straight pins once. |
| Demand Marta's parcel at Strength 6 | The player gets food. Marta moves away and the tenants lose trust. |
| Pin it beside the shears | A physical receipt stays on the wall. Agnes talks about the neighbours reading it. Marta avoids the board. |
| Take it to Lev on the square | He passes a private warning. Check the housing queue and the tenants' opinion. |

The brass edge at the kiosk is also available to a character with the
original receipt. Learning the trick does not duplicate the page. A
decision removes the copy from inventory and rules out the other four.

## x64 play checks on 30 December 2026

The route used the game client with accelerated clock changes at the
start of each shift. QA saves and short position resets isolated the
different branches. The movement checks used normal walking input.
The comparison used a fast light build of Stair C.

* One approach link and a raised threshold made the returning worker
  double back to the outside stair. Extra links alone still left Agnes
  changing direction in front of the opening for several seconds. With
  flush tile and two lanes, the graph had 109 nodes and 204 human links.
  At dusk both residents reached their destinations directly. In the
  reverse run Marta passed through the arch and reached the washroom.
* At Speech 15 the clerk offered no shortcut. After a refusal at the
  slot, one QA hairpin bought one receipt on confirmation. A further
  press paid nothing. Posting it changed the board, Marta's destination
  and Agnes's greeting. Save and restore kept the paper. From the board
  we walked down the iron stair, out of the canteen, along the towpath
  and back through Stair C. The time and weather matched on both links,
  the receipt was still up and the clerk was still away.
* In separate saves the night collector taught the fold or surrendered
  one ration. The demand appeared only after raising Strength to 6.
  It cost two points of tenant reputation. Reloading after the gift
  returned the follow-up greeting with no second offer.
* Rosa could see the day worker and the player from the laundry window.
  The same attack inside the upper room after the shift had no witness.
  When the attack took place after accepting the job, reloading
  kept the death, Rosa's statement, the 25 point penalty and the job.
  In the run before acceptance, reading under the clip still opened
  the slot without a pick. The inventory held one copy after loading.

After full VIS and lighting, the client loaded nine of nine local
cubemaps. We repeated the walk from the bottom hall to the upper
gallery. A QA save from the fast build restored the pending copy in
the full build. Tearing it up and speaking again produced a single
two-pin pickup. After save and restore the inventory still held two
pins, the copy was gone and Marta asked how the boxes worked. The
other outcome runs above used the fast lighting build.

The automated cases in `test_seam_allowance.py` also cover both deaths,
the day handoff, the private warning, inspection priority and mutually
exclusive costs. These checks do not measure runtime performance.
