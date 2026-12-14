#pragma once
#include "Common.h"
#include "SequencerModel.h"
#include "AudioEngine.h"
#include "ProjectIO.h"
#include "UI/Theme.h"
#include "UI/TransportBar.h"
#include "UI/ChannelRack.h"
#include "UI/PlaylistView.h"
#include "UI/PianoRoll.h"
#include "UI/RecordPanel.h"
#include "UI/MixerPanel.h"
#include "UI/SettingsDialog.h"
#include "UI/StudioTools.h"
#include "UI/MidiStudio.h"
#include "UI/FloatingPanelWindow.h"
#include "AdvancedWorkflowUI.h"

namespace daw
{
class MainComponent : public juce::Component, public juce::MenuBarModel, private juce::Timer
{
public:
    MainComponent()
    {
        addAndMakeVisible (menuBar);
        addAndMakeVisible (transport);
        addAndMakeVisible (rack);
        addAndMakeVisible (playlist);
        addAndMakeVisible (recorder);
        addAndMakeVisible (mixer);
        setSize (1280, 720);
        setWantsKeyboardFocus (true);

        // Ask for 1 input + stereo out; fall back to output-only if the input can't be opened.
        auto err = deviceManager.initialiseWithDefaultDevices (1, 2);
        if (err.isNotEmpty())
            err = deviceManager.initialiseWithDefaultDevices (0, 2);
        if (err.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Audio device", err);

        deviceManager.addAudioCallback (&engine);   // the engine is the device callback (it needs the inputs)
        deviceManager.addMidiInputCallback (juce::String(), &engine); // all enabled MIDI inputs, including Tank-G USB MIDI
        const bool previousSessionWasUnclean = sessionMarkerFile().existsAsFile();
        sessionMarkerFile().replaceWithText ("MiniDAW session active");
        lastHistorySnapshot = captureFullState();
        startTimerHz (10); // history polling at 10 Hz; autosave itself remains every 15 seconds
        if (previousSessionWasUnclean && recoveryFile().existsAsFile())
        {
            juce::Component::SafePointer<MainComponent> safe (this);
            juce::AlertWindow::showOkCancelBox (juce::AlertWindow::WarningIcon,
                "Recover previous session?", "MiniDAW detected an interrupted session. Recover the latest autosave snapshot?",
                "Recover", "Start normally", this,
                juce::ModalCallbackFunction::create ([safe] (int result)
                {
                    if (safe != nullptr && result == 1) safe->recoverAutosave();
                }));
        }
    }

    ~MainComponent() override
    {
        stopTimer();
        writeRecoverySnapshot();
        sessionMarkerFile().deleteFile(); // a clean shutdown must not trigger a crash-recovery prompt
        menuBar.setModel (nullptr);
        deviceManager.removeMidiInputCallback (juce::String(), &engine);
        deviceManager.removeAudioCallback (&engine);   // stop the audio thread before anything else dies
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::background); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.getModifiers().isCtrlDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z'))
        { undoFullProject(); return true; }
        if (key.getModifiers().isCtrlDown() && (key.getKeyCode() == 'Y' || key.getKeyCode() == 'y'))
        { redoFullProject(); return true; }
        return false;
    }

    void resized() override
    {
        auto r = getLocalBounds();
        menuBar.setBounds (r.removeFromTop (24));
        transport.setBounds (r.removeFromTop (52));
        auto mixerArea = r.removeFromBottom (250);
        auto recorderArea = r.removeFromBottom (104);
        if (mixer.getParentComponent() == this) mixer.setBounds (mixerArea);
        if (recorder.getParentComponent() == this) recorder.setBounds (recorderArea);

        auto top = r.reduced (0, 6);
        auto rackArea = top.removeFromLeft (juce::jmin (760, top.getWidth() * 6 / 10));
        if (rack.getParentComponent() == this) rack.setBounds (rackArea);
        if (playlist.getParentComponent() == this) playlist.setBounds (top.reduced (8, 0));
    }

    // ---- menu bar ---------------------------------------------------------------------------
    juce::StringArray getMenuBarNames() override { return { "File", "Patterns", "View", "Options", "Help" }; }

    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override
    {
        juce::PopupMenu m;
        switch (index)
        {
            case 0:
                m.addItem (cmdNew,    "New project");
                m.addItem (cmdOpen,   "Open...");
                m.addSeparator();
                m.addItem (cmdUndo, "Undo");
                m.addItem (cmdRedo, "Redo");
                m.addSeparator();
                m.addItem (cmdSave,   "Save");
                m.addItem (cmdSaveAs, "Save as...");
                m.addItem (cmdExportMidi, "Export MIDI...");
                m.addSeparator();
                m.addItem (cmdExit,   "Exit");
                m.addSeparator();
                m.addItem (cmdRecover, "Recover autosave...");
                break;
            case 1:
                m.addItem (cmdClonePattern, "Clone pattern (into next slot)");
                m.addItem (cmdClearPattern, "Clear pattern");
                m.addItem (cmdClearPlaylist, "Clear playlist");
                break;
            case 2:
                m.addItem (cmdPianoRoll, "Piano roll (polyphonic MIDI)");
                m.addSeparator();
                m.addItem (cmdPluginRack, "VST3 Plugin Manager...");
                m.addItem (cmdStudioTools, "Automation & Mastering...");
                m.addItem (cmdAudioClips, "Multitrack Audio Clips...");
                m.addItem (cmdSampler, "Sampler Rack...");
                m.addItem (cmdSynthPatch, "Built-in Synth Patch...");
                m.addItem (cmdMidiStudio, "Tank-G / USB MIDI Studio...");
                m.addSeparator();
                m.addItem (cmdDetachRack, "Detach Channel Rack");
                m.addItem (cmdDetachPlaylist, "Detach Playlist");
                m.addItem (cmdDetachMixer, "Detach Mixer");
                m.addItem (cmdDetachRecorder, "Detach Recorder");
                m.addItem (cmdDockAll, "Dock all workspace panels");
                m.addItem (cmdAdvanced, "Advanced Arrangement / Mixer / History...");
                break;
            case 3:
                m.addItem (cmdAudioSettings, "Audio / MIDI settings...");
                break;
            case 4:
                m.addItem (cmdAbout, "About");
                break;
            default: break;
        }
        return m;
    }

    void menuItemSelected (int id, int) override
    {
        switch (id)
        {
            case cmdNew:            newProject(); break;
            case cmdUndo:           undoFullProject(); break;
            case cmdRedo:           redoFullProject(); break;
            case cmdOpen:           openProject(); break;
            case cmdSave:           if (currentFile != juce::File()) saveTo (currentFile); else saveAs(); break;
            case cmdSaveAs:         saveAs(); break;
            case cmdExportMidi:     exportMidi(); break;
            case cmdExit:           juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
            case cmdAdvanced:       showAdvancedWorkflow(); break;
            case cmdRecover:        recoverAutosave(); break;
            case cmdClonePattern:   clonePattern(); break;
            case cmdClearPattern:   model.patterns[(size_t) model.currentPattern.load()].clear(); break;
            case cmdClearPlaylist:  for (auto& lane : model.playlist) for (auto& b : lane) b.store (-1); break;
            case cmdPianoRoll:      showPianoRoll(); break;
            case cmdPluginRack:     showPluginRack(); break;
            case cmdStudioTools:    showStudioTools(); break;
            case cmdAudioClips:     showAudioClips(); break;
            case cmdSampler:        showSampler(); break;
            case cmdSynthPatch:     showSynthPatch(); break;
            case cmdAudioSettings:  showAudioSettings (deviceManager, this); break;
            case cmdMidiStudio:    showMidiStudio(); break;
            case cmdDetachRack:     detachPanel (rack, rackWindow, "Channel Rack", { 80, 100, 760, 520 }); break;
            case cmdDetachPlaylist: detachPanel (playlist, playlistWindow, "Playlist / Arrangement", { 120, 120, 900, 520 }); break;
            case cmdDetachMixer:    detachPanel (mixer, mixerWindow, "Mixer", { 160, 140, 900, 420 }); break;
            case cmdDetachRecorder: detachPanel (recorder, recorderWindow, "Recording / Takes", { 180, 160, 720, 300 }); break;
            case cmdDockAll:        dockAllPanels(); break;
            case cmdAbout:
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Mini DAW",
                                                        "MiniDAW Ultimate V3 development build — JUCE-powered Windows DAW.");
                break;
            default: break;
        }
    }

private:
    void timerCallback() override
    {
        pollFullProjectHistory();
        if (++autosaveTicks >= 150) { autosaveTicks = 0; writeRecoverySnapshot(); }
    }

    juce::File sessionMarkerFile() const
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MiniDAW");
        dir.createDirectory();
        return dir.getChildFile ("session-active.marker");
    }

    juce::String captureFullState()
    {
        auto xml = ProjectIO::toXml (model);
        if (xml == nullptr) return {};
        engine.pluginHost().appendParameterState (*xml);
        appendExternalAssetReferences (*xml);
        return xml->toString();
    }

    void appendExternalAssetReferences (juce::XmlElement& xml) const
    {
        for (int slot = 0; slot < AudioClipStore::numClips; ++slot)
        {
            const auto info = engine.getAudioClipInfo (slot);
            if (! info.loaded) continue;
            auto* clip = xml.createNewChildElement ("AudioClip");
            clip->setAttribute ("slot", slot); clip->setAttribute ("path", info.filePath);
            clip->setAttribute ("startBar", info.startBar); clip->setAttribute ("insert", info.destinationInsert);
            clip->setAttribute ("gain", (double) info.gain); clip->setAttribute ("trimStart", (double) info.trimStartSeconds);
            clip->setAttribute ("trimEnd", (double) info.trimEndSeconds); clip->setAttribute ("pan", (double) info.pan);
        }
        for (int slot = 0; slot < SampleBank::numSlots; ++slot)
        {
            const auto info = engine.getSamplerInfo (slot);
            if (! info.loaded) continue;
            auto* sample = xml.createNewChildElement ("SamplerSample");
            sample->setAttribute ("slot", slot); sample->setAttribute ("path", info.filePath);
            sample->setAttribute ("rootNote", info.rootNote);
        }
    }

    void restoreExternalAssets (const juce::XmlElement& xml)
    {
        engine.clearAudioClips(); engine.clearSampler();
        for (auto* clip : xml.getChildWithTagNameIterator ("AudioClip"))
        {
            const int slot = clip->getIntAttribute ("slot", -1);
            const juce::File file (clip->getStringAttribute ("path"));
            if (! juce::isPositiveAndBelow (slot, AudioClipStore::numClips) || ! file.existsAsFile()) continue;
            juce::String error;
            if (engine.loadAudioClip (slot, file, error))
                engine.setAudioClipSettings (slot, clip->getIntAttribute ("startBar", 0),
                    clip->getIntAttribute ("insert", 1), (float) clip->getDoubleAttribute ("gain", 1.0),
                    (float) clip->getDoubleAttribute ("trimStart", 0.0), (float) clip->getDoubleAttribute ("trimEnd", 0.0),
                    (float) clip->getDoubleAttribute ("pan", 0.0));
        }
        for (auto* sample : xml.getChildWithTagNameIterator ("SamplerSample"))
        {
            const int slot = sample->getIntAttribute ("slot", -1);
            const juce::File file (sample->getStringAttribute ("path"));
            if (! juce::isPositiveAndBelow (slot, SampleBank::numSlots) || ! file.existsAsFile()) continue;
            juce::String error;
            if (engine.loadSamplerSample (slot, file, error))
                engine.setSamplerRootNote (slot, sample->getIntAttribute ("rootNote", 36));
        }
    }

    void applyFullState (const juce::String& state)
    {
        auto xml = juce::XmlDocument::parse (state);
        if (xml == nullptr || ! ProjectIO::fromXml (model, *xml)) return;
        engine.pluginHost().restoreParameterState (*xml);
        restoreExternalAssets (*xml);
        lastHistorySnapshot = captureFullState();
        if (advancedWindow != nullptr) advancedWindow->setVisible (false);
    }

    void pollFullProjectHistory()
    {
        const auto now = captureFullState();
        if (now.isEmpty() || now == lastHistorySnapshot) return;
        undoHistory.push_back (lastHistorySnapshot);
        if (undoHistory.size() > 128) undoHistory.erase (undoHistory.begin());
        redoHistory.clear();
        lastHistorySnapshot = now;
    }

    void undoFullProject()
    {
        if (undoHistory.empty()) return;
        redoHistory.push_back (captureFullState());
        const auto previous = undoHistory.back(); undoHistory.pop_back();
        applyFullState (previous);
    }

    void redoFullProject()
    {
        if (redoHistory.empty()) return;
        undoHistory.push_back (captureFullState());
        const auto next = redoHistory.back(); redoHistory.pop_back();
        applyFullState (next);
    }

    juce::File recoveryFile() const
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MiniDAW");
        dir.createDirectory();
        return dir.getChildFile ("autosave-recovery.mdaw");
    }

    void writeRecoverySnapshot()
    {
        auto xml = ProjectIO::toXml (model);
        if (xml == nullptr) return;
        engine.pluginHost().appendParameterState (*xml);
        // Preserve external media references in recovery snapshots just as normal project saves do.
        for (int slot = 0; slot < AudioClipStore::numClips; ++slot)
        {
            const auto info = engine.getAudioClipInfo (slot);
            if (! info.loaded) continue;
            auto* clip = xml->createNewChildElement ("AudioClip");
            clip->setAttribute ("slot", slot); clip->setAttribute ("path", info.filePath);
            clip->setAttribute ("startBar", info.startBar); clip->setAttribute ("insert", info.destinationInsert);
            clip->setAttribute ("gain", (double) info.gain); clip->setAttribute ("trimStart", (double) info.trimStartSeconds);
            clip->setAttribute ("trimEnd", (double) info.trimEndSeconds); clip->setAttribute ("pan", (double) info.pan);
        }
        for (int slot = 0; slot < SampleBank::numSlots; ++slot)
        {
            const auto info = engine.getSamplerInfo (slot);
            if (! info.loaded) continue;
            auto* sample = xml->createNewChildElement ("SamplerSample");
            sample->setAttribute ("slot", slot); sample->setAttribute ("path", info.filePath);
            sample->setAttribute ("rootNote", info.rootNote);
        }
        recoveryFile().replaceWithText (xml->toString());
    }

    void recoverAutosave()
    {
        auto f = recoveryFile();
        if (! f.existsAsFile()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Recovery", "No recovery snapshot was found."); return; }
        loadFrom (f);
    }

    void showAdvancedWorkflow()
    {
        if (advancedWindow == nullptr) advancedWindow = std::make_unique<AdvancedWorkflowWindow> (model.advanced, engine);
        advancedWindow->setVisible (true); advancedWindow->toFront (true);
    }

    enum Command { cmdNew = 1, cmdOpen, cmdSave, cmdSaveAs, cmdExportMidi, cmdExit,
                   cmdClonePattern, cmdClearPattern, cmdClearPlaylist,
                   cmdPianoRoll, cmdPluginRack, cmdStudioTools, cmdAudioClips, cmdSampler, cmdSynthPatch,
                   cmdAudioSettings, cmdMidiStudio, cmdDetachRack, cmdDetachPlaylist, cmdDetachMixer, cmdDetachRecorder, cmdDockAll, cmdAbout, cmdAdvanced, cmdRecover, cmdUndo, cmdRedo };

    void detachPanel (juce::Component& panel, std::unique_ptr<FloatingPanelWindow>& host,
                      const juce::String& title, juce::Rectangle<int> bounds)
    {
        if (host == nullptr)
        {
            auto* panelPtr = &panel;
            host = std::make_unique<FloatingPanelWindow> (title, panel,
                [this, panelPtr] { if (panelPtr == &rack) dockPanel (rack, rackWindow); else if (panelPtr == &playlist) dockPanel (playlist, playlistWindow); else if (panelPtr == &mixer) dockPanel (mixer, mixerWindow); else if (panelPtr == &recorder) dockPanel (recorder, recorderWindow); }, bounds);
        }
        else
        {
            host->setContentNonOwned (&panel, false);
            host->setVisible (true);
            host->toFront (true);
        }
    }

    void dockPanel (juce::Component& panel, std::unique_ptr<FloatingPanelWindow>& host)
    {
        if (host != nullptr)
        {
            host->setContentNonOwned (nullptr, false);
            host->setVisible (false);
        }
        addAndMakeVisible (panel);
        resized();
    }

    void dockAllPanels()
    {
        dockPanel (rack, rackWindow);
        dockPanel (playlist, playlistWindow);
        dockPanel (mixer, mixerWindow);
        dockPanel (recorder, recorderWindow);
    }

    void showPianoRoll()
    {
        if (pianoRoll == nullptr) pianoRoll = std::make_unique<PianoRollWindow> (model);
        pianoRoll->setVisible (true);
        pianoRoll->toFront (true);
    }

    void showPluginRack()
    {
        if (pluginRackWindow == nullptr) pluginRackWindow = std::make_unique<PluginRackWindow> (engine);
        pluginRackWindow->setVisible (true); pluginRackWindow->toFront (true);
    }

    void showStudioTools()
    {
        if (studioToolsWindow == nullptr) studioToolsWindow = std::make_unique<StudioToolsWindow> (model);
        studioToolsWindow->setVisible (true); studioToolsWindow->toFront (true);
    }

    void showAudioClips()
    {
        if (audioClipWindow == nullptr) audioClipWindow = std::make_unique<AudioClipRackWindow> (engine);
        audioClipWindow->setVisible (true); audioClipWindow->toFront (true);
    }

    void showSampler()
    {
        if (samplerWindow == nullptr) samplerWindow = std::make_unique<SamplerRackWindow> (engine);
        samplerWindow->setVisible (true); samplerWindow->toFront (true);
    }

    void showSynthPatch()
    {
        if (synthWindow == nullptr) synthWindow = std::make_unique<SynthSettingsWindow> (model);
        synthWindow->setVisible (true); synthWindow->toFront (true);
    }

    void showMidiStudio()
    {
        if (midiStudioWindow == nullptr)
            midiStudioWindow = std::make_unique<MidiStudioWindow> (model, engine, deviceManager);
        midiStudioWindow->setVisible (true); midiStudioWindow->toFront (true);
    }

    void clonePattern()
    {
        const int src = model.currentPattern.load();
        const int dst = (src + 1) % kNumPatterns;
        model.patterns[(size_t) dst].copyFrom (model.patterns[(size_t) src]);
        model.currentPattern.store (dst);
    }

    void exportMidi()
    {
        chooser = std::make_unique<juce::FileChooser> ("Export MIDI", startDir().getChildFile ("MiniDAW.mid"), "*.mid");
        juce::Component::SafePointer<MainComponent> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe != nullptr && f != juce::File())
            {
                if (! ProjectIO::writeMidi (safe->model, f.withFileExtension ("mid")))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MIDI export", "Could not write the MIDI file.");
            }
        });
    }

    void newProject()
    {
        model.resetProject (false);
        engine.clearAudioClips();
        engine.clearSampler();
        currentFile = juce::File();
    }

    void saveTo (const juce::File& f)
    {
        auto xml = ProjectIO::toXml (model);
        for (int slot = 0; slot < AudioClipStore::numClips; ++slot)
        {
            const auto info = engine.getAudioClipInfo (slot);
            if (! info.loaded) continue;
            auto* clip = xml->createNewChildElement ("AudioClip");
            clip->setAttribute ("slot", slot);
            clip->setAttribute ("path", info.filePath);
            clip->setAttribute ("startBar", info.startBar);
            clip->setAttribute ("insert", info.destinationInsert);
            clip->setAttribute ("gain", (double) info.gain);
            clip->setAttribute ("trimStart", (double) info.trimStartSeconds);
            clip->setAttribute ("trimEnd", (double) info.trimEndSeconds);
            clip->setAttribute ("pan", (double) info.pan);
        }
        for (int slot = 0; slot < SampleBank::numSlots; ++slot)
        {
            const auto info = engine.getSamplerInfo (slot);
            if (! info.loaded) continue;
            auto* sample = xml->createNewChildElement ("SamplerSample");
            sample->setAttribute ("slot", slot);
            sample->setAttribute ("path", info.filePath);
            sample->setAttribute ("rootNote", info.rootNote);
        }
        engine.pluginHost().appendParameterState (*xml);
        if (f.replaceWithText (xml->toString())) currentFile = f;
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save", "Couldn't write that file.");
    }

    void loadFrom (const juce::File& f)
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml != nullptr && ProjectIO::fromXml (model, *xml))
        {
            currentFile = f;
            engine.pluginHost().restoreParameterState (*xml);
            undoHistory.clear(); redoHistory.clear();
            engine.clearAudioClips();
            engine.clearSampler();
            for (auto* clip : xml->getChildWithTagNameIterator ("AudioClip"))
            {
                const int slot = clip->getIntAttribute ("slot", -1);
                const juce::File audioFile (clip->getStringAttribute ("path"));
                if (! juce::isPositiveAndBelow (slot, AudioClipStore::numClips) || ! audioFile.existsAsFile()) continue;
                juce::String error;
                if (engine.loadAudioClip (slot, audioFile, error))
                    engine.setAudioClipSettings (slot, clip->getIntAttribute ("startBar", 0),
                                                 clip->getIntAttribute ("insert", 1),
                                                 (float) clip->getDoubleAttribute ("gain", 1.0),
                                                 (float) clip->getDoubleAttribute ("trimStart", 0.0),
                                                 (float) clip->getDoubleAttribute ("trimEnd", 0.0),
                                                 (float) clip->getDoubleAttribute ("pan", 0.0));
            }
            for (auto* sample : xml->getChildWithTagNameIterator ("SamplerSample"))
            {
                const int slot = sample->getIntAttribute ("slot", -1);
                const juce::File sampleFile (sample->getStringAttribute ("path"));
                if (! juce::isPositiveAndBelow (slot, SampleBank::numSlots) || ! sampleFile.existsAsFile()) continue;
                juce::String error;
                if (engine.loadSamplerSample (slot, sampleFile, error))
                    engine.setSamplerRootNote (slot, sample->getIntAttribute ("rootNote", 36));
            }
            lastHistorySnapshot = captureFullState();
        }
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Open", "That isn't a Mini DAW project.");
    }

    void saveAs()
    {
        chooser = std::make_unique<juce::FileChooser> ("Save project", startDir().getChildFile ("untitled.mdaw"), "*.mdaw");
        juce::Component::SafePointer<MainComponent> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe != nullptr && f != juce::File()) safe->saveTo (f.withFileExtension ("mdaw"));
        });
    }

    void openProject()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open project", startDir(), "*.mdaw");
        juce::Component::SafePointer<MainComponent> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe != nullptr && f != juce::File()) safe->loadFrom (f);
        });
    }

    juce::File startDir() const
    {
        return currentFile != juce::File() ? currentFile.getParentDirectory()
                                           : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    }

    // Declaration order = construction order; model must outlive engine, engine must outlive the UI that holds it.
    SequencerModel model;
    AudioEngine engine { model };
    juce::AudioDeviceManager deviceManager;

    juce::MenuBarComponent menuBar { this };
    TransportBar  transport { model };
    ChannelRack   rack      { model, [this] { showPianoRoll(); } };
    PlaylistView  playlist  { model };
    RecordPanel   recorder  { model, engine };
    MixerPanel    mixer     { model };

    std::unique_ptr<FloatingPanelWindow> rackWindow, playlistWindow, mixerWindow, recorderWindow;
    std::unique_ptr<PianoRollWindow> pianoRoll;     // floating, non-modal
    std::unique_ptr<PluginRackWindow> pluginRackWindow;
    std::unique_ptr<StudioToolsWindow> studioToolsWindow;
    std::unique_ptr<AudioClipRackWindow> audioClipWindow;
    std::unique_ptr<SamplerRackWindow> samplerWindow;
    std::unique_ptr<SynthSettingsWindow> synthWindow;
    std::unique_ptr<MidiStudioWindow> midiStudioWindow;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<AdvancedWorkflowWindow> advancedWindow;
    juce::File currentFile;
    juce::String lastHistorySnapshot;
    std::vector<juce::String> undoHistory, redoHistory;
    int autosaveTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
}
