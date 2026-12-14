# Pro Audio Phase 1 — implementation status

This patch adds a first usable pass at the requested pro-audio systems. It is an incremental source milestone, not a claim of parity with FL Studio or a release-certified DAW.

## Implemented in source

- **Offline full-song render:** File → Render full song to audio exports a stereo 24-bit WAV/AIFF/FLAC file. The UI detaches the live audio callback before rendering so the offline transport/DSP state is not concurrently accessed by the device callback.
- **Plugin parameter automation foundation:** eight persisted per-insert VST parameter lanes, each with 16 normalized step values. The engine applies values while rendering the corresponding insert. This is step automation, not freehand/curve automation, and the UI editor is still pending.
- **Waveform operations foundation:** message-thread helpers for normalize, reverse, fades and varispeed stretch. Varispeed changes pitch; pitch-preserving WSOLA/phase-vocoder stretch and a full non-destructive clip editor are not included.
- **MIDI CC mapping foundation:** fixed-size atomic mappings can map an incoming CC/channel to track or insert gain. The bindings are exposed through the engine API. A guided MIDI-learn capture dialog, plugin-parameter targets and project persistence for mappings remain pending.
- **Multichannel input capture foundation:** preallocated callback capture supports up to eight input channels and writes a multichannel WAV. The Recorder panel now exposes Multi arm/stop and Save MT. Actual channel count depends on the audio device and enabled input channels; the app's default device setup still requests one input.
- **Master true-peak guard foundation:** a 4x linear-interpolation inter-sample peak estimate with fast attack and smoothed release is applied after the existing master chain. This is a protective estimate, not a standards-certified oversampled true-peak limiter; loudness metering and a full mastering suite remain pending.
- **Plugin latency compensation:** the engine measures reported VST3 insert latency and delays lower-latency insert paths to align with the maximum reported insert latency (bounded to 8191 samples).

## Not implemented / not safe to claim

- **Out-of-process plugin crash isolation is not implemented.** VST3 plugins still execute in the DAW process. A real implementation needs a helper executable, shared-memory or low-latency IPC audio transport, MIDI/event transport, plugin lifecycle/state protocol, watchdog/restart handling and Windows integration tests. A mutex or exception handler cannot isolate an access violation in-process.
- MP3 export is not bundled. The offline renderer reports this and supports WAV/AIFF/FLAC; MP3 needs a separately licensed/selected encoder.
- Freehand automation curves, pitch-preserving time stretch, complete MIDI Learn UI/persistence, and certified true-peak limiting still need implementation.

## Validation

Run `python tools/check_source.py` for deterministic source-level checks. This environment did not contain a JUCE source checkout or a completed generated build tree, so no C++ compiler build or Windows/VST3 hardware test is claimed. Configure with CMake and JUCE 8.0.4 on Windows x64 before using this build for production audio work.
