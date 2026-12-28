# Native Windows desktop application

The active desktop client is `MixPilot.Desktop` (WPF, .NET 10). It is a real Windows window, not a browser wrapper. The first screen keeps all six channel strips visible. Every strip shows both independent sends at the same time:

- MIX SEND
- HEADPHONES

The first desktop shell also includes Mute/Solo and on/off switches for Gate, EQ, Compressor and Limiter.

## Build

From the repository root on Windows:

1. Install Visual Studio Build Tools with **Desktop development with C++**, CMake and the Windows SDK.
2. Install the **.NET 10 SDK**.
3. Run `build-windows.bat`.
4. Launch `start-mixpilot.bat` or `dist\windows\MixPilot.exe`.

The build script creates `MixPilotNative.dll` from the C++ DSP engine and publishes the WPF app as a self-contained win-x64 application. The native engine is built with the static MSVC runtime to avoid requiring a separate Visual C++ Redistributable for this library.

## Current limitations

The desktop UI and phone-control TCP server are native application code. The C++ DSP engine is real and is linked through a small C ABI. However, the Windows WASAPI capture/render adapters and virtual audio driver are not yet connected. The desktop status intentionally reports that audio I/O is still pending. Do not select MixPilot as a Windows audio device yet.
