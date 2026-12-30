# Quests, Events, RPMLogic & Factions Guide

This guide covers multi-stage quests with 3D HUD objective markers (`scripts/rpg/quests.txt`), reactive world events (`scripts/rpg/events.txt`), global flags/variables (`scripts/rpg/globals.txt`), the complete **`RPMLogic` Conditions & Actions Reference**, and faction reputation (`scripts/world/factions.txt`).

---

## 1. Quest System (`scripts/rpg/quests.txt`)

Quests are loaded from **`scripts/rpg/quests.txt`** (root key `"Quests"`) whenever a map starts or `dialog_reload` runs.

### Quest Schema

```vdf
"Quests"
{
    "sc_sector_sweep"
    {
        "title" "Sector 27 Clearance"
        "title_russian" "Допуск Сектора 27"
        "desc" "Verify Sector 27 status on Terminal 04 and inspect the Overwatch Supply Locker."
        "desc_russian" "Проверьте статус Сектора 27 на терминале 04 и осмотрите шкафчик снабжения."
        "min_rep" "0"
        "xp" "100"
        "rewards"
        {
            "rpm_credits" "120"
            "item_healthkit" "1"
            "item_ammo_pistol" "36"
        }
        "on_complete"
        {
            "a1" { "type" "rep" "faction" "overwatch" "value" "20" }
            "a2" { "type" "flag" "name" "sector27_cleared" "value" "1" }
        }
        "on_fail"
        {
            "f1" { "type" "rep" "faction" "overwatch" "value" "-25" }
        }
        "fail_conditions"
        {
            "fc1" { "type" "alive" "target" "sc_combine_elite" "not" "1" }
        }
        "stages"
        {
            "0"
            {
                "title" "Check Terminal 04"
                "desc" "Access Overwatch Checkpoint Terminal 04."
                "next" "1"
                "objectives"
                {
                    "use_term"
                    {
                        "type" "use"
                        "target" "sc_overwatch_term"
                        "text" "Access Checkpoint Terminal 04"
                        "marker" "1"
                    }
                    "talk_marcus"
                    {
                        "type" "talk"
                        "target" "sc_citizen"
                        "text" "Ask Marcus about the checkpoint (Optional)"
                        "optional" "1"
                        "marker" "1"
                    }
                }
            }
            "1"
            {
                "title" "Report Back"
                "final" "1"
                "actions"
                {
                    "s1" { "type" "message" "text" "Terminal logged. Return to the Overwatch Elite." }
                }
                "objectives"
                {
                    "report"
                    {
                        "type" "talk"
                        "target" "sc_combine_elite"
                        "text" "Report to Overwatch Elite 27-01"
                        "marker" "1"
                    }
                }
            }
        }
    }
}
```

### Quest Keys Reference

| Level | Key | Type | Description |
|---|---|---|---|
| Quest | `title`, `desc` *(+ `_<lang>`)* | string | Journal title and description. |
| Quest | `xp` | int | RPG XP awarded on completion. |
| Quest | `rewards` | block | Map of `"<item_id_or_classname>" "<count>"` given on completion. |
| Quest | `on_complete`, `on_fail` | block | `RPMLogic` action blocks fired on completion or failure. |
| Quest | `fail_conditions` | block | `RPMLogic` condition block polled at 4 Hz; fails the quest if true. |
| Quest | `min_rep` | int | Legacy global reputation required for `GrantQuest`. |
| Stage | `title`, `desc` *(+ `_<lang>`)* | string | Stage-specific journal header/notes (falls back to quest title/desc). |
| Stage | `actions` | block | `RPMLogic` actions executed upon entering this stage. |
| Stage | `next` | int | Stage ID to advance to once all non-optional objectives finish (default `stage + 1`). |
| Stage | `final` | `0`/`1` | If `1` (or `next` exceeds stage count), finishing all non-optional objectives completes the quest. |

### All 7 Objective Types (`"objectives" { "<obj_id>" { ... } }`)

| `type` | Required Keys | How It Completes |
|---|---|---|
| `"kill"` | `target`, optional `count` (def `1`) | Matches `entity_killed` against `targetname` or `classname` (`;` and `*` wildcards supported). |
| `"collect"` | `item`, optional `count` (def `1`) | Polled at 4 Hz against `InventorySystem::CountItem(player, item)`. |
| `"talk"` | `target` | Completes when the player opens dialog with matching NPC `targetname`. |
| `"use"` | `target` | Completes when the player presses `E` on a matching container, terminal, door, or entity. |
| `"go"` | `target`, optional `radius` (def `128`) | Polled at 4 Hz: completes inside a World Layer zone named `target`, or within `radius` of an entity named `target`. |
| `"cond"` | `conditions` block | Polled at 4 Hz; completes when `RPMLogic::Check` evaluates true. |
| `"custom"` | *(default)* | Completed explicitly by an `RPMLogic` action `{ "type" "objective" "quest" "..." "obj" "..." }`. |

Common objective flags: `id` (defaults to subkey name), `text` *(+ `_<lang>`)*, `optional` (`0`/`1`), `marker` (`1` by default).

### How 3D HUD Objective Markers Work
Objectives do **not** take raw `"pos"` coordinates. Whenever `"marker" "1"` is active on an incomplete objective of the currently tracked quest, the server resolves `target` dynamically every `0.5 s`:
- For `type "kill"`: nearest living NPC matching `target`.
- For all other types: World Layer zone center first, then entity `WorldSpaceCenter()`.
- The client HUD (`HudRPMMarkers`, toggleable via `cl_rpm_markers 0|1`) displays an amber diamond with distance in meters and an off-screen directional arrow. Players switch tracked quests from the **Tab → Quests** menu (`rpm_quest_track <id>`).

---

## 2. Reactive World Events (`scripts/rpg/events.txt`) & Globals (`scripts/rpg/globals.txt`)

### Initial World State (`scripts/rpg/globals.txt`)
Applied once when starting a new game:

```vdf
"Globals"
{
    "flags"
    {
        "checkpoint_alert" "0"
    }
    "vars"
    {
        "contraband_found" "0"
    }
}
```

### Rule-Based Events (`scripts/rpg/events.txt`)
Attach `RPMLogic` actions to world triggers without touching Hammer I/O:

```vdf
"Events"
{
    "ev_enter_sector27_night"
    {
        "on" "zone_enter"
        "map" "rpm_*"
        "target" "z_sc_checkpoint"
        "once" "1"
        "delay" "1.5"
        "conditions"
        {
            "c1" { "type" "time" "from" "21" "to" "6" }
        }
        "actions"
        {
            "a1" { "type" "message" "text" "Curfew is active in Sector 27." }
            "a2" { "type" "stinger" "value" "tension" }
        }
    }
}
```

Supported `"on"` triggers: `map_enter`, `zone_enter`, `zone_leave`, `kill`, `use`, `talk`, `hour` (uses `"value"` `0..23`), `quest_start`, `quest_stage` (uses `"target"` quest ID & `"value"` stage), `quest_complete`, `quest_fail`, and `when` (edge-triggered: fires once whenever `"conditions"` transitions from false to true, checked every `0.25 s`).

---

## 3. Factions & Reputation (`scripts/world/factions.txt`)

> **Important Path & Key Note:** Factions live at **`scripts/world/factions.txt`** (not `scripts/rpg/`), and display names **must** use **`"name"`** / **`"name_<lang>"`** (not `"display_name"`).

```vdf
"Factions"
{
    "overwatch"
    {
        "name" "Combine Overwatch"
        "name_russian" "Надзор Альянса"
        "player" "neutral"
        "relations"
        {
            "rebels"   "enemy"
            "citizens" "neutral"
        }
    }
    "citizens"
    {
        "name" "City 27 Citizens"
        "name_russian" "Граждане Сити 27"
        "player" "friend"
        "relations"
        {
            "overwatch" "fear"
        }
    }
    "rebels"
    {
        "name" "Resistance"
        "name_russian" "Сопротивление"
        "player" "friend"
        "relations"
        {
            "overwatch" "enemy"
        }
    }
}
```

- **Disposition values:** `friend` / `like` / `ally` (`D_LI`), `neutral` (`D_NU`), `enemy` / `hate` / `hostile` (`D_HT`), `fear` (`D_FR`).
- **Assigning an NPC to a faction:** Set `"faction" "overwatch"` in `scripts/npcs/<npc>.txt`, or set Hammer keyvalue `ftag = overwatch` on any `BaseNPC`.
- **Reputation Scale (`-100` to `+100`):**

| Reputation | English Tier | Russian Tier | Gameplay Effect |
|---|---|---|---|
| `<= rep_hostile` (def `-50`) | **Enemy** | Враг | Crossing this threshold immediately turns all living NPCs of that faction hostile (`D_HT`, priority 99). |
| `-49 .. -11` | **Disliked** | Неприязнь | Can gate dialog options/checks. |
| `-10 .. +10` | **Neutral** | Нейтрально | Default starting reputation (`0`). |
| `+11 .. +49` | **Liked** | Уважение | Can unlock friendly dialog/quests. |
| `>= +50` | **Idolized** | Почитание | Highest standing. |

- Killing a non-hostile faction NPC automatically deducts `rep_kill` (default `25`); witnessed theft from a faction-owned container deducts `rep_theft` (default `5`). Both rules can be customized in `scripts/rpg/rpg.txt`.

---

## 4. `RPMLogic` Conditions Reference

Used in dialog options, quests (`fail_conditions`, `cond` objectives), terminal entries, `events.txt`, World Layer ref `"conditions"`, and NPC routine packages.

- **Boolean combinators:** Add `"not" "1"` to invert any condition. Add `"or" "1"` to OR a condition with the *next* sibling condition (groups of ORed entries are ANDed together).
- **Operators (`"op"`):** `">="` *(default)*, `"=="` or `"="`, `"!="`, `"<="`, `">"`, `"<"`.
- **Target patterns:** `;`-separated patterns supporting `*` wildcards (matches `targetname` or `classname`), plus special tokens `!self`, `!player`, `!other`.

| `type` | Keys | Description |
|---|---|---|
| `quest_state` | `quest`, `op` (`==`/`!=`), `value` (`active\|completed\|done\|failed\|inactive`) | Checks quest state. |
| `quest_stage` | `quest`, `op`, `value` | True when quest is `active` and stage matches `op value`. |
| `objective` | `quest`, `obj` | True when objective `obj` is completed. |
| `flag` | `name`, `value` (def `1`) | Checks boolean world flag. |
| `var` | `name`, `op`, `value` | Compares integer world variable. |
| `time` | `from` (def `0`), `to` (def `24`) | True when clock hour is in `[from, to)` (supports midnight wrap, e.g. `22` to `5`). |
| `day` | `op`, `value` | Compares elapsed in-game days (`GameHours / 24`). |
| `weather` | `value` | Wildcard match against active weather preset name. |
| `map` | `value` | Wildcard match against current map name. |
| `item` | `item`, `op`, `value` (def `1`) | Compares player's inventory count of `item`. |
| `level` | `op`, `value` | Compares player RPG level. |
| `skill` | `name`, `op`, `value` | Compares total skill value (`0..100`). |
| `stat` | `name`, `op`, `value` | Compares effective SPECIAL stat (`1..10`). |
| `rep` | `faction` *(opt)*, `op`, `value` | Compares faction rep (or global quest rep if `faction` omitted). |
| `perk` | `name` | True if player owns perk `name`. |
| `created` | *(none)* | True if character creation was completed. |
| `health` | `op`, `value` | Compares player health percentage (`0..100`). |
| `suit` | `value` (def `1`) | Checks whether player is wearing a suit (`1`/`0`). |
| `alive` | `target` | A campaign NPC with shared vitals or a crime role counts as alive across maps until death. A recorded death takes priority over an old map snapshot. For local entities and special targets the entity must be present and alive. |
| `npc_zone` | `target`, `name`, `at_post` (seconds, default `0`) | The living NPC must physically occupy the named zone on this map. A positive `at_post` also requires the routine to have held its post for that long. |
| `hostile` | `target` | True if NPC `target` is hostile (`D_HT`) toward the player. |
| `near` | `target`, `value` (def `256`) | True if player is within `value` units of entity/zone `target`. |
| `zone` | `name` | True if player is inside World Layer zone `name`. |
| `talked` | `target` | True if player has previously spoken to `target`. |
| `event` | `name` | True if event `name` has fired at least once. |
| `chance` | `value` (def `50`) | Random percentage chance (`0..100`). |
| `always` | *(none)* | Always true. |

---

## 5. `RPMLogic` Actions Reference

Every action accepts an optional `"delay" "<seconds>"` (persisted across saves).

| `type` | Keys | Description |
|---|---|---|
| `give` / `take` | `item`, `count` (def `1`) | Add or remove items/ammo from player inventory (with toast). |
| `money` | `value` | Positive gives `rpm_credits`, negative deducts `rpm_credits`. |
| `xp` | `value` | Award RPG experience points. |
| `flag` | `name`, `value` (def `1`) | Set or clear boolean world flag. |
| `var` | `name`, `op` (`set`/`add`/`sub`), `value` | Set or modify integer world variable. |
| `quest_start` / `quest_complete` / `quest_fail` | `quest` | Change quest status. |
| `quest_stage` | `quest`, `value` | Advance/set quest stage number. |
| `objective` | `quest`, `obj` | Complete a `"custom"` quest objective. |
| `rep` | `faction` *(opt)*, `value` | Add/subtract faction reputation (or global rep if `faction` omitted). |
| `perk` | `name` | Grant +1 rank of a perk from `scripts/rpg/rpg.txt`. |
| `skill` / `stat` | `name`, `op` (`add` def / `set`), `value` | Adjust player skill bonus points or SPECIAL base stat. |
| `char_create` | *(none)* | Open the Character Creation UI (`rpm_char_open create`). |
| `hostile` | `target` (def `!self`) | Fire `HatePlayer` on target NPC. |
| `faction_hostile` | `faction` (def `!self`'s `ftag`) | Turn all living NPCs of `"faction"` hostile. *(Use key `"faction"`, not `"target"`!)* |
| `door` | `target`, `radius` *(opt)*, `op` (`open\|close\|lock\|unlock\|toggle`) | Unlock/open/close/lock doors or containers. |
| `field` | `target`, `radius` *(opt)*, `op` (`off\|on\|toggle`) | Toggle Combine forcefields/props (`TurnOff` + collision) or brushes. |
| `turret` | `target` *(opt)*, `radius` *(opt)*, `op` (`off\|on\|friendly\|hostile`) | Disable or flip turrets/cameras (`npc_turret_*`, `npc_combine_camera`). |
| `fire` | `target`, `input`, `value` *(opt)* | Fire any standard Source Entity I/O input via `g_EventQueue`. |
| `teleport` | `target` | Teleport player to an entity or World Layer zone center. |
| `dialog` / `trade` | `target` | Open dialog or vendor trade with `target`. |
| `kill` / `remove` | `target` | Kill or delete a non-player entity. |
| `message` | `text` *(+ `_<lang>`)* | Show an on-screen HUD notification toast. |
| `sound` | `value` | Play a sound file (with `.`) or soundscript on the client. |
| `music` / `stinger` | `value` | Override zone music (empty clears) or play an audio stinger. |
| `bark` | `target`, `value` (def `custom`) | Trigger an NPC bark event. |
| `fade` / `fade_in` | `value` (def `1.0`), `hold` (def `0.5`) | Fade screen to/from black. |
| `time` / `weather` | `value`, `seconds` (def `20`) | Set clock hour or transition to a weather preset. |
| `command` | `value` | Execute a server console command. |

---

## 6. Debugging Commands

| Command / ConVar | Purpose |
|---|---|
| `quest_grant <id>` | Start a quest (`sv_cheats 1`) |
| `quest_dump` / `quest_dump_def <id>` | Inspect active quest progress or parsed definition |
| `rpm_flag <name> [0\|1]` / `rpm_var <name> [val]` | Read or set world flags and variables |
| `rpm_rep <faction> <delta>` | Modify faction reputation (`sv_cheats 1`) |
| `rpm_state_dump` / `rpm_events_dump` | Dump entire `RPMState` and registered events |
| `rpm_logic_debug 1\|2` | Log every `RPMLogic` condition/action evaluation |
| `rpm_markers_debug 1` | Log 3D HUD quest marker position updates |
