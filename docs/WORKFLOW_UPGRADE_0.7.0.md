# MiniDAW Ultimate V3.0.7 — Workflow Expansion

## Included source changes

### Playlist
- Ctrl+C copies the selected bar's pattern assignment.
- Ctrl+V pastes it into the selected bar.
- D duplicates the selected bar into the next bar.
- Delete/Backspace clears the selected bar.
- Existing 1x–8x zoom, pointer-anchored zoom, horizontal scroll and middle-button pan are retained.

### Piano Roll
- S toggles C-major scale highlighting.
- Select a note and press C to add a major triad (root + major third + fifth).
- Existing note move/resize/delete and velocity editing remain.

### Mixer
- Copy FX copies all six effect-slot settings from the selected insert.
- Paste FX applies that chain to the currently selected insert.

### Automation
- Reset lane restores all 16 automation values to 1.0.
- Linear ramp writes a 0.0–1.0 ramp over the 16 points.

### Built-in synth
- Pad, Pluck and Organ buttons apply presets using the existing waveform, ADSR and filter parameters.

## Compatibility and validation

- No project serialization schema changes were made.
- The existing JUCE MIDI input callback and Tank-G / UltraRig USB MIDI capture implementation were not modified.
- `python tools/check_source.py` passes all source-scope checks.
- A native Windows CMake build and physical Tank-G test have not been run in this environment.

## Known remaining work

This is not yet full FL Studio parity. Full undo/redo, autosave/recovery, arbitrary clip split/resize, unlimited arrangement tracks, fractional note timing, scale/chord libraries, arbitrary plugin-parameter automation, advanced synth DSP, and expanded routing UI remain future work.
