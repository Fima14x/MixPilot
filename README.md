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

The Windows Actions artifact is self-contained: download `MixPilot-Windows-x64`, extract it **once**, then run `MixPilot.exe`. The package includes `README-FIRST-RUN.txt` with the current routing/driver limits and remote pairing instructions. The local `build-windows.bat` path remains available for source builds.

For the Android remote, install JDK 17+, Android SDK Platform 36 and Gradle 9.3.1, then open `mobile/android` in Android Studio or run `mobile\android\build-android.bat`. See `mobile/android/README.md`.

## Current limitations — important

This is still an engineering build, not a validated release. The source now contains:
- A shared-mode WASAPI host that captures a physical microphone and up to five virtual-endpoint loopback sources, processes six strips through the C++ DSP, and renders HEADPHONES BUS to a selected physical output.
- An ACX 1.1/KMDF driver source with five render circuits and a real MixPilot MIX capture circuit.
- A bounded kernel SPSC packet ring, a versioned WDF IOCTL producer, and a desktop background worker that transfers MIX BUS frames to the capture endpoint.
- Native Android and WPF control surfaces; phone/network connectivity is not part of the audio path.

The ACX driver has now completed its first successful x64 WDK build: CI produced `MixPilotAcx.sys`, INF and CAT, and the WDK Signability test completed. The package is unsigned and has **not yet been installed or runtime-tested**. The five virtual render circuits and capture endpoint must be installed and verified on Windows before they can be used by games, Discord or OBS. The render/loopback route, kernel/user transport latency, long-duration clock drift, device-loss recovery and clean installation/uninstallation still require integration testing. Do not install an unverified test driver on a daily-use PC.

## CI status — 2026-12-31

Latest verified code head: `622a6b448f74744a4207efa04467563c7cd91383` (`feature/windows-cloud-build`), PR #1.

- Windows x64 WPF/native package build: [run 52943524768](https://github.com/Fima14x/MixPilot/actions/runs/52943524768), successful. Artifact `18321061306`; extracted and inspected directly: root contains `MixPilot.exe`, `MixPilot.dll`, `MixPilotNative.dll` and `README-FIRST-RUN.txt`; no nested ZIP. All three binaries are AMD64/x64 PE files.
  - EXE SHA256: `ceaeee52ee2c6d42dd974302e76ed890a95e36a580ec46656ea4c82bb7bf1438`
  - Desktop DLL SHA256: `2b81cd19975d70128a3331fb2d2b3cb0044463fe3f27fe24dbff6c008263feaa`
  - Native DLL SHA256: `9d17114ef63743ba1c890525d70f07efcb8c2707afe85c294d575d69a80c1988`
- Portable C++ engine/API tests: [run 52943524773](https://github.com/Fima14x/MixPilot/actions/runs/52943524773), successful.
- ACX/WDK x64 build and PowerShell helper syntax validation: [run 52943524757](https://github.com/Fima14x/MixPilot/actions/runs/52943524757), successful. Artifact `18320592671`; SYS/INF/CAT/PDB all match `Manifest.json` SHA256 entries.
  - SYS: `630BEDB0EEE5E75C27E23473902220118E4E4C63837F65E513ADEA61CF5706BA`
  - INF: `A8148493AF458A363B105C429A817FEE870DEB1A6DD441709D022F35DE59DABD`
  - PDB: `AB6392C8CB067337706902CDF197FFD2DCAC30CD73BFAB598D9FD81A3E6DA88D`
  - CAT: `A874DDCC212F22136EACFB89BB4A7B6CB5CF47C06E47CBF3B362D2D3220FC12B`
- Android APK build: [run 52943524760](https://github.com/Fima14x/MixPilot/actions/runs/52943524760), successful. Artifact `18320778243`; `app-debug.apk` is 860,014 bytes, contains AndroidManifest.xml and DEX classes. SHA256: `e5736b15abff3ce506092fd7f3f4ea57f4441d3a69facf8952a3746477560724`.
- The desktop app has per-channel input/output and MIX/HEADPHONES peak meters sourced from native DSP; meter values are not persisted with settings.
- Primary WASAPI mic/output endpoint invalidation triggers automatic reopen attempts with interruptible bounded backoff (250 ms to 5 s). Routing remains pinned to the saved endpoint IDs. Optional loopback-source recovery still needs separate runtime validation.
- Remote TCP reads are bounded, connection counts are capped, state snapshots are atomically cached rather than synchronously marshalled from network threads, and slow clients skip intermediate broadcasts rather than accumulating send queues.
- Android reconnects automatically with bounded backoff and refreshes state every five seconds.
- All three artifacts were downloaded and inspected. CI confirms compilation and packaging, not physical audio behavior. The driver is unsigned and has not been installed; endpoint enumeration, real loopback/MIX capture, Android pairing on a physical phone, actual device-loss recovery and long-duration stability remain unverified.

Desktop diagnostics are written to `%LocalAppData%\MixPilot\logs\mixpilot-YYYYMMDD.log`; open the folder from the desktop app with **OPEN LOGS**.

The ACX artifact includes VM-only test signing, installation, six-endpoint enumeration and removal helpers plus a SHA256 manifest. Test installation must happen in a disposable Windows VM or dedicated test machine, never on a daily-use PC. Production deployment still needs a driver-signing workflow and a proper installer.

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
