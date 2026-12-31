# S2CoopPlus — Netcode Fixes, Crossplay Parity & Sector Events for Synthetik 2

Модификация **S2CoopPlus** для **Synthetik 2** (Steam, кроссплей Linux Proton + Windows), исправляющая сетевые вылеты и рассинхроны без модификации `Synthetik2.exe` / `GameAssembly.dll` на диске и добавляющая 6 модификаторов сложности + 12 жёстких событий сектора на локальной логике.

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
  - `N6`: Кроссплейный протокол `S2CP` поверх кадров `0xF9` на `NetworkingPipeline.Reliable (0)` (`SteamP2P` / `DirectP2P` / `NetFix`) и обход ложного несовпадения депо через `S2LobbyManager.SetPendingModMismatch` -> `ClearPendingModMismatch` для `Depot 777001_1001`.
- **Новый контент (`Depot 777001_1001` + `EventDirector`)**:
  - 6 модификаторов сложности с EN/RU локализацией (включая «Кредитную экономику» / *Credits Economy* с бонусом к получению кредитов).
  - 12 жёстких событий сектора на локальной условной логике и ГПСЧ `SplitMix64` с анти-спам ротацией (глобальный анти-оверлап `14 с` / `>= 10 с` при Протоколе хаоса, запрет повторов подряд и `A->B->A->B`, ограничение доли `<= 30%`).
  - Нативный спавн волн врагов через `HeadhuntWaveEvent` (`401..405`) с телепорт-превью, валидацией NavMesh и штатными дропами кредитов, а также локализованные EN/RU баннеры в HUD через `LocalizeStringEvent`.

Подробный технический разбор: [`docs/NETCODE_FIX_EXPLANATION.md`](docs/NETCODE_FIX_EXPLANATION.md).

---

## Быстрая сборка, тесты и установка (Linux)

```bash
# 1. Сборка host-тестов, Win64 DLL (через ziglang cc) и архивов dist/
bash scripts/build.sh

# 2. Прогон всех наборов автотестов (C17 симуляция, события, схемы Depot, статический аудит, Wine x64)
bash scripts/run_tests.sh

# 3. Установка в Steam (Linux / Proton) с резервным копированием DepotSelection.json и user.reg
bash scripts/install_linux.sh        # или --dry-run для предпросмотра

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
- `src/common/` — переносимый C17 код (`S2CP` протокол `0xF9`, политика netcode, INI-парсер, `SplitMix64` директор событий).
- `src/native/` — `version.dll` прокси, `hook_x64` декодер/трамплин, IL2CPP-мост, сетевые и геймплейные хуки.
- `depot/777001_1001/` — официальный формат Depot-мода (модификаторы, действия, EN/RU локализация).
- `assets/S2CoopPlus.ini` — настройки таймаутов, миникарты, событий и уровня логирования.
- `packaging/windows/` — скрипты установки/удаления и памятка для Windows Steam.
- `scripts/` — сборка, тесты, установка/откат Linux и тихая headless-проверка через `Xvfb`.
- `tests/` — модульные, схемные, статический аудит и Wine x64 тесты.

## Разработчики
- **Alsrit** ([@Alsrit](https://github.com/Alsrit)) — автор идеи, тестирование, постановка задач и координация.
- **Antigravity** (Google DeepMind) — разработка архитектуры, анализ IL2CPP, исправления netcode, система событий, локализация, тесты и сборка.
