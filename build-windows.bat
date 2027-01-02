@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
echo.
echo ================================================
echo                 MixPilot
echo          Windows native application build
echo ================================================
echo.
where.exe cmake >nul 2>nul
if errorlevel 1 (
  echo ERROR: CMake was not found. Install CMake and Visual Studio Build Tools with C++ support.
  goto :fail
)
where.exe dotnet >nul 2>nul
if errorlevel 1 (
  echo ERROR: .NET 10 SDK was not found.
  echo Install the .NET 10 SDK from https://dotnet.microsoft.com/download/dotnet/10.0
  goto :fail
)

echo [1/3] Building native DSP engine...
cmake -S "%~dp0engine" -B "%~dp0engine\build-win" -A x64
if errorlevel 1 goto :fail
cmake --build "%~dp0engine\build-win" --config Release
if errorlevel 1 goto :fail

echo.
echo [2/3] Publishing native Windows application...
dotnet publish "%~dp0desktop\MixPilot.Desktop\MixPilot.Desktop.csproj" -c Release -r win-x64 --self-contained true -o "%~dp0dist\windows"
if errorlevel 1 goto :fail

echo.
echo [3/3] Checking native DSP library...
if exist "%~dp0engine\build-win\Release\MixPilotNative.dll" (
  copy /y "%~dp0engine\build-win\Release\MixPilotNative.dll" "%~dp0dist\windows\MixPilotNative.dll" >nul
) else if exist "%~dp0engine\build-win\MixPilotNative.dll" (
  copy /y "%~dp0engine\build-win\MixPilotNative.dll" "%~dp0dist\windows\MixPilotNative.dll" >nul
) else (
  echo ERROR: MixPilotNative.dll was not produced by the native build.
  echo The application would start without its audio engine. Check the CMake output above.
  goto :fail
)

if not exist "%~dp0dist\windows\MixPilot.exe" (
  echo ERROR: MixPilot.exe was not produced by dotnet publish.
  goto :fail
)
if not exist "%~dp0dist\windows\MixPilotNative.dll" (
  echo ERROR: MixPilotNative.dll is missing from the publish folder.
  goto :fail
)

echo.
echo BUILD COMPLETE.
echo Application: dist\windows\MixPilot.exe
echo Run start-mixpilot.bat to launch it.
echo.
goto :finish

:fail
echo.
echo BUILD FAILED. Keep this window open and read the first error above.
:finish
echo.
pause
endlocal
