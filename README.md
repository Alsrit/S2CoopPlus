# S2CoopPlus — Netcode Fixes, Crossplay Parity & Sector Events for Synthetik 2

Модификация **S2CoopPlus v1.2** для **Synthetik 2** (Steam, кроссплей Linux Proton <-> Windows Steam), исправляющая сетевые вылеты и рассинхроны без модификации `Synthetik2.exe` / `GameAssembly.dll` на диске и добавляющая **24 модификатора сложности** + **30 событий сектора** на data-driven локальной логике с автоматической приостановкой после зачистки этажа.

## Возможности
- **Чистый рантайм-загрузчик (`version.dll` -> `S2CoopPlus.dll`)**:
  - Все 16 экспортов `version.dll` (`*A` и `*W`) проксируются в системную библиотеку; не затрагивает `Synthetik2.exe`, `GameAssembly.dll` и существующие файлы `NetFix*`.
  - x64 near-trampoline движок (`hook_x64`) + `VEH`-защита совместимы с Proton Experimental и Windows 10/11.
- **Исправления Netcode (`N1–N6`)**:
  - `N1`: Увеличение `NoMessageTimeoutSeconds` (`3.0s -> 15.0s`), `ConnectAttemptTimeoutSeconds -> 15.0s`, `RelayReadyTimeoutSeconds -> 12.0s`.
  - `N2`: Подавление единичных транзиентных ошибок `NetworkError` в `LobbyServiceBase.RunKeepaliveLoopAsync` / `ForceDisconnect` (окно 30 с, порог 3).
  - `N3`: Увеличение попыток P2P-подключения (`4 -> 10`), 20-секундный грейс верификации, защита от преждевременного `CannotVerifyGameServer`.
  - `N4`: Очередь отложенного воспроизведения (**Deferred Replay Queue**, 256 слотов, TTL 120 кадров), перехват управляемых `Il2CppException*` (`0xE06D7363`) через `invoke_n4_guarded`, предпроверка `ShopsSerializationManagerClient._receivedShopCreationIDs.ContainsKey` и защита `Pickup`, `Actions`, `Shops`, `S2NetworkManager.OnGameManagerCampaignEnd`.
  - `N5`: Стабилизация миникарты (`LockMinimapNorth=1`) в мультиплеере.
  - `N6`: Кроссплейный протокол `S2CP` поверх кадров `0xF9` на `NetworkingPipeline.Reliable (0)` (`SteamP2P` / `DirectP2P` / `NetFix`), динамический кроссплатформенный `g_depot_hash` (`FNV-1a` по всему дереву `Depots/777001_1001/` с нормализацией `CRLF->LF`) в рукопожатии и обход ложного несовпадения депо через `S2LobbyManager.SetPendingModMismatch` -> `ClearPendingModMismatch` для `Depot 777001_1001`.
- **Контент v1.2 (`Depot 777001_1001` + Data-Driven `EventDirector`)**:
  - **24 модификатора сложности** с EN/RU локализацией (`201..206`, `251..268`, единая спецификация `modifiers_spec.json` + генератор `scripts/gen_modifiers.py`) и отслеживанием активных модификаторов в `gameplay_hooks`.
  - **30 событий сектора** в data-driven реестре `Depots/777001_1001/S2CoopPlus_events.json` (встроенный JSON-парсер `s2cp_json`, до 63 событий без перекомпиляции DLL, безопасный fallback на 12 базовых событий, протокол `S2CP 0xF9` без смены формата, `events=30` в `S2CoopPlus.log`).
  - **Автоматическая приостановка событий после зачистки этажа**: как только все враги и боссы сектора уничтожены (или активирован телепорт выхода), `EventDirector` приостанавливает запуск новых событий (`floor_cleared`) до перехода на следующий уровень (`SetSeedForLevel`), чтобы не мешать сбору добычи, покупкам и выходу.
  - Кооп-безопасное разделение `exec_scope` (`HOST_ONLY_WORLD_SPAWN` + `client_local_action_subid` против двойных спавнов в мультиплеере vs `LOCAL_ALL_PEERS`) и хост-авторитетный выбор случайной цели `HOST_RANDOM_LIVING` через `SplitMix64` -> `wire_evt.target_entity_id`.
  - Строгая анти-спам ротация (глобальный анти-оверлап `14 с` / `>= 10 с` при Протоколе хаоса, запрет повторов подряд и `A->B->A->B`, ограничение доли `<= 30%`).
  - Нативный спавн волн врагов через `HeadhuntWaveEvent` (`401..405`, `421..430`, `461..464`) с телепорт-превью (`0_0_2111434976`), валидацией NavMesh и штатными дропами кредитов, а также локализованные EN/RU баннеры в HUD через `LocalizeStringEvent`.
  - Полный кроссплейный паритет **Linux (Proton) <-> Windows (Steam)** по формату кадров `S2CP (0xF9)` и проверке целостности `g_depot_hash` по дереву `Depots/777001_1001/`.

Подробный технический разбор: [`docs/NETCODE_FIX_EXPLANATION.md`](docs/NETCODE_FIX_EXPLANATION.md).

---

## Быстрая сборка, тесты и установка (Linux)

```bash
# 1. Сборка host-тестов, Win64 DLL (через ziglang cc) и архивов dist/
bash scripts/build.sh

# 2. Установка в Steam (Linux / Proton) с резервным копированием DepotSelection.json и user.reg
bash scripts/install_linux.sh        # или --dry-run для предпросмотра

# 3. Прогон всех наборов автотестов (C17 симуляция, события, схемы Depot, аудит, Wine x64, SHA-256 паритет)
bash scripts/run_tests.sh

# 4. Headless-проверка запуска под Proton Experimental (Xvfb)
bash scripts/verify_steam_headless.sh
```

Откат на Linux:
```bash
bash scripts/uninstall_linux.sh
```

## Установка на Windows
Скачайте архив `S2CoopPlus-Win64.zip` на странице [Releases](https://github.com/Alsrit/S2CoopPlus/releases) (или соберите его из исходников командой `bash scripts/build.sh`), распакуйте и запустите установщик (подробная инструкция — в `INSTALL_WINDOWS.txt`):
```powershell
powershell -ExecutionPolicy Bypass -File .\install_windows.ps1
```
Откат (удаление) на Windows:
```powershell
powershell -ExecutionPolicy Bypass -File .\uninstall_windows.ps1
```

## Структура проекта
- `src/common/` — переносимый C17 код (`S2CP` протокол `0xF9`, политика netcode, INI-парсер, встроенный JSON-парсер `s2cp_json`, `SplitMix64` data-driven директор событий).
- `src/native/` — `version.dll` прокси, `hook_x64` декодер/трамплин, IL2CPP-мост, сетевые и геймплейные хуки.
- `depot/777001_1001/` — официальный формат Depot-мода (`S2CoopPlus_events.json`, `modifiers_spec.json`, `Configurations/` с модификаторами, действиями, волнами и EN/RU локализацией).
- `tools/` и `scripts/` — генераторы контента (`tools/build_events.py`, `scripts/gen_modifiers.py`), сборка, тесты, установка/откат Linux и тихая headless-проверка через `Xvfb`.
- `assets/S2CoopPlus.ini` — настройки таймаутов, миникарты, событий и уровня логирования.
- `packaging/windows/` — скрипты установки/удаления и памятка для Windows Steam.
- `tests/` — модульные, схемные, статический аудит, SHA-256 паритет и Wine x64 тесты.

## Разработчики
- **Alsrit** ([@Alsrit](https://github.com/Alsrit)) — автор идеи, тестирование, постановка задач и координация.
- **Antigravity** (Google DeepMind) — разработка архитектуры, анализ IL2CPP, исправления netcode, система событий, локализация, тесты и сборка.
