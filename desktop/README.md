# Native Windows desktop application

The active desktop client is `MixPilot.Desktop` (WPF, .NET 10). It is a real Windows window, not a browser wrapper. The first screen keeps all six channel strips visible. Every strip has independent MIX and HEADPHONES sends, mute/solo and built-in Gate/EQ/Compressor/Limiter controls.

## Audio topology

- Physical microphone: WASAPI capture → MIC strip → C++ DSP.
- Virtual playback inputs: `MixPilot GAME`, `MixPilot CHAT`, `MixPilot MEDIA`, `MixPilot AUX 1`, `MixPilot AUX 2` → their matching strips through shared-mode WASAPI loopback capture.
- HEADPHONES BUS: C++ DSP → selected physical headphones/speakers using WASAPI render.
- MIX BUS: C++ DSP → native FIFO → desktop background transport → ACX driver ring → `MixPilot MIX` recording endpoint (for OBS or other capture applications).

The five virtual render endpoints and the MixPilot MIX recording endpoint require the separate ACX driver package. The driver is currently an unsigned engineering/test package and has not been installed or runtime-validated. Do not install it on a daily-use PC.

## First launch

1. Download and extract the self-contained `MixPilot-Windows-x64` artifact, or build locally with `build-windows.bat`.
2. Run `MixPilot.exe` (the package includes `MixPilotNative.dll`; no separate .NET runtime is required).
3. Open **AUDIO DEVICES**, select the physical microphone and headphones/speakers, then press **START AUDIO**. This path does not require the ACX driver.
4. The five virtual playback routes become active only after the ACX driver is installed and Windows enumerates all five endpoints. After installing/reconnecting the driver, refresh devices and press STOP then START AUDIO to reload the endpoint IDs.
5. If a virtual input is inactive, AUDIO DEVICES shows its per-endpoint HRESULT (for example, GAME: ERROR 0x...). Use that code and the desktop logs when diagnosing driver installation or format errors.
6. The `MixPilot MIX` recording endpoint is intended for OBS/Discord. Verify the endpoint and live recording in a disposable Windows VM or dedicated test machine before relying on it.

The ACX CI artifact includes VM-only test signing, installation, endpoint-enumeration and removal helpers. Follow `driver/acx/README.md`; do not disable Secure Boot or install the test driver on a daily-use computer.

## Build locally

From the repository root on Windows:

1. Install Visual Studio Build Tools with **Desktop development with C++**, CMake and the Windows SDK.
2. Install the **.NET 10 SDK**.
3. Run `build-windows.bat`.
4. Launch `start-mixpilot.bat` or `dist\\windows\\MixPilot.exe`.

The build script creates `MixPilotNative.dll` from the C++ DSP engine and publishes the WPF app as a self-contained win-x64 application. The native engine is built with the static MSVC runtime to avoid requiring a separate Visual C++ Redistributable for this library.

## Current validation boundary

Windows CI compiles and packages the WPF app, native DSP, WASAPI host and tests. Portable C++ tests pass. However, the physical audio path, virtual endpoint installation, real game/application loopback, MixPilot MIX recording, end-to-end latency, device replug/recovery and long-duration stability have not yet been validated on real Windows audio hardware. A successful build alone does not mean the mixer is runtime-certified.
