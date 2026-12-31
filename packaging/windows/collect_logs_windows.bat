@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0collect_logs_windows.ps1" %*
echo.
pause
