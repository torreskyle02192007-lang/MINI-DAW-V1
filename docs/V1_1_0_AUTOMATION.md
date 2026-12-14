# MiniDAW 1.1.0 — Advanced automation editor

## Implemented

The View menu now opens a dedicated Advanced Automation Editor. It exposes all eight existing automation lanes, a target-track selector (Kick, Snare, Hi-Hat, Bass), and an enable toggle per lane. The 16-point envelope can be edited by drawing or dragging points. Right-click resets an individual point to unity. Lane tools provide flat 100%, zero, ramp up, ramp down, invert, smooth, copy, and paste.

The audio engine now linearly interpolates between adjacent automation points at sample rate, including the wrap from step 16 to step 1. This removes the abrupt per-sixteenth-note gain changes from the previous step-held implementation.

## Compatibility

No automation fields were added or removed. The editor edits the existing `Automation` element's 16-value `values` attribute, so the `.mdaw` serialization layout remains unchanged and prior projects load with their existing lane data.

## Scope boundary

This release automates the four instrument track gains. It does not claim universal automation for arbitrary mixer faders, effect parameters, VST3 parameters, or arrangement-time clip envelopes. Existing VST3 parameter step automation remains separate.

## Validation

`tools/check_source.py` checks editor/menu integration, legacy lane storage, and sample-accurate interpolation. The Windows GitHub Actions workflow performs the actual MSVC/CMake compile; a local compiler build must still be run before distribution.
