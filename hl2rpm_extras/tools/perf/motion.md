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

## Studio lighting in Deferred

The ambient cube and per-vertex local lights on moving models already
contain some indirect energy from lamps. Previously the full grid term
was added a second time, even on a face in direct light. Apply a soft
shoulder above 0.45 to the vertex-lit sample. Add only the lamp fill that
exceeds half the local irradiance, per channel, before applying probe
confidence. Lightmaps, baked static props and the ambient fallback when
there is no static bake retain their existing formulas.

The visual comparison used the same positions in the pump house,
Stair C and the square. At 1440×810 output, the mean brightness of a
66×84 patch on the mechanic changed from 192.7 to 168.4 on a 0–255
scale. Forward measured 167.5. The 59×69 patch on the relay worker
changed from 127.4 to 91.8, compared with 101.1 in Forward. These
screen-space samples include head movement and are checks for
clipping and contrast. They are not a colour calibration target.

## GTX 960M route results

Local x64 client, 2 GiB GTX 960M, 1920×1080 output, 1440×810 internal,
TAAU, HDR level 2 and material queue mode 2. Each pair uses the same
map, GI grid, initial configuration, command list and, on City-27,
the same game tables.
The renderer files were compared, including PBR overrides and cloud
noise. Only the global lighting shader differs within each pair. The benchmark has one
run per version and map. Both test orders were used. The worst
60 can span a camera cut. Values cover this route and this machine.

| Scene | Build | FPS | p95 ms | p99 ms | Late % | Worst 60 FPS | GPU p95 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Stair C | Initial | 101.09 | 12.84 | 16.25 | 0.85 | 71.02 | 11.39 |
| Stair C | Revised | 100.23 | 12.81 | 15.61 | 0.80 | 75.29 | 11.59 |
| Pump room | Initial | 101.91 | 12.55 | 15.25 | 0.90 | 75.61 | 11.77 |
| Pump room | Revised | 101.90 | 12.72 | 16.15 | 0.91 | 68.46 | 11.79 |
| Outland 07 | Initial | 88.53 | 15.28 | 20.03 | 2.28 | 58.34 | 14.02 |
| Outland 07 | Revised | 86.85 | 15.61 | 21.52 | 3.23 | 42.02 | 14.42 |
| Outland 06 | Initial | 99.79 | 13.82 | 17.35 | 1.35 | 69.20 | 12.81 |
| Outland 06 | Revised | 99.91 | 13.61 | 16.91 | 1.04 | 68.18 | 12.59 |
| West Station | Initial | 93.75 | 13.92 | 16.24 | 0.90 | 65.13 | 12.77 |
| West Station | Revised | 92.70 | 14.28 | 16.95 | 1.20 | 73.57 | 12.86 |
| Canal Nine | Initial | 80.61 | 15.82 | 17.90 | 2.29 | 65.99 | 14.69 |
| Canal Nine | Revised | 80.47 | 16.07 | 18.06 | 3.03 | 64.99 | 14.97 |

The first station pair was discarded. The creation screen held the
player at (−295, 455, 1.66), although setpos had been sent. For the
reported pair, the test export skipped character creation and all
nine position and rotation checks passed. The pump room used BSP
revision 12463640. Later changes to the duty desk require a new pair.

The worst window on Outland 07 straddles the first change of position
in the original run. In the second run it is at the final, stationary
night view. The slowest 60 within a continuous pan in this pair were
71.48 and 55.66 FPS respectively. The mean cannot establish 60 FPS
throughout gameplay.

### Additional sweep on Outland 07

With the revised shader, seven-second shots and aggregate device
sampling at 4 Hz, the two dry sweeps at the second position averaged
76.86 and 73.44 FPS. Their worst 60 frames averaged 69.31 and 52.59
FPS. The corresponding wet sweeps averaged 95.05 and 97.57 FPS.
During the dry pair the GPU core reported 1176 MHz, mean utilization
98.7% and 95.5%, and at most 1509 MiB of total device memory in use.
Two dry repeats also had spikes in system CPU usage outside the game.
The capture does not attribute those spikes to a process. This is a
separate run with different timing and extra counters.

A first pump-room rain shot reached 78.52 ms for one frame. Of this,
55.49 ms were recorded before the main view, while the reported GPU
view time was 7.24 ms. The worst frame in four subsequent stationary
rain shots (nine seconds plus the transition per shot) measured 24.75 ms.
The earlier stall did not recur in that sample. Its cause is unresolved.
