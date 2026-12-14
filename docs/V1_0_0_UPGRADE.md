# MiniDAW 1.0.0 — Windows workstation upgrade

This release preserves the existing JUCE application architecture and the existing project serialization code. No project schema migration was introduced. Existing `.mdaw` files should continue to load through the same `ProjectIO` implementation; validate with representative real projects before distributing a production release.

## Implemented in this source update

- Added a real-time noise-gate insert effect with an envelope follower, attack/release smoothing, threshold control and a soft transition around the threshold.
- Added stereo chorus and flanger insert effects using the already-prepared stereo delay line and a low-frequency oscillator. The audio callback performs no dynamic allocation for these effects.
- Added effect names and safe default parameter values to the mixer effect selector. Existing effect IDs 0–9 are unchanged; new effects are appended to preserve old serialized effect-type values.
- Bumped the CMake/application version to 1.0.0.
- Expanded source regression checks and Windows CI packaging.

## Parameter mapping

| Effect | P1 | P2 | Mix |
|---|---|---|---|
| Noise Gate | Threshold (dB) | Release (ms) | Wet amount |
| Chorus | Rate (Hz) | Depth (ms) | Wet amount |
| Flanger | Rate (Hz) | Feedback (0–0.85) | Wet amount |

The mixer currently uses generic parameter controls, so the numerical values are functional but the labels/ranges are not yet context-sensitive for each effect.

## Not claimed as implemented

This update does not claim pitch-preserving time stretching, multiband mastering, plugin process isolation, unlimited pattern/track capacity, or FL Studio feature parity. The existing varispeed stretch changes pitch. These require separate DSP, UI and validation work.

## Validation

Run `python tools/check_source.py` for source regression checks. The authoritative compiler test is the Windows GitHub Actions workflow. A green source check is not a substitute for a successful MSVC build or listening tests.

## Build helpers

- Windows PowerShell: `./tools/build_windows.ps1` (requires Visual Studio 2022 C++ workload, CMake and Python).
- Termux: install `git`, `python` and GitHub CLI (`pkg install git python gh`), authenticate with `gh auth login`, commit/push the repository branch, then run `bash tools/build_termux.sh`. This dispatches and watches the Windows GitHub Actions workflow; it does not compile a Windows `.exe` inside Android/Termux.
