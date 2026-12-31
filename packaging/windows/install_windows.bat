@echo off
setlocal
set "PS_EXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if not exist "%PS_EXE%" set "PS_EXE=powershell.exe"
"%PS_EXE%" -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0install_windows.ps1" -NoPause %*
set "RC=%ERRORLEVEL%"
echo.
if not "%RC%"=="0" (
    echo [S2CoopPlus] Installation failed with exit code %RC%.
)
pause
exit /b %RC%
