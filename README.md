> **Build for Windows from a phone:** see [`docs/WINDOWS_AND_TERMUX.md`](docs/WINDOWS_AND_TERMUX.md).
> Push with Termux, GitHub Actions compiles `MiniDAW.exe`, and the newest build is published under
> **Releases → MiniDAW (latest build)**.

# MiniDAW Ultimate — Windows source project (Android port planned)

MiniDAW is a C++17 / JUCE desktop DAW prototype. This development milestone extends the supplied project while preserving the original channel rack, step sequencer, playlist, mixer, audio recording panel, and project workflow.

## Engine integration in 0.8.2

The Advanced Arrangement model now feeds the real-time scheduler through an atomic runtime snapshot. MIDI pattern clips and audio clips play in SONG mode with arrangement timing, clip length and source offsets; split audio clips continue from the corresponding source position. Track vectors grow dynamically; the real-time snapshot currently supports up to 1,024 tracks and 1,024 clips. Audio source files continue to use the existing eight-slot decoded Audio Clip Rack.

Mixer buses can route an insert into another insert, and sidechain ducking uses a source-insert envelope follower to attenuate the destination insert. Full-project snapshot Undo/Redo (`Ctrl+Z` / `Ctrl+Y`) includes project data and parameter values for VST3 instances that remain loaded in their slots. Recovery snapshots are written every 15 seconds; an interrupted-session marker triggers a recovery prompt on next launch.

See `docs/ENGINE_INTEGRATION_0.8.2.md` for the exact implementation boundaries, Windows build instructions and limitations. This is still a development milestone: native Windows compilation and Tank-G hardware testing must be completed before production use.

## Implemented in this milestone

The 0.5.0 update adds a Windows-first Tank-G / USB MIDI Studio. Open **View → Tank-G / USB MIDI Studio** to enable a MIDI input, record notes into a selected pattern, or capture CC values into an existing automation lane. See `docs/ULTIMATE_UPGRADE.md` for setup and test instructions.

This source milestone adds four mixer processors (compressor, stereo width, bit crusher and stereo reverb) and multi-format export for recorded mono takes (WAV/AIFF/FLAC/Ogg Vorbis where supported by the JUCE writer). See `docs/UPGRADE_NOTES.md` for the exact scope.

- **VST3 hosting:** scans standard Windows VST3 folders; loads an instrument plug-in (zero audio inputs) on the Bass channel, or one VST3 audio effect on a selected mixer insert; routes pattern/piano-roll MIDI to the instrument; opens the plug-in's own editor. The host has one VST3 effect slot per insert plus one instrument slot.
- **Polyphonic piano roll:** up to 128 note events per pattern, overlapping notes/chords across a five-octave visible range, per-note length and velocity, and move/resize/delete editing. A dedicated velocity lane edits note dynamics. Legacy bass-note patterns migrate to polyphonic notes.
- **Built-in poly synth:** 32 internal voices, sine/saw/square/triangle oscillators, ADSR envelope, low-pass tone control, and per-note velocity. VST3 instruments may be layered with the built-in synth.
- **Key-mapped sampler:** eight one-shot sample slots (up to one minute each), MIDI root-note assignment, pitch transposition, velocity response, and 32 playback voices. A note triggers the nearest loaded root-note sample.
- **Automation editor:** eight editable 16-step automation lanes, per-lane enable, and instrument-track targeting. Values modulate the selected channel during sequencer playback.
- **Mixer routing:** 12 inserts including Master; per-track primary insert assignment, secondary send destination/level, built-in low/high-pass filters, delay, drive, peaking EQ, and one VST3 effect per insert.
- **Multitrack audio clips:** eight audio clip slots (up to two minutes each) with arrangement start bar, non-destructive trim start/end, pan, gain, and mixer destination. Files are decoded off the audio thread and streamed from memory during playback.
- **Master processing:** threshold/ratio compressor, saturation, and output ceiling control after the Master insert effects. This is a basic mastering chain, not a look-ahead brickwall limiter or full mastering suite.
- **MIDI and project export:** imports live MIDI from enabled MIDI input devices (USB controllers such as a Tank-G running UltraRig, where Windows exposes its USB MIDI endpoint), forwards note/CC/program messages to the hosted instrument, and exports Standard MIDI files. Project save/load stores polyphonic notes, automation, send routing, synth patch values, mastering controls, and audio/sample file references.
- **Expanded session size:** 32 patterns, 64 legacy playlist bars, and tempo range of 30–300 BPM.
- **Windows CI:** GitHub Actions workflow builds a Release x64 Windows application and uploads the executable as an artifact.

## Build on Windows

Requirements:
- Visual Studio 2022 with the Desktop development with C++ workload
- CMake 3.22 or newer
- Internet access for the first configure, because CMake FetchContent downloads JUCE 8.0.4

From a Developer PowerShell in the `MiniDAW` folder:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

The executable is produced under the build tree (typically `build/MiniDAW_artefacts/Release/Mini DAW.exe`). The GitHub Actions workflow also uploads the executable as a build artifact.

## USB MIDI controllers (Windows)

1. Connect the Tank-G directly to the PC with a USB data cable.
2. Open **Options → Audio / MIDI settings...** and enable the Tank-G in the MIDI inputs list.
3. Load a VST3 instrument in the Plugin Manager. Incoming MIDI note, CC, program-change and other messages are forwarded to that instrument.

With UltraRig alpha 14.1, the Tank-G supports MIDI over USB for DAW preset/scene control, and its footswitch MIDI CC actions can be momentary. MiniDAW receives this as standard MIDI; it does not need to install, modify, or bundle UltraRig firmware. The pedal may also expose **UltraRig Audio** as a separate USB audio endpoint; that is audio, not the MIDI input.

This first Windows implementation listens to all enabled MIDI inputs. Per-device/channel routing, MIDI learn, CC-to-MiniDAW-parameter mapping, direct transport bindings, and a dedicated Tank-G profile are not implemented yet. Android USB MIDI is a later porting milestone.

## VST3 setup

Install 64-bit VST3 plug-ins in the standard Windows VST3 folder:

`C:\Program Files\Common Files\VST3`

Open **View → VST3 Plugin Manager**, choose **Scan VST3 folders**, select a plug-in, and load it. Audio effects are inserted into the selected mixer insert. Instrument plug-ins with no audio input bus are automatically hosted on the Bass channel and receive MIDI from the pattern sequencer/piano roll. Some plug-ins may require a compatible bus layout and may not work with this minimal host implementation.

## New workspaces

- **View → Piano roll (polyphonic MIDI)**
- **View → VST3 Plugin Manager**
- **View → Automation & Mastering**
- **View → Multitrack Audio Clips**
- **View → Sampler Rack**
- **View → Built-in Synth Patch**

## Android platform status

The delivered application is currently a Windows desktop JUCE app. Android compatibility is **not implemented yet**: the desktop window/menu/file-picker UI and Windows VST3 support require a dedicated Android shell, Storage Access Framework integration, runtime permissions, touch-first layouts and Android-specific audio validation. The shared DSP/model code can be reused, but no APK or Android build is included. See `Android/README.md` for the port plan.

## Important limitations

This is a functional development foundation, not FL Studio feature parity. The piano roll and automation editor remain 16-step pattern-based rather than full-length, arbitrary-time timeline editors. The built-in synth is a lightweight basic oscillator synth, and the sampler is an eight-slot one-shot sample instrument rather than a full multisample zone editor. Audio clips support placement, trim, pan, gain, and routing, but not waveform drawing, advanced time-stretch, pitch correction, spectral editing, or full-song offline audio rendering. Recording remains the original single mono take workflow.

VST3 plug-in state/presets are not yet serialized into project files; re-scan and reload plug-ins after reopening a project. There is one VST3 effect slot per mixer insert, one instrument slot, no plug-in sandbox/crash isolation, and no automatic plug-in latency compensation. The current master limiter is an output ceiling with compression/saturation rather than a look-ahead brickwall limiter. MIDI input is currently global (all enabled MIDI inputs) rather than per-device/per-channel mapped; MIDI learn, CC-to-parameter assignment, and dedicated Tank-G control profiles are not yet implemented.

The audio callback uses non-blocking try-locks around plug-ins and sample/clip replacement to avoid waiting on the UI or file loader. A busy slot may briefly bypass or skip a sample trigger for one audio block. Audio and sampler source files remain external references in the project file; keep those files at their saved paths to restore them on load.

## Licensing

JUCE is fetched from its upstream repository under JUCE licensing terms. Check JUCE and each third-party VST3 plug-in's licence before redistributing builds. ASIO support remains optional and requires a separately obtained ASIO SDK with its own licence terms.

## V3 development milestone

See [`docs/V3_RELEASE_NOTES.md`](docs/V3_RELEASE_NOTES.md) for the V3 implementation scope, expanded pattern/mixer/automation capacity, validation instructions, and the remaining phases. Windows remains the first build target; Android is not yet implemented as an installable app.


For the 0.5.0 Tank-G MIDI Studio build and hardware test procedure, see [`docs/ULTIMATE_UPGRADE.md`](docs/ULTIMATE_UPGRADE.md).

## Modular workstation layout (0.6.1 arrangement stage)

The View menu now includes **Detach Channel Rack**, **Detach Playlist**, **Detach Mixer**, and **Detach Recorder**. Each panel opens in a native, resizable desktop window; close its title-bar close button to dock it back into the main workspace. Use **Dock all workspace panels** to restore the default arrangement. These are non-owning hosts: the original panel instances and their model/engine references are retained, so detaching does not create duplicate audio engines or replace project state.

The Playlist now supports zoom from 1x to 8x, horizontal navigation, pointer-anchored Ctrl+wheel zoom, Shift+wheel scrolling, middle-button drag panning, and a visible playback cursor/overview indicator. The dark workstation palette uses charcoal surfaces, muted text, border tones and an orange focus colour. Existing piano roll, VST3, sampler, synth, audio clip, recording, automation and Tank-G / USB MIDI Studio windows remain available from View.

## Windows build and test (Windows 10/11)

1. Install **Visual Studio 2022** with *Desktop development with C++*, a Windows 10/11 SDK, **CMake**, and **Git**.
2. Open **x64 Native Tools Command Prompt for VS 2022** and extract this source ZIP to a writable folder.
3. Configure and build (JUCE 8.0.4 is fetched by CMake if no local JUCE checkout is supplied):

   ```bat
   cd MiniDAW
   cmake -S . -B build -A x64
   cmake --build build --config Release --parallel
   ```

   If the machine is offline, clone JUCE 8.0.4 separately and configure with `-DMINIDAW_JUCE_SOURCE_DIR=C:\path\to\JUCE`.
4. Launch `build\MiniDAW_artefacts\Release\Mini DAW.exe` (the exact generated artefact path can vary slightly by generator).
5. Smoke-test: create a project, add steps and notes, play/stop, open the piano roll, mixer, sampler, synth, audio clips, plugin manager, automation/mastering, and Tank-G MIDI Studio. Save, close, reopen the `.mdaw` project and verify the pattern, playlist, mixer and automation data remain intact.
6. Test modular layout: detach each of the four workspace panels, resize and move each window, close it to dock, repeat, then use **Dock all workspace panels**. Verify no panel disappears and audio playback continues while windows are moved.
7. Connect Tank-G over USB. In **Options → Audio / MIDI settings**, enable its MIDI input if it is not already enabled. In **View → Tank-G / USB MIDI Studio**, verify incoming notes, note-off/velocity and CC activity, MIDI Learn, mapping and capture. USB MIDI support depends on the Tank-G presenting a standard USB MIDI endpoint and must be confirmed on the actual device; USB audio is a separate device path.
8. Run the source-scope checks from the project root:

   ```bat
   py tools\check_source.py
   ```

### Validation status

The package includes source-level checks and a Windows CI workflow. This environment cannot run a Windows compiler or connect to a physical Tank-G, so this delivery is **not represented as a compiled or hardware-verified release**. Complete the Windows build and hardware checks above before using it for production sessions.

## Staged implementation roadmap

- **Stage 1 — Workspace foundation (included here):** dark palette, resizable/detachable core workspace panels, re-docking and a preserved single shared model/audio engine.
- **Stage 2 — Arrangement workflow (partially implemented):** Playlist zoom, horizontal navigation, pointer-anchored zoom, panning, visible playback cursor and arrangement overview. Clip split/duplicate, snap-grid editing and expanded audio/pattern lanes remain planned.
- **Stage 3 — MIDI composition:** expanded piano-roll editing, note tools, scale/chord helpers, velocity and CC lanes, improved MIDI import/export.
- **Stage 4 — Mixing and sound design:** richer mixer routing, sends/buses, metering and expanded built-in instrument/effect controls.
- **Stage 5 — Performance and reliability:** Tank-G hardware test matrix, MIDI mapping persistence, automation recording, recovery/autosave and regression coverage.
- **Later — Android:** separate platform/UI and audio-device adaptation after the Windows desktop workflow is stable. Android is not part of this Windows source upgrade.

The staged plan is intentionally incremental. This update changes only Playlist presentation/navigation and build metadata; existing `.mdaw` project serialization, audio/MIDI engine paths, pattern counts and Tank-G USB MIDI capture remain unchanged. No project schema migration is introduced.


### V3.0.7 workflow shortcuts

- Playlist: select a cell; Ctrl+C copies, Ctrl+V pastes, D duplicates to the next bar, Delete/Backspace clears.
- Piano Roll: press S for C-major scale highlighting; select a note and press C to add a major triad.
- Mixer: use Copy FX / Paste FX to transfer the six-slot chain between selected inserts.
- Automation: use Reset lane or Linear ramp above the automation editor.
- Synth Patch: use Pad, Pluck or Organ presets, then fine-tune the existing envelope and filter controls.

This increment preserves the existing project schema and USB MIDI callback path. It does not yet provide full undo/redo, autosave/recovery, unlimited playlist tracks, clip split/resize, or arbitrary plugin-parameter automation.


## V3.0.8 advanced editor and recovery
See `docs/ADVANCED_EDITOR_0.8.0.md` for expandable arrangement/clip editing, full MIDI pitch range, chord tools, mixer bus/sidechain metadata, scoped undo/redo, autosave/recovery, compatibility notes and Windows test steps.


## 0.9.0 plug-in persistence increment

The 0.9.0 source increment expands VST3 effect hosting to all 12 mixer inserts (including Master) and persists each loaded plug-in's complete opaque state blob in `.mdaw` project data and undo snapshots. Legacy projects retain parameter-only restore compatibility. See `docs/V0_9_0_PLUGIN_STATE.md`. This is a targeted reliability increment, not a claim of full FL Studio parity; full-song offline rendering, arbitrary plugin automation, advanced time-stretch, plug-in sandboxing and hardware validation remain separate work.


## MiniDAW 1.0.0 upgrade

See [docs/V1_0_0_UPGRADE.md](docs/V1_0_0_UPGRADE.md) for the implemented noise gate, chorus and flanger insert effects, compatibility notes and validation scope.


## MiniDAW 1.1.0 — Advanced automation editor

- Added a dedicated Advanced Automation Editor from **View → Advanced Automation Editor**.
- Eight selectable automation lanes can be assigned to Kick, Snare, Hi-Hat, or Bass track gain and enabled independently.
- Edit the 16 control points by dragging or drawing; right-click a point to reset it to 100%.
- Added flat, zero, ramp up/down, invert, smooth, and lane copy/paste operations.
- Track-gain automation is now interpolated sample-by-sample between adjacent points for smooth transitions.
- The editor writes the existing 16-value automation lane and leaves the `.mdaw` project schema unchanged; old projects retain their existing automation values.

This is a track-gain automation editor, not yet a universal automation system for every mixer/plugin parameter.


## MiniDAW 1.2.0 — Expanded MIDI piano roll

- Long-form MIDI pattern timelines up to 65,536 sixteenth-note steps (4,096 bars), with a 64-step scrollable editor viewport. This is a large bounded capacity rather than mathematically unbounded storage.
- Polyphonic note pool increased from 128 to 2,048 events per pattern.
- Full MIDI pitch range (0–127), click-to-draw, Shift-drag paint, drag-to-move, edge-resize, selection, and right-click deletion.
- Velocity lane plus a per-note modulation-value lane, with XML persistence. Modulation values are editor data and are not yet routed to arbitrary plugin parameters or MIDI CC playback.
- Keyboard tools: S toggles C-major scale highlighting, C/M/D/A create chord tones, R generates a short arpeggiated note sequence, Q quantizes note starts, V switches the lower lane, and [ / ] change grid division.
- Pattern length and modulation data are stored as additional XML attributes; older `.mdaw` projects continue to load with the original 16-step defaults.
- PAT playback loops over the selected pattern length; MIDI export includes the extended note timeline. Drum step rows remain 16-step loops.

The Windows compiler build still needs confirmation in the JUCE-enabled GitHub Actions environment. Source regression checks are not a substitute for an MSVC build.


## 1.3.0 source update

See `docs/V1_3_0_ARRANGEMENT_MIXER_UPGRADE.md` for the new 32-slot audio clip workflow, fades, pitch/speed/loop controls, playlist section copy/paste, and the implementation limits that remain.


## MiniDAW Ultimate V5 1.4.0 — workflow and library update

- Full-project undo/redo snapshots include sequencer/project XML, advanced arrangement state, VST3 opaque state, external audio/sample references, and MIDI Learn mappings. Global shortcuts are editable from **Options → Customize keyboard shortcuts** (Undo, Redo, Save). History is bounded to 128 project snapshots; it is snapshot-based rather than a semantic command journal.
- Recovery snapshots are written every 15 seconds. Rotating project backups are written every five minutes under the MiniDAW application-data `Backups` folder, retaining the five newest backup files. The unclean-session marker continues to trigger a recovery prompt on next launch.
- Three built-in starter templates are available from **File → New from template**: Beat sketch, Song arrangement, and Ambient.
- The VST3 rack accepts dropped `.vst3` bundles/folders to scan them, then lets you choose the plugin and destination insert. Plugin state presets can be saved to and loaded from `.mdpreset` files for an already-loaded matching plugin.
- **View → Searchable Sound Library** indexes audio files under Music, `Documents/Samples`, and Downloads. Search filters the indexed names; double-click loads the selected audio into the next free sampler slot. Rescan after adding new files.
- MIDI Studio now exposes a MIDI CC Learn binding (channel/omni, CC number, target type and target index). The first binding slot is project-persisted. Existing MIDI capture and CC automation remain available.
- The Channel Rack, Playlist, Mixer and Recorder can be detached; piano roll, plugin rack/editor, automation, sampler, audio clip and MIDI studio windows already use independent windows.

**Validation boundary:** `tools/check_source.py` passes the repository's source-scope checks. This environment does not contain the pinned JUCE checkout or a Windows/MSVC toolchain, so no native compile, runtime interaction, plugin compatibility or crash-recovery integration test was performed. VST3 drag-and-drop scans a plugin location; after scanning, choose the plugin and press Load.


## V1.5.0 — Export foundation

The Professional Export window adds offline full-song and selected-pattern rendering,
44.1/48/96 kHz output, mono/stereo output, WAV bit-depth selection (16/24/32),
and optional peak normalization to a configurable dBFS ceiling. Offline rendering
uses the engine's existing master processing and true-peak guard.

Format support is determined by the JUCE format modules linked into the build.
WAV/AIFF are available through JUCE's basic formats; FLAC requires the matching
JUCE FLAC encoder support in the selected JUCE build. MP3 is not enabled because
this source does not bundle a licensed MP3 encoder.

This release is an export foundation, not the complete requested mastering suite:
mixer stem batch export, LUFS integrated/short-term metering, a dedicated
true-peak readout/limiter control, and a live spectrum analyzer are not implemented
in this version. The built-in master true-peak guard remains part of the signal path.
