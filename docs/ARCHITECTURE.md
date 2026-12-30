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
- WASAPI audio host: initial event-driven shared-mode physical capture/render path. The host captures one selected physical microphone plus up to five optional WASAPI loopback streams (one per configured MixPilot playback endpoint), feeds those six sources to their matching C++ strips, runs the engine, and sends HEADPHONES BUS to one selected physical render endpoint. Loopback IDs are supplied by WPF settings and persisted by stable endpoint ID. The separate kernel driver that creates those five endpoints is not yet implemented.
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

The DSP engine processes caller-supplied planar float32 buffers. It is not yet connected to a live Windows audio stream. Dedicated MIC denoising/noise suppression is not yet implemented.

## Windows device catalog progress

The native DLL now has a Core Audio endpoint enumeration API:
- render/playback endpoint list;
- capture/recording endpoint list;
- stable endpoint ID, friendly name, Windows state flags and current console-default marker;
- immutable snapshots with explicit release functions.

The WPF service layer has a P/Invoke wrapper in `WindowsAudioDevices.cs`. `AudioSetupWindow` lists active endpoints, persists physical device IDs, auto-associates render endpoints named `MixPilot GAME/CHAT/MEDIA/AUX 1/AUX 2` with their strips, and starts/stops the native WASAPI host.

## Remote protocol

The Windows application listens on TCP port `8766` on the local network. The Android app sends newline-delimited JSON commands. The first message authenticates with the six-digit session code displayed by the Windows application. Supported commands include `set_channel`, `set_master` and `set_effect`. State updates are broadcast to connected clients.

This development transport is intended only for a trusted private LAN. It is not encrypted and must not be forwarded to the public internet. Encrypted transport, persistent device identities, revocation and stronger pairing are production hardening tasks.

## Real-time rules

The audio callback must not allocate, log synchronously, access disk, perform network I/O, open UI windows, or block on a mutex. UI/remote parameter changes are applied through atomics or another proven real-time-safe snapshot mechanism. DSP state and smoothed parameter ramps belong to the audio thread. The mixer currently uses 5 ms one-pole ramps for gain/send/pan/active-state and bus-master changes. The WASAPI worker registers with MMCSS using the `Pro Audio` task profile when available. It also uses a bounded (±1000 ppm) FIFO-occupancy PI correction with fractional linear-interpolation reads to compensate for small independent capture/render clock differences; portable tests cover controller direction and bounds, while real-device drift/stress validation remains required.

## Current status

Implemented: WPF/Android control foundations, TCP state synchronization, settings persistence, C++ DSP core/C ABI/tests, Windows cloud build workflow, native Windows Core Audio endpoint catalog API and WPF P/Invoke wrapper.

Partially implemented: physical MIC → C++ DSP → physical HEADPHONES routing through the initial WASAPI host. Not yet implemented: virtual GAME/CHAT/MEDIA/AUX playback endpoints, virtual MIX capture endpoint, driver transport, audio inputs for the five app channels, MIX bus delivery to Windows capture clients, real-device validation of adaptive clock-drift correction, full device-loss recovery, complete MIC DSP/noise suppression, production installer/signing and hardware integration validation.

A successful desktop EXE build alone is not a functional system mixer.
