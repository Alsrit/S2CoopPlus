# Security & Transparency / Безопасность и прозрачность

S2CoopPlus is an open-source runtime and Depot mod for Synthetik 2 built with verifiable, auditable binaries and zero telemetry or external network calls.

---

## English

### 1. Open-Source & Reproducible CI Builds
- All source code (C17 runtime, Python generators/tests, Depot JSONs, and install/log scripts) is 100% open under the [MIT License](LICENSE).
- Release archives are built directly on GitHub Actions servers from the tagged commit, accompanied by `SHA256SUMS.txt` and cryptographic **GitHub Build Provenance Attestations**.
- Verify any downloaded release archive or DLL with the GitHub CLI:
  ```bash
  gh attestation verify S2CoopPlus-Win64.zip --repo Alsrit/S2CoopPlus
  gh attestation verify S2CoopPlus-Linux.tar.gz --repo Alsrit/S2CoopPlus
  ```
- Compare SHA-256 checksums locally against `SHA256SUMS.txt`:
  ```powershell
  # Windows PowerShell
  Get-FileHash .\S2CoopPlus-Win64.zip -Algorithm SHA256
  ```
  ```bash
  # Linux
  sha256sum -c SHA256SUMS.txt --ignore-missing
  ```
- You can also compile the exact same binaries yourself in one command: `bash scripts/build.sh`.

### 2. Minimal PE Import Table (Zero Network, Shell, Registry, or Credential APIs)
Both `version.dll` and `S2CoopPlus.dll` are compiled to import **only** `KERNEL32.dll` and standard Windows UCRT (`api-ms-win-crt-*`):
- **Zero** networking/HTTP DLLs (`ws2_32.dll`, `winhttp.dll`, `wininet.dll`, `urlmon.dll`, `dnsapi.dll`, `iphlpapi.dll`).
- **Zero** registry, shell, cryptography, or credential DLLs (`advapi32.dll`, `shell32.dll`, `crypt32.dll`, `secur32.dll`, `ole32.dll`).
- **Zero** process-spawning or cross-process injection APIs (`CreateProcessA/W`, `WinExec`, `OpenProcess`, `WriteProcessMemory`, `CreateRemoteThread`, `VirtualAllocEx`).
- All co-op synchronization (`S2CP 0xF9`) travels exclusively over Synthetik 2's own existing P2P transport (`SteamP2P` / `DirectP2P` / `NetFix`).

Verify the PE import table independently at any time:
- Run the automated CI test: `python3 tests/test_security_imports.py`
- Or inspect with standard tools: `dumpbin /imports S2CoopPlus.dll`, `objdump -p S2CoopPlus.dll`, or **PE-bear**.

### 3. Why SmartScreen or Antivirus Heuristics Can Flag Unsigned Game Mods
S2CoopPlus uses two standard modding techniques (the same approach used by BepInEx, MelonLoader, and Special K) so `Synthetik2.exe` and `GameAssembly.dll` are **never modified on disk**:
1. **`version.dll` proxy loading** to load `S2CoopPlus.dll` into `Synthetik2.exe` only (guarded by a strict process-name check in `dllmain.c`).
2. **In-process `VirtualProtect`** to install x64 near-trampoline hooks on IL2CPP gameplay and netcode methods inside the game's own address space.

Because community mods are not signed with an expensive commercial EV code-signing certificate, Windows SmartScreen or heuristic AV engines may occasionally show an "unknown publisher" or generic heuristic warning on new releases. If in doubt:
- Verify the **GitHub Build Provenance Attestation** and `SHA256SUMS.txt`.
- Check the PE imports with `tests/test_security_imports.py` or PE-bear.
- Inspect the release files on VirusTotal, or build directly from source with `bash scripts/build.sh`.

### 4. Privacy Scope of Scripts & Log Collectors
- The install, uninstall, and log collection scripts (`install_windows.ps1`, `uninstall_windows.ps1`, `collect_logs_windows.ps1`/`.bat`, `scripts/install_linux.sh`, `scripts/uninstall_linux.sh`, `scripts/collect_logs_linux.sh`) are strictly scoped to the Synthetik 2 game directory and `AppData/LocalLow/FlowFire/Synthetik2`.
- They **never** read, modify, or package Steam tokens, `config.vdf`, `loginusers.vdf`, browser data, or unrelated personal files, and user home paths are redacted in `diagnostics.txt`.
- Uninstalling with `uninstall_windows.ps1` or `scripts/uninstall_linux.sh` cleanly removes all mod files and restores original backups (`DepotSelection.json` and Wine `user.reg`).

### 5. Reporting Security Issues
To report a security vulnerability or suspicious behavior, please use:
- [GitHub Security Advisories](https://github.com/Alsrit/S2CoopPlus/security/advisories/new) (for private disclosure), or
- [GitHub Issues](https://github.com/Alsrit/S2CoopPlus/issues/new/choose) (for general bug reports and verification questions).

---

## Русский

### 1. Открытый исходный код и воспроизводимые сборки в CI
- Весь исходный код (рантайм на C17, Python-генераторы и тесты, JSON-файлы Depot, скрипты установки и сбора логов) полностью открыт под лицензией [MIT](LICENSE).
- Релизные архивы собираются напрямую на серверах GitHub Actions из помеченного тегом коммита вместе с файлом `SHA256SUMS.txt` и криптографическими аттестациями **GitHub Build Provenance Attestations**.
- Проверить любой скачанный релиз или DLL через GitHub CLI:
  ```bash
  gh attestation verify S2CoopPlus-Win64.zip --repo Alsrit/S2CoopPlus
  gh attestation verify S2CoopPlus-Linux.tar.gz --repo Alsrit/S2CoopPlus
  ```
- Сверить контрольные суммы SHA-256 с `SHA256SUMS.txt`:
  ```powershell
  # Windows PowerShell
  Get-FileHash .\S2CoopPlus-Win64.zip -Algorithm SHA256
  ```
  ```bash
  # Linux
  sha256sum -c SHA256SUMS.txt --ignore-missing
  ```
- Вы также можете собрать те же бинарные файлы локально из исходников одной командой: `bash scripts/build.sh`.

### 2. Минимальная таблица импорта PE (без сетевых, shell-, реестровых и крипто-API)
Обе библиотеки `version.dll` и `S2CoopPlus.dll` импортируют **только** `KERNEL32.dll` и стандартный рантайм Windows UCRT (`api-ms-win-crt-*`):
- **Ноль** сетевых и HTTP-библиотек (`ws2_32.dll`, `winhttp.dll`, `wininet.dll`, `urlmon.dll`, `dnsapi.dll`, `iphlpapi.dll`).
- **Ноль** библиотек реестра, оболочки, криптографии и учётных данных (`advapi32.dll`, `shell32.dll`, `crypt32.dll`, `secur32.dll`, `ole32.dll`).
- **Ноль** функций запуска процессов или межпроцессного внедрения (`CreateProcessA/W`, `WinExec`, `OpenProcess`, `WriteProcessMemory`, `CreateRemoteThread`, `VirtualAllocEx`).
- Вся кооперативная синхронизация (`S2CP 0xF9`) передаётся исключительно поверх штатного P2P-транспорта Synthetik 2 (`SteamP2P` / `DirectP2P` / `NetFix`).

Проверить таблицу импорта самостоятельно можно в любой момент:
- Автоматическим тестом из CI: `python3 tests/test_security_imports.py`
- Или стандартными инструментами: `dumpbin /imports S2CoopPlus.dll`, `objdump -p S2CoopPlus.dll` либо **PE-bear**.

### 3. Почему SmartScreen или эвристика антивируса могут реагировать на неподписанные игровые моды
S2CoopPlus использует два стандартных приёма моддинга (те же механизмы применяют BepInEx, MelonLoader и Special K), чтобы **не изменять `Synthetik2.exe` и `GameAssembly.dll` на диске**:
1. **Прокси-загрузка `version.dll`**, которая подгружает `S2CoopPlus.dll` строго внутри процесса `Synthetik2.exe` (проверяется по имени исполняемого файла в `dllmain.c`).
2. **Внутрипроцессный `VirtualProtect`** для установки x64-трамплинов на IL2CPP-методы сетевого кода и геймплея в адресном пространстве самой игры.

Поскольку открытые моды сообщества не подписываются платным коммерческим EV-сертификатом, Windows SmartScreen или эвристические антивирусы иногда показывают предупреждение о неизвестном издателе на новых релизах. Чтобы убедиться в подлинности файлов:
- Проверьте **GitHub Build Provenance Attestation** и `SHA256SUMS.txt`.
- Проверьте импорты через `tests/test_security_imports.py` или PE-bear.
- Проверьте файлы на VirusTotal или соберите их самостоятельно из исходников командой `bash scripts/build.sh`.

### 4. Приватность скриптов установки и сбора логов
- Все скрипты (`install_windows.ps1`, `uninstall_windows.ps1`, `collect_logs_windows.ps1`/`.bat`, `scripts/install_linux.sh`, `scripts/uninstall_linux.sh`, `scripts/collect_logs_linux.sh`) работают строго с папкой игры Synthetik 2 и `AppData/LocalLow/FlowFire/Synthetik2`.
- Они **никогда** не читают, не изменяют и не упаковывают токены Steam, `config.vdf`, `loginusers.vdf`, данные браузера или посторонние личные файлы; домашние пути пользователя маскируются в `diagnostics.txt`.
- Удаление через `uninstall_windows.ps1` или `scripts/uninstall_linux.sh` полностью убирает файлы мода и восстанавливает исходные резервные копии (`DepotSelection.json` и `user.reg` в Wine/Proton).

### 5. Куда сообщать о проблемах безопасности
Если вы обнаружили уязвимость или подозрительное поведение, сообщите через:
- [GitHub Security Advisories](https://github.com/Alsrit/S2CoopPlus/security/advisories/new) (для приватного отчёта), либо
- [GitHub Issues](https://github.com/Alsrit/S2CoopPlus/issues/new/choose) (для обычных баг-репортов и вопросов по проверке сборок).
