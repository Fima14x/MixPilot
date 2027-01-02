# MixPilot repository instructions

Before changing code, read these files in order:

1. `docs/AI_HANDOFF.md` — verified repository state, architecture, constraints, and remaining work.
2. `docs/IMPLEMENTATION_PROMPT.md` — full engineering brief and acceptance criteria.
3. `docs/ARCHITECTURE.md` and `docs/ROADMAP.md` — update these when implementation changes the architecture or milestone status.

## Non-negotiable project scope

Build MixPilot into a working Windows system audio mixer with a native Android remote. Implement the complete non-VST feature set: real Windows audio I/O, five independently selectable virtual playback endpoints, the virtual MIX recording/microphone endpoint, physical microphone and headphone routing, two independent buses, channel DSP, persistence, diagnostics, recovery, installation, and remote control.

**VST/VST3 hosting is explicitly out of scope. Do not spend time implementing it or leave it as a blocker.**

## Engineering rules

- Inspect the current branch and source before assuming this document is still accurate.
- Preserve and extend the existing C++ DSP engine, WPF desktop client, and native Android application. Do not replace the project wholesale with another mixer.
- Do not create UI-only controls, simulated devices, loopback demonstrations, or placeholder audio paths and describe them as implemented.
- Keep audio processing real-time safe: no allocations, disk access, network I/O, synchronous logging, or blocking locks in audio callbacks.
- Do not perform audio processing on the Android phone. The PC owns the complete audio engine.
- Do not break audio when the phone disconnects or the remote-control server restarts.
- Build and run native tests, desktop build, Android build, and any driver/package validation available in CI. Inspect actual logs and fix failures.
- Update the handoff, architecture, and roadmap as the code changes. Mark a feature complete only after its implementation and relevant tests exist.
- Never claim the virtual driver is ready until a real driver package is built, installed in a supported test environment, and verified to expose the expected endpoints.
- Driver signing and installation must be handled safely. Do not instruct the user to weaken security on their primary Windows installation merely to load an unsigned driver.
- Keep the current simple utility-oriented UI; visual redesign is a separate later phase.
- Work on the active feature branch unless the user explicitly directs otherwise. Avoid unrelated commits and never force-push.

When resuming from another chat, start by reading the repository and checking the latest commits, workflow runs, and build status. Treat this documentation as a handoff, not as proof that any code has already been completed.
