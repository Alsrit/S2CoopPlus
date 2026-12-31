---
name: Bug Report / Сообщить об ошибке
about: Report a crash, disconnect, desync, or gameplay issue with S2CoopPlus logs
title: "[Bug] "
labels: bug
---

## Platform / Платформа
- [ ] Windows (Steam)
- [ ] Linux (Steam Proton)
- OS & Proton version (if Linux) / Версия ОС и Proton:

## Mode & Role / Режим и роль
- [ ] Solo / Одиночная игра
- [ ] Co-op Host / Кооператив (хост)
- [ ] Co-op Client / Кооператив (клиент)
- Crossplay peers (Windows / Linux) / Платформы напарников:
- S2CoopPlus version / Версия S2CoopPlus (e.g. `v1.3.2`):

## What Happened / Описание проблемы
Describe the crash, disconnect, desync, or unexpected gameplay behavior.
Опишите вылет, дисконнект, рассинхрон или неожиданное поведение в игре.

## Steps to Reproduce / Шаги для воспроизведения
1.
2.
3.

## Attach Log Archive / Прикрепите архив логов
S2CoopPlus automatically rotates the previous run to `S2CoopPlus-prev.log` on startup, so logs are preserved even if you relaunch the game.

- **Windows:** Double-click `collect_logs_windows.bat` or run:
  ```powershell
  powershell -ExecutionPolicy Bypass -File .\collect_logs_windows.ps1
  ```
  Attach the generated `S2CoopPlus-Logs-YYYYMMDD-HHMMSS.zip` archive.
- **Linux / Proton:** Run from the extracted release folder (or `bash scripts/collect_logs_linux.sh` from source):
  ```bash
  bash ./collect_logs_linux.sh
  ```
  Attach the generated `S2CoopPlus-Logs-YYYYMMDD-HHMMSS.tar.gz` archive.

Included files / Состав архива: `S2CoopPlus.log`, `S2CoopPlus-prev.log`, `S2CoopPlus.ini`, `Player.log`, `Player-prev.log`, `DepotSelection.json`, and `diagnostics.txt`.

> For co-op disconnects or desyncs, please attach log archives from **both Host and Client** if possible.
> При дисконнектах или рассинхронах в кооперативе желательно приложить архивы **и хоста, и клиента**.
