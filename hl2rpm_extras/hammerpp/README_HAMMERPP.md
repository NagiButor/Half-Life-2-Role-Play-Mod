# Relocation: City 27 — Hammer++ & Hammer (x64) Config Pack

Ready-to-use configuration pack for **Hammer++** (and stock x64 **Hammer**) targeting **Relocation: City 27** on **Source SDK Base 2013 Multiplayer (AppID `243750`, x64 TF2 branch)**.

> **Note on Hammer++ binaries:** Per ficool2's distribution rules, proprietary Hammer++ binaries (`hammerplusplus.exe`, `hammerplusplus_dll.dll`) are not redistributed inside this archive. Download the official **Source SDK Base 2013 Multiplayer (x64)** build from:  
> https://ficool2.github.io/HammerPlusPlus-Website/download.html

## Quick Setup (1 Click)

1. Install **Source SDK Base 2013 Multiplayer** (AppID `243750`, default 64-bit branch) and extract `hl2rpm-v0.9.zip` into `<Steam>\steamapps\sourcemods\hl2rpm\`.
2. Download **Hammer++** (Source SDK Base 2013 Multiplayer x64 build) from the official link above and extract it into:
   `<Steam>\steamapps\common\Source SDK Base 2013 Multiplayer\bin\x64\`
3. Extract this archive (`hl2rpm-hammerpp-config-v0.9.zip`) anywhere and double-click **`Install_HammerPP.bat`**.
   - Auto-detects Steam and all library folders across drives (`libraryfolders.vdf`).
   - Copies all 7 FGD files into `sourcemods\hl2rpm\fgd\`.
   - Installs clean `hammerplusplus_sequences.cfg`, `hammerplusplus_keybindings.cfg`, `hammerplusplus_settings.ini`, and `hammerplusplus_vgui.vdf` (backing up any existing files first).
   - Generates both `hammerplusplus\hammerplusplus_gameconfig.txt` and stock `GameConfig.txt` with your exact local paths and the required FGD load order:
     1. `commentary.fgd`
     2. `deferred.fgd`
     3. `halflife2_vizzys.fgd`
     4. `hl2rpm.fgd`
     5. `hammerplusplus_fgd.fgd`
   - Creates `sourcemods\hl2rpm\Launch_HammerPP.bat`.
4. *(Optional)* Extract `hl2rpm-mapsrc-v0.9.zip` into `sourcemods\hl2rpm\` (`sourcemods\hl2rpm\mapsrc\`) to open `canyon_loop.vmf` and `test_2026.vmf`.

### Custom Paths / CLI Usage
```powershell
powershell -ExecutionPolicy Bypass -File .\setup_hammerpp.ps1 -SdkDir "D:\SteamLibrary\steamapps\common\Source SDK Base 2013 Multiplayer" -ModDir "C:\Program Files (x86)\Steam\steamapps\sourcemods\hl2rpm" -MapSrcDir "D:\MyMaps\mapsrc"
```
Add `-DryRun` to preview actions without modifying files.

### Included Compile Presets (`F9` → Expert)
- **`Deferred (VBSP only)`** — fastest iteration for maps lit purely with dynamic deferred PBR lights & sky/timecycle.
- **`Default`** / **`Fast`** — standard `vbsp` + `vvis` + `vrad`.
- **`LDR + HDR Full Compile`** / **`-final`** — full lighting compile for both Deferred and Forward (`-nodeferred`) fallback compatibility.
- **`Run Map in Engine Fullscreen`** / **`Windowed`** — launch active map without recompiling.

---

## Быстрая установка (RU)

1. Установите **Source SDK Base 2013 Multiplayer** (AppID `243750`, стандартная 64-битная ветка) и распакуйте `hl2rpm-v0.9.zip` в `<Steam>\steamapps\sourcemods\hl2rpm\`.
2. Скачайте **Hammer++** (сборка **Source SDK Base 2013 Multiplayer x64**) с официального сайта:  
   https://ficool2.github.io/HammerPlusPlus-Website/download.html  
   и распакуйте в `<Steam>\steamapps\common\Source SDK Base 2013 Multiplayer\bin\x64\`. *(Бинарники Hammer++ не включены в архив из-за лицензии автора ficool2.)*
3. Запустите **`Install_HammerPP.bat`** — скрипт сам найдёт Steam/SDK/мод на любом диске, скопирует все 7 FGD в нужной последовательности, установит конфиги и пресеты компиляции (включая **`Deferred (VBSP only)`**), пропишет локальные пути (с резервными копиями `.bak_*`) и создаст `Launch_HammerPP.bat` внутри `hl2rpm\`.
4. *(Опционально)* Распакуйте `hl2rpm-mapsrc-v0.9.zip` в `sourcemods\hl2rpm\` (`mapsrc\`), чтобы открыть `canyon_loop.vmf` и `test_2026.vmf`.
