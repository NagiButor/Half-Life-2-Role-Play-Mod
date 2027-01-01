================================================================
  RELOCATION: CITY 27 (HL2RPM) - Quick Install & Play Guide
================================================================
Showcase Video: https://www.youtube.com/watch?v=pT3lXgiAWKI
Releases:       https://github.com/NagiButor/Half-Life-2-Role-Play-Mod/releases

----------------
  ENGLISH
----------------
1. Steam prerequisites:
   - Half-Life 2 (20th Anniversary build includes Episode One & Episode Two).
   - Source SDK Base 2013 Multiplayer (AppID 243750, free under Steam -> Library -> Tools).
     IMPORTANT: Keep it on the default 64-bit branch (Properties -> Betas -> None),
     so 'hl2_win64.exe' is present.

2. Extract archives into <Steam>\steamapps\sourcemods\ :
   - hl2rpm-v0.9.zip                 -> sourcemods\hl2rpm\          (required)
   - hl2rpm-mapbase-content-v7.2.zip -> sourcemods\mapbase_*\       (required if you don't already have Mapbase)
   - hl2rpm-pbr-pack-v0.7.zip        -> merges into sourcemods\hl2rpm\materials\pbr\ (recommended for full PBR)

3. Launch:
   - Double-click 'Play_Relocation_City27.bat' (auto-checks prerequisites, can auto-fix
     gameinfo.txt if Half-Life 2 is installed on a different Steam drive, and launches x64).
   - Or restart Steam and launch "Relocation: City 27" from your Steam Library.
   - To run diagnostics only: double-click 'Check_Install.bat'.
   - Low-end / legacy GPU fallback: run in terminal:
       Play_Relocation_City27.bat -Forward

4. In the City 27 campaign build, New Game opens West Station
   (c27_station). The base v0.9 archive alone still starts on gm_c17map.
   A Git checkout or a local preview does not update Steam's files.
   The original test maps remain available via the console.
   - gm_c17map    (large City 17 urban map)
   - canyon_loop  (driving loop for Jalopy dual deferred headlights & GTA orbit camera)
   - test_2026    (minimal vehicle/lighting test map)
   Open console (~) and type: map canyon_loop

5. Useful hotkeys:
   - F            Flashlight / Vehicle dual deferred headlights
   - V            Toggle 1st / 3rd person (GTA-style orbit camera inside vehicles)
   - F1           Timecycle & Weather Editor (19 presets + Light Editor button)
   - F2           Deferred Light Editor
   - I / Tab      Inventory
   - H            Draw / holster weapon
   - G            Drop weapon
   - X            Phys-grab item (without inventory pickup)
   - F6 / F9      Quick save / Quick load (64-bit .rpmsav)
   - ~            Developer console

   Note: On first map load, POM heightmap caches (cache\pom\) are generated
   automatically once, which may slightly extend the first load.

6. Mapping (Hammer++):
   - Download 'hl2rpm-hammerpp-config-v0.9.zip' (and 'hl2rpm-mapsrc-v0.9.zip') from Releases
     and run 'Install_HammerPP.bat'.

----------------
  RUSSIAN / РУССКИЙ
----------------
1. Что нужно установить в Steam:
   - Half-Life 2 (юбилейная версия уже включает Episode One и Episode Two).
   - Source SDK Base 2013 Multiplayer (AppID 243750, бесплатно в Steam -> Библиотека -> Инструменты).
     ВАЖНО: оставьте стандартную 64-битную ветку (Свойства -> Бета-версии -> Нет),
     чтобы в папке присутствовал 'hl2_win64.exe'.

2. Распакуйте архивы в <Steam>\steamapps\sourcemods\ :
   - hl2rpm-v0.9.zip                 -> sourcemods\hl2rpm\          (обязательно)
   - hl2rpm-mapbase-content-v7.2.zip -> sourcemods\mapbase_*\       (обязательно, если Mapbase ещё не стоит)
   - hl2rpm-pbr-pack-v0.7.zip        -> слияние в sourcemods\hl2rpm\materials\pbr\ (рекомендуется для полного PBR)

3. Запуск:
   - Запустите 'Play_Relocation_City27.bat' — скрипт сам проверит SDK x64, Mapbase,
     при необходимости автоматически пропишет путь к Half-Life 2 в gameinfo.txt (если игра
     стоит на другом диске) и запустит мод сразу без перезапуска Steam.
   - Либо перезапустите Steam и запустите "Relocation: City 27" из библиотеки.
   - Только проверка установки: 'Check_Install.bat'.
   - Запуск в обычном Forward-рендере: Play_Relocation_City27.bat -Forward

4. В сборке с кампанией «Новая игра» открывает Западный вокзал
   (c27_station). В базовом архиве v0.9 стартовой остаётся gm_c17map.
   Обновление исходников или отдельной тестовой сборки не меняет
   установку Steam. Прежние тестовые карты доступны через консоль.
   - gm_c17map    (большая карта Сити 17)
   - canyon_loop  (трасса для машины с фарами и GTA-камерой)
   - test_2026    (небольшая тестовая карта)
   Сменить карту через консоль (~): map canyon_loop

5. Горячие клавиши:
   - F            Фонарик / фары машины
   - V            Вид от 1-го / 3-го лица (GTA-камера в транспорте)
   - F1           Редактор погоды и времени суток (19 пресетов)
   - F2           Редактор deferred-света
   - I / Tab      Инвентарь
   - H            Достать / убрать оружие
   - G            Выбросить оружие
   - X            Взять предмет в руки (без подбора в инвентарь)
   - F6 / F9      Быстрое сохранение / загрузка (64-bit .rpmsav)

   Примечание: при первом запуске карты автоматически сгенерируется кэш рельефа POM
   (cache\pom\), последующие загрузки будут быстрее.

6. Маппинг (Hammer++):
   - Скачайте 'hl2rpm-hammerpp-config-v0.9.zip' (и 'hl2rpm-mapsrc-v0.9.zip') со страницы
     релизов и запустите 'Install_HammerPP.bat'.

----------------------------------------------------------------
Credits: Valve (Source SDK 2013), Mapbase (https://github.com/mapbase-source/source-sdk-2013),
Biohazard90 (Alien Swarm Deferred), Sebastien Hillaire (Sky LUT), Timothy Lottes (FXAA 3.11),
ficool2 (Hammer++: https://ficool2.github.io/HammerPlusPlus-Website/).
