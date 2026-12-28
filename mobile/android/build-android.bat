@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
where.exe gradle >nul 2>nul
if errorlevel 1 (
  echo Gradle 9.3.1 is required for this project.
  echo Easiest option: open this folder in Android Studio and build the APK there.
  echo.
  pause
  exit /b 1
)
gradle --version
gradle assembleDebug
if errorlevel 1 goto :fail
echo.
echo APK created at: app\build\outputs\apk\debug\app-debug.apk
echo.
pause
exit /b 0
:fail
echo.
echo Android build failed. Read the Gradle error above.
echo.
pause
exit /b 1
