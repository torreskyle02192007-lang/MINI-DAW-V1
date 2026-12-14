#pragma once
#include "Theme.h"
#include "../AudioEngine.h"

namespace daw
{
class PluginEditorWindow final : public juce::DocumentWindow
{
public:
    explicit PluginEditorWindow (juce::AudioProcessorEditor* editor)
        : juce::DocumentWindow ("VST3 Plugin", theme::background, juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentNonOwned (editor, true);
        setResizable (true, true);
        centreWithSize (editor != nullptr ? editor->getWidth() : 640,
                        editor != nullptr ? editor->getHeight() : 480);
        setVisible (true);
    }
    ~PluginEditorWindow() override { clearContentComponent(); }
    void closeButtonPressed() override { setVisible (false); }
};

class PluginRackComponent final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit PluginRackComponent (AudioEngine& e) : engine (e)
    {
        addAndMakeVisible (title); title.setText ("VST3 Plugin Rack", juce::dontSendNotification);
        title.setFont (juce::Font (18.0f, juce::Font::bold));
        addAndMakeVisible (scan); scan.setButtonText ("Scan VST3 folders");
        addAndMakeVisible (pluginsBox);
        addAndMakeVisible (insertBox);
        addAndMakeVisible (load); load.setButtonText ("Load selected plugin");
        addAndMakeVisible (editor); editor.setButtonText ("Open plugin editor");
        addAndMakeVisible (status);
        addAndMakeVisible (savePreset); savePreset.setButtonText ("Save preset…");
        addAndMakeVisible (loadPreset); loadPreset.setButtonText ("Load preset…");
        savePreset.onClick = [this] { choosePresetFile (true); };
        loadPreset.onClick = [this] { choosePresetFile (false); };
        for (int i = 0; i < kNumInserts; ++i)
            insertBox.addItem (i == 0 ? "Master insert" : "Mixer insert " + juce::String (i), i + 1);
        insertBox.setSelectedId (2);
        scan.onClick = [this] { scanPlugins(); };
        load.onClick = [this] { loadSelected(); };
        editor.onClick = [this] { openEditor(); };
        pluginsBox.onChange = [this] { updateStatus(); };
        refreshDescriptions();
        setSize (680, 320);
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        title.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        scan.setBounds (r.removeFromTop (30).removeFromLeft (190));
        r.removeFromTop (8);
        pluginsBox.setBounds (r.removeFromTop (32));
        r.removeFromTop (8);
        insertBox.setBounds (r.removeFromTop (32));
        r.removeFromTop (8);
        auto buttons = r.removeFromTop (32);
        load.setBounds (buttons.removeFromLeft (220));
        buttons.removeFromLeft (8);
        editor.setBounds (buttons.removeFromLeft (190));
        r.removeFromTop (8);
        auto presetRow = r.removeFromBottom (30); savePreset.setBounds (presetRow.removeFromLeft (150)); presetRow.removeFromLeft (8); loadPreset.setBounds (presetRow.removeFromLeft (150));
        status.setBounds (r);
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    { for (auto path : files) if (path.endsWithIgnoreCase (".vst3") || juce::File(path).isDirectory()) return true; return false; }
    void filesDropped (const juce::StringArray& files, int, int) override
    { if (files.isEmpty()) return; juce::String report; engine.pluginHost().scanVST3Folder (juce::File(files[0]), report); refreshDescriptions(); status.setText (report, juce::dontSendNotification); }

private:
    void choosePresetFile (bool saving)
    {
        const int insert = insertBox.getSelectedId() - 1;
        const auto name = engine.pluginHost().getLoadedName (insert);
        if (name.isEmpty()) { status.setText ("Load a plugin in the selected insert first.", juce::dontSendNotification); return; }
        auto chooser = std::make_shared<juce::FileChooser> (saving ? "Save plugin preset" : "Load plugin preset",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name + ".mdpreset"), "*.mdpreset");
        auto safe = juce::Component::SafePointer<PluginRackComponent> (this);
        chooser->launchAsync (saving ? (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting)
                                     : (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles),
            [safe, chooser, saving, insert] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResult() == juce::File()) return;
                juce::String error;
                const bool ok = saving ? safe->engine.pluginHost().savePreset (insert, fc.getResult().withFileExtension ("mdpreset"))
                                       : safe->engine.pluginHost().loadPreset (insert, fc.getResult(), error);
                safe->status.setText (ok ? (saving ? "Preset saved." : "Preset loaded.") : (error.isNotEmpty() ? error : "Preset operation failed."), juce::dontSendNotification);
            });
    }

    void scanPlugins()
    {
        status.setText ("Scanning standard VST3 locations...", juce::dontSendNotification);
        juce::String report;
        engine.pluginHost().scanVST3 (report);
        refreshDescriptions();
        status.setText (report, juce::dontSendNotification);
    }

    void refreshDescriptions()
    {
        descriptions = engine.pluginHost().getDescriptions();
        pluginsBox.clear (juce::dontSendNotification);
        int id = 1;
        for (const auto& d : descriptions)
            pluginsBox.addItem (d.name + "  —  " + d.manufacturerName, id++);
        if (! descriptions.isEmpty()) pluginsBox.setSelectedId (1, juce::dontSendNotification);
        updateStatus();
    }

    void loadSelected()
    {
        const int index = pluginsBox.getSelectedId() - 1;
        if (! juce::isPositiveAndBelow (index, descriptions.size()))
        { status.setText ("Select a scanned VST3 plugin first.", juce::dontSendNotification); return; }
        editorWindow.reset(); // close any editor before replacing its processor
        juce::String error;
        const int insert = insertBox.getSelectedId() - 1;
        const bool ok = engine.pluginHost().load (descriptions.getReference (index), insert,
                                                  engine.getSampleRate(), 512, error);
        status.setText (ok ? "Loaded: " + engine.pluginHost().getLoadedName (insert)
                           : "Load failed: " + error, juce::dontSendNotification);
    }

    void openEditor()
    {
        // Instruments are hosted on the Bass channel; otherwise open the chosen mixer insert.
        const int insert = insertBox.getSelectedId() - 1;
        juce::AudioProcessorEditor* editorComponent = nullptr;
        if (engine.pluginHost().getLoadedName (insert).isNotEmpty())
            editorComponent = engine.pluginHost().createEditor (insert);
        else if (engine.pluginHost().getLoadedName (-1).isNotEmpty())
            editorComponent = engine.pluginHost().createEditor (-1);
        if (editorComponent == nullptr)
        { status.setText ("No loaded plugin editor is available.", juce::dontSendNotification); return; }
        editorWindow.reset (new PluginEditorWindow (editorComponent));
    }

    void updateStatus()
    {
        const int insert = insertBox.getSelectedId() - 1;
        auto name = engine.pluginHost().getLoadedName (insert);
        if (name.isEmpty()) name = engine.pluginHost().getLoadedName (-1);
        if (name.isEmpty()) name = "No plugin loaded in the selected slot.";
        status.setText (name, juce::dontSendNotification);
    }

    AudioEngine& engine;
    juce::Label title, status;
    juce::TextButton scan, load, editor, savePreset, loadPreset;
    juce::ComboBox pluginsBox, insertBox;
    juce::Array<juce::PluginDescription> descriptions;
    std::unique_ptr<PluginEditorWindow> editorWindow;
};

class PluginRackWindow final : public juce::DocumentWindow
{
public:
    explicit PluginRackWindow (AudioEngine& e)
        : juce::DocumentWindow ("MiniDAW — VST3 Plugin Rack", theme::background,
                               juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new PluginRackComponent (e), true);
        setResizable (true, true);
        centreWithSize (700, 350);
        setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

class SampleBrowserComponent final : public juce::Component, private juce::ListBoxModel
{
public:
    explicit SampleBrowserComponent (AudioEngine& e) : engine (e), list ("Sound library", this)
    {
        addAndMakeVisible (search); search.setTextToShowWhenEmpty ("Search samples and sound files…", juce::Colours::grey);
        addAndMakeVisible (refresh); refresh.setButtonText ("Rescan folders");
        addAndMakeVisible (list); addAndMakeVisible (status);
        search.onTextChange = [this] { applyFilter(); };
        refresh.onClick = [this] { scan(); };
        list.setRowHeight (25);
        scan(); setSize (680, 480);
    }
    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void resized() override
    { auto r=getLocalBounds().reduced(12); auto top=r.removeFromTop(32); search.setBounds(top.removeFromLeft(430)); top.removeFromLeft(8); refresh.setBounds(top); r.removeFromTop(8); status.setBounds(r.removeFromBottom(24)); list.setBounds(r); }
private:
    int getNumRows() override { return filtered.size(); }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { list.selectRow (row); loadSelected(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    { if (! juce::isPositiveAndBelow(row, filtered.size())) return; if(selected)g.fillAll(theme::accent.withAlpha(0.22f)); g.setColour(theme::text); g.drawText(filtered[row].getFileName(),8,0,w-16,h,juce::Justification::centredLeft); }
    void scan()
    {
        files.clear();
        auto addFolder = [this](const juce::File& folder)
        { if (!folder.isDirectory()) return; juce::Array<juce::File> found; folder.findChildFiles(found, juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg"); for (auto& f:found) if(files.size()<12000) files.add(f); };
        auto docs=juce::File::getSpecialLocation(juce::File::userMusicDirectory); addFolder(docs);
        addFolder(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Samples"));
        addFolder(juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads"));
        applyFilter(); status.setText(juce::String(files.size())+" audio files indexed. Double-click a file to load it into the next sampler slot.",juce::dontSendNotification);
    }
    void applyFilter()
    { filtered.clear(); auto q=search.getText().trim(); for(auto& f:files) if(q.isEmpty()||f.getFileName().containsIgnoreCase(q))filtered.add(f); list.updateContent(); list.deselectAllRows(); }
    void loadSelected()
    {
        const int row=list.getSelectedRow(); if(!juce::isPositiveAndBelow(row,filtered.size()))return;
        int slot=-1; for(int i=0;i<SampleBank::numSlots;++i)if(!engine.getSamplerInfo(i).loaded){slot=i;break;}
        if(slot<0){status.setText("Sampler slots are full. Clear a sampler slot first.",juce::dontSendNotification);return;}
        juce::String error; if(engine.loadSamplerSample(slot,filtered[row],error)){engine.setSamplerRootNote(slot,36);status.setText("Loaded: "+filtered[row].getFileName(),juce::dontSendNotification);}else status.setText(error,juce::dontSendNotification);
    }
    AudioEngine& engine; juce::TextEditor search; juce::TextButton refresh; juce::ListBox list; juce::Label status; juce::Array<juce::File> files,filtered;
};

class SampleBrowserWindow final : public juce::DocumentWindow
{
public:
    explicit SampleBrowserWindow(AudioEngine& e):juce::DocumentWindow("MiniDAW — Searchable Sound Library",theme::background,juce::DocumentWindow::allButtons)
    {setUsingNativeTitleBar(true);setContentOwned(new SampleBrowserComponent(e),true);setResizable(true,true);centreWithSize(720,520);setVisible(true);}
    void closeButtonPressed() override {setVisible(false);}
};

class AutomationCanvas final : public juce::Component
{
public:
    AutomationCanvas (SequencerModel& m, int& lane) : model (m), selectedLane (lane) { setInterceptsMouseClicks (true, false); }
    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced (12);
        g.setColour (juce::Colour (0xff1c2028)); g.fillRoundedRectangle (area, 6.0f);
        for (int i = 0; i <= kNumSteps; ++i)
        {
            const float x = area.getX() + area.getWidth() * (float) i / (float) kNumSteps;
            g.setColour (juce::Colours::white.withAlpha (i % 4 == 0 ? 0.18f : 0.06f));
            g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        }
        for (int y = 0; y <= 4; ++y)
        {
            const float yy = area.getY() + area.getHeight() * (float) y / 4.0f;
            g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawHorizontalLine ((int) yy, area.getX(), area.getRight());
        }
        auto& lane = model.automation[(size_t) juce::jlimit (0, kAutomationLanes - 1, selectedLane)];
        juce::Path path;
        for (int i = 0; i < kNumSteps; ++i)
        {
            const float value = juce::jlimit (0.0f, 1.0f, lane.values[(size_t) i].load());
            const float x = area.getX() + area.getWidth() * ((float) i + 0.5f) / (float) kNumSteps;
            const float y = area.getBottom() - value * area.getHeight();
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            g.setColour (juce::Colour (0xff48c6a9)); g.fillEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
        }
        g.setColour (juce::Colour (0xff48c6a9)); g.strokePath (path, juce::PathStrokeType (2.2f));
        g.setColour (juce::Colours::white.withAlpha (0.6f)); g.setFont (11.0f);
        g.drawText ("0%", 14, 2, 36, 16, juce::Justification::left);
        g.drawText ("100%", 14, getHeight() - 18, 42, 16, juce::Justification::left);
    }
    void mouseDown (const juce::MouseEvent& e) override { setPoint (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { setPoint (e.position); }
private:
    void setPoint (juce::Point<float> point)
    {
        auto area = getLocalBounds().toFloat().reduced (12);
        if (! area.contains (point)) return;
        const int step = juce::jlimit (0, kNumSteps - 1, (int) ((point.x - area.getX()) / area.getWidth() * kNumSteps));
        const float value = juce::jlimit (0.0f, 1.0f, 1.0f - (point.y - area.getY()) / area.getHeight());
        model.automation[(size_t) selectedLane].values[(size_t) step].store (value);
        repaint();
    }
    SequencerModel& model;
    int& selectedLane;
};

class StudioToolsComponent final : public juce::Component
{
public:
    explicit StudioToolsComponent (SequencerModel& m)
        : model (m), canvas (m, selectedLane)
    {
        addAndMakeVisible (title); title.setText ("Automation & Mastering", juce::dontSendNotification);
        title.setFont (juce::Font (18.0f, juce::Font::bold));
        addAndMakeVisible (laneBox); addAndMakeVisible (trackBox); addAndMakeVisible (enabled);
        addAndMakeVisible (resetLane); resetLane.setButtonText ("Reset lane");
        addAndMakeVisible (rampLane); rampLane.setButtonText ("Linear ramp");
        resetLane.onClick = [this]
        {
            auto& values = model.automation[(size_t) selectedLane].values;
            for (auto& value : values) value.store (1.0f);
            canvas.repaint();
        };
        rampLane.onClick = [this]
        {
            auto& values = model.automation[(size_t) selectedLane].values;
            for (int i = 0; i < kNumSteps; ++i)
                values[(size_t) i].store ((float) i / (float) (kNumSteps - 1));
            canvas.repaint();
        };
        laneBox.addItemList (juce::StringArray { "Automation 1", "Automation 2", "Automation 3", "Automation 4" }, 1);
        for (int i = 0; i < kNumTracks; ++i) trackBox.addItem (kTrackNames[i], i + 1);
        laneBox.onChange = [this] { selectedLane = laneBox.getSelectedId() - 1; syncControls(); canvas.repaint(); };
        trackBox.onChange = [this] { model.automation[(size_t) selectedLane].targetTrack.store (trackBox.getSelectedId() - 1); };
        enabled.setButtonText ("Enable lane");
        enabled.onClick = [this] { model.automation[(size_t) selectedLane].enabled.store (enabled.getToggleState()); };
        laneBox.setSelectedId (1); trackBox.setSelectedId (1);
        addAndMakeVisible (canvas);

        addMasterSlider (thresholdLabel, threshold, "Compressor threshold (dB)", -36.0, 0.0, model.masterThresholdDb.load(),
                         [this] (double v) { model.masterThresholdDb.store ((float) v); });
        addMasterSlider (ratioLabel, ratio, "Compressor ratio", 1.0, 20.0, model.masterRatio.load(),
                         [this] (double v) { model.masterRatio.store ((float) v); });
        addMasterSlider (ceilingLabel, ceiling, "Limiter ceiling (dB)", -6.0, 0.0, model.masterCeilingDb.load(),
                         [this] (double v) { model.masterCeilingDb.store ((float) v); });
        addMasterSlider (saturationLabel, saturation, "Saturation drive", 0.25, 8.0, model.masterSaturation.load(),
                         [this] (double v) { model.masterSaturation.store ((float) v); });
        addAndMakeVisible (routeLabel); routeLabel.setText ("Mixer send routing", juce::dontSendNotification);
        addAndMakeVisible (routeTrack); addAndMakeVisible (sendDest); addAndMakeVisible (sendGain);
        for (int i = 0; i < kNumTracks; ++i) routeTrack.addItem (kTrackNames[i], i + 1);
        for (int i = 0; i < kNumInserts; ++i) sendDest.addItem (i == 0 ? "Master" : "Insert " + juce::String (i), i + 1);
        routeTrack.setSelectedId (1, juce::dontSendNotification);
        sendDest.setSelectedId (1, juce::dontSendNotification);
        routeTrack.onChange = [this] { syncRouting(); };
        routeTrack.setSelectedId (1, juce::dontSendNotification);
        sendDest.onChange = [this] { updateRouting(); };
        sendGain.setRange (0.0, 1.0, 0.01); sendGain.setSliderStyle (juce::Slider::LinearHorizontal);
        sendGain.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 20);
        sendGain.onValueChange = [this] { updateRouting(); };
        setSize (760, 660);
        syncControls();
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        title.setBounds (r.removeFromTop (28)); r.removeFromTop (7);
        auto selectors = r.removeFromTop (30);
        laneBox.setBounds (selectors.removeFromLeft (150)); selectors.removeFromLeft (8);
        trackBox.setBounds (selectors.removeFromLeft (120)); selectors.removeFromLeft (8);
        enabled.setBounds (selectors.removeFromLeft (110)); selectors.removeFromLeft (6);
        resetLane.setBounds (selectors.removeFromLeft (90)); selectors.removeFromLeft (6);
        rampLane.setBounds (selectors.removeFromLeft (100));
        r.removeFromTop (8); canvas.setBounds (r.removeFromTop (190)); r.removeFromTop (8);
        thresholdLabel.setBounds (r.removeFromTop (20)); threshold.setBounds (r.removeFromTop (28));
        ratioLabel.setBounds (r.removeFromTop (20)); ratio.setBounds (r.removeFromTop (28));
        ceilingLabel.setBounds (r.removeFromTop (20)); ceiling.setBounds (r.removeFromTop (28));
        saturationLabel.setBounds (r.removeFromTop (20)); saturation.setBounds (r.removeFromTop (28));
        r.removeFromTop (5); routeLabel.setBounds (r.removeFromTop (20));
        auto routing = r.removeFromTop (30);
        routeTrack.setBounds (routing.removeFromLeft (135)); routing.removeFromLeft (8);
        sendDest.setBounds (routing.removeFromLeft (135)); routing.removeFromLeft (8);
        sendGain.setBounds (routing);
    }

private:
    void addMasterSlider (juce::Label& label, juce::Slider& slider, const juce::String& caption,
                          double lo, double hi, double initial, std::function<void(double)> changed)
    {
        addAndMakeVisible (label); label.setText (caption, juce::dontSendNotification);
        addAndMakeVisible (slider); slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
        slider.setRange (lo, hi, 0.1); slider.setValue (initial, juce::dontSendNotification);
        auto* sliderPtr = &slider;
        slider.onValueChange = [sliderPtr, changed] { changed (sliderPtr->getValue()); };
    }
    void syncControls()
    {
        auto& lane = model.automation[(size_t) selectedLane];
        trackBox.setSelectedId (lane.targetTrack.load() + 1, juce::dontSendNotification);
        enabled.setToggleState (lane.enabled.load(), juce::dontSendNotification);
        syncRouting();
    }
    void syncRouting()
    {
        const int track = routeTrack.getSelectedId() - 1;
        if (! juce::isPositiveAndBelow (track, kNumTracks)) return;
        sendDest.setSelectedId (model.tracks[(size_t) track].sendDest.load() + 1, juce::dontSendNotification);
        sendGain.setValue (model.tracks[(size_t) track].sendGain.load(), juce::dontSendNotification);
    }
    void updateRouting()
    {
        const int track = routeTrack.getSelectedId() - 1;
        if (! juce::isPositiveAndBelow (track, kNumTracks)) return;
        model.tracks[(size_t) track].sendDest.store (juce::jlimit (0, kNumInserts - 1, sendDest.getSelectedId() - 1));
        model.tracks[(size_t) track].sendGain.store ((float) sendGain.getValue());
    }

    SequencerModel& model;
    int selectedLane = 0;
    juce::Label title, thresholdLabel, ratioLabel, ceilingLabel, saturationLabel;
    juce::ComboBox laneBox, trackBox, routeTrack, sendDest;
    juce::ToggleButton enabled;
    juce::TextButton resetLane, rampLane;
    AutomationCanvas canvas;
    juce::Slider threshold, ratio, ceiling, saturation, sendGain;
    juce::Label routeLabel;
};

class StudioToolsWindow final : public juce::DocumentWindow
{
public:
    explicit StudioToolsWindow (SequencerModel& m)
        : juce::DocumentWindow ("MiniDAW — Automation & Mastering", theme::background,
                               juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true); setContentOwned (new StudioToolsComponent (m), true);
        setResizable (true, true); centreWithSize (780, 680); setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

class AudioClipRackComponent final : public juce::Component, private juce::Timer
{
public:
    explicit AudioClipRackComponent (AudioEngine& e) : engine (e)
    {
        addAndMakeVisible (title); title.setText ("Multitrack Audio Clips", juce::dontSendNotification);
        title.setFont (juce::Font (18.0f, juce::Font::bold));
        for (int i = 0; i < AudioClipStore::numClips; ++i)
        {
            auto& row = rows[(size_t) i];
            addAndMakeVisible (row.load); row.load.setButtonText ("Load clip " + juce::String (i + 1));
            addAndMakeVisible (row.name);
            addAndMakeVisible (row.start); row.start.setTooltip ("Arrangement start bar"); row.start.setRange (0, 255, 1); row.start.setSliderStyle (juce::Slider::LinearHorizontal);
            row.start.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20); row.start.setValue (0);
            addAndMakeVisible (row.trimStart); row.trimStart.setTooltip ("Non-destructive source trim start, seconds"); row.trimStart.setRange (0.0, 600.0, 0.01);
            row.trimStart.setSliderStyle (juce::Slider::LinearHorizontal); row.trimStart.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.trimEnd); row.trimEnd.setTooltip ("Non-destructive source trim end, seconds; zero means full file end"); row.trimEnd.setRange (0.0, 600.0, 0.01);
            row.trimEnd.setSliderStyle (juce::Slider::LinearHorizontal); row.trimEnd.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.dest); row.dest.setTooltip ("Mixer destination");
            for (int ins = 0; ins < kNumInserts; ++ins) row.dest.addItem (ins == 0 ? "Master" : "Insert " + juce::String (ins), ins + 1);
            row.dest.setSelectedId (2);
            addAndMakeVisible (row.gain); row.gain.setTooltip ("Clip gain"); row.gain.setRange (0.0, 2.0, 0.01); row.gain.setValue (1.0);
            row.gain.setSliderStyle (juce::Slider::LinearHorizontal); row.gain.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.pan); row.pan.setTooltip ("Clip pan"); row.pan.setRange (-1.0, 1.0, 0.01); row.pan.setValue (0.0);
            row.pan.setSliderStyle (juce::Slider::LinearHorizontal); row.pan.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.fadeIn); row.fadeIn.setTooltip ("Fade in (seconds)"); row.fadeIn.setRange (0.0, 10.0, 0.01);
            row.fadeIn.setSliderStyle (juce::Slider::LinearHorizontal); row.fadeIn.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.fadeOut); row.fadeOut.setTooltip ("Fade out (seconds)"); row.fadeOut.setRange (0.0, 10.0, 0.01);
            row.fadeOut.setSliderStyle (juce::Slider::LinearHorizontal); row.fadeOut.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.pitch); row.pitch.setTooltip ("Pitch shift (semitones)"); row.pitch.setRange (-24.0, 24.0, 1.0);
            row.pitch.setSliderStyle (juce::Slider::LinearHorizontal); row.pitch.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.speed); row.speed.setTooltip ("Playback speed (changes pitch)"); row.speed.setRange (0.25, 4.0, 0.01); row.speed.setValue (1.0);
            row.speed.setSliderStyle (juce::Slider::LinearHorizontal); row.speed.setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            addAndMakeVisible (row.loop); row.loop.setButtonText ("Loop");
            row.load.onClick = [this, i] { chooseFile (i); };
            auto update = [this, i]
            {
                const auto& r = rows[(size_t) i];
                engine.setAudioClipSettings (i, (int) r.start.getValue(), r.dest.getSelectedId() - 1,
                                             (float) r.gain.getValue(), (float) r.trimStart.getValue(),
                                             (float) r.trimEnd.getValue(), (float) r.pan.getValue(),
                                             (float) r.fadeIn.getValue(), (float) r.fadeOut.getValue(),
                                             (float) r.pitch.getValue(), (float) r.speed.getValue(),
                                             r.loop.getToggleState());
            };
            row.start.onValueChange = update; row.trimStart.onValueChange = update; row.trimEnd.onValueChange = update;
            row.dest.onChange = update; row.gain.onValueChange = update; row.pan.onValueChange = update;
            row.fadeIn.onValueChange = update; row.fadeOut.onValueChange = update;
            row.pitch.onValueChange = update; row.speed.onValueChange = update; row.loop.onClick = update;
        }
        startTimerHz (2); setSize (1220, 1320);
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12); title.setBounds (r.removeFromTop (28)); r.removeFromTop (8);
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (38);
            row.load.setBounds (line.removeFromLeft (110)); line.removeFromLeft (8);
            row.name.setBounds (line.removeFromLeft (140)); line.removeFromLeft (6);
            row.start.setBounds (line.removeFromLeft (78)); line.removeFromLeft (6);
            row.trimStart.setBounds (line.removeFromLeft (82)); line.removeFromLeft (6);
            row.trimEnd.setBounds (line.removeFromLeft (82)); line.removeFromLeft (6);
            row.dest.setBounds (line.removeFromLeft (100)); line.removeFromLeft (6);
            row.gain.setBounds (line.removeFromLeft (78)); line.removeFromLeft (6);
            row.pan.setBounds (line.removeFromLeft (72)); line.removeFromLeft (5);
            row.fadeIn.setBounds (line.removeFromLeft (78)); line.removeFromLeft (5);
            row.fadeOut.setBounds (line.removeFromLeft (78)); line.removeFromLeft (5);
            row.pitch.setBounds (line.removeFromLeft (78)); line.removeFromLeft (5);
            row.speed.setBounds (line.removeFromLeft (78)); line.removeFromLeft (5);
            row.loop.setBounds (line.removeFromLeft (52));
            r.removeFromTop (4);
        }
    }

private:
    struct Row { juce::TextButton load; juce::Label name; juce::Slider start, trimStart, trimEnd, gain, pan, fadeIn, fadeOut, pitch, speed; juce::ToggleButton loop; juce::ComboBox dest; };
    void chooseFile (int slot)
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose audio clip", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        juce::Component::SafePointer<AudioClipRackComponent> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe, slot] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResult() == juce::File()) return;
                juce::String error;
                if (! safe->engine.loadAudioClip (slot, fc.getResult(), error))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Audio clip", error);
                safe->refresh();
            });
    }
    void refresh()
    {
        for (int i = 0; i < AudioClipStore::numClips; ++i)
        {
            const auto info = engine.getAudioClipInfo (i);
            auto& row = rows[(size_t) i];
            row.name.setText (info.loaded ? info.fileName : "Empty slot", juce::dontSendNotification);
            row.start.setValue (info.startBar, juce::dontSendNotification);
            row.trimStart.setValue (info.trimStartSeconds, juce::dontSendNotification);
            row.trimEnd.setValue (info.trimEndSeconds, juce::dontSendNotification);
            row.dest.setSelectedId (info.destinationInsert + 1, juce::dontSendNotification);
            row.gain.setValue (info.gain, juce::dontSendNotification);
            row.pan.setValue (info.pan, juce::dontSendNotification);
            row.fadeIn.setValue (info.fadeInSeconds, juce::dontSendNotification);
            row.fadeOut.setValue (info.fadeOutSeconds, juce::dontSendNotification);
            row.pitch.setValue (info.pitchSemitones, juce::dontSendNotification);
            row.speed.setValue (info.speed, juce::dontSendNotification);
            row.loop.setToggleState (info.loop, juce::dontSendNotification);
        }
    }
    void timerCallback() override { refresh(); }
    AudioEngine& engine;
    juce::Label title;
    std::array<Row, AudioClipStore::numClips> rows;
    std::unique_ptr<juce::FileChooser> chooser;
};

class AudioClipRackWindow final : public juce::DocumentWindow
{
public:
    explicit AudioClipRackWindow (AudioEngine& e)
        : juce::DocumentWindow ("MiniDAW — Audio Clips", theme::background,
                               juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true); setContentOwned (new AudioClipRackComponent (e), true);
        setResizable (true, true); centreWithSize (1240, 900); setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

class SynthSettingsComponent final : public juce::Component
{
public:
    explicit SynthSettingsComponent (SequencerModel& m) : model (m)
    {
        addAndMakeVisible (title); title.setText ("Built-in Poly Synth", juce::dontSendNotification);
        title.setFont (juce::Font (18.0f, juce::Font::bold));
        addAndMakeVisible (waveform);
        addAndMakeVisible (padPreset); padPreset.setButtonText ("Pad preset");
        addAndMakeVisible (pluckPreset); pluckPreset.setButtonText ("Pluck preset");
        addAndMakeVisible (organPreset); organPreset.setButtonText ("Organ preset");
        padPreset.onClick = [this] { setPreset (0.35f, 0.9f, 0.75f, 1.8f, 4200.0f, 0); };
        pluckPreset.onClick = [this] { setPreset (0.001f, 0.18f, 0.0f, 0.12f, 14000.0f, 1); };
        organPreset.onClick = [this] { setPreset (0.008f, 0.08f, 0.92f, 0.08f, 10000.0f, 2); };
        waveform.addItemList (juce::StringArray { "Sine", "Saw", "Square", "Triangle" }, 1);
        waveform.setSelectedId (model.synthWaveform.load() + 1);
        waveform.onChange = [this] { model.synthWaveform.store (waveform.getSelectedId() - 1); };
        addSlider (attackLabel, attack, "Attack (seconds)", 0.001, 2.0, model.synthAttack.load(),
                   [this] (double v) { model.synthAttack.store ((float) v); });
        addSlider (decayLabel, decay, "Decay (seconds)", 0.001, 2.0, model.synthDecay.load(),
                   [this] (double v) { model.synthDecay.store ((float) v); });
        addSlider (sustainLabel, sustain, "Sustain", 0.0, 1.0, model.synthSustain.load(),
                   [this] (double v) { model.synthSustain.store ((float) v); });
        addSlider (releaseLabel, release, "Release (seconds)", 0.005, 5.0, model.synthRelease.load(),
                   [this] (double v) { model.synthRelease.store ((float) v); });
        addSlider (cutoffLabel, cutoff, "Low-pass cutoff (Hz)", 30.0, 20000.0, model.synthCutoff.load(),
                   [this] (double v) { model.synthCutoff.store ((float) v); });
        setSize (480, 410);
    }
    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        title.setBounds (r.removeFromTop (30)); r.removeFromTop (10);
        waveform.setBounds (r.removeFromTop (32)); r.removeFromTop (6);
        auto presets = r.removeFromTop (28);
        padPreset.setBounds (presets.removeFromLeft (110)); presets.removeFromLeft (6);
        pluckPreset.setBounds (presets.removeFromLeft (110)); presets.removeFromLeft (6);
        organPreset.setBounds (presets.removeFromLeft (110)); r.removeFromTop (6);
        attackLabel.setBounds (r.removeFromTop (20)); attack.setBounds (r.removeFromTop (32));
        decayLabel.setBounds (r.removeFromTop (20)); decay.setBounds (r.removeFromTop (32));
        sustainLabel.setBounds (r.removeFromTop (20)); sustain.setBounds (r.removeFromTop (32));
        releaseLabel.setBounds (r.removeFromTop (20)); release.setBounds (r.removeFromTop (32));
        cutoffLabel.setBounds (r.removeFromTop (20)); cutoff.setBounds (r.removeFromTop (32));
    }
private:
    void setPreset (float a, float d, float s, float r, float c, int wave)
    {
        model.synthAttack.store (a); model.synthDecay.store (d); model.synthSustain.store (s);
        model.synthRelease.store (r); model.synthCutoff.store (c); model.synthWaveform.store (wave);
        attack.setValue (a, juce::dontSendNotification); decay.setValue (d, juce::dontSendNotification);
        sustain.setValue (s, juce::dontSendNotification); release.setValue (r, juce::dontSendNotification);
        cutoff.setValue (c, juce::dontSendNotification); waveform.setSelectedId (wave + 1, juce::dontSendNotification);
    }
    void addSlider (juce::Label& label, juce::Slider& slider, const juce::String& text,
                    double lo, double hi, double value, std::function<void(double)> callback)
    {
        addAndMakeVisible (label); label.setText (text, juce::dontSendNotification);
        addAndMakeVisible (slider); slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 22);
        slider.setRange (lo, hi, 0.001); slider.setValue (value, juce::dontSendNotification);
        auto* sliderPtr = &slider;
        slider.onValueChange = [sliderPtr, callback] { callback (sliderPtr->getValue()); };
    }
    SequencerModel& model;
    juce::Label title, attackLabel, decayLabel, sustainLabel, releaseLabel, cutoffLabel;
    juce::ComboBox waveform;
    juce::TextButton padPreset, pluckPreset, organPreset;
    juce::Slider attack, decay, sustain, release, cutoff;
};

class SynthSettingsWindow final : public juce::DocumentWindow
{
public:
    explicit SynthSettingsWindow (SequencerModel& m)
        : juce::DocumentWindow ("MiniDAW — Synth Patch", theme::background,
                               juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true); setContentOwned (new SynthSettingsComponent (m), true);
        setResizable (true, true); centreWithSize (500, 440); setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

class SamplerRackComponent final : public juce::Component
{
public:
    explicit SamplerRackComponent (AudioEngine& e) : engine (e)
    {
        addAndMakeVisible (title); title.setText ("Key-mapped Sampler — 8 one-shot sample slots", juce::dontSendNotification);
        title.setFont (juce::Font (18.0f, juce::Font::bold));
        for (int i = 0; i < SampleBank::numSlots; ++i)
        {
            auto& row = rows[(size_t) i];
            addAndMakeVisible (row.load); row.load.setButtonText ("Load sample " + juce::String (i + 1));
            addAndMakeVisible (row.name);
            addAndMakeVisible (row.root);
            for (int note = 0; note < 128; ++note)
                row.root.addItem (juce::MidiMessage::getMidiNoteName (note, true, true, 5), note + 1);
            addAndMakeVisible (row.clear); row.clear.setButtonText ("Clear");
            row.load.onClick = [this, i] { chooseSample (i); };
            row.root.onChange = [this, i] { engine.setSamplerRootNote (i, rows[(size_t) i].root.getSelectedId() - 1); };
            row.clear.onClick = [this, i] { engine.clearSamplerSample (i); refresh(); };
        }
        refresh(); setSize (720, 390);
    }
    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        title.setBounds (r.removeFromTop (30)); r.removeFromTop (10);
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (34);
            row.load.setBounds (line.removeFromLeft (135)); line.removeFromLeft (8);
            row.name.setBounds (line.removeFromLeft (205)); line.removeFromLeft (8);
            row.root.setBounds (line.removeFromLeft (200)); line.removeFromLeft (8);
            row.clear.setBounds (line.removeFromLeft (72));
            r.removeFromTop (5);
        }
    }
private:
    struct Row { juce::TextButton load, clear; juce::Label name; juce::ComboBox root; };
    void chooseSample (int slot)
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose sampler sample", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        juce::Component::SafePointer<SamplerRackComponent> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe, slot] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResult() == juce::File()) return;
                juce::String error;
                if (! safe->engine.loadSamplerSample (slot, fc.getResult(), error))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Sampler", error);
                safe->refresh();
            });
    }
    void refresh()
    {
        for (int i = 0; i < SampleBank::numSlots; ++i)
        {
            const auto info = engine.getSamplerInfo (i);
            rows[(size_t) i].name.setText (info.loaded ? info.fileName : "Empty", juce::dontSendNotification);
            rows[(size_t) i].root.setSelectedId (info.rootNote + 1, juce::dontSendNotification);
        }
    }
    AudioEngine& engine;
    juce::Label title;
    std::array<Row, SampleBank::numSlots> rows;
    std::unique_ptr<juce::FileChooser> chooser;
};

class SamplerRackWindow final : public juce::DocumentWindow
{
public:
    explicit SamplerRackWindow (AudioEngine& e)
        : juce::DocumentWindow ("MiniDAW — Sampler", theme::background,
                               juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true); setContentOwned (new SamplerRackComponent (e), true);
        setResizable (true, true); centreWithSize (740, 420); setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};


class ExportMasteringWindow final : public juce::DocumentWindow
{
    class Panel final : public juce::Component
    {
    public:
        Panel (AudioEngine& e, juce::AudioDeviceManager& dm) : engine (e), deviceManager (dm)
        {
            addAndMakeVisible (scope); scope.addItem ("Full song", 1); scope.addItem ("Selected pattern", 2); scope.setSelectedId (1);
            addAndMakeVisible (format); format.addItem ("WAV", 1); format.addItem ("FLAC", 2); format.addItem ("MP3 (external encoder required)", 3); format.setSelectedId (1);
            addAndMakeVisible (rate); rate.addItem ("44.1 kHz", 1); rate.addItem ("48 kHz", 2); rate.addItem ("96 kHz", 3); rate.setSelectedId (1);
            addAndMakeVisible (depth); depth.addItem ("16-bit", 1); depth.addItem ("24-bit", 2); depth.addItem ("32-bit float (WAV)", 3); depth.setSelectedId (2);
            addAndMakeVisible (channels); channels.addItem ("Stereo", 1); channels.addItem ("Mono", 2); channels.setSelectedId (1);
            addAndMakeVisible (normalize); normalize.setButtonText ("Peak normalize");
            addAndMakeVisible (ceiling); ceiling.setRange (-12.0, 0.0, 0.1); ceiling.setValue (-1.0); ceiling.setTextValueSuffix (" dBFS ceiling");
            addAndMakeVisible (exportButton); exportButton.setButtonText ("Export full song…");
            addAndMakeVisible (status); status.setText ("LUFS / true-peak / spectrum analysis are not yet connected to the export signal path.", juce::dontSendNotification);
            exportButton.onClick = [this] { beginExport(); };
            setSize (460, 330);
        }
        void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            scope.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            format.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            rate.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            depth.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            channels.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
            auto row = r.removeFromTop (28); normalize.setBounds (row.removeFromLeft (160)); ceiling.setBounds (row);
            r.removeFromTop (8); exportButton.setBounds (r.removeFromTop (32));
            r.removeFromTop (6); status.setBounds (r);
        }
    private:
        void beginExport()
        {
            const juce::String ext = format.getSelectedId() == 2 ? "*.flac" : (format.getSelectedId() == 3 ? "*.mp3" : "*.wav");
            if (format.getSelectedId() == 3)
            { status.setText ("MP3 export unavailable: add a licensed LAME/MP3 encoder to the build.", juce::dontSendNotification); return; }
            const auto suggested = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                      .getChildFile ("MiniDAW-Master.wav");
            auto chooser = std::make_shared<juce::FileChooser> ("Export mastered mix", suggested.withFileExtension (ext.substring (1)), ext);
            auto safe = juce::Component::SafePointer<Panel> (this);
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                [safe, chooser] (const juce::FileChooser& fc)
                {
                    if (safe == nullptr || fc.getResult() == juce::File()) return;
                    AudioExportOptions opts;
                    opts.sampleRate = safe->rate.getSelectedId() == 1 ? 44100.0 : (safe->rate.getSelectedId() == 2 ? 48000.0 : 96000.0);
                    opts.bitDepth = safe->depth.getSelectedId() == 1 ? 16 : (safe->depth.getSelectedId() == 3 ? 32 : 24);
                    opts.mono = safe->channels.getSelectedId() == 2;
                    opts.selectedPattern = safe->scope.getSelectedId() == 2;
                    opts.normalize = safe->normalize.getToggleState();
                    opts.normalizeCeilingDb = (float) safe->ceiling.getValue();
                    safe->deviceManager.removeAudioCallback (&safe->engine);
                    juce::String report;
                    const bool ok = safe->engine.renderSongToFile (fc.getResult(), report, opts);
                    safe->deviceManager.addAudioCallback (&safe->engine);
                    safe->status.setText (report, juce::dontSendNotification);
                    juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                            "Export", report);
                });
        }
        AudioEngine& engine; juce::AudioDeviceManager& deviceManager;
        juce::ComboBox scope, format, rate, depth, channels;
        juce::ToggleButton normalize;
        juce::Slider ceiling;
        juce::TextButton exportButton;
        juce::Label status;
    };
public:
    ExportMasteringWindow (AudioEngine& e, juce::AudioDeviceManager& dm)
        : juce::DocumentWindow ("MiniDAW — Professional Export & Mastering", theme::background,
                                juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true); setContentOwned (new Panel (e, dm), true);
        setResizable (true, true); centreWithSize (480, 370); setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

} // namespace daw
