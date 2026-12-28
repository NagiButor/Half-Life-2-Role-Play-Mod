# Animated character check

Run on the local x64 game, from the SDK `src` directory. Use a clean
staging tree for each renderer revision. Keep the matching client, shader
DLL and vertex shader together. This check uses the installed human model
and two of its existing animations. No character data is distributed.

```powershell
$perf = "hl2rpm_extras/tools/perf"
$settings = @("ep2_outland_07", "--mod", $mod, "--stage", $stage,
    "--seconds", 4, "--hdr-level", 2, "--width", 1280, "--height", 720)
python "$perf/meridian.py" @settings --mode native --tour "$perf/meridian_pose_reference.txt" --out "$out/fresh"
python "$perf/meridian.py" @settings --mode 960m --tour "$perf/meridian_temporal_pose.txt" --out "$out/upscale"
python "$perf/meridian.py" @settings --mode native --tour "$perf/meridian_temporal_pose.txt" --out "$out/native"
python "$perf/meridian_pose.py" (Get-Item "$out/fresh/*/hl2rpm").FullName (Get-Item "$out/upscale/*/hl2rpm").FullName (Get-Item "$out/native/*/hl2rpm").FullName
```

Each argument to the scorer must identify one run. Use the same reference
for both revisions. Budget about 2 GiB per temporal recording. The fresh
reference uses AA mode 0 for the silhouette only. The two playback tests
use TAAU (960 × 540 to 1280 × 720) and TAA (1280 × 720).

The camera stays still for a raised-arm gesture, debug views of velocity
and rejection, and a second pose that drops towards the ground. It then
pans at 10 degrees per second during the gesture. The root is fixed.
Inspect the moving fingertips, gaps between the upper arm and elbow,
forehead and background. In the motion view, red indicates a non-zero
object vector. The other channels show projected displacement. In the
rejection view, red marks the history rejected at the current location.

The scorer checks 85 frames of the first gesture. A small sky region is
selected from the empty shot. Reference frames are matched within eight
frames by mask overlap. Pixels within two pixels of the silhouette, the
moving tree and ambiguous midtones are excluded. The foreground interior
and the part of the background uncovered in the last four frames are
measured separately. Report the share of samples with absolute luma
error over 80 together with mean absolute error on a 0–255 scale.
These figures are sensitive to pose timing and do not measure the pan.

## Timing

Use a separate launch with no movie recording. This run requires a client
supporting `r_deferred_motion_pose`. Confirm five successful pose probes in
the log and no missing commands. Each camera block alternates model-only
and joint motion in opposite orders, with AA active throughout.

```powershell
python "$perf/meridian.py" ep2_outland_07 --mod $mod --stage $stage --out "$out/timing" --mode 960m --tour "$perf/meridian_pose_perf.txt" --width 1920 --height 1080 --seconds 8 --profile-passes --frames --hdr-level 2
```


## First local comparison on the GTX 960M 2 GiB

Each cell is the share over 80, followed by mean absolute error. These are
measurements of the raised-arm clip, not estimates for every scene.

| Mode | Newly exposed sky | Interior of the moving character |
| --- | --- | --- |
| TAAU root transform | 1.280% / 3.873 | 3.720% / 9.713 |
| TAAU joint motion | 0.067% / 5.954 | 0.000% / 2.203 |
| Native root transform | 1.076% / 8.461 | 0.134% / 2.681 |
| Native joint motion | 0.028% / 1.577 | 0.000% / 1.515 |

The large trailing errors fell in both modes. Small deviations in the
upscaled sky actually increased. Keep watching the subpixel edge. Two
variants that saved cross-shaped depth reads for animated models regressed
to 0.772% and 0.850% severe errors on the sky. Both were dropped.

The separate five-actor run at 1920 × 1080 output with the 960m preset
used seven seconds per block, discarding three seconds. The means of
two windows per condition were 81.44 to 78.82 FPS while stationary and
78.00 to 75.90 during the pan. From 5.36% to 10.70% of the frames in
the four pose windows missed 16.67 ms. Use longer windows for retests.
Fixed-step movie frame rate says nothing about rendering throughput.

### Limits and safeguards

The draw queue binds a 23-bit token to each packet. Source can remap
bone indices per hardware strip, so the vertex shader estimates the
displacement field from the current hitbox centres and their preceding
positions. It uses up to 17 samples and does not have exact previous
vertex positions. Small appendages, crossed limbs and attachments can
move differently. Only nearby skinned geometry is eligible. The local
player, unsupported hitbox counts, stale entity handles, skipped frames,
model or hitbox set changes and discontinuous joint motion are excluded.
The existing transform motion and history checks still run on the
fallback path. No additional frame-sized velocity texture is allocated.
