# The booking hall

Approach on foot from the inspection lane. The gate frames the row of pendant
lights. A newcomer can read the yellow 2 over the working counter without
opening the HUD. The parcel door and the old passenger telephones remain
on the other side of the room. By the phones the loose handset and
the bag at the traveller's feet are separate interactions. An old route
board carries the district allocations above the bench. Keep a clear walk
from both phones to the desk and to the public doors.

## Construction

* Set out one flight in both coordinate systems. The same castings and
  paving arrive at y = -1152 in the station and y = 1056 on the square.
  The arch takes its load on stone jambs. A continuous course across the
  dressed stones avoids repeating a mortar line inside each voussoir.
* Use the mounted train station ceiling arch. Its rear edge is 48 HU
  behind the model origin. The new pier carries a 13 HU offset bearing
  and reaches the 184 HU beam soffit. A narrow independent collision
  mesh keeps the walking line clear under the bracket.
* Model the curved grille, sidelights, recessed panels and foot plates
  once in Blender. Put the shut rollers behind windows 1 and 3. The
  shorter writing surface at window 2 leaves room for the clerk's hull
  and the carbon copy. Maintain one wood grain datum around both returns.
* The two sides of the viaduct share a survey in forecourt.py. Use just
  the visible structure beyond the glass, without extra transfers or AI.
  The register, route board and notices are fictional City 27 decisions.
  All the handrails, ironwork and desk pieces are rebuilt from source.
  The working .blend and each SMD, VMT and QC remain in west_castings or
  the staged game after the build.

## Checks to repeat

Start at the public door, visit both windows, then the phones. Walk
diagonally through (-338,-887), (-57,-921), (2,-831) to the service
desk. An earlier bin placement blocked this shortcut. Use the phone, inspect the bag,
send Judit to the phones and let her come back,
then try the two public doors with a save on each side. Compare the
street in both directions, especially at night.

For the GPU pass use meridian.py with the staged story, BSP, and
meridian_c27_station.txt under tools/perf. Capture with
`--seconds 7 --frames --timing-only`. Run meridian_concourse.py on the
directory containing summary.json. The trace includes early frames at
each of five views and one side step along the facade. The first half
second counts for timing, even during acceleration. A different eye
position, an obstructed strafe or a player inside the wall invalidates
the sample. Record draft and final runs separately. A timing trace is
not a substitute for watching the transitions.
