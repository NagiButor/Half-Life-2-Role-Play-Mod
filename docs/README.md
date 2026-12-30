# HL2RPM Modding & Content Creation Guide

Relocation uses Source SDK Base 2013 Multiplayer on the x64 TF2 branch with Mapbase. The examples here cover the files behind the characters, quests and environments in the [City 27 gallery](gallery.md).

[![A Civil Protection officer watches the exit below the departures board.](gallery/control.jpg)](gallery.md)

For an NPC who changes their mind during a conversation, start with [dialogs](dialogs-and-voice.md), then connect the choices to [world events](quests-events-and-factions.md). To build the space around them, see [Hammer++ and the Creation Kit](creation-kit.md).

---

## Documentation Index

| Guide | What You Can Build |
|---|---|
| **[Dialogs, Voice & Lip-Sync](dialogs-and-voice.md)** | Branching NPC dialogs, skill/stat checks, triggers, talk gestures, `.vcd` + RIFF `VDAT` lip-sync, Fish Audio TTS & Combine radio EQ/clicks |
| **[Quests, Events, Logic & Factions](quests-events-and-factions.md)** | Multi-stage quests, 7 objective types, 3D HUD markers, reactive world events, full `RPMLogic` conditions/actions reference, factions & reputation |
| **[Items, Inventory, Loot, Trade & Lockpicking](items-loot-trade-and-lockpicking.md)** | Custom items, readable notes, 8 wearable armor suits, 3D preview cards, loot containers & loot lists, theft, NPC traders, Fallout-style lockpicking & weapon law |
| **[Character Sheet, SPECIAL, Skills, Perks & Vitals](character-and-rpg-rules.md)** | Custom SPECIAL rules, 12 skills, perks & traits, XP/damage/barter formulas, `newgame.txt`, and suitless ECG vitals HUD |
| **[3D Terminals, World Layer, NPC Schedules & Saves](terminals-world-and-npcs.md)** | Interactive 3D Fallout-style terminals, mapless World Layer (`scripts/world/<map>.txt`), Location Discovery zones, spawners, daily NPC AI routines, seats & 64-bit level transitions |
| **[Deferred PBR, POM Relief & Dynamic Lighting](deferred-pbr-and-lighting.md)** | PBR & POM `.vmt` parameters, automatic `_delit`/`_mrao`/`_normal` discovery, `pbr_convert.py`, `light_deferred`, stock light conversion & in-game Light Editor |
| **[Weather, Volumetric Sky & 24h Timecycle](weather-sky-and-timecycle.md)** | All 19 weather presets, `env_weather` & `env_timecycle`, F1 Weather Editor, SSR puddles, HDR lightning & automated tour scripts |
| **[HL2RPM Creation Kit & Hammer++ Workflow](creation-kit.md)** | Visual 3D map/dialog/RPG editor (`dialog_editor`), Hammer++ FGD setup, compiling maps, live reload (`F8`) & crash debugging |

---

## Two Ways to Author Content

1. **Visual Editor (Recommended for RPG content): [HL2RPM Creation Kit](creation-kit.md)**  
   A full PySide6 + OpenGL desktop tool (`hl2rpm_extras/tools/dialog_editor`) with a 3D map viewport (BSP & live VMF), node-based dialog graph, quest/item/terminal/faction/schedule inspectors, automated English/Russian lip-sync `.vcd` generation, and one-click live reload into the running game.
2. **Hand-Editing Text Scripts (KeyValues)**  
   Every script file uses standard Source KeyValues (`.txt`) and most hot-reload at runtime (either automatically on file save or via `dialog_reload`, `rpm_world_reload`, `rpm_items_reload`, `r_deferred_pbr_reload`).

> **Important:** If you use the Creation Kit, it owns all exported files marked with `// HL2RPM Creation Kit: generated` and overwrites them on save (`Ctrl+S`). Either author inside the Creation Kit (importing existing files first) or author purely by hand in your own addon folder.

---

## Mod Folder & Search Path Layout

Place your content inside `<Steam>\steamapps\sourcemods\hl2rpm\` — or cleanly isolated inside **`hl2rpm/custom/<your_addon>/`** (highest load priority in `gameinfo.txt`):

```text
hl2rpm/ (or hl2rpm/custom/my_campaign/)
├── maps/
│   ├── my_map.bsp                       # Map filename MUST be <= 31 chars!
│   └── graphs/my_map.ain                # Auto-built AI nodegraph
├── materials/
│   ├── pbr/<rel>_delit.vtf              # Auto-discovered PBR delit albedo
│   ├── pbr/<rel>_mrao.vtf               # Auto-discovered linear R=AO G=Rough B=Metal
│   └── pbr/<rel>_normal.vtf             # Auto-discovered DirectX normal map
├── scenes/dialogs/<npc>/<lang>/<id>.vcd # Lip-sync choreography scenes
├── sound/dialogs/<npc>/<lang>/<id>.wav  # 44.1 kHz 16-bit mono PCM + RIFF VDAT
└── scripts/
    ├── dialogs/<npc_targetname>.txt     # Branching NPC dialogs
    ├── npcs/<npc_targetname>.txt        # NPC actor defs, AI schedules, vendors, barks
    ├── world/
    │   ├── <mapname>.txt                # World Layer refs (NPCs, zones, terminals, etc.)
    │   ├── <mapname>_nav.txt            # Optional open-world nav points
    │   └── factions.txt                 # Faction names & disposition matrix
    ├── rpg/
    │   ├── quests.txt                   # Quests, stages, objectives & rewards
    │   ├── items.txt                    # Custom items, notes, keys, suits & weapons
    │   ├── lootlists.txt                # Randomized leveled loot tables
    │   ├── terminals.txt                # 3D in-world terminal menus & hacking
    │   ├── events.txt                   # Reactive world triggers & rules
    │   ├── globals.txt                  # Initial world flags & integer variables
    │   ├── rpg.txt                      # SPECIAL, skills, perks, traits & RPG rules
    │   ├── newgame.txt                  # New-game starting map, spawn & actions
    │   ├── barks.txt                    # Shared NPC bark sets
    │   └── music.txt                    # Zone & override music tracks
    ├── hl2rpm_pbr.txt                   # Material-name PBR override rules
    ├── hl2rpm_relief.txt                # Auto-POM invert/keep/none rules
    ├── hl2rpm_anim_seats.txt            # Furniture/seat animation metrics
    ├── inventory_weights.txt            # Fallback item weight table (kg)
    └── soundscapes_hl2rpm.txt           # Custom map/zone soundscapes
```

---

## Localization Rules

HL2RPM stores **all languages inside the same KeyValues file** using a `_<language>` suffix on text, sound, and choreo keys:

```vdf
"display_name"          "Sector 27 Guard"
"display_name_russian"  "Охранник Сектора 27"
"line"                  "Papers, citizen."
"line_russian"          "Документы, гражданин."
```

Active language resolution order:
1. `dialog_language` ConVar (e.g. `dialog_language english` or `dialog_language russian`)
2. `cl_rpm_language` ConVar (`1` = Russian, `2` = English)
3. `cl_language` ConVar
4. Steam client language
5. Fallback: `english`

> **Dialog Audio Gotcha:** In `scripts/dialogs/*.txt`, if a localized key exists (even empty, e.g. `"sound_russian" ""`), it overrides the base key so a text-only translation does not accidentally play English audio.

---

## 5-Minute Quickstart: Your First Voiced NPC & Quest

1. **Create a dialog** at `hl2rpm/custom/my_mod/scripts/dialogs/my_guard.txt`:
   ```vdf
   "Dialog"
   {
       "entity" "my_guard"
       "display_name" "Checkpoint Guard"
       "start_node" "0"
       "auto_face_npc" "1"
       "nodes"
       {
           "0"
           {
               "line" "Hold it. Bring me a health kit and I will unlock the gate."
               "options"
               {
                   "0"
                   {
                       "text" "I'll find one."
                       "grant_quest" "q_medkit"
                       "close" "1"
                   }
                   "1"
                   {
                       "text" "Here is your health kit."
                       "conditions"
                       {
                           "c1" { "type" "quest_state" "quest" "q_medkit" "value" "active" }
                           "c2" { "type" "item" "item" "item_healthkit" "value" "1" }
                       }
                       "complete_quest" "q_medkit"
                       "actions"
                       {
                           "a1" { "type" "take" "item" "item_healthkit" "count" "1" }
                           "a2" { "type" "door" "target" "gate_door" "op" "open" }
                       }
                       "after_line" "Good work. Gate is open."
                   }
                   "2" { "text" "Never mind." "close" "1" }
               }
           }
       }
   }
   ```
2. **Create the quest** at `hl2rpm/custom/my_mod/scripts/rpg/quests.txt`:
   ```vdf
   "Quests"
   {
       "q_medkit"
       {
           "title" "Medical Favor"
           "desc" "Bring a health kit to the Checkpoint Guard."
           "xp" "50"
           "rewards" { "rpm_credits" "40" }
           "stages"
           {
               "0"
               {
                   "final" "0"
                   "objectives"
                   {
                       "get_kit" { "type" "collect" "item" "item_healthkit" "count" "1" "text" "Find a Health Kit" }
                   }
               }
               "1"
               {
                   "objectives"
                   {
                       "return" { "type" "custom" "target" "my_guard" "text" "Return to the Checkpoint Guard" }
                   }
               }
           }
       }
   }
   ```
3. **Place the NPC** in Hammer (`npc_citizen` or `npc_metropolice` with `targetname = my_guard`) or in `scripts/world/<your_map>.txt` (`"type" "npc"`).
4. **Test live in-game:** Load your map, press **`E`** on `my_guard` (or run `dialog_force my_guard`), edit the `.txt`, and run **`dialog_reload`** without restarting the game.

---

## Essential Modder Console Commands

| Command | Purpose |
|---|---|
| `dialog_reload` | Hot-reload all dialogs and `quests.txt` |
| `dialog_force <targetname>` | Open an NPC's dialog from anywhere |
| `rpm_world_reload 1` | Reload `scripts/world/<map>.txt` and respawn world refs |
| `rpm_items_reload` | Hot-reload `scripts/rpg/items.txt` |
| `rpm_give <item_id> [count]` | Give any HL2 or custom RPG item (`sv_cheats 1`) |
| `quest_grant <quest_id>` | Start a quest immediately (`sv_cheats 1`) |
| `rpm_rep <faction_id> <delta>` | Adjust faction reputation (`sv_cheats 1`) |
| `rpm_skill <skill_or_stat> <val>` | Set SPECIAL stat base or skill total (`sv_cheats 1`) |
| `sv_weather <preset> [sec]` | Switch among all 19 weather presets |
| `sv_timecycle_set_time <0..24>` | Jump to any hour of the day |
| `r_deferred_timecycle_editor` | Toggle the `F1` Time & Weather Editor |
| `r_deferred_light_editor` | Toggle the interactive Deferred Light Editor |
| `r_deferred_pbr_reload` | Reload `hl2rpm_pbr.txt` and refresh materials |
| `rpm_state_dump` | Inspect all flags, vars, quest stages, and faction rep |
