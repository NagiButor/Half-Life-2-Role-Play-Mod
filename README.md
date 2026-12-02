# Half-Life 2: RELOCλTION — Role-Playing Mod (HL2RPM)

A singleplayer Half-Life 2 RPG modification built on **Source SDK 2025 (TF2 Branch / Source SDK Base 2013 Multiplayer, x64, AppID `243750`)** + **Mapbase v8.0** (`episodic`, 64-bit `hl2_win64.exe`). This repository contains the 64-bit game DLL and shader source code (`sdk-2025-x64/src`), along with Hammer++ FGDs, localization, authoring tools, and documentation.

> The legacy 32-bit Source SDK 2013 Singleplayer snapshot is preserved at tag [`pre-tf2-x64-win32`](../../tree/pre-tf2-x64-win32).  
> Compiled binaries (`bin/x64/client.dll`, `server.dll`, `game_shader_dx9.dll`), maps, materials, models, and audio assets are distributed as pre-built archives in [Releases](../../releases).

## Screenshots

<p align="center">
  <img src="hl2rpm_extras/art/readme/main_menu.jpg" width="49%" alt="RELOCλTION: City 27 — Archival Seven Hour War Broadcast Main Menu">
  <img src="hl2rpm_extras/art/readme/pause_menu.jpg" width="49%" alt="Portal 2-style Desaturated Blurred In-Game Pause Menu">
  <img src="hl2rpm_extras/art/readme/day_clouds.jpg" width="49%" alt="Daytime procedural atmosphere and volumetric clouds">
  <img src="hl2rpm_extras/art/readme/sunset_citadel.jpg" width="49%" alt="Golden-hour sunset, Citadel, and soft cascaded shadows">
  <img src="hl2rpm_extras/art/readme/rain_wet.jpg" width="49%" alt="Dynamic rain, wet cobblestones, and screen-space reflections">
  <img src="hl2rpm_extras/art/readme/night_lights.jpg" width="49%" alt="Night sky, volumetric clouds, and dynamic deferred flashlight">
  <img src="hl2rpm_extras/art/readme/water_deferred.jpg" width="49%" alt="Deferred flowmap water with reflections and refraction">
  <img src="hl2rpm_extras/art/readme/firstperson_beretta.jpg" width="49%" alt="First-person PBR weapon materials and smooth viewmodel shadows">
</p>

## Key Features

### Main Menu, Pause & Loading Experience
- **Seven Hour War Archival Broadcast Main Menu** — native seamlessly looped 61s VP9 WebM (`media/hl2rpm_menu_bg.webm`, via `video_source2wrapper.dll` + 2-slot crossfade) skyline of burning City 27, live archival TV HUD (`REC / CH-04 INTL-FEED`, `T+06:57:12:00 → 07:00:00:00`, EM interference flashes), and a 168-second multi-layered emergency broadcast featuring a radio-filtered news anchor, distant Combine Overwatch announcements, HL2 Strider calls & warp-cannon blasts synced to skyline flashes, sirens, and EAS alerts.
- **Portal 2-Style Pause Menu** — unified `RELOCλTION / CITY 27` branding and button styling over a smoothly blurred, desaturated greyscale view of the live 3D game world, with native `CONTINUE` / `SAVE` / `LOAD` screens backed by the custom 64-bit save system.
- **Global Rotating Orange Lambda Loading Spinner** — replaces stock `"Loading..."` overlays across the entire game (startup after the extended Valve intro, map loads, save loads, and level transitions) with a real-time 32-frame segmented ring spinner.

### 64-Bit TF2 Branch Architecture & Custom Save System
- **Native 64-Bit Engine Runtime (`hl2_win64.exe`, AppID `243750`)** — ported from 32-bit Source SDK 2013 SP to Source SDK 2025 TF2 Branch x64 (`VMaterialSystem082`, `ServerGameDLL012`, `VClient017`, `_SQ64` VScript, 64-bit `shaderapidx9` PS constant expansion `32 -> 224`, 64-bit deferred occlusion/worldlist hooks, and runtime fix for Valve's x64 `studiorender.dll` SWSKIN 4-vertex stride bug).
- **Custom 64-Bit Save & Level-Transition System (`hl2rpm_save_system`)** — full container-based saves (`SAVE/*.rpmsav` + per-level `SAVE/_session/*.rpmhl1`) replacing the broken MP-base save stream: recursive 64-bit `datamap_t` serialization, direct VPhysics / ragdoll / vehicle / constraint capture, two-way `trigger_changelevel` with `info_landmark`, persistent decals (`'RPMDecals'`), persistent spent shell casings (`*.rpmshells`), RPG/quest/inventory/dialog/weather/schedule continuity, and clean 3D `.tga` save thumbnails.

### RPG Systems & Creation Kit
- **Branching NPC Dialogs** — text-driven `scripts/dialogs/*.txt` with skill checks, USE / trigger activation, voice lines, and lip-sync.
- **Quests, Reputation & Factions** — quest state changes triggered directly from dialog options, conditional choices, and HUD objective markers.
- **Inventory, Trading, Terminals & Looting** — item management with 3D preview cards, corpse looting, `func_loot_container`, lockpicking, and hackable terminals.
- **World Layer & NPC Schedules** — daily AI behavior packages, map-to-map continuity for time of day, weather, inventory, and quests.
- **HL2RPM Creation Kit** (`hl2rpm_extras/tools/dialog_editor`) — external Python / PySide6 / OpenGL editor for dialogs, quests, items, factions, voice generation, and world placement.

Code: `game/server/dialog*`, `quest_system.*`, `inventory_system.*`, `loot_*`; UI: `game/client/hl2rpm_*`, `vgui_dialogpanel.*`, `vgui_inventorypanel.*`.

### Custom Deferred PBR Renderer
Built on top of Mapbase (light pre-pass architecture based on Biohazard90's deferred renderer), with live **Deferred / Forward** switching directly from Video Options:

- **Cascaded Sun Shadows (CSM)** — 2–4 frustum-fitted cascades, 24-bit hardware depth, 3×3 / 4×4 cubic B-spline filtering, PCSS soft penumbras, gap-free shadow AA pre-screening, smart sun-angle quantization to eliminate shadow crawling, and screen-space contact shadows.
- **Deferred Dynamic Lights** — shadowed point and spot lights with distance-based shadow budgets, point/NPC shadow caching, light bounce, and automatic conversion of classic `light` / `light_spot` entities and muzzle-flash / explosion dlights.
- **SSAO & Sky Visibility** — ambient occlusion and rain/sky occlusion under roofs and overhangs.
- **Water & Reflective Glass** — planar reflections and refraction, depth transparency, foam, caustics, flowmap water (Portal 2 shaders/textures), and `func_reflective_glass`.
- **PBR & Parallax Occlusion Mapping (POM)** — physically based materials for world brushes, props, and weapons (including ported CS:GO MP7 & HK USP Match and Beretta 92 with suit-aware `c_arms`).
- **Anti-Aliasing & Post-Processing** — single-pass fused FXAA + edge-protected ring-free CAS, render scaling (`r_hl2rpm_renderscale`), eye adaptation, bloom with lens dirt, sun flare, color grading, depth of field (aiming & dialogs), atmospheric aerial perspective, and soft particles.

### Dynamic Weather, Sky & Time of Day
- **Procedural Atmosphere** — Hillaire LUT sky model with dynamic sun, moon, stars, and full day/night cycle.
- **Volumetric Clouds** — raymarched clouds with temporal accumulation and ground cloud shadows.
- **14 Weather Presets** — from clear skies to thunderstorms, fog, drizzle, snow, and ash with smooth automatic transitions.
- **GPU Precipitation & Wetness** — rain, snow, and ash with roof-occlusion maps, impact splashes, wet surfaces, SSR puddles, and 3-tier distance lightning/thunder.

### Developer & Debugging Tools
- **In-Game Graphics / Effects Options** — quality presets and granular toggles.
- **F1 Time & Weather Editor** and interactive deferred light editor (`r_deferred_light_editor_toggle`).
- **Automated Crash Debugger** — minidumps, logs, and `cdb` stack analysis (`hl2rpm/crashes`, `rpm_crash_*`).
- **Automated Playtest & Perf Tours** — scripted camera/weather sweeps with frame-time and GPU pass profiling (`r_hl2rpm_gpuprof 1`).

## Repository Structure

| Path | Contents |
|---|---|
| `game/client`, `game/server`, `game/shared` | Gameplay code (`client.dll` / `server.dll`) |
| `game/client/deferred`, `game/client/weather` | Client-side deferred renderer and weather system |
| `game/shared/weather` | Weather presets and `env_weather` |
| `materialsystem/stdshaders` | HLSL shaders (`.fxc`), C++ wrappers, `game_shader_dx9.dll` |
| `game/ShaderCompile235` | Standalone shader compiler (no Perl or DirectX SDK required) |
| `hl2rpm_extras/` | FGD copies, crash tools, localization, and authoring tools |
| `AI_instructions/` | Project guidelines, architecture topics, skills, and status logs |

## Building from Source

Requires **Visual Studio 2022** (`v143` toolset, **x64**). Solution `hl2rpm_x64.sln` and project files (`.vcxproj`) are maintained directly — **do not run VPC** (`create*projects.bat`).

```powershell
$msb = "<VS2022>\MSBuild\Current\Bin\MSBuild.exe"
& $msb "game\client\client_episodic.vcxproj" /p:Configuration=Release /p:Platform=x64 /m
& $msb "game\server\server_episodic.vcxproj" /p:Configuration=Release /p:Platform=x64 /m
& $msb "materialsystem\stdshaders\game_shader_dx9_episodic.vcxproj" /p:Configuration=Release /p:Platform=x64 /m
```

PostBuild automatically copies compiled x64 DLLs and PDBs into `<Steam>\steamapps\sourcemods\hl2rpm\bin\x64`.

Shaders are compiled individually using `ShaderCompile235`:

```powershell
cd materialsystem\stdshaders
..\..\game\ShaderCompile235\bin\ShaderCompile.exe -ver 30 -shaderpath . lightingpass_global_ps30.fxc
python check_shader_combos.py   # Must report: 0 mismatched
```

Copy compiled `.vcs` files from `stdshaders\shaders\fxc` to `hl2rpm\shaders\fxc`.

## Installing the Mod

1. Install **Source SDK Base 2013 Multiplayer** (AppID `243750`, TF2 64-bit branch), Half-Life 2, Episode One, and Episode Two on Steam.
2. Ensure **Mapbase** folders (`mapbase_shared`, `mapbase_hl2`, `mapbase_episodic`) are present in `steamapps\sourcemods\`.
3. Download `hl2rpm-vX.Y.zip` from [Releases](../../releases), extract the `hl2rpm` folder into `steamapps\sourcemods\`, and restart Steam.

Map sources (`.vmf`) and Hammer++ FGDs are provided in `hl2rpm-mapsrc-vX.Y.zip` and `hl2rpm-fgds-vX.Y.zip`.

## Key Console Variables

| ConVar | Purpose |
|---|---|
| `r_deferred` `0 / 1` | Renderer mode: Forward / Deferred (requires restart) |
| `r_csm_quality` `0..5` | Cascaded sun shadow quality |
| `r_csm_pcss` | Soft sun shadow penumbras |
| `r_csm_sun_snap_deg` | Sun angle quantization step to prevent shadow crawling |
| `r_deferred_aa` `0 / 1` | Anti-aliasing: Off / Fused FXAA |
| `r_deferred_ssao`, `r_deferred_skyvis` | SSAO and sky visibility |
| `r_deferred_contact_shadows` | Screen-space contact shadows |
| `r_deferred_water_views` | Planar water reflections and refraction |
| `r_weather_fog_aerial` | Atmospheric aerial perspective haze |
| `r_hl2rpm_post`, `r_hl2rpm_bloom`, `r_hl2rpm_dof`, `r_hl2rpm_flare` | Post-processing pipeline |
| `r_hl2rpm_renderscale` | Internal render resolution scale (`0.5–1.0`) |
| `cl_rpm_mainmenu` `0 / 1` | Custom `RELOCλTION` main/pause menu (`-stockmenu` disables) |
| `cl_rpm_fps` `0 / 1` | Top-right FPS & frame-time overlay |
| `sv_weather <name> [sec]`, `sv_weather_auto`, `sv_weather_list` | Dynamic weather controls |
| `r_deferred_timecycle_editor` | Toggle F1 time-of-day & weather editor |

Launch with `-nodeferred` to force the stock Mapbase Forward renderer.

## Credits

- **Valve** — Source SDK 2013
- **[Mapbase](https://github.com/mapbase-source/source-sdk-2013)** — Mod foundation
- **Biohazard90** — Alien Swarm Deferred renderer foundation
- **Sébastien Hillaire** — Production-ready sky & atmosphere LUT model
- **Timothy Lottes** — FXAA 3.11

Source SDK code is licensed under the Source 1 SDK License; Half-Life 2 assets belong to Valve Corporation.
