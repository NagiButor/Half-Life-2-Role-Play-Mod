# Sunlit plaster and exposure in Meridian

The affected operator is `r_hl2rpm_tonemap 4`. Apply the profile
`meridian_960m.cfg` or select that operator explicitly before comparing.
The camera, metering, exposure limit and other tonemappers are unchanged.

The leading quadratic is shared by the numerator and denominator. Above
linear value 0.32, subtract 0.78 times the squared excess inside this term.
The join has continuous value and slope. The denominator stays above
the numerator for all nonnegative inputs. For the default shoulder control
of 0.7 a neutral channel at linear values 3 and 6 originally encoded to
247 and 251. They now encode to 237 and 244 before display effects.
`test_meridian_shoulder.py` checks the join, the dark range and high
values at 21 positions of the shoulder control.

## Play checks

Use the same geometry in both runs. Freeze the clock at 15.17 and clear
the weather and accumulated wetness. From the square face the arch over
CANAL at approximately (64, -1438), pitch -43, yaw -95. Turn back to
West Station, walk into the arch to (-63, -1782), face the shutter for
2.6 seconds and turn around to face the platform again. At 23:30 also
check the illuminated delivery sign and the workbench through ROOMS.

The table uses display luma in quality 99 JPEG captures at 1600 × 900.
The wall crop runs from (1030, 10) up to but excluding (1464, 337).
The night sign uses (495, 323) to (935, 517). The remaining views use the
whole frame. Luma above 236 includes near-white detail as well as any
pixels clipped to white. The walkthroughs are independent, with small
differences in final positions and exposure.

| View | Median before | Median after | Above 236 before | Above 236 after |
| --- | ---: | ---: | ---: | ---: |
| Plaster above the arch | 239.6 | 228.0 | 55.33% | 17.81% |
| Inside facing the shutter | 72.8 | 72.3 | 0.02% | 0.00% |
| Looking out at the station | 140.6 | 140.6 | 0.08% | 0.00% |
| Street sign at night | 26.7 | 26.2 | 0% | 0% |
| Workbench at night | 60.5 | 60.6 | 2.73% | 0.55% |

## Timing

Use `meridian.py c27_square` with `--seconds 8 --frames --timing-only`
and verify each route with `meridian_square.py`. Rain uses the same tour
with weather set to rain, the time frozen at 17.15 and rain rendering on.
Dawn uses the original 7.60 and partly cloudy sky. The table covers the
twelve measured moves per run including the two passes by the shelter.
Exclude setup views. Calculate the slowest window of 60 consecutive frames
within each move and take the minimum across moves.

GTX 960M 2 GiB, 1920 × 1080 output, 1440 × 810 internal, HDR level 2,
TAAU, `c27_square` revision 13395673. The run order was rain before,
rain after, dawn after, dawn before. The comparison found one difference
in the two renderer manifests, the post-processing shader. Both story
manifests matched and both walks in each run passed the camera checks.

| Run | Frames | FPS | p95 ms | p99 ms | Frames over 16.67 ms | Slowest 60 FPS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Rain before | 8807 | 86.19 | 15.46 | 24.73 | 3.52% | 50.06 |
| Rain after | 8581 | 83.98 | 15.03 | 22.65 | 2.58% | 47.50 |
| Dawn before | 8370 | 81.92 | 15.77 | 24.69 | 3.57% | 50.34 |
| Dawn after | 8025 | 78.52 | 16.28 | 25.08 | 3.95% | 48.17 |

In all four runs the first walk had a spike near Y = −392. The paired
routes have one sample per condition and do not establish a 60 FPS floor.

## Fixed camera GPU check

One profiling-only shader allowed both curves to run in the same session,
with the lens pass compiled out for both. The retail shader has no test
switch. Compare four takes per curve at each heading, alternating which
curve starts each pair. Verify position and angles in each recorded take.
Report median GPU post-processing time after discarding the first and
last intervals of every take.

| Camera at (64, -1438), pitch and yaw | Before ms | After ms | Frames before / after |
| --- | ---: | ---: | ---: |
| Arch (-43, -95) | 0.89 | 0.94 | 1409 / 1390 |
| Station (-8, 90) | 1.36 | 1.35 | 1477 / 1421 |

Do not read the 0.01 ms difference as a speedup. The station results
overlap and the arch shows an extra 0.05 ms. A first run that reset the
angles between takes was excluded from these two comparisons.
