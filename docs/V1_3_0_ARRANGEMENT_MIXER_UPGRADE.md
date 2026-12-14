# MiniDAW 1.3.0 — Arrangement and clip workflow update

## Implemented in this source update

- Expanded the decoded audio clip pool from 8 to 32 slots.
- Added non-destructive per-clip fade-in and fade-out envelopes.
- Added per-clip pitch shift (±24 semitones), playback speed (0.25x–4x), and loop playback.
- Persisted the new clip controls in project external-asset state; older projects default to neutral values.
- Added Shift-click bar-range selection in the playlist.
- Ctrl+C / Ctrl+V copies and pastes a selected contiguous bar section on the selected lane.
- D duplicates the selected bar section.
- Added a shared workstation look-and-feel with rounded controls, hover feedback, and pressed states.

## Audio processing notes

The speed and pitch controls use varispeed resampling: changing speed also changes pitch.
This is not independent formant-preserving or phase-vocoder time stretching. Existing waveform
display and trim controls remain non-destructive. Clip fade envelopes are applied during playback.

## Existing mixer capabilities

The project already includes insert/master effect slots, built-in DSP effects, VST3 effect
hosting on Windows, insert faders/meters, effect-chain copy/paste, and bus/sidechain routing.
This update keeps those systems and improves the shared UI styling.

## Not yet implemented by this update

- Truly unbounded track allocation; audio clip slots are fixed at 32.
- Independent time-stretch that preserves pitch.
- Clip-level automation lanes attached directly to each audio clip.
- Dedicated song marker/section objects and marker navigation.
- Cross-lane rectangular multi-selection and drag-copy of arbitrary mixed audio/MIDI clips.
- Runtime verification on Windows and a full native JUCE build.

The source checker passes, but this is not a substitute for compiling and testing the Windows app.
