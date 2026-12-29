@echo off
setlocal
cd /d "%~dp0"
if not exist "release\windows-x64\Nexus.exe" (
  echo Nexus.exe no compilado. Ejecuta tools\build-windows.ps1 en PowerShell.
  pause
  exit /b 1
)
"release\windows-x64\Nexus.exe" --config configs\pawn-portable.cfg %*
set "result=%errorlevel%"
pause
exit /b %result%
