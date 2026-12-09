# Задачи

## 1. Профиль запуска

- [x] 1.1 Статически подтвердить профиль `337337` по [проекту решения](design.md): заголовки PE, импорт, точки и цели вызовов, таблицы и 11 контрольных блоков. Результат — таблица старых и новых адресов и отпечатков в журнале `edvr/docs/openxr-oculus-selection-2026-09-14.md`.
- [x] 1.2 Обновить профиль DLL, `elite_oculus.py`, SHA графического установщика, фикстуру CLI и документацию совместимости. Проверить `elite_oculus.py --self-test`, штатную проверку нового exe и стенд `elite_oculus_test` с `--game` и `--sec-image`. CLI и графический установщик принимают новую ревизию без дополнительных ключей и отказывают на неподтверждённой.

## 2. Пешие функции

- [x] 2.1 Сверить и при необходимости перенести таблицы и геттеры прицела головой, путь Eye Matrix и используемые поля камеры/персонажа; проверить связанный путь высоты. Задокументировать подтверждения в `docs/research/native-vr-on-foot.md`, прогнать `head_aim_test` и `on_foot_height_test`. Проверить причину отказа при несовпадении байтов.
- [x] 2.2 Сверить и при необходимости перенести путь ADS FOV для зума прицела; подтвердить слот, адаптер, цель и смещения полей. Записать результат в журнал и прогнать `scope_zoom_test`.
- [x] 2.3 Подтвердить по exe оба переключателя пешего VR и три точки маркеров PostGUI с проверкой целей. Результат в журнале; `native_vr_on_foot_test` и `on_foot_markers_test` — по 124 проверки без ошибок. Проверка HUD в вылете — 3.3.

## 3. Сборка и контрольный вылет

- [x] 3.1 Выполнить `edvr-verify`: полная Windows-сборка и smoke, отчёт о прохождении стендов. Из корня проекта в PowerShell: `& 'D:\Project VSC\EDVRonFOOT\edvr\build_edvronfoot.bat' --jobs 8`. Получены `Native OpenXR build and all gates passed.`, квитанция `edvr/build/full_build_receipt.json` и `SMOKE TEST PASSED`.
- [ ] 3.2 Подготовить кандидата с версией коммита: после полной сборки закоммитить проверенные исходники и выполнить `& 'D:\Project VSC\EDVRonFOOT\edvr\build_edvronfoot.bat' --dll-only` с совпадающей квитанцией. Кандидат `a291876`: `DLL-only build passed`, `SMOKE TEST PASSED`, версия `edvronfoot-v0.1.9-1-ga291876`. После отдельного запроса на установку при закрытой игре из `D:\Project VSC\EDVRonFOOT` выполнить `py -3.12 edvr\tools\install_edvr.py --target steam --all --tag edvronfoot --keep-backups 1000 --dry-run`, затем ту же команду без `--dry-run`, затем `py -3.12 edvr\tools\install_edvr.py --target steam --all --verify-only`. Файлы кандидата сверены, прежние резервные копии сохранены, хэш пользовательского `edvr.ini` сохранился.
- [ ] 3.3 В Quest Link запустить Odyssey из Steam в VR, проверить стерео и F8 в корабле, выйти пешком на станции, проверить стерео, HUD, подсказки, наводку головой и высоту камеры. С Manticore Executioner проверить увеличение в линзе при LT и его исчезновение при отпускании. Вернуться в корабль и выйти из игры. Из корня проекта выполнить `py -3.12 edvr\tools\edvr_log.py --target steam --version`: в строке `version` перед `(build` должна стоять полная версия `edvronfoot-v0.1.9-1-ga291876`, а не просто префикс `edvronfoot-v0.1.9`. Затем выполнить `py -3.12 edvr\tools\edvr_log.py --target steam --grep 'oculus route:|native-vr-on-foot:|on-foot hud:|on-foot markers:|head aim:|scope zoom:'`. Проверить `profile=1` и `installed=1`, обе найденные пешие настройки, маркеры, `head aim: hooked` с `eye matrix`, `player identified`, `fov hooked` и ненулевые кадры линзы. Проверить работу шейдеров HUD по видимому HUD и строке `on-foot hud: showing the HUD panel`; если HUD не показан, снять перепись отрисовки и сверить хэши шейдеров.

## После вылета

- Провести отдельное ревью реализации перед архивированием. Релиз публикуется после согласования с Димой.
