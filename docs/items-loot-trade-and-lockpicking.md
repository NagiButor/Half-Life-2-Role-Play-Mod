# Items, 3D Inventory, Loot, Trading, Lockpicking & Weapon Law

This guide covers defining custom RPG items, readable notes, wearable armor suits, randomized loot lists, locked containers and doors, theft detection, NPC vendors, Fallout-style lockpicking, and Combine weapon law enforcement.

---

## 1. Custom Item Database (`scripts/rpg/items.txt`)

Loaded on both client and server (`game/shared/hl2rpm_items.cpp`, root key `"Items"`, hot-reloads automatically every ~1 s on save or via `rpm_items_reload`).

- **Real Source entities** (`weapon_*`, `item_*`, suits): use the entity classname as the block ID to customize its name, weight, price, model, or weapon/suit RPG stats.
- **Custom RPG items** (notes, keys, food, currency, quest items): give any unique lowercase ID and set `"base"` to `"note"`, `"key"`, `"currency"`, or `"generic"`. In the world, they spawn as `item_rpm`.

### Built-In Items (Always Available)
- `rpm_credits` — Default currency ("Tokens" / "Жетоны"), stackable, weight `0`, unsellable.
- `bobby_pin` — Lockpicking pin ("Bobby pin" / "Шпилька"), stackable, weight `0`, value `2`, model `models/hl2rpm/items/bobby_pin.mdl`.

### Complete Item KeyValues Reference

```vdf
"Items"
{
    "key_storage"
    {
        "base"         "key"
        "category"     "key"
        "name"         "Storage Key"
        "name_russian" "Ключ от склада"
        "desc"         "Opens the Overwatch Supply Locker at Sector 27."
        "model"        "models/hl2rpm/items/key_old.mdl"
        "weight"       "0.1"
        "value"        "5"
        "quest"        "1"
    }

    "note_caretaker"
    {
        "base"         "note"
        "category"     "note"
        "name"         "Caretaker's Note"
        "desc"         "A crumpled slip of paper."
        "text"         "Terminal password for Checkpoint 04: GROZA-17."
        "text_russian" "Пароль от терминала КПП 04: ГРОЗА-17."
        "model"        "models/props_c17/paper01.mdl"
        "weight"       "0"
    }

    "ck_ration"
    {
        "base"         "generic"
        "category"     "food"
        "name"         "Combine Ration Pack"
        "desc"         "Desiccated sustenance bar. Restores 15 HP."
        "model"        "models/weapons/w_package.mdl"
        "weight"       "0.4"
        "value"        "12"
        "heal"         "15"
        "stackable"    "1"
    }

    "weapon_rpm_beretta"
    {
        "category"     "weapon"
        "name"         "Beretta 92"
        "desc"         "Pre-war 9mm semi-automatic pistol."
        "model"        "models/weapons/hl2rpm/w_beretta.mdl"
        "weight"       "0.9"
        "value"        "90"
        "skill"        "guns"
        "skill_req"    "15"
        "damage"       "14"
    }
}
```

| Key | Type | Description |
|---|---|---|
| `name`, `desc`, `text` *(+ `_<lang>`)* | string | Display name, tooltip description, and readable note body (`base "note"`). |
| `base` | string | `""` (real Source entity) or `"note"`, `"key"`, `"currency"`, `"generic"` (spawns as `item_rpm`). |
| `category` | string | `"weapon"`, `"ammo"`, `"apparel"`, `"aid"`, `"food"`, `"note"`, `"key"`, `"currency"`, `"misc"`, `"quest"`. |
| `model` | string | `.mdl` path used for world drop (`item_rpm`) and the interactive 3D Inventory preview card. |
| `weight` | float | Weight in kg per unit/bullet (`-1` falls back to `scripts/inventory_weights.txt`). |
| `value` | int | Trade value in currency units (`0` = unsellable). |
| `heal` | int | HP restored when used from inventory (scaled by Medicine skill & perks). |
| `stackable` | `0`/`1` | Whether identical items stack (default `1` for `currency`). |
| `quest` | `0`/`1` | Prevents dropping (`inventory_drop`) and selling to vendors. |
| `damage`, `fire_rate`, `clip`, `skill`, `skill_req` | float/int/str | Weapon RPG stats (`skill`: `"guns"`, `"energy"`, `"melee"`, `"explosives"`). |
| `defense`, `suit_theme`, `suit_body`, `suit_hands`, `suit_vmhands` | int/str | Wearable suit properties (see Section 2). |

### Interactive 3D Preview Cards (`hl2rpm_itempreview.cpp`)
No extra camera offsets are needed: HL2RPM automatically measures each item's LOD0 `.vvd` vertex bounds, rotates elongated props (`-90°`), tilts flat items like keys/notes (`43°`), and renders them at `1024×1024` in the Deferred preview pass (LMB drag to rotate, scroll wheel to zoom; controlled by `cl_rpm_item_model 1`, `cl_rpm_item_model_spin 30`).

### Placing Items in Maps
- **Hammer (`item_rpm` in `hl2rpm.fgd`):** Set `item = <item_id>`, `count = <int>`; exposes output `OnPlayerPickup`.
- **World Layer (`scripts/world/<map>.txt`):** `"type" "item"` with `"classname" "<item_id_or_entity>"` and optional `"count"`.
- **Fallback Weight Table (`scripts/inventory_weights.txt`):** `"InventoryWeights" { "<classname>" { "kg" "<float>" } }`.

---

## 2. Custom Weapons & Wearable Armor Suits

### Built-In HL2RPM Weapons (`hl2rpm.fgd`)
- **Firearms:** `weapon_rpm_beretta` (Beretta 92 pistol), `weapon_xm1014` (XM1014 shotgun).
- **HL2 Melee Pack (9 classes, primary swing + secondary shove, usable by NPCs):** `weapon_rpm_axe`, `weapon_rpm_bottle`, `weapon_rpm_brokenbottle`, `weapon_rpm_hook`, `weapon_rpm_pan`, `weapon_rpm_pickaxe`, `weapon_rpm_pipe`, `weapon_rpm_pot`, `weapon_rpm_shovel`.

### Built-In Wearable Armor Suits (`hl2rpm_items.cpp`, `hl2rpm.fgd`)
All 8 suits can be placed in Hammer, dropped in loot containers, or worn from Inventory — changing damage reduction (`defense`), third-person body model (`suit_body`), viewmodel hands (`suit_vmhands`), and Suit HUD theme (`suit_theme`):

| Classname | Damage Reduction | HUD Theme (`suit_theme`) | Viewmodel Hands (`suit_vmhands`) |
|---|---:|---|---|
| `item_suit` | `15%` | `hev` (`1`) | `hev` |
| `item_suit_pcv` | `20%` | `pcv` (`2`) | `pcv` |
| `item_suit_cp` | `10%` | `combine` (`3`) | `cp` |
| `item_combine_soldier_suit` | `20%` | `combine` (`3`) | `soldier` |
| `item_suit_prison` | `20%` | `combine` (`3`) | `prison` |
| `item_suit_elite` | `30%` | `elite` (`4`) | `elite` |
| `item_suit_worker` | `5%` | `worker` (`5`) | `worker` |
| `item_suit_hazmat` | `8%` | `hazmat` (`6`) | `hazmat` |

---

## 3. Loot Containers, Loot Lists & Corpse Looting

> **Important:** HL2RPM does **not** use a `loot_table` keyvalue. Both containers and NPCs use **`loot_items`**, which mixes inline items and `list:<id>` references.

### Inline `loot_items` Syntax
Semicolon-separated entries:
```text
key_storage;weapon_rpm_beretta;item_ammo_pistol:36;rpm_credits:85;bobby_pin:4;list:ck_junk
```

### Randomized Loot Lists (`scripts/rpg/lootlists.txt`)
Hot-reloaded automatically (root key `"LootLists"`):

```vdf
"LootLists"
{
    "ck_junk"
    {
        "0" { "item" "bobby_pin"       "min" "2" "max" "4" }
        "1" { "item" "rpm_credits"     "min" "5" "max" "25" "chance" "80" }
        "2" { "item" "item_battery"    "chance" "40" }
        "3" { "item" "item_healthvial" "chance" "50" "level" "2" }
    }
    "ck_rare_weapon"
    {
        "pick" "one"
        "0" { "item" "weapon_rpm_beretta" "chance" "60" }
        "1" { "item" "weapon_smg1"        "chance" "40" "level" "3" }
    }
}
```
- Without `"pick" "one"`, each entry rolls independently against `"chance"` (`1..100`, default `100`).
- With `"pick" "one"`, exactly one eligible entry is chosen weighted by `"chance"`.
- `"level"` gates entries by minimum player RPG level; `"item" "list:<nested_id>"` nests up to 5 levels deep.

### Container Entities (`hl2rpm.fgd`)
1. **`prop_loot_container`** (PointClass studioprop — supports locks & restocking):
   - Keyvalues: `model`, `skin`, `loot_displayname`, `loot_items`, `loot_sound_open`, `loot_sound_close`, `lock_key` (item ID), `lock_level` (`0..100`), `restock_hours` (game hours, `0` = never), `owner` (NPC targetname or faction ID).
   - Inputs: `Lock`, `Unlock`. Outputs: `OnUnlocked`, `OnLockedUse`.
2. **`func_loot_container`** (SolidClass brush trigger):
   - Keyvalues: `loot_displayname`, `loot_items`, `loot_sound_open`, `loot_sound_close`, `owner`.

### Animated storage in City 27

The dressmaker's case at the west end of the bench in Terez is the working example. It has one persistent identity, `sq_alterations` (reference 61). A collected receipt stays in the player's inventory or wherever the player left it. Returning to the Square does not refill the case.

* Author a non-looping `loot_open` and `loot_close` on the same `prop_loot_container`. Frame zero is the previous pose's end. Keep the tray as the solid base. Leave clearance behind the hinge and above the open lid. Give each clasp enough time to move clear before lifting the lid.
* Put the sounds on the model's animation events. West Parcels uses event 1004 at release and on re-engagement. Both VGUI windows suppress their generic sounds while viewing an animated prop.
* A two-choice body group called `supply_<item_id>` can show a physical item. Choice 0 is blank and 1 contains its mesh. The inventory controls visibility. Removing or replacing `c27_alterations` changes the little numbered counterfoil in the left compartment.
* To upgrade a **world-layer** placement already in a save, preserve its ID, name and origin, mark it `add_to_saves` and set `keyvalues/loot_previous_model` to its former exact model. The server changes only that placement's shell. Ownership, items, lock and restock time survive. Brush volumes and ordinary rigid props retain their previous behavior.
* Use the campaign build to generate the assets. The Blender source is [case_work.py](../hl2rpm_extras/tools/relocation/case_work.py). [tailor_case.py](../hl2rpm_extras/tools/relocation/tailor_case.py) writes the skin, skeleton, sequences, collision and LOD settings. Save the workshop folder to edit the generated `.blend`, SMDs and QC.

**Playtest** the lid while standing and crouched. Open with Use, take the counterfoil, put it back and close. Check that the prompt disappears during each stroke. Save partway through and while open, reload and look inside before pressing Use. An interrupted stroke settles to its destination. A raised lid can be searched immediately. Each inspection needs a fresh server session. Walk out of reach, lock the box or close the window and check that a late transfer cannot move anything. Repeat after a change of district. Use `sv_loot_debug 1` in a private development run to follow pose, window and item changes.

### Corpse Looting
Set `loot_items` and `loot_displayname` on any Hammer NPC (`base_vizzys.fgd`) or inside `"keyvalues"` in `scripts/npcs/<npc>.txt`. On death, both automatically transfer to the spawned ragdoll (`prop_ragdoll`), which the player can search with **`E`**. Pre-placed static `prop_ragdoll` corpses support the same two keys.

---

## 4. Theft Detection & NPC Trading

### Theft (`owner` Keyvalue)
Assign `"owner"` to a container using an NPC's `targetname` or a faction ID (e.g. `"overwatch"`).
- The HUD prompt turns red (**Steal**).
- Taking any item checks living NPCs matching `owner` within `1200` units (view cone + LOS, or `< 150` units regardless of facing). Witnesses bark `"theft"`, turn hostile (`D_HT`), notify the player, and subtract `rep_theft` (default `5`) faction reputation.

### NPC Vendors / Bartering
Add a `"vendor"` block to `scripts/npcs/<npc_targetname>.txt`:

```vdf
"vendor"
{
    "list"          "list:ck_trader_goods"
    "money"         "300"
    "markup"        "1.25"
    "pays"          "0.5"
    "restock_hours" "24"
    "currency"      "rpm_credits"
}
```
Open the vendor window via a dialog option (`"trade" "1"`), an `RPMLogic` action (`{ "type" "trade" "target" "my_trader" }`), or `rpm_trade <targetname>`. Buy/sell prices scale automatically with the player's **Barter** skill and perks.

---

## 5. Fallout-Style Lockpicking (Containers & Doors)

### Locking Containers and Doors
- **`prop_loot_container`:** Set `lock_level` (`1..100`) and/or `lock_key` (`<item_id>`). Automatically spawns locked.
- **`prop_door_rotating` (`base_vizzys.fgd`):** Start the door locked, and set **`rpm_lock_level`** (`1..100`) and/or **`rpm_key`** (`<item_id>`).

### Lockpicking Rules & Controls
- If the player carries the matching key item, the lock opens immediately without spending a pin.
- Requires at least 1 `bobby_pin` and `Lockpick >= Max(0, lock_level - 25)`.
- Difficulty labels: `<13` Very easy, `<38` Easy, `<63` Average, `<88` Hard, `>=88` Very hard.
- **Controls:** Move mouse / Left-Right arrows to position pin (`0..180°`); hold **`A`** / **`D`** / **`Space`** / LMB to turn the lock; **`F`** to attempt Force Lock (failure breaks 1 pin and permanently jams the lock so only its key works); **`Esc`** to cancel.
- Unlocking grants `xp_lockpick + lock_level / 10` XP once per lock and persists in the save state.

---

## 6. Weapon Holstering & Combine Weapon Law

- Players can holster/draw weapons with **`H`** (or hold **`R`** for `0.6 s`; `rpm_holster`).
- Under **Weapon Law** (`hl2rpm_weaponlaw.cpp`, rules in `scripts/rpg/rpg.txt`):
  - `npc_metropolice` and `npc_combine_s` enforce weapon bans against armed civilians within `weapon_law_dist` (default `1000` u) with line-of-sight.
  - Escalation: Warning bark + holster hint → Final warning (`55%` of `weapon_law_grace`, default `5 s`) → Open fire (`D_HT` for enforcer & squad).
  - Gravity Gun (`weapon_physcannon`) is always exempt; melee weapons are exempt while `weapon_law_melee` is `0`.
  - **Combine Disguise:** While `weapon_law_disguise` is `1`, wearing any Combine/Elite suit (`suit_theme` `3` or `4`) exempts the player from civilian weapon checks.
  - Per-NPC override in `scripts/npcs/<npc>.txt`: `"weapon_law"` (`0` ignored, `1` civilian, `2` warn then fire, `3` fire immediately).

---

## 7. Console Commands

| Command / ConVar | Description |
|---|---|
| `rpm_give <item_id> [count]` | Give any item/weapon/suit (`sv_cheats 1`) |
| `rpm_items_reload` | Hot-reload `scripts/rpg/items.txt` |
| `rpm_loot_roll <list_id>` | Test-roll a loot list from `lootlists.txt` |
| `rpm_trade <npc_targetname>` | Force-open a vendor's trade window (`sv_cheats 1`) |
| `rpm_holster` | Holster or draw equipped weapon |
| `rpm_lockpick 0\|1` | Toggle minigame (`0` = instant skill check) |
| `rpm_lockpick_debug 1` | Print lock sweet spot angle (`sv_cheats 1`) |
| `rpm_weapon_law_debug 1` | Log weapon law detection & escalation |
| `sv_inventory_weight_enable 0\|1` | Toggle carry weight limit (`25 + 3 * STR` kg) |
| `cl_rpm_item_model 0\|1` | Toggle interactive 3D preview models in inventory/loot |
