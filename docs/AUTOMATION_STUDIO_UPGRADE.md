# Automation Studio UI upgrade

This source update improves the existing Advanced Automation editor without changing the
legacy 16-value project representation:

- The 16 automation values are rendered as a smooth cubic Bezier-style envelope.
- Every point remains directly editable by dragging; click-and-drag drawing remains available.
- Right-clicking resets an individual point to 100%.
- Added **Duplicate clip**, which copies the selected lane's values, target track and enabled state
  into the next lane (wrapping at the final lane).
- Existing copy/paste lane controls remain available.
- The automation window supports **F11** fullscreen toggle and **Escape** to leave fullscreen.

## Scope note

The existing audio engine's eight standard automation lanes currently automate track gain.
The project also has eight plugin-parameter automation lanes, applied at the selected insert's
plugin parameter. This UI update does not claim that pan, filter/effect-slot parameters, or every
mixer control are already wired to the standard automation lanes; those require additional
parameter-target metadata, project serialization and real-time engine routing. The Bezier
rendering is an editor presentation improvement; playback interpolation remains the engine's
existing sample-accurate linear interpolation.
