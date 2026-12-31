# Dynamic Weather, Volumetric Sky & 24-Hour Timecycle

The sky and weather controls in Meridian share the campaign clock. In this development shot of West Station, rain falls across the exposed steps while the camera is under the flyover.

[![The station clock and twin turrets from beneath the flyover in the rain.](gallery/rain.jpg)](gallery.md)

To reproduce the light and wet ground in a local test on `c27_square`, set the following in the developer console. The last command needs cheats enabled on the local server.

```text
sv_weather_auto 0
sv_timecycle_set_speed 0
sv_timecycle_set_time 13.31
sv_weather rain 0
cl_weather_set_wetness 1 1
```

Record your previous settings first. Restore them when you finish, including the clock speed. [See the district at other times of day](gallery.md).

---

## 1. Hammer Entities (`deferred.fgd`)

Both `env_timecycle` and `env_weather` are auto-spawned by `light_deferred_global` with sensible defaults. Place them explicitly in Hammer whenever you want custom starting hours, custom weather, disabled auto-weather, or Entity I/O triggers.

### `env_timecycle`
| Keyvalue | Default | Description |
|---|---|---|
| `start_time` | `12.0` | Starting hour of day (`0.0..24.0`). |
| `time_scale` | `10.0` | Time speed multiplier (real day length = `day_length_seconds / (time_scale * sv_timecycle_speed_scale)` — default `2.4` real hours per game day). |
| `day_length_seconds` | `8640.0` | Base day length in seconds. |
| `sunrise_hour` / `sunset_hour` | `6.0` / `18.0` | Solar horizon times. |
| `max_altitude` / `azimuth_offset` | `60.0` / `0.0` | Peak sun elevation & compass offset (degrees). |
| `twilight_hours` / `night_altitude` | `1.25` / `-12.0` | Dusk/dawn duration and moon/night depth. |

### `env_weather`
- **Keyvalues:** `start_weather` (`-1` = random calm, or preset index `0..18`), `auto_weather` (`0`/`1`, default `1`), `duration_scale` (`1.0`).
- **Inputs:**
  - `SetWeather "<name|index> [transition_seconds]"` — Smoothly blend to any of the 19 presets (e.g. `rain 30`, `overcast_c17 45`, `thunderstorm 20`).
  - `SetWeatherInstant "<name|index>"` — Instant 0-second switch.
  - `EnableAuto` / `DisableAuto` — Toggle automatic Markov weather transitions.

> When `sv_weather_procedural_sky 1` and Deferred rendering is active, `env_weather` automatically switches the skybox to `sky_proc_atmo_01`. In Forward mode (`-nodeferred`), it falls back to `sky_day01_01`.

---

## 2. All 19 Weather Presets (`weather_shared.cpp`)

| Index | Preset ID | Display Name | Auto Cycle? | Duration (game hrs) | Mood & Visuals |
|---:|---|---|:---:|---|---|
| `0` | `clear` | Clear | Yes | `3.0–8.0` | Sunny blue sky, light high cirrus |
| `1` | `fair` | Fair | Yes | `2.0–6.0` | Scattered fair-weather cumulus |
| `2` | `partlycloudy` | Partly cloudy | Yes | `2.0–5.0` | Broken cumulus / stratocumulus, sun breaking through |
| `3` | `overcast` | Overcast | Yes | `2.0–6.0` | Classic City 17 grey cloud lid |
| `4` | `fog` | Fog | Yes (AM ×2.5) | `1.0–3.0` | Low cloud deck + dense ground fog |
| `5` | `drizzle` | Drizzle | Yes | `1.0–3.0` | Overcast with light rain and mist |
| `6` | `rain` | Rain | Yes | `1.0–3.0` | Steady rain, a wet sheen and gradual pooling on exposed level ground |
| `7` | `thunderstorm` | Thunderstorm | Yes (PM ×1.8) | `0.5–1.5` | Heavy downpour, dark storm clouds, 3-layer HDR lightning & thunder |
| `8` | `misty` | Misty | Yes (AM ×3.0) | `1.0–3.0` | Soft morning haze with dramatic volumetric sun shafts |
| `9` | `snow` | Snowfall | **Manual only** | `1.0–3.0` | Falling snow under bright grey sky |
| `10` | `ash` | Falling ash | **Manual only** | `1.0–3.0` | Falling ash in smoky hazy air |
| `11` | `cumulus` | Cumulus | Yes (PM ×2.0) | `1.5–4.0` | Tall sunlit afternoon cumulus towers |
| `12` | `stratocumulus` | Broken clouds | Yes | `2.0–5.0` | Lumpy low grey cloud sheet with sunlit gaps |
| `13` | `highclouds` | High clouds | Yes | `2.0–5.0` | High cirrus & altocumulus veils |
| `14` | `overcast_c17` | City 17 overcast | Yes | `2.0–6.0` | HL2 `sky_day01_01/06` pale cold steel-grey City 17 atmosphere |
| `15` | `overcast_heavy` | Heavy gloom | Yes | `1.5–4.0` | HL2 `sky_day03_06` dark brooding low leaden clouds |
| `16` | `overcast_amber` | Wasteland haze | Yes | `2.0–5.0` | HL2 `sky_wasteland02/day01_04` warm dusty ochre haze |
| `17` | `overcast_coastal` | Coastal overcast | Yes | `2.0–5.0` | HL2 `sky_day02_06/09` Highway 17 slate-blue layered clouds + sea mist |
| `18` | `overcast_broken` | Broken overcast | Yes | `1.5–4.0` | HL2 `sky_day01_09` dark clouds parting for bright sunbeams |

---

## 3. F1 Time of Day & Weather Editor

Press **`F1`** in-game (or run `r_deferred_timecycle_editor`) to open the live non-invasive control window:
- **Time of day slider:** 15-minute increments (`00:00..24:00`) + **Time speed** dropdown (`0` paused up to `2000×`).
- **Weather preset dropdown:** Instant access to all 19 presets with configurable transition time (`Instant`, `10 s`, `30 s`, `60 s`, `180 s`).
- **Quick buttons:** `Automatic weather changes`, `Next weather`, `Lightning strike`, and one-click **`Light editor`** launcher.

---

## 4. Console Commands & Rendering ConVars

### Server Controls
| Command / ConVar | Description |
|---|---|
| `sv_weather <name\|index> [sec]` | Blend to any preset (no args prints active state) |
| `sv_weather_auto 0\|1` / `sv_weather_next` | Toggle auto-cycle or force next transition |
| `sv_weather_list` / `sv_world_status` | List all 19 presets or print clock/weather state |
| `sv_timecycle_set_time <0..24>` | Set exact hour of day (auto-spawns `env_timecycle` if missing) |
| `sv_timecycle_set_speed <scale>` | Set map `time_scale` (`0` freezes clock) |
| `sv_weather_transition_seconds` (`60`) | Default automatic blend duration (real seconds) |
| `sv_weather_min_seconds` (`90`) | Minimum real seconds between automatic weather changes |

### Rain, snow and ash in Meridian

Under **Options → Effects**, Low, Medium and High select the mod's particle rain. **Original density** keeps the particle system's original emission scale. **Simple rain** uses a separate mesh and skips the splash emitters. The weather controller blends between drizzle, rain and thunderstorms. Snow and ash have their own emitters. The Rain setting controls falling rain. Wind, surface wetness and the time it takes puddles to drain are separate from that setting.

On the [960M profile](../hl2rpm_extras/tools/perf/meridian_960m.cfg), surface wetness and puddles are on. Screen-space reflections and extra planar puddle views are off. The sky can still reflect in standing water. To watch a street dry, let the rain run and then select clear weather without setting a wetness override.

If you see wet pavement with almost no rain, check `cl_weather_state` outdoors after the weather settles. In the normal particle mode look for `rain PCF enabled 1 mesh active 0 ready 1` and a nonzero rain amount. Walk under a roof and look back out. The exterior should stay wet and drops should continue outside. A sealed room can stop the emitters completely. For maps with glass roofs, compare the dry floor against the adjacent open ground. Sunlight can pass through the glass.

The client loads `particles/hl2rpm_weather.pcf` from the mounted game. The [asset checker](../hl2rpm_extras/tools/check_weather_pcf.py) verifies the local graph and materials. Use its `--create-missing` option only when the file is absent and the original Mapbase content is installed. See the [capture and collision tests](../hl2rpm_extras/tools/perf/meridian-precip.md) for reproducible checks.

### Client effects and diagnostics

The table gives engine defaults. A graphics profile or a saved setting can override them.

| Command / ConVar | Default | Description |
|---|---|---|
| `cl_weather_lightning [0\|1\|2]` | — | Fire a live HDR lightning strike (`0`=close, `1`=mid, `2`=far; set angle via `cl_weather_lightning_yaw <deg>`) |
| `cl_weather_set_wetness <0..1> [puddles 0..1]` | — | Instant wetness & puddle override (`sv_cheats 1`) |
| `cl_weather_state` | — | Print current blended weather parameters, wetness, puddles & exposure |
| `r_weather_clouds` | `2` | Volumetric clouds quality (`0`=off, `1`=low, `2`=med, `3`=high) |
| `r_weather_sunshafts` | `2` | Sun and moon light shafts from `0` (off) to `3` (high). The 960M profile uses `1`. |
| `r_weather_sunshafts_dust` | `0.00023` | Density of the air scattering light indoors. This value controls the light beams. |
| `r_weather_fog_aerial` | `1.0` | Atmospheric aerial perspective haze strength (`0..3`) |
| `r_weather_wetness` / `r_weather_puddles` | `1` / `1` | Wet surfaces and standing water. Puddles require wet surfaces. |
| `r_weather_ssr` / `r_weather_ssr_puddles` | `1` / `1.0` | Screen-space reflection quality and strength in puddles. Use `0` for off, `1` for normal rays or `2` for longer rays. |
| `r_weather_rain` | `1` | `0` off, `1` particle rain with a mesh fallback for missing definitions, `2` original particle density, `3` mesh only. |
| `r_weather_rain_density` | `1.0` | Low, Medium and High set `0.5`, `1` and `1.5`. Mode `2` ignores this multiplier. |
| `cl_weather_precip` / `cl_weather_precip_density` | `1` / `1.0` | Master particle switch and density multiplier for rain, snow and ash. |
| `cl_weather_storm_density_scale` | `0.78` | Extra multiplier for the thunderstorm emitter. |
| `r_weather_debug_view` | `0` | `1` = roof occlusion map (red=exposed, blue=sheltered), `2` = orthographic rainmap |

---

## 5. Automated Photo & Benchmark Tours (`cl_weather_tour_*`)

HL2RPM includes a built-in scripted camera/weather tour runner (`weather_devtour.cpp`) for showcasing maps, capturing screenshots, or profiling frame times:

1. Create `<mod>/cfg/my_tour.txt` (`<flags>|<console commands>` per line; flags: `shot`, `sun`, `moon`, `spin`, `glint`, `flash0`/`flash1`/`flash2`):
   ```text
   # Step 0: setup without screenshot
   |cl_drawhud 0; sv_weather_auto 0; sv_timecycle_set_speed 0; cl_weather_tour_step 4
   # Step 1: golden volumetric sunset
   shot|sv_weather misty 0; sv_timecycle_set_time 17.0; setpos -150 -280 72; setang -4 44 0
   # Step 2: thunderstorm + live close lightning bolt right before capture
   shot,flash0|sv_weather thunderstorm 0; cl_weather_set_wetness 1 1; cl_weather_lightning_yaw 48; setpos -150 -280 72; setang -4 44 0
   ```
2. Launch from CLI (auto-loads map, executes script, saves `screenshots/*.jpg` with avg/worst FPS in `console.log`, and quits):
   ```powershell
   hl2_win64.exe -game "E:\Steam\steamapps\sourcemods\hl2rpm" -window -noborder -w 1920 -h 1080 -novid -condebug +cl_weather_tour_map my_map +cl_weather_tour_script my_tour.txt
   ```
3. You can also load an `.rpmsav` directly with `+cl_weather_tour_load <slot>`, or run the built-in 19-preset tour in-game via `cl_weather_tour`.
