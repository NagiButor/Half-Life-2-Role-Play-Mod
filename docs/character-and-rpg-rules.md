# Character Sheet, SPECIAL, Skills, Perks, New Game & Vitals

HL2RPM includes a full Fallout: New Vegas–inspired character progression system driven by **`scripts/rpg/rpg.txt`** (hot-reloaded every ~1 s) and **`scripts/rpg/newgame.txt`**, plus a suitless physiological **Vitals ECG HUD**.

---

## 1. RPG Rules, SPECIAL, Skills, Perks & Traits (`scripts/rpg/rpg.txt`)

> **Important:** Perks and traits are declared inside **`scripts/rpg/rpg.txt`** (root key `"RPG"`), not a separate `perks.txt` file. If `rpg.txt` is absent, all 7 SPECIAL stats, 12 skills, and default formulas still work automatically, but no perks or traits are registered until defined in `rpg.txt`.

### Built-In 7 SPECIAL Attributes (`1..10`)
`str` (Strength), `per` (Perception), `end` (Endurance), `cha` (Charisma), `int` (Intelligence), `agi` (Agility), `lck` (Luck).  
Default character creation rules: `stat_total = 40`, `stat_start = 5`, `stat_min = 1`, `stat_max = 10`, `tags = 3` (`tag_bonus = +15`), `traits_max = 2`.

### Built-In 12 Skills (`0..100`) & Governing Attributes

| Skill ID | Governing Stat | Display Name (EN / RU) | Used By |
|---|---|---|---|
| `guns` | `agi` | Guns / Огнестрел | Firearms damage & spread |
| `energy` | `per` | Combine Weapons / Оружие Альянса | Combine pulse/energy weapons |
| `melee` | `str` | Melee / Ближний бой | Crowbar, stunstick & 9 `weapon_rpm_*` melee weapons |
| `explosives` | `per` | Explosives / Взрывчатка | Grenades, RPG, SLAM |
| `lockpick` | `per` | Lockpick / Взлом | Locked containers & doors (`Max(0, level - 25)` min) |
| `science` | `int` | Science / Наука | Default 3D terminal hacking skill |
| `repair` | `int` | Repair / Ремонт | Dialog checks & scripted repairs |
| `medicine` | `int` | Medicine / Медицина | Scales medkit & food healing (`+0.5%` per point) |
| `sneak` | `agi` | Sneak / Скрытность | Dialog checks & stealth gameplay |
| `speech` | `cha` | Speech / Красноречие | Persuasion dialog checks |
| `barter` | `cha` | Barter / Бартер | Lowers buy prices & raises sell prices (`0.2%` per point) |
| `survival` | `end` | Survival / Выживание | Dialog checks & survival scripting |

### Complete `scripts/rpg/rpg.txt` Example

```vdf
"RPG"
{
    "rules"
    {
        "stat_total"         "40"
        "level_max"          "30"
        "xp_scale"           "1"
        "perk_every"         "2"
        "xp_kill"            "10"
        "xp_check"           "10"
        "xp_lockpick"        "10"
        "xp_hack"            "10"
        "rep_kill"           "25"
        "rep_hostile"        "-50"
        "rep_theft"          "5"
        "npc_talk_gestures"  "1"
        "npc_yield"          "0"
        "npc_pickup_weapons" "0"
        "weapon_law"         "1"
        "weapon_law_grace"   "5"
        "weapon_law_melee"   "0"
        "weapon_law_dist"    "1000"
        "weapon_law_disguise" "1"
    }

    "skills"
    {
        // Optional: override governing stat or localized names/descriptions
        "guns" { "stat" "agi" }
    }

    "perks"
    {
        "field_medic"
        {
            "name"         "Field Medic"
            "name_russian" "Полевой медик"
            "desc"         "Medkits and food restore 25% more health."
            "desc_russian" "Аптечки и еда восстанавливают на 25% больше здоровья."
            "level"        "4"
            "ranks"        "2"
            "req"          { "medicine" "40" "int" "5" }
            "effects"
            {
                "e1" { "type" "heal" "value" "25" }
            }
        }
        "strong_back"
        {
            "name"    "Strong Back"
            "desc"    "+15 kg carry capacity."
            "level"   "2"
            "ranks"   "1"
            "req"     { "str" "6" }
            "effects"
            {
                "e1" { "type" "carry" "value" "15" }
            }
        }
    }

    "traits"
    {
        "small_frame"
        {
            "name" "Small Frame"
            "desc" "+1 Agility, but -15 maximum health."
            "effects"
            {
                "e1" { "type" "stat" "id" "agi" "value" "1" }
                "e2" { "type" "hp"   "value" "-15" }
            }
        }
    }
}
```

### All 12 Supported Perk / Trait Effect Types

| `type` | `id` Required? | Effect (`value * rank`) |
|---|---|---|
| `stat` | Yes (`str..lck`) | Adds to effective SPECIAL attribute (clamped `1..10`) |
| `skill` | Yes (skill ID) | Adds to one skill total |
| `skills` | No | Adds to **all 12** skills |
| `hp` | No | Adds flat maximum health |
| `carry` | No | Adds carry weight capacity (kg) |
| `damage` | Optional (skill ID) | Percentage weapon damage bonus (all weapons if `id` omitted) |
| `crit` | No | Percentage critical hit chance bonus |
| `heal` | No | Percentage bonus to medkit/food healing |
| `xp` | No | Percentage bonus to all XP gains |
| `price` | No | Percentage improvement to buy & sell barter prices |
| `points` | No | Extra skill points gained on each level-up |
| `dr` | No | Flat damage reduction % (stacks with suit `defense`, clamped `0..85%`) |

---

## 2. Core Gameplay Formulas (`hl2rpm_char.cpp`)

- **Base Skill:** `2 + 2 * Stat(gov) + ceil(Stat(lck) / 2) + (tagged ? 15 : 0)`
- **XP for Level `L`:** `25 * (3 * L + 2) * (L - 1) * xp_scale` (at `xp_scale = 1`: Level 2 = `200`, Level 3 = `550`, Level 4 = `1050`)
- **Skill Points per Level:** `10 + floor(Stat(int) * 0.5) + Effect("points")`
- **Perk Grant:** +1 perk every `perk_every` levels (default every `2` levels)
- **Max Health:** `50 + 10 * Stat(end) + 3 * (Level - 1) + Effect("hp")` (default L1 END 5 = `100 HP`)
- **Carry Capacity (kg):** `25 + 3 * Stat(str) + Effect("carry")` (default STR 5 = `40 kg`)
- **Damage Multiplier:** `(0.75 + 0.50 * skill / 100) * (1 + Effect("damage") / 100)` (`-25%` penalty if `skill < item.skill_req`; crit = `Stat(lck) + Effect("crit")`% for `1.5×`)
- **Weapon Spread Multiplier:** `1.50 - 0.90 * skill / 100` (`+25%` penalty if `skill < item.skill_req`)

---

## 3. New Game Configuration (`scripts/rpg/newgame.txt`)

Applied once on `MapLoad_NewGame` to define starting location, character creation popup, and starting gear/flags:

```vdf
"NewGame"
{
    "map"    "city27_plaza"
    "spawn"  "-160 -280 16"
    "yaw"    "45"
    "create" "1"
    "name"   "Citizen"
    "actions"
    {
        "a1" { "type" "give" "item" "rpm_credits" "count" "50" }
        "a2" { "type" "give" "item" "bobby_pin"   "count" "3" }
        "a3" { "type" "time" "value" "9.0" }
    }
}
```

---

## 4. Suitless Vitals Biometrics HUD (`hl2rpm_vitals.cpp`)

When the player is **not** wearing an armor suit (`!IsSuitEquipped()`) and `cl_vitals 1`, HL2RPM replaces the numeric health counter with a physiological biometrics system (note: there are no hunger/thirst/stamina meters):
- **Live ECG Trace (`HudVitals`):** `64..185 BPM` waveform shifting white → yellow → orange → red, flashing on hit, with arrhythmia and red pulse below `25%` HP.
- **Audio & Screen Feedback:** Heavy breathing below `60%` HP, heartbeat below `45%` HP, `HL2RPM_LOWHEALTH` screen vignette/veins below `70%` HP, fainting waves below `25%` HP, and gentle camera/aim sway.
- **ConVars:** `cl_vitals 0|1`, `cl_vitals_screen 0|1`, `cl_vitals_sway 0..2`, `cl_vitals_breath_volume 0.75`, `cl_vitals_heartbeat_volume 0.6`, `cl_vitals_force_health <hp>` (cheat).

---

## 5. Character & Menu Console Commands

| Command / ConVar | Description |
|---|---|
| `rpm_menu [char\|inv\|quests\|notes] [sub]` | Open Tab RPG Menu directly to a tab/sub-tab (`char 0`=Attributes, `1`=Skills, `2`=Perks, `3`=Reputation) |
| `rpm_char_open <create\|levelup\|sheet\|close>` | Open Character Creation or Level-Up dialog |
| `rpm_skill <stat_or_skill_id> [value]` | Set base SPECIAL stat or total skill (`sv_cheats 1`) |
| `rpm_xp <amount>` / `rpm_perk <perk_id>` | Grant XP or a perk immediately (`sv_cheats 1`) |
| `rpm_char_dump` | Print complete player SPECIAL, skills, perks, and derived stats |
| `cl_rpm_menu` / `rpm_ui_theme` | `cl_rpm_menu 1` enables FNV-style Tab menu; `rpm_ui_theme -1` auto-matches worn suit (`0..6` override) |
