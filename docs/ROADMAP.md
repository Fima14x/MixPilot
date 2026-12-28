# Development roadmap

## Milestone 0 — Native control foundation (in progress)
- [x] Native Windows WPF desktop shell (not a browser wrapper).
- [x] Native Android remote app, landscape orientation, six strips in one row.
- [x] Both per-channel sends (MIX and HEADPHONES) visible simultaneously on desktop and phone.
- [x] Per-channel Mute/Solo and Gate/EQ/Compressor/Limiter switches.
- [x] Local TCP pairing with a six-digit session code (up to four clients) and live state synchronization.
- [x] C++ DSP core with dual-bus summing, three-band EQ, gate, compressor and peak limiter.
- [x] Exported C ABI for the desktop app.
- [x] C++ engine and C API tests.
- [x] Built-in processing parameters editable on both native clients and persisted on the PC.
- [ ] Build and test the WPF app on Windows.
- [ ] Build and test the Android APK on a physical phone.

## Milestone 1 — Real Windows audio I/O
- [ ] WASAPI capture/render adapters.
- [ ] Enumerate and select physical mic/headphones.
- [ ] Per-channel buffers, meters and clipping/dropout diagnostics.
- [ ] Stable buffer-size/sample-rate handling and sample-rate conversion.
- [ ] Parameter smoothing and real-time stress tests on Windows.

## Milestone 2 — Windows virtual devices
- [ ] Derive a driver from Microsoft's SysVAD sample.
- [ ] Expose five virtual playback endpoints and two virtual capture endpoints.
- [ ] Replace sample/loopback behavior with an actual transport to the audio engine.
- [ ] Installer, signing, upgrade and rollback.

## Milestone 3 — VST3 hosting
- [ ] Integrate the official Steinberg VST 3 SDK.
- [ ] Scan plug-in folders and display a plug-in browser.
- [ ] Load stereo effects per channel and bus.
- [ ] Parameter automation, state persistence and plug-in editor windows.
- [ ] Crash isolation / bypass strategy and latency compensation.

## Milestone 4 — Production application
- [ ] Profiles with independent state snapshots.
- [ ] QR pairing, device management and revocation.
- [ ] Reconnect behavior and authenticated encrypted LAN transport.
- [ ] Latency, dropout and CPU diagnostics.
- [ ] Automated tests on Windows 11 with real audio devices.
