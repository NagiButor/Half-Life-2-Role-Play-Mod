# Studio sunlight in Meridian

On the first van of track four, Andor receives the low sun through the
ends of the shed. The VRAD contribution to the adjacent building already
has a limited range. The studio ambient cube has no matching directional
sun, so the old resolve added the full outdoor key. Closing exposure on
the whole view hid the problem while also darkening the platforms.

For wrapped studio models and skin, let x be the direct luminance
in register c115.z times the **current** visibility. The response is

    x / (1 + .54 * max(x - .65, 0))

The low end is unchanged. Above the knee the derivative is positive
because .54 times .65 is less than 1. The response stays under 1/.54.
Apply the same factor to the direct diffuse and direct specular
contributions. The ambient cube, local lamps, viewmodel bounce, foliage
and BSP lightmaps retain their independent terms. The result can still
affect exposure metering in a close-up.

## Local comparison

Use the same platform save at (448.7, 724.4, 0), yaw 119.2, pitch 7.1.
Stop time after loading. Use clear weather with fixed cloud wind, the
default skin tint of .24, 1440 by 810 and TAAU at .75. Let exposure settle
for at least four seconds after changing the time. Use the actual color
buffer with UI outside the measurement rectangle. The table is from
station revision 12778527 with draft lighting on the GTX 960M.

| Local time | Mean Y before | Mean Y after | Y >= 235 before | Y >= 235 after |
|---|---:|---:|---:|---:|
| 07:43 | 68.6 | 68.6 | 0.3% | 0.0% |
| 09:37 | 201.3 | 173.6 | 33.4% | 1.2% |
| 11:37 | 194.9 | 160.6 | 18.7% | 0.5% |
| 23:18 | 50.2 | 51.0 | 0.0% | 0.0% |

Y is the weighted sum (.2126, .7152, .0722) of the displayed 8-bit
RGB values over columns [677, 751) and rows [242, 305). The high band
is a proxy for highlight separation. Some channels may still clip. Idle animation and the exposure meter were live. These are
single-frame readings for one camera. Measure frame time separately.
