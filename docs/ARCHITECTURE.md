# MixPilot architecture

## Signal model

Each source is a stereo channel. The processed signal is sent independently to two buses:

- `MIX`: the complete program mix, intended to be exposed to Windows applications as a virtual recording endpoint (`Mixer Mix`).
- `HEADPHONES`: the monitoring mix, intended for a selected physical playback endpoint.

The microphone has its own processing chain and is intended to be exposed as `Mixer Microphone`; it can also feed MIX and HEADPHONES independently. Six initial strips are GAME, CHAT, MEDIA, AUX 1, AUX 2 and MIC.

## Planned Windows topology

### Virtual render endpoints (apps send sound into MixPilot)
- Mixer Game
- Mixer Chat
- Mixer Media
- Mixer AUX 1
- Mixer AUX 2

### Virtual capture endpoints (apps receive sound from MixPilot)
- Mixer Mix — stereo master program mix.
- Mixer Microphone — processed microphone signal.

### Physical endpoints
- Selected physical microphone/capture device.
- Selected physical headphones/speakers/render device.

## Process boundaries

- Windows virtual audio driver: device endpoints and low-latency packet transport (not implemented yet).
- Native C++ engine: per-channel DSP, two-bus summing and meters. A C ABI (`MixPilotNative`) exposes parameter/process calls.
- Windows desktop app: native WPF control surface, state persistence, device settings and local TCP control server.
- Android remote app: native Java Android Views, locked to landscape; no browser, WebView or audio processing.
- VST3 host: planned C++ module that processes each channel before the independent sends.

## DSP currently implemented

- Input gain and pan.
- Independent MIX and HEADPHONES sends.
- Three-band EQ (low shelf, mid bell and high shelf).
- Noise gate with attack/release envelope smoothing.
- Compressor with envelope detection and ratio/threshold.
- Basic peak limiter (hard ceiling; not yet a look-ahead true-peak limiter).
- Channel and bus peak meters.

The engine processes caller-supplied planar float32 buffers. Windows device capture/render adapters are not connected, so it is not yet processing live system audio. Noise reduction/denoising is also not implemented.

## Remote protocol

The Windows application listens on TCP port `8766` on the local network. The Android app sends newline-delimited JSON commands. The first message authenticates with the six-digit session code displayed by the Windows application. Supported commands include `set_channel`, `set_master` and `set_effect`. State updates are broadcast to connected clients.

This development transport is intended only for a trusted private LAN. It is not encrypted and must not be forwarded to the public internet. Encrypted transport, persistent device identities and revocation are production hardening tasks.

## Real-time rules

The audio callback must not allocate, log synchronously, access disk, perform network I/O, open UI windows, or block on a mutex. UI/remote parameter changes are applied through atomics at processing-block boundaries. DSP state belongs to the audio thread.

The MIX and HEADPHONES sends are independent for every strip. Master mute/level is applied after summing. The float engine keeps headroom; final output protection and inter-sample peak control will be handled in the output stage.

## Current status

Native desktop/Android control source and the first DSP processing engine are now present. WASAPI, the virtual driver and VST3 hosting remain pending. The current build is not yet a functional Windows system mixer.
