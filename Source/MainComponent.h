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
#include "UI/RecordingStudio.h"
#include "UI/Arranger.h"
#include "UI/MixerPanel.h"
#include "UI/SettingsDialog.h"
#include "UI/StudioTools.h"
#include "UI/AutomationStudio.h"
#include "UI/MidiStudio.h"
#include "UI/FloatingPanelWindow.h"
#include "AdvancedWorkflow.h"
#include "UI/ArrangementCanvas.h"

namespace daw
{
class MainComponent : public juce::Component, public juce::MenuBarModel, private juce::Timer
{
public:
    MainComponent()
    {
        setLookAndFeel (&theme::workstationLookAndFeel);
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
        loadKeyboardShortcuts();
        startTimerHz (10); // history polling at 10 Hz; recovery snapshot every 15 seconds, rotating backup every 5 minutes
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
        setLookAndFeel (nullptr);
        deviceManager.removeMidiInputCallback (juce::String(), &engine);
        deviceManager.removeAudioCallback (&engine);   // stop the audio thread before anything else dies
    }


    void paint (juce::Graphics& g) override { g.fillAll (theme::background); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (matchesShortcut (key, undoShortcut)) { undoFullProject(); return true; }
        if (matchesShortcut (key, redoShortcut)) { redoFullProject(); return true; }
        if (matchesShortcut (key, saveShortcut)) { if (currentFile != juce::File()) saveTo (currentFile); else saveAs(); return true; }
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
                m.addItem (cmdRenderAudio, "Render full song to audio...");
                m.addItem (cmdExportMaster, "Professional Export & Mastering...");
                m.addSeparator();
                m.addItem (cmdExit,   "Exit");
                m.addSeparator();
                m.addItem (cmdRecover, "Recover autosave...");
                m.addSeparator();
                m.addItem (cmdTemplateBeat, "New from template: Beat sketch");
                m.addItem (cmdTemplateSong, "New from template: Song arrangement");
                m.addItem (cmdTemplateAmbient, "New from template: Ambient");
                break;
            case 1:
                m.addItem (cmdClonePattern, "Clone pattern (into next slot)");
                m.addItem (cmdClearPattern, "Clear pattern");
                m.addItem (cmdClearPlaylist, "Clear playlist");
                break;
            case 2:
                m.addItem (cmdPianoRoll, "Piano roll (polyphonic MIDI)");
                m.addItem (cmdArranger, "Arranger...");
                m.addItem (cmdRecStudio, "Recording Studio...");
                m.addItem (cmdAdvancedAutomation, "Automation Studio...");
                m.addSeparator();
                m.addItem (cmdPluginRack, "VST3 Plugin Manager...");
                m.addItem (cmdStudioTools, "Automation & Mastering...");
                m.addItem (cmdAudioClips, "Multitrack Audio Clips...");
                m.addItem (cmdSampler, "Sampler Rack...");
                m.addItem (cmdSynthPatch, "Built-in Synth Patch...");
                m.addItem (cmdMidiStudio, "Tank-G / USB MIDI Studio...");
                m.addItem (cmdSampleBrowser, "Searchable Sound Library...");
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
                m.addItem (cmdShortcuts, "Customize keyboard shortcuts...");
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
            case cmdRenderAudio:    renderAudio(); break;
            case cmdExportMaster: showExportMastering(); break;
            case cmdExit:           juce::JUCEApplication::getInstance()->systemRequestedQuit(); break;
            case cmdAdvanced:       showAdvancedWorkflow(); break;
            case cmdRecover:        recoverAutosave(); break;
            case cmdTemplateBeat:   newProjectTemplate (0); break;
            case cmdTemplateSong:   newProjectTemplate (1); break;
            case cmdTemplateAmbient:newProjectTemplate (2); break;
            case cmdSampleBrowser: showSampleBrowser(); break;
            case cmdShortcuts: showShortcutEditor(); break;
            case cmdClonePattern:   clonePattern(); break;
            case cmdClearPattern:   model.patterns[(size_t) model.currentPattern.load()].clear(); break;
            case cmdClearPlaylist:  for (auto& lane : model.playlist) for (auto& b : lane) b.store (-1); break;
            case cmdPianoRoll:      showPianoRoll(); break;
            case cmdArranger:
                if (arrangerWindow == nullptr || ! arrangerWindow->isVisible())
                    arrangerWindow = std::make_unique<FloatingPanelWindow> ("MiniDAW - Arranger", arranger, nullptr,
                                                                           juce::Rectangle<int> (80, 60, 1000, 620));
                arrangerWindow->toFront (true); break;
            case cmdRecStudio:
                if (recStudioWindow == nullptr || ! recStudioWindow->isVisible())
                    recStudioWindow = std::make_unique<FloatingPanelWindow> ("MiniDAW - Recording Studio", recStudio, nullptr,
                                                                             juce::Rectangle<int> (100, 80, 900, 620));
                recStudioWindow->toFront (true); break;
            case cmdAdvancedAutomation: showAdvancedAutomation(); break;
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
                                                        "MiniDAW Ultimate V5 1.4.0 — JUCE-powered Windows DAW.");
                break;
            default: break;
        }
    }

private:
    void timerCallback() override
    {
        pollFullProjectHistory();
        if (++autosaveTicks >= 150) { autosaveTicks = 0; writeRecoverySnapshot(); }
        if (++backupTicks >= 3000) { backupTicks = 0; writeRotatingBackup(); }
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
        xml->addChildElement (new juce::XmlElement (engine.midiLearn().toXml()));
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
            clip->setAttribute ("fadeIn", (double) info.fadeInSeconds); clip->setAttribute ("fadeOut", (double) info.fadeOutSeconds);
            clip->setAttribute ("pitch", (double) info.pitchSemitones); clip->setAttribute ("speed", (double) info.speed);
            clip->setAttribute ("loop", info.loop);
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
                    (float) clip->getDoubleAttribute ("pan", 0.0),
                    (float) clip->getDoubleAttribute ("fadeIn", 0.0), (float) clip->getDoubleAttribute ("fadeOut", 0.0),
                    (float) clip->getDoubleAttribute ("pitch", 0.0), (float) clip->getDoubleAttribute ("speed", 1.0),
                    clip->getBoolAttribute ("loop", false));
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
        if(auto* learn=xml->getChildByName("MidiLearnMap")) engine.midiLearn().fromXml(*learn);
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

    juce::File backupDirectory() const
    { auto d=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("MiniDAW").getChildFile("Backups"); d.createDirectory(); return d; }

    void writeRotatingBackup()
    {
        auto xml=ProjectIO::toXml(model); if(xml==nullptr)return; engine.pluginHost().appendParameterState(*xml); appendExternalAssetReferences(*xml); xml->addChildElement(new juce::XmlElement (engine.midiLearn().toXml()));
        auto dir=backupDirectory(); auto target=dir.getChildFile("autosave-"+juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S")+".mdaw");
        if(!target.replaceWithText(xml->toString())) return;
        juce::Array<juce::File> backups; dir.findChildFiles(backups,juce::File::findFiles,false,"*.mdaw");
        while(backups.size()>5){ int oldest=0; for(int i=1;i<backups.size();++i) if(backups[i].getLastModificationTime()<backups[oldest].getLastModificationTime()) oldest=i; backups[oldest].deleteFile(); backups.remove(oldest); }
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
        xml->addChildElement (new juce::XmlElement (engine.midiLearn().toXml()));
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
            clip->setAttribute ("fadeIn", (double) info.fadeInSeconds); clip->setAttribute ("fadeOut", (double) info.fadeOutSeconds);
            clip->setAttribute ("pitch", (double) info.pitchSemitones); clip->setAttribute ("speed", (double) info.speed);
            clip->setAttribute ("loop", info.loop);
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

    juce::File shortcutFile() const
    { auto d=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("MiniDAW"); d.createDirectory(); return d.getChildFile("keyboard-shortcuts.xml"); }
    void loadKeyboardShortcuts()
    { auto x=juce::XmlDocument::parse(shortcutFile()); if(x==nullptr)return; undoShortcut=x->getStringAttribute("undo",undoShortcut); redoShortcut=x->getStringAttribute("redo",redoShortcut); saveShortcut=x->getStringAttribute("save",saveShortcut); }
    bool matchesShortcut(const juce::KeyPress& key,const juce::String& description) const
    { auto wanted=juce::KeyPress::createFromDescription(description); return wanted.getKeyCode()!=0 && key.getKeyCode()==wanted.getKeyCode() && key.getModifiers()==wanted.getModifiers(); }
    void showShortcutEditor()
    {
        auto* dialog = new juce::AlertWindow("Keyboard shortcuts","Enter JUCE key descriptions (examples: ctrl+z, ctrl+shift+z, ctrl+s).",juce::MessageBoxIconType::NoIcon);
        dialog->addTextEditor("undo",undoShortcut,"Undo"); dialog->addTextEditor("redo",redoShortcut,"Redo"); dialog->addTextEditor("save",saveShortcut,"Save");
        dialog->addButton("Save shortcuts",1); dialog->addButton("Cancel",0);
        auto safe = juce::Component::SafePointer<juce::Component> (this);
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, safe, dialog] (int result)
        {
            if (safe == nullptr || result != 1) return;
            undoShortcut=dialog->getTextEditorContents("undo").trim(); redoShortcut=dialog->getTextEditorContents("redo").trim(); saveShortcut=dialog->getTextEditorContents("save").trim();
            juce::XmlElement x("MiniDAWShortcuts"); x.setAttribute("undo",undoShortcut); x.setAttribute("redo",redoShortcut); x.setAttribute("save",saveShortcut); shortcutFile().replaceWithText(x.toString());
        }), true);
    }

    void showSampleBrowser()
    { if (sampleBrowserWindow == nullptr) sampleBrowserWindow = std::make_unique<SampleBrowserWindow> (engine); sampleBrowserWindow->setVisible(true); sampleBrowserWindow->toFront(true); }

    void newProjectTemplate (int type)
    {
        model.resetProject (false); engine.clearAudioClips(); engine.clearSampler(); engine.midiLearn().clear();
        if (type == 0)
        { model.setBpm(120.0f); auto& p=model.patterns[0]; p.lengthSteps.store(64); for(int i=0;i<16;i+=4)p.drums[0][(size_t)i].store(true); for(int i=4;i<16;i+=4)p.drums[1][(size_t)i].store(true); }
        else if (type == 1)
        { model.setBpm(110.0f); model.songMode.store(true); for(int bar=0;bar<8;++bar) model.playlist[0][(size_t)bar].store(bar<4?0:1); for(int i=0;i<16;i+=4)model.patterns[0].drums[0][(size_t)i].store(true); }
        else
        { model.setBpm(78.0f); auto& p=model.patterns[0]; p.lengthSteps.store(64); for(int i=0;i<16;i+=8)p.drums[2][(size_t)i].store(true); model.synthWaveform.store(2); }
        currentFile=juce::File(); lastHistorySnapshot=captureFullState(); undoHistory.clear(); redoHistory.clear();
    }

    void showAdvancedWorkflow()
    {
        if (advancedWindow == nullptr) advancedWindow = std::make_unique<AdvancedWorkflowWindow> (model.advanced, engine);
        advancedWindow->setVisible (true); advancedWindow->toFront (true);
    }

    enum Command { cmdNew = 1, cmdOpen, cmdSave, cmdSaveAs, cmdExportMidi, cmdRenderAudio, cmdExit,
                   cmdClonePattern, cmdClearPattern, cmdClearPlaylist,
                   cmdPianoRoll, cmdPluginRack, cmdStudioTools, cmdAudioClips, cmdSampler, cmdSynthPatch,
                   cmdAudioSettings, cmdMidiStudio, cmdDetachRack, cmdDetachPlaylist, cmdDetachMixer, cmdDetachRecorder, cmdDockAll, cmdAbout, cmdRecStudio, cmdArranger, cmdAdvanced, cmdRecover, cmdUndo, cmdRedo, cmdAdvancedAutomation, cmdTemplateBeat, cmdTemplateSong, cmdTemplateAmbient, cmdSampleBrowser, cmdShortcuts, cmdExportMaster };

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

    void showExportMastering()
    {
        if (exportMasteringWindow == nullptr)
            exportMasteringWindow = std::make_unique<ExportMasteringWindow> (engine, deviceManager);
        exportMasteringWindow->setVisible (true);
        exportMasteringWindow->toFront (true);
    }

    void showStudioTools()
    {
        if (studioToolsWindow == nullptr) studioToolsWindow = std::make_unique<StudioToolsWindow> (model);
        studioToolsWindow->setVisible (true); studioToolsWindow->toFront (true);
    }

    void showAdvancedAutomation()
    {
        if (automationEditorWindow == nullptr) automationEditorWindow = std::make_unique<AutomationStudioWindow> (model);
        automationEditorWindow->open();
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

    void renderAudio()
    {
        chooser = std::make_unique<juce::FileChooser> ("Render full song",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("MiniDAW-Mix.wav"),
            "*.wav;*.aiff;*.aif;*.flac");
        juce::Component::SafePointer<MainComponent> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (safe == nullptr || file == juce::File()) return;
            // Offline rendering mutates transport/DSP state. Detach the real-time callback
            // first so the callback cannot concurrently access the engine's buffers/voices.
            safe->deviceManager.removeAudioCallback (&safe->engine);
            juce::String report;
            const bool ok = safe->engine.renderSongToFile (file, report);
            safe->deviceManager.addAudioCallback (&safe->engine);
            juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon
                                                       : juce::MessageBoxIconType::WarningIcon,
                                                     "Offline render", report);
        });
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
        engine.midiLearn().clear();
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
            clip->setAttribute ("fadeIn", (double) info.fadeInSeconds); clip->setAttribute ("fadeOut", (double) info.fadeOutSeconds);
            clip->setAttribute ("pitch", (double) info.pitchSemitones); clip->setAttribute ("speed", (double) info.speed); clip->setAttribute ("loop", info.loop);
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
        xml->addChildElement (new juce::XmlElement (engine.midiLearn().toXml()));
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
            if(auto* learn=xml->getChildByName("MidiLearnMap")) engine.midiLearn().fromXml(*learn);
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
                                                 (float) clip->getDoubleAttribute ("pan", 0.0),
                    (float) clip->getDoubleAttribute ("fadeIn", 0.0), (float) clip->getDoubleAttribute ("fadeOut", 0.0),
                    (float) clip->getDoubleAttribute ("pitch", 0.0), (float) clip->getDoubleAttribute ("speed", 1.0),
                    clip->getBoolAttribute ("loop", false));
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
    Arranger arranger { model, engine };
    std::unique_ptr<FloatingPanelWindow> arrangerWindow;
    RecordingStudio recStudio { engine.studio };
    std::unique_ptr<FloatingPanelWindow> recStudioWindow;
    MixerPanel    mixer     { model };

    std::unique_ptr<FloatingPanelWindow> rackWindow, playlistWindow, mixerWindow, recorderWindow;
    std::unique_ptr<PianoRollWindow> pianoRoll;     // floating, non-modal
    std::unique_ptr<PluginRackWindow> pluginRackWindow;
    std::unique_ptr<StudioToolsWindow> studioToolsWindow;
    std::unique_ptr<AutomationStudioWindow> automationEditorWindow;
    std::unique_ptr<AudioClipRackWindow> audioClipWindow;
    std::unique_ptr<SamplerRackWindow> samplerWindow;
    std::unique_ptr<SynthSettingsWindow> synthWindow;
    std::unique_ptr<MidiStudioWindow> midiStudioWindow;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<AdvancedWorkflowWindow> advancedWindow;
    std::unique_ptr<SampleBrowserWindow> sampleBrowserWindow;
    std::unique_ptr<ExportMasteringWindow> exportMasteringWindow;
    juce::File currentFile;
    juce::String lastHistorySnapshot;
    std::vector<juce::String> undoHistory, redoHistory;
    int autosaveTicks = 0, backupTicks = 0;
    juce::String undoShortcut = "ctrl+z", redoShortcut = "ctrl+y", saveShortcut = "ctrl+s";

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
}
