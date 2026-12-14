# MiniDAW V1.5.0 — Professional Export

## Available in this source update
- Offline full-song rendering and selected-pattern rendering.
- WAV output at 16-bit, 24-bit, or 32-bit.
- 44.1 kHz, 48 kHz, or 96 kHz render rate.
- Mono fold-down or stereo output.
- Optional sample-peak normalization with an adjustable dBFS ceiling.
- Existing master chain and true-peak guard are applied during offline rendering.

## Format notes
- WAV and AIFF are supplied by JUCE basic audio formats.
- FLAC is available only when the JUCE build provides its FLAC format writer.
- MP3 is intentionally reported as unavailable until a properly licensed external encoder is integrated.

## Not included yet
- Batch export of each mixer insert as individual stems.
- LUFS integrated/short-term loudness measurement and display.
- Dedicated true-peak meter display and user-adjustable oversampled limiter settings.
- Real-time spectrum analyzer.

The export path renders the selected content into memory before encoding so peak
normalization can be applied consistently. Very long projects can therefore
require substantial memory. Native compilation and runtime validation require a
JUCE 8.0.4 checkout and a supported platform toolchain.
