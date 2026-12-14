# MiniDAW 1.2.0 — Expanded MIDI editor

## Timeline and note capacity
Each pattern can hold up to 65,536 sixteenth-note steps (4,096 bars) and 2,048 simultaneous note records. The editor shows 64 steps at a time; mouse-wheel scrolling moves the viewport in 16-step increments. This is a deliberately bounded real-time allocation, not infinite storage.

## Editing
The piano roll exposes all 128 MIDI pitches. Click an empty cell to create a note; Shift-drag across cells to paint repeated notes. Drag a note to move it and change pitch, drag its right edge to resize it, and right-click/Ctrl-click to delete. The lower lane edits velocity; press V to switch it to per-note modulation values.

## Music tools
S toggles C-major scale highlighting. With a note selected, C/M/D/A add major/minor/diminished/augmented chord tones. R creates a short arpeggiated sequence. Q quantizes note starts to the current grid division. [ and ] adjust grid division.

## Playback and compatibility
PAT mode wraps at the selected pattern's stored length. MIDI export writes extended note events. Legacy drum rows remain 16-step loops. The `.mdaw` XML format gains optional `lengthSteps` and per-note `modulation` attributes; older projects default to 16 steps and zero modulation. The modulation lane is persisted editor data; it is not yet connected to arbitrary VST parameters or MIDI CC playback.

## Validation
`tools/check_source.py` includes regression checks for capacity, persistence, editor tools, playback wrapping, and MIDI export. A JUCE-enabled Windows CI build is still required to validate compilation and runtime behavior.
