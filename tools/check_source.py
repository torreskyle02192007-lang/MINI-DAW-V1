#!/usr/bin/env python3
"""Lightweight source-scope checks; the Windows CI build remains the compiler test."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REQUIRED = {
    "compressor DSP": ("Source/Effects.h", "else if (type == kFxCompressor)"),
    "stereo width DSP": ("Source/Effects.h", "else if (type == kFxStereoWidth)"),
    "bit crusher DSP": ("Source/Effects.h", "else if (type == kFxBitCrusher)"),
    "stereo reverb DSP": ("Source/Effects.h", "else if (type == kFxReverb)"),
    "compressor mixer control": ("Source/UI/MixerPanel.h", "case kFxCompressor:"),
    "stereo width mixer control": ("Source/UI/MixerPanel.h", "case kFxStereoWidth:"),
    "bit crusher mixer control": ("Source/UI/MixerPanel.h", "case kFxBitCrusher:"),
    "reverb mixer control": ("Source/UI/MixerPanel.h", "case kFxReverb:"),
    "format-aware take export": ("Source/AudioEngine.cpp", "findFormatForFileExtension"),
    "optional local JUCE checkout": ("CMakeLists.txt", "MINIDAW_JUCE_SOURCE_DIR"),
    "Android port disclosure": ("Android/README.md", "not yet an Android APK"),
    "V3 expanded pattern bank": ("Source/SequencerModel.h", "kNumPatterns    = 32"),
    "V3 expanded mixer": ("Source/SequencerModel.h", "kNumInserts     = 12"),
    "V3 six effect slots": ("Source/SequencerModel.h", "kSlotsPerInsert = 6"),
    "V3 expanded automation": ("Source/SequencerModel.h", "kAutomationLanes = 8"),
    "V3 release notes": ("docs/V3_RELEASE_NOTES.md", "not a claim of full FL Studio feature parity"),
    "MIDI capture queue": ("Source/AudioEngine.h", "drainCapturedMidiEvents"),
    "MIDI callback capture": ("Source/AudioEngine.cpp", "CapturedMidiEvent::Type::controller"),
    "Tank-G MIDI Studio UI": ("Source/UI/MidiStudio.h", "Tank-G / USB MIDI Studio"),
    "MIDI pattern conversion": ("Source/UI/MidiStudio.h", "pattern.addPolyNote"),
    "CC automation capture": ("Source/UI/MidiStudio.h", "lane.values"),
    "MIDI Studio menu integration": ("Source/MainComponent.h", "cmdMidiStudio"),
    "floating panel host": ("Source/UI/FloatingPanelWindow.h", "setContentNonOwned (&panel, false)"),
    "detachable rack command": ("Source/MainComponent.h", "cmdDetachRack"),
    "detachable playlist command": ("Source/MainComponent.h", "cmdDetachPlaylist"),
    "dock all command": ("Source/MainComponent.h", "dockAllPanels()"),
    "detached panel bounds guard": ("Source/MainComponent.h", "rack.getParentComponent() == this"),
    "playlist zoom support": ("Source/UI/PlaylistView.h", "zoom = juce::jlimit (1.0f, 8.0f"),
    "playlist pointer anchored zoom": ("Source/UI/PlaylistView.h", "const int anchor = barAtX (e.x)"),
    "playlist horizontal navigation": ("Source/UI/PlaylistView.h", "setFirstBar (firstBar - juce::roundToInt"),
    "playlist middle drag pan": ("Source/UI/PlaylistView.h", "e.mods.isMiddleButtonDown()"),
    "playlist playhead indicator": ("Source/UI/PlaylistView.h", "model.currentBar.load()"),
    "arrangement upgrade documentation": ("docs/ARRANGEMENT_UPGRADE_0.6.1.md", "Ctrl + mouse wheel"),
    "0.8.2 build version": ("CMakeLists.txt", "VERSION 0.8.2"),
    "playlist copy and paste": ("Source/UI/PlaylistView.h", "clipboardPattern = model.playlist"),
    "playlist duplicate bar": ("Source/UI/PlaylistView.h", "const int next = juce::jmin"),
    "piano roll scale highlight": ("Source/UI/PianoRoll.h", "scaleHighlight = ! scaleHighlight"),
    "piano roll chord library": ("Source/UI/PianoRoll.h", "model.advanced.chords"),
    "advanced expandable arrangement": ("Source/AdvancedWorkflow.h", "std::vector<ArrangementTrack> tracks"),
    "clip splitting": ("Source/AdvancedWorkflow.h", "bool splitClip"),
    "clip resizing": ("Source/AdvancedWorkflow.h", "bool resizeClip"),
    "mixer bus sidechain metadata": ("Source/AdvancedWorkflow.h", "sidechainAmount"),
    "undo redo history": ("Source/AdvancedWorkflow.h", "bool undo()"),
    "autosave recovery": ("Source/MainComponent.h", "startTimerHz (10)"),
    "crash session marker": ("Source/MainComponent.h", "session-active.marker"),
    "startup recovery prompt": ("Source/MainComponent.h", "Recover previous session?"),
    "full project undo snapshots": ("Source/MainComponent.h", "pollFullProjectHistory()"),
    "plugin parameter undo state": ("Source/PluginHost.h", "appendParameterState"),
    "plugin parameter restore": ("Source/PluginHost.h", "restoreParameterState"),
    "global undo shortcut": ("Source/MainComponent.h", "undoFullProject(); return true;"),
    "global redo shortcut": ("Source/MainComponent.h", "redoFullProject(); return true;"),
    "advanced runtime clip snapshot": ("Source/AdvancedWorkflow.h", "runtimeClipCapacity = 1024"),
    "advanced midi clip scheduler": ("Source/AudioEngine.cpp", "Advanced MIDI clips are scheduled"),
    "advanced audio clip playback": ("Source/AudioEngine.cpp", "mixClipRange"),
    "non-destructive audio clip source offset": ("Source/AudioClipStore.h", "sourceOffsetBeats"),
    "mixer sidechain envelope follower": ("Source/AudioEngine.cpp", "sidechainEnvelope"),
    "mixer bus runtime snapshot": ("Source/AdvancedWorkflow.h", "runtimeBusCount"),
    "mixer bus routing controls": ("Source/AdvancedWorkflow.h", "setBusRoute"),
    "mixer bus audio summing": ("Source/AudioEngine.cpp", "bus routing: move selected insert feeds"),
    "sidechain source routing": ("Source/AudioEngine.cpp", "runtimeBusSource"),
    "advanced playlist clip limit": ("Source/AdvancedWorkflow.h", "runtimeClipCapacity = 1024"),
    "advanced playlist track capacity": ("Source/AdvancedWorkflow.h", "runtimeTrackCapacity = 1024"),
    "advanced track mute solo playback": ("Source/AudioEngine.cpp", "isRuntimeTrackAudible"),
    "0.8.2 build version": ("CMakeLists.txt", "VERSION 0.8.2"),
    "project advanced state persistence": ("Source/ProjectIO.h", "AdvancedWorkflow"),
    "full MIDI pitch range": ("Source/SequencerModel.h", "kBassHigh       = 127"),
    "mixer effect chain copy": ("Source/UI/MixerPanel.h", "copyChain.onClick"),
    "mixer effect chain paste": ("Source/UI/MixerPanel.h", "pasteChain.onClick"),
    "automation lane reset": ("Source/UI/StudioTools.h", "Reset lane"),
    "automation linear ramp": ("Source/UI/StudioTools.h", "Linear ramp"),
    "synth pad preset": ("Source/UI/StudioTools.h", "Pad preset"),
    "synth pluck preset": ("Source/UI/StudioTools.h", "Pluck preset"),
    "synth organ preset": ("Source/UI/StudioTools.h", "Organ preset"),
}

for label, (relative, needle) in REQUIRED.items():
    content = (ROOT / relative).read_text(encoding="utf-8")
    if needle not in content:
        raise SystemExit(f"FAIL: {label}")
    print(f"PASS: {label}")

# 0.8.2 graphical editor and compressor workflow
adv = (ROOT / 'Source/AdvancedWorkflow.h').read_text() + (ROOT / 'Source/AdvancedWorkflowUI.h').read_text()
engine = (ROOT / 'Source/AudioEngine.cpp').read_text()
clipstore = (ROOT / 'Source/AudioClipStore.h').read_text()
print('PASS: graphical arrangement canvas' if 'class GraphicalArrangementCanvas' in adv else 'FAIL: graphical arrangement canvas')
if 'class GraphicalArrangementCanvas' not in adv: raise SystemExit(1)
print('PASS: external audio drag and drop' if 'FileDragAndDropTarget' in adv and 'filesDropped' in adv else 'FAIL: external audio drag and drop')
if 'FileDragAndDropTarget' not in adv or 'filesDropped' not in adv: raise SystemExit(1)
print('PASS: clip drag and resize gestures' if 'mouseDrag' in adv and 'resizeClip' in adv else 'FAIL: clip drag and resize gestures')
if 'mouseDrag' not in adv or 'resizeClip' not in adv: raise SystemExit(1)
print('PASS: waveform rendering from decoded source' if 'getAudioWaveform' in adv and 'getWaveform' in clipstore else 'FAIL: waveform rendering from decoded source')
if 'getAudioWaveform' not in adv or 'getWaveform' not in clipstore: raise SystemExit(1)
print('PASS: editable mixer routing selectors' if 'ComboBox bus,source,destination' in adv else 'FAIL: editable mixer routing selectors')
if 'ComboBox bus,source,destination' not in adv: raise SystemExit(1)
print('PASS: sidechain compressor threshold ratio attack release' if all(x in adv for x in ['threshold','ratio','attack','release','knee']) else 'FAIL: sidechain compressor controls')
if not all(x in adv for x in ['threshold','ratio','attack','release','knee']): raise SystemExit(1)
print('PASS: sidechain compressor DSP threshold and ratio' if 'thresholdDb' in engine and 'compressedDb' in engine else 'FAIL: sidechain compressor DSP')
if 'thresholdDb' not in engine or 'compressedDb' not in engine: raise SystemExit(1)
