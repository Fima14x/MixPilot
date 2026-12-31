# MixPilot — native audio mixer project

MixPilot is being developed as a native Windows audio mixer with a native Android landscape remote. The phone is only a control surface; audio processing is intended to run on the Windows PC.

## Current development build (0.3.0-dev)

- Native Windows desktop shell: WPF / .NET 10.
- Native Android remote: Java Android app, landscape, no browser/WebView.
- Six channel strips: GAME, CHAT, MEDIA, AUX 1, AUX 2 and MIC.
- Every channel keeps both independent sends visible: MIX and HEADPHONES.
- Per-channel Mute/Solo and Gate/EQ/Compressor/Limiter switches.
- Independent MIX and HEADPHONES master levels and mute.
- LAN pairing with a six-digit session code and live state synchronization.
- C++ DSP core with independent buses, three-band parametric EQ, gate, compressor and peak limiter.
- C ABI (`MixPilotNative`) for the desktop application to send parameters to the C++ engine.
- Per-channel processing parameters are editable from both native clients and saved locally on the PC.

## Build on Windows

1. Install Visual Studio Build Tools with Desktop development with C++, CMake and Windows SDK.
2. Install [.NET 10 SDK](https://dotnet.microsoft.com/download/dotnet/10.0).
3. Run `build-windows.bat` from the project root.
4. Run `start-mixpilot.bat`.

For the Android remote, install JDK 17+, Android SDK Platform 36 and Gradle 9.3.1, then open `mobile/android` in Android Studio or run `mobile\android\build-android.bat`. See `mobile/android/README.md`.

## Current limitations — important

This is still an engineering build, not a validated release. The source now contains:
- A shared-mode WASAPI host that captures a physical microphone and up to five virtual-endpoint loopback sources, processes six strips through the C++ DSP, and renders HEADPHONES BUS to a selected physical output.
- An ACX 1.1/KMDF driver source with five render circuits and a real MixPilot MIX capture circuit.
- A bounded kernel SPSC packet ring, a versioned WDF IOCTL producer, and a desktop background worker that transfers MIX BUS frames to the capture endpoint.
- Native Android and WPF control surfaces; phone/network connectivity is not part of the audio path.

The ACX driver has now completed its first successful x64 WDK build: CI produced `MixPilotAcx.sys`, INF and CAT, and the WDK Signability test completed. The package is unsigned and has **not yet been installed or runtime-tested**. The five virtual render circuits and capture endpoint must be installed and verified on Windows before they can be used by games, Discord or OBS. The render/loopback route, kernel/user transport latency, long-duration clock drift, device-loss recovery and clean installation/uninstallation still require integration testing. Do not install an unverified test driver on a daily-use PC.

## CI status — 2026-12-31

Latest verified implementation head before diagnostics hardening: `ad3ccc5` (`feature/windows-cloud-build`).

- Windows x64 workflow: successful. Latest artifact [MixPilot-Windows-x64](https://github.com/Fima14x/MixPilot/actions/runs/52935539537), artifact ID `18317567035`. Its nested ZIP was downloaded and inspected: `MixPilot.exe`, `MixPilot.dll` and `MixPilotNative.dll` are all AMD64/x64 PE files.
- Portable C++ engine/API tests: successful on the same branch head. [Actions run](https://github.com/Fima14x/MixPilot/actions/runs/52935539547).
- ACX/WDK x64 workflow: successful. [Actions run](https://github.com/Fima14x/MixPilot/actions/runs/52935539564), artifact ID `18317388887`. The package contains SYS/INF/CAT/PDB; every file hash matches `Manifest.json`.
- The ACX package remains unsigned and has not been installed or runtime-tested. A successful WDK build does not prove that the endpoints enumerate or carry real audio.
- The Android build workflow is configured to run for pull requests touching `mobile/android/**`; check its result before release.
- Portable C++ tests: https://github.com/Fima14x/MixPilot/actions/runs/52934125121.
- The ACX package contains `Manifest.json` with SHA256 entries for SYS/INF/CAT/PDB and the four VM test helper scripts.

Desktop diagnostics are written to \`%LocalAppData%\MixPilot\logs\mixpilot-YYYYMMDD.log\`. When reporting a startup/audio error, attach the current log (remove any personal details first).

The ACX artifact includes VM-only test signing, installation, six-endpoint enumeration and removal helpers plus a SHA256 manifest. All five PowerShell scripts passed AST parsing on the Windows runner. The driver package is **unsigned and not installed**; successful compilation does not yet verify endpoint enumeration, real loopback audio, MIX recording in OBS/Discord, transport latency or recovery. Test installation must happen in a disposable Windows VM or dedicated test machine, not on a daily-use PC.

VST/VST3 hosting is explicitly outside the current project scope.

## Project layout

- `engine/` — C++ audio/DSP core, exported C API and native tests.
- `desktop/MixPilot.Desktop/` — native WPF Windows application and LAN control server.
- `mobile/android/` — native Android remote application, locked to landscape.
- `remote/start-windows.bat` — compatibility launcher that forwards to the native Windows app; there is no browser-based remote UI in the current project.
- `vst3/` — VST3 integration notes.
- `docs/` — architecture and development roadmap.

## LAN security

The control server listens on TCP port 8766 and uses a six-digit code that changes each desktop launch. Keep it on a trusted private network, allow it only on private Windows Firewall networks, and never expose/forward the port to the public internet. Stronger pairing and encrypted LAN transport will be added before production.
