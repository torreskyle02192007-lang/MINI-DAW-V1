# MiniDAW Ultimate upgrade notes

## New in this source milestone

- Added a stereo reverb insert effect with room-size, damping and wet/dry mix controls. Reverb processing is prepared before playback and runs in the existing fixed-size audio callback buffers.

- Added a dynamics compressor insert effect with threshold and ratio controls.
- Added stereo width processing with mono-compatible mid/side control.
- Added a bit crusher with bit-depth and sample-hold/rate-reduction controls.
- Added export-format selection for recorded takes using JUCE's registered basic audio formats (WAV, AIFF, FLAC and Ogg Vorbis where the format writer is available).
- Preserved the existing project XML effect-slot representation; the new effects use the existing type/parameter/mix fields and old projects continue to load.
- Added an Android port status and implementation plan. The Android app is not yet implemented; see `Android/README.md`.

## Important remaining limitations

- Full-song offline rendering and stem export are not implemented in this milestone.
- The current recording workflow is still one mono input take, not a multi-input multitrack recorder.
- The pattern/playlist model remains fixed-size (16 patterns, four lanes, 64 bars) and the four source channels remain Kick, Snare, Hi-Hat and Bass.
- VST3 hosting remains a minimal in-process host without crash isolation, comprehensive bus negotiation, automatic latency compensation, or persisted plug-in state.
- The Android application shell, Android-specific storage/audio permissions, touch UI, APK packaging and Android CI remain future work.
