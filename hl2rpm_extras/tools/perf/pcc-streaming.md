# Streaming the time-of-day reflection volumes

West Station Square has eight local volumes. Five 128 × 128 half-float
cubemaps are baked per volume, with at most two bound per room. The
transition across a doorway blends two rooms for 200 ms.

In Deferred with `r_deferred_pcc 2`, `r_deferred_pcc_stream 1` asks the
material system for one asynchronous texture at a time. The active and
departing rooms take priority over the nearby list used for the next
visibility check. The list changes with the actual clock and cloud cover.
If just one member of a pair has arrived, use it and ramp the second
contribution in over 120 ms. If neither is ready after a sudden clock or
weather change, the same volume can keep the last real sample for less than 250 ms. A held
sample cannot refresh this deadline. A new room starts with its own
cache. A cold or expired cache falls back to the BSP and sky. There is
no synchronous time-of-day lookup on a miss.

The cache holds at most sixteen references to those textures. With our
bakes that is about 16 MiB of image data, excluding engine bookkeeping.
The material system owns GPU allocations and can retain a texture after
its last client reference is dropped. Neither a VRAM cap nor a memory
measurement follows from this reference limit alone.

Check `r_deferred_probe_info` on a timed map. The first line counts
resident slots, the pending ticket, successful callbacks, failures,
fallbacks and held reads. These counters cover all views on the current
map. A doorway can count two reads in one frame. The next line identifies
the actual pair, spatial fade, time weight and active probe. Mode 0 or 1
and maps without complete sets still use the BSP path. Forward+ keeps
its per-material bindings. Set `r_deferred_pcc_stream 0` to compare with
the blocking path on the same client. Restart the map and application
between timed runs, because the material system can reuse loaded files.


## BSP fallback during map development

VBSP packages a copy of the sky under each cubemap name before the first
capture. On map load the Deferred client compares the mounted VTFs with
the map's corresponding `cubemapdefault`, once for LDR and once for HDR.
A matching copy cannot supply a room reflection. The other format can
still be used. Keep real captures even when they have the same byte count
as the default. With neither format available the renderer uses its sky
and room lighting until a time-of-day pair is available.

For a regression check compare the map-load count and
`r_deferred_probe_info` with the BSP's packed textures. In the road
draft all 13 pairs were byte-identical to the defaults. The x64 run
reported 0/13 local probes and `source=none`. On the same client
`d3_c17_05` retained 145/145. The booth at (1918, -4418, 128) selected
`maps/d3_c17_05/c1648_-4392_168.hdr`. A production road with its own
captures should retain its probes. Leave the box projections and the
streamed time-of-day path enabled for this test.

## Verification

Compile `pcc_cycle_test.cpp` as C++17. It exercises 1,780,149 selections
plus late arrivals, a single available endpoint, invalidation, expiry
and backwards time. It does not simulate the material system.

On the GTX 960M laptop, at 1920 × 1080 with TAAU at 75%, run the same
rainy plaza route twice in separate processes. Log without video capture.
Here are two runs on the same build before the 250 ms hold was added.
The plaza then had the previous set of facade details.

| Metric | Blocking | Streaming |
| --- | ---: | ---: |
| Frames | 8717 | 8443 |
| Mean FPS | 85.35 | 82.65 |
| p95 frame, ms | 14.91 | 15.39 |
| p99 frame, ms | 22.30 | 23.49 |
| Worst frame, ms | 118.08 | 71.59 |
| Frames above 33.33 ms | 21 | 14 |
| Frames above 50 ms | 6 | 3 |

Streaming reduced the longest stalls in this pair of runs. Both p95 and
p99 got slightly slower. On a separate instrumented run, five frames
over 45 ms coincided with reads on the view thread on the blocking path.
None did on the streaming path. Other spikes, including waits after the
view, remained. These observations are specific to this machine and
course. They do not establish a 60 FPS floor.

Also check the following on a live map with complete probe sets.

1. Run several time and weather cycles. Switching mode 2 to 1 and back
   should drop the resident count to zero after the queued views drain,
   then refill within budget. Four cycles on the earlier streaming build
   produced 102 successful callbacks and zero errors.
2. Set the clock from 23:30 to 15:10 inside a single volume. With the
   hold enabled, the live check counted two held samples. The initial
   cold fallback count of one did not increase during the jump.
3. Go through the ROOMS door and return. Check both the time and the
   map-specific texture paths. Save, reload and repeat. A newly loaded
   map must not receive a callback from its predecessor.
