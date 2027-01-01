# Relocation: City 27

A single-player RPG mod for **Half-Life 2**.

At West Station, Judit asks you to hold her place in the housing queue while she goes to the telephones. The man behind her offers you six tokens to let him through. She’s already on her way back.

[![A passenger carriage and the works train flank the concourse beneath a sunlit iron roof.](docs/gallery/west-station.jpg)](docs/gallery.md)

**[Walk through City 27 in screenshots](docs/gallery.md)** · [Campaign source](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/tree/meridian/deferred/hl2rpm_extras/tools/relocation) · [Modding guide](docs/README.md) · [Releases](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/releases)

## Inside the opening district

<p>
<a href="docs/gallery/housing.jpg"><img src="docs/gallery/housing.jpg" alt="Judit and Viktor wait at the carved timber housing counter in the booking hall." width="49%"></a>
<a href="docs/gallery/rain.jpg"><img src="docs/gallery/rain.jpg" alt="The station clock and twin turrets from beneath the flyover in the rain." width="49%"></a><br>
<a href="docs/gallery/first-tram.jpg"><img src="docs/gallery/first-tram.jpg" alt="The red Canal 9 tram by a shuttered depot in the evening drizzle." width="49%"></a>
<a href="docs/gallery/weighbridge.jpg"><img src="docs/gallery/weighbridge.jpg" alt="A lamp over the weighbridge illuminates the brick vault after dark." width="49%"></a>
</p>

The current development build connects West Station, the square, Canal Nine and the gasworks. You can catch a shift train, slip into Records through the inspection trench or decide who gets the chemist’s last field case. The opening route spans ten maps, including interiors. The wider city and countryside are still in development.

These screenshots come from [`meridian/deferred`](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/tree/meridian/deferred). The [published builds](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/releases) predate this campaign preview. Maps and assets require a separate content build.

## Project overview

Relocation runs on **Source SDK Base 2013 Multiplayer** (TF2 branch, x64, AppID `243750`) with **Mapbase v8.0**. This repository contains the game and shader sources, Hammer++ entity definitions, localization and authoring tools.

### Menus and loading

The development build uses the Relocation title screen, in-game pause view and a single orange lambda in the lower right during loading. Continue, Save and Load use the same x64 save system as level transitions.

### 64-Bit TF2 Branch Architecture & Custom Save System
- **Native 64-Bit Engine Runtime (`hl2_win64.exe`, AppID `243750`)** — ported from 32-bit Source SDK 2013 SP to Source SDK 2025 TF2 Branch x64 (`VMaterialSystem082`, `ServerGameDLL012`, `VClient017`, `_SQ64` VScript, 64-bit `shaderapidx9` PS constant expansion `32 -> 224`, 64-bit deferred occlusion/worldlist hooks, and runtime fix for Valve's x64 `studiorender.dll` SWSKIN 4-vertex stride bug).
- **Custom 64-Bit Save & Level-Transition System (`hl2rpm_save_system`)** — full container-based saves (`SAVE/*.rpmsav` + per-level `SAVE/_session/*.rpmhl1`) replacing the broken MP-base save stream: recursive 64-bit `datamap_t` serialization, direct VPhysics / ragdoll / vehicle / constraint capture, two-way `trigger_changelevel` with `info_landmark`, persistent decals (`'RPMDecals'`), persistent spent shell casings (`*.rpmshells`), RPG/quest/inventory/dialog/weather/schedule continuity, and clean 3D `.tga` save thumbnails.

### RPG Systems & Creation Kit
- **Branching NPC Dialogs** — text-driven `scripts/dialogs/*.txt` with skill checks, USE / trigger activation, voice lines, and lip-sync.
- **Quests, Reputation & Factions** — quest state changes triggered directly from dialog options, conditional choices, and HUD objective markers.
- **Inventory, Trading, Terminals & Looting** — item management with 3D preview cards, corpse looting, `func_loot_container`, lockpicking, and hackable terminals.
- **World Layer & NPC Schedules** — daily AI behavior packages, map-to-map continuity for time of day, weather, inventory, and quests.
- **HL2RPM Creation Kit** (`hl2rpm_extras/tools/dialog_editor`) — external Python / PySide6 / OpenGL editor for dialogs, quests, items, factions, voice generation, and world placement.

### Meridian renderer

Meridian is the development branch’s deferred renderer for Source. It builds on the Mapbase light pre-pass and Biohazard90’s work for Alien Swarm.

- Sunlight uses cascaded shadow maps. Local lights have a separate shadow budget. Baked lighting can supply indirect light indoors.
- Materials can use normal, roughness, metalness and occlusion maps. The result depends on the material and the reflection probes available in the map.
- Temporal anti-aliasing and upsampling use motion and depth history. FXAA and SMAA are available for comparison. Render scale changes the resolution of the 3D view independently of the HUD.
- The sky, cloud cover and sun angle change over the day. Weather presets control rain, snow, fog and surface wetness. Roof visibility affects where precipitation reaches the ground.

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

The projects' default PostBuild events copy individual DLLs and symbols into the configured Steam folder. **For a campaign build**, use `/p:PostBuildEventUseInBuild=false` and point `OutDir` at a separate staging folder on all three calls. This keeps the installed game playable while the new binaries and content are being checked.

Follow the [campaign build and Steam handoff](hl2rpm_extras/tools/relocation/README.md#local-campaign-preview) for the maps, lighting, item models, scripts, scenes and voice files. After promoting the tested package, start Relocation from the Steam Library, choose New Game and verify the loaded modules and West Station against the release manifest.

Shaders are compiled individually using `ShaderCompile235`:

```powershell
cd materialsystem\stdshaders
..\..\game\ShaderCompile235\bin\ShaderCompile.exe -ver 30 -shaderpath . lightingpass_global_ps30.fxc
python check_shader_combos.py ".\shaders\fxc"
```

Check the last line for mismatches before installing shaders. Use the same source revision for both the shader DLL and the compiled `.vcs` files. Copy the shader files from `stdshaders\shaders\fxc` to `hl2rpm\shaders\fxc`.

## Installing a published release

These instructions apply to the older public archives. For the campaign shown in the [gallery](docs/gallery.md), see the [development tree](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/tree/meridian/deferred/hl2rpm_extras/tools/relocation).

1. Install **Source SDK Base 2013 Multiplayer** (AppID `243750`, keep on the default **64-bit TF2 branch** so `hl2_win64.exe` is present) and **Half-Life 2** (the 20th Anniversary build includes Episode One and Episode Two) on Steam.
2. From [Releases](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/releases), download and extract into `<Steam>\steamapps\sourcemods\`:
   - `hl2rpm-vX.Y.zip` → `sourcemods\hl2rpm\` *(required)*
   - `hl2rpm-mapbase-content-v7.2.zip` → `sourcemods\mapbase_*\` *(required if you don't already have Mapbase installed)*
   - `hl2rpm-pbr-pack-v0.7.zip` → merges into `sourcemods\hl2rpm\materials\pbr\` *(recommended — full 2,324-asset stock HL2/EP2 PBR texture pack)*
3. Double-click **`Play_Relocation_City27.bat`** inside `sourcemods\hl2rpm\` (checks all prerequisites, auto-fixes `gameinfo.txt` if Half-Life 2 is on a different Steam drive, and launches `hl2_win64.exe`), **or** restart Steam and launch **Relocation: City 27** from your Library.

For **Hammer++ (x64) mapping**, download the official **Source SDK Base 2013 Multiplayer** build from the [Hammer++ website](https://ficool2.github.io/HammerPlusPlus-Website/download.html), then download `hl2rpm-hammerpp-config-vX.Y.zip` (and `hl2rpm-mapsrc-vX.Y.zip`) from [Releases](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/releases) and run **`Install_HammerPP.bat`** for automatic 1-click path, FGD, and compile preset setup. Standalone FGDs are also provided in `hl2rpm-fgds-vX.Y.zip`.

## Key console variables

| ConVar | Purpose |
|---|---|
| `r_deferred` `0 / 1` | Renderer mode: Forward / Deferred (requires restart) |
| `r_csm_quality` `0..5` | Cascaded sun shadow quality |
| `r_csm_pcss` | Soft sun shadow penumbras |
| `r_csm_sun_snap_deg` | Sun angle quantization step to prevent shadow crawling |
| `r_deferred_aa` | In `meridian/deferred`, 0 disables AA, 1 selects FXAA, 2 SMAA 1x, 3 TAA and 4 compact TAA. Older builds offer only 0 and 1. |
| `r_deferred_taau` | Use temporal upsampling with a reduced render scale and temporal AA in the development build. |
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
