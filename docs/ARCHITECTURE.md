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

- Virtual Windows audio driver: creates five render endpoints and one capture endpoint; not implemented yet.
- Driver/user-mode transport: bounded low-latency packet/ring-buffer transport; not implemented yet.
- Native C++ engine: per-channel DSP, dual-bus summing and meters. A C ABI (`MixPilotNative`) exposes parameter/process calls.
- WASAPI audio host: event-driven shared-mode physical capture/render path. It captures one physical microphone and up to five optional endpoint loopback streams, routes them to the six strips, processes them in the C++ engine and renders HEADPHONES BUS to physical output. A 48,000-frame SPSC ring accepts MIX BUS blocks and exposes them through a native read API for a future background transport. An initial ACX 1.1/KMDF source scaffold under `driver/acx` now creates five distinct render circuits and INF interfaces. It deliberately omits the sample's synthetic capture path. The WDK project/INF have not yet been built or validated; no MIX capture endpoint or packet transport exists.
- Windows desktop app: native WPF control surface, state persistence and local TCP control server.
- Android remote app: native Java Android Views, locked to landscape; no browser, WebView or audio processing.

## Implemented native DSP

- Input gain and pan.
- Independent MIX and HEADPHONES sends.
- Three-band EQ (low shelf, mid bell and high shelf).
- Noise gate with attack/release envelope smoothing.
- Compressor with envelope detection and ratio/threshold.
- Basic peak limiter (hard ceiling; not a look-ahead true-peak limiter).
- Channel and bus peak meters.
- 5 ms audio-thread smoothing for faders, sends, pan, channel mute/enable/solo and bus masters to avoid abrupt gain steps/clicks; this is implemented without callback allocations or mutexes.

The DSP engine processes caller-supplied planar float32 buffers. The event-driven WASAPI worker now captures physical MIC and renders HEADPHONES BUS on a live Windows audio path. Five optional loopback streams are connected to GAME/CHAT/MEDIA/AUX strips but cannot become active until the virtual render endpoints exist. MIX BUS is exposed to a future consumer through a bounded SPSC FIFO and native read API; no Windows capture endpoint is connected yet. Dedicated MIC denoising/noise suppression is not yet implemented.

## Windows device catalog progress

The native DLL now has a Core Audio endpoint enumeration API:
- render/playback endpoint list;
- capture/recording endpoint list;
- stable endpoint ID, friendly name, Windows state flags and current console-default marker;
- immutable snapshots with explicit release functions.

The WPF service layer has a P/Invoke wrapper in `WindowsAudioDevices.cs`. `AudioSetupWindow` lists active endpoints, persists physical device IDs and per-strip endpoint IDs, auto-associates render endpoints named `MixPilot GAME/CHAT/MEDIA/AUX 1/AUX 2` with their strips, and starts/stops the native WASAPI host.

## Remote protocol

The Windows application listens on TCP port `8766` on the local network. The Android app sends newline-delimited JSON commands. The first message authenticates with the six-digit session code displayed by the Windows application. Supported commands include `set_channel`, `set_master` and `set_effect`. State updates are broadcast to connected clients.

This development transport is intended only for a trusted private LAN. It is not encrypted and must not be forwarded to the public internet. Encrypted transport, persistent device identities, revocation and stronger pairing are production hardening tasks.

## Real-time rules

The audio callback must not allocate, log synchronously, access disk, perform network I/O, open UI windows, or block on a mutex. UI/remote parameter changes are applied through atomics or another proven real-time-safe snapshot mechanism. DSP state and smoothed parameter ramps belong to the audio thread. The mixer currently uses 5 ms one-pole ramps for gain/send/pan/active-state and bus-master changes. The WASAPI worker registers with MMCSS using the `Pro Audio` task profile when available. It also uses a bounded (±1000 ppm) FIFO-occupancy PI correction with fractional linear-interpolation reads to compensate for small independent capture/render clock differences; portable tests cover controller direction and bounds, while real-device drift/stress validation remains required.

## Current status

Implemented: WPF/Android control foundations, TCP state synchronization, settings persistence, C++ DSP core/C ABI/tests, click-free DSP control ramps, native Core Audio endpoint catalog, event-driven WASAPI physical MIC→DSP→HEADPHONES path, optional five-source loopback inputs, adaptive FIFO clock correction, MMCSS scheduling, bounded SPSC MIX BUS FIFO/read API, portable tests and Windows/Linux CI workflows.

Partially implemented: five ACX render circuits and their INF interfaces exist as source scaffold only; driver build/install/Windows enumeration remain unverified. GAME/CHAT/MEDIA/AUX loopback sources cannot run until endpoints enumerate; MIX BUS has a tested FIFO/read API but no background driver pump or capture endpoint. Not yet implemented: MIX capture endpoint, packet transport, device-loss recovery, hardware drift testing, full MIC noise suppression, production installer/signing and hardware integration validation.

A successful desktop EXE build alone is not a functional system mixer.
