# Deferred PBR Materials, POM Relief, Dynamic Lighting & Light Editor

HL2RPM runs a custom **Deferred PBR Renderer** with automatic upgrading of stock Source materials and lights, full Cook-Torrance GGX shading, Parallax Occlusion Mapping (POM), cascaded sun shadows (CSM), and a real-time **In-Game Deferred Light Editor** with non-destructive VMF export.

---

## 1. Authoring Deferred PBR & POM Materials

You continue authoring standard Source `.vmt` shaders (`LightmappedGeneric`, `VertexLitGeneric`, `WorldVertexTransition`, `DecalModulate`, `Eyes`, `Teeth`). At load time, `CDeferredMaterialSystem` transparently upgrades them to `DEFERRED_BRUSH`, `DEFERRED_MODEL`, `DEFERRED_DECAL`, `DEFERRED_GLASS`, `DEFERRED_EYES`, and `DEFERRED_TEETH` — while remaining 100% compatible with Forward mode (`-nodeferred` / `r_deferred 0`).

### Option A: Zero-VMT Automatic PBR Textures (`materials/pbr/`)
With `r_deferred_pbr_auto_assets 1` (default), HL2RPM automatically discovers PBR companion maps next to any opaque brush or model `$basetexture` (`<rel>`):

| Companion File Path | Channel Layout / Format | Bound To |
|---|---|---|
| `materials/pbr/<rel>_delit.vtf` | sRGB calibrated albedo (delit) | `$hdtexture` (preserves brush UV tiling!) |
| `materials/pbr/<rel>_mrao.vtf` | Linear **R = AO/Cavity**, **G = Perceptual Roughness**, **B = Metalness** | `$mraotexture` |
| `materials/pbr/<rel>_normal.vtf` | Linear DirectX (`-dx, -dy, +1`) tangent-space normal | `$bumpmap` (if VMT has no `$bumpmap`/`$ssbump`) |

> **HD Textures:** Placing `materials/hd/<basetexture>.vtf` (with `r_deferred_hd_textures 1` and `mat_picmip <= 0`) also binds `$hdtexture` automatically if no `_delit` or explicit `$hdtexture` is set.

### Option B: Generating PBR Maps Automatically (`pbr_convert.py`)
Use `hl2rpm_extras/tools/pbr_convert.py` (Python 3 + `numpy` + `Pillow`) to batch-convert custom or stock HL2 textures and entire BSP maps into `_delit`, `_mrao`, and DirectX `_normal` VTFs:

```powershell
# Convert specific material paths
python hl2rpm_extras/tools/pbr_convert.py --normal brick/brickwall003a models/combine_apc/combine_apc01

# Convert every brush & model texture used by a compiled BSP
python hl2rpm_extras/tools/pbr_convert.py --bsp "E:\Steam\steamapps\sourcemods\hl2rpm\maps\my_map.bsp" --normal

# Convert a single custom VTF file
python hl2rpm_extras/tools/pbr_convert.py --file path\to\my_wall.vtf --normal
```
Key flags: `--mod <dir>`, `--out-dir <dir>`, `--delit <0..1>`, `--max-size 1024`, `--no-models`, `--jobs 6`, `--force`.

#### Refreshing weathered roof tiles

An older conversion treated the `tile/tileroof00*` clay sheets as glazed
interior tile. To check the fix on an existing install, generate a fresh
set in an empty folder with the game closed.

```powershell
python hl2rpm_extras/tools/pbr_convert.py tile/tileroof002a tile/tileroof003a tile/tileroof003b tile/tileroof004a tile/tileroof004b --out-dir roof-check
```

Back up the old generated masks, then install just the five
`roof-check/tile/*_mrao.vtf` files under `materials/pbr/tile/`. Keep any
hand-authored maps. The original colour, normal and weather response can
stay in place. Update `scripts/hl2rpm_pbr.txt` for the dry surface finish.
Check the same slope against the sun and from the side after restarting.

When `r_deferred_material_info tileroof` reports an active MRAO texture, the
G-buffer uses its green and blue channels for roughness and metalness.
The printed scalars are fallbacks. The specular level still scales dielectric
reflectance. The separate VTF thumbnail line estimates AO, roughness and
metalness from 16 samples of each packed layer. It runs only for filtered
console inspection. Masking, blending, filtering and weather can change
the on-screen result.

For a wet ground test, use a local cheats-enabled session. Compare
`cl_weather_set_wetness 1 0` (saturated ground) and
`cl_weather_set_wetness 1 1` (standing water) under the same low sun.
Forest litter and grass stay rough. A paved patch can retain water. Run
`cl_weather_set_wetness 0 0` to return to the dry control. The simulation
continues to evolve after each command.

### Option C: Explicit VMT Parameters (`LightmappedGeneric` / `VertexLitGeneric`)

```vdf
"LightmappedGeneric"
{
    "$basetexture"      "my_mod/combine_tile"
    "$bumpmap"          "my_mod/combine_tile_normal"
    "$mraotexture"      "my_mod/combine_tile_mrao"
    "$pbr_roughness"    "0.28"    // scalar fallback when no MRAO is bound
    "$pbr_metalness"    "0.10"    // scalar fallback, 0.0 (dielectric) .. 1.0 (conductor)
    "$pbr_specular"     "1.0"     // dielectric F0 scale (0..4; 1.0 = standard 4%)
    "$pom_heightmap"    "my_mod/combine_tile_height"  // optional grayscale height VTF
    "$pom_scale"        "0.020"   // relief depth in texture repeats
}
```

#### All Supported PBR & POM VMT Parameters

| Parameter | Shader | Default | Description |
|---|---|---|---|
| `$pbr_roughness` / `$pbr_roughness2` | Brush & Model (`2` Brush only) | `-1` (auto) | Roughness `0.0..1.0` (`$pbr_roughness2` for `$basetexture2`) |
| `$pbr_metalness` | Brush & Model | `-1` (auto) | Metalness `0.0..1.0` |
| `$pbr_specular` | Brush & Model | `-1` (auto) | Dielectric F0 scale (`0.0..4.0`) |
| `$pbr_glossmask` | Brush & Model | auto | `1` = bump alpha modulates gloss |
| `$mraotexture` | Brush & Model | `""` | Packed linear map (`R`=AO, `G`=Roughness, `B`=Metalness) |
| `$pbr_shadingmodel` | Brush & Model | `-1` (auto) | `0` Default, `1` Foliage, `2` Skin, `3` Cloth, `4` Eye, `5` GlassFacade |
| `$pbr_transmission` | Brush & Model | `0` | `0.0..1.0` backlit transmission (auto on foliage/cloth) |
| `$pbr_glassmask` | Brush & Model | `0` | Opaque panes. `1` selects by roughness, `2` uses inverted base alpha, `3` bump alpha, `4` the red channel of the envmap mask, `5` a uniform pane |
| `$hdtexture` / `$hdtexture2` | Brush & Model | `""` | High-res or delit albedo using original `$basetexture` UV scale |
| `$treesway` | Model | `0` | `0` off, `1` trunk lean, `2` trunk+branches/leaves, `-1` opt out of auto-sway |
| `$litface` | Brush & Model | `0` | Two-sided lighting wrap |
| `$pom_heightmap` / `$pom_heightmap2` | Brush | `""` | Explicit grayscale height map VTF *(no automatic `*_height.vtf` lookup; otherwise POM auto-integrates `$bumpmap` or synthesizes relief from `$basetexture`)* |
| `$pom_scale` | Brush | auto | Relief depth in texture repeats (auto-scaled by surface keyword) |
| `$glass_roughness`, `$glass_f0`, `$glass_dirt` | Glass | `0.05` / `0.08` / `0.3` | Translucent `DEFERRED_GLASS` parameters |
| `$decalnormal`, `$decal_gloss`, `$decal_f0`, `$decal_wet`, `$decal_relief` | Decal | `0.3` / `0.03` | Deferred PBR decal parameters |

### Opaque window reflections

Meridian can identify a separate pane on a studio model using the glass surface property and an environment map. Keep masked parts, animated materials, cutouts and lights on their own materials. The automatic uniform pane rule skips those cases. Use `r_deferred_material_info` with the material name to inspect the active mask. The glass toggle is `r_deferred_glass_facades`.

The combined global light and the separate mirror pass use the same sky visibility for reflections. The VRAD enclosure estimate still limits diffuse skylight under cover. To check both paths at West Station, run the `meridian_atelier.txt` tour on `c27_square` with the 960m profile at 1920×1080, FOV 90. Run `meridian_atelier.py` on the resulting directory. It reads the probe switches and compares the three panes against one another across passes, a mask control, the sky and the adjacent rail. Inspect the rain and evening shots for changes in the surroundings.

### Translucent windows and shallow ledges

On lightmapped `DEFERRED_GLASS`, texture alpha and `$glass_dirt` control coverage. The dirt layer can include a daytime VRAD sun patch. On a mixed daylight bake Meridian limits this term by the live sky and keeps the light supported by the local lamp field. A short fan above the surface stabilizes thin members under a projecting roof. Split bakes, authored interiors and night maps retain their local lighting. Sampler 6 is shared between the lamp volume and the SSR depth pyramid. With live SSR an optional additive draw restores the lamp term, with zero alpha so the background is attenuated only once. The 960M preset keeps SSR off.

On vertical masonry the nearest sky visibility lookup stays just over half an atlas texel outside the wall. A wider bias can move this lookup past a projecting sill, lighting a stripe even in rain. The wide lookup accounts for the drop past the ledge and the height of the receiving surface. Upward-facing surfaces retain the wider footprint.

Weather and the active BSP range controller share one atmospheric layer. Under cover the outdoor sky component can drop to zero. For distant walls the remaining range weight in `vecMapFog[3].w` preserves the depth cue, scaled by the current daylight and covered part of the ray. Open sky, the 3D sky camera and materials exempt from range fog keep their existing weights. Rebuild the client, shader DLL and all shader variants that include `meridian_atmosphere_fxc.h` or `meridian_surface_air_fxc.h` together.

For the second road tunnel on `d2_coast_05`, run `meridian_vault.txt` in an isolated 960M profile at 1920×1080 with 90° FOV, console logging and at least 1.25 seconds per shot. Then run `python meridian_vault.py <game-directory>` from the performance tools. It measures the aperture across eleven camera positions, the vault, two night controls, rain, fog and two rendering paths. The last shots change archived settings. Compare a moving approach and turn back toward the sea as well. For painted frames repeat the walk past the booking windows on `d1_trainstation_02` and check the broken panes on `d1_canals_01` with and without SSR.

Use the tours in `hl2rpm_extras/tools/perf` to compare two shader builds against the same BSP. Load the hall with the outer doors shut or the telephone court in the square. At 1920×1080, FOV 90, start each tour with a clean screenshot directory, console logging and the `meridian_960m` profile. Run `meridian_sills_station.txt` or `meridian_sills_square.txt` with at least 1.4 seconds per step. Keep the log, the 15 JPEGs and the corresponding map together.

```console
python meridian_sills.py station before/hl2rpm after/hl2rpm
python meridian_sills.py square before/hl2rpm after/hl2rpm
```

For runs that mount one shared BSP from a search path, pass its path with `--bsp`. The comparison checks pose, weather, shader path and map identity. It measures contrast behind the left sidelight, brightness along the stone course below the barred window and a solid region nearby. Inspect both viewpoints in motion as well. The short stationary timings in the report do not measure traversal performance.

### Global Material Override Tables (`scripts/`)
- **`scripts/hl2rpm_pbr.txt`** (first matching substring in material name wins; `-1` keeps auto-value; reload live with **`r_deferred_pbr_reload`**):
  ```vdf
  "hl2rpm_pbr"
  {
      // "<material substring>"   "<roughness> <metalness> <specular>"
      "marble"                    "0.22 0 1.3"
      "citadel_metal"             "0.35 0.70 1.0"
  }
  ```
- **`scripts/hl2rpm_relief.txt`** (overrides automatic POM height polarity on bump-less brushes; reload via `r_deferred_pom_reload_rules` + `mat_reloadallmaterials`):
  ```vdf
  "hl2rpm_relief"
  {
      // "<material substring>"   "<invert|keep|none>"
      "brick/brickfloor001a"      "invert"   // sink light mortar joints
      "tile/tilefloor001"         "none"     // disable auto-relief
  }
  ```

---

## 2. Dynamic Deferred Lighting (`deferred.fgd`)

### Automatic Conversion of Standard Source Maps
You do **not** need to replace every light in an existing HL2 map:
- If a map has **no** `light_deferred` entities, HL2RPM automatically converts `light_environment` → `light_deferred_global`, converts `light` / `light_spot` (merging co-located `point_spotlight` into volumetric spotlights, preserving `targetname`, `parentname`, lightstyles, and Source quadratic falloff), and converts compiled BSP `LUMP_WORLDLIGHTS` / `lights.rad` texture lights (up to `r_deferred_convert_max 384`).
- **Opt-out:** Placing **at least one** `light_deferred` / `light_deferred_spot` in your map switches the map into manual authored-deferred mode (auto-conversion of classic lights is skipped).

### Hammer Deferred Light Entities (`deferred.fgd`)

1. **`light_deferred`** (Point default) & **`light_deferred_spot`** (Spot default):
   - **Spawnflags:** `1` Enabled *(def 1)*, `2` Enable shadow, `4` Enable cookie, `8` Enable volumetrics, `16` Enable lightstyle.
   - **Keyvalues:** `light_type` (`0` Point / `1` Spot), `diffuse` (`"R G B Brightness"`), `ambient`, `radius` (`256`), `power` (`2.0`), `spot_cone_inner` (`35` full deg), `spot_cone_outer` (`45` full deg), `autoshadow` (`1` def — casts shadows even without flag `2`), `vis_dist` (`2048`), `shadow_dist` (`1536`), `cookietex` (`materials/cookies/*.vtf` or `scripts/vguiprojected/*.txt`), `style_seed`/`style_amt`/`style_speed`/`style_smooth`/`style_random`, and **24h Time Gating**: `enable_from_hour` / `enable_to_hour` (e.g. `20` → `6` for streetlamps that turn on automatically at night!).
   - **Inputs:** `TurnOn`, `TurnOff`, `Toggle`.
2. **`light_deferred_global`**:
   - Controls directional sun/moon light, CSM shadows, and hemisphere sky ambient (`diffuse`, `ambient_high`, `ambient_low`, `fadetime`). Automatically spawns `env_timecycle` and `env_weather` if neither is placed in the map.

---

## 3. In-Game Deferred Light Editor (`r_deferred_light_editor`)

Open anytime in-game via console **`r_deferred_light_editor`** (or press **`F1`** → click **`Light editor`**):

| Key / Control | Action |
|---|---|
| **`X`** | Select lights (LMB click, drag ≥ 6 px marquee box; `Shift` adds, `Ctrl` toggles) |
| **`B`** | Add new light where you click (places 16 u off hit surface using current Properties) |
| **`V`** | Translate gizmo (drag X/Y/Z arrows, plane squares, or screen plane) |
| **`C`** | Rotate gizmo (drag X/Y/Z or screen-space rotation rings) |
| **`Delete`** | Delete selected light(s) |
| **Hold RMB + `W/A/S/D` + Mouse** | Free-fly camera (`Left Shift` boosts speed `300 → 700` u/s) |
| **`Esc` / `F1`** | Cancel drag or close Light Editor |

### Non-Destructive VMF Save & Load
- Use **`Load VMF`** / **`Save VMF`** in the main panel (default search folder: `r_deferred_light_editor_defaultvmfpath`, usually `<game_dir>/mapsrc/<mapname>.vmf`).
- Saving is **non-destructive**: it updates/adds/removes only `light_deferred` entity blocks (preserving targeted/parented lights and all other brushwork/entities) and never overwrites `light_deferred_global` with runtime timecycle values.
- Use the **Debug** dropdown (`None`, `Lighting`, `Depth`, `Normals`) and **Deferred stats** checkbox (`r_deferred_light_stats`) to profile light budgets live.

### Useful Rendering & PBR Debug ConVars
`r_deferred_pbr_debug 1|2` (specular/diffuse isolation), `r_deferred_debug_lighting_only 1`, `r_deferred_pom_info 1`, `r_deferred_dump_lights`, `r_csm_pcss 0..8` (`6`=SkyVis, `7`=SSAO), `r_hl2rpm_gpuprof 1` (per-pass GPU profiler).
