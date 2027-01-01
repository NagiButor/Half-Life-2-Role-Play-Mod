# First person and shoulder motion in Meridian

Start with an installed campaign and matching x64 renderer. Use a clean
output folder per client DLL and keep the map pair and presets the same.
Run both body tours at FOV 90, 1920 × 1080 with the 960m preset. Preserve
the JPEGs in order and the console log in each run. The last two paths
given to `meridian_body.py` are the staged game directories. Run with
NumPy and Pillow installed.

```powershell
$perf = "hl2rpm_extras/tools/perf"
foreach ($cell in "station", "square") {
    $level = "c27_$cell"
    python "$perf/meridian.py" $level --mod $mod --stage $stage --story $stage --mode 960m --bsp "$stage/maps/$level.bsp" --tour "$perf/meridian_body_$cell.txt" --seconds 4 --out "$out/$cell"
}
python "$perf/meridian_body.py" (Get-Item "$out/station/*/hl2rpm").FullName (Get-Item "$out/square/*/hl2rpm").FullName
```

The character walks in the carriage, looks down at their own legs and
uses the game camera switch on the station steps. Every view repeats
in modes 3, 4, 2 and 0 for vector coverage, dilation bounds, rejected
history and the final image. Inspect all four images for each view.
Movement is fixed-step, and the debug views have their own cost. Use
separate unpaced, capture-free runs to measure frame times.

## Interpretation

* When the first-person body is hidden or marked as local legs, the
  G-buffer emits no rigid or joint motion for it. Moving legs still
  reject old history. A person outside the carriage still contributes
  their own screen bounds.
* The shoulder view needs vectors on the whole player and a bounded
  depth region around it. Tree motion in the upper part of the square
  is independent. The lower-body check avoids the foliage.
* The coverage ratio counts green and yellow pixels in mode 4. It is
  sensitive to other characters walking into the shot. A full green
  frame can also be correct for a different object at the near plane.
  Investigate the other modes before interpreting a failure.

On the GTX 960M with the station and square in the same pre-desk
campaign package, the old DLL selected nearly the entire frame on all three
first-person shots. The corrected client selected 0.28% in the aisle,
0% looking down and 0% on the street. Shoulder coverage was close to
16% with both builds. These checks isolate the local body. Use
[the moving character test](meridian-pose.md) to check ghosting.
