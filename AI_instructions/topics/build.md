# Сборка C++ и шейдеров (ShaderCompile235)

> Общая техническая справка для любой AI-модели. Правила — `../PROJECT.md`, статус — `../CURRENT_STATUS.md`. Команды ниже запускать из git-корня `sp/src`; пути описывают установку пользователя.

## Сборка C++

Visual Studio 2022 Community: `E:\Programs\Microsoft Visual Studio\Community 2022`, тулсет v143, платформа Win32.

```powershell
$msb = "E:\Programs\Microsoft Visual Studio\Community 2022\MSBuild\Current\Bin\MSBuild.exe"
# client.dll / server.dll
& $msb "game\client\client_episodic.vcxproj" /p:Configuration=Release /p:Platform=Win32 /m
& $msb "game\server\server_episodic.vcxproj" /p:Configuration=Release /p:Platform=Win32 /m
# game_shader_dx9.dll (C++ часть шейдеров)
& $msb "materialsystem\stdshaders\game_shader_dx9_episodic.vcxproj" /p:Configuration=Release /p:Platform=Win32 /m
```
(пути относительно `sp\src`). Решения: `games.sln`, `shaders.sln`, `everything.sln`.

- PostBuild-события в `client_episodic`, `server_episodic` и `game_shader_dx9_episodic` уже копируют DLL в `E:\Steam\steamapps\sourcemods\hl2rpm\bin`. Если копирование падает — скорее всего запущена игра и DLL заблокирована.
- Предупреждение «This VCPROJ is out of sync with its VPC scripts» ожидаемо (vcxproj правятся вручную) — игнорировать, VPC не запускать.
- Используются только проекты `*_episodic` (не `*_hl2`). Выходные каталоги: `Release_mod_episodic` / `Release_dx9_mod_episodic`.
- В сообщениях компилятора кириллица из‑за локали MSVC может выводиться кракозябрами — ориентироваться на коды ошибок (C2065 и т.п.).

## Сборка x64 (Source SDK 2025, `sdk-2025-x64\src`)

Основной рантайм мода с 2026-11-29 — 64-битный `E:\Steam\steamapps\common\Source SDK Base 2013 Multiplayer\hl2_win64.exe` (`AppID 243750`). Исходники x64-порта лежат отдельно в `E:\SourceModding\HL2RPMSOURCE\sdk-2025-x64\src` (решение `hl2rpm_x64.sln`, тулсет `v143`, платформа `x64`), тогда как `sp\src` и `hl2rpm\bin\*.dll` сохранены для 32-битного Hammer++.

```powershell
$msb = "E:\Programs\Microsoft Visual Studio\Community 2022\MSBuild\Current\Bin\MSBuild.exe"
$src = "E:\SourceModding\HL2RPMSOURCE\sdk-2025-x64\src"
# При необходимости пересобрать 7 статических x64-библиотек (-> lib\public\x64\*.lib):
# tier1, mathlib, raytrace, responserules\runtime\responserules, vscript, vgui2\vgui_controls, vgui2\matsys_controls
# Игровые и шейдерные DLL (/p:BuildProjectReferences=false позволяет собирать параллельно без блокировки .lib):
& $msb "$src\game\client\client_episodic.vcxproj" /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /m
& $msb "$src\game\server\server_episodic.vcxproj" /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /m
& $msb "$src\materialsystem\stdshaders\game_shader_dx9_episodic.vcxproj" /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /m
```

- Выходные каталоги: `Release_mod_episodic_x64` и `Release_dx9_mod_episodic_x64`; PostBuild копирует `.dll` и `.pdb` в `E:\Steam\steamapps\sourcemods\hl2rpm\bin\x64\` (закрытый `bin\x64\engine.dll` сам подставляет `\x64` к `gamebin "|gameinfo_path|bin"`). VPC в `sdk-2025-x64\src` не запускать.
- **Инварианты ABI x64 (не ломать при мержах с 2025 SDK):**
  - `public/vgui_controls/Panel.h`: `bool CanAnimate() const` обязан оставаться **невиртуальным** (`vgui::Panel` = ровно 212 виртуальных слотов, как в закрытых `bin\x64\GameUI.dll` и `engine.dll`), а обходы `GetChild(i)` в `vgui_controls` должны проверять указатель на `NULL` (кросс-модульные панели `CGameUIVisible`).
  - `public/shaderlib/cshader.h`: сохранять `ShaderIndexFactory::MakeStatic` / `MakeDynamic` для `.inc`-заголовков `ShaderCompile235`.
  - `materialsystem/stdshaders/commandbuilder.h`: `ShaderAPITextureHandle_t` (`intp`) на x64 равен **8 байтам** — сериализовать только через `m_Storage.Put( hTexture )` (не `PutInt`) при `alignas(8)` буфере.
  - `public/materialsystem/imaterialsystem.h`: кастомные поля `FlashlightState_t` (`ASW_PROJECTED_TEXTURES`, `m_bAlwaysDraw`) должны располагаться строго **после** `m_bScissor..m_nBottom`, чтобы не сдвигать поля `CShadowMgr` в `engine.dll`.
  - `public/datamap.h`: `FIELD_EDICT` должен иметь `sizeof(edict_t *)` (8 байт, в стоке 2025 ошибочно оставлен `sizeof(int)`).

## Компиляция шейдеров (ShaderCompile235)

Исходники `.fxc` лежат в `sp\src\materialsystem\stdshaders`. Компилятор: `sp\src\game\ShaderCompile235\bin\ShaderCompile.exe` (standalone, без perl/DXSDK). Штатные `buildshaders.bat`/`buildepisodicshaders.bat` не использовать — они собирают всё.

```powershell
$sc = "E:\SourceModding\HL2RPMSOURCE\source-sdk-2013-mapbase-v8.0\sp\src\game\ShaderCompile235\bin\ShaderCompile.exe"
cd "E:\SourceModding\HL2RPMSOURCE\source-sdk-2013-mapbase-v8.0\sp\src\materialsystem\stdshaders"
# один шейдер: -ver 30 для *_ps30/*_vs30, -ver 20b для *_ps20b/*_vs20
& $sc -ver 30 -shaderpath . lightingpass_global_ps30.fxc
# только .inc-заголовок (без компиляции комбо): добавить -dynamic
```
Или списком через `process_shaders.ps1 -File <список.txt> -Version 30`.

- **Какой `.inc` видит C++:** в `game_shader_dx9_episodic.vcxproj` include-пути идут `fxctmp9;vshtmp9;include`, т.е. C++ берёт `.inc` из `fxctmp9\` (старый формат, классы `sdk_*`), а ShaderCompile235 пишет новые в `include\` (классы `SDK_*`). Если комбо шейдера меняются — обновить и `fxctmp9\<name>.inc` (копия из `include\` с заменой `SDK_`→`sdk_` в именах), иначе `.vcs` и C++ разойдутся → «Using invalid shader combo» → `Error()` → краш (так падали декали от пуль, 2026-09).
- **Проверка рассинхрона:** `python materialsystem\stdshaders\check_shader_combos.py` — сверяет каждый `.vcs` в `hl2rpm\shaders\fxc` с `.inc`, против которого собран C++ (число и порядок комбо). Запускать после любой компиляции шейдеров; должно быть `0 mismatched`.
- Новый fxc не принимает `register( D3DVERTEXTEXTURESAMPLER0, s0 )` (X3089) — писать `register( s0 )`.
- Hammer++ держит `hl2rpm\bin\game_shader_dx9.dll` открытой → PostBuild падает и удаляет собранную DLL. Либо закрыть Hammer, либо переименовать занятую DLL (`*.old_inuse`) и пересобрать.
- Выход: `.vcs` → `stdshaders\shaders\fxc\`, `.inc` → `stdshaders\include\`. После компиляции **скопировать нужные `.vcs` в `E:\Steam\steamapps\sourcemods\hl2rpm\shaders\fxc\`**.
- При изменении комбо/констант в `.fxc` сначала обновить `.inc`, затем пересобрать `game_shader_dx9_episodic` (C++ использует `.inc`; ошибки вида `vsh_forgot_to_set_dynamic_X` / необъявленные `iShadowMode` означают рассинхрон `.cpp` и `.inc`).
- Списки шейдеров мода: `stdshaders\hl2rpm_custom.txt` (используемые модом) и `stdshaders\deferred_shaders.txt` (весь deferred-набор). Добавляя новый шейдер, дописать его в `hl2rpm_custom.txt`.
