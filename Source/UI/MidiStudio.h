#pragma once
#include "../AudioEngine.h"
#include "Theme.h"
#include <map>

namespace daw
{
/** Windows-first MIDI capture and pattern conversion panel.
    MIDI callbacks only enqueue events in AudioEngine; this component consumes them on the UI thread. */
class MidiStudioComponent final : public juce::Component, private juce::Timer
{
public:
    MidiStudioComponent (SequencerModel& m, AudioEngine& e, juce::AudioDeviceManager& dm)
        : model (m), engine (e), deviceManager (dm)
    {
        addAndMakeVisible (title);
        title.setText ("Tank-G / USB MIDI Studio", juce::dontSendNotification);
        title.setFont (juce::Font (19.0f, juce::Font::bold));

        addAndMakeVisible (deviceLabel); deviceLabel.setText ("MIDI input", juce::dontSendNotification);
        addAndMakeVisible (deviceBox);
        addAndMakeVisible (refreshButton); refreshButton.setButtonText ("Refresh");
        refreshButton.onClick = [this] { refreshDevices(); };
        addAndMakeVisible (enableButton); enableButton.setButtonText ("Enable selected input");
        enableButton.onClick = [this] { enableSelectedDevice(); };

        addAndMakeVisible (patternLabel); patternLabel.setText ("Destination pattern", juce::dontSendNotification);
        addAndMakeVisible (patternBox);
        for (int i = 0; i < kNumPatterns; ++i) patternBox.addItem ("Pattern " + juce::String (i + 1), i + 1);
        patternBox.setSelectedId (model.currentPattern.load() + 1);

        addAndMakeVisible (quantizeLabel); quantizeLabel.setText ("Quantize", juce::dontSendNotification);
        addAndMakeVisible (quantizeBox);
        quantizeBox.addItem ("1/16", 1); quantizeBox.addItem ("1/8", 2); quantizeBox.addItem ("1/4", 4);
        quantizeBox.setSelectedId (1);

        addAndMakeVisible (laneLabel); laneLabel.setText ("CC automation lane", juce::dontSendNotification);
        addAndMakeVisible (laneBox);
        for (int i = 0; i < kAutomationLanes; ++i) laneBox.addItem ("Lane " + juce::String (i + 1), i + 1);
        laneBox.setSelectedId (1);

        addAndMakeVisible (trackLabel); trackLabel.setText ("CC target track", juce::dontSendNotification);
        addAndMakeVisible (trackBox);
        for (int i = 0; i < kNumTracks; ++i) trackBox.addItem (kTrackNames[i], i + 1);
        trackBox.setSelectedId (4);

        addAndMakeVisible (recordButton); recordButton.setButtonText ("Start MIDI Capture");
        recordButton.onClick = [this] { setRecording (! recording); };
        addAndMakeVisible (clearButton); clearButton.setButtonText ("Clear destination pattern");
        clearButton.onClick = [this] { clearDestinationPattern(); };

        addAndMakeVisible (learnChannel); learnChannel.addItem("Omni",1); for(int ch=1;ch<=16;++ch)learnChannel.addItem("Ch "+juce::String(ch),ch+1); learnChannel.setSelectedId(1);
        addAndMakeVisible (learnCC); learnCC.setRange(0,127,1); learnCC.setValue(1); learnCC.setTextBoxStyle(juce::Slider::TextBoxRight,false,42,20);
        addAndMakeVisible (learnTarget); learnTarget.addItem("Track gain",1); learnTarget.addItem("Mixer insert gain",2); learnTarget.setSelectedId(1);
        addAndMakeVisible (learnIndex); for(int i=0;i<kNumTracks;++i)learnIndex.addItem("Track "+juce::String(i+1),i+1); learnIndex.setSelectedId(1);
        learnTarget.onChange=[this]{ learnIndex.clear(); const bool inserts=learnTarget.getSelectedId()==2; const int count=inserts?kNumInserts:kNumTracks; for(int i=0;i<count;++i)learnIndex.addItem((inserts?"Insert ":"Track ")+juce::String(i+1),i+1); learnIndex.setSelectedId(1); };
        addAndMakeVisible (learnButton); learnButton.setButtonText("Bind MIDI CC"); learnButton.onClick=[this]{ const int ch=learnChannel.getSelectedId()-1; const int type=learnTarget.getSelectedId()-1; const int idx=learnIndex.getSelectedId()-1; const bool ok=engine.midiLearn().bind(0,ch,(int)learnCC.getValue(),type,idx); status.setText(ok?"MIDI Learn binding saved to slot 1. Incoming CC now controls the selected gain.":"Could not create MIDI Learn binding.",juce::dontSendNotification); };

        addAndMakeVisible (status);
        status.setText ("Connect Tank-G by USB, then refresh and enable its MIDI input.", juce::dontSendNotification);
        addAndMakeVisible (log);
        log.setMultiLine (true); log.setReadOnly (true); log.setScrollbarsShown (true);
        log.setText ("Incoming note events become piano-roll notes.\nIncoming CC events can be recorded as 16-step track-gain automation.\n", juce::dontSendNotification);

        refreshDevices();
        setSize (760, 500);
        startTimerHz (30);
    }

    ~MidiStudioComponent() override { setRecording (false); }

    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        title.setBounds (r.removeFromTop (30)); r.removeFromTop (8);
        auto row = r.removeFromTop (30);
        deviceLabel.setBounds (row.removeFromLeft (90)); deviceBox.setBounds (row.removeFromLeft (330));
        row.removeFromLeft (6); refreshButton.setBounds (row.removeFromLeft (80)); row.removeFromLeft (6); enableButton.setBounds (row);
        r.removeFromTop (10);
        row = r.removeFromTop (30);
        patternLabel.setBounds (row.removeFromLeft (125)); patternBox.setBounds (row.removeFromLeft (125)); row.removeFromLeft (14);
        quantizeLabel.setBounds (row.removeFromLeft (65)); quantizeBox.setBounds (row.removeFromLeft (90)); row.removeFromLeft (14);
        laneLabel.setBounds (row.removeFromLeft (112)); laneBox.setBounds (row.removeFromLeft (85));
        r.removeFromTop (6);
        row = r.removeFromTop (30);
        trackLabel.setBounds (row.removeFromLeft (125)); trackBox.setBounds (row.removeFromLeft (125));
        row.removeFromLeft (12); recordButton.setBounds (row.removeFromLeft (170)); row.removeFromLeft (8); clearButton.setBounds (row);
        r.removeFromTop (8);
        row = r.removeFromTop (30); learnChannel.setBounds(row.removeFromLeft(90)); row.removeFromLeft(5); learnCC.setBounds(row.removeFromLeft(100)); row.removeFromLeft(5); learnTarget.setBounds(row.removeFromLeft(150)); row.removeFromLeft(5); learnIndex.setBounds(row.removeFromLeft(110)); row.removeFromLeft(5); learnButton.setBounds(row);
        r.removeFromTop (6); status.setBounds (r.removeFromTop (24)); r.removeFromTop (4); log.setBounds (r);
    }

private:
    struct ActiveNote { double startTime = 0.0; int velocity = 100; };

    void refreshDevices()
    {
        const auto devices = juce::MidiInput::getAvailableDevices();
        const auto previous = selectedIdentifier;
        deviceBox.clear (juce::dontSendNotification);
        deviceIdentifiers.clear();
        int selected = 0;
        for (int i = 0; i < devices.size(); ++i)
        {
            deviceIdentifiers.add (devices.getReference (i).identifier);
            deviceBox.addItem (devices.getReference (i).name, i + 1);
            if (devices.getReference (i).identifier == previous) selected = i + 1;
        }
        if (selected == 0 && ! devices.isEmpty()) selected = 1;
        if (selected > 0) deviceBox.setSelectedId (selected, juce::dontSendNotification);
        selectedIdentifier = selected > 0 ? deviceIdentifiers[selected - 1] : juce::String();
        status.setText (devices.isEmpty() ? "No MIDI input devices detected. Check the USB cable and Windows device enumeration."
                                         : juce::String (devices.size()) + " MIDI input device(s) detected.", juce::dontSendNotification);
    }

    void enableSelectedDevice()
    {
        const int index = deviceBox.getSelectedId() - 1;
        if (! juce::isPositiveAndBelow (index, deviceIdentifiers.size()))
        {
            status.setText ("Select a MIDI input first.", juce::dontSendNotification);
            return;
        }
        selectedIdentifier = deviceIdentifiers[index];
        deviceManager.setMidiInputDeviceEnabled (selectedIdentifier, true);
        status.setText ("Enabled: " + deviceBox.getText() + ". MIDI input is routed to the hosted instrument and capture queue.", juce::dontSendNotification);
    }

    void setRecording (bool shouldRecord)
    {
        if (shouldRecord && selectedIdentifier.isEmpty())
        {
            status.setText ("Choose and enable a MIDI input before recording.", juce::dontSendNotification);
            return;
        }
        recording = shouldRecord;
        if (recording)
        {
            // Discard events queued before the user pressed Record.
            engine.drainCapturedMidiEvents (pendingEvents);
            recordingStart = juce::Time::getMillisecondCounterHiRes() * 0.001;
            recordedNotes = 0; recordedCC = 0;
            activeNotes.clear();
            recordButton.setButtonText ("Stop MIDI Capture");
            status.setText ("Recording MIDI into " + patternBox.getText() + "...", juce::dontSendNotification);
        }
        else
        {
            closeOpenNotes (recordingStart + 0.001);
            recordButton.setButtonText ("Start MIDI Capture");
            status.setText ("Capture stopped. Recorded " + juce::String (recordedNotes) + " note(s) and "
                            + juce::String (recordedCC) + " CC point(s).", juce::dontSendNotification);
        }
    }

    int quantizedStep (double timeSeconds) const
    {
        const double secondsPerStep = 60.0 / juce::jlimit (30.0, 300.0, (double) model.bpm.load()) * 0.25;
        const int quantum = juce::jmax (1, quantizeBox.getSelectedId());
        const int raw = (int) std::llround ((timeSeconds - recordingStart) / secondsPerStep);
        const int snapped = (int) std::llround ((double) raw / quantum) * quantum;
        return ((snapped % kNumSteps) + kNumSteps) % kNumSteps;
    }

    void finishNote (int key, double endTime)
    {
        const auto it = activeNotes.find (key);
        if (it == activeNotes.end()) return;
        const int channel = key / 128;
        const int pitch = key % 128;
        const double secondsPerStep = 60.0 / juce::jlimit (30.0, 300.0, (double) model.bpm.load()) * 0.25;
        const double rawDuration = juce::jmax (secondsPerStep, endTime - it->second.startTime);
        const int length = juce::jlimit (1, kNumSteps, (int) std::llround (rawDuration / secondsPerStep));
        const int startStep = quantizedStep (it->second.startTime);
        const int velocity = it->second.velocity;
        auto& pattern = model.patterns[(size_t) (patternBox.getSelectedId() - 1)];
        if (pattern.addPolyNote (startStep, pitch, length, velocity) >= 0)
            ++recordedNotes;
        activeNotes.erase (it);
        juce::ignoreUnused (channel);
    }

    void closeOpenNotes (double endTime)
    {
        std::vector<int> keys;
        keys.reserve (activeNotes.size());
        for (const auto& item : activeNotes) keys.push_back (item.first);
        for (const int key : keys) finishNote (key, endTime);
    }

    void clearDestinationPattern()
    {
        if (recording) setRecording (false);
        const int index = patternBox.getSelectedId() - 1;
        if (juce::isPositiveAndBelow (index, kNumPatterns))
        {
            model.patterns[(size_t) index].clear();
            status.setText ("Cleared " + patternBox.getText() + ".", juce::dontSendNotification);
        }
    }

    void timerCallback() override
    {
        engine.drainCapturedMidiEvents (pendingEvents);
        if (! recording) return;
        for (const auto& event : pendingEvents)
        {
            const int key = event.channel * 128 + event.data1;
            if (event.type == CapturedMidiEvent::Type::noteOn)
                activeNotes[key] = { event.timeSeconds, event.data2 };
            else if (event.type == CapturedMidiEvent::Type::noteOff)
                finishNote (key, event.timeSeconds);
            else if (event.type == CapturedMidiEvent::Type::controller)
            {
                const int laneIndex = juce::jlimit (0, kAutomationLanes - 1, laneBox.getSelectedId() - 1);
                auto& lane = model.automation[(size_t) laneIndex];
                lane.targetTrack.store (juce::jlimit (0, kNumTracks - 1, trackBox.getSelectedId() - 1));
                lane.values[(size_t) quantizedStep (event.timeSeconds)].store ((float) event.data2 / 127.0f);
                lane.enabled.store (true);
                ++recordedCC;
            }
            else if (event.type == CapturedMidiEvent::Type::programChange)
                status.setText ("Program change received: " + juce::String (event.data1 + 1), juce::dontSendNotification);
        }
        if (! pendingEvents.empty())
            log.setText ("Captured notes: " + juce::String (recordedNotes) + "\nCC automation points: "
                         + juce::String (recordedCC) + "\nCC messages are currently written to the selected 16-step track-gain automation lane.",
                         juce::dontSendNotification);
    }

    SequencerModel& model;
    AudioEngine& engine;
    juce::AudioDeviceManager& deviceManager;
    juce::Label title, deviceLabel, patternLabel, quantizeLabel, laneLabel, trackLabel, status;
    juce::ComboBox deviceBox, patternBox, quantizeBox, laneBox, trackBox;
    juce::TextButton refreshButton, enableButton, recordButton, clearButton;
    juce::TextEditor log;
    juce::ComboBox learnChannel, learnTarget, learnIndex;
    juce::Slider learnCC;
    juce::TextButton learnButton;
    juce::StringArray deviceIdentifiers;
    juce::String selectedIdentifier;
    std::vector<CapturedMidiEvent> pendingEvents;
    std::map<int, ActiveNote> activeNotes;
    double recordingStart = 0.0;
    int recordedNotes = 0, recordedCC = 0;
    bool recording = false;
};

class MidiStudioWindow final : public juce::DocumentWindow
{
public:
    MidiStudioWindow (SequencerModel& model, AudioEngine& engine, juce::AudioDeviceManager& devices)
        : juce::DocumentWindow ("MiniDAW — Tank-G MIDI Studio", theme::background,
                               juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new MidiStudioComponent (model, engine, devices), true);
        setResizable (true, true); centreWithSize (780, 500); setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};
} // namespace daw
