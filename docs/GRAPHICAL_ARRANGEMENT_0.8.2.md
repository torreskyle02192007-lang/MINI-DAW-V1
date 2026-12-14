# MiniDAW 0.8.2 — Graphical Arrangement and Sidechain Workflow

## Included in this source update
- Replaced the compact Advanced Workflow window with a graphical arrangement canvas.
- Drag existing clips vertically between tracks and horizontally along the timeline; the right edge resizes a clip.
- Double-click a clip to split at the snapped playhead position; Delete removes the selected clip.
- Drag supported audio files onto a track to import them, or use Import Audio.
- Audio clips draw peak waveforms from decoded source buffers.
- Mixer bus selector, source/destination insert routing, route enable, and sidechain compressor controls.
- Sidechain DSP now exposes threshold, ratio, attack, release, knee, and depth controls, published atomically to the audio callback.
- Existing project XML fields remain compatible; new compressor settings are optional XML attributes with defaults.

## Current limits
- The audio source pool remains eight decoded source slots; arrangement clip count and track editor vectors remain dynamically sized, while the audio runtime snapshot retains its fixed capacity of 1024 tracks and 1024 clips.
- Audio import is non-destructive and uses the existing decoded source pool. A clip references a source slot; it does not yet own an independent media file or full clip-level trim/gain envelope.
- Sidechain compression is a built-in envelope-follower ducking stage on the selected destination insert. It is not yet a fully general external-key patchbay, lookahead compressor, stereo-link mode selector, or metering/reduction history display.
- Dragging and resizing are mouse-based; multi-select, group move, edge fades, slip-editing, time-stretching, and clip automation are future work.
- Existing eight-slot source limit and runtime snapshot limits are unchanged.

## Windows build
Open an x64 Developer Command Prompt with Visual Studio 2022 C++ workload and CMake installed:

```bat
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
py tools\check_source.py
```

The first configure fetches JUCE 8.0.4 and therefore requires network access. For an existing JUCE checkout:

```bat
cmake -S . -B build -A x64 -DMINIDAW_JUCE_SOURCE_DIR=C:\JUCE
```

Static source checks are not a substitute for a native Windows compile, audio-device test, or Tank-G hardware test.
