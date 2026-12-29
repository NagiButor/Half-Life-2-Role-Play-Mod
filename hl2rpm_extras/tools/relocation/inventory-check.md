# Inventory and district saves

Use a disposable slot on West Square near the chemist. The outside door and the
stairs inside make a short round trip. Use the English inventory, a gun with a
partly used magazine and a separate pack. Compare `weapon_dump` with
`inventory_dump`. The reserve in the first is a view of the packs in the second.
Count it once.

## Regression route

* Start with an MP7 holding 12 rounds and no reserve. Set
  `sv_inventory_move_clip_to_inventory 0`. Drop it with G, change the setting
  to 1 and take it back with E. Equipping it must give 12 loaded and 0 spare.
  Repeat with the weapon stowed and R in the inventory.
* With 1 at the moment of dropping, expect 0 loaded and 12 spare. Drop the
  pack too. Save, reload, change the setting, pick both up, equip and tap
  reload. Expect 12 loaded and 0 spare. Picking up twice must not work.
* Leave a loaded MP7 on the pavement. Go into the chemist, return and take
  it. The gun belongs only to the street. Confirm that the original magazine
  survived the two door loads.
* Put a second, empty MP7 and another 45 rounds in the bag. Split the 45 with
  X. Verify 23 and 22 and two separate gun rows. Equip the 12-round gun.
  Save and restore. The other must still be empty. Drop the 23, check that
  22 remain, then take the 23 back. At a wall with no room to drop the
  equipped gun, R must leave it in hand.
* For a reward check, use `inventory_add weapon_rpg` and
  `inventory_add item_rpg_round` once each on an empty rocket reserve. Equip
  the launcher. G then E and re-equip should leave one rocket. Fire it
  away from people, then repeat the drop with G and with inventory R. No
  rockets should reappear. Stock launchers found in the world keep their
  initial map pickup ammo.
* Drop a frag grenade with R and pick it back up. Stow it, switch to the
  pipe and switch back. The grenade travels with its inventory entry.

## Load compatibility

New drops carry the physical clip or partial pack count in the saved entity.
A setting change only affects future drops. Old `RPMDroppedAmmo` records lack
the unload flag. Load those slots with the setting used when dropping the gun,
then save to a new slot. For a legacy gun the import resolves the old duplicate
clip once. It never restores a second copy of the previous owner's reserve.
