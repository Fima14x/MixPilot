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

This is an active development build, not yet a usable system audio driver/mixer. The native app, phone control and DSP core are implemented, but **WASAPI capture/render, per-app routing, Windows virtual playback/recording endpoints and the SysVAD-derived driver are not connected yet**. The DSP currently processes caller-supplied float buffers; it does not yet receive Windows audio. VST3 hosting is planned after the device/driver transport is stable. Do not select MixPilot as a Windows playback or recording device yet.

## Project layout

- `engine/` — C++ audio/DSP core, exported C API and native tests.
- `desktop/MixPilot.Desktop/` — native WPF Windows application and LAN control server.
- `mobile/android/` — native Android remote application, locked to landscape.
- `remote/start-windows.bat` — compatibility launcher that forwards to the native Windows app; there is no browser-based remote UI in the current project.
- `vst3/` — VST3 integration notes.
- `docs/` — architecture and development roadmap.

## LAN security

The control server listens on TCP port 8766 and uses a six-digit code that changes each desktop launch. Keep it on a trusted private network, allow it only on private Windows Firewall networks, and never expose/forward the port to the public internet. Stronger pairing and encrypted LAN transport will be added before production.
