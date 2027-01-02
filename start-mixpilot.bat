@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
if not exist "%~dp0dist\windows\MixPilot.exe" (
  echo MixPilot has not been built yet.
  echo Run build-windows.bat first.
  echo.
  pause
  exit /b 1
)
if not exist "%~dp0dist\windows\MixPilotNative.dll" (
  echo MixPilot audio engine is missing.
  echo Rebuild the application with build-windows.bat and check the first build error.
  echo.
  pause
  exit /b 1
)
start "MixPilot" "%~dp0dist\windows\MixPilot.exe"
endlocal
