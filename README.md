# S2CoopPlus — Netcode Fixes, Crossplay Parity & Sector Events for Synthetik 2

[![CI](https://github.com/Alsrit/S2CoopPlus/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Alsrit/S2CoopPlus/actions/workflows/ci.yml) [![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

**English** | [Русский](README.ru.md)

**S2CoopPlus v1.6.0** is a runtime and Depot mod for **Synthetik 2** (Steam, Linux Proton <-> Windows Steam crossplay) that fixes co-op disconnects and desyncs without modifying `Synthetik2.exe` or `GameAssembly.dll` on disk, adds post-disconnect rejoin support, **26 difficulty modifiers** (including **Judge Contractor** with up to **6 active lobby slots** instead of 3), **30 data-driven local sector events**, and full integration into the in-game **Compendium**.

## Features
- **Clean runtime loader (`version.dll` -> `S2CoopPlus.dll`)**:
  - Proxies all 16 `version.dll` exports (`*A` and `*W`) to the system library without modifying `Synthetik2.exe`, `GameAssembly.dll`, or existing `NetFix*` files.
  - x64 near-trampoline engine (`hook_x64`) + `VEH` protection compatible with Proton Experimental and Windows 10/11.
- **Hardened Netcode (`N1–N6`) & Reconnect / Rejoin**:
  - `N1`: Extended effective timeouts (`NoMessageTimeoutSeconds=15.0`, `ConnectAttemptTimeoutSeconds=15.0`, `RelayReadyTimeoutSeconds=12.0`) via timestamp control in `SteamP2PConnector` / `SteamP2PServerConnector` / `DirectP2PConnector`, plus adaptive reliable message resend cadence (`ReliableResendMinMs=600`, `ReliableFailureTimeoutSeconds=45.0`).
  - `N2`: Separate client and host policies, transient `NetworkError` suppression in `LobbyServiceBase.RunKeepaliveLoopAsync` / `ForceDisconnect` (30s window, threshold 3), and RTT/jitter tracking via `PING`/`PONG` in `S2CP` heartbeat frames.
  - `N3`: Expanded P2P connection attempts (`4 -> 10` with jittered backoff), 20-second verification grace period, protection against premature `CannotVerifyGameServer`, and per-session `session_nonce` rotation.
  - `N4`: Expanded **Deferred Replay Queue** (512 slots, `DeferTimeoutMs=10000` ms to survive long loads and shader compilation), managed `Il2CppException*` (`0xE06D7363`) guards outside locks, `ShopsSerializationManagerClient._receivedShopCreationIDs.ContainsKey` pre-checks, and guards for `Pickup`, `Actions`, `Shops`, and `S2NetworkManager.OnGameManagerCampaignEnd`.
  - `N5`: Minimap north-lock stabilization (`LockMinimapNorth=1`) in multiplayer.
  - `N6`: Crossplay `S2CP` protocol over `0xF9` frames on `NetworkingPipeline.Reliable (0)` (`SteamP2P` / `DirectP2P` / `NetFix`), sliding-window anti-replay protection, active state reconciliation and resync on desync, dynamic `g_depot_hash` (`FNV-1a` across `Depots/777001_1001/` with `CRLF->LF` normalization), and bypass of false mod mismatch warnings in `S2LobbyManager.SetPendingModMismatch` for `Depot 777001_1001`.
  - **Reconnect / Rejoin after disconnect**: host slot reservation and stale session cleanup (`ReconnectGraceSeconds=90.0`), rejoin handshake and state snapshot (`level_seed`, active modifiers, timers, and event history), automatic retry on transient drops (`AutoReconnectAttempts=3`, `AutoReconnectDelaySeconds=2.5`), loading-screen safety fallback (`LoadingScreenSafetyTimeoutSeconds=25.0`), and rejoin recovery on `AlreadyInLobby`.
  - **Co-op stability & synchronization**: North-locked tactical map and minimap alignment (`LockMinimapNorth=1`) preventing Tab map drift, synchronized co-op dropped item pickup and lifetime handling, cached host updates for smoother frame pacing, and clean floor-transition resync stability.
- **Content (`Depot 777001_1001` + Compendium + `EventDirector`)**:
  - **26 difficulty modifiers** with EN/RU localization (`201..206`, `251..270`, unified spec `modifiers_spec.json` + generator `scripts/gen_modifiers.py`) featuring concise developer-style descriptions with exact effect percentages and values across both modifier cards and `[Squad]`/`[Hostiles]` action breakdowns, and **26 unique thematic icons** from Depot `0_0`, including the `+0%` **Quiet Sector** (`269`) modifier that disables `100%` of sector events for the run and **Judge Contractor** (`270`).
  - **Up to 6 difficulty modifiers in lobby (up from 3)**: raises `DifficultyModifiersSwitchableSlots` from 3 to 6 in solo and co-op (Linux Proton <-> Windows Steam) with automatic profile migration.
  - **In-game Compendium integration**: two dedicated tabs — **Sector Events** (`777001_1001_861`) and **Sector Modifiers** (`777001_1001_862`) — with `TabContainer` layout adjustment so all 8 tabs fit cleanly inside `TopBar`, unlocked immediately with full EN/RU descriptions, unique icons, and working hover tooltips.
  - **Flexible event toggle**: disable sector events per run via the `+0%` **Quiet Sector** (`269`) lobby modifier, or globally via `EnableEventDirector=0` in `S2CoopPlus.ini`.
  - **30 sector events** in the data-driven registry `Depots/777001_1001/S2CoopPlus_events.json` (built-in `s2cp_json` parser, up to 63 events without recompiling DLLs, safe 12-event fallback, `S2CP 0xF9` sync, **30 unique thematic icons** from Depot `0_0`).
  - **Automatic pause after floor clear**: once all enemies and bosses on the floor are eliminated (or the exit teleporter is activated), `EventDirector` pauses new events (`floor_cleared`) until the next level loads (`SetSeedForLevel`), leaving loot, shops, and extraction uninterrupted.
  - Co-op-safe `exec_scope` split (`HOST_ONLY_WORLD_SPAWN` + `client_local_action_subid` preventing duplicate spawns in multiplayer vs `LOCAL_ALL_PEERS`) and host-authoritative random target selection (`HOST_RANDOM_LIVING` via `SplitMix64` -> `wire_evt.target_entity_id`).
  - Anti-spam rotation & balanced durations: default global pacing is **120 seconds (2 minutes)** in normal runs and **60 seconds (1 minute)** under **Chaos Protocol** (`203`), with a floor entry grace delay before events start (`EventEntryDelaySeconds=25.0` by default, scaled to **15 seconds** under Chaos Protocol), all configurable in `S2CoopPlus.ini` with `ChaosScale` support. Timed event effects last **8–25 seconds** (strict 25s ceiling), with a **rolling 8-event exclusion window** preserved across floors and runs, strict least-triggered-first selection, and host run/floor entropy so the same event does not repeat.
  - **Repurposed Data Chests (Buff Caches & Mimic Chests)**: Data Chests on each floor become either a **Buff Cache** granting permanent character stat upgrades (with fair per-player or squad-wide claiming in co-op) or an ambush **Mimic Chest** spawning commando and elite squads with Credits bounties on clear. Mimic rate is configurable via `MimicChestChancePercent=35` in `S2CoopPlus.ini`, and each Mimic triggers strictly once across the entire co-op squad.
  - **Judge Contractor (`270`, optional once-per-floor contract)**: When modifier `270` is active (`EnableRivalSquad=1`), issues strictly 1 voluntary contract per floor after the floor entry delay with 0% anti-camp/anti-rush pressure and no teleporter lock. Squad loadouts, HP bonus, and Credits bounty scale by floor tier and living party size: Floor 1 deploys light weapons, 1 module, `+15%` HP, and `150–300` Credits; Floor 2 deploys medium weapons, 1–2 distinct modules, `+25%` HP, and `250–475` Credits; Floor 3+ guarantees a **Judge Commander** (`Unit - SAT [HH] Judge`), 2 distinct modules, `+40%` HP, at most 1 heavy weapon across the squad, and `400–700` Credits. Activating the teleporter cleanly expires any unpaid contract without penalty (`S2CP_RIVAL_EVENT_EXPIRED`), and the 26-byte `S2CP_MSG_RIVAL_EVENT` payload keeps host/client HUD cards synced alongside reconnect `S2CP_RESYNC_OP_SNAPSHOT` parity.
  - Native enemy wave spawning via `HeadhuntWaveEvent` (`401..405`, `421..430`, `461..464`) with teleport preview (`0_0_2111434976`), NavMesh validation, standard Credit drops, and localized EN/RU HUD banners via `LocalizeStringEvent`.
  - Full **Linux (Proton) <-> Windows (Steam)** crossplay parity for `S2CP (0xF9)` framing and `g_depot_hash` integrity verification across `Depots/777001_1001/`.

Technical deep dive (Russian): [`docs/NETCODE_FIX_EXPLANATION.md`](docs/NETCODE_FIX_EXPLANATION.md).

---

## In-Game Settings Menu ([F8]) & Co-op Config Sync
S2CoopPlus includes a built-in bilingual (**EN / RU**) configuration editor rendered natively inside the game on both **Windows Steam** and **Linux (Proton Experimental)** without external overlays or extra dependencies:
- **How to open**: Press **`F8`** at any time (Main Menu, Lobby, Pause Menu, or mid-run) to toggle the menu, or click the **`S2CoopPlus [F8]`** corner button shown in the Main Menu, Lobby, and Pause Menu.
- **All 32 `S2CoopPlus.ini` options**: Organized into **Netcode (17)**, **Gameplay (14)**, and **Diagnostics (1)** tabs with toggles, enum selectors, sliders, `[-]` / `[+]` fine steps, and click-to-type numeric input with automatic range validation.
- **Host-authoritative co-op sync (Read-Only for Clients)**: When you join a host's squad/lobby or active co-op run, the host's live values for the 12 gameplay-rule settings (`EnableEventDirector`, `EventIntervalSeconds`, `ChaosEventIntervalSeconds`, `EventEntryDelaySeconds`, `MimicChestChancePercent`, `ChaosScale`, `VanillaBalance`, `UpgradeKitDropScale`, `ElitePowerScale`, `FixShieldDronePlating`, `EnableRivalSquad`, `RivalSquadIntervalSeconds`) are synced via Steam Lobby Data and `0xF9` `S2CP_MSG_CONFIG_SYNC` frames and displayed in **read-only** mode (`[HOST SYNC: READ-ONLY]`). Your local `S2CoopPlus.ini` is **never overwritten** by the host's settings and remains excluded from `g_mod_hash` / `g_depot_hash`; leaving the lobby or disconnecting automatically restores your local values.
- **Menu/Lobby Editing vs. Active-Run Lock**: Gameplay-rule settings can be edited in the **Main Menu** and **Squad/Lobby before starting a run** (host only in co-op), and are locked in view-only mode (**`[LOCKED IN RUN]`**) during any active solo or co-op run. Local client UX, diagnostics, and netcode preferences (`HudBannerPosition`, `LockMinimapNorth`, `LogLevel`, and client `[Netcode]` timeouts/auto-reconnect/keepalive thresholds) remain editable at all times and save strictly to your local `S2CoopPlus.ini`.
- **Live apply vs. restart**: Clicking **Save & Apply** writes `S2CoopPlus.ini` atomically next to `S2CoopPlus.dll` (preserving existing comments and layout) and applies 30 options immediately at runtime (and broadcasts updated gameplay rules to connected clients when saved by the lobby host); the 2 startup hook options (`EnableNetcodeFixes`, `UnlockAllModifiersInLobby`) are marked with a **`[Restart]`** badge.
- **Language switch, reload & reset**: Switch between **EN** and **RU** instantly in the header (auto-detected from the game/system locale), reload editable values from disk (**Reload**), or restore editable defaults (**Reset to Defaults**).

---

## Installation on Windows (Steam)
Download `S2CoopPlus-Win64.zip` from [Releases](https://github.com/Alsrit/S2CoopPlus/releases) (or build it from source with `bash scripts/build.sh`), extract the archive, and double-click **`install_windows.bat`** (if Synthetik 2 is in a custom folder, it will prompt you to paste the path or pick the folder), or run via PowerShell (full guide in `INSTALL_WINDOWS.txt`):
```powershell
powershell -ExecutionPolicy Bypass -File .\install_windows.ps1
```
Uninstall on Windows: double-click **`uninstall_windows.bat`** or run:
```powershell
powershell -ExecutionPolicy Bypass -File .\uninstall_windows.ps1
```

## Build, Test & Installation (Linux / Proton)

You can download the prebuilt `S2CoopPlus-Linux.tar.gz` from [Releases](https://github.com/Alsrit/S2CoopPlus/releases), extract it, and run `bash ./install_linux.sh`, or build from source:

```bash
# 1. Build host tests, Win64 DLLs (via ziglang cc), and dist/ archives
bash scripts/build.sh

# 2. Install to Steam (Linux / Proton) with automatic backups of DepotSelection.json and user.reg
bash scripts/install_linux.sh        # or --dry-run to preview

# 3. Run all test suites (C17 simulation, event director, Depot schema, audits, Wine x64, SHA-256 parity)
bash scripts/run_tests.sh

# 4. Headless verification under Proton Experimental (Xvfb)
bash scripts/verify_steam_headless.sh
```

Uninstall on Linux:
```bash
bash scripts/uninstall_linux.sh
```

## Collecting Logs & Reporting Bugs
On every launch, S2CoopPlus rotates any previous non-empty `S2CoopPlus.log` to `S2CoopPlus-prev.log` (matching Unity's `Player.log` / `Player-prev.log`), so crash and disconnect logs survive relaunching the game.

To pack a ready-to-share diagnostic archive (`S2CoopPlus.log`, `S2CoopPlus-prev.log`, `S2CoopPlus.ini`, `Player.log`, `Player-prev.log`, `DepotSelection.json`, and `diagnostics.txt` — no Steam credentials or unrelated personal files):
- **Windows:** Double-click `collect_logs_windows.bat` in the extracted `S2CoopPlus-Win64.zip` folder, or run:
  ```powershell
  powershell -ExecutionPolicy Bypass -File .\collect_logs_windows.ps1
  ```
- **Linux / Proton:** Run from the extracted `S2CoopPlus-Linux.tar.gz` folder (or `bash scripts/collect_logs_linux.sh` from source):
  ```bash
  bash ./collect_logs_linux.sh
  ```

Attach the generated archive when opening a [GitHub Issue](https://github.com/Alsrit/S2CoopPlus/issues/new/choose) (for co-op issues, include both Host and Client archives when possible).

## Security & Transparency
- **100% Open Source & Reproducible Builds**: All C17, Python, and Depot JSON source is licensed under [MIT](LICENSE) and can be rebuilt from source in one command (`bash scripts/build.sh`).
- **Minimal PE Imports (Zero Network/Shell/Registry/Crypto APIs)**: Both `version.dll` and `S2CoopPlus.dll` import only `KERNEL32.dll` and standard Windows UCRT (`api-ms-win-crt-*`), enforced automatically on every build by `tests/test_security_imports.py`.
- **Verifiable Releases**: GitHub Actions publishes `SHA256SUMS.txt` and cryptographic **GitHub Build Provenance Attestations** (`gh attestation verify S2CoopPlus-Win64.zip --repo Alsrit/S2CoopPlus`), and you can also inspect any release archive on VirusTotal.
- **Zero Disk Modification & SmartScreen Note**: `Synthetik2.exe` and `GameAssembly.dll` are never modified on disk. Like BepInEx or MelonLoader, `version.dll` proxy loading and in-process `VirtualProtect` hooks in unsigned community DLLs can occasionally trigger Windows SmartScreen or heuristic AV notices; full technical verification instructions are documented in [`SECURITY.md`](SECURITY.md).

## Project Structure
- `src/common/` — portable C17 code (`S2CP` `0xF9` protocol, netcode policies, INI parser, built-in `s2cp_json` parser, `SplitMix64` data-driven event and chest directors).
- `src/native/` — `version.dll` proxy, `hook_x64` decoder/trampoline, IL2CPP bridge, netcode and gameplay hooks.
- `depot/777001_1001/` — official Depot mod layout (`S2CoopPlus_events.json`, `modifiers_spec.json`, `Configurations/` with modifiers, actions, waves, Compendium tabs, and EN/RU localization).
- `tools/` & `scripts/` — content generators (`tools/build_events.py`, `scripts/gen_modifiers.py`), build, test, Linux install/uninstall, log collection (`scripts/collect_logs_linux.sh`), and headless `Xvfb` verification scripts.
- `assets/S2CoopPlus.ini` — configurable timeouts, minimap lock, event intervals/entry delay, mimic chest chance, and log verbosity.
- `packaging/windows/` — Windows Steam install/uninstall scripts, log collector (`collect_logs_windows.ps1` / `.bat`), and guide.
- `tests/` — unit, schema, static audit, PE import security (`test_security_imports.py`), 4-way SHA-256 parity, and Wine x64 tests.

## Developers
- **Alsrit** ([@Alsrit](https://github.com/Alsrit)) — concept, testing, requirements, and project coordination.
- **Antigravity** (Google DeepMind) — architecture, IL2CPP analysis, netcode fixes, event system, localization, testing, and packaging.
