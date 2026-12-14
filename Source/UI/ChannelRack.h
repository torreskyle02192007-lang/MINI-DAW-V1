#pragma once
#include "Theme.h"

namespace daw
{
/** One custom-painted grid for all 4x16 cells of the selected pattern.
    Rows 0-2 are drum steps; row 3 shows the bass line (edit pitch/length in the piano roll). */
class StepGrid : public juce::Component
{
public:
    explicit StepGrid (SequencerModel& m) : model (m) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        const auto& P = model.patterns[(size_t) model.currentPattern.load()];
        const int cur = model.currentStep.load (std::memory_order_relaxed);
        const float colW = (float) getWidth()  / (float) kNumSteps;
        const float rowH = (float) getHeight() / (float) kNumTracks;

        for (int row = 0; row < kNumTracks; ++row)
            for (int col = 0; col < kNumSteps; ++col)
            {
                auto r = juce::Rectangle<float> (col * colW, row * rowH, colW, rowH).reduced (3.0f);
                const bool on = P.stepOn (row, col);

                g.setColour (on ? theme::trackColours[row] : ((col / 4) % 2 == 0 ? theme::cellOffA : theme::cellOffB));
                g.fillRoundedRectangle (r, 4.0f);

                if (on && row == kNumDrums)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.65f));
                    g.setFont (11.0f);
                    g.drawText (juce::MidiMessage::getMidiNoteName (P.bassNote[(size_t) col].load(), true, true, 5),
                                r, juce::Justification::centred);
                }
                if (col == cur)
                {
                    g.setColour (juce::Colours::white.withAlpha (on ? 0.35f : 0.12f));
                    g.fillRoundedRectangle (r, 4.0f);
                }
            }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto c = cellAt (e.getPosition());
        if (c.x < 0) return;
        paintValue = ! model.patterns[(size_t) model.currentPattern.load()].stepOn (c.y, c.x);
        apply (c);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto c = cellAt (e.getPosition());
        if (c.x >= 0) apply (c);
    }

private:
    juce::Point<int> cellAt (juce::Point<int> p) const
    {
        if (! getLocalBounds().contains (p)) return { -1, -1 };
        return { juce::jlimit (0, kNumSteps  - 1, p.x * kNumSteps  / getWidth()),
                 juce::jlimit (0, kNumTracks - 1, p.y * kNumTracks / getHeight()) };
    }

    void apply (juce::Point<int> c)
    {
        auto& P = model.patterns[(size_t) model.currentPattern.load()];
        if (c.y < kNumDrums)
            P.drums[(size_t) c.y][(size_t) c.x].store (paintValue);
        else if (paintValue)
        {
            P.bassNote[(size_t) c.x].store (model.lastBassPitch.load());
            P.bassLen[(size_t) c.x].store (1);
        }
        else
            P.bassNote[(size_t) c.x].store (-1);
        repaint();
    }

    SequencerModel& model;
    bool paintValue = true;
};

class ChannelRack : public juce::Component, private juce::Timer
{
public:
    ChannelRack (SequencerModel& m, std::function<void()> onPianoRoll) : model (m), grid (m)
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& s = strips[(size_t) t];

            s.name.setText (kTrackNames[t], juce::dontSendNotification);
            s.name.setColour (juce::Label::textColourId, theme::trackColours[t]);

            s.mute.setClickingTogglesState (true);
            s.mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5484d));
            s.mute.onClick = [this, t] { model.tracks[(size_t) t].mute.store (strips[(size_t) t].mute.getToggleState()); };

            s.solo.setClickingTogglesState (true);
            s.solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd9b300));
            s.solo.onClick = [this, t] { model.tracks[(size_t) t].solo.store (strips[(size_t) t].solo.getToggleState()); };

            s.gain.setSliderStyle (juce::Slider::LinearHorizontal);
            s.gain.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.gain.setRange (0.0, 1.0, 0.001);
            s.gain.setDoubleClickReturnValue (true, 0.8);
            s.gain.onValueChange = [this, t] { model.tracks[(size_t) t].gain.store ((float) strips[(size_t) t].gain.getValue()); };

            for (int i = 0; i < kNumInserts; ++i) s.insert.addItem (insertName (i), i + 1);
            s.insert.onChange = [this, t] { model.tracks[(size_t) t].insert.store (strips[(size_t) t].insert.getSelectedId() - 1); };

            addAndMakeVisible (s.name); addAndMakeVisible (s.mute); addAndMakeVisible (s.solo);
            addAndMakeVisible (s.gain); addAndMakeVisible (s.insert);
        }

        strips[(size_t) kNumDrums].roll.onClick = std::move (onPianoRoll);
        addAndMakeVisible (strips[(size_t) kNumDrums].roll);

        addAndMakeVisible (grid);
        refresh();
        startTimerHz (30);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int rowH = r.getHeight() / kNumTracks;
        auto left = r.removeFromLeft (controlsW);
        grid.setBounds (r.removeFromTop (rowH * kNumTracks));

        for (auto& s : strips)
        {
            auto row = left.removeFromTop (rowH).reduced (8, 12);
            s.name.setBounds (row.removeFromLeft (56));
            s.mute.setBounds (row.removeFromLeft (30));  row.removeFromLeft (3);
            s.solo.setBounds (row.removeFromLeft (30));  row.removeFromLeft (6);
            s.roll.setBounds (row.removeFromRight (40)); row.removeFromRight (4);   // only visible on the bass row
            s.insert.setBounds (row.removeFromRight (84)); row.removeFromRight (6);
            s.gain.setBounds (row);
        }
    }

private:
    void refresh()
    {
        for (size_t t = 0; t < (size_t) kNumTracks; ++t)
        {
            auto& s = strips[t];
            auto& ts = model.tracks[t];
            s.mute.setToggleState (ts.mute.load(), juce::dontSendNotification);
            s.solo.setToggleState (ts.solo.load(), juce::dontSendNotification);
            s.gain.setValue (ts.gain.load(), juce::dontSendNotification);
            s.insert.setSelectedId (ts.insert.load() + 1, juce::dontSendNotification);
        }
    }

    void timerCallback() override
    {
        grid.repaint();   // playhead + pattern switches
        const int rev = model.revision.load();
        if (rev != lastRevision) { lastRevision = rev; refresh(); }
    }

    struct Strip
    {
        juce::Label name;
        juce::TextButton mute { "M" }, solo { "S" }, roll { "Roll" };
        juce::Slider gain;
        juce::ComboBox insert;
    };

    static constexpr int controlsW = 360;
    SequencerModel& model;
    std::array<Strip, kNumTracks> strips;
    StepGrid grid;
    int lastRevision = -1;
};
}
