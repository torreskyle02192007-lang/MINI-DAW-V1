# MiniDAW Ultimate V3.0.6.1 — Arrangement Upgrade

## Implemented in this source update

- Playlist zoom from 1x to 8x.
- Ctrl + mouse wheel zooms around the pointer's bar, keeping the target area in view.
- Shift + mouse wheel scrolls horizontally; ordinary wheel scrolling also navigates the arrangement.
- Middle-mouse drag pans through the 64-bar arrangement.
- A small overview indicator displays the current horizontal viewport.
- The playhead bar is highlighted while SONG mode is running.
- Existing 4-lane / 64-bar arrangement storage is unchanged.

## Existing functionality intentionally retained

No changes were made to `SequencerModel`, `ProjectIO`, `AudioEngine`, `PluginHost`, `MidiStudio`, or the Tank-G MIDI callback/capture path. Existing `.mdaw` files retain the same XML schema. Audio clips and sampler samples continue to be stored as external file references, as before.

## Windows 10/11 build

Install Visual Studio 2022 with Desktop development with C++, Windows SDK, CMake and Git. From an x64 Native Tools Command Prompt:

```bat
cd MiniDAW
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
py tools\\check_source.py
```

For an offline machine, provide a local JUCE 8.0.4 source tree:

```bat
cmake -S . -B build -A x64 -DMINIDAW_JUCE_SOURCE_DIR=C:\\path\\to\\JUCE
```

Run `build\\MiniDAW_artefacts\\Release\\Mini DAW.exe` (the exact artefact path can vary by generator).

## Manual regression test

1. Open a project created by the previous 0.6.0 source and confirm patterns, arrangement, mixer, automation and instrument settings load.
2. Save a copy under a new name, close the application and reopen the copy.
3. In Playlist, use Ctrl+wheel to zoom in/out at an arrangement bar; verify the bar under the pointer remains in view.
4. Use Shift+wheel and middle-button drag to navigate to later bars. Paint and erase pattern blocks at both the start and end of the 64-bar range.
5. Start SONG mode and confirm the highlighted playhead follows playback.
6. Detach and resize Channel Rack, Playlist, Mixer and Recorder; close each floating window to dock it again; test Dock all.
7. Test playback, recording, sampler, VST3 hosting, MIDI note/CC capture and MIDI export.
8. Connect the Tank-G running UltraRig and verify the device appears as a standard USB MIDI input. Confirm note/CC activity in Tank-G / USB MIDI Studio. This must be physically tested on the target Windows machine.

## Validation boundary

The source checks and archive integrity can be run in this environment. A native Windows compiler and the physical Tank-G are not available here, so this package is not claimed to be compiled or hardware-verified. This is a staged upgrade, not full FL Studio feature parity. The remaining stages are documented in `README.md`.
