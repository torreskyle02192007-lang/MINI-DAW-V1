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
    "V3 expanded mixer": ("Source/SequencerModel.h", "kNumInserts     = 33"),
    "eight effect slots": ("Source/SequencerModel.h", "kSlotsPerInsert = 8"),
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
    "1.5.0 build version": ("CMakeLists.txt", "VERSION 1.5.0"),
    "playlist multi-bar copy and paste": ("Source/UI/PlaylistView.h", "sectionClipboard.push_back"),
    "playlist duplicate section": ("Source/UI/PlaylistView.h", "const int dest = juce::jmin (kPlaylistBars - length, hi + 1)"),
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
    "1.5.0 build version": ("CMakeLists.txt", "VERSION 1.5.0"),
    "project advanced state persistence": ("Source/ProjectIO.h", "AdvancedWorkflow"),
    "full MIDI pitch range": ("Source/SequencerModel.h", "kBassHigh       = 127"),
    "mixer effect chain copy": ("Source/UI/MixerPanel.h", "copyChain.onClick"),
    "mixer effect chain paste": ("Source/UI/MixerPanel.h", "pasteChain.onClick"),
    "automation lane reset": ("Source/UI/StudioTools.h", "Reset lane"),
    "automation linear ramp": ("Source/UI/StudioTools.h", "Linear ramp"),
    "advanced automation editor UI": ("Source/UI/AutomationStudio.h", "class AutomationStudio final"),
    "automation lane point editing": ("Source/UI/AutomationStudio.h", "void move"),
    "automation lane clipboard": ("Source/UI/AutomationStudio.h", "Copy clip"),
    "advanced automation menu integration": ("Source/MainComponent.h", "cmdAdvancedAutomation"),
    "sample accurate automation interpolation": ("Source/AudioEngine.cpp", "automationPhaseForSample[i]"),
    "synth pad preset": ("Source/UI/StudioTools.h", "Pad preset"),
    "synth pluck preset": ("Source/UI/StudioTools.h", "Pluck preset"),
    "synth organ preset": ("Source/UI/StudioTools.h", "Organ preset"),
    "plugin preset serialization": ("Source/PluginHost.h", "bool savePreset"),
    "plugin preset restore": ("Source/PluginHost.h", "bool loadPreset"),
    "VST3 drag and drop": ("Source/UI/StudioTools.h", "FileDragAndDropTarget"),
    "searchable sound library": ("Source/UI/StudioTools.h", "class SampleBrowserComponent"),
    "rotating automatic backups": ("Source/MainComponent.h", "writeRotatingBackup()"),
    "built-in project templates": ("Source/MainComponent.h", "newProjectTemplate (int type)"),
    "custom shortcut editor": ("Source/MainComponent.h", "showShortcutEditor()"),
    "MIDI learn UI": ("Source/UI/MidiStudio.h", "Bind MIDI CC"),
    "MIDI learn project persistence": ("Source/ProAudioFeatures.h", "juce::XmlElement toXml() const"),
}

for label, (relative, needle) in REQUIRED.items():
    content = (ROOT / relative).read_text(encoding="utf-8")
    if needle not in content:
        raise SystemExit(f"FAIL: {label}")
    print(f"PASS: {label}")

# 0.8.2 graphical editor and compressor workflow
adv = (ROOT / 'Source/AdvancedWorkflow.h').read_text() + (ROOT / 'Source/UI/ArrangementCanvas.h').read_text()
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

# 0.9.0 plug-in persistence and complete mixer insert coverage
plugin_host = (ROOT / 'Source/PluginHost.h').read_text(encoding='utf-8')
assert 'numEffectSlots = kNumInserts' in plugin_host
print('PASS: VST3 effect slot for every mixer insert')
assert 'getStateInformation' in plugin_host and 'StateData' in plugin_host
assert 'setStateInformation' in plugin_host and 'fromBase64Encoding' in plugin_host
print('PASS: opaque VST3 state save and restore with legacy parameter fallback')

# Pro Audio Phase 1 source integration
pro = (ROOT / 'Source/ProAudioFeatures.h').read_text(encoding='utf-8')
engine_h = (ROOT / 'Source/AudioEngine.h').read_text(encoding='utf-8')
main = (ROOT / 'Source/MainComponent.h').read_text(encoding='utf-8')
recorder = (ROOT / 'Source/UI/RecordPanel.h').read_text(encoding='utf-8')
assert 'renderSongToFile' in engine_h and 'cmdRenderAudio' in main
print('PASS: full-song offline render command')
assert 'MultiTrackTakeRecorder' in engine_h and 'multiTrack.capture' in engine
assert 'saveMultiTrackTake' in recorder and 'multiArmBtn' in recorder
print('PASS: multichannel recorder UI and engine capture')
assert 'PluginParameterAutomation' in (ROOT / 'Source/SequencerModel.h').read_text(encoding='utf-8')
assert 'setParameterValue' in (ROOT / 'Source/PluginHost.h').read_text(encoding='utf-8')
print('PASS: persisted VST parameter step automation engine')
assert 'MidiLearnMap' in pro and 'handleCC' in engine
print('PASS: MIDI CC mapping foundation')
assert 'varispeedStretch' in pro and 'normalize' in pro and 'reverse' in pro
print('PASS: waveform destructive operation helpers and varispeed stretch')
assert 'truePeakGuard.process' in engine and 'getLatencySamples' in engine
print('PASS: inter-sample peak guard and plugin latency compensation')
assert 'Out-of-process plugin crash isolation is not implemented' in (ROOT / 'docs/PRO_AUDIO_PHASE_1.md').read_text(encoding='utf-8')
print('PASS: plugin crash isolation limitation documented')

# V1.0.0 additional real-time insert effects (legacy project format remains unchanged)
fx = (ROOT / 'Source/Effects.h').read_text(encoding='utf-8')
model = (ROOT / 'Source/SequencerModel.h').read_text(encoding='utf-8')
for label, needle in [
    ('noise gate DSP', 'else if (type == kFxNoiseGate)'),
    ('chorus DSP', 'else if (type == kFxChorus || type == kFxFlanger)'),
    ('smooth gate envelope', 'gateEnvelopeL'),
    ('modulated stereo delay', 'lfoPhase'),
]:
    if needle not in fx: raise SystemExit(f'FAIL: {label}')
    print(f'PASS: {label}')
for label, needle in [
    ('noise gate effect selection', 'kFxNoiseGate'),
    ('chorus effect selection', 'kFxChorus'),
    ('flanger effect selection', 'kFxFlanger'),
]:
    if needle not in model: raise SystemExit(f'FAIL: {label}')
    print(f'PASS: {label}')

ui = (ROOT / 'Source/UI/MixerPanel.h').read_text(encoding='utf-8')
for label, needle in [('noise gate mixer controls', 'case kFxNoiseGate:'), ('chorus mixer controls', 'case kFxChorus:'), ('flanger mixer controls', 'case kFxFlanger:')]:
    if needle not in ui: raise SystemExit(f'FAIL: {label}')
    print(f'PASS: {label}')

main = (ROOT / 'Source/MainComponent.h').read_text(encoding='utf-8')
assert 'MiniDAW Ultimate V5 1.4.0' in main
print('PASS: V5 application identity')


# V1.2.0 expanded MIDI piano roll and long-form pattern support
model = (ROOT / 'Source/SequencerModel.h').read_text(encoding='utf-8')
piano = (ROOT / 'Source/UI/PianoRoll.h').read_text(encoding='utf-8')
project_io = (ROOT / 'Source/ProjectIO.h').read_text(encoding='utf-8')
audio = (ROOT / 'Source/AudioEngine.cpp').read_text(encoding='utf-8')
for label, condition in [
    ('long-form MIDI step capacity', 'kMaxPatternSteps = 65536' in model),
    ('expanded polyphonic note pool', 'kMaxPolyNotes = 2048' in model),
    ('per-pattern length persistence', 'lengthSteps' in project_io),
    ('per-note modulation persistence', 'modulation' in project_io),
    ('scrollable 64-step piano-roll viewport', 'visibleSteps = 64' in piano and 'mouseWheelMove' in piano),
    ('full MIDI octave range', 'kBassHigh       = 127' in model and 'kBassLow        = 0' in model),
    ('piano-roll quantization command', "code == 'Q'" in piano),
    ('piano-roll arpeggiator command', "code == 'R'" in piano),
    ('velocity and modulation lanes', 'modulationLane' in piano and 'velocity' in piano),
    ('pattern-length-aware playback loop', 'lengthSteps.load()' in audio),
    ('long-form MIDI export', 'kMaxPatternSteps' in project_io),
]:
    if not condition: raise SystemExit(f'FAIL: {label}')
    print(f'PASS: {label}')
