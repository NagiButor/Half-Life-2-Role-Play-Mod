# Baked light under a self illumination mask

In the stairwell of `d1_trainstation_03`, look down the lift cage at the
corner of the plastered pier. The bronze dots and dark holes in the
illuminated part of the plaster used to move with the wall. The wire mesh
is a different surface. `plaster/plasterwall012a` has a very weak
`$selfillum` mask. A single nonzero texel could discard a whole luxel
when the deferred brush pass chose between emission and baked light.

## Storage

Read Material.a **together with** the baked colour flag in Normals.a.
Decode from the original eight-bit grid. The motion residue of a
high-precision buffer is independent of this choice.

| Baked colour flag | Alpha code | Meaning |
| --- | --- | --- |
| Clear | 0–95 | Legacy or HDR emission, up to 16 |
| Clear | 96–255 | Legacy irradiance with tint in the albedo |
| Set | 96–255 | Separate tint and irradiance, cavity in Material.b |
| Set | 0–95 | Separate tint and irradiance under a self-lit mask |

Only opaque lightmapped brushes can select the fourth layout. It has 381
irradiance values from 0 to 6.25, including the two low bits in Material.b.
The high six bits describe the unlit fraction. Cavity attenuates the bake
before packing, and the remaining fraction controls reflected ambient
light. Masks below half a six-bit step use the regular bake. Transmission,
eye shaders and emissive values over 1 keep their earlier layouts. Debug
views 7 and 9 of `r_deferred_surface_debug` decode the same payload as the
global pass. Rebuild and deploy the brush G-buffer, global lighting and
wetness shaders together.

## Reproduction

Use `meridian.py d1_trainstation_03 --mode 960m --seconds 5 --tour meridian_plaster.txt`
with `--mod` pointing at the installed mod and `--stage` at a matching
renderer stage. Use the default 1920×1080 and FOV 90. Run
`check_meridian.py` on the resulting directory. The test uses the lit
frames before the pan, during the turn and on return, plus two lightmap
views, an energy view and a mask view. Debug rendering can sample a
different mip. Check the close wall at the right edge too. The old
renderer failed on the partial mask. The corrected renderer retained
irradiance there and had a visible emission channel. The crop on the
pier keeps texture detail in both directions.

For performance use the separate `meridian_plaster_timing.txt` route,
`--seconds 12 --frames`, and the same mode. The frame trace includes
camera changes. The per-step report excludes settling and file writes.

| GTX 960M, TAAU 1440×810 to 1920×1080 | Previous FPS | Mixed FPS | Previous p95 ms | Mixed p95 ms |
| --- | ---: | ---: | ---: | ---: |
| Lift | 115.76 | 114.63 | 10.63 | 10.68 |
| Turned towards plaster | 116.51 | 114.57 | 10.61 | 10.73 |
| Pan on stairs | 114.85 | 113.78 | 10.83 | 10.75 |
| Return | 115.56 | 114.99 | 10.61 | 10.65 |
| Corridor | 130.69 | 130.35 | 9.47 | 9.56 |
| Pan in corridor | 95.24 | 94.75 | 13.99 | 14.24 |

The comparison used the same x64 binaries and 127 identical shader files.
Three compiled shaders changed in `fb70f0de`. One full trace for each
version gave 0.12% of 8,579 frames and 0.15% of 8,502 frames above
16.67 ms respectively. Keep the small FPS difference in perspective.
These are indoor views with a static level and slow camera pans. Outdoor
visibility, heavy rain, crowds and long play sessions need separate runs.
