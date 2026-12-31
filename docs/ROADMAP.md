# MixPilot development roadmap — non-VST scope

VST/VST3 hosting is explicitly excluded from the current product scope. Do not treat it as a milestone or blocker.

## Milestone 0 — Control foundation

- [x] Native Windows WPF desktop shell.
- [x] Native Android remote app, landscape orientation.
- [x] Six initial strips and independent MIX / HEADPHONES sends in the UI.
- [x] Channel Mute/Solo and built-in effect controls.
- [x] Local TCP pairing and live state synchronization.
- [x] C++ DSP core with dual-bus summing, three-band EQ, gate, compressor and peak limiter.
- [x] Exported C ABI and native engine/API tests.
- [x] Desktop settings persistence.
- [x] Explicit six-input routing contract (GAME/CHAT/MEDIA/AUX1/AUX2/MIC) and portable endpoint-name/index test.
- [x] Click-free 5 ms smoothing for channel gain/sends/pan, mute/enable/solo transitions and bus masters.
- [x] Windows cloud-build workflow added.
- [x] Verify a successful Windows x64 Actions build, WPF publish and ZIP artifact upload.
- [x] Download and inspect the Windows ZIP payload; confirm the app EXE, managed DLL and native DLL are x64.
- [ ] Launch the app and verify device enumeration/audio setup on a Windows test machine.
- [x] Verify Android Actions APK build and artifact upload in CI.
- [ ] Install the APK on a physical phone and test pairing, control updates and reconnect after Wi-Fi loss.
- [x] Make local Windows build fail closed when either the app executable or native audio DLL is missing.
- [x] Add persistent startup, audio-host, transport and settings diagnostics under `%LocalAppData%\MixPilot\logs\`.
- [x] Bound unauthenticated LAN client concurrency and reject oversized JSON command lines.
- [x] Configure Android build workflow to run for pull requests that touch the Android client.

## Milestone 1 — Windows endpoint catalog

- [x] Native Core Audio render/capture endpoint enumeration API.
- [x] Device ID, friendly name, Windows state and default marker in native API.
- [x] WPF P/Invoke wrapper for the endpoint catalog.
- [x] Windows CI compiles the Core Audio enumeration ABI and native tests.
- [ ] Verify actual endpoint enumeration and device IDs on a Windows machine.
- [x] Connect catalog to device settings and persist physical device IDs.

## Milestone 2 — Physical WASAPI audio host

- [x] Initial event-driven shared-mode WASAPI physical microphone capture.
- [x] Optional per-channel WASAPI loopback capture inputs wired to GAME/CHAT/MEDIA/AUX 1/AUX 2 (awaiting the virtual driver endpoints).
- [x] Initial event-driven shared-mode WASAPI physical output render.
- [x] First physical MIC → C++ DSP → HEADPHONES BUS live path.
- [x] Physical endpoint selection by stable Windows ID and persistence in settings.
- [x] Bounded FIFO-occupancy adaptive capture/render clock-drift correction with fractional interpolation and portable unit tests.
- [ ] Real-device long-duration drift and sample-rate stress testing.
- [x] Detect primary WASAPI endpoint invalidation and retry opening the saved mic/output IDs with interruptible bounded backoff.
- [x] Add bounded automatic host reopen with exponential backoff when a loopback source is invalidated (full-host restart; brief physical audio interruption).
- [ ] Validate reconnect after unplug/replug, USB power transitions and audio-driver restart on real Windows hardware; verify that the full-host restart is stable on real devices.
- [x] Bounded SPSC MIX BUS FIFO and native read API for background transport.
- [x] Background desktop-to-driver MIX transport source implemented; Windows runtime delivery still needs validation.
- [ ] Sample rate / channel format negotiation and conversion.
- [ ] Buffer-size management, latency/dropout meters and real-device diagnostics.
- [ ] Device loss, reconnect and service lifecycle recovery.
- [ ] Tests on real Windows audio hardware.

## Milestone 3 — Virtual Windows audio endpoints

- [x] Research and select maintained driver architecture: ACX 1.1 on KMDF using the current Microsoft AudioCodec sample as the baseline.
- [x] Add an ACX 1.1/KMDF source scaffold for five distinct GAME/CHAT/MEDIA/AUX render circuits and matching INF interfaces.
- [x] Add a dedicated GitHub Actions workflow that restores WDK/SDK NuGet packages and attempts the x64 ACX driver build.
- [x] Build the ACX 1.1/KMDF x64 driver with WDK; verify that CI produces the AMD64 `MixPilotAcx.sys`, INF and CAT package.
- [x] Add VM-only test-signing, root-device creation, six-endpoint validation and cleanup helpers; verify scripts parse on the Windows runner.
- [ ] Run test signing/install/endpoint enumeration/cleanup in a disposable Windows VM.
- [ ] Install the unsigned test package in a disposable Windows VM and verify that all five render endpoints and the MIX capture endpoint enumerate.
- [x] ACX MIX capture circuit and INF endpoint source implemented and included in the successful x64 WDK build; endpoint runtime validation pending.
- [x] Native SPSC MIX BUS ring and read API.
- [x] Background desktop-to-driver packet transport source with bounded packets and acceptance counts.
- [ ] Packet timing, driver back-pressure recovery and sustained clock-drift validation.
- [x] Wire each configured virtual render endpoint ID to its matching C++ DSP input index in source (GAME→0, CHAT→1, MEDIA→2, AUX 1→3, AUX 2→4); runtime endpoint/audio validation remains pending.
- [x] Resolve WPF endpoint IDs by stable strip identity and reject a channel collection that does not match the native six-strip order; Windows CI build passed.
- [ ] Reconnect an individual virtual loopback source after endpoint invalidation without blocking the physical render path.
- [x] Connect MIX BUS to the virtual capture endpoint in source (native FIFO → desktop worker → IOCTL → kernel ring → ACX packet callback); runtime validation pending.
- [x] Accept only the advertised PCM formats in ACX render and MIX capture pin callbacks; remove sample WAV/tone-generator initialization from MixPilot MIX capture.
- [ ] Test independent playback endpoint selection in actual applications/games.
- [ ] Driver package, install/update/repair/uninstall and rollback.
- [ ] Test-sign and install the driver in a disposable Windows VM or dedicated test machine.
- [ ] Production signing/distribution approach documented.

## Milestone 4 — Complete DSP and routing

- [ ] Verify all channel DSP parameters affect real live audio.
- [ ] Complete gate/expander timing and EQ/compressor controls.
- [x] Add independent post-sum sample-peak safety guards to MIX and HEADPHONES (-1 dBFS ceiling, immediate attack, 80 ms release; no look-ahead true-peak guarantee).
- [ ] Validate bus safety limiter and headroom on real Windows audio devices with calibrated signals.
- [ ] Improve per-channel limiter and add further clipping/headroom diagnostics.
- [ ] Complete MIC input/output gain and processing chain.
- [ ] Implement and test genuine microphone noise suppression (no placeholder switch).
- [ ] Verify all six strips feed both buses independently.
- [ ] Verify MIX and HEADPHONES bus isolation using loopback/capture tests.
- [x] Add real-time per-channel input/output and MIX/HEADPHONES bus peak meters to the desktop UI using the native DSP meter API.
- [x] Show ACTIVE/INACTIVE/NOT FOUND/ERROR diagnostics and per-endpoint HRESULTs for each virtual loopback route in Audio Setup; protect native/managed C ABI size and offsets with assertions.
- [ ] Verify meter readings against calibrated test signals and physical audio loopback.

## Milestone 5 — Production operation

- [ ] Service lifecycle independent of WPF and Android connectivity.
- [x] Preserve unreadable settings JSON to a timestamped backup before loading defaults.
- [ ] Safe settings migration, atomic persistence and recovery from corrupt settings.
- [ ] Profiles / saved mixer snapshots.
- [x] Add Android reconnect with bounded retry backoff and periodic state heartbeat; CI APK build passes.
- [x] Detect half-open TCP connections with a 15-second read timeout; make manual cancel close an in-flight connect and bind queued writes to their original socket session.
- [ ] Verify phone pairing, slider response and Wi-Fi reconnect on a physical device.
- [ ] Secure device pairing, authentication and encrypted LAN transport.
- [ ] Installer, upgrade, repair, rollback and uninstall tested from a clean system.
- [ ] Real Windows hardware integration matrix and stress tests.
- [ ] Verify app, service and driver artifacts before release.
- [ ] Update user documentation with supported Windows versions, known limitations and installation requirements.

## Release acceptance

The product is not complete until Windows exposes five functional MixPilot playback devices and a functional MixPilot MIX recording device, real audio passes through the correct channels, the two buses work independently, physical MIC and headphones are usable, built-in DSP works on live audio, Android controls the PC without being part of the audio path, and install/recovery/build procedures have been validated.

A compiling EXE/APK, UI controls, device names, or DSP unit tests alone do not satisfy release acceptance.

- [x] Bounded SPSC MIX BUS FIFO and native read API for a future background driver transport.
- [x] Portable tests for MIX FIFO channel ordering, wrap-around, overflow and drop accounting.

## Driver implementation decision

The selected implementation base is ACX 1.1 / KMDF, pinned to Microsoft Windows-driver-samples commit `bc620750290b6bd463a8168ade5e54255ab9cac7`. The source has five independent render circuits plus a MixPilot MIX capture circuit. The MIX packet path uses a bounded nonpaged SPSC ring and a sequential WDF IOCTL queue; a desktop worker submits PCM16 MIX packets without blocking the WASAPI callback. The WDK build, endpoint installation, runtime capture/render behaviour and back-pressure still require validation. The sample's synthetic tone capture path is bypassed by MixPilot's real ring reader.


## Feature-branch implementation note — 2026-12-31

The source-level mapping and post-sum bus guards above are implemented on `feature/windows-cloud-build`. They must not be treated as runtime-verified until fresh CI passes and the installed driver exposes the endpoints on a disposable Windows VM or dedicated test machine.
