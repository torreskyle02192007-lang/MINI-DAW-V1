# Android port status

This repository currently contains the Windows desktop JUCE application. It is **not yet an Android APK** and should not be described as Android-compatible at this milestone.

The desktop shell uses `juce::DocumentWindow`, native desktop menus, desktop file choosers, floating plugin editor windows, and Windows VST3 scanning. Those are not a drop-in Android UI. Android also cannot load Windows VST3 binaries; any Android instrument/effect support must use Android-compatible plugin formats or MiniDAW's built-in DSP.

## Required Android port work

1. Create a JUCE Android app/exporter project using the same pinned JUCE 8.0.4 revision and Android Gradle Plugin/NDK versions supported by that JUCE release.
2. Keep `SequencerModel`, `Voices`, `Effects`, `SampleBank`, and the platform-neutral audio engine as shared code.
3. Replace the desktop `MainWindow`/`DocumentWindow` shell with a touch-first single-window UI. Convert floating windows into tabs, sheets, or dockable panels.
4. Replace desktop file chooser flows with Android Storage Access Framework document picking and persist URI permissions for audio assets.
5. Request microphone/audio permissions at runtime and validate low-latency output/input on real Android devices.
6. Disable Windows VST3 scanning and expose only built-in instruments/effects until a separately licensed and implemented Android plugin host exists.
7. Add Android CI using a pinned JDK, SDK, NDK and Gradle toolchain; build and install-test on an emulator/device before claiming support.

## Shared-code boundary

The audio model and DSP are candidates for reuse, but the current desktop application target and UI are not an Android build. Keep Android-specific source and Gradle files isolated rather than adding untested platform conditionals to the Windows app.


## Tank-G USB MIDI follow-up

The Windows milestone uses JUCE's desktop MIDI input callback and MIDI message collector. For Android, implement USB host MIDI through Android's USB/MIDI APIs (with USB permission/device attach handling), then feed the same platform-neutral MIDI event path used by the audio engine. Do not assume the UltraRig Android companion app's Bluetooth control connection is the same as USB MIDI. Test with a Tank-G running UltraRig alpha 14.1 on real Android hardware and verify note, CC, momentary CC release, disconnect/reconnect, and device permission flows.
