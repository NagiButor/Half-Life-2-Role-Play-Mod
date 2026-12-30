# Dialogs, Voice Acting & Lip-Sync Guide

In the [opening district](gallery.md), Judit asks you to keep her place in the housing queue. You can also offer to fetch her time card. If you stay behind, the man waiting in line makes an offer that expires when she gets back.

[![Judit Sipos asks you to watch her place. Three responses appear below her.](gallery/dialog.jpg)](gallery.md)

The [Window Three play checks](https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/blob/meridian/deferred/hl2rpm_extras/tools/relocation/window-three.md) show how the same conversation can change while the player is reading it. The underlying dialog system supports conditional replies, skill checks, gestures and recorded lines with lip-sync.

---

## 1. File Location & Naming

- Put dialog files in: **`scripts/dialogs/<name>.txt`** (inside `hl2rpm/` or `hl2rpm/custom/<your_addon>/`).
- Root block **must** be `"Dialog"`.
- The `"entity"` key binds the dialog to an NPC's `targetname` (case-insensitive). If `"entity"` is omitted, the filename without `.txt` is used.
- **Forbidden characters:** Never use `|`, `;`, or `~` inside `display_name`, `line`, `returning_line`, `after_line`, or option `text` — those characters are network payload delimiters.

---

## 2. Complete Dialog KeyValues Schema

### Top-Level `"Dialog"` Keys

| Key | Type | Default | Description |
|---|---|---|---|
| `entity` | string | file basename | NPC `targetname` (lowercased internally). |
| `display_name` *(+ `_<lang>`)* | string | `""` | Name shown in the dialog box & loot UI (overrides Hammer `loot_displayname`). |
| `start_node` | int | `0` | Initial node ID shown on first conversation. |
| `auto_face_npc` | `0`/`1` | `0` | Smoothly rotates the player camera to face the NPC on open. |
| `returning_line` *(+ `_<lang>`)* | string | `""` | Greeting override on subsequent conversations (once spoken to). |
| `returning_choreo` *(+ `_<lang>`)* | string | `""` | `.vcd` scene played with `returning_line`. |
| `returning_sound` *(+ `_<lang>`)* | string | `""` | Sound played with `returning_line` (only if `returning_choreo` is empty). |
| `returning_auto_next` | int | none | Node ID whose options follow `returning_line` (or next node when `returning_no_options 1`). |
| `returning_no_options` | `0`/`1` | `0` | Suppress player options after `returning_line`. |
| `returning_auto_close` | `0`/`1` | `-1` | Auto-close dialog after `returning_line` (when `returning_no_options 1`). |
| `nodes` | block | *(required)* | Map of integer node IDs (`"0"`, `"10"`, ...; `-999` is reserved). |
| `quests` | block | optional | Legacy inline quest blocks (prefer `scripts/rpg/quests.txt`, which takes precedence). |

### Node Block (`"nodes" { "<int_id>" { ... } }`)

| Key | Type | Default | Description |
|---|---|---|---|
| `line` *(+ `_<lang>`)* | string | `""` | Spoken subtitle text. **Note: the key is `line`, not `text`.** |
| `choreo` *(+ `_<lang>`)* | string | `""` | `.vcd` scene path without extension (e.g. `"scenes/dialogs/my_npc/english/0"`). Runs server & client lip-sync + audio. |
| `sound` *(+ `_<lang>`)* | string | `""` | Fallback audio file/soundscript played **only when `choreo` is empty**. |
| `server_sequence` | string | `""` | `targetname` of a Hammer `scripted_sequence` to fire `BeginSequence` on. |
| `option_delay` | `"auto"` or float | `"auto"` | Seconds before options unlock or `auto_next` fires. `"auto"` derives timing from the `.vcd` `SPEAK` event → scene length → sound duration → text length (`clamp(len / 18, 1.8, 6.0)`). |
| `auto_next` | int | `-1` | Node ID to automatically advance to when the node has no options. |
| `end` / `close` / `auto_close` | `0`/`1` | `0` | Any of these three closes the dialog after the line finishes. |
| `spoils` | `0`/`1` | `0` | Permanently disables future dialog with this NPC (`dialog_finish_spoil`) and closes after the line. |
| `actions` | block | optional | `RPMLogic` action block executed when this node is displayed. |
| `options` | block | optional | Player choices keyed `"0"`, `"1"`, `"2"`, ... |

### Option Block (`"options" { "<index>" { ... } }`)

| Key | Type | Default | Description |
|---|---|---|---|
| `text` *(+ `_<lang>`)* | string | `""` | Player choice label (max 255 bytes). |
| `next` | int | `-1` | Target node ID to jump to when clicked. |
| `close` | `0`/`1` | `0` | Closes the dialog when selected (sets bit `1` in `flags`). |
| `spoils` | `0`/`1` | `0` | Marks the NPC permanently spoiled after the response node finishes. |
| `trade` | `0`/`1` | `0` | Closes dialog and opens the vendor barter window (`scripts/npcs/<npc>.txt` `"vendor"` block required). |
| `server_sequence` | string | `""` | Fires `BeginSequence` on a named `scripted_sequence`. |
| `grant_quest` | string | `""` | Grants quest ID. Option auto-hides if the quest is already `active` or `completed`. |
| `complete_quest` | string | `""` | Completes quest ID and triggers `after_next` or `after_line` when `next == -1`. |
| `fail_quest` | string | `""` | Fails quest ID. |
| `set_stage` | string | `""` | Sets quest stage: `"<quest_id>:<stage_int>"`. |
| `after_next` | int | `-1` | Node ID shown after `complete_quest` if `next == -1` (auto-closes). |
| `after_line` / `after_choreo` / `after_sound` *(+ `_<lang>`)* | string | `""` | One-shot closing NPC line/voice after `complete_quest` if both `next` and `after_next` are `-1`. |
| `conditions` | block | optional | `RPMLogic` condition block (see [Quests, Events & Logic](quests-events-and-factions.md#4-rpmlogic-conditions-reference)). |
| `show_unmet` | `0`/`1` | `0` | If `1`, shows failed-condition options greyed out & unclickable instead of hiding them. |
| `check` | block | optional | Skill or SPECIAL check (see Section 3 below). |
| `check_once` | `0`/`1` | `1` | When `1`, hides the option permanently after the first attempt. |
| `fail_next` | int | `-1` | Node ID jumped to when `check` fails (`-1` closes the dialog). |
| `actions` | block | optional | `RPMLogic` actions executed on selection (or on `check` pass). |
| `fail_actions` | block | optional | `RPMLogic` actions executed when `check` fails. |
| `require_quest_state` | string | `""` | Shorthand: `"<quest_id>:inactive\|active\|completed\|done\|failed"`. |
| `require_quest_stage` | string | `""` | Shorthand: `"<quest_id>:<min_stage>"` (must be active). |
| `require_rep` | int | none | Legacy global reputation minimum. |

---

## 3. Skill & SPECIAL Checks

Add a `"check"` block inside any option to create Fallout: New Vegas–style deterministic checks (`have >= need`):

```vdf
"1"
{
    "text" "My clearance was already logged by Overwatch Dispatch."
    "check" { "skill" "speech" "value" "35" }
    "check_once" "1"
    "next" "20"
    "fail_next" "30"
    "actions"
    {
        "a1" { "type" "rep" "faction" "overwatch" "value" "10" }
    }
    "fail_actions"
    {
        "f1" { "type" "rep" "faction" "overwatch" "value" "-10" }
    }
}
```

- Supported `"check"` formats:
  - `{ "skill" "<skill_id>" "value" "<int>" }` (any of the 12 skills, or `"level"`)
  - `{ "stat" "<stat_id>" "value" "<int>" }` (`str`, `per`, `end`, `cha`, `int`, `agi`, `lck`; takes priority if both are present)
- The UI automatically prefixes the option in **green** (`[Speech 35] ...`) if the player passes, or **red** (`[Speech 22/35] ...`) if the player fails.
- Passing a check automatically grants `xp_check` XP (default `10`, configurable in `scripts/rpg/rpg.txt`) once per option.

---

## 4. Complete Annotated Example

```vdf
"Dialog"
{
    "entity" "sc_combine_elite"
    "display_name" "Overwatch Elite 27-01"
    "display_name_russian" "Элитный солдат 27-01"
    "start_node" "0"
    "auto_face_npc" "1"
    "returning_line" "Move along, citizen. Sector 27 is under active patrol."
    "returning_line_russian" "Проходите, гражданин. Сектор 27 на патрулировании."
    "returning_auto_next" "0"

    "nodes"
    {
        "0"
        {
            "line" "Citizen. Halt for Sector 27 biometric verification. State your relocation clearance."
            "line_russian" "Гражданин. Стой для биометрической проверки Сектора 27."
            "choreo" "scenes/dialogs/sc_combine_elite/english/0"
            "choreo_russian" "scenes/dialogs/sc_combine_elite/russian/0"
            "options"
            {
                "0"
                {
                    "text" "Transfer order 27-B. Requesting access to the checkpoint terminal."
                    "grant_quest" "sc_sector_sweep"
                    "actions"
                    {
                        "a1" { "type" "rep" "faction" "overwatch" "value" "15" }
                    }
                    "next" "10"
                }
                "1"
                {
                    "text" "I'd like to trade."
                    "trade" "1"
                }
                "2"
                {
                    "text" "Step aside — I'm not complying."
                    "check" { "skill" "speech" "value" "60" }
                    "next" "10"
                    "fail_next" "20"
                    "fail_actions"
                    {
                        "f1" { "type" "hostile" "target" "!self" }
                    }
                }
                "3"
                {
                    "text" "Understood. Moving along."
                    "close" "1"
                }
            }
        }
        "10"
        {
            "line" "Clearance accepted. Proceed to Terminal 04 and verify the supply locker."
            "choreo" "scenes/dialogs/sc_combine_elite/english/10"
            "end" "1"
        }
        "20"
        {
            "line" "Non-compliance logged. Prosecuting."
            "spoils" "1"
        }
    }
}
```

> **Deferred Actions:** `hostile`, `faction_hostile`, `teleport`, `dialog`, `trade`, and `kill` automatically wait until the dialog UI closes so the NPC does not shoot the player mid-sentence.

---

## 5. Attaching Dialogs in Hammer & Talk Gestures

### Pressing `E` (`+use`)
Any NPC whose `targetname` matches `"entity"` in `scripts/dialogs/*.txt` is automatically talkable by pressing **`E`**.

### Starting Dialogs via Brush Trigger (`trigger_dialog_start`)
Place a `trigger_dialog_start` brush entity from `hl2rpm.fgd`:

| Keyvalue | Default | Description |
|---|---|---|
| `npc_name` | `""` | `targetname` of the NPC whose dialog opens. |
| `trigger_once` | `0` | `1` = trigger fires only once. |
| `npc_approach` | `0` | `1` = NPC walks/runs to the player first and starts dialog on arrival. |
| `approach_run` | `0` | `0` = walk, `1` = run (when `npc_approach = 1`). |
| `approach_distance` | `96` | Distance at which the dialog opens (requires line-of-sight). |

### NPC Spoil / Hostility I/O (`BaseNPC` in `base_vizzys.fgd`)
- **Keyvalues:** `hate_on_dmg`, `spoil_on_dmg`, `hate_f_on_dmg`, `spoil_f_on_dmg`.
- **Inputs:** `HatePlayer`, `SpoilDialog`, `ClearSpoilDialog`, `HateFaction <ftag>`, `SpoilFaction <ftag>`.
- **Outputs:** `OnHatedPlayer`, `OnDialogSpoiled`, `OnFactionHatedPlayer`, `OnFactionDialogSpoiled`.

### Automated Talk Gestures (`hl2rpm_talkgest.cpp`)
You do **not** need a `"gesture"` key in dialog `.txt` files. Whenever an NPC speaks a dialog line or bark (`rpm_talk_gestures 1`), HL2RPM automatically selects 1–3 model-supported hand/arm gestures based on sentence punctuation (`?` → shrug/open palms, `!` → point/fist/urgent, neutral → conversational hand motion).
- Runtime gestures are automatically skipped if the NPC is dead, in combat, lying/sleeping, or if your `.vcd` scene already contains an explicit `event gesture` or `event sequence`.

---

## 6. Voice Acting, Lip-Sync (`.vcd` + `VDAT`) & Combine Radio FX

### Canonical Audio & Scene Paths
- **Voice WAV:** `sound/dialogs/<npc_targetname>/<language>/<key>.wav`
  - Format: **44100 Hz**, **16-bit signed PCM (`PCM_16`)**, **mono**, speech RMS normalized to `-19.0 dB` (peak ≤ `-0.5 dBFS`).
  - `<key>` is the node ID (`0`, `10`), `returning`, `<node>_<opt>_after`, or `bark_<id>`.
- **Scene VCD:** `scenes/dialogs/<npc_targetname>/<language>/<key>.vcd`
  - Referenced in scripts without `.vcd`: `"choreo" "scenes/dialogs/my_npc/english/0"`.

### How Lip-Sync Works (No Faceposer Required!)
Source Engine animates NPC mouths from a **RIFF `'VDAT'`** phoneme chunk embedded inside the `.wav` file, played back by a `.vcd` scene with `ignorePhonemes off`:

```text
// Choreo version 1
actor "my_npc"
{
  channel "audio"
  {
    event speak "dialogs\my_npc\english\0.wav"
    {
      time 0.000000 4.250000
      param "dialogs\my_npc\english\0.wav"
      fixedlength
      cctype "cc_master"
      cctoken ""
    }
  }
  channel "look at"
  {
    event lookat "Look at player" { time 0.000000 4.250000 param "!player" }
  }
  channel "face to"
  {
    event face "Face player" { time 0.000000 4.250000 param "!player" }
  }
}
fps 60
snap off
ignorePhonemes off
```

The **[HL2RPM Creation Kit](creation-kit.md)** generates both the `.vcd` scene (with blinks, eye/brow flexes, and lookat/face channels) and embeds the RIFF `VDAT` phoneme chunk into every `.wav` automatically on `Ctrl+S` (supporting both English ARPAbet via `vcd_english.py` and Russian/Cyrillic via `vcd_russian.py`).

### Voice Synthesis & Combine Radio Vocoder Tools (`hl2rpm_extras/tools/voice/`)
- **`fish_job.py` / `fish_cktest_build.py`**: Batch-generates voiced lines via the Fish Audio API (`FISH_AUDIO_API_KEY` env var) with zero-shot reference cloning and emotion cues (`[calm]`, `[angry]`, `[shouting]`, `[scared]`).
- **`cktest_apply.py` + `colab/post.py`**: Post-processes generated WAVs into Source 44.1 kHz mono PCM and applies authentic HL2 character filters:
  - `radio_cp` / `radio_combine` — 2047-tap linear-phase FIR EQ matched to stock HL2 Civil Protection / Combine Soldier voice spectrum + authentic HL2 radio `on1..on2` / `off1..off4` squelch clicks.
  - `mask` — 300–3000 Hz respirator bandpass + 1100 Hz resonance + 1.1 ms comb filter for Hazmat/gas-mask NPCs.

---

## 7. Console Commands for Testing

| Command / ConVar | Description |
|---|---|
| `dialog_reload` | Reload all `scripts/dialogs/*.txt` and `scripts/rpg/quests.txt` live |
| `dialog_force <entity_name>` | Force-open dialog for an NPC by targetname |
| `dialog_language <english\|russian>` | Override active dialog language immediately |
| `dialog_debug 1` | Verbose server logging of condition checks, nodes, and actions |
| `dialog_key <1-9\|up\|down\|enter\|space\|esc>` | Drive dialog UI from console/scripts |
| `rpm_talk_gestures 0\|1` | Toggle automatic runtime NPC talk gestures (`rpm_talk_gestures_debug 1` logs picks) |
