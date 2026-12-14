# MiniDAW Ultimate V3.0.8 — Advanced Editing & Recovery

## Added in this source update

- Expandable arrangement model: user-created tracks and non-destructive pattern/audio clip records.
- Clip operations: create, split at beat, resize, move, delete; source offset is retained when splitting.
- Variable snap grid state (quarter, eighth and sixteenth note grid presets).
- Piano Roll range expanded to MIDI 0–127. Keyboard shortcuts `[` / `]` reduce/increase snap density.
- Chord interval library includes major, minor, diminished, augmented, sus2, sus4, major 7, minor 7 and diminished 7. Piano Roll shortcuts: `C` major, `M` minor, `D` diminished, `A` augmented; `1`–`9` apply saved chord-library entries.
- Mixer bus records with output assignment, gain, sidechain source and amount metadata.
- Undo/redo snapshot history (up to 256 operations) for advanced arrangement/bus/grid/chord state.
- Rolling recovery snapshot every 15 seconds to `%APPDATA%/MiniDAW/autosave-recovery.mdaw`; File → Recover autosave loads the latest snapshot.
- Advanced Workflow window: View → Advanced Arrangement / Mixer / History.

## Important scope and compatibility notes

The legacy 4-lane/64-bar playlist remains the playback source for this version. The new expandable arrangement/clip model is stored in the project file and its editing operations are functional in the Advanced Workflow state, but it is not yet connected to the real-time audio scheduler. Audio clip splitting is non-destructive metadata editing; it does not create new decoded audio buffers.

Mixer bus and sidechain settings are saved as routing metadata. The current audio graph still renders the existing insert/master topology; true bus summing and detector-driven sidechain gain reduction require a subsequent DSP graph implementation.

Undo/redo currently covers operations made in the new Advanced Workflow state, not every legacy control, plugin parameter, or audio-engine event. Autosave captures the project model at 15-second intervals; external audio/sample files remain referenced by their existing paths. Recovery is user-invoked from File → Recover autosave.

Existing `.mdaw` files remain readable. The AdvancedWorkflow XML node is optional and older projects load with default advanced state. The existing Tank-G / UltraRig USB MIDI path and MIDI capture queue were not changed.

## Windows build

Install Visual Studio 2022 (Desktop development with C++), CMake, and Git. From the x64 Native Tools Command Prompt:

```bat
cd MiniDAW
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
py tools\\check_source.py
```

JUCE 8.0.4 is fetched by CMake. For an offline/local checkout:

```bat
cmake -S . -B build -A x64 -DMINIDAW_JUCE_SOURCE_DIR=C:\\path\\to\\JUCE
```

## Manual test checklist

1. Open an older `.mdaw` project and save a copy.
2. Open View → Advanced Arrangement / Mixer / History.
3. Add several tracks and clips; split a clip; resize it; use Undo and Redo.
4. Add a mixer bus and enable sidechain metadata.
5. Change the Piano Roll snap with `[` and `]`; test chord shortcuts on a selected note.
6. Leave the app open for at least 15 seconds; verify `%APPDATA%/MiniDAW/autosave-recovery.mdaw` exists.
7. Restart and use File → Recover autosave.
8. Connect Tank-G USB MIDI and verify the existing MIDI Studio note/CC capture path.

Native Windows compilation and physical hardware validation must be performed on a Windows machine; they were not available in this build environment.
