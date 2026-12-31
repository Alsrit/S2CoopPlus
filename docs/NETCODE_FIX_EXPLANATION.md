# Объяснение исправлений сетевого кода (Netcode) и архитектуры S2CoopPlus

## 1. Изученные жалобы сообщества и реальные сбои из локальных логов

При анализе обращений игроков (обсуждения Steam `#805720464937815514`, `#805721428305607973`, `#590650717026394734`, `r/Synthetik`) и диагностических логов локальной установки Synthetik 2 на этом ПК (`Player.log` и `Player-prev.log`) выделены шесть системных классов проблем кооператива:

1. **Мгновенные разрывы из-за 3-секундного таймаута** (*«Disconnected for not receiving signal for 3 seconds»*):
   - При загрузке карты, всплеске пинга или компиляции шейдеров в Proton кадры перестают обрабатываться дольше 3 секунд, после чего транспорт считает соединение мёртвым.
2. **Выбросы из лобби и забега при единичном сбое бэкенда** (`Player.log`, стр. 19221):
   - Зафиксировано в логе: `ForceDisconnect triggered: NetworkError` внутри `LobbyServiceBase.RunKeepaliveLoopAsync` после единичного исключения в `NoOpLobbyPlayerInfoDirect`. Малейший микролаг HTTP/gRPC мгновенно выкидывает игрока из сессии.
3. **Зависание на загрузке и ложная ошибка верификации сервера**:
   - Игроки на более медленном диске или под Proton не успевают пройти стартовый обмен за 4 попытки подключения, а клиент преждевременно отправляет `CannotVerifyGameServer`.
4. **Невидимые враги, неработающие подбираемые предметы/магазины, рассинхрон действий и падение в конце кампании** (`Player-prev.log`, стр. 6677–6734, 11481; `Player.log`, стр. 97178):
   - Зафиксировано в логе:
     - `PickupSerializationManagerClient:CreatePickup(WeaponPickupCreationModel)` (стр. 6678) — пакет подбора приходит раньше, чем клиент завершил асинхронную активацию сущности.
     - `IActionsSerializationManager:TryApplyReceivedTrigger` (стр. 6708) -> `ShopsSerializationManagerClient:TryToInitializeShopHandler` (стр. 6700–6734): `"Shop creation ID not found for popup selection ID: 200153"` — сообщение о магазине приходит раньше `ShopCreationModel`, и необработанное исключение прерывает весь кадр десериализации.
     - `System.NullReferenceException` в `S2NetworkManager.OnGameManagerCampaignEnd` (стр. 11481 / `Player.log` стр. 97178) при получении пакета окончания кампании, когда `GameManager` уже уничтожен.
5. **Отзеркаленная или бесконечно вращающаяся миникарта в мультиплеере**:
   - Синхронизация камеры/ориентации в кооперативе приводит к дрейфу и перевороту угла миникарты в `MinimapManager.SetRotation`.
6. **Рассинхронизация и несовместимость сборок Linux (Proton) <-> Windows (Steam)**:
   - Расхождение локальных модов или различия в порядке/состоянии случайных событий на хосте и клиенте без общего контрольного рукопожатия и единого генератора случайных чисел.

---

## 2. Выявленные причины в сетевом слое (`GameAssembly.dll`, Build `23399302`)

| Компонент (`Assembly`) | Проверенные методы и RVA | Первопричина дефекта |
|---|---|---|
| `SteamP2PConnector` (`Framework.dll`) | `.ctor` (`0xf57830`), `CheckNoMessageReceivedWarning` (`0xf52e70`), `CreateAndConnect` (`0xf530d0`), `Fetch` (`0xf53d70`) | Жёстко задан `NoMessageTimeoutSeconds = 3.0f` (`0xf52ed3`, общая константа `.rdata 0x186ecab18`), лимит 4 попыток подключения, короткие таймауты релея. |
| `DirectP2PConnector` (`Framework.dll`) | `.ctor` (`0xe31a70`), `CheckNoMessageReceivedWarning` (`0xe2f130`), `CreateAndConnect` (`0xe2f2b0`) | Аналогичный порог `3.0f` (`0xe2f193`) при работе через прямое соединение или `NetFix`. |
| `SteamP2PServerConnector` (`Framework.dll`) | `.ctor` (`0xf5da60`), `AssessHostLinkHealth` (`0xf57cc0`), `OnConnectionStatusChanged` (`0xf5b0a0`) | Низкая терпимость хоста к временным потерям кадров и задержка оценки состояния канала. |
| `LobbyServiceBase` / `UnityFFGBackendClient` (`FFGClientSDK.dll`) | `RunKeepaliveLoopAsync` (`0xcbd680`), `SendPlayerCannotVerifyGameServer` (`0xcbda90`), `ForceDisconnect` (`0xcd9b90`) | Однократная ошибка `NetworkError` без скользящего окна сразу рвёт лобби; преждевременная отправка `CannotVerifyGameServer` во время ретраев. |
| `GameplayNetworkManagerClient` / `Server` (`Framework.dll`) | `Client_Disconnected` (`0x129dd30`), `Client_MessageReceived` (`0x129e040`), `OnMessageReceived` (`0x1388fd0`), `StartFallbackForPlayers` (`0x138ae90`) | Преждевременный разрыв при ретраях P2P; нет общего кроссплейного канала рукопожатия/сверки. |
| `PickupSerializationManagerClient`, `ActionsSerializationManagerClient`, `ShopsSerializationManagerClient`, `S2NetworkManager` (`Framework.dll`) | `CreatePickup` (`0xd52030`/`0xd52640`), `TryApplyReceivedTrigger` (`0xd34950`), `TryToInitializeShopHandler` (`0xd6bac0`), `OnGameManagerCampaignEnd` (`0xd37ae0`) | Отсутствует буфер ожидания для пакетов, пришедших не по порядку, и защита от управляемых `NullReferenceException` при разборе сцены/кампании. |
| `MinimapManager` (`Framework.dll`) | `SetRotation` (`0xf27560`) | Поворот миникарты не фиксируется на север в мультиплеере. |
| `S2LobbyManager` (`Synthetik2.dll`) | `SetPendingModMismatch` (`0x55e4940`), `ClearPendingModMismatch` | При локальном моде без публикации в `mod.io` клиент выставляет флаг несовпадения депо в лобби. |

> **Важно:** Константа `3.0f` по адресу `.rdata 0x186ecab18` разделяется несколькими несвязанными функциями, поэтому **она никогда не патчится в памяти напрямую**. Кроме того, `Synthetik2.exe`, `GameAssembly.dll` и существующие файлы `NetFix*` на диске остаются полностью нетронутыми.

---

## 3. Как именно работает починка в S2CoopPlus

### 3.1. Загрузка в рантайме без модификации файлов игры
- **`version.dll` proxy (`src/native/version_proxy.c`)**:
  - Размещается рядом с `Synthetik2.exe` (в Proton включается через `"version"="native,builtin"` в `user.reg`, на Windows загружается автоматически по стандартному поиску DLL).
  - Экспортирует и корректно проксирует **все 16 стандартных функций `version.dll`** (`*A` и `*W` варианты `GetFileVersionInfo*`, `GetFileVersionInfoSize*`, `VerQueryValue*`, `VerFindFile*`, `VerInstallFile*`, `VerLanguageName*`) в системную `%SystemRoot%\System32\version.dll` через потокобезопасный `InitOnceExecuteOnce`.
  - Вне Loader Lock (в отдельном потоке) подгружает `S2CoopPlus.dll`.
- **Безопасная фоновая инициализация (`src/native/dllmain.c`, `src/native/il2cpp_bridge.c`)**:
  - Поток инициализации ждёт загрузки `GameAssembly.dll` и доменов/сборок `Framework.dll`, `Synthetik2.dll`, `FFGClientSDK.dll`, затем находит актуальные указатели методов (`MethodInfo->methodPointer`) и смещения полей (`il2cpp_field_get_offset`) через официальный IL2CPP C API.
- **Движок перехвата x64 и VEH-защита (`src/native/hook_x64.c`, `src/native/il2cpp_bridge.c`)**:
  - Встроенный декодер длин инструкций x64 (REX/VEX/ModRM/SIB/disp/imm) выделяет трамплин в пределах `±2 ГБ` через `VirtualAlloc`, переносит целые инструкции пролога с пересчётом `RIP`-относительных обращений (`[rip+disp32]`, `call`, `jmp`, `jcc`) и атомарно переключает защиту страницы (`VirtualProtect` + `FlushInstructionCache`).
  - Совместимая с `x86_64-windows-gnu` защита `VEH` (`AddVectoredExceptionHandler` + `setjmp`/`longjmp`) страхует перехваченные вызовы десериализации от неожиданных исключений доступа к памяти.

### 3.2. Реализованные исправления `N1–N6` (`src/common/netcode_policy.c`, `src/native/net_hooks.c`)

| Код | Что именно перехвачено и изменено | Эффект в игре и кроссплее |
|---|---|---|
| **N1** | Перехват `.ctor` и `CheckNoMessageReceivedWarning` в `SteamP2PConnector`, `DirectP2PConnector`, `SteamP2PServerConnector` | Поднимает `NoMessageTimeoutSeconds` с `3.0s` до `15.0s` (настраивается в `S2CoopPlus.ini`), `ConnectAttemptTimeoutSeconds` до `15.0s`, `RelayReadyTimeoutSeconds` до `12.0s`. Исключает вылеты при прогрузке уровней и фризах Proton. |
| **N2** | Перехват `ForceDisconnect` + скользящее окно (`KeepaliveWindowMs=30000`, `KeepaliveTransientThreshold=3`) | Первые 1–2 транзиентных ошибки `NetworkError` за 30 секунд подавляются с экспоненциальной задержкой (`1s, 2s, 4s`), а реальные кики/проблемы авторизации сохраняют штатное поведение. |
| **N3** | Перехват `SteamP2PConnector.CreateAndConnect`, `DirectP2PConnector.CreateAndConnect`, `LobbyServiceBase.SendPlayerCannotVerifyGameServer`, `GameplayNetworkManagerClient.Client_Disconnected`, `GameplayNetworkManagerServer.StartFallbackForPlayers` (`Win64 UniTask sret` ABI, отслеживание `g_active_net_server` / `g_is_host`) | Лимит попыток P2P-подключения увеличен с `4` до `10` (джиттер-бэкофф), добавлен 20-секундный грейс-период верификации сервера (`VerificationGraceSeconds=20.0`) — клиент подавляет преждевременный `CannotVerifyGameServer` в `LobbyServiceBase.SendPlayerCannotVerifyGameServer` и `Client_Disconnected`, пока активны ретраи. |
| **N4** | Перехват `PickupSerializationManagerClient.CreatePickup`, `IActionsSerializationManager.TryApplyReceivedTrigger` / `TryCreateAction`, `ShopsSerializationManagerClient.TryToInitializeShopHandler`, `S2NetworkManager.OnGameManagerCampaignEnd` + `ComponentUpdate` | Вызовы выполняются через `invoke_n4_guarded` (`il2cpp_runtime_invoke` с поточным флагом `g_n4_bypass_tls` и `VEH`), что перехватывает управляемые `Il2CppException*` (`0xE06D7363`, включая `NullReferenceException`) без падения кадра. Для магазинов добавлена предварительная проверка `ShopsSerializationManagerClient._receivedShopCreationIDs.ContainsKey` до того, как `TryToInitializeShopHandler` залогирует `"Shop creation ID not found"`. Пришедшие не по порядку пикапы, триггеры действий и магазины ставятся в ограниченную очередь **Deferred Replay Queue** (`s2cp_defer_queue_t`, до `256` записей, `TTL = 120` кадров) и повторяются в `ComponentUpdate`. Конец кампании при разрушенном `GameManager` не вызывает NRE. |
| **N5** | Перехват `MinimapManager.SetRotation` | При `LockMinimapNorth=1` угол миникарты в мультиплеере фиксируется на север без переворотов. |
| **N6** | Транспорт-независимые кадры `S2CP` с зарезервированным тегом `0xF9` по каналу `NetworkingPipeline.Reliable` (`0`) в `GameplayNetworkManagerClient` / `Server` + `S2LobbyManager.SetPendingModMismatch` | Поверх любого транспорта (`SteamP2P`, `DirectP2P`, `NetFix`) хост и клиенты Linux/Windows обмениваются рукопожатием (`protoVer`, `modHash`, `depotHash`, `platform`), heartbeat-кадрами (`1.5s`) и сверкой состояния (`FNV-1a` + `SplitMix64`) по надёжному пайплайну `NetworkingPipeline.Reliable (0)`. Перехват `S2LobbyManager.SetPendingModMismatch` вызывает `ClearPendingModMismatch(self)`, чтобы локальный `Depot 777001_1001` без ошибок совпадал между Linux и Windows. |

---

## 4. Новые модификаторы и события сектора (`Depot 777001_1001`)

Все модификаторы оформлены как официальный пользовательский Depot **`777001_1001`** (`LoadedLocationType = 20`), проверенный JSON-схемами игры и содержащий полную английскую и русскую локализацию (`LanguagesValues[0]` и `[3]`).

### 4.1. 6 новых модификаторов сложности
1. **Overclocked Arsenal / Разогнанный арсенал** (`+0.25`): ускоренная перезарядка и темп стрельбы ценой повышенного нагрева; враги быстрее.
2. **Hyper-Lethal Ballistics / Сверхлетальная баллистика** (`+0.35`): повышенный урон у отряда и врагов и более быстрые снаряды врагов.
3. **Chaos Protocol / Протокол хаоса** (`+0.40`): удвоенная частота угроз сектора, усиленные характеристики врагов и бонусы к криту/ускорению действий/удаче.
4. **Credits Economy / Кредитная экономика** (`+0.15`): `+35%` к получению кредитов, `+25%` к шансу добычи и `-10%` к макс. здоровью у отряда; враги получают `+15%` к броне.
5. **Co-op Buddy Shield / Щит напарника** (`+0.20`): `+25%` к макс. щиту, `+30%` к восстановлению и `-15%` к задержке регенерации у игроков; враги получают `+25%` к щиту и `+15%` к урону по щитам.
6. **Armored Vanguard / Бронированный авангард** (`+0.30`): тяжёлая броня и замедление у врагов, повышенная бронебойность и урон по уязвимым точкам у игроков.

### 4.2. 12 жёстких событий сектора (`EventDirector`), анти-спам ротация, нативный спавн и HUD
Движок `src/common/event_director.c` работает строго на локальных условных триггерах и переносимом 64-битном генераторе **`SplitMix64`**, привязанном к `Seed` уровня (`RandomizationManager.SetSeedForLevel`). Хост вычисляет событие на `GameplaySimulationManager.Update`, рассылает кадр `S2CP_MSG_EVENT_TRIGGER` (`0xF9` по `NetworkingPipeline.Reliable`), применяет действия из `777001_1001` через `ActionManager.AddAction` и показывает локализованные EN/RU баннеры в HUD через очередь `SystemMessageManager.AddMessage` + перехват `SystemMessageManager.GetNextMessage` и `LocalizeStringEvent.UpdateString` (с определением языка через `LocalizationSettings.get_SelectedLocale` / `Locale.get_LocaleName` и корректным восстановлением `RegisterChangeHandler` для штатных системных сообщений после `ClearChangeHandler`). Активность модификатора `Chaos Protocol` (`203`) определяется напрямую по списку `Campaign.<DifficultyModifiers>k__BackingField`, а уровень угрозы считывается через хуки `TerrorLevelManager.InitializeData` / `IncreaseLevelProgress` и `get_CurrentLevel`.

**Анти-спам ротация и нативный спавн волн:**
- Глобальный анти-оверлап (`global_cooldown_remaining`) тикает по реальному (немасштабированному) времени: `14.0 с` в обычном режиме и `max(10.0 с, 14.0 / scale)` при `Chaos Protocol`, исключая наложение событий.
- Запрещён повтор одного события подряд (`last_event_id`), подавляется чередование `A -> B -> A -> B` (`prev_event_id`), а доля любого отдельного события ограничена порогом `<= 30%` с приоритетом наименее частых кандидатов.
- Боевые отряды и патрули спавнятся не мгновенно в воздухе, а через нативный конвейер `HeadhuntWaveEventConfiguration` (`777001_1001_401..405`) с эффектом телепорта (`0_0_2111434976`, превью `2.0–2.5 с`), привязкой к NavMesh (`SpawnPositionMaxSnapDistance: 25.0`, `SnapToNavMesh: true`, `Fallback: 1` для подвижных ловушек), 3-элементными рангами `[0, 1, 1]` и штатным выпадением кредитов (`EntityDroppings = 0_0_1647650045`).

Список 12 событий сектора (`777001_1001_101..112`):
1. `EVT_CHAMBER_OVERPRESSURE` (`101`) — при серии `>= 5` убийств за `10 с` (перезарядка `42 с`): резкий скачок скорострельности с ростом нагрева (`ReduceWeaponHeat` с отрицательным `amount`), отдачи, риска заклинивания и получаемого урона для всех игроков.
2. `EVT_HUNTER_SQUAD` (`102`) — при уровне угрозы `>= 1` (или с `65 с` этажа, шаг `75–105 с`, перезарядка `75 с`): высадка карательного отряда Легиона через `HeadhuntWaveEvent` (`401`: `Assassin` + `SAT Breacher`, при `Chaos Protocol` в кооперативе атакуется и второй живой игрок).
3. `EVT_ORBITAL_LOCK` (`103`) — цикл `45–70 с`, далее `+75–110 с` (ускоряется `Chaos Protocol`, перезарядка `75 с`): наведение враждебных орбитальных лучей (`835927792` с NavMesh snap/fallback и `1128644252`) на позицию игрока (и напарника при `Chaos Protocol`).
4. `EVT_THERMAL_RUPTURE` (`104`) — при перегреве оружия игрока (`HandleOnOverheatStarted`, латч `8 с`, перезарядка `28 с`): пробой в корпус и щит перегревшегося игрока (`overheat_target_entity_id`), мгновенный урон, сброс щита, замедление и повышенный получаемый урон.
5. `EVT_SHIELD_INTERFERENCE` (`105`) — в кооперативе (`>= 2` игроков) при удержании дистанции `<= 8 м` в течение `5 с` (перезарядка `45 с`): повышение урона оружия ценой потери брони, увеличения получаемого урона и задержки регенерации щита у всего отряда.
6. `EVT_CHASSIS_BREACH` (`106`) — при нокдауне или падении здоровья любого игрока `< 25%` (перезарядка `55 с`): по живым игрокам нацеливается группа охотников (`HeadhuntWaveEvent` `402`), на `14 с` снижается восстановление щита (`-40%`), растёт задержка регенерации (`+35%`) и ослабляется броня (`-10%`).
7. `EVT_RIGGED_DROP` (`107`) — после победы над боссом или каждые `25` убийств (перезарядка `40 с`): заминированный сброс снимает щит, снижает броню и разворачивает мины `HE` (с NavMesh snap) и патруль (`HeadhuntWaveEvent` `405`), выдавая `150` кредитов (`0_0_1010736343`).
8. `EVT_GRID_BLACKOUT` (`108`) — цикл `55–85 с`, далее `+80–115 с` (перезарядка `80 с`): ЭМИ-импульс по всем игрокам снимает щит, замедляет модули и движение, повышает шанс заклинивания и вызывает патруль через `HeadhuntWaveEvent` (`405`).
9. `EVT_ACIDIC_FALLOUT` (`109`) — в затяжном бою (`>= 3` убийств за `10 с` с `20 с` или `>= 8` убийств с `30 с`, перезарядка `50 с`): коррозийный выброс по всему отряду снижает броню (`-25%`), скорость (`-15%`) и повышает получаемый урон (`+15%`) на `10 с`.
10. `EVT_SNIPER_OVERWATCH` (`110`) — цикл `30–55 с`, далее `+80–115 с` (перезарядка `75 с`): развёртывание снайперов Легиона через `HeadhuntWaveEvent` (`403`, при `Chaos Protocol` в кооперативе дополнительно по второму живому игроку).
11. `EVT_MAGAZINE_LOCK` (`111`) — при интенсивной перестрелке (`>= 4` убийств за `10 с` или `>= 12` всего с `25 с`, перезарядка `48 с`): сбой подачи у всего отряда — резкий рост риска заклинивания и замедление перезарядки/выброса на `8 с`.
12. `EVT_SHOCK_ASSAULT` (`112`) — при эскалации (`>= 10` убийств или угроза `>= 1`, цикл `35–60 с`, далее `+80–115 с`, перезарядка `75 с`): штурмовой десант (`HeadhuntWaveEvent` `404`), за зачистку волны игрокам выдаётся награда `411` (`+125` кредитов).

---

## 5. Установка, проверка и откат

### Linux (Steam + Proton Experimental)
- Установка: `bash scripts/install_linux.sh` (предпросмотр: `--dry-run`)
  - Копирует `version.dll`, `S2CoopPlus.dll`, `S2CoopPlus.ini` в папку игры, устанавливает `Depots/777001_1001`, делает бэкап и обновляет `DepotSelection.json` и `pfx/user.reg` (`[Software\\Wine\\AppDefaults\\Synthetik2.exe\\DllOverrides]` `"version"="native,builtin"`).
  - Откат: `bash scripts/uninstall_linux.sh`.
- Тихая headless-проверка: `bash scripts/verify_steam_headless.sh` (запускает `Synthetik2.exe -batchmode` под `Xvfb` с бэкапом/восстановлением пользовательских логов).

### Windows (для друзей в Steam)
- Распакуйте `dist/S2CoopPlus-Win64.zip` и запустите:
  `powershell -ExecutionPolicy Bypass -File .\install_windows.ps1`
- Откат:
  `powershell -ExecutionPolicy Bypass -File .\uninstall_windows.ps1`
- Подробности в `INSTALL_WINDOWS.txt` внутри архива.
