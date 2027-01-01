# Meridian portrait check

Use the campaign start on `c27_station` before speaking to the passenger. Run in
a QA copy of the installation. The fixture needs a live Eszter at the train,
the English dialogue bank and a clean campaign. Wait for the platform to settle.
Keep the same installed BSP, resolution, graphics profile and FOV on both sides.

## Test the time budget

On the 960M profile use 1920 × 1080 output, 1440 × 810 raster, TAAU, FOV 90,
VSync off, an uncapped or high frame limit and no movie capture. Enter these in
order in a local developer game.

```text
sv_cheats 1
sv_weather_auto 0
sv_timecycle_set_speed 0
sv_timecycle_set_time 8.25
sv_weather clear 0
r_drawviewmodel 0
r_hl2rpm_dof 1
r_hl2rpm_gpuprof 1
setpos -141.9375 27 3
setang 7.85 78.76 0
```

Press Use while facing the passenger. Wait until she has spoken and the three
answers are visible. Use `rpm_record_frames 11` and leave the choices alone
for the full trace. Preserve each file under `logs/meridian`. The comparator
uses the first 9.5 seconds. Check the console for `gpuprof` samples of the
`dof` pass. As a control, compare the same face and backdrop with
`r_hl2rpm_dof 0`, then restore it. Check native resolution, LDR, zoom, rain
and a moving foreground separately.

## Compare the moving portrait

Use a separate run with the same clock, weather and approach. In a local
QA copy with room for at least 4 GiB per pair of clips, capture the first
line with `host_framerate 60`, `startmovie portrait tga`, and Use. Stop with
`endmovie`, then restore `host_framerate 0`. Keep at least 275 frames from
each run. The developer tour can lock the angle at 7.85, 78.76 using a spin
step with zero yaw speed and `cl_weather_tour_spin_fps 60` when trace is off.
Never report offline movie timing as real-time performance.

```text
python meridian_portrait.py old.csv new.csv --movies before_dir after_dir
```

The optional directories contain the raw `portrait0000.tga` sequences.
Inspect the mouth, fingers, crown of the head, shoulder, and window frames
behind her during the turn. Look for halos, repeated highlights, trails and
fine flicker. The window statistics cover a fixed rectangle of the distant
roof. Reduced high-frequency variation alone does not prove an improvement.
Compare contrast, exposure, the focused subject and the full moving frame.

## Station baseline

Paired real-time runs on GTX 960M, BSP SHA-256
`6e7000972185022489c5b105da9b9e09713e14bd4e7949ccccefb49870bc0a5a`.

| Steady choices | Original | Reduced HDR aperture |
| --- | ---: | ---: |
| Frames in window | 558 | 731 |
| Mean FPS | 58.83 | 77.03 |
| 95th percentile frame time (ms) | 20.85 | 17.43 |
| Frames over 16.67 ms | 308 | 55 |
| GPU cost of steady lens pass (ms) | 4.98 | 1.06 |
| Window luma (8 bit) | 155.02 | 155.05 |
| Window contrast (standard deviation) | 41.18 | 41.24 |
| Mean absolute luma change over 50 ms | 0.212 | 0.114 |

The 95th percentile still exceeds the 60 FPS budget. These measurements are
specific to this viewpoint and profile. They do not cover other districts.
