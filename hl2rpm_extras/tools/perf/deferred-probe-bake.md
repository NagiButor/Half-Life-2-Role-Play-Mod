# Deferred HDR capture at low frame rates

A tour step is a minimum duration. One probe requires 21 or more
rendered frames to settle the view and read six faces. At ten frames
per second even two seconds can leave the last face pending. The
tour now waits on the existing capture state before changing view,
location or time. It cancels a stalled capture after 30 extra seconds.
The normal game and unrelated benchmark steps do not wait.

## Reproduction on x64, GTX 960M

Generate the Deferred capture route for c27_landing with light_campaign.py
and its unqueued HDR settings. Use the initial setup, the first lighting
condition (midnight, clear) and the first four probes. Set fps_max to 10
and cl_weather_tour_step to 1 in the setup line. Run in a private stage
with the matching BSP and GI cache. The short run is a readback stress
test. Do not use its rate as an estimate of game performance.

* Previously, two requests hit a busy view. Only the first and third
  coordinates were saved.
* With the change, all four steps reported a wait and saved the expected
  coordinates in order, at nine samples per pixel.
* The normal complete bake still validates the exact position, slot
  and sample count and checks the stored VTF files. A capture error
  must fail packaging.
