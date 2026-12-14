#pragma once
#include "Theme.h"
#include "MixerPanel.h"        // LevelMeter
#include "../AudioEngine.h"

namespace daw
{
inline const juce::Colour kRecordColour { 0xffff6ec7 };

/** Peak overview of the take. Reads only atomics, so it is safe while recording. */
class WaveformView : public juce::Component
{
public:
    explicit WaveformView (SequencerModel& m) : model (m) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        const float mid = (float) getHeight() * 0.5f;
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine ((int) mid, 0.0f, (float) getWidth());

        const int cap = model.takeCapacity.load();
        if (cap <= 0 || getWidth() <= 0) return;

        const int bs   = juce::jmax (1, cap / kWaveBuckets);
        const int used = juce::jlimit (0, kWaveBuckets, (model.takeLength.load() + bs - 1) / bs);
        if (used <= 0) return;

        g.setColour (kRecordColour);
        for (int x = 0; x < getWidth(); ++x)             // the take is stretched to fit the width
        {
            const int b = juce::jmin (used - 1, x * used / getWidth());
            const float h = juce::jmin (1.0f, model.wave[(size_t) b].load (std::memory_order_relaxed)) * (mid - 2.0f);
            g.drawVerticalLine (x, mid - h, mid + h);
        }
    }

private:
    SequencerModel& model;
};

class RecordPanel : public juce::Component, private juce::Timer
{
public:
    RecordPanel (SequencerModel& m, AudioEngine& e)
        : model (m), engine (e), inMeter (m.inputPeak), wave (m)
    {
        name.setText ("Audio", juce::dontSendNotification);
        name.setColour (juce::Label::textColourId, kRecordColour);

        armBtn.setClickingTogglesState (true);
        armBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5484d));
        armBtn.onClick = [this] { model.recordArmed.store (armBtn.getToggleState()); };

        monBtn.setClickingTogglesState (true);
        monBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2ea043));
        monBtn.onClick = [this] { model.monitor.store (monBtn.getToggleState()); };

        muteBtn.setClickingTogglesState (true);
        muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5484d));
        muteBtn.onClick = [this] { model.takeMute.store (muteBtn.getToggleState()); };

        clearBtn.onClick = [this] { if (! model.recording.load()) model.clearTake.store (true); };
        saveBtn.onClick  = [this] { saveTake(); };
        multiArmBtn.setClickingTogglesState (true);
        multiArmBtn.onClick = [this] { if (multiArmBtn.getToggleState()) engine.armMultiTrackRecording (true); else engine.stopMultiTrackRecording(); };
        multiSaveBtn.onClick = [this] { saveMultiTrackTake(); };

        gain.setSliderStyle (juce::Slider::LinearHorizontal);
        gain.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        gain.setRange (0.0, 1.0, 0.001);
        gain.setValue (model.takeGain.load(), juce::dontSendNotification);
        gain.setDoubleClickReturnValue (true, 0.9);
        gain.onValueChange = [this] { model.takeGain.store ((float) gain.getValue()); };

        trim.setSliderStyle (juce::Slider::LinearHorizontal);
        trim.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 20);
        trim.setRange (-100.0, 200.0, 1.0);
        trim.setTextValueSuffix (" ms");
        trim.setValue (0.0, juce::dontSendNotification);
        trim.setDoubleClickReturnValue (true, 0.0);
        trim.onValueChange = [this] { model.latencyTrimMs.store ((float) trim.getValue()); };
        trim.setTooltip ("Extra latency compensation. Raise it if the take plays late against the beat.");

        status.setColour (juce::Label::textColourId, juce::Colour (0xff9aa0ac));

        for (juce::Component* c : { (juce::Component*) &name,    (juce::Component*) &armBtn,
                                    (juce::Component*) &monBtn,  (juce::Component*) &muteBtn,
                                    (juce::Component*) &clearBtn,(juce::Component*) &saveBtn,
                                    (juce::Component*) &gain,    (juce::Component*) &trim,
                                    (juce::Component*) &status,  (juce::Component*) &inMeter,
                                    (juce::Component*) &multiArmBtn, (juce::Component*) &multiSaveBtn,
                                    (juce::Component*) &wave })
            addAndMakeVisible (c);

        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::background); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 4);
        auto left = r.removeFromLeft (390);

        auto top = left.removeFromTop (28);
        name.setBounds     (top.removeFromLeft (50));
        armBtn.setBounds   (top.removeFromLeft (40)); top.removeFromLeft (4);
        monBtn.setBounds   (top.removeFromLeft (40)); top.removeFromLeft (4);
        muteBtn.setBounds  (top.removeFromLeft (28)); top.removeFromLeft (4);
        clearBtn.setBounds (top.removeFromLeft (44)); top.removeFromLeft (4);
        saveBtn.setBounds  (top.removeFromLeft (44));
        top.removeFromLeft (4); multiArmBtn.setBounds (top.removeFromLeft (52));
        top.removeFromLeft (4); multiSaveBtn.setBounds (top.removeFromLeft (58));

        left.removeFromTop (4);
        gain.setBounds   (left.removeFromTop (22));  left.removeFromTop (3);
        trim.setBounds   (left.removeFromTop (22));  left.removeFromTop (3);
        status.setBounds (left.removeFromTop (20));

        inMeter.setBounds (r.removeFromLeft (14).reduced (0, 2));
        r.removeFromLeft (6);
        wave.setBounds (r);
    }

private:
    void saveMultiTrackTake()
    {
        chooser = std::make_unique<juce::FileChooser> ("Save multitrack input take",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("MiniDAW-Multitrack.wav"), "*.wav");
        juce::Component::SafePointer<RecordPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File()) return;
            if (! safe->engine.saveMultiTrackTake (fc.getResult()))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                    "Multitrack recording", "No completed multichannel take is available. Stop recording before saving.");
        });
    }

    void timerCallback() override
    {
        armBtn.setToggleState (model.recordArmed.load(), juce::dontSendNotification);   // engine auto-disarms
        multiArmBtn.setToggleState (engine.isMultiTrackRecording() || engine.isMultiTrackArmed(), juce::dontSendNotification);
        inMeter.tick();
        wave.repaint();

        const double secs = (double) model.takeLength.load() / juce::jmax (1.0, model.sampleRate.load());
        if      (model.recording.load())   status.setText ("Recording... " + juce::String (secs, 1) + " s", juce::dontSendNotification);
        else if (model.recordArmed.load()) status.setText ("Armed: press Play to record", juce::dontSendNotification);
        else if (secs > 0.0)               status.setText ("Take: " + juce::String (secs, 1) + " s", juce::dontSendNotification);
        else                               status.setText ("No take. Arm Rec, then press Play.", juce::dontSendNotification);
    }

    void saveTake()
    {
        if (model.takeLength.load() <= 0 || model.recording.load()) return;

        chooser = std::make_unique<juce::FileChooser> ("Save take as WAV",
                      juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("take.wav"),
                      "*.wav;*.aiff;*.aif;*.flac;*.ogg");

        juce::Component::SafePointer<RecordPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe == nullptr || f == juce::File()) return;
            if (! safe->engine.saveTake (f))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save take",
                    "Couldn't write that format. Try WAV, AIFF or FLAC.");
        });
    }

    SequencerModel& model;
    AudioEngine&    engine;

    juce::Label name { {}, "Audio" }, status;
    juce::TextButton armBtn { "Rec" }, monBtn { "Mon" }, muteBtn { "M" }, clearBtn { "Clear" }, saveBtn { "Save" },
                    multiArmBtn { "Multi" }, multiSaveBtn { "Save MT" };
    juce::Slider gain, trim;
    LevelMeter inMeter;
    WaveformView wave;
    std::unique_ptr<juce::FileChooser> chooser;
};
}
