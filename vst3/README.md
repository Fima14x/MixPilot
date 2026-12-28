# VST3 integration plan

VST3 is part of the planned channel processing chain. The intended design is an independent plug-in chain per channel, but the current UI does not expose plug-in slots and the prototype does not load or execute VST3 binaries yet.

## Selected approach

Use the official Steinberg VST 3 SDK directly for the first host implementation. The current SDK is MIT-licensed; keep its copyright and license notices when distributing SDK-derived code. Do not copy SDK source into this repository until the exact SDK revision has been selected and its license files are included.

Official resources:

- https://github.com/steinbergmedia/vst3sdk
- https://steinbergmedia.github.io/vst3_dev_portal/

## Host requirements

1. Scan configurable VST3 folders and validate plug-in bundles before loading.
2. Load effects in an isolated worker process where practical; a third-party plug-in must not be able to crash the UI/control server.
3. Keep all plug-in processing off the UI thread.
4. Prepare every instance with the active sample rate, block size and channel layout.
5. Support state save/restore, bypass, latency reporting and plug-in editor windows.
6. Never allocate memory, perform disk I/O, or wait on locks in the audio callback.
7. Detect a plug-in crash/hang and bypass that insert without stopping the whole mixer.

## First implementation order

- VST3 scanner process.
- Plug-in metadata cache.
- Single stereo insert per channel.
- Parameter snapshot/automation bridge to WPF and remote control.
- Multiple inserts, reorder, preset/state save.

The initial C++ `MixerEngine` is only the summing core. The VST3 host is a separate module that will process channel buffers before the independent MIX and HEADPHONES sends.
