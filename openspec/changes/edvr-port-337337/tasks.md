# Задачи для Odyssey 337764

Первый перенос (`337337`): 7/8 задач к коммиту `51729fd`. Кандидат `a291876` прошёл стенды, сборку, smoke и установку с проверкой файлов. Вылет не состоялся до обновления игры. Ниже — повторная проверка `337764`.

## 1. Профиль запуска

- [x] 1.1 Подтвердить заголовки PE, импорт, вызовы, таблицы и 11 контрольных блоков. Записать адреса и отпечатки в `edvr/docs/openxr-oculus-selection-2026-09-14.md`.
- [x] 1.2 Обновить профиль DLL, Python, SHA графического установщика, фикстуру CLI и документацию. Проверить принятие новой ревизии без обхода и отказ на неподтверждённой, `elite_oculus.py --self-test`, `elite_oculus_test` с `--game` и `--sec-image`.

## 2. Пешие функции

- [x] 2.1 Сверить таблицы и геттеры прицела головой, Eye Matrix, поля камеры и персонажа, высоту. Обновить `docs/research/native-vr-on-foot.md`, проверить `head_aim_test`, отказ при несовпадении байтов и `on_foot_height_test`.
- [x] 2.2 Сверить ADS FOV, слот, адаптер, цель и поля зума. Зафиксировать результат в журнале, проверить `scope_zoom_test`.
- [x] 2.3 Подтвердить оба переключателя пешего VR и три точки PostGUI с целями. Записать результат в журнале, проверить `native_vr_on_foot_test` и `on_foot_markers_test`.

## 3. Сборка и контрольный вылет

- [x] 3.1 Выполнить полную Windows-сборку `& 'D:\Project VSC\EDVRonFOOT\edvr\build_edvronfoot.bat' --jobs 8`, проверить стенды, квитанцию, smoke и пробную установку Steam.
- [ ] 3.2 По отдельному запросу установить кандидата при закрытой игре после dry-run, проверить `--verify-only`, версии обеих DLL и сохранность `edvr.ini`.
- [ ] 3.3 Выполнить контрольный вылет и сверить версию и журнал по инструкции ниже.

## Результаты 23 декабря

Полная сборка прошла (`Native OpenXR build and all gates passed.`), создана `edvr/build/full_build_receipt.json`. Отдельный `build\smoke.exe build\d3d11.dll` из `edvr` — `SMOKE TEST PASSED`. Стенды: прицел 167, высота 24, зум 149, пеший VR и маркеры по 124, ошибок нет. Самопроверки профиля Python и C++ по 21, C++ на Steam exe — 47 (`--game`) и 3 (`--sec-image`). Проверка графического установщика приняла оригинал и отклонила посторонний файл. Пробная установка Steam прошла без записи.

## Проверка после установки

В Quest Link запусти Odyssey из Steam в VR. В корабле проверь стерео и меню F8. На станции выйди пешком: проверь стерео, высоту камеры, HUD, подсказки и маркеры. Там, где можно достать оружие, проверь в F8 единственный переключатель прицеливания головой: `off` — ствол следует за телом, `on` — за полсекунды плавно возвращается за шлемом. У Manticore Executioner удерживай LT: увеличение в линзе должно появиться и исчезнуть при отпускании. Вернись в корабль и закрой игру.

Для проверки высоты запомни исходную настройку. Рядом с NPC в F8 → On foot → On-foot height выставь `0`, затем `+10 см` и подожди пару секунд. Камера должна плавно подняться. При возвращении в корабль сдвиг должен исчезнуть. Восстанови исходные настройки перед выходом.

В PowerShell укажи в `$candidate` полную версию обеих DLL, сверенную при установке:

```powershell
Set-Location 'D:\Project VSC\EDVRonFOOT'
$candidate = (Get-Item '.\edvr\build\d3d11.dll').VersionInfo.FileVersion
py -3.12 edvr\tools\edvr_log.py --target steam --expect-build $candidate --version
py -3.12 edvr\tools\edvr_log.py --target steam --expect-build $candidate --grep 'oculus route:|native-vr-on-foot:|on-foot hud:|on-foot markers:|on-foot height|head aim:|scope zoom:'
py -3.12 edvr\tools\edvr_log.py --target steam --tag openxr --expect-build $candidate --grep 'on_foot_height'
```

При `BUILD MISMATCH` вылет не засчитывать. Для высоты ожидаются `on-foot height +10 cm` в графическом логе и `on_foot_height,mm=100,channel=9` в OpenXR, после посадки — `mm=0`.

Сверь полную версию перед `(build` с установленным кандидатом. Ожидаются `native=1`, `profile=1`, `installed=1`, обе найденные пешие настройки, маркеры, `on-foot hud: showing the HUD panel`, `head aim: hooked` с `eye matrix`, `player identified`, `fov hooked` и ненулевые кадры линзы. Если HUD отсутствует, снять перепись отрисовки и сверить хэши шейдеров.

Перед архивированием проверить актуальность ревью. Релиз — по согласованию с Димой.
