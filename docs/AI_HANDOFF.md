# MixPilot — AI handoff / verified project context

> Implementation history and current verified status — 2026-12-31. The newest status section takes precedence over earlier snapshots below.

## Current verified status — 2026-12-31, branch head `07196c4`

Repository: `Fima14x/MixPilot`; branch: `feature/windows-cloud-build`; PR: #1.

### Latest implementation commits

- `bbc148c` — removed duplicate `PAGED_CODE_SEG` annotation from `CCaptureStreamEngine::Run()`.
- `915038e` — releases MIX ring ownership during `CCaptureStreamEngine::ReleaseHardware()`, adds 250 ms reconnect backoff to the desktop IOCTL worker, and corrects an obsolete INF comment.
- `1ea5bc8` — corrected StampInf tool lookup.
- `9738f10` — removed duplicated trailing content from `Build-Driver.ps1`.
- `7960146` — fixed malformed GUID data, removed `constexpr` from WDK `FIELD_OFFSET`, and selected 64-bit MSBuild.
- `68eb945` — inlined `CCaptureStreamEngine::GetCapturePacket()` and resolved the final driver link error.
- `287c877` — documented initial successful x64 driver and app artifacts.
- `0e71095` / `5bb4f8d` — added VM-only test-signing/install/cleanup helpers and PowerShell AST validation.
- `925350e` — fixed PowerShell variable interpolation in the common test helper.
- `fb0351a` — added SHA256 manifest generation and test-certificate file cleanup.
- `8ba4345` — corrected local PowerShell script paths in driver instructions.
- `b017c91` — refreshed docs with current verification and VM-test boundaries.

### Verified Actions — all succeeded on branch head `07196c41654f400224168e2057968bda8c78a717`

- Windows x64 WPF/native package build: https://github.com/Fima14x/MixPilot/actions/runs/52940153093
- Portable C++ engine/API tests: https://github.com/Fima14x/MixPilot/actions/runs/52940153055
- ACX/WDK x64 build and PowerShell AST validation: https://github.com/Fima14x/MixPilot/actions/runs/52940153012
- Android APK build: https://github.com/Fima14x/MixPilot/actions/runs/52940152998

ACX driver artifact:
- `MixPilot-ACX-x64`, artifact ID `18319368655`.
- Downloaded and inspected: `MixPilotAcx.sys` (54,272 bytes), INF, CAT, PDB, README, `Manifest.json` and all four VM test helpers.
- PE machine type is `0x8664` (AMD64/x64).
- SYS SHA256: `68899CADB226FBA7B005E648A1AE23497C8C3905988D6A2BD0B6EC3B76ABACCF`.
- All manifest SHA256 values for SYS, INF, CAT and PDB match the artifact. WDK Signability completed. Package remains unsigned.

Windows app artifact:
- `MixPilot-Windows-x64` from run `52934125273`; build workflow succeeded. App package contents were inspected on the preceding successful run and contain `MixPilot.exe`, `MixPilot.dll` and `MixPilotNative.dll` as AMD64/x64 PE binaries.

### VM test helpers

- `Test-Common.ps1`: administrator check, VM/dedicated-test-host guard, Windows Kits tool lookup, PnP helpers and TESTSIGNING state.
- `Sign-TestPackage.ps1`: creates/reuses a local code-signing certificate, trusts it in LocalMachine Root/TrustedPublisher, signs and verifies the CAT; optional `-EnableTestSigning`.
- `Test-Install.ps1`: requires Windows 11 build 22621+, administrator and TESTSIGNING; stages the package, creates `ROOT\MixPilotAudio` using locally installed WDK DevGen, installs with PnPUtil, then checks root problem code and six AudioEndpoint friendly names.
- `Test-Remove.ps1`: removes the root device, optionally removes Driver Store package and local certificate (including exported `.cer` file), and disables TESTSIGNING last.
- All five PowerShell scripts passed AST parsing on the Windows runner.
- DevGen and SignTool are not redistributed. The helpers refuse non-VM physical hosts by default; only use them in a disposable Windows 11 22H2+ VM or a dedicated driver test machine.

### Additional verified artifacts

- Windows ZIP artifact ID `18318413246`: inner ZIP contains the app EXE, managed DLL and native DLL; each is x64/AMD64.
- Android APK artifact ID `18318907815`: `app-debug.apk`, 860,014 bytes, SHA256 `ad86977f2cf4f9507a54bc6acc11d1e1cf838927d08754445433be47bf6abbb0`.
- Desktop daily log path: `%LocalAppData%\MixPilot\logs\mixpilot-YYYYMMDD.log`, accessible from the desktop **OPEN LOGS** button.

### Important validation boundary

CI produced a real x64 `.sys`, checked package signability, parsed test helpers and generated the package manifest. No driver has yet been installed on a Windows machine. No virtual endpoint enumeration, real render loopback, OBS/Discord MIX capture, latency, clock-drift or device-recovery runtime tests have been performed. Next step is to run the supplied scripts in a disposable Windows VM, inspect the endpoint report and SetupAPI log if installation fails, then exercise actual audio routing. Never install this unsigned/test driver on the user's daily PC.
## Historical implementation record and earlier CI findings

> Historical notes below document how the first Windows audio host and transport were implemented. The current verified state at the top of this file takes precedence. In particular, the ACX driver now builds in CI and the MIX transport source is implemented; runtime installation and real audio testing are still pending.

Repository: `Fima14x/MixPilot`; working branch: `feature/windows-cloud-build`; pull request: #1 to `main`.

New source work added after the original physical WASAPI host:

- `455de00`: fixed ACX capture callback declarations; added a true MixPilot MIX capture circuit, WDF device-interface IOCTL queue, and nonpaged kernel SPSC packet ring. The capture callback reads real packet data from that ring rather than the sample tone generator.
- `e8d65ff`: added `MixBusTransport.cs`; the WPF app discovers the driver's SetupAPI interface and forwards native MIX FIFO packets as stereo PCM16 through the IOCTL on a background worker.
- `50c18a6`: corrected the WASAPI RAII handle wrapper so MSVC can instantiate its event-handle array; adjusted the native API send test for the engine's intentional 5 ms smoothing; excluded MixPilot MIX from the physical microphone selector to prevent a feedback loop; optimized kernel ring writes to publish one packet at a time.
- `c443adf`: updated project status documentation and made the peak-meter test check a settled second block.

CI evidence:
- On commit `50c18a6`, the Windows runner successfully configured CMake and compiled `MixPilotNative.dll`, `mixpilot_engine_tests.exe`, and `mixpilot_native_tests.exe`. CTest then found a Windows-only stack overflow in `MixerEngineTests.cpp` because six 48k-frame arrays lived on the 1 MB test stack; a separate test expected the master peak meter to ignore the first block's ramp transient.
- The 48k-frame arrays were moved to heap-backed vectors, and `NativeApiTests.cpp` processes a second block before asserting the steady-state master peak. These fixes were subsequently confirmed by passing Windows and portable C++ CI runs.
- The Windows user-mode workflow is separate from `.github/workflows/build-driver.yml`, which restores WDK/SDK packages and successfully builds the ACX x64 driver. Passing either build workflow does not establish runtime operation; installation and endpoint testing still require a disposable Windows VM.
- Do not claim runtime success until all five render endpoints, the MIX capture endpoint, per-endpoint loopback input and the MIX packet path have been verified on Windows.

Next engineering priorities (current, supersedes earlier task ordering):
1. Validate local test signing, `ROOT\MixPilotAudio` creation and all six AudioEndpoint registrations in a disposable Windows 11 22H2+ VM using the scripts in the latest ACX artifact.
2. If endpoint installation fails, inspect `MixPilot-TestInstall.json`, the copied SetupAPI log tail and device problem codes; fix the INF/ACX PnP lifecycle rather than masking the error.
3. Once endpoints enumerate, test each GAME/CHAT/MEDIA/AUX playback device independently and verify WASAPI loopback reaches its matching DSP strip.
4. Test physical MIC → DSP → HEADPHONES and MIX BUS → MixPilot MIX capture from an actual client such as OBS/Discord; verify the buses are independent.
5. Measure end-to-end latency, packet underruns, back-pressure, long-duration clock drift, device removal/restart and repeated D0/PrepareHardware/ReleaseHardware cycles.
6. Finish robust device-loss recovery, Windows installer/update/repair/uninstall, signing/release packaging, Android reconnect/security and remaining DSP controls.

Audio path in source currently intended:
`physical MIC + 5 WASAPI loopback sources → six DSP strips → MIX BUS + HEADPHONES BUS`.
`MIX BUS → native SPSC FIFO → WPF background worker → WDF IOCTL → nonpaged driver SPSC ring → ACX MixPilot MIX capture packet`.
The physical HEADPHONES BUS continues to the selected physical WASAPI render endpoint. The phone is not part of this audio path.


This file is a durable handoff for a future ChatGPT/Codex/other coding session. It records the repository state that was inspected, the intended product, and the next engineering work. It is not a claim that planned features already work.

## Product goal

MixPilot is intended to be a practical Windows system audio mixer with a native Windows desktop control application and a native Android remote. The objective is a complete working audio product, not a visual prototype.

The user has explicitly requested **all functional non-VST features**. VST/VST3 hosting is excluded from the current scope. Do not treat it as a required milestone or spend time implementing it.

The immediate priority is correctness and real audio functionality. Keep the existing interface simple and functional; visual redesign comes later.

## Repository and branch

- Repository: https://github.com/Fima14x/MixPilot
- Working branch at the time this note was written: `feature/windows-cloud-build`
- The Windows cloud-build workflow was added in commit `37c1832b1c78cd93d6481f19a9a7e71d619833f4`.
- The repository contains a Windows workflow at `.github/workflows/build-windows.yml` and an Android workflow at `.github/workflows/build-android.yml`. The Windows workflow now uses a branch-scoped concurrency group to cancel superseded runs.
- Initial Windows workflows were queued on 2026-12-30; that historical state was superseded by later successful Windows, C++ and ACX runs documented at the top of this file.
- The branch has PR #1 open against `main`; re-check mergeability and current Actions state before assuming it remains current.
- Root `AGENTS.md` points future agents to this handoff and the full implementation prompt.

Always inspect the latest default branch, active branch, commits, PR, and Actions runs before making changes. The state above can become stale.

## What was present when the repository was inspected

### Native C++ engine

Files:
- `engine/include/MixerEngine.h`
- `engine/src/MixerEngine.cpp`
- `engine/include/MixPilotNative.h`
- `engine/src/MixPilotNative.cpp`
- `engine/tests/MixerEngineTests.cpp`
- `engine/tests/NativeApiTests.cpp`
- `engine/CMakeLists.txt`

The engine is C++20. It has a real-time-oriented planar float32 processing function, a C ABI DLL named `MixPilotNative.dll`, and native tests.

Existing DSP / mixer functionality in the inspected source:
- Up to 16 internal channels; the UI currently creates six strips.
- Per-channel input gain, pan, independent MIX send and HEADPHONES send.
- Channel enabled, mute and solo.
- Three-band EQ (low shelf, mid bell, high shelf).
- Noise gate.
- Compressor.
- Peak limiter (simple sample peak clamp, not a look-ahead true-peak limiter).
- MIX and HEADPHONES master levels and mute.
- Per-channel and master peak meters.
- Atomic control parameters and no heap allocation in the core `process()` function.

Important limitation: the engine processes buffers supplied by a caller. It does not open Windows devices itself. The existence of DSP code and tests does **not** mean live system audio is currently routed through it.

### Windows audio device catalog and initial physical WASAPI host (added after the initial inspection)

Files:
- `engine/src/WasapiDevices.cpp`
- `engine/include/MixPilotNative.h` (extended)
- `desktop/MixPilot.Desktop/Services/WindowsAudioDevices.cs`

The native DLL exposes Core Audio endpoint snapshot enumeration for render and capture flows, returning endpoint ID, friendly name, state flags and default marker. The WPF service wrapper marshals the endpoint data through P/Invoke. The catalog is wired to `AudioSetupWindow.xaml(.cs)`. The window shows active endpoints, stores their device IDs in `MixerState.CaptureDeviceId` / `RenderDeviceId`, and starts/stops the physical host. Its status line dynamically reports whether the MixPilot MIX capture endpoint is present; CI has built the driver package, but that endpoint remains unavailable until the test package is installed and enumerated on Windows.

The native `engine/src/WasapiAudioHost.cpp` is an event-driven shared-mode WASAPI implementation. It captures the selected physical microphone plus up to five optional WASAPI loopback streams identified by configured MixPilot render endpoint IDs. Each source has its own bounded FIFO and adaptive clock correction and is routed to its matching engine strip (GAME..AUX2 indexes 0..4, MIC index 5); HEADPHONES BUS is rendered to the selected physical output. The five-circuit ACX driver is now successfully WDK-built in CI but is not installed yet, so those loopback IDs remain inactive until Windows actually enumerates the endpoints. It exports running/error state, sample rate, buffer sizes, maximum source FIFO fill, worst clock correction, active loopback mask and frame/drop counters. Audio is not automatically started; the user explicitly starts it from Audio Devices.

Known limitations of this first pass:
- GAME/CHAT/MEDIA/AUX1/AUX2 are implemented as optional WASAPI loopback sources but remain silent until the five virtual render endpoints exist.
- MIX BUS is computed and copied into a bounded 48,000-frame SPSC ring. `mp_audio_host_read_mix` is drained by the WPF background worker, which sends packets through the WDF IOCTL into the ACX MIX capture packet ring. The driver package builds in CI; runtime installation and capture validation remain pending.
- It applies a bounded (±1000 ppm) FIFO-occupancy PI correction with fractional linear interpolation to compensate for capture/render clock drift; hardware stress validation is still outstanding.
- It does not yet automatically recover/reopen after device invalidation.
- Native Windows compilation, WPF publish, portable C++ tests and ACX x64 driver compilation are now confirmed in GitHub Actions. Real-device runtime and audio-path tests remain pending.

### Windows desktop

Files include:
- `desktop/MixPilot.Desktop/MainWindow.xaml`
- `desktop/MixPilot.Desktop/MainWindow.xaml.cs`
- `desktop/MixPilot.Desktop/Models/MixerState.cs`
- `desktop/MixPilot.Desktop/Services/MixerStateStore.cs`
- `desktop/MixPilot.Desktop/Services/NativeAudioEngine.cs`
- `desktop/MixPilot.Desktop/Services/RemoteControlServer.cs`
- `desktop/MixPilot.Desktop/MixPilot.Desktop.csproj`

The app is WPF targeting `net10.0-windows`. It has six strips (GAME, CHAT, MEDIA, AUX 1, AUX 2, MIC), two sends, basic effect toggles and settings, persisted state, a native DLL wrapper, and remote-control status/pairing display.

The current native engine calls `mp_engine_process` from the event-driven WASAPI worker. Physical MIC is routed to strip 5 and HEADPHONES BUS is rendered to the selected physical output. Up to five optional WASAPI loopback capture clients are wired to strips 0..4, and WPF passes their saved endpoint IDs into the native host. Those five clients remain inactive until the five virtual render endpoints are installed and enumerated by Windows. The driver now builds in CI, but this remains a partial live audio path rather than a validated complete Windows system mixer.

### Android remote

File:
- `mobile/android/app/src/main/java/com/mixpilot/remote/MainActivity.java`

It is a native Java Android application, landscape-oriented, with a remote mixer UI. It communicates with the PC over TCP sockets using newline-delimited JSON. It is not a browser or WebView application.

### Remote protocol as inspected

- TCP port: `8766`.
- Six-digit pairing code generated by the desktop app.
- Newline-delimited JSON messages.
- Commands include `set_channel`, `set_master`, `set_effect`, and `get_state`.
- PC broadcasts state to connected clients.
- Transport is currently unencrypted and intended only for a trusted private LAN. Do not expose it directly to the public internet. Production hardening should include authenticated pairing/device identity, safe reconnect behaviour, and encrypted transport.

### Build pipeline

The Windows workflow currently:
1. Checks out source on `windows-latest`.
2. Installs .NET 10.
3. Configures/builds the C++ engine with CMake/MSVC.
4. Runs CTest.
5. Publishes WPF as self-contained `win-x64`.
6. Checks for `MixPilotNative.dll`.
7. Zips the publish folder and uploads a 14-day Actions artifact.

The project file references `engine/build-win/Release/MixPilotNative.dll` as a conditional content item. Verify that the DLL is actually present in the published output during a real run; do not assume the path is correct without checking build logs and artifact contents.

A self-contained WPF ZIP is not a full MixPilot system mixer while the virtual driver, driver transport, MIX capture endpoint, service lifecycle, and installer remain absent.

## Required target audio topology

The following is the intended product behaviour. Refine the exact driver transport and endpoint model through implementation, but preserve the user's functional requirements.

### Virtual playback devices (applications send audio into MixPilot)

Windows must expose five independently selectable playback endpoints:
- `MixPilot GAME`
- `MixPilot CHAT`
- `MixPilot MEDIA`
- `MixPilot AUX 1`
- `MixPilot AUX 2`

A user must be able to select the relevant endpoint in a game's or application's Windows audio settings. Audio sent to each endpoint must arrive in the corresponding mixer strip. These must be actual working Windows audio endpoints, not names in the WPF interface.

### Capture and physical devices

- Provide a virtual recording/capture endpoint for the MIX BUS so OBS, Discord, streaming/recording software, and other apps can receive the actual live MIX output.
- The MIC strip must capture a user-selected physical microphone through WASAPI. It is an actual source strip and is processed on the PC.
- Provide selection of a physical headphones/speakers output for the HEADPHONES BUS.
- The MIC source must be independently sent to MIX and HEADPHONES like the other strips.
- Do not add a redundant second virtual microphone endpoint unless there is a concrete user-facing requirement; the MIX BUS is the virtual program-mix capture endpoint.

### Buses and signal flow

- Every strip has independent `MIX SEND` and `HEADPHONES SEND`.
- MIX BUS and HEADPHONES BUS are independent stereo buses.
- Each bus has its own master level, mute and meter.
- No accidental coupling: changing one send/master must not change the other bus.
- The physical headphone output receives HEADPHONES BUS only.
- The virtual MIX capture endpoint exposes MIX BUS only.
- The MIC strip participates in the same dual-bus architecture and can be excluded from either bus independently.

### Required built-in DSP (no VST)

Keep and extend the existing C++ DSP. All controls must affect real audio, not just UI state.

Per channel:
- Input gain.
- Pan/balance.
- Gate/expander with usable threshold and timing controls.
- EQ.
- Compressor.
- Limiter.
- Independent bus sends.
- Proper parameter validation/smoothing and reset/recovery behaviour.

MIC processing chain must additionally provide:
- Input gain and output gain.
- Gate/expander.
- Noise reduction / suppression (a real algorithm; never expose a fake non-functional toggle).
- EQ.
- Compressor.
- Limiter.

The existing three-band EQ, gate, compressor and simple limiter are a foundation, not a finished production DSP suite. Improve and test them. If a third-party noise suppressor is considered, inspect its current licence, CPU cost, architecture compatibility and redistribution requirements first. Never claim denoising works unless it has an actual processing implementation and tests.

### Device and runtime management

- Enumerate available Windows audio devices.
- Let the user select physical microphone and headphones/speaker endpoints.
- Persist device IDs and settings; recover sensibly when a device is unplugged, renamed, unavailable, or changes sample rate.
- Handle device format negotiation, channel layouts, sample rates, buffer sizes and conversion.
- Use a real-time-safe audio path with stable low latency and clear dropout/overrun diagnostics.
- The engine and audio routing must continue when Android disconnects, reconnects, changes Wi-Fi, or the remote server stops.
- App shutdown and device changes must not leave the audio service or driver in a broken state.
- Metering and diagnostics must describe actual input/output buffers, not fabricated values.
- Support profiles/settings restore where practical.

## Engineering architecture target

A reasonable target architecture is:

1. **Virtual Windows audio driver** — an initial ACX 1.1/KMDF source scaffold is in `driver/acx`, derived from Microsoft AudioCodec sample commit `bc620750290b6bd463a8168ade5e54255ab9cac7`. It adapts the device to five render circuits with separate component GUIDs/circuit names, transactional add/remove, and no registered sample capture circuit. Driver compilation, INF validation, signing and Windows endpoint enumeration are still unverified.
2. **Driver/user-mode transport** — safely moves audio packets between the virtual endpoints and the MixPilot audio service. Prefer a bounded, well-defined, real-time-safe ring-buffer/packet design. Do not use blocking device-control calls, disk I/O, network I/O or unbounded locks in the audio callback.
3. **Native audio service / host** — WASAPI capture/render, device enumeration, event-driven audio, format conversion and error recovery. It consumes virtual render streams, feeds the matching DSP channel, captures the physical microphone into MIC, runs the mixer, sends HEADPHONES BUS to the selected physical output, and sends MIX BUS to the virtual capture endpoint.
4. **Existing C++ DSP core** — retain the engine and C ABI where sensible; extend the API safely for processing, configuration, meters and diagnostics.
5. **WPF desktop app** — device selection, service status, mixer controls, DSP settings, profiles, diagnostics and driver install/status. Keep the current basic UI for now; do not undertake a visual redesign.
6. **Native Android app** — remains a remote control surface only. It sends parameters and receives state/meters; no audio processing happens on the phone.
7. **Installer/update/repair path** — package app, service, driver, runtime dependencies and install/remove/repair flows. Driver signing and secure installation must be treated as first-class requirements.

These are design targets, not already implemented components. Select the most reliable Windows-supported driver/service boundary after researching and validating it. Document any change to this architecture.

## Safety, signing and distribution notes

- Kernel audio drivers require the appropriate Windows Driver Kit and a safe signing/testing strategy.
- Do not tell the user to disable Secure Boot or weaken their main Windows installation to load an unsigned driver.
- Use a disposable VM or a dedicated test machine for test-signed driver work.
- Separate a development/test-signed package from a production-signed release.
- Do not commit private signing certificates, passwords, tokens or secrets. Use GitHub Actions secrets only where an explicit certificate-based signing process is established.
- The cloud Windows application workflow is not by itself a complete driver build/sign/install pipeline.

## Known technical concerns to investigate

- Verify every existing native ABI struct layout and P/Invoke declaration together whenever either side changes.
- Verify that native DLL output paths and WPF publish-copy behaviour match the workflow.
- Add an audio host lifecycle independent of the remote server lifecycle.
- Ensure UI/remote parameter writes remain safe while the audio thread reads controls.
- Ensure all internal channel arrays and pointer inputs are bounds-checked.
- Ensure the audio callback does not allocate or block. Preserve and test the 5 ms click-free parameter ramps; add automated tests for audible ramp shape and independent bus behavior.
- Add explicit tests for clipping, invalid float samples, channel count mismatch, sample-rate changes, device loss, buffer underruns/overruns, DSP parameter edge cases and bus isolation.
- Add Windows integration tests for real device enumeration, capture/render, device changes and endpoint loopback.
- Do not assume a driver example is production-ready; validate actual endpoint behaviour on supported Windows versions.

## Next work, in dependency order

1. Check latest branch, PR and Actions before every coding session; current verified head is documented at the top of this file.
2. Run the test-only signing/install helpers in a disposable Windows VM; confirm the six endpoint names and root device problem code.
3. Fix all runtime PnP/circuit failures and verify repeatable start/stop, power transitions and device removal/re-add.
4. Exercise each virtual render endpoint from a real Windows application, verify the correct loopback strip and prove no cross-channel leakage.
5. Exercise physical MIC, independent MIX/HEADPHONES sends and actual MIX capture in OBS/Discord; record latency and dropout metrics.
6. Stress adaptive clock correction and kernel-ring back-pressure for multi-hour sessions; test device invalidation and recovery.
7. Complete remaining DSP controls, genuine MIC noise suppression, persistence/profile migration, Android reconnect/security and diagnostics.
8. Implement and validate install/update/repair/rollback/uninstall and production driver signing before release.

## Definition of done

Do not call MixPilot complete merely because the EXE or APK starts. Non-VST completion requires all of the following:

- The five virtual playback endpoints appear as real Windows playback devices and can be selected independently by applications.
- Audio from each endpoint appears on the correct strip and can be heard/recorded through the correct bus.
- A real physical microphone works as the MIC strip.
- MIX and HEADPHONES sends are independent for every strip.
- The physical output hears only the HEADPHONES BUS.
- The virtual MIX capture endpoint provides the live MIX BUS to OBS/Discord/recording software.
- All built-in DSP controls change actual audio and pass tests.
- Device selection, settings persistence, device loss/recovery, mute/solo, meters and diagnostics work.
- Android can control the PC over the LAN and reconnect without interrupting playback.
- Installer, driver install/update/repair/uninstall and signing approach are documented and tested.
- Windows/Android builds and automated tests pass; the packaged artifacts are inspected.
- Documentation accurately distinguishes tested functionality from limitations.

## Session start checklist

When starting a new chat or coding session:
1. Read `AGENTS.md`, this file, `docs/IMPLEMENTATION_PROMPT.md`, `docs/ARCHITECTURE.md` and `docs/ROADMAP.md`.
2. Inspect the latest source and git history; this handoff can be stale.
3. Check current Actions runs and PR status; never assume queued runs completed.
4. Identify the next smallest deliverable that advances real functionality.
5. Implement code, tests and docs together.
6. Build and inspect logs before saying a change works.

## ACX build automation update — 2026-12-31

- Added `driver/acx/packages.config` pinned to Microsoft Windows SDK/WDK NuGet 10.0.28000.3231 (x64).
- Added `driver/acx/Directory.Build.props` to import the restored WDK/SDK native build props into the ACX solution.
- Updated `Build-Driver.ps1` to restore the pinned packages by default, verify the WDK props are present and build the x64 ACX solution. `-SkipRestore` is available for CI after an explicit restore.
- Added `.github/workflows/build-driver.yml` on the `windows-2025-vs2026` runner. It restores the WDK packages, checks for ACX headers, builds the unsigned ACX package and uploads build outputs/logs.
- The workflow has completed successful x64 builds, including `MixPilotAcx.sys`; the latest checked run also parses all five PowerShell VM helpers, creates `Manifest.json` with SHA256 hashes and uploads the unsigned package. Driver installation, endpoint enumeration and real audio remain unverified.
- The workflow uses the Microsoft WDK NuGet/Visual Studio 2026 approach documented in the Microsoft driver samples and WDK guidance. ACX 1.1 is the supported current ACX model and requires at least KMDF 1.31.
