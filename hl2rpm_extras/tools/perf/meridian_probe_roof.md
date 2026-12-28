# Wet ground at a doorway

The baked City-27 preview enables a planar view for the dominant exposed
floor. The stock 960M benchmark profile still uses cubemaps alone. Use
`r_weather_puddle_planar 0` to isolate the difference. Water volumes
and the optional screen-space rays use their own switches.

## Reproduce the approach test

Work in the SDK src directory with a private stage. Set $lit to the
lighting output for c27_square, the folder containing maps and materials.
Use a fresh $out and a complete set of local HDR captures.

```powershell
$p = "hl2rpm_extras/tools/perf"
python "$p/meridian.py" c27_square --mod $mod --stage $stage --out $out --tour "$p/meridian_probe_roof.txt" --bsp "$lit/maps/c27_square.bsp" --fpgi "$lit/maps/fpgi/c27_square.fpgi" --timed $lit --mode 960m --width 1280 --height 720 --hdr-level 2 --seconds 4
python "$p/meridian_probe_roof.py" (Get-Item "$out/*/hl2rpm/console.log").FullName
```

Walk under the bridge, go out to the kiosk and return from the street.
Moving cables, people and leaves must not swap the room. Inspect the
paving stones at the canopy, the bases of the columns and the stair edge.
Two successive higher or lower steps can have different plane heights.
Never move the reflection through the air between them.

On a separate playthrough set `r_deferred_probe_trace 1`, log the game
console and walk from the square into the station, back to the square and
out to Canal Nine. Check the normal and crossing textures after each load.
Run `python "$p/meridian_probe_roof.py" --handoffs $log` before closing
the run. This expects all visited maps to have complete timed probes.

In the first recorded run the two directions at (259, -268) left probes
2 and 3 on the street. Both now use 3. Under the viaduct both routes use
2. On the old three-map trip the material list grew to ten probes from
two sets of five. After filtering the map prefix the counts in travel
order were 5, 5, 5, 7, matching the respective BSPs. The indoor floor
was dry while the outdoor rain, moisture and street puddles persisted.

## Timing

Run `meridian_puddle_perf.txt` with the same square and lighting,
1920 × 1080 output, `--mode 960m --profile-passes --frames --seconds 8`.
It measures the cost of the switch on a dry surface and the separate
reuse experiment during rain. For `meridian_canal_rain.txt` substitute
c27_nine and its matching lighting folder throughout.

In the square the dry GPU samples were 8.81 ms with the menu option
enabled and 8.83–8.86 ms with it disabled. A visible wet surface still
needs a second view. At the canal the two wet pans measured 80.59 and
78.00 FPS with geometry reflected and 86.29 and 86.12 with probes only.
In the slowest pan 4.87% of frames exceeded 16.67 ms. These figures are
from a GTX 960M 2 GiB and exclude the first three seconds of each block.
Treat the first rainy frame, material warm-up and loading stalls separately.
