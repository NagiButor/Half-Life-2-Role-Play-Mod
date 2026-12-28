# When to use a separate interior BSP

The first benchmark covers West Station, the station square and the left
luggage office at f3bbffb, before the far towpath door was connected.
It does not measure all of City 27. Use one BSP for short public passages
with sight lines to the street. Reserve a load for a building or lower
service network large enough to earn it.

## What was measured

Both versions build the same architecture. A is a fresh process with
one campaign map in memory. B is a fresh process with the three shells
in one BSP, separated by sealed world geometry and ordinary PVS. There
is one outdoor sky camera, one fog controller and one sun in B. Its
doors use local teleports. It is a performance fixture without quests,
not a playable alternative campaign. The joined build ran full VIS,
both HDR and LDR final lighting and a separate volume bake.

Use the regular SDK and an isolated staging mod containing the custom
materials. From the tools/relocation directory run the following.

```powershell
python resident_benchmark.py c27_resident --output $out --game $stage --sdk $sdk --quality final
python resident_benchmark.py --tours $tours
```

Also build the three original maps and light both variants with the
same light_campaign.py settings. Run each tour with perf/meridian.py,
matching its BSP and FPGI. Use --width 1920 --height 1080 --hdr-level 2
--seconds 6 --frames --gpu-periods. Use the 75% TAAU preset at 1440 by
810 internally and ordinary box-projected probes. Confirm the frame
size in the summary. Use the A B B A order across all three rooms,
without video recording, HUD, viewmodel or campaign actors. The sun is
fixed at 13:00 in partly cloudy weather. Vsync and fps_max are off.

Ignore the warm-up view and the first 1.6 s after each cut. Pool the
remaining frame times at the three labeled stops, including a 22 degree
per second pan. Two additional experimental camera points intersected
world geometry. The last stop was discarded on both sides for every room
and is omitted from the checked-in tours. No retained point issued a
stuck player warning. FPS is 1000 divided by mean frame time in ms.
Late is the fraction over 16.667 ms. Private bytes and process GPU
dedicated usage are median Windows process counter readings in MiB,
not total GPU allocations or system memory.

| Scene | BSP | Frames | FPS | p95 ms | p99 ms | Late | Private | Dedicated |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Square | A | 2980 | 101.34 | 12.77 | 14.25 | 0.20% | 1874 | 894 |
| Square | B | 3011 | 102.30 | 12.66 | 14.03 | 0.03% | 2013 | 972 |
| Station | A | 2750 | 93.36 | 14.02 | 15.54 | 0.51% | 1475 | 756 |
| Station | B | 2743 | 93.14 | 14.05 | 15.87 | 0.66% | 2020 | 972 |
| Luggage | A | 2904 | 98.68 | 12.95 | 14.06 | 0.10% | 1310 | 667 |
| Luggage | B | 2848 | 96.71 | 13.50 | 14.81 | 0.28% | 2019 | 972 |

This GTX 960M 2 GiB test supports a smaller initial footprint. There
is no demonstrated general FPS advantage. The measurements exclude
loading, combat and fast turns. They are not a 60 FPS guarantee.

## What happens after using the doors

A second test used live E presses at 1440 by 810 output, TAAU, capped
at 60. B teleported a plain player in four presses, within one sample
interval (about 0.16 s). A carried a campaign character with 130 HP
through 22 transitions. The first six loads, in seconds from use to
the first reported ready state, were 1.99 to luggage, 1.90 back, 8.80
to the square, 1.72 back, 1.60 to the square and 1.84 back. Treat that
first square outlier as a real hitch. This is end-to-end game and driver
time, not isolated disk IO. In eight further unrecorded round trips the
median was 1.52 s to the square (1.41 to 2.03) and 1.72 s back (1.61
to 2.50). No restoration failed during these trips.

A started near 674 MiB dedicated at the station, dropped to 601 in
luggage and rose to 826 outside. After visiting all three, the station
held about 800 MiB. The next eight round trips settled at 826 and 800
MiB with a spread under 0.2 MiB for the sampled medians. The observed
peaks were 868 MiB for A and 886 MiB for B. Private memory converged
to roughly 1.9 GiB in both. Source retains resources across doors.
Do not sum the fresh-process savings across a long session or budget
for an extra 305 MiB after every load. A has additional script and
save work, so compare these trips as experienced costs only.
