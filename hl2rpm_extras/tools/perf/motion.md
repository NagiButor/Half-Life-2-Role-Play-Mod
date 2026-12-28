# Meridian camera and lighting check

Use the local 64-bit build, its matching `client.dll` and a new run
directory for each launch. The test includes camera sweeps from two
views, starts rain, repeats the second pan on wet materials, then sets
night and returns to the first view. The three sweeps run at 35, −26
and −26 degrees per second. Each location is reached by a camera cut.
NPCs can move during the capture. This does not measure walking,
streaming through a door, or the cost of recording video.

## Run from src

Set `$mod` to the installed game directory, `$stage` to an isolated
hl2rpm build, `$story` to the hl2rpm folder of a
campaign exported with `cast.py --skip-character --text-only`, and
`$lit` to the root of the lighting output. Use an empty `$out` directory.

```powershell
$perf = "hl2rpm_extras/tools/perf"
$map = "c27_landing"
$route = Join-Path $out "$map.txt"
python "$perf/meridian_motion.py" --make $map | Set-Content -Path $route -Encoding ascii
$assets = @()
if ($map -like 'c27_*') {
    $assets = @('--story', $story, '--bsp', "$lit/$map/maps/$map.bsp",
                '--fpgi', "$lit/$map/maps/fpgi/$map.fpgi")
}
python "$perf/meridian.py" $map --mod $mod --stage $stage --tour $route --out $out --mode 960m --width 1920 --height 1080 --hdr-level 2 --seconds 6 --gpu-periods @assets
Get-ChildItem "$out/*/summary.json" | ForEach-Object {
    python "$perf/meridian_motion.py" --details $_.DirectoryName
}
```

Repeat with `ep2_outland_06`, `ep2_outland_07`, `c27_pump`,
`c27_station` and `c27_nine`. For the original maps, install the matching
lighting cache under `$stage/maps/fpgi`. Campaign runs copy the NPC,
world, dialogue and RPG tables and record their hashes in `story.json`.
Audio and dialogue scenes are not required for these camera routes.
Use the full preview to play the quests.

## Reading the numbers

The report discards the warmup shot and retains every subsequent
frame, including cuts and weather changes. Counts come from engine
frame numbers at dispatch. A mean of 60 FPS can still include stalls.
Check the 95th and 99th percentiles of frame duration, the percentage
over 16.67 ms and the slowest contiguous window of 60 frames. The raw
trace also records GPU view time, end-to-end GPU periods and timing on
the render queue. GPU timestamps arrive asynchronously.

For pose validation, allow half a second to apply each camera cut.
Compare the recorded XYZ, pitch and yaw throughout the rest of the
shot, unwrapping angle differences at 180 degrees. A mismatch means
the camera did not follow the prescribed path. Inspect the trace
and console log before trusting the timing. A campaign export with character creation enabled can pin the camera
to the spawn on the station map even after the console accepts a setpos.
The check cannot establish that the camera has a useful view. Inspect screenshots in a separate
pass without `--gpu-periods` or `--frames`.
