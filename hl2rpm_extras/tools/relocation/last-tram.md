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
