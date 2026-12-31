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
- C++ DSP core with independent buses, three-band parametric EQ, gate, compressor, per-channel peak limiter and independent post-sum bus safety guards.
- Explicit GAME/CHAT/MEDIA/AUX 1/AUX 2/MIC channel index contract with a portable automated mapping test.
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
- A shared-mode WASAPI host that captures a physical microphone into MIC and up to five virtual-endpoint loopback sources into GAME/CHAT/MEDIA/AUX 1/AUX 2 in fixed channel order, processes all six strips through the C++ DSP, and renders HEADPHONES BUS to the selected physical output.
- An ACX 1.1/KMDF driver source with five render circuits and a real MixPilot MIX capture circuit.
- A bounded kernel SPSC packet ring, a versioned WDF IOCTL producer, and a desktop background worker that transfers MIX BUS frames to the capture endpoint.
- ACX pin format callbacks validate the advertised PCM formats; MixPilot MIX capture uses only the live ring and not the sample tone/WAV generator.
- Native Android and WPF control surfaces; phone/network connectivity is not part of the audio path.

The ACX driver has completed successful x64 WDK builds, but the package is unsigned and has **not yet been installed or runtime-tested**. Render pins accept stereo PCM16 at 44.1/48 kHz; MixPilot MIX capture accepts stereo PCM16 at 48 kHz and reads only the live MIX ring. The five virtual render circuits and capture endpoint must still be installed and verified on Windows before they can be used by games, Discord or OBS. Render/loopback audio, kernel/user transport latency, long-duration clock drift, device-loss recovery and clean installation/uninstallation still require integration testing. Do not install an unverified test driver on a daily-use PC.

## CI status — 2026-12-31

Latest verified feature-branch checks: Windows run 52959023720, portable C++ tests run 52959023832 (3/3 passed), ACX driver build run 52959023762, and Android APK run 52959023756. WPF endpoint routing is now bound by stable channel IDs and the build passed. Artifacts: Windows 18328035451, ACX 18327791756, Android 18327596203. See `docs/AI_HANDOFF.md` for exact run links. These results validate builds and tests only; they do not prove physical audio/driver runtime behaviour.

- Windows x64 WPF/native package build: [run 52944299640](https://github.com/Fima14x/MixPilot/actions/runs/52944299640), successful. Artifact `18321460796`; extracted and inspected directly: root contains `MixPilot.exe`, `MixPilot.dll`, `MixPilotNative.dll` and `README-FIRST-RUN.txt`; no nested ZIP. All three binaries are AMD64/x64 PE files.
  - EXE SHA256: `a6364b96b192053b9efe9fbc3d944263634088e1aaab0600aa5056d8fca5fbf6`
  - Desktop DLL SHA256: `7dbb97c1b117339587d8eecf08654f0f6dd46afac7d8f38e6d1e4214f1b9ad3b`
  - Native DLL SHA256: `fb4a84abb2811af45ed7fd0ab2c8192f9a7bcb365e22c3d99292202000ed56c3`
- Portable C++ engine/API tests: [run 52944299694](https://github.com/Fima14x/MixPilot/actions/runs/52944299694), successful.
- ACX/WDK x64 build and PowerShell helper syntax validation: [run 52944299656](https://github.com/Fima14x/MixPilot/actions/runs/52944299656), successful. Artifact `18320844096`; SYS/INF/CAT/PDB all match `Manifest.json` SHA256 entries.
  - SYS: `5C221100DBBDAD0451E26008CFC0A115F150280AF039CFFE31BA78A104EDE4B2`
  - INF: `FC288E8242F52FC8E4C2F9C6885CDD776AF799209FEDB64027FF2D87C30CC0DB`
  - PDB: `0AB6152CD1F3975C413CDBA1B538C0FEF77FAC45B20ACF34B0366255EAD98ED1`
  - CAT: `454741D80424648326C8F96E5D66BD95702B78651DE9DF9ACF4B119D52C03EA1`
- Android APK build: [run 52944299657](https://github.com/Fima14x/MixPilot/actions/runs/52944299657), successful. Artifact `18321846122`; `app-debug.apk` is 860,014 bytes, contains AndroidManifest.xml and DEX classes. SHA256: `edc704091aa84576fb7e37a72b2fe891527abbf38a50636bd695031742b95c10`.
- The desktop app has per-channel input/output and MIX/HEADPHONES peak meters sourced from native DSP; meter values are not persisted with settings.
- Physical WASAPI mic/output and optional loopback invalidation trigger bounded host reopen attempts (250 ms to 5 s), preserving saved endpoint IDs. A full-host restart can briefly interrupt the physical monitor path.
- Android uses a 15-second read timeout for missed state heartbeats; manual cancel closes in-flight connects and queued writes remain bound to their original socket session.
- Unreadable settings JSON is preserved as a timestamped backup before default state is loaded.
- Remote TCP reads are bounded, connection counts are capped, state snapshots are atomically cached rather than synchronously marshalled from network threads, slow clients skip intermediate broadcasts, and reserved client slots are released even if the authentication reply fails.
- Android reconnects automatically with bounded backoff and refreshes state every five seconds.
- The latest CI run set passed Windows, C++ tests, ACX and Android: [Windows 52962907686](https://github.com/Fima14x/MixPilot/actions/runs/52962907686), [C++ tests 52962907727](https://github.com/Fima14x/MixPilot/actions/runs/52962907727), [ACX 52962907631](https://github.com/Fima14x/MixPilot/actions/runs/52962907631), [Android 52962907604](https://github.com/Fima14x/MixPilot/actions/runs/52962907604). Fresh artifacts: Windows ID 18329375702, ACX ID 18329670280, Android ID 18327968383. CTest passed 3/3, including routing and native ABI checks. CI confirms compilation and packaging, not physical audio behavior. The driver is unsigned and has not been installed; endpoint enumeration, real loopback/MIX capture, Android pairing on a physical phone, actual device-loss recovery and long-duration stability remain unverified.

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
