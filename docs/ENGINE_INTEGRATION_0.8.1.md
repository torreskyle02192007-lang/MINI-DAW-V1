# MiniDAW 0.8.1 — Engine integration and recovery

This milestone connects the Advanced Workflow arrangement model to the JUCE audio callback and adds project-wide snapshot history, VST parameter snapshots, mixer bus routing/ducking, and startup crash recovery.

## Arrangement playback

- The advanced arrangement has dynamically growing track and clip vectors; it is no longer constrained to the legacy four-lane/64-bar grid.
- The real-time handoff is a fixed, atomic snapshot (up to 1,024 active tracks and 1,024 active clips). Track and clip editor vectors grow dynamically, but the real-time engine capacity is intentionally bounded to protect audio-thread memory and timing. This avoids reading editor `std::vector` objects from the audio thread.
- MIDI pattern clips are scheduled against the song transport, honor their clip start, length and source offset, and loop the referenced 16-step pattern.
- Audio clips reference an already-loaded Audio Clip Rack slot. The audio callback renders the clip only inside its arrangement range, honors source offset/trim, sample-rate conversion, gain, pan and destination insert.
- Splitting a clip creates a right-hand clip with the source offset advanced by the left-hand duration. Resizing changes the non-destructive arrangement duration.
- Track mute/solo is read from the published runtime snapshot. The Advanced Workflow panel includes a track selector for newly created clips.

The audio clip pool remains eight decoded source slots (as in the existing app). Multiple arrangement clips can reference those sources. A clip whose source slot is not loaded is silent. Arrangement editing still happens in the Advanced Arrangement window; the legacy four-lane Playlist remains available.

## Mixer buses and sidechain

- Add Mixer Bus creates a bus record with source/destination insert routing metadata.
- **Route Insert 1 -> 2** enables a real insert-to-insert bus route: audio is summed into the destination insert and removed from the source insert before insert processing.
- **Enable Sidechain on Bus 1** enables a detector-driven ducking envelope. The source insert drives an attack/release envelope follower; its level reduces the destination insert according to the sidechain amount.
- Bus routing and sidechain configuration are atomically published to the audio thread and persisted in the `AdvancedWorkflow` XML extension.

This is a practical insert-bus/ducking implementation, not yet a full patch-bay with arbitrary multi-input buses, external key inputs, look-ahead compression or a full compressor parameter panel.

## Project-wide Undo / Redo

- `Ctrl+Z` and `Ctrl+Y`, plus File menu Undo/Redo, use full project XML snapshots.
- Snapshots include patterns, legacy playlist, arrangement clips/tracks, automation, mixer insert settings, bus routing, synth patch, loaded audio/sample file references, and parameter values for VST3 instances that remain loaded in the same slots.
- History is polled at 10 Hz and stores up to 128 snapshots. Very rapid edits within one polling interval can be coalesced into a single history step.
- Plugin identity/loading and arbitrary plugin binary state are not recreated by this history; parameter values are restored only when the matching plugin is already loaded in that slot.

## Autosave and crash recovery

- A recovery snapshot is written every 15 seconds and on normal shutdown to `%APPDATA%\MiniDAW\autosave-recovery.mdaw`.
- The application writes `%APPDATA%\MiniDAW\session-active.marker` while running.
- A normal shutdown removes the marker. If the next launch finds the marker and a recovery snapshot, it asks whether to recover.
- External media is referenced by path. If a source file has moved or been deleted, it cannot be restored automatically.

## Compatibility

- Existing project root and legacy pattern/playlist fields are unchanged.
- New bus and arrangement data are stored in the optional `AdvancedWorkflow` XML child. Older projects without it continue to load.
- Tank-G / UltraRig MIDI input callback and note/CC capture queue are unchanged.
- Windows is the supported target for this milestone. Android remains a later port.

## Windows build

Install Visual Studio 2022 with **Desktop development with C++**, CMake 3.22+, and Git. In an x64 Native Tools Command Prompt:

```bat
cd MiniDAW
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
py tools\check_source.py
```

JUCE 8.0.4 is fetched by CMake on first configure. For an offline/local JUCE checkout:

```bat
cmake -S . -B build -A x64 -DMINIDAW_JUCE_SOURCE_DIR=C:\JUCE
```

The source checks are static regression checks; they do not replace a native compiler build or hardware/audio validation.
