#pragma once
#include "Theme.h"

namespace daw
{
class LevelMeter : public juce::Component
{
public:
    explicit LevelMeter (const std::atomic<float>& src, std::atomic<bool>* clipFlag = nullptr) : source (src), clip (clipFlag) {}

    void mouseDown (const juce::MouseEvent&) override { if (clip != nullptr) *clip = false; hold = 0.0f; }

    void tick()
    {
        hold = juce::jmax (source.load (std::memory_order_relaxed), hold * 0.985f);
        shown = juce::jmax (source.load (std::memory_order_relaxed), shown * 0.88f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0e1013));
        g.fillRoundedRectangle (b, 2.0f);

        const float db   = juce::Decibels::gainToDecibels (shown, -60.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, juce::jmap (db, -60.0f, 0.0f, 0.0f, 1.0f));
        const float h    = (b.getHeight() - 2.0f) * norm;

        g.setColour (norm > 0.92f ? juce::Colours::red : norm > 0.7f ? juce::Colours::yellow : juce::Colour (0xff2ea043));
        g.fillRect (juce::Rectangle<float> (b.getX() + 1.0f, b.getBottom() - 1.0f - h, b.getWidth() - 2.0f, h));
        const float peakNorm = juce::jlimit (0.0f, 1.0f, juce::Decibels::gainToDecibels (hold, -60.0f) / 60.0f + 1.0f);
        g.setColour (juce::Colours::white);
        g.fillRect (b.getX() + 1.0f, b.getBottom() - 2.0f - (b.getHeight() - 2.0f) * peakNorm, b.getWidth() - 2.0f, 1.0f);
        if (clip != nullptr && clip->load()) { g.setColour (juce::Colours::red); g.fillRect (b.withHeight (6.0f)); }
    }

private:
    const std::atomic<float>& source;
    float shown = 0.0f, hold = 0.0f;
    std::atomic<bool>* clip = nullptr;
};

/** FL-style mixer: Master + 7 inserts (fader, mute, meter). Click an insert's name to edit its
    4 effect slots on the right. Channels are routed to inserts from the channel rack. */
class MixerPanel : public juce::Component, private juce::Timer
{
public:
    explicit MixerPanel (SequencerModel& m) : model (m)
    {
        for (int i = 0; i < kNumInserts; ++i)
        {
            auto& s = strips[(size_t) i];

            s.name.setButtonText (i == 0 ? juce::String ("Master") : "Ins " + juce::String (i));
            s.name.setClickingTogglesState (true);
            s.name.setRadioGroupId (4242);
            s.name.setColour (juce::TextButton::buttonOnColourId, theme::accent);
            s.name.onClick = [this, i] { select (i); };

            s.mute.setClickingTogglesState (true);
            s.mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5484d));
            s.mute.onClick = [this, i] { model.inserts[(size_t) i].mute.store (strips[(size_t) i].mute.getToggleState()); };

            s.fader.setSliderStyle (juce::Slider::LinearVertical);
            s.fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.fader.setRange (0.0, 1.0, 0.001);
            s.fader.setDoubleClickReturnValue (true, 0.8);
            s.fader.onValueChange = [this, i] { model.inserts[(size_t) i].gain.store ((float) strips[(size_t) i].fader.getValue()); };

            s.meter = std::make_unique<LevelMeter> (model.inserts[(size_t) i].peak, &model.inserts[(size_t) i].clipped);

            holder.addAndMakeVisible (s.name); holder.addAndMakeVisible (s.mute);
            holder.addAndMakeVisible (s.fader); holder.addAndMakeVisible (*s.meter);
        }

        stripView.setViewedComponent (&holder, false); stripView.setScrollBarsShown (false, true);
        addAndMakeVisible (stripView);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &width, &key, &sendBox, &sendAmt, &chain }) addAndMakeVisible (c);
        for (auto* s : { &width, &sendAmt }) s->setSliderStyle (juce::Slider::LinearBar);
        width.setRange (0.0, 2.0, 0.01); width.setTextValueSuffix (" width");
        sendAmt.setRange (0.0, 1.0, 0.01); sendAmt.setTextValueSuffix (" send");
        width.onValueChange = [this] { model.inserts[(size_t) selected].width = (float) width.getValue(); };
        sendAmt.onValueChange = [this] { model.inserts[(size_t) selected].sendAmount = (float) sendAmt.getValue(); };
        key.onChange = [this] { model.inserts[(size_t) selected].sidechain = key.getSelectedId() - 1; };
        sendBox.onChange = [this] { model.inserts[(size_t) selected].sendTo = sendBox.getSelectedId() - 1; };
        chain.onClick = [this]
        {
            const int types[] = { kFxHighPass, kFxPeakingEQ, kFxMultiband, kFxStereoWidth, kFxCompressor };
            for (int k = 0; k < kSlotsPerInsert; ++k)
                SequencerModel::applyFxDefaults (model.inserts[0].slots[(size_t) k], k < 5 ? types[k] : kFxNone);
            model.inserts[0].slots[0].p1 = 30.0f;
            model.inserts[0].slots[4].p1 = -10.0f; model.inserts[0].slots[4].p2 = 2.0f;
            refreshSlots();
        };
        header.setColour (juce::Label::textColourId, theme::accent);
        addAndMakeVisible (header);
        addAndMakeVisible (copyChain); copyChain.setButtonText ("Copy FX");
        addAndMakeVisible (pasteChain); pasteChain.setButtonText ("Paste FX");
        copyChain.onClick = [this]
        {
            for (int k = 0; k < kSlotsPerInsert; ++k)
            {
                const auto& src = model.inserts[(size_t) selected].slots[(size_t) k];
                fxClipboard[(size_t) k] = { src.type.load(), src.p1.load(), src.p2.load(), src.mix.load(), src.p3.load() };
            }
            hasFxClipboard = true;
        };
        pasteChain.onClick = [this]
        {
            if (! hasFxClipboard) return;
            for (int k = 0; k < kSlotsPerInsert; ++k)
            {
                auto& dst = model.inserts[(size_t) selected].slots[(size_t) k];
                const auto& src = fxClipboard[(size_t) k];
                dst.type.store (src.type); dst.p1.store (src.p1); dst.p2.store (src.p2); dst.mix.store (src.mix); dst.p3.store (src.p3);
            }
            refreshSlots();
        };

        for (int k = 0; k < kSlotsPerInsert; ++k)
        {
            auto& row = rows[(size_t) k];
            for (int t = 0; t < kNumFxTypes; ++t) row.type.addItem (kFxNames[t], t + 1);

            row.type.onChange = [this, k]
            {
                auto& slot = model.inserts[(size_t) selected].slots[(size_t) k];
                SequencerModel::applyFxDefaults (slot, rows[(size_t) k].type.getSelectedId() - 1);
                refreshSlot (k);
            };
            row.p1.onValueChange  = [this, k] { model.inserts[(size_t) selected].slots[(size_t) k].p1.store  ((float) rows[(size_t) k].p1.getValue()); };
            row.p2.onValueChange  = [this, k] { model.inserts[(size_t) selected].slots[(size_t) k].p2.store  ((float) rows[(size_t) k].p2.getValue()); };
            row.mix.onValueChange = [this, k] { model.inserts[(size_t) selected].slots[(size_t) k].mix.store ((float) rows[(size_t) k].mix.getValue()); };

            row.p3.onValueChange = [this, k] { model.inserts[(size_t) selected].slots[(size_t) k].p3.store ((float) rows[(size_t) k].p3.getValue()); };
            addChildComponent (row.p3);
            for (juce::Slider* s : { &row.p1, &row.p2, &row.p3, &row.mix })
                s->setSliderStyle (juce::Slider::LinearBar);     // value text is drawn inside the bar

            addAndMakeVisible (row.type); addAndMakeVisible (row.p1);
            addAndMakeVisible (row.p2);   addAndMakeVisible (row.mix);
        }

        strips[0].name.setToggleState (true, juce::dontSendNotification);
        refreshAll();
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::background.darker (0.2f)); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        stripView.setBounds (r.removeFromLeft (juce::jmax (stripW * 3, r.getWidth() - 500)));
        holder.setSize (stripW * kNumInserts, stripView.getHeight() - stripView.getScrollBarThickness());
        auto area = holder.getLocalBounds();
        for (auto& s : strips)
        {
            auto col = area.removeFromLeft (stripW);
            s.name.setBounds (col.removeFromTop (24).reduced (2, 0));
            col.removeFromTop (3);
            s.mute.setBounds (col.removeFromTop (20).reduced (12, 0));
            auto m = col.reduced (6, 4);
            s.fader.setBounds (m.removeFromLeft (26));
            m.removeFromLeft (3);
            s.meter->setBounds (m.removeFromLeft (12));
        }

        r.removeFromLeft (12);
        auto headerRow = r.removeFromTop (26);
        header.setBounds (headerRow.removeFromLeft (juce::jmax (100, headerRow.getWidth() - 150)));
        headerRow.removeFromLeft (6); copyChain.setBounds (headerRow.removeFromLeft (68));
        headerRow.removeFromLeft (4); pasteChain.setBounds (headerRow.removeFromLeft (72));
        auto extra = r.removeFromTop (24).reduced (0, 2);
        const int part = extra.getWidth() / 5;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &width, &key, &sendBox, &sendAmt, &chain })
            c->setBounds (extra.removeFromLeft (part).reduced (2, 0));
        const int rowH = r.getHeight() / kSlotsPerInsert;
        for (auto& row : rows)
        {
            auto line = r.removeFromTop (rowH).reduced (0, 1);
            row.type.setBounds (line.removeFromLeft (104));
            line.removeFromLeft (6);
            const int w = line.getWidth() / 4;
            row.p1.setBounds  (line.removeFromLeft (w).reduced (2, 0));
            row.p2.setBounds  (line.removeFromLeft (w).reduced (2, 0));
            row.p3.setBounds  (line.removeFromLeft (w).reduced (2, 0));
            row.mix.setBounds (line.reduced (2, 0));
        }
    }

private:
    struct Strip
    {
        juce::TextButton name, mute { "M" };
        juce::Slider fader;
        std::unique_ptr<LevelMeter> meter;
    };

    struct FxClipboardSlot { int type = kFxNone; float p1 = 0.0f, p2 = 0.0f, mix = 1.0f, p3 = 0.0f; };

    struct SlotRow
    {
        juce::ComboBox type;
        juce::Slider p1, p2, p3, mix;
    };

    void select (int i)
    {
        selected = i;
        refreshSlots();
    }

    /** Ranges and captions depend on the effect type. */
    static void configure (juce::Slider& s, double lo, double hi, double mid, std::function<juce::String (double)> text)
    {
        s.setRange (lo, hi);
        if (mid > 0.0) s.setSkewFactorFromMidPoint (mid); else s.setSkewFactor (1.0);
        s.textFromValueFunction = std::move (text);
        s.setEnabled (true);
    }

    void refreshSlot (int k)
    {
        auto& row  = rows[(size_t) k];
        auto& slot = model.inserts[(size_t) selected].slots[(size_t) k];
        const int type = slot.type.load();

        row.type.setSelectedId (type + 1, juce::dontSendNotification);
        row.p3.setVisible (type == kFxPeakingEQ || type == kFxMultiband);
        const bool eq = type == kFxPeakingEQ;
        row.p3.setRange (eq ? 0.1 : 0.0, 18.0, 0.01);
        row.p3.setTextValueSuffix (eq ? " Q" : " dB makeup");
        row.p3.setValue (slot.p3.load(), juce::dontSendNotification);

        auto i0 = [] (double v) { return juce::String ((int) std::lround (v)); };
        switch (type)
        {
            case kFxLowPass:
            case kFxHighPass:
                configure (row.p1, 20.0, 20000.0, 1000.0, [i0] (double v) { return "Cutoff " + i0 (v) + " Hz"; });
                configure (row.p2, 0.1, 5.0, 0.0,         [] (double v)   { return "Q " + juce::String (v, 2); });
                break;
            case kFxDelay:
                configure (row.p1, 10.0, 1000.0, 0.0, [i0] (double v) { return "Time " + i0 (v) + " ms"; });
                configure (row.p2, 0.0, 0.9, 0.0,     [] (double v)   { return "Feedback " + juce::String (v, 2); });
                break;
            case kFxDrive:
                configure (row.p1, 1.0, 30.0, 0.0, [] (double v) { return "Drive " + juce::String (v, 1); });
                configure (row.p2, 0.0, 1.5, 0.0,  [] (double v) { return "Level " + juce::String (v, 2); });
                break;
            case kFxPeakingEQ:
                configure (row.p1, 20.0, 20000.0, 1000.0, [i0] (double v) { return "Freq " + i0 (v) + " Hz"; });
                configure (row.p2, -18.0, 18.0, 0.0, [] (double v) { return "Gain " + juce::String (v, 1) + " dB"; });
                break;
            case kFxMultiband:
            case kFxCompressor:
                configure (row.p1, -48.0, 0.0, 0.0, [] (double v) { return "Threshold " + juce::String (v, 1) + " dB"; });
                configure (row.p2, 1.0, 20.0, 4.0, [] (double v) { return "Ratio " + juce::String (v, 1) + ":1"; });
                break;
            case kFxStereoWidth:
                configure (row.p1, 0.0, 2.0, 1.0, [] (double v) { return "Width " + juce::String (v, 2); });
                configure (row.p2, 0.0, 1.0, 0.0, [] (double) { return juce::String ("-"); });
                row.p2.setEnabled (false);
                break;
            case kFxBitCrusher:
                configure (row.p1, 4.0, 16.0, 8.0, [i0] (double v) { return "Bits " + i0 (v); });
                configure (row.p2, 1.0, 32.0, 4.0, [i0] (double v) { return "Rate reduction " + i0 (v) + "x"; });
                break;
            case kFxReverb:
                configure (row.p1, 0.05, 0.95, 0.55, [] (double v) { return "Room " + juce::String (v, 2); });
                configure (row.p2, 0.0, 0.95, 0.35, [] (double v) { return "Damping " + juce::String (v, 2); });
                break;
            case kFxNoiseGate:
                configure (row.p1, -80.0, -6.0, -42.0, [] (double v) { return "Threshold " + juce::String (v, 1) + " dB"; });
                configure (row.p2, 10.0, 1000.0, 120.0, [i0] (double v) { return "Release " + i0 (v) + " ms"; });
                break;
            case kFxChorus:
                configure (row.p1, 0.03, 5.0, 0.8, [] (double v) { return "Rate " + juce::String (v, 2) + " Hz"; });
                configure (row.p2, 1.0, 15.0, 8.0, [] (double v) { return "Depth " + juce::String (v, 1) + " ms"; });
                break;
            case kFxFlanger:
                configure (row.p1, 0.03, 5.0, 0.25, [] (double v) { return "Rate " + juce::String (v, 2) + " Hz"; });
                configure (row.p2, 0.0, 0.85, 0.35, [] (double v) { return "Feedback " + juce::String (v, 2); });
                break;
            default:
                configure (row.p1, 0.0, 1.0, 0.0, [] (double) { return juce::String ("-"); });
                configure (row.p2, 0.0, 1.0, 0.0, [] (double) { return juce::String ("-"); });
                row.p1.setEnabled (false);
                row.p2.setEnabled (false);
                break;
        }
        configure (row.mix, 0.0, 1.0, 0.0, [i0] (double v) { return "Mix " + i0 (v * 100.0) + "%"; });
        row.mix.setEnabled (type != kFxNone);

        row.p1.setValue  (slot.p1.load(),  juce::dontSendNotification);
        row.p2.setValue  (slot.p2.load(),  juce::dontSendNotification);
        row.mix.setValue (slot.mix.load(), juce::dontSendNotification);
        row.p1.updateText(); row.p2.updateText(); row.mix.updateText();
    }

    void refreshSlots()
    {
        header.setText ("Effects: " + insertName (selected), juce::dontSendNotification);
        for (int k = 0; k < kSlotsPerInsert; ++k) refreshSlot (k);
        auto& st = model.inserts[(size_t) selected];
        key.clear (juce::dontSendNotification); sendBox.clear (juce::dontSendNotification);
        key.addItem ("No sidechain", 1); sendBox.addItem ("No send", 1);
        for (int i = 1; i < kNumInserts; ++i)
        {
            if (i != selected) key.addItem ("Key: " + insertName (i), i + 1);
            if (selected > 0 && i > selected) sendBox.addItem ("To: " + insertName (i), i + 1);
        }
        key.setSelectedId (st.sidechain.load() + 1, juce::dontSendNotification);
        sendBox.setSelectedId (st.sendTo.load() + 1, juce::dontSendNotification);
        width.setValue (st.width.load(), juce::dontSendNotification);
        sendAmt.setValue (st.sendAmount.load(), juce::dontSendNotification);
        width.setEnabled (selected > 0); sendAmt.setEnabled (selected > 0);
        chain.setVisible (selected == 0);
    }

    void refreshAll()
    {
        for (size_t i = 0; i < (size_t) kNumInserts; ++i)
        {
            strips[i].fader.setValue (model.inserts[i].gain.load(), juce::dontSendNotification);
            strips[i].mute.setToggleState (model.inserts[i].mute.load(), juce::dontSendNotification);
        }
        refreshSlots();
    }

    void timerCallback() override
    {
        for (size_t i = 0; i < (size_t) kNumInserts; ++i)
            strips[i].meter->tick();

        const int rev = model.revision.load();
        if (rev != lastRevision) { lastRevision = rev; refreshAll(); }
    }

    static constexpr int stripW = 58;
    SequencerModel& model;
    std::array<Strip, kNumInserts> strips;
    std::array<SlotRow, kSlotsPerInsert> rows;
    juce::Label header;
    juce::Viewport stripView; juce::Component holder;
    juce::Slider width, sendAmt; juce::ComboBox key, sendBox;
    juce::TextButton chain { "Mastering chain" };
    juce::TextButton copyChain, pasteChain;
    std::array<FxClipboardSlot, kSlotsPerInsert> fxClipboard {};
    bool hasFxClipboard = false;
    int selected = 0;
    int lastRevision = -1;
};
}
