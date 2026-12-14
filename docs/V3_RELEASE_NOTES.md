# MiniDAW Ultimate V3 — development milestone

V3 builds on the uploaded V2 project and preserves its existing project format and workflows.

## Implemented in this milestone

- Expanded pattern bank from 16 to 32 patterns. The pattern colour palette now has a distinct colour for every slot.
- Expanded mixer from 8 total channels (Master + 7) to 12 total channels (Master + 11).
- Expanded each mixer insert/master effect chain from 4 to 6 slots.
- Expanded automation lane capacity from 4 to 8.
- Updated CMake application version to 0.4.0.
- Existing V2 project XML remains readable: project loading already bounds-checks incoming pattern, insert, effect-slot and automation data, and missing newly-added entries retain model defaults.
- Existing features retained: step sequencer, polyphonic piano roll, playlist, mixer routing/sends, built-in synth, sampler, audio clips, recording, automation, mastering controls, MIDI export and Windows VST3 hosting.

## Validation

Run `python tools/check_source.py` for deterministic source-level regression checks.
Run the Windows x64 GitHub Actions workflow to configure and compile against JUCE 8.0.4. A successful source check is not a substitute for a compiler build.

## Explicitly not complete / next phases

This V3 milestone is not a claim of full FL Studio feature parity. The following still require dedicated implementation and validation: full multitrack audio recording, non-destructive waveform editor and time-stretch, clip-level automation curves and plugin-parameter automation, undo/redo history, autosave/recovery UI, offline stereo master render and stem export, advanced MIDI import/controller mapping, advanced synth engines (wavetable/FM), full mastering suite (true-peak limiter, loudness metering and spectrum analysis), plugin state persistence/crash isolation, and a complete Android touch UI/build.

Windows is the first target. Android remains a separate port: the existing Android directory is a plan, not an APK or tested Android build. Windows VST3 binaries are not Android-compatible.


## USB MIDI input (Windows-first)

- Enabled JUCE MIDI input callbacks for all MIDI inputs enabled in Audio / MIDI Settings.
- Incoming MIDI is queued with `MidiMessageCollector` and drained into the instrument MIDI buffer on the audio thread; MIDI callbacks do not run DSP or touch UI state.
- Incoming note, CC, program-change and other MIDI messages are forwarded to the currently hosted instrument plug-in.
- Tank-G + UltraRig alpha 14.1 can use its documented USB MIDI endpoint. UltraRig's USB audio endpoint is separate and is not treated as MIDI.
- Current limitation: no per-device/channel routing, MIDI learn, CC parameter mapping, or dedicated Tank-G profile yet. Android USB MIDI remains a separate porting milestone.


## Ultimate upgrade milestone 0.5.0

- Added **View → Tank-G / USB MIDI Studio** for Windows MIDI input enumeration and enablement.
- Added a bounded MIDI capture queue that keeps device callbacks separate from UI/model updates.
- Added live MIDI note capture and conversion to the existing polyphonic 16-step pattern model with 1/16, 1/8 and 1/4 quantization.
- Added MIDI CC capture to the existing 16-step track-gain automation lanes.
- Kept the `.mdaw` schema unchanged; existing ProjectIO already serializes polyphonic notes and automation.
- Exact Tank-G/UltraRig alpha14.1 messages and Windows compilation still require validation on a Windows PC with the hardware connected. See `ULTIMATE_UPGRADE.md`.


## Workstation UI milestone 0.6.0

- Refined the dark workstation colour palette.
- Added native resizable floating hosts for the Channel Rack, Playlist, Mixer and Recorder.
- Added View-menu detach and re-dock commands, including Dock all workspace panels.
- Floating hosts are non-owning and keep the original component instances; the existing model, audio engine, project XML and MIDI callback path remain shared.
- Windows compile and physical Tank-G checks remain required; this milestone has not been hardware- or Windows-build-verified in the authoring environment.


## Modular workstation / arrangement update 0.6.1

- Added resizable detachable native windows for Channel Rack, Playlist, Mixer and Recorder; panels retain their original ownership and shared engine/model references when detached.
- Added Playlist zoom (1x–8x), pointer-anchored Ctrl+wheel zoom, horizontal wheel navigation, Shift+wheel navigation and middle-button drag panning.
- Added a viewport overview strip and a SONG-mode playhead highlight.
- No project serialization, audio engine, MIDI callback, Tank-G MIDI Studio or pattern storage changes were made in this update.
- Source-level regression checks cover the new arrangement controls. A Windows compile and physical Tank-G test remain required.


## V3.0.7 workflow update

- Added bar-level Playlist copy/paste, duplicate-next-bar and clear shortcuts.
- Added Piano Roll C-major scale highlighting and major-triad stamping.
- Added Mixer effect-chain copy/paste across inserts.
- Added Automation lane reset and linear-ramp generators.
- Added built-in synth Pad, Pluck and Organ patch presets using existing engine parameters.
- No project serialization changes; existing Tank-G / UltraRig USB MIDI input path is untouched.
- Windows compile and physical Tank-G verification are still required before release use.

Build version: 0.7.0 (workflow expansion).
