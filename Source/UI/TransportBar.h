#pragma once
#include "Theme.h"

namespace daw
{
class TransportBar : public juce::Component, private juce::Timer
{
public:
    explicit TransportBar (SequencerModel& m) : model (m)
    {
        playBtn.setClickingTogglesState (false);
        playBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2ea043));
        playBtn.onClick = [this] { model.playing.store (true); };

        stopBtn.onClick = [this] { model.playing.store (false); };

        songBtn.setClickingTogglesState (true);
        songBtn.setColour (juce::TextButton::buttonOnColourId, theme::accent);
        songBtn.onClick = [this] { model.songMode.store (songBtn.getToggleState()); };

        for (int p = 0; p < kNumPatterns; ++p)
            patternBox.addItem ("Pattern " + juce::String (p + 1), p + 1);
        patternBox.setSelectedId (model.currentPattern.load() + 1, juce::dontSendNotification);
        patternBox.onChange = [this] { model.currentPattern.store (patternBox.getSelectedId() - 1); };

        bpm.setSliderStyle (juce::Slider::IncDecButtons);
        bpm.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 28);
        bpm.setRange (30.0, 300.0, 1.0);
        bpm.setTextValueSuffix (" BPM");
        bpm.setValue (model.bpm.load(), juce::dontSendNotification);
        bpm.onValueChange = [this] { model.setBpm ((float) bpm.getValue()); };

        for (juce::Component* c : { (juce::Component*) &playBtn,  (juce::Component*) &stopBtn,
                                    (juce::Component*) &songBtn,  (juce::Component*) &bpm,
                                    (juce::Component*) &patternBox })
            addAndMakeVisible (c);

        startTimerHz (10);
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 10);
        playBtn.setBounds (r.removeFromLeft (80));     r.removeFromLeft (8);
        stopBtn.setBounds (r.removeFromLeft (80));     r.removeFromLeft (16);
        songBtn.setBounds (r.removeFromLeft (64));     r.removeFromLeft (16);
        bpm.setBounds (r.removeFromLeft (180));        r.removeFromLeft (16);
        patternBox.setBounds (r.removeFromLeft (130));
    }

private:
    void timerCallback() override
    {
        playBtn.setToggleState (model.playing.load(), juce::dontSendNotification);

        const bool song = model.songMode.load();
        songBtn.setToggleState (song, juce::dontSendNotification);
        songBtn.setButtonText (song ? "SONG" : "PAT");

        patternBox.setSelectedId (model.currentPattern.load() + 1, juce::dontSendNotification);

        if (std::abs (bpm.getValue() - (double) model.bpm.load()) > 0.5 && ! bpm.isMouseButtonDown())
            bpm.setValue (model.bpm.load(), juce::dontSendNotification);
    }

    SequencerModel& model;
    juce::TextButton playBtn { "Play" }, stopBtn { "Stop" }, songBtn { "PAT" };
    juce::ComboBox patternBox;
    juce::Slider bpm;
};
}
