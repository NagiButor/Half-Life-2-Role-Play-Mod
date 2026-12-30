# Проверка проводов, частиц и поздних проходов

Запускайте из корня исходников SDK. Проигрывание в обычном клиенте и проверка при движении нужны дополнительно. Туры фиксируют камеру и дают парные снимки для измерения конкретных дефектов.

Переменная `$sdk` указывает на Source SDK Base 2013 Multiplayer, `$mod` на папку hl2rpm с игровыми ресурсами, `$stage` на hl2rpm проверяемой сборки с согласованными DLL и VCS. Для площади потребуются полная сборка кампании `$city` и каталог проверенных вариантов света `$timed` для того же BSP. Скрипт сверяет контрольные суммы. Используйте пустой каталог для каждого прогона. Для чтения снимков установите Pillow и NumPy.

## Провода

```powershell
$perf = 'hl2rpm_extras/tools/perf'
$run = 'E:\Bench\AirLayers'
$opts = @('--mode', '960m', '--stage', $stage, '--mod', $mod, '--sdk', $sdk, '--seconds', '4')
python "$perf/meridian.py" d1_trainstation_02 @opts --out "$run/piazza" --fov 76 --tour "$perf/meridian_piazza.txt"
python "$perf/meridian.py" d2_coast_05 @opts --out "$run/shore" --fov 90 --tour "$perf/meridian_shore.txt"
python "$perf/meridian.py" c27_square @opts --out "$run/wires" --fov 90 --tour "$perf/meridian_wires.txt" --story $city --fpgi "$city/maps/fpgi/c27_square.fpgi" --timed $timed
python "$perf/check_catenary.py" "$run/piazza" "$run/shore" "$run/wires"
```

На каждом маршруте снимки `empty` и `mistempty` дают фон при `r_drawropes 0`. В остальных ракурсах провода видны. Внутреннее разрешение 1440 × 810, вывод 1920 × 1080. Зафиксированы высота камеры, угол обзора и границы измерения. В полосе проводов проверяются число пикселей темнее фона более чем на 14 уровней, число светлее более чем на 25 и 99,8-й процентиль потемнения. Это значения готового изображения в диапазоне 0–255, зависящие от тональной коррекции и покрытия пикселя. Порог для ближайшей линии на фоне Цитадели выше, чем для дальней контактной сети на мосту.

При сравнении проверьте также опоры и антенны на крышах, переход с неба на стену, диагонали тросов, листву и сетку на просвет. Смотрите полный кадр при ясной погоде, в густом тумане, в дождь и ночью. Ракурс `off` отключает только погодную дымку. На движущейся камере проверьте скачки яркости, двойные контуры и сохранение тонких деталей при [TAA и TAAU](temporal.md).

## Маска цепи

```powershell
New-Item -ItemType Directory -Force "$run/maps" | Out-Null
python "$perf/make_cable_lab.py" "$run/maps"
& "$perf/compile_fixture.ps1" -Sdk $sdk -Game $mod -Vmf "$run/maps/rpm_lab_cable.vmf"
$rope = @('rpm_lab_cable', '--width', '1280', '--height', '720', '--fov', '90', '--bsp', "$run/maps/rpm_lab_cable.bsp", '--tour', "$perf/meridian_cable_lab.txt")
python "$perf/meridian.py" @rope @opts --out "$run/chain"
python "$perf/meridian.py" @rope --mode forward --stage $stage --mod $mod --sdk $sdk --seconds 4 --out "$run/reference"
python "$perf/check_catenary.py" "$run/chain" "$run/reference"
```

В ракурсе `cutout` штатная маска `dx8chain` должна читаться на стене и на фоне неба. Проверка убирает градиент фона и измеряет перепад яркости и число переходов через середину диапазона. Сравните с Forward. Для реальных крупных планов цепи нужны объёмные звенья. Ещё три материала на стенде проверяйте при движении и в ракурсах `far`, `mist`, `nearfog`, `rain` и `dark`.

## Луч, свечение, пар и дым

```powershell
New-Item -ItemType Directory -Force "$run/maps" | Out-Null
python "$perf/make_layer_lab.py" "$run/maps"
& "$perf/compile_fixture.ps1" -Sdk $sdk -Game $mod -Vmf "$run/maps/rpm_lab_layers.vmf"
python "$perf/meridian.py" rpm_lab_layers @opts --width 1280 --height 720 --fov 90 --out "$run/layers" --bsp "$run/maps/rpm_lab_layers.bsp" --tour "$perf/meridian_layers.txt"
python "$perf/check_layer_lab.py" "$run/layers"
```

Техническая сцена находится вне кампании. Два ряда на расстояниях 512 и 2048 HU сохраняют угловой размер ориентиров. Дальняя стенка находится за эффектами. Проверка вычитает кадр с отключёнными источниками на той же дистанции, измеряет контраст луча, спрайта, пара и дыма. У дыма ночью сравнивается яркость с соседней стеной. Исчезновение луча или дыма считается отказом. Колебания частиц дают разброс, поэтому сохраняйте все снимки и повторяйте пограничные результаты.

Кадры `pcfoff`, `pcf`, `pcfnight`, `clear`, `wet` предназначены для осмотра. Числовая проверка двух рядов не покрывает все варианты материалов из PCF. Сверяйте фактически загруженные шейдеры в `hl2rpm/logs/meridian/separate.tsv`. Дополнительно выполните [проверку камер неба](meridian-atmosphere.md).
