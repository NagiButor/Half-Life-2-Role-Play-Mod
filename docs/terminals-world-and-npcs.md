# 3D Terminals, World Layer, NPC Schedules, Seats & 64-Bit Saves

This guide covers interactive 3D in-world terminals (`scripts/rpg/terminals.txt`), placing content without recompiling maps via the **World Layer (`scripts/world/<map>.txt`)**, Location Discovery zones, dynamic NPC spawners (`rpm_spawner`), daily NPC AI schedules (`scripts/npcs/*.txt`), usable furniture seats, and the **64-bit Save & Level-Transition System**.

---

## 1. Interactive 3D In-World Terminals (`scripts/rpg/terminals.txt`)

Pressing **`E`** on an `rpm_terminal` smoothly zooms the camera straight into the physical monitor screen — rendering crisp Fallout 4–style text logs, nested submenus, world commands, and a full word-guessing hacking minigame right on the 3D screen surface (`hl2rpm_terminal.cpp`, `hl2rpm_terminal_ui.cpp`).

### Built-In Supported Monitor Models
These 4 models have pre-calibrated bezel & screen geometry automatically:
1. `models/props_lab/monitor01a.mdl` — default for `"style" "pc"` (green CRT)
2. `models/props_combine/combine_intmonitor001.mdl` — default for `"style" "combine"` (teal Overwatch console)
3. `models/props_combine/combine_smallmonitor001.mdl` (`combine`)
4. `models/props_combine/combine_interface001.mdl` (`combine`)

Any other prop model works too — override its screen surface on the entity with `"screen_pos" "x y z"`, `"screen_ang" "pitch yaw 0"`, and `"screen_size" "width height"`.

### Terminal Definition Schema (`scripts/rpg/terminals.txt`, hot-reloads every ~1 s)

```vdf
"Terminals"
{
    "sc_overwatch_term"
    {
        "style"         "combine"          // "pc" (green CRT) or "combine" (teal console)
        "title"         "OVERWATCH SECTOR 27"
        "title_russian" "СЕКТОР 27 НАДЗОРА"
        "header"        "CITY 27 — CHECKPOINT TERMINAL 04\nRELOCATION ENGINE x64 DIAGNOSTICS"
        "lock_level"    "35"               // 0 = open, 1..100 = hacking word-game difficulty
        "lock_skill"    "science"          // skill checked for hacking (default "science")
        "password_item" "note_caretaker"   // optional item ID that bypasses hacking immediately
        "entries"
        {
            "1"
            {
                "title" "Sector 27 Status Log"
                "text"  "UNIT: OVERWATCH ELITE 27-01 — ACTIVE\nAPC ARMORED UNIT — STANDBY\nRELOCATION PROTOCOL — ACTIVE"
                // Optional actions on a text log run ONCE on first read:
                "actions" { "a1" { "type" "flag" "name" "read_sector27_log" "value" "1" } }
            }
            "2"
            {
                "title" "Security Submenu"
                "entries"
                {
                    "1"
                    {
                        "title"   "Disable Sector Turrets"
                        "result"  "> Turrets set to standby."
                        "once"    "1"
                        "actions" { "a1" { "type" "turret" "op" "off" } }
                    }
                    "2"
                    {
                        "title"   "Deactivate Forcefield"
                        "result"  "> Barrier field offline."
                        "once"    "1"
                        "actions" { "a1" { "type" "field" "target" "gate_field" "op" "off" } }
                    }
                }
            }
            "3"
            {
                "title"  "Unlock Supply Locker"
                "result" "> Magnetic latch disengaged."
                "once"   "1"
                "conditions" { "c1" { "type" "flag" "name" "read_sector27_log" "value" "1" } }
                "actions"
                {
                    "a1" { "type" "door" "target" "sc_locker" "op" "unlock" }
                }
            }
        }
    }
}
```

### Placing Terminals & Hacking Rules
- **Hammer (`rpm_terminal` in `hl2rpm.fgd`):** Set `model`, `terminal` (ID in `terminals.txt`), optional `style`, `lock_level` (`-1` = from definition), and outputs `OnUsed`, `OnHacked`, `OnLockout`.
- **World Layer:** `"type" "terminal"` with `"terminal" "<id>"`, `"model"`, `"origin"`, `"angles"`, `"name"`.
- **Hacking:** Requires `lock_skill >= Max(0, lock_level - 25)`. Bracket pairs `() [] {} <>` strip dud words or replenish attempts (`3..5` tries depending on skill). Successful hack awards `xp_hack + lock_level / 10` XP.
- **Test Commands:** `rpm_terminal_use [name]`, `rpm_terminal_reset`, `rpm_terminal_key <up|down|enter|back|leave|win|fail>` (cheat).

---

## 2. World Layer (`scripts/world/<mapname>.txt`) & Location Discovery

The World Layer lets you place NPCs, terminals, loot containers, items, zones, patrol paths, soundscapes, props, spawners, and brushless map transitions **without recompiling the `.bsp`**. Entities spawn once on a fresh map load and persist cleanly through saves.

Any ref (except `path`, `transition`, `zone`) may include a **`"conditions" { ... }`** block (`RPMLogic`) — the engine polls every `0.5 s` to dynamically spawn/despawn entities as quests or world flags change.

### All 12 Supported Ref Types

```vdf
"World"
{
    "map" "rpm_showcase"
    "refs"
    {
        // 1. NPC (loaded from scripts/npcs/<npc>.txt)
        "1" { "type" "npc" "npc" "ck_guard" "origin" "336 -40 14" "angles" "0 180 0" }

        // 2. Furniture / Activity Marker (also usable by player as a Seat!)
        "2" { "type" "marker" "name" "chair_guard" "kind" "sit" "seat_h" "17" "origin" "260 40 12" "angles" "0 90 0" "owner" "ck_guard" }

        // 3. Zone (Location Discovery toast + XP, music, dynamic day/night/rain soundscapes)
        "3"
        {
            "type"                 "zone"
            "name"                 "z_sc_checkpoint"
            "origin"               "360 0 12"
            "angles"               "0 0 0"
            "size"                 "360 520 240"
            "display_name"         "Overwatch Sector 27 Checkpoint"
            "display_name_russian" "КПП Сектора 27 Надзора"
            "discover_xp"          "25"
            "music"                "city27_ambient"
            "soundscape"           "hl2rpm.plaza_day"
            "soundscape_night"     "hl2rpm.plaza_night"
            "soundscape_rain"      "hl2rpm.plaza_rain"
        }

        // 4. Patrol Path (data-only waypoints for NPC "patrol" packages)
        "4"
        {
            "type" "path"
            "name" "patrol_plaza"
            "points"
            {
                "0" { "origin" "100 -100 12" "wait" "4" "yaw" "90" }
                "1" { "origin" "100 200 12"  "wait" "6" "yaw" "180" "anim" "ACT_BUSY_LEAN_BACK" }
            }
        }

        // 5. Loot Container (spawns prop_loot_container)
        "5"
        {
            "type"                     "container"
            "name"                     "sc_locker"
            "origin"                   "478 -148 48"
            "angles"                   "0 180 0"
            "model"                    "models/props_c17/lockers001a.mdl"
            "loot_items"               "weapon_rpm_beretta;item_ammo_pistol:36;list:ck_junk"
            "loot_displayname"         "Overwatch Supply Locker"
            "loot_displayname_russian" "Шкафчик снабжения Надзора"
            "keyvalues"                { "lock_level" "25" "owner" "overwatch" }
        }

        // 6. Prop (prop_dynamic_override, or prop_physics_override when "physics" "1")
        "6" { "type" "prop" "origin" "-350 275 28" "angles" "0 14 0" "model" "models/props_junk/wood_crate001a.mdl" "physics" "0" }

        // 7. Item (real HL2 class OR custom item ID -> auto-spawns item_rpm)
        "7" { "type" "item" "origin" "260 120 18" "angles" "0 30 0" "classname" "note_caretaker" "count" "1" }

        // 8. 3D Terminal (spawns rpm_terminal)
        "8" { "type" "terminal" "name" "sc_overwatch_term" "origin" "478 128 50" "angles" "0 180 0" "model" "models/props_combine/combine_intmonitor001.mdl" "terminal" "sc_overwatch_term" }

        // 9. Spawner (spawns rpm_spawner)
        "9" { "type" "spawner" "name" "sp_zombies" "origin" "-400 -400 12" "keyvalues" { "npcs" "npc_zombie:3;npc_fastzombie:1" "count_min" "1" "count_max" "2" "from_hour" "22" "to_hour" "5" } }

        // 10. Sound (spawns ambient_generic)
        "10" { "type" "sound" "origin" "0 0 120" "sound" "ambient/wind/wind_rooftop1.wav" "volume" "0.6" "radius" "1250" }

        // 11. Brushless Level Transition (paired with matching transition on target_map)
        "11" { "type" "transition" "name" "to_canal" "target_map" "city27_canal" "target" "from_plaza" "origin" "-600 0 8" "size" "64 128 96" "arrive" "-540 0 8" "arrive_yaw" "0" }

        // 12. Arbitrary Source Entity
        "12" { "type" "entity" "classname" "prop_door_rotating" "name" "gate_door" "origin" "0 480 54" "angles" "0 0 0" "keyvalues" { "model" "models/props_c17/door01_left.mdl" "rpm_lock_level" "40" } }
    }
}
```

### Dynamic NPC Spawner (`rpm_spawner`, `hl2rpm.fgd`)
Keeps `count_min..count_max` NPCs alive within `radius` (default `384`) while the player is within `activate_dist` (`2500`), spawning only out of player sight (`>= 400` u away). Supports time windows (`from_hour` / `to_hour`, wraps midnight), `respawn_hours` (`24`), `require_flag`, inputs `Enable` / `Disable`, and output `OnSpawnNPC`.

---

## 3. NPC Definitions & Daily AI Schedules (`scripts/npcs/<name>.txt`)

Supported NPC classes with `CAI_RPMRoutineBehavior`: `npc_citizen` (and companions), `npc_metropolice`, `npc_combine_s`, and zombies.

```vdf
"NPC"
{
    "targetname"      "ck_guard"
    "classname"       "npc_metropolice"
    "model"           "models/police.mdl"
    "display_name"    "Civil Protection Officer"
    "display_name_russian" "Офицер ГО"
    "weapon"          "weapon_smg1"
    "health"          "80"
    "essential"       "0"          // 1 = cannot drop below 1 HP
    "faction"         "overwatch"
    "squad"           "sector27_sq"
    "player_relation" "neutral"    // friend | neutral | enemy | fear
    "aggression"      "1"          // 0=passive 1=enemies 2=non-friends 3=frenzied
    "confidence"      "3"          // 0=flee 1=<50% HP 2=<25% HP 3=brave
    "weapon_law"      "2"          // -1=default 0=off 1=civilian 2=warn+fire 3=fire
    "stock_speech"    "combat"     // all | combat | none
    "bark_sets"       "cp_common"  // ; -list from scripts/rpg/barks.txt
    "keyvalues"
    {
        "loot_items"       "weapon_pistol;item_ammo_pistol:18;rpm_credits:25"
        "loot_displayname" "CP Officer"
    }
    "packages"
    {
        "0"
        {
            "name"      "night_patrol"
            "type"      "patrol"
            "path"      "patrol_plaza"
            "path_mode" "loop"     // loop | pingpong | once
            "start"     "20"       // 20:00..06:00 (wraps midnight)
            "duration"  "10"
        }
        "1"
        {
            "name"      "day_guard"
            "type"      "guard"
            "location"  "self"
            "yaw"       "180"
            "start"     "6"
            "duration"  "14"
        }
    }
}
```

### All 11 Routine Package Types (First Matching Package Wins)

| `type` | Behavior | Key Fields |
|---|---|---|
| `guard` | Stands at position facing `yaw`, returns if displaced | `location`, `ref`/`point`, `yaw` |
| `patrol` | Walks waypoint sequence (`loop` / `pingpong` / `once`) | `path`, `path_mode`, `run` |
| `sandbox` | Alternates free activity markers (`sit;lean;eat;ground;work;idle`) & wandering | `markers`, `radius` (def `768`), `min_use`/`max_use` (`30..90` s) |
| `sleep` | Claims owned `"sleep"` marker first, else nearest within `radius` (`2048`) | `radius` |
| `eat` | Claims free `"eat"` marker (falls back to `"sit"`) | `radius` |
| `use_marker` | Uses a named marker (`ref`) or free marker matching `markers` | `ref` or `markers` |
| `wander` | Picks random ground spots within `radius` (`512`) | `radius`, `run` |
| `wait` / `travel` | Moves to `location` (`self`, `ref`, `point`, `player`, `current`) and plays optional `anim` | `location`, `ref`/`point`, `anim` |
| `follow` | Follows `target` (default `!player`), keeping distance `radius` (`128`) | `target`, `radius`, `run` |
| `talk` | Approaches player within `radius` (`1500`) to `90` u + LOS and opens dialog | `radius`, `once` (def `1`) |

Every package also accepts `"conditions" { ... }`, `"require_quest_state"`, and `"require_quest_stage"`.

---

## 4. Usable Player & NPC Seats (`hl2rpm_seat.cpp`)

Any World Layer `"marker"` with `"kind"` set to **`sit`**, **`eat`**, **`ground`**, **`sleep`**, or **`lean`** is automatically usable by **both NPCs and the player**:
- Looking at the furniture/marker and pressing **`E`** spawns `rpm_seat_actor` with the player's current suit/body model, plays the smooth actbusy entry/loop/exit animations (`scripts/hl2rpm_anim_seats.txt` defines pose metrics for `rpm_sit_chair`, `rpm_sit_couch`, `rpm_eat_chair`, `rpm_sit_ground`, `rpm_lean_wall`, `rpm_lie_ground`, `rpm_lie_bed`), and switches to a third-person seat camera (`cl_rpm_seat_cam_dist 90`).
- Press **`E`**, **Jump**, **Duck**, or movement keys to stand back up. Nearby prop names (`chair`, `couch`, `bench`, `bed`, `mattress`, `stool`, `table`, etc.) automatically name the interaction prompt.

### Open-World Navigation (`scripts/world/<map>_nav.txt`)
For large maps without hand-placed `info_node` grids, run `rpm_nav_generate [spacing=128] [max=4000]` in-game to generate `scripts/world/<map>_nav.txt` (plain `x y z` coordinates). On map load, HL2RPM injects those points directly into the AI nodegraph (up to `8192` nodes) and tracks CRC invalidation in `maps/graphs/<map>.rpmnav`.

---

## 5. 64-Bit Save System & Level Transitions (`hl2rpm_save_system.cpp`)

HL2RPM replaces Source's 64-bit multiplayer save/transition stubs with a full custom container format (`SAVE/<slot>.rpmsav` + `512×288` `.tga` thumbnail + `SAVE/_session/<map>.rpmhl1` visited-map snapshots).

### Rules for Mappers
1. **Map filenames MUST be ≤ 31 characters** (without `.bsp`), or save/load fails.
2. **Level transitions work in two ways:**
   - **Hammer brushes:** Place `trigger_changelevel` (`map`, `landmark`) + matching `info_landmark` with identical `targetname` on both maps. Optional `trigger_transition` brush named `<landmark>` defines the carry volume (if omitted, portable entities within **`384` u** of the landmark automatically carry across).
   - **World Layer (no recompile):** Place paired `"type" "transition"` refs on both maps (see Section 2). Player yaw snaps to `arrive_yaw` and an autosave triggers automatically after arrival.
3. **Always run `rpm_save_newgame_reset`** when testing a clean new playthrough so cached `SAVE/_session/*.rpmhl1` snapshots from previous sessions are cleared.

### Commands
`rpm_save [slot] [title]`, `rpm_load [slot]`, `rpm_save_list`, `rpm_save_delete <slot>`, `rpm_quicksave` (`F5`/`F6`), `rpm_quickload` (`F9`), `rpm_world_reload [1]`, `rpm_world_dump`, `rpm_ai_debug 1|2`, `rpm_seat_debug 1`.
