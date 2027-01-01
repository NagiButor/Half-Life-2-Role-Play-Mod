# City 27 civilian parcel motion

The square bench uses the ordinary chair marker. A citizen who actually holds
`weapon_citizenpackage` uses `rpm_parcel_chair_enter`, `idle` and `exit` instead
of the matching empty-handed actions. The navigator also blends into the new
entry pose on approach. No prop is spawned or stowed. Losing the weapon before
starting a new action selects the normal chair again. Older rigs without those
sequences still use the ordinary motions.

The female and male shared wrappers retain the two installed includes in
their existing order and append one library each. The original shared and
gesture libraries remain local. The new clips use the same `rpm_seat_h` blend
as the existing chairs, at 10, 17 and 24 Hammer units. The receiving pose on
each skeleton supplies the finger pose and the relation between the wrists.

## Local check

Use the Python environment for City 27 art (NumPy and Blender's `bpy`) and
the x64 multiplayer SDK. With the SDK and installed mod directories in
`$sdk` and `$mod`, run in this directory from PowerShell.

```powershell
$preview = Join-Path $env:TEMP ("parcel-" + [guid]::NewGuid())
& $env:CITY27_BLENDER_PYTHON build_parcel.py --sdk $sdk --mod $mod --out $preview
& $env:CITY27_BLENDER_PYTHON check_parcel.py --sdk $sdk --mod $mod --game "$preview/hl2rpm" --heights 16
```

The first command writes SMD, QC, logs and the compiled models in a new
folder. The second decodes the compiled motions and checks the right-hand
package against the body, legs and head on the two residents and the worker.
Hand and arm contact is intentional. Use `--heights 10 13 17 20 24 --step 10`
to sample additional heights. This check excludes aim, gaze and navigation
layers. In the game, watch an actual walk from the issuer through the turn,
sit, seal check and stand. Also load an older save with a seated carrier and
compare an empty-handed neighbour. With `ai_debug_actbusy 4`, check the
sequence choice before the last footstep and at the start of each action.

Use `stage_campaign.py` for a playable package. It compiles both skeletons
outside the installation and records the mount digests before compilation.
The release tool checks the predecessor digests, include order, sequence names
and model checksums, and keeps the policy file out of the installation. Do
not copy a shared wrapper on its own.
