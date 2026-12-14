# MiniDAW Ultimate V3 — Tank-G MIDI Studio milestone (0.5.0)

This package extends the uploaded MiniDAW V3 source while retaining the existing JUCE project model, `.mdaw` XML format, sequencer, piano roll, playlist, mixer, audio clip references, sampler, recording panel, VST3 host and MIDI export.

## Added in this milestone

### Windows USB MIDI input

- The existing JUCE `AudioDeviceManager` MIDI callback path remains in place.
- The new **View → Tank-G / USB MIDI Studio** window enumerates MIDI inputs through JUCE and lets the user enable the selected input.
- Incoming note, note-off, CC and program-change messages are queued for the UI capture panel while the existing MIDI-thru queue continues forwarding incoming messages to the hosted VST3 instrument.
- The MIDI callback does not edit the project model or update UI controls directly. A bounded queue transfers captured events to the message thread.

### MIDI-to-pattern recording

- Live note-on/note-off pairs are converted into polyphonic piano-roll notes in a selected 16-step pattern.
- Quantization choices are 1/16, 1/8 and 1/4 note. Note pitch and gate length are stored in the existing `PolyNote` model.
- The destination pattern can be selected from the full pattern bank. The existing project XML already serializes polyphonic notes, so captured patterns are saved through the existing project save workflow without changing the project schema.

### CC automation capture

- Incoming MIDI CC messages can be captured into one of the existing 8 automation lanes.
- Each CC value is normalized to 0..1 and written to the nearest quantized 16-step point.
- The lane is enabled and assigned to a selected existing track. In the current engine, automation lanes multiply that track's gain; this milestone does not claim arbitrary VST parameter mapping or MIDI Learn.
- Existing project serialization already saves automation lane enable state, track target and 16 values.

## Windows build

Requirements:
- Windows 10 or Windows 11 x64
- Visual Studio 2022 with Desktop development with C++
- CMake 3.22+
- Internet access for the first configure (JUCE 8.0.4 is fetched by CMake), or an existing JUCE 8.0.4 source tree

From PowerShell in this `MiniDAW` directory:

```powershell
python tools/check_source.py
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

To use an already downloaded JUCE 8.0.4 checkout:

```powershell
cmake -S . -B build -A x64 -DMINIDAW_JUCE_SOURCE_DIR="C:/path/to/JUCE"
cmake --build build --config Release --parallel
```

The executable is normally under `build/MiniDAW_artefacts/Release/Mini DAW.exe`.

## Tank-G / UltraRig alpha14.1 test procedure

1. Connect Tank-G with a USB data cable and power it on.
2. In Windows, confirm the device is enumerated. A MIDI device may appear in the MIDI device list even if Device Manager categorizes it under sound, video and game controllers or USB devices.
3. Launch MiniDAW and open **Options → Audio / MIDI Settings**. Enable the Tank-G input if it is not already enabled.
4. Open **View → Tank-G / USB MIDI Studio**, press **Refresh**, select the Tank-G entry and choose **Enable selected input**.
5. Select a destination pattern and quantization, press **Start MIDI Capture**, then play notes or trigger the Tank-G's MIDI controls.
6. Press **Stop MIDI Capture**. Note messages should appear in the selected pattern's piano roll. CC messages should populate the chosen automation lane.
7. Save the project, close it, reopen it, and verify that recorded notes and automation remain.
8. Load a VST3 instrument and verify that incoming MIDI is also passed through to the hosted instrument.

The exact MIDI messages emitted by the Tank-G depend on the active UltraRig configuration. The application records standard MIDI note and CC messages; it cannot convert non-MIDI USB audio into MIDI notes in this milestone.

## Current limitations / next phases

- No physical Tank-G has been connected in this build environment; device enumeration and real hardware behavior still need user-side validation.
- The Windows application has not been compiled in this environment. The included GitHub Actions workflow is the compiler validation path.
- CC recording currently writes the existing track-gain automation lanes, not arbitrary plug-in parameters. MIDI Learn, per-control mapping profiles, transport footswitch actions, MIDI output and full controller remapping remain future work.
- The built-in synth is not yet a full live MIDI input target; incoming MIDI-thru currently targets the hosted VST3 instrument. Captured notes are converted to the internal piano-roll pattern model and play through the existing internal synth/sampler during sequencer playback.
- The current pattern model is one 16-step bar. Longer performances wrap into that pattern and may create overlapping notes; use multiple patterns or record shorter takes.
- Android is not implemented in this package. The shared model and pattern conversion logic can be reused, but Android needs a USB-host MIDI implementation, permission handling, touch UI, audio backend validation and its own build/test cycle. Windows VST3 support does not carry over to Android.
- No automatic undo/redo, autosave recovery, offline stereo master render, stem export, plug-in state persistence or plug-in crash isolation is added in this milestone.

## Project compatibility

The project XML schema is unchanged. Existing V2/V3 projects continue to load through the existing version-tolerant loader. New captured polyphonic notes and CC automation use fields already supported by the existing project serializer, so no destructive migration is required.


## V3.0.7 production workflow additions

This source increment adds practical editing helpers without changing the project file schema or audio/MIDI engine interfaces:

- Playlist: select a bar/lane, Ctrl+C / Ctrl+V to copy and paste its pattern assignment, D to duplicate the selected bar to the next bar, Delete/Backspace to clear it. Existing zoom and pan gestures remain.
- Piano Roll: S toggles C-major scale highlighting; C adds a major triad above the selected note. Existing polyphonic note editing and velocity editing remain.
- Mixer: Copy FX and Paste FX copy the selected insert's six effect-slot settings between inserts.
- Automation: Reset lane restores all 16 points to 100%; Linear ramp writes a 0-to-100% ramp across the lane.
- Built-in synth: Pad, Pluck and Organ patch buttons set the existing waveform/envelope/filter parameters.

These are editing and workflow enhancements, not a claim that the current 16-step note model has become a full multi-octave, fractional-grid piano roll, nor that the four-lane/64-bar playlist has become unlimited. Full undo history, autosave/recovery, clip splitting/resizing, plugin parameter automation, additional synth DSP, and Windows/hardware validation remain subsequent engineering work.
