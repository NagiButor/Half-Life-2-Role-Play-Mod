# Short Weight

## A bad reading

At the [gasworks](relief-train.md), face the dial just past the train
arch. Stand on the two steel runners and step off towards the office.
The pointer drops from 160 to 80 kg. Sava, the brass stop and the board
under the crane are three ways to start. Take the carbon once. Read its
back in Notes. Check the net weight against the tare painted on the
lorry. Look behind the gate reader for the loaded tub.

The two choices on the haul road work even if the crew is dead. Both
require the ticket and a second press to confirm. Keep a save before
the second press.

| Action | Porters | Residents | Consequence |
| --- | ---: | ---: | --- |
| Lift the stop | +3 | −2 | The crew receives its pay. Sava offers 12. Stair C loses its fuel. |
| Stamp the ticket | −3 | +3 | The barrier opens and the full tub leaves for Stair C. The crew pays the shortfall. |
| Connect the return | +1 | +2 | The crew gets paid. Nine has heat only while the laundry runs. |

## A third way

On the way to the water tower pass the chutes and the one remaining
tub. Deni is on the valve walk. Ask about the pipe. With a dry house
riser he sends you back to Canal Nine. Supply the house at the pumping
station. Nelli can vouch for you after the boot repair. Without her help
you need Speech 40. Neither qualification replaces the water supply.

Turn the right-hand wheel. Follow Deni to the dial. He has to face the
work, then move the stop during his reach. Stepping on the deck still
adds 80 kg. Check the new zero off the deck. Beat Deni to the stop in
another run, or lift it if he cannot get through. Confirm the dial
changes once and the two greetings reflect who did the work.

## Persistence

* Load a save during the walk and a second one at the dial. Leave by
  the public wash house door and return. Check the wheel and the stop.
  Steam, confirmation and rewards must never repeat on map entry.
* After stamping, check that the gate stays up after both loads. The
  tub and its contents must leave together. The shovel remains in the yard.
* Ask Sava about the restored pay twice and try declining it on a
  separate run. Follow up with Hana on Stair C after each ending.
* Check the ticket, journal, reputation, and the heat choice across
  the relief train, a second journey and a save inside the house.

## Linked playthrough on the GTX 960M

The December 29 run started at West Station with a new character,
Repair 32 and Speech 17. A private x64 client drove movement, aim,
Use and dialog keys. It also took screenshots and logged positions.
The route used no teleports or edits to skills, items or quest flags.
The run included a reload at Emil to repeat a conversation that had
been left open and a reload in the canteen to check persistence.

1. Register slip 617 at inspection. Leave Mira in the queue. Walk to
   Nine, bleed the intake, talk to Emil and select Riser C.
2. Return to Andor and board the 10:20 service. At the works, start
   from the 80 kg offset, collect the ticket, repair the spare and take
   the linen exit. Deni offered Nelli's referral with Speech 17.
3. Open the return. Wait clear of the plate and watch Deni reach the
   scale before the empty reading drops to zero. The log recorded
   `sw_by_deni`, `sw_piped` and `sw_done` together.
4. Take the 13:20 train back. Hand over the pair and go to the canteen.
   Hana's answer referred to the laundry. Reload after asking about
   the heat. The free portion disappeared from her conversation and
   one portion was in the bag. The pressure question was still available.

The journal after reload showed *One Bed Short*, *Cold Tap*, *Two Left
Feet* and *Short Weight* complete. *The Other Half* was still active.
All 13 handoffs came back at 100 HP with the same weather preset.
In the window capture run, time between the last player position before
travel and the first live one at the destination ranged from 1.84 to
18.00 seconds. The first station exit took 18.00 seconds and the first
canteen entry 11.86. The repeated exit to the square took 2.64. These
sampled times include I/O and the recording overhead. They are useful
for spotting slow loads. They do not compare a combined map with
separate interiors.

## Industrial frame test

Run the [yard tour](../perf/meridian_c27_industrial.txt) on the same
BSP, graph, time slots and GI grid as the playable campaign. Here
`$game` is the staged renderer directory, `$kit` the preview's `hl2rpm`
directory and `$lit` the matching lighting output. Use a new results
folder. Stop movie recording and close the other client first.

```powershell
$perf = "hl2rpm_extras/tools/perf"
python "$perf/meridian.py" c27_industrial --mod $mod --sdk $sdk --stage $game --story $kit --settings "$kit/cfg/meridian_960m.cfg" --bsp "$kit/maps/c27_industrial.bsp" --fpgi "$kit/maps/fpgi/c27_industrial.fpgi" --timed "$lit/c27_industrial" --mode deferred --scale 0.75 --hdr-level 2 --tour "$perf/meridian_c27_industrial.txt" --width 1920 --height 1080 --seconds 8 --frames --timing-only --out "$output/yard"
```

The December 29 run used the GTX 960M 2 GiB, BSP revision 117856,
90° FOV, nine timed cubemap probes, 1440 × 810 temporal input and
1920 × 1080 history. The sun was held at 08:37 under partial cloud.
The log confirmed the five positions with an eye height of 70 units.
`getpos` prints the view from the preceding step on this branch. The
view can also be checked in the frame CSV.

| Scene | Frames | Mean FPS | Higher of two p99s (ms) | Frames over 16.67 ms |
| --- | ---: | ---: | ---: | ---: |
| Rail arch | 1053 | 105.26 | 12.77 | 0 |
| Scale, pan | 878 | 87.86 | 22.96 | 11 |
| Crane | 1068 | 106.86 | 13.49 | 6 |
| Haul road, pan | 891 | 89.18 | 16.08 | 3 |
| Upper yard | 1003 | 100.41 | 13.73 | 0 |

For each pair, divide total frames by total seconds from `summary.json`
`steps`. Sum `over60` there. These measured intervals exclude settling
time and end before the next cut. The two intervals are about five seconds
each. Across those intervals 20 of 4893 frames missed 60 Hz. For the full
interval between cuts use `timeline` separately. Including settling time,
56 of 8283 frames missed 60 Hz and the slowest rolling 60 frames ran at
79 FPS. Both summaries omit the initial idle step. This run covers a
repeatable daylight sequence. Travel stalls, rain and the stock Episode
Two maps need separate measurements.
