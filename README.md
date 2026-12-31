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

Latest verified implementation head: `07196c4` (`feature/windows-cloud-build`), checked on 2026-12-31.

- Windows x64 build and native tests: [run 52940153093](https://github.com/Fima14x/MixPilot/actions/runs/52940153093), successful. Artifact `18318413246` (`MixPilot-Windows-x64`) downloaded and inspected; `MixPilot.exe`, `MixPilot.dll` and `MixPilotNative.dll` are all AMD64/x64 PE files.
- Portable C++ engine/API tests: [run 52940153055](https://github.com/Fima14x/MixPilot/actions/runs/52940153055), successful.
- ACX/WDK x64 build and PowerShell helper syntax validation: [run 52940153012](https://github.com/Fima14x/MixPilot/actions/runs/52940153012), successful. Artifact `18319368655`; SYS/INF/CAT/PDB SHA256 values all match `Manifest.json`. INF contains all six expected friendly names.
- Android APK build: [run 52940152998](https://github.com/Fima14x/MixPilot/actions/runs/52940152998), successful. Artifact `18318907815`, `app-debug.apk` (860,014 bytes).
- These builds validate compilation and packaging, not physical audio behavior. The driver remains unsigned and has not been installed; no VM endpoint/runtime or phone-on-Wi-Fi audio tests have been performed.
- The Android client now reconnects automatically with bounded backoff and requests a state snapshot every five seconds. This is CI-built but still needs physical phone verification.
- Windows app artifact downloaded and inspected; native DLL is present and x64. ACX manifest files verified by SHA256.

Desktop diagnostics are written to `%LocalAppData%\MixPilot\logs\mixpilot-YYYYMMDD.log`. When reporting a startup/audio error, attach the current log (remove any personal details first).

The ACX artifact includes VM-only test signing, installation, six-endpoint enumeration and removal helpers plus a SHA256 manifest.

The application diagnostics log is stored at `%LocalAppData%\MixPilot\logs\mixpilot-YYYYMMDD.log`; open it from the desktop app with **OPEN LOGS**. All five PowerShell scripts passed AST parsing on the Windows runner. The driver package is **unsigned and not installed**; successful compilation does not yet verify endpoint enumeration, real loopback audio, MIX recording in OBS/Discord, transport latency or recovery. Test installation must happen in a disposable Windows VM or dedicated test machine, not on a daily-use PC.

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
