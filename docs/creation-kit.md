# HL2RPM Creation Kit, Hammer++ & Debugging Workflow

For visual authoring of dialogs, quests, items, factions, terminals, world placement, and NPC schedules, HL2RPM ships a dedicated desktop editor: **HL2RPM Creation Kit** (`hl2rpm_extras/tools/dialog_editor`).

---

## 1. Running & Building HL2RPM Creation Kit

### Prerequisites (Running from Source)
- Python 3.12+ (tested on Python 3.14)
- Install dependencies from `hl2rpm_extras/tools/dialog_editor/requirements.txt`:
  ```powershell
  pip install PySide6-Essentials>=6.8 numpy>=2.0 pillow>=10 PyOpenGL pyinstaller>=6.10
  ```
- Optional: `ffmpeg` (set path in **Project → Settings**) for automatic conversion of MP3 / non-16-bit WAV audio into Source 44.1 kHz mono PCM.

### Launching the Editor
```powershell
cd hl2rpm_extras\tools\dialog_editor
python hl2rpm_creation_kit.py [path\to\project.hl2dlg]
```

### Building a Standalone Windows `.exe`
```powershell
cd hl2rpm_extras\tools\dialog_editor
powershell -File build_editor.ps1
```

---

## 2. Creation Kit Workspace Overview

### Central Viewports
- **Map Viewport (`Ctrl+1`):**
  - OpenGL 3D viewport loading compiled `.bsp` maps (brushes, displacements, static/dynamic/physics props, Hammer entities, VPK + loose materials) **or** live uncompiled `.vmf` geometry (auto-reloads every `1.5 s` when saved in Hammer++!).
  - **Controls:** `Z` free-fly camera, 3D Move/Rotate gizmos (`Ctrl` snaps `16 u` / `15°`; `Space` toggles mode), `End` drop-to-ground, `Ctrl+C/V` (even across maps), `Ctrl+D` duplicate, `F` focus.
  - **Live Previews:** GECK-style furniture/seat pose mannequins, animated 24-hour NPC schedules (scrub the time slider to watch NPCs patrol/sit/sleep), nav nodes, and real-time shadow-mapped lighting preview.
  - **One-Click Actions:** `F9` saves VMF edits + compiles map (`hl2rpm_vbsp`/`vvis`/`vrad` with backup), `F6` launches the game right at the viewport camera.
- **Dialog Graph (`Ctrl+2`):**
  - Visual node-based branching dialog editor with drag-and-drop voice WAV attachment, auto-layout (`Ctrl+L`), live multi-language preview switcher, search (`Ctrl+F`), full Undo/Redo, and an interactive **Dialog & Quest Simulator (`F5`)**.

### Project Dock Tabs (Left Panel)
1. **NPC** — Create/import NPCs, attach dialogs, edit actor stats, daily AI schedules, vendors, and barks.
2. **Objects** — Drag-and-drop onto the 3D map: NPCs, activity/seat markers (`sit`/`sleep`/`eat`/`lean`/`work`/`guard`), items, loot containers, 3D terminals, brushless map transitions, discovery zones, sounds, `rpm_spawner`, patrol paths, and direct Hammer VMF entities (`prop_static`, `light_deferred`, `light_deferred_spot`).
3. **Models** — Searchable 3D thumbnail browser + standalone **Model Viewer** (plays `.mdl` + `$includemodel` animations, skins, and bones).
4. **Cell View** — Hierarchical list of all objects on the active map.
5. **Quests** — Visual stage, objective (`go`, `collect`, `kill`, `talk`, `use`, `cond`, `custom`), reward, and fail-condition editor.
6. **Logic** — Global flags/vars (`globals.txt`), reactive `events.txt`, shared dialog topics, and **3D Terminals (`terminals.txt`)**.
7. **Factions** — Faction definitions and inter-faction disposition matrix (`factions.txt`).
8. **Items** — Custom item database (`items.txt`), stock HL2 preset importer, and randomized **Loot Lists (`lootlists.txt`)**.
9. **Sound** — Music (`music.txt`), zone soundscapes (`soundscapes_hl2rpm.txt`), and shared NPC bark sets (`barks.txt`) with auto-lipsync.
10. **RPG** — SPECIAL rules, skills, perks, traits (`rpg.txt`), and New Game setup (`newgame.txt`).

### Built-In Wizards & Live Game Integration
- **Wizards:** Quick-create a **Trader**, a **Fetch/Kill/Talk Quest**, or a **Civil Protection Patrol** (NPC + path + routine package).
- **Validation (`F7`):** Checks broken node links, missing item/quest/faction IDs, missing audio, and invalid markers; double-clicking jumps straight to the error.
- **Save & Auto-Export (`Ctrl+S`):** Saves the `.hl2dlg` JSON project (auto-backup every 5 min), converts audio, generates English/Russian `.vcd` scenes + embedded RIFF `VDAT` lip-sync phonemes for changed lines, and writes all `scripts/{dialogs,npcs,world,rpg}/*.txt` into your mod folder.
- **Live Reload (`F8`):** Pushes `dialog_reload` / world reload straight into a running `hl2_win64.exe` instance via `-hijack`.

---

## 3. Hammer++ FGD & Config Setup

For automatic 1-click setup, install the official **Source SDK Base 2013 Multiplayer (x64)** build of [Hammer++](https://ficool2.github.io/HammerPlusPlus-Website/download.html) into `Source SDK Base 2013 Multiplayer\bin\x64\`, then run **`Install_HammerPP.bat`** from `hl2rpm-hammerpp-config-vX.Y.zip` (or `hl2rpm_extras/hammerpp/`). It auto-detects your Steam libraries, copies all FGDs, installs the `Deferred (VBSP only)` compile preset, and generates `hammerplusplus_gameconfig.txt` and `GameConfig.txt` with your local paths.

For manual setup, FGDs are shipped in `hl2rpm_extras/fgd/` (and in `hl2rpm-fgds-vX.Y.zip` on [Releases](../../releases)). Configure Hammer++ to load them in this **exact order**:

1. `commentary.fgd`
2. `deferred.fgd`
3. `halflife2_vizzys.fgd`
4. `hl2rpm.fgd`
5. `hammerplusplus_fgd.fgd`

Validate custom FGD edits with:
```powershell
python hl2rpm_extras/tools/fgdcheck.py hl2rpm_extras/fgd/hl2rpm.fgd
```

### Map Compilation Reminders
- Use HL2RPM's custom compilers (`hl2rpm_vbsp.exe`, `hl2rpm_vvis.exe`, `hl2rpm_vrad.exe`) when compiling maps with `hl2rpm` entities or `rpm_claude_task` markers.
- Keep compiled `.bsp` filenames **≤ 31 characters** (required by the 64-bit `.rpmsav` save system).
- Always include a `light_environment`, `env_cubemap`s, and a standard `skyname` (e.g. `sky_day01_04`) so your map looks properly lit in both Deferred PBR and Vanilla Forward (`-nodeferred`) modes.

---

## 4. Playtesting & Automated Crash Debugging

- Launch with **`-condebug`** to stream console output to `hl2rpm/console.log`.
- Launch with **`-nodeferred -stockmenu`** to test Forward renderer / vanilla HL2 parity.
- **Automated Crash Debugger:** On any crash, HL2RPM automatically writes a minidump + stack trace report into `hl2rpm/crashes/`. Use `hl2rpm_extras/crashtools/` or `rpm_crash_*` ConCommands to inspect crash reports.
- **GPU Performance Profiler:** Toggle `r_hl2rpm_gpuprof 1` + `cl_rpm_fps 1` in-game to inspect per-pass millisecond budgets across G-buffer, CSM, deferred lights, volumetrics, SSR, and post-processing.
