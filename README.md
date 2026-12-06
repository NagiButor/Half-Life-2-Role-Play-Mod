# Relocation: City 27

A singleplayer Half-Life 2 RPG modification built on **Source SDK 2025 (TF2 Branch / Source SDK Base 2013 Multiplayer, x64, AppID `243750`)** + **Mapbase v8.0** (`episodic`, 64-bit `hl2_win64.exe`). This repository contains the 64-bit game DLL and shader source code (`sdk-2025-x64/src`), along with Hammer++ FGDs, localization, authoring tools, and documentation.

> The legacy 32-bit Source SDK 2013 Singleplayer snapshot is preserved at tag [`pre-tf2-x64-win32`](../../tree/pre-tf2-x64-win32).  
> Compiled binaries (`bin/x64/client.dll`, `server.dll`, `game_shader_dx9.dll`), maps, materials, models, and audio assets are distributed as pre-built archives in [Releases](../../releases).  
> **Showcase video:** [Watch the demonstration on YouTube](https://www.youtube.com/watch?v=pT3lXgiAWKI)

## Screenshots

<p align="center">
  <img src="hl2rpm_extras/art/readme/main_menu.jpg" width="49%" alt="RELOCλTION: City 27 — Archival Seven Hour War Broadcast Main Menu">
  <img src="hl2rpm_extras/art/readme/pause_menu.jpg" width="49%" alt="Portal 2-style Desaturated Blurred In-Game Pause Menu">
  <img src="hl2rpm_extras/art/readme/rain_wet.jpg" width="49%" alt="Dynamic rain, wet cobblestones, and mirror-sharp 2-tier SSR puddles">
  <img src="hl2rpm_extras/art/readme/lightning_hdr.jpg" width="49%" alt="3-layer HDR branching lightning bolt against storm clouds">
  <img src="hl2rpm_extras/art/readme/sunset_citadel.jpg" width="49%" alt="Volumetric golden sun shafts cutting across rooftops">
  <img src="hl2rpm_extras/art/readme/night_lights.jpg" width="49%" alt="Silvery volumetric moonlight shafts over buildings at night">
  <img src="hl2rpm_extras/art/readme/day_clouds.jpg" width="49%" alt="HL2-style Broken Overcast volumetric clouds and crepuscular rays">
  <img src="hl2rpm_extras/art/readme/overcast_coastal.jpg" width="49%" alt="HL2-style Coastal Haze overcast weather preset">
  <img src="hl2rpm_extras/art/readme/pbr_apc.jpg" width="49%" alt="Stock HL2 Combine APC with full metallic/roughness/normal PBR">
  <img src="hl2rpm_extras/art/readme/pbr_dynamic_light.jpg" width="49%" alt="Combine APC under dynamic deferred spotlight and night moonbeams">
  <img src="hl2rpm_extras/art/readme/pbr_jalopy.jpg" width="49%" alt="Stock HL2 EP2 Muscle Car V8 engine and Airboat PBR materials">
  <img src="hl2rpm_extras/art/readme/pbr_materials_lamp.jpg" width="49%" alt="Rough wood vs metallic Combine steel PBR response in one spotlight">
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

- **Cascaded Sun Shadows (CSM)** — 2–4 frustum-fitted cascades, 24-bit hardware depth, clean isotropic Gaussian HW PCF filtering (zero checkerboard/dither blocks), PCSS soft penumbras, smart sun-angle quantization to eliminate shadow crawling, and screen-space contact shadows.
- **Deferred Dynamic Lights** — rock-steady shadowed point and spot lights (scalar SAT frustum culling and deterministic sorting, zero flickering) with distance-based shadow budgets, point/NPC shadow caching, light bounce, and automatic conversion of classic `light` / `light_spot` entities and muzzle-flash / explosion dlights.
- **SSAO & Sky Visibility** — ambient occlusion and corner-safe sky/rain occlusion under roofs and overhangs (zero interior corner light leaks).
- **Water & Reflective Glass** — planar reflections and refraction, depth transparency, foam, caustics, flowmap water (Portal 2 shaders/textures), and `func_reflective_glass`.
- **Full PBR & Parallax Occlusion Mapping (POM)** — physically based Cook-Torrance GGX shading with dynamic prefiltered Sky IBL, automatic `_delit` / `_mrao` / DirectX `_normal` loading for 2,324+ converted stock Half-Life 2 / Episode 2 models and brush textures (characters, Combine units, APC, vehicles, weapons, props, masonry, wood, metal), plus automatic POM relief on masonry/tile/concrete surfaces.
- **Anti-Aliasing & Post-Processing** — single-pass fused FXAA + edge-protected ring-free CAS, AgX filmic tonemapping, render scaling (`r_hl2rpm_renderscale`), eye adaptation, bloom with lens dirt, sun flare, color grading, depth of field (aiming & dialogs), atmospheric aerial perspective, and soft particles.

### Dynamic Weather, Sky & Time of Day
- **Procedural Atmosphere** — Hillaire LUT sky model with dynamic sun, moon, stars, and full 24-hour day/night cycle.
- **Volumetric Clouds & Sun/Moon Light Shafts** — raymarched 3D clouds with temporal accumulation and ground cloud shadows, plus unified volumetric sunbeams and silvery night moonbeams across streets, rooftops, trees, and interiors.
- **19 Weather Presets** — from clear skies to thunderstorms, fog, drizzle, snow, ash, and 5 classic Half-Life 2-style overcast variants (`overcast_c17`, `overcast_heavy`, `overcast_amber`, `overcast_coastal`, `overcast_broken`) with smooth automatic transitions.
- **GPU Precipitation, Wetness & HDR Lightning** — rain, snow, and ash with roof-occlusion maps, impact splashes, wet porous surfaces, mirror-sharp 2-tier depth-pyramid SSR puddles, and 3-layer HDR branching lightning channels with 3-tier distance thunder.

### Developer & Debugging Tools
- **In-Game Graphics / Effects Options** — quality presets and granular toggles.
- **F1 Time & Weather Editor** with one-click **`Light editor`** launcher (`r_deferred_light_editor` — interactive spawn/select/translate/rotate/properties editor for deferred lights with Escape / close-button exit).
- **Automated Crash Debugger** — minidumps, logs, and `cdb` stack analysis (`hl2rpm/crashes`, `rpm_crash_*`).
- **Automated Playtest & Perf Tours** — scripted camera/weather sweeps with frame-time and GPU pass profiling (`r_hl2rpm_gpuprof 1`).

## Modding & Content Creation Guide

Want to build your own voiced NPCs, quests, items, 3D terminals, daily AI schedules, Deferred PBR materials, or dynamic weather maps on top of HL2RPM? Start with the **[HL2RPM Modding Guide](docs/README.md)**:

- **[Quickstart, Folder Layout & Localization](docs/README.md)** — 5-minute first NPC & quest, `custom/` addon structure, and hot-reload commands
- **[Dialogs, Voice Acting & Lip-Sync](docs/dialogs-and-voice.md)** — `scripts/dialogs/*.txt`, skill/stat checks, `trigger_dialog_start`, talk gestures, `.vcd` + RIFF `VDAT` lip-sync, Fish Audio & Combine radio FX
- **[Quests, Events, RPMLogic & Factions](docs/quests-events-and-factions.md)** — `quests.txt`, 7 objective types, 3D HUD markers, `events.txt`, full Conditions/Actions reference & `scripts/world/factions.txt`
- **[Items, 3D Inventory, Loot, Trade & Lockpicking](docs/items-loot-trade-and-lockpicking.md)** — `items.txt`, readable notes, 8 wearable armor suits, `lootlists.txt`, containers, theft, NPC traders, lockpicking & Weapon Law
- **[Character Sheet, SPECIAL, Skills, Perks & Vitals](docs/character-and-rpg-rules.md)** — `rpg.txt` rules/perks/traits, `newgame.txt`, exact RPG formulas & suitless ECG Vitals HUD
- **[3D Terminals, World Layer, NPC Schedules & 64-Bit Saves](docs/terminals-world-and-npcs.md)** — `terminals.txt`, mapless World Layer (`scripts/world/<map>.txt`), Location Discovery, `rpm_spawner`, 11 AI routine packages, usable seats & level transitions
- **[Deferred PBR, POM Relief & Dynamic Lighting](docs/deferred-pbr-and-lighting.md)** — PBR/POM `.vmt` parameters, automatic `_delit`/`_mrao`/`_normal`, `pbr_convert.py`, `light_deferred` & in-game Light Editor
- **[Dynamic Weather, Volumetric Sky & 24h Timecycle](docs/weather-sky-and-timecycle.md)** — All 19 weather presets, `env_weather`/`env_timecycle`, F1 editor, SSR puddles, HDR lightning & photo tour scripts
- **[HL2RPM Creation Kit & Hammer++ Workflow](docs/creation-kit.md)** — Visual 3D map/dialog/RPG editor (`dialog_editor`), Hammer++ FGD load order & crash debugging

## Repository Structure

| Path | Contents |
|---|---|
| `docs/` | Full modding & content creation guides for every HL2RPM system |
| `game/client`, `game/server`, `game/shared` | Gameplay code (`client.dll` / `server.dll`) |
| `game/client/deferred`, `game/client/weather` | Client-side deferred renderer and weather system |
| `game/shared/weather` | Weather presets and `env_weather` |
| `materialsystem/stdshaders` | HLSL shaders (`.fxc`), C++ wrappers, `game_shader_dx9.dll` |
| `game/ShaderCompile235` | Standalone shader compiler (no Perl or DirectX SDK required) |
| `hl2rpm_extras/` | FGD copies, crash tools, localization, and authoring tools |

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

1. Install **Source SDK Base 2013 Multiplayer** (AppID `243750`, keep on the default **64-bit TF2 branch** so `hl2_win64.exe` is present) and **Half-Life 2** (the 20th Anniversary build includes Episode One and Episode Two) on Steam.
2. From [Releases](../../releases), download and extract into `<Steam>\steamapps\sourcemods\`:
   - `hl2rpm-vX.Y.zip` → `sourcemods\hl2rpm\` *(required)*
   - `hl2rpm-mapbase-content-v7.2.zip` → `sourcemods\mapbase_*\` *(required if you don't already have Mapbase installed)*
   - `hl2rpm-pbr-pack-v0.7.zip` → merges into `sourcemods\hl2rpm\materials\pbr\` *(recommended — full 2,324-asset stock HL2/EP2 PBR texture pack)*
3. Double-click **`Play_Relocation_City27.bat`** inside `sourcemods\hl2rpm\` (checks all prerequisites, auto-fixes `gameinfo.txt` if Half-Life 2 is on a different Steam drive, and launches `hl2_win64.exe`), **or** restart Steam and launch **Relocation: City 27** from your Library.

For **Hammer++ (x64) mapping**, download the official **Source SDK Base 2013 Multiplayer** build from the [Hammer++ website](https://ficool2.github.io/HammerPlusPlus-Website/download.html), then download `hl2rpm-hammerpp-config-vX.Y.zip` (and `hl2rpm-mapsrc-vX.Y.zip`) from [Releases](../../releases) and run **`Install_HammerPP.bat`** for automatic 1-click path, FGD, and compile preset setup. Standalone FGDs are also provided in `hl2rpm-fgds-vX.Y.zip`.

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
- **[ficool2 (Hammer++)](https://ficool2.github.io/HammerPlusPlus-Website/)** — Level editor *(configs shipped separately; download Hammer++ binaries from the official website)*

Source SDK code is licensed under the Source 1 SDK License; Half-Life 2 assets belong to Valve Corporation.
