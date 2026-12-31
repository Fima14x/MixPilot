# MixPilot architecture

## Product scope

MixPilot is a Windows system audio mixer with a native WPF control application and native Android remote. The current development scope includes all non-VST functionality. VST/VST3 hosting is explicitly excluded and is not a release blocker.

## Signal model

Six initial strips: GAME, CHAT, MEDIA, AUX 1, AUX 2 and MIC.

Each strip has independent MIX and HEADPHONES sends. The two stereo buses have separate masters, mute and meters.

- MIX BUS is the program mix exposed to other Windows applications through a virtual capture endpoint named `MixPilot MIX`.
- HEADPHONES BUS is the monitor mix sent to the user-selected physical playback endpoint.
- The physical microphone is captured into MIC and may feed either bus independently.

## Target Windows topology

### Virtual render endpoints (apps send sound into MixPilot)
- `MixPilot GAME`
- `MixPilot CHAT`
- `MixPilot MEDIA`
- `MixPilot AUX 1`
- `MixPilot AUX 2`

### Virtual capture endpoint (apps receive the program mix)
- `MixPilot MIX` — live stereo MIX BUS.

### Physical endpoints
- User-selected microphone/capture endpoint feeding MIC.
- User-selected headphones/speakers/render endpoint receiving HEADPHONES BUS.

## Process boundaries

- Virtual Windows audio driver: an ACX 1.1/KMDF source derivative defines five render circuits (GAME, CHAT, MEDIA, AUX 1, AUX 2) and a true MIX capture circuit. A separate `build-driver.yml` workflow restores the pinned WDK/SDK packages and compiles the x64 driver. The x64 driver project has now compiled successfully in CI and produced `MixPilotAcx.sys`, INF and CAT; the package is unsigned and runtime installation remains pending.
- Driver/user-mode transport: a bounded nonpaged kernel SPSC ring, versioned buffered IOCTL and sequential WDF queue receive MIX BUS packets. The desktop worker finds the driver's device interface and submits PCM16 packets off the audio callback.
- Native C++ engine: per-channel DSP, dual-bus summing and meters. A C ABI (`MixPilotNative`) exposes parameter/process calls.
- WASAPI audio host: event-driven shared-mode physical capture/render path. It captures one physical microphone and up to five optional endpoint loopback streams, routes them to the six strips, processes them in the C++ engine and renders HEADPHONES BUS to physical output. A bounded SPSC FIFO exposes MIX BUS frames to the desktop worker. The five optional loopback streams become active only after the ACX render endpoints are successfully installed and enumerated.
- Windows desktop app: native WPF control surface, state persistence and local TCP control server.
- Android remote app: native Java Android Views, locked to landscape; no browser, WebView or audio processing.

## Implemented native DSP

- Input gain and pan.
- Independent MIX and HEADPHONES sends.
- Three-band EQ (low shelf, mid bell and high shelf).
- Noise gate with attack/release envelope smoothing.
- Compressor with envelope detection and ratio/threshold.
- Per-channel peak limiter (hard sample ceiling; not a look-ahead true-peak limiter).
- Independent post-sum sample-peak safety limiters on MIX and HEADPHONES, set to -1 dBFS with immediate attack and an 80 ms smoothed release. These protect the bus sums when multiple valid channel signals add together; they are not look-ahead true-peak limiters.
- Channel and bus peak meters.
- 5 ms audio-thread smoothing for faders, sends, pan, channel mute/enable/solo and bus masters to avoid abrupt gain steps/clicks; this is implemented without callback allocations or mutexes.

The six-input index contract is defined in `engine/include/AudioRouting.h`: GAME=0, CHAT=1, MEDIA=2, AUX 1=3, AUX 2=4 and physical MIC=5. The same contract supplies the five expected virtual endpoint names and is used by the WASAPI host; a portable test locks down the index/name order. The desktop setup window passes the five endpoint IDs in that order. This is source-level routing, not proof that the endpoints work after driver installation.

The DSP engine processes caller-supplied planar float32 buffers. The event-driven WASAPI worker captures physical MIC plus up to five optional endpoint loopback sources and renders HEADPHONES BUS on a live Windows audio path. The ACX source now includes five render circuits and the MIX capture circuit. MIX BUS travels from the native FIFO through the WPF background worker and a buffered IOCTL into a nonpaged kernel ring, which the ACX capture packet callback drains. The kernel/user transport and driver callbacks are implemented in source, and the WDK x64 build now completes. CI produced a 54,272-byte AMD64 `MixPilotAcx.sys`; the package contains INF and CAT and passed the WDK Signability test. The package is unsigned and has not been installed or runtime-tested. Render and capture pin format callbacks now explicitly accept only the PCM formats advertised by their endpoints; the MIX capture stream no longer initializes the upstream sample WAV reader or tone generator. Dedicated MIC denoising/noise suppression is not yet implemented.

## Windows device catalog progress

The native DLL now has a Core Audio endpoint enumeration API:
- render/playback endpoint list;
- capture/recording endpoint list;
- stable endpoint ID, friendly name, Windows state flags and current console-default marker;
- immutable snapshots with explicit release functions.

The WPF service layer has a P/Invoke wrapper in `WindowsAudioDevices.cs`. `AudioSetupWindow` lists active endpoints, persists physical device IDs and per-strip endpoint IDs, auto-associates render endpoints named `MixPilot GAME/CHAT/MEDIA/AUX 1/AUX 2` with their strips, and starts/stops the native WASAPI host.

## Remote protocol

The Windows application listens on TCP port `8766` on the local network. The Android app sends newline-delimited JSON commands. The first message authenticates with the six-digit session code displayed by the Windows application. Supported commands include `set_channel`, `set_master` and `set_effect`. Android also sends `get_state` every five seconds; Windows replies with a state snapshot, which doubles as the liveness heartbeat. The Android socket read timeout is 15 seconds, after which the remote reconnects with bounded backoff. State updates are also broadcast to connected clients.

This development transport is intended only for a trusted private LAN. It is not encrypted and must not be forwarded to the public internet. Encrypted transport, persistent device identities, revocation and stronger pairing are production hardening tasks.

## Real-time rules

The audio callback must not allocate, log synchronously, access disk, perform network I/O, open UI windows, or block on a mutex. UI/remote parameter changes are applied through atomics or another proven real-time-safe snapshot mechanism. DSP state and smoothed parameter ramps belong to the audio thread. The mixer currently uses 5 ms one-pole ramps for gain/send/pan/active-state and bus-master changes. The WASAPI worker registers with MMCSS using the `Pro Audio` task profile when available. It also uses a bounded (±1000 ppm) FIFO-occupancy PI correction with fractional linear-interpolation reads to compensate for small independent capture/render clock differences; portable tests cover controller direction and bounds, while real-device drift/stress validation remains required.

## Current status

Implemented in source: WPF/Android control foundations, TCP state synchronization, settings persistence, C++ DSP core/C ABI/tests, click-free DSP control ramps, explicit six-channel audio routing contract and portable mapping test, independent post-sum -1 dBFS sample-peak safety guards for MIX and HEADPHONES, native Core Audio endpoint catalog, event-driven WASAPI physical MIC→DSP→HEADPHONES path, optional five-source loopback capture, adaptive FIFO clock correction, MMCSS scheduling, bounded SPSC MIX FIFO, native FIFO read API, five ACX render circuits, ACX MIX capture circuit, sequential WDF packet IOCTL and desktop background MIX transport. The WPF audio setup screen now reports each virtual source as ACTIVE, INACTIVE, NOT FOUND or ERROR with its endpoint HRESULT. It resolves the five render endpoints by stable channel IDs (game/chat/media/aux1/aux2), passes them to the native host in the fixed order, and refuses to start if the six channel IDs do not match the native contract. Per-route HRESULTs are appended to the C ABI status structure; compile-time C++ offset/size assertions and a managed Marshal layout check protect the 104-byte C ABI.

Verified in CI: successful WDK/ACX x64 build and packaging of `MixPilotAcx.sys`, INF and CAT; successful Windows user-mode WPF publish; successful portable C++ engine/API tests. Not yet verified: driver package installation, all six Windows endpoint enumerations, real applications selecting virtual render endpoints, WASAPI loopback data from those endpoints, MIX capture playback/recording, end-to-end latency and clock drift under long runs, device-loss recovery, and clean install/repair/uninstall. CI run: [ACX build](https://github.com/Fima14x/MixPilot/actions/runs/52934125206). All five VM helper PowerShell scripts passed AST parsing on Windows. The artifact includes VM-only test-sign/install/verify/remove helpers and a SHA256 manifest. SYS SHA256: `443bb024193137d449ee902653009ed345c849b01172950a0744c73036228719`. The driver package is unsigned; endpoint enumeration, real audio and production signing are outstanding. Dedicated MIC denoising/noise suppression is also outstanding.

A successful desktop EXE build alone is not a functional system mixer.


## Latest feature-branch work — 2026-12-31

The feature branch has an explicit six-input mapping, stable WPF strip-ID routing, an automated endpoint-name/index test, independent post-sum MIX/HEADPHONES sample-peak guards and safer zeroing on DSP block failure. The Audio Setup diagnostics show the status of each virtual source.

Fresh CI after the WPF stable-ID update passed all four workflows: [Windows](https://github.com/Fima14x/MixPilot/actions/runs/52959023720), [portable C++ tests](https://github.com/Fima14x/MixPilot/actions/runs/52959023832), [ACX x64 build](https://github.com/Fima14x/MixPilot/actions/runs/52959023762) and [Android APK](https://github.com/Fima14x/MixPilot/actions/runs/52959023756). These are build/test/package checks only; physical audio, endpoint installation, MIX capture, and phone pairing remain unverified. If an optional loopback endpoint is invalidated while running, the WASAPI worker marks an error and automatically reopens the selected devices with bounded exponential backoff (250 ms to 5 s). This restarts the full audio host, so physical audio can briefly pause. If a virtual endpoint is absent at initial start, the UI instructs the user to stop/start after driver installation.


## Latest verification snapshot — 2026-12-31

Latest complete CI set: [Windows 52962907686](https://github.com/Fima14x/MixPilot/actions/runs/52962907686), [portable C++ tests 52962907727](https://github.com/Fima14x/MixPilot/actions/runs/52962907727), [ACX WDK 52962907631](https://github.com/Fima14x/MixPilot/actions/runs/52962907631), [Android 52962907604](https://github.com/Fima14x/MixPilot/actions/runs/52962907604). All four succeeded; CTest passed 3/3, including the native ABI layout assertions. This is CI verification only, not hardware/runtime certification.
