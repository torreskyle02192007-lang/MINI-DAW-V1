# MiniDAW Ultimate V5 1.4.0 — Advanced Workflow Features

## Implemented in this source update

- Full-project snapshot undo/redo includes project state, plugin state blobs, external asset references and MIDI Learn mappings. The history is bounded and snapshot-based.
- Fifteen-second recovery snapshots, unclean-shutdown detection, startup recovery prompt, and five-minute rotating backups retaining five files.
- Built-in Beat sketch, Song arrangement and Ambient templates.
- VST3 bundle/folder drag-and-drop scanning from the plugin rack, plus save/load of per-plugin `.mdpreset` state for a matching already-loaded plugin.
- Searchable sound library over Music, Documents/Samples and Downloads; double-click loads into a free sampler slot.
- MIDI CC Learn controls for channel, CC number, target type and target index; the first binding is persisted in project/recovery snapshots.
- Editable Undo, Redo and Save keyboard shortcuts.
- Detachable Rack, Playlist, Mixer and Recorder; other specialist editors continue to open in independent windows.

## Limits and verification

- Undo is snapshot-based, not a per-gesture command journal. Some edits can be grouped by the history polling interval.
- Built-in templates are starter states, not user-authored template file management.
- Dragging a VST3 path scans it into the plugin list; users still select a plugin and press Load.
- Sound library indexing is limited to the three documented folders and supported audio extensions.
- The current MIDI Learn UI creates one active mapping slot; the underlying fixed-size map supports more slots, but a multi-binding editor is not included.
- Detachable windows are supported for the four primary dockable panels; arbitrary docking layouts and multi-monitor workspace persistence are not included.
- Source regression checks are not a substitute for a Windows/MSVC build. No native compile or runtime validation was available in this environment.
