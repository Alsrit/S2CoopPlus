# S2CoopPlus — Исправление сетевого кода, кроссплей и события сектора для Synthetik 2

[![CI](https://github.com/Alsrit/S2CoopPlus/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Alsrit/S2CoopPlus/actions/workflows/ci.yml) [![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

[English](README.md) | **Русский**

Модификация **S2CoopPlus v1.5.0** для **Synthetik 2** (Steam, кроссплей Linux Proton <-> Windows Steam), исправляющая сетевые вылеты и рассинхроны без модификации `Synthetik2.exe` / `GameAssembly.dll` на диске, добавляющая поддержку переподключения после дисконнекта, **26 модификаторов сложности** (включая **«Вражеский отряд»**, до **6 слотов** в лобби вместо 3), **30 событий сектора** на data-driven локальной логике и интеграцию во внутриигровую энциклопедию «БАЗА ДАННЫХ» (Compendium).

## Возможности
- **Чистый рантайм-загрузчик (`version.dll` -> `S2CoopPlus.dll`)**:
  - Все 16 экспортов `version.dll` (`*A` и `*W`) проксируются в системную библиотеку; не затрагивает `Synthetik2.exe`, `GameAssembly.dll` и существующие файлы `NetFix*`.
  - x64 near-trampoline движок (`hook_x64`) + `VEH`-защита совместимы с Proton Experimental и Windows 10/11.
- **Усиленный Netcode (`N1–N6`) и переподключение после дисконнекта**:
  - `N1`: Увеличение эффективных таймаутов (`NoMessageTimeoutSeconds=15.0`, `ConnectAttemptTimeoutSeconds=15.0`, `RelayReadyTimeoutSeconds=12.0`) через контроль временных меток в `SteamP2PConnector` / `SteamP2PServerConnector` / `DirectP2PConnector` и адаптивный интервал повторной отправки надёжных сообщений (`ReliableResendMinMs=600`, `ReliableFailureTimeoutSeconds=45.0`).
  - `N2`: Раздельные политики клиента и хоста, подавление единичных транзиентных ошибок `NetworkError` в `LobbyServiceBase.RunKeepaliveLoopAsync` / `ForceDisconnect` (окно 30 с, порог 3), измерение RTT и джиттера через `PING`/`PONG` в heartbeat-кадрах `S2CP`.
  - `N3`: Увеличение попыток P2P-подключения (`4 -> 10` с джиттер-бэкоффом), 20-секундный грейс верификации, защита от преждевременного `CannotVerifyGameServer` и ротация `session_nonce` на каждую сессию.
  - `N4`: Увеличенная очередь отложенного воспроизведения (**Deferred Replay Queue**, 512 слотов, таймер `DeferTimeoutMs=10000` мс против долгих загрузок и компиляции шейдеров), перехват управляемых `Il2CppException*` (`0xE06D7363`) вне блокировок, предпроверка `ShopsSerializationManagerClient._receivedShopCreationIDs.ContainsKey` и защита `Pickup`, `Actions`, `Shops`, `S2NetworkManager.OnGameManagerCampaignEnd`.
  - `N5`: Стабилизация миникарты (`LockMinimapNorth=1`) в мультиплеере.
  - `N6`: Кроссплейный протокол `S2CP` поверх кадров `0xF9` на `NetworkingPipeline.Reliable (0)` (`SteamP2P` / `DirectP2P` / `NetFix`), скользящее окно защиты от повторов (`anti-replay`), активная сверка и ресинк состояния при рассинхроне, динамический `g_depot_hash` (`FNV-1a` по всему дереву `Depots/777001_1001/` с нормализацией `CRLF->LF`) и обход ложного несовпадения депо в `S2LobbyManager.SetPendingModMismatch` для `Depot 777001_1001`.
  - **Reconnect / Rejoin после дисконнекта**: резервирование слота и очистка устаревшего состояния сессии на хосте (`ReconnectGraceSeconds=90.0`), повторное рукопожатие и снимок синхронизации (`level_seed`, активные модификаторы, таймеры и история событий), автоматический перезапуск при транзиентных обрывах (`AutoReconnectAttempts=3`, `AutoReconnectDelaySeconds=2.5`) и страховка от зависания экрана загрузки (`LoadingScreenSafetyTimeoutSeconds=25.0`), а также повторный вход при статусе `AlreadyInLobby`.
  - **Стабильность кооператива и синхронизация**: фиксация северной ориентации миникарты и тактической карты по клавише Tab (`LockMinimapNorth=1`) без смещения при повороте камеры, синхронизация подбора и времени жизни выброшенных предметов в кооперативе, кэшированные обновления на хосте для более плавного фреймрейта и устойчивый ресинк при переходе между этажами.
- **Контент (`Depot 777001_1001` + Энциклопедия + `EventDirector`)**:
  - **25 модификаторов сложности** с EN/RU локализацией (`201..206`, `251..269`, единая спецификация `modifiers_spec.json` + генератор `scripts/gen_modifiers.py`) и **25 уникальными тематическими иконками** из Depot `0_0`, включая модификатор `+0%` **Quiet Sector / Спокойный сектор** (`269`), отключающий события сектора на весь забег.
  - **До 6 модификаторов сложности в лобби (вместо 3)**: лимит одновременно выбираемых модификаторов (`DifficultyModifiersSwitchableSlots`) увеличен с 3 до 6 в одиночной игре и кооперативе (Linux Proton <-> Windows Steam) с автоматическим обновлением существующих профилей.
  - **Интеграция в энциклопедию «БАЗА ДАННЫХ» (Compendium)**: две новые вкладки — **Sector Events / События сектора** (`777001_1001_861`) и **Sector Modifiers / Модификаторы сектора** (`777001_1001_862`), с адаптацией панели `TabContainer` под 8 вкладок в `TopBar`, уникальными иконками и рабочими всплывающими подсказками; все 30 событий и 25 модификаторов открыты сразу на RU/EN.
  - **Гибкое отключение событий сектора**: через внутриигровой модификатор лобби `+0%` **Quiet Sector / Спокойный сектор** (`269`) либо глобально через параметр `EnableEventDirector=0` в `S2CoopPlus.ini`.
  - **30 событий сектора** в data-driven реестре `Depots/777001_1001/S2CoopPlus_events.json` (встроенный JSON-парсер `s2cp_json`, до 63 событий без перекомпиляции DLL, безопасный fallback на 12 базовых событий, протокол `S2CP 0xF9`, **30 уникальных тематических иконок** из Depot `0_0`).
  - **Автоматическая приостановка событий после зачистки этажа**: как только все враги и боссы сектора уничтожены (или активирован телепорт выхода), `EventDirector` приостанавливает запуск новых событий (`floor_cleared`) до перехода на следующий уровень (`SetSeedForLevel`), чтобы не мешать сбору добычи, покупкам и выходу.
  - Кооп-безопасное разделение `exec_scope` (`HOST_ONLY_WORLD_SPAWN` + `client_local_action_subid` против двойных спавнов в мультиплеере vs `LOCAL_ALL_PEERS`) и хост-авторитетный выбор случайной цели `HOST_RANDOM_LIVING` через `SplitMix64` -> `wire_evt.target_entity_id`.
  - Усиленная анти-повтор ротация и сбалансированные длительности: глобальный интервал по умолчанию **120 секунд (2 минуты)** в обычном режиме и **60 секунд (1 минута)** при «Протоколе хаоса» (`203`), плюс стартовая задержка перед запуском событий на новом этаже (`EventEntryDelaySeconds=25.0` по умолчанию, **15 секунд** при «Протоколе хаоса»), настраивается в `S2CoopPlus.ini` с поддержкой `ChaosScale`. Временные эффекты событий длятся **8–25 секунд** (потолок 25 с), действует **скользящее окно исключения на 8 последних событий** с сохранением истории между этажами и забегами, строгий приоритет наименее выпадавших событий и хост-энтропия, чтобы одно и то же событие не повторялось.
  - **Переработанные сундуки данных (Тайники усиления и сундуки-мимики)**: сундуки данных на этаже превращаются либо в **Тайник усиления**, выдающий постоянное усиление характеристик персонажа (с честным получением для каждого игрока или всего отряда в кооперативе), либо в **Сундук-мимик**, запускающий засаду отряда коммандос или элитных бойцов с наградой в кредитах за зачистку. Вероятность мимика настраивается через `MimicChestChancePercent=35` в `S2CoopPlus.ini`, а каждый мимик срабатывает строго один раз на весь отряд.
  - Нативный спавн волн врагов через `HeadhuntWaveEvent` (`401..405`, `421..430`, `461..464`) с телепорт-превью (`0_0_2111434976`), валидацией NavMesh и штатными дропами кредитов, а также локализованные EN/RU баннеры в HUD через `LocalizeStringEvent`.
  - Полный кроссплейный паритет **Linux (Proton) <-> Windows (Steam)** по формату кадров `S2CP (0xF9)` и проверке целостности `g_depot_hash` по дереву `Depots/777001_1001/`.

Подробный технический разбор: [`docs/NETCODE_FIX_EXPLANATION.md`](docs/NETCODE_FIX_EXPLANATION.md).

---

## Установка на Windows (Steam)
Скачайте архив `S2CoopPlus-Win64.zip` на странице [Releases](https://github.com/Alsrit/S2CoopPlus/releases) (или соберите его из исходников командой `bash scripts/build.sh`), распакуйте и запустите двойным кликом **`install_windows.bat`** (если Synthetik 2 стоит в нестандартной папке, установщик сам попросит вставить путь или выбрать папку), либо через PowerShell (подробная инструкция — в `INSTALL_WINDOWS.txt`):
```powershell
powershell -ExecutionPolicy Bypass -File .\install_windows.ps1
```
Откат (удаление) на Windows — двойной клик по **`uninstall_windows.bat`** или:
```powershell
powershell -ExecutionPolicy Bypass -File .\uninstall_windows.ps1
```

## Быстрая сборка, тесты и установка (Linux / Proton)

Можно скачать готовый `S2CoopPlus-Linux.tar.gz` со страницы [Releases](https://github.com/Alsrit/S2CoopPlus/releases), распаковать и выполнить `bash ./install_linux.sh`, либо собрать из исходников:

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

## Сбор логов и отчёт об ошибках
При каждом запуске S2CoopPlus сохраняет предыдущий непустой `S2CoopPlus.log` в `S2CoopPlus-prev.log` (аналогично `Player.log` и `Player-prev.log` в Unity), поэтому логи вылета или дисконнекта не теряются после перезапуска игры.

Чтобы собрать готовый диагностический архив (`S2CoopPlus.log`, `S2CoopPlus-prev.log`, `S2CoopPlus.ini`, `Player.log`, `Player-prev.log`, `DepotSelection.json` и `diagnostics.txt` — учётные данные Steam и посторонние личные файлы не включаются):
- **Windows:** Запустите двойным кликом `collect_logs_windows.bat` в папке из `S2CoopPlus-Win64.zip` либо выполните:
  ```powershell
  powershell -ExecutionPolicy Bypass -File .\collect_logs_windows.ps1
  ```
- **Linux / Proton:** Выполните в папке из `S2CoopPlus-Linux.tar.gz` (либо `bash scripts/collect_logs_linux.sh` из репозитория):
  ```bash
  bash ./collect_logs_linux.sh
  ```

Приложите полученный архив при создании [GitHub Issue](https://github.com/Alsrit/S2CoopPlus/issues/new/choose) (при проблемах в кооперативе желательно прикрепить архивы и хоста, и клиента).

## Безопасность и прозрачность
- **Полностью открытый исходный код и воспроизводимые сборки**: весь код на C17, Python и JSON распространяется под лицензией [MIT](LICENSE) и собирается из исходников одной командой (`bash scripts/build.sh`).
- **Минимальная таблица импорта PE (ноль сетевых, shell-, реестровых и крипто-API)**: `version.dll` и `S2CoopPlus.dll` импортируют только `KERNEL32.dll` и стандартный Windows UCRT (`api-ms-win-crt-*`), что автоматически проверяется при каждой сборке тестом `tests/test_security_imports.py`.
- **Проверяемые релизы**: GitHub Actions публикует `SHA256SUMS.txt` и криптографические аттестации **GitHub Build Provenance Attestations** (`gh attestation verify S2CoopPlus-Win64.zip --repo Alsrit/S2CoopPlus`); любой релизный архив также можно проверить на VirusTotal.
- **Без правки файлов игры и заметка про SmartScreen**: `Synthetik2.exe` и `GameAssembly.dll` на диске не изменяются. Как и у BepInEx или MelonLoader, прокси-загрузка `version.dll` и внутрипроцессный `VirtualProtect` в неподписанных DLL сообщества иногда вызывают предупреждения SmartScreen или эвристики антивируса; подробная инструкция по независимой проверке приведена в [`SECURITY.md`](SECURITY.md).

## Структура проекта
- `src/common/` — переносимый C17 код (`S2CP` протокол `0xF9`, политика netcode, INI-парсер, встроенный JSON-парсер `s2cp_json`, `SplitMix64` data-driven директора событий и сундуков).
- `src/native/` — `version.dll` прокси, `hook_x64` декодер/трамплин, IL2CPP-мост, сетевые и геймплейные хуки.
- `depot/777001_1001/` — официальный формат Depot-мода (`S2CoopPlus_events.json`, `modifiers_spec.json`, `Configurations/` с модификаторами, действиями, волнами, вкладками энциклопедии и EN/RU локализацией).
- `tools/` и `scripts/` — генераторы контента (`tools/build_events.py`, `scripts/gen_modifiers.py`), сборка, тесты, установка/откат Linux, сбор логов (`scripts/collect_logs_linux.sh`) и тихая headless-проверка через `Xvfb`.
- `assets/S2CoopPlus.ini` — настройки таймаутов, миникарты, задержки и интервалов событий, шанса сундука-мимика и уровня логирования.
- `packaging/windows/` — скрипты установки/удаления, сборщик логов (`collect_logs_windows.ps1` / `.bat`) и памятка для Windows Steam.
- `tests/` — модульные, схемные, статический аудит, проверка PE-импортов (`test_security_imports.py`), SHA-256 паритет и Wine x64 тесты.

## Разработчики
- **Alsrit** ([@Alsrit](https://github.com/Alsrit)) — автор идеи, тестирование, постановка задач и координация.
- **Antigravity** (Google DeepMind) — разработка архитектуры, анализ IL2CPP, исправления netcode, система событий, локализация, тесты и сборка.
