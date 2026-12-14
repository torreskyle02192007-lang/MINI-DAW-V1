# MiniDAW Ultimate 0.9.0 — VST3 persistence increment

## Included

- VST3 effect hosting now allocates one effect slot for every mixer insert, including the Master insert (12 total), matching the 12-insert mixer model.
- Project snapshots and `.mdaw` saves now store the complete opaque VST3 processor state blob in Base64 alongside the existing generic parameter values.
- Loading prefers the complete state blob. Older projects without a `StateData` element continue to restore normalized parameter values through the legacy fallback.
- The same `appendParameterState` / `restoreParameterState` path is used by project save/load and the existing full-project undo snapshots, so plug-in state participates in both workflows.

## Compatibility and boundaries

- Existing `.mdaw` projects remain readable; no project version bump or migration is required because the new XML child is optional.
- The matching plug-in must already be loaded in the same slot before its state can be restored. MiniDAW does not automatically install or load third-party plug-ins.
- Plug-in state blobs are vendor-defined. A plug-in may reject state from a different version or machine, and some plug-ins may not serialize external sample/library references.
- This does not add plug-in crash isolation, automatic plug-in latency compensation, or offline full-song rendering.

## Validation

Run `py tools/check_source.py` from the project root. Build and runtime validation still require Windows 10/11, Visual Studio 2022, CMake, JUCE 8.0.4 and installed test VST3 plug-ins.
