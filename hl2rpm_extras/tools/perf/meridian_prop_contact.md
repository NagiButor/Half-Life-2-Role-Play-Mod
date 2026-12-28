# Floor contact on dynamic props

Meridian now adds ordinary prop_dynamic objects to the existing GTAO
contact mesh. This includes prop_dynamic_override, and covers visual
parts such as a wheel with SOLID_NONE. The footprint uses local render
bounds, rotated with the model, so a non-solid part does not borrow an
empty physics box. Hidden parts, EF_NOSHADOW and dormant objects are
skipped. Static props stay on the baked path.

The pass keeps its original limit of 72 regions in a single draw.
Actors, vehicles, ragdolls and physics props run first. Up to 24 nearby
dynamic models can use the remaining room. These are approximate
occluders. In particular, the bounds of a table do not describe its
four individual legs.

## Check in the x64 staging game

Use the normal 960m preset with SSAO enabled. Use
`r_deferred_ground_debug 1` for the contact list. On Station Square,
look from `setpos 677 147 -38` with `setang 6 9 0` at the van before
collection. The physics carton used to be the only projected object
(1/14). With the change, two trolleys, a second carton, the body and
four wheels also contribute (9/14). All four tyre bottoms were at the
lane height of -48 HU. Recheck the empty bay after the trip. Use
`r_deferred_ground_debug 0` for normal play.

The supplied timing tour switches between -1 (previous set) and 0
(including dynamic models) in ABBA order on Episode Two. No logging is
needed in either state. The first shot warms up the scene. For example

```powershell
$perf = "hl2rpm_extras/tools/perf"
python "$perf/meridian.py" ep2_outland_06 --mod $mod --stage $stage --out $out `
    --tour "$perf/meridian_prop_contact.txt" --width 1280 --height 720 `
    --mode 960m --hdr-level 2 --seconds 4 --gpu-periods --timing-only
```

## Local experiment on GTX 960M

The pairs use a single run per scene, fixed cameras and a fixed clock.
Use the interval from 0.55 to 2.35 seconds after each camera cut and
discard invalid GPU queries. GPU periods are intervals between completed
frames. Late frames use CPU frame time above 16.67 ms. Values within
each cell are previous / current.

| Scene | Samples | GPU median ms | GPU p95 ms | Late frames |
| --- | ---: | ---: | ---: | ---: |
| Square 1280×720 | 2452 / 2433 | 5.36 / 5.24 | 8.90 / 9.73 | 1.10% / 1.44% |
| West Parcels 1600×900 | 1614 / 1636 | 6.55 / 6.53 | 7.79 / 7.55 | 0.19% / 0.12% |
| ep2_outland_06 1280×720 | 1830 / 1845 | 5.51 / 5.53 | 9.21 / 8.69 | 0.11% / 0.49% |

No local probes or probe GI were enabled. The two campaign scenes used
draft HDR lighting with no story layer. The garage was also checked
in rain. Median changes are small. Occasional long frames increased
on the square and in Episode Two. This test cannot establish a 60 FPS
floor on the final maps or during movement.
