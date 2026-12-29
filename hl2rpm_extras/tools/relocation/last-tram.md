# West Station Square and the last tram

The walk from the south doors to the Canal Nine crossing follows the end
of the old route. The oval shelter is the landmark on the east side of
the pedestrian lane. The timetable has been struck through. West of the
crossing, the poles still lead to the two bays of the car barn. East of
it, the Market road disappears under an occupation wall. Civil Protection
has taken over the level crossing. The feeder door is scenery at this
revision. The tram cannot be driven.

The [Budapest Gomba](https://budapestlegenda.hu/en/buildings/55/renovation-of-the-gomba-on-moricz-zsigmond-koerter)
and BKK's [historic vehicles](https://bkk.hu/en/travel-information/special-and-heritage-transport-services/heritage-transport-services/classic-vehicles)
were architectural and rolling-stock references. The shelter plan, car
geometry, route lettering and livery are original to this map. Stock
windows, wall materials, street fittings and the checkpoint models use
the installed game. No Workshop runtime or external model pack is needed.

## Rebuild and inspection

Use the [local build](README.md#local-build) with `c27_square`. In Hammer
the shelter and depot are world and detail brushes. `tram412.py` emits a
static model, a separate physics mesh and a single 1024 pixel livery sheet
from `tram_finish.py`. The model, skin and PHY travel inside the BSP.
The two missing south panes are intentional. Side panes and the two
windscreens use breakable brushes. New window glass is registered to each individual sash.

Run `python -m unittest test_car412 test_resident` in this directory. The
mesh tests check face winding, atlas gutters, rail contact, collector
height and the swept player hull between both entrances. The resident
comparison checks probe positions against all three source maps.

## Walk in a client

1. Leave the station for the bridge. Keep the kiosk on your right.
   Cross the shelter from the long side and from the street, checking
   collision with the bench, glazed screens, waste bin and ticket office.
   Check the route number from beyond the bridge.
2. Walk along the south pavement towards FEEDER 2. Turn into the car at
   (-1323, -1429). Walk to the far end of the aisle and turn right at
   x = -1629. Check both directions without jumping. Walk around the
   end of the car and check the wiper, collector contact, bay doors,
   red light and high-voltage warning.
3. Walk a citizen from the south pavement to the aisle and out onto the
   north track using movement goals. Verify the two landings have human
   walk links to both the road and the aisle. A standing player is a
   separate collision test. On the first build the player could cross
   while three AI nodes formed an isolated island.
4. Approach the surveillance jib from the west, go behind the southern
   pole and return to the tracks. Inspect the camera's OnFoundPlayer and
   OnLostPlayer outputs. The lens should leave its alert state in cover.

## Checked on the x64 client

- In the initial StudioMDL import each hard edge separated a face.
  The compiler fell back to one hull, sealing both doors. The shared
  normals on the collision mesh now keep 30 distinct closed parts. The
  build checks the compiler report and rejects the fallback.
- The player crossed the car from the chemist to the repair side.
  A temporary citizen took both sets of steps under AI control. Sampled
  foot positions on the way up were -47.91, -32.91, -17.91 and -1.91.
  The actor also walked back out. The test actor is absent from the map.
- The latest draft had 127 nodes and 423 links in the generated graph.
  `check_graph` verified connectivity for the human walking hull. This
  count includes links available to other hulls.
- With the tracking radius set to 719, the engine reported acquisition
  near (1611, -1480), loss behind the pole at (1458, -1462) and renewed
  acquisition at (1520, -1323). Disabling and enabling the camera also
  changed the visible lens state. This check only covers local detection.

## Measured route on GTX 960M

Full VIS and lighting for the new square produced 97 world solids, 2,486
details, 127 navigation nodes and 423 links. Eight positions passed both
LDR and HDR captures with five deferred time samples per position.
The light grid accepted 25,966 of 29,952 cells.

Use [the square route](../perf/meridian_c27_square.txt) with the retail
client in the isolated [Meridian runner](../perf/meridian.py). Supply a matched
set of campaign files for each revision. For example, in PowerShell with
`$kit` pointing to a staged hl2rpm directory and `$lit` to the light output
directory containing `c27_square`, from the SDK source root

```powershell
$perf = "hl2rpm_extras/tools/perf"
python "$perf/meridian.py" c27_square --sdk "$sdk" --mod "$mod" --stage "$stage" `
    --settings "$kit/cfg/meridian_960m.cfg" --mode deferred --scale 0.75 --hdr-level 2 `
    --story "$kit" --bsp "$kit/maps/c27_square.bsp" --fpgi "$kit/maps/fpgi/c27_square.fpgi" `
    --timed "$lit/c27_square" --width 1920 --height 1080 --out "$out" `
    --tour "$perf/meridian_c27_square.txt" --seconds 8 --frames --timing-only
python "$perf/meridian_square.py" "$run"
```

`$run` is the individual run directory printed by the runner, containing
`summary.json`. Keep its console log. A warning about the hull intersecting
world geometry invalidates the recording. Check all twelve takes. The
checker tests the strafe along its entire length, detects a wrong pose
or a skipped arc, and includes slow frames at cuts. It excludes warm-up,
braking, the walk reset and shutdown. Only the walk past the stop uses
normal player movement. Other cuts use fixed origins with two still
views and three pans per pass. The second pass reverses the order.

### First controlled pair

On 29 December 2026 the new revision ran first. Both used the same
renderer, 90 degree FOV, 1920×1080 output and 1440×810 TAAU input at
07:36, partly cloudy. The samples span roughly 102 seconds per revision.
These are separate runs on the laptop. A difference of a few percent
may also reflect clock speed and cache changes.

| View | Earlier 11278873 FPS | Tram 9249888 FPS | Tram p95 ms | Tram frames over 16.67 ms |
|---|---:|---:|---:|---:|
| Shelter | 76.34 | 72.78 | 16.95 | 79 / 1,241 |
| Barn | 78.70 | 78.80 | 15.96 | 40 / 1,341 |
| Front platform | 74.75 | 71.42 | 16.99 | 84 / 1,216 |
| Crossing | 75.52 | 74.16 | 16.34 | 47 / 1,263 |
| Market gate | 76.51 | 70.29 | 16.74 | 64 / 1,197 |
| Bridge | 67.86 | 68.24 | 17.70 | 138 / 1,162 |
| All takes | 74.95 | 72.62 | 16.92 | 452 / 7,420 |

The earlier route missed 303 of 7,659 deadlines. The new build had
a 149.32 ms frame immediately after the first cut to Market. The
second pass still had late frames during continuous rotation on the
bridge. The pair does not establish a 60 FPS lock or a speedup.
