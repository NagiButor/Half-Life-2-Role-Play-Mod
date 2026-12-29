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

## Same-frame HDR comparison

The second fixture records a 384 × 256 window of the resolve and the
corresponding part of the incoming scene. Each record contains a frame
number, simulation time and subpixel jitter. The two reads run on the
hardware context. There is no animation matching between recordings.
The normal client omits the command, buffers and readbacks.

For every `rpm_lab_pair` the diagnostic client discards warm-up history
and starts at the first of the 16 Halton offsets. The runner checks the
recorded X and Y jitter against that sequence for **all 116 frames**
of each gesture. A shifted take fails before the error percentages are
reported. This controls the sample pattern across launches. Actor poses,
visibility and particle timing can still vary. The offline pair reader
accepts old captures without the phase check unless `check_phase=True`.

Use a **private copy** of a complete stage for this test. From the x64
MSBuild environment in `src`, set `$stage` to its `hl2rpm` directory.
Keep the diagnostic DLL out of the distributed stage.

```powershell
$perf = "hl2rpm_extras/tools/perf"
$targets = (Resolve-Path "$perf/meridian_taa_probe.targets").Path
$diag = (New-Item -ItemType Directory -Path "$out/probe-client").FullName
MSBuild.exe game/client/client_episodic.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64 /p:PostBuildEventUseInBuild=false "/p:ForceImportAfterCppTargets=$targets" "/p:OutDir=$diag\\" /nodeReuse:false
if ($LASTEXITCODE) { throw "Diagnostic client failed" }
Copy-Item -LiteralPath "$diag/client.dll" -Destination "$stage/bin/x64" -Force
foreach ($mode in "960m", "native") {
    python "$perf/meridian.py" ep2_outland_07 --mod $mod --stage $stage --mode $mode --tour "$perf/meridian_taa_probe.txt" --out "$out/pairs-$mode" --width 1280 --height 720 --hdr-level 2 --seconds 4
    if ($LASTEXITCODE) { throw "Capture failed" }
}
```

The reader requires NumPy and Pillow. Each pass stores about 544 MiB
at 960 × 540 input or 696 MiB at native resolution. In `summary.json`,
`taa_probe` covers four 116-frame gestures. The first two use joint
motion with a fixed camera and a 10°/s pan. The last two repeat those
views using the root transform. The recorder intentionally stalls the
GPU. These runs cannot measure throughput.

The scorer samples the same jittered raster positions as the resolve.
It tests frames 12 through 104 against the preceding four frames. The
character is isolated by depth and linear luminance in this scene.
On the newly visible background, require a bright 3 × 3 neighbourhood
and depth beyond the character. Inside the approaching silhouette,
exclude two pixels on every side. Count a residual when the light
level, with 0.015 added near black, differs by more than a factor of two
towards the previous surface. The two rim bands include intentional
antialiasing. Inspect them in motion alongside the movie, especially
when comparing sharpness against shimmer.

A local GTX 960M run before the contour changes gave the following
same-frame percentages at 960 × 540 input and 1280 × 720 output.

| Camera | Motion | Exposed background | Incoming silhouette |
| --- | --- | ---: | ---: |
| Fixed | Root | 0.9933% | 18.6780% |
| Fixed | Joints | 0.0510% | 0.2243% |
| Pan | Root | 0.3261% | 1.0360% |
| Pan | Joints | 0.0157% | 0.2727% |

These ratios describe the marked regions of one gesture. They are
sensitive to jitter phase and animation ticks. Keep the movie test
for other subjects, the full composition and the final tone mapping.

## Joint contours and history ownership

During the gesture above, each sample has one depth owner.
The material remainder is 8 for rigid and wind motion and 16 for joint
motion. Change the shader DLL, G-buffer shader and resolve together.
The depth history stores moving foreground at −z/32768 and stationary
silhouette support at −z. Decode **every** candidate in a neighbourhood,
including when a filter covers both signs. A neighbour cannot vouch for
a pixel that a moving foreground has just uncovered.

A joint is an estimate of the movement of the skin around it. At a
moving contour the resolve reconstructs the current footprint, including
the diagonal across the sleeve. It accepts a limited contribution from
the previous colour only when depth and local contrast support it. The
wire, wind and opaque rigid paths retain their own coverage behaviour.

The following local GTX 960M measurements use the same-frame probe above.
Each mode compares the root-only and joint settings of the revised build
with a verified Halton start. The December 29 captures contain 928 scene
and resolve pairs across the two input resolutions.
The figures are percentages of the marked region on the bright background
and inside the approaching shape. The smaller rim still needs visual review.

| Raster → display | View | Exposed, root → joints | Incoming, root → joints |
| --- | --- | ---: | ---: |
| 960 × 540 → 1280 × 720 | Fixed | 1.0566 → 0.0363 | 16.9944 → 0.1405 |
| 960 × 540 → 1280 × 720 | Pan | 0.3641 → 0.0973 | 1.0713 → 0.1866 |
| 1280 × 720 | Fixed | 0.0439 → 0.0000 | 1.0480 → 0.0747 |
| 1280 × 720 | Pan | 0.0053 → 0.0000 | 0.5824 → 0.1491 |

Treat zero as no detections in this sample. Pose, timing and the
small number of interior pixels matter. The hand still softens and thin
fingers can flicker in a pan. For timing, turn off movie recording, the
probe and fixed simulation steps. Use the regular frame recorder and a
separate run with `--profile-passes` to identify slow GPU and CPU work.
