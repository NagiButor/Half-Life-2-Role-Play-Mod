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
