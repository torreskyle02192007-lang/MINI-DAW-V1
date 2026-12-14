#pragma once
#include "Theme.h"
#include "../Recorder.h"

namespace daw
{
class RecordingStudio final : public juce::Component, private juce::Timer
{
    struct Wave final : juce::Component
    {
        Recorder& rec; int track = 0; double from = 0.0, span = 1.0, a = 0.0, b = 0.0;
        explicit Wave (Recorder& r) : rec (r) {}
        Take* take() { auto& t = rec.tracks[(size_t) track]; return t.active < 0 ? nullptr : &t.takes[(size_t) t.active]; }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff171b22));
            auto* k = take();
            if (k == nullptr) { g.setColour (juce::Colours::grey); g.drawText ("No take yet: arm a track and press Play", getLocalBounds(), juce::Justification::centred); return; }
            const int len = k->audio->getNumSamples(); const float mid = getHeight() * 0.5f;
            for (int x = 0; x < getWidth(); ++x)
            {
                const int s = juce::jlimit (0, len - 1, (int) ((from + span * x / getWidth()) * len));
                const int n = juce::jlimit (1, len - s, (int) (span * len / getWidth()));
                const auto r = juce::FloatVectorOperations::findMinAndMax (k->audio->getReadPointer (0, s), n);
                g.setColour (s >= k->in && s < k->out ? juce::Colour (0xffff6ec7) : juce::Colour (0xff4a4f5a));
                g.drawVerticalLine (x, mid - r.getEnd() * mid, mid - r.getStart() * mid + 1.0f);
            }
            g.setColour (juce::Colours::white.withAlpha (0.2f));
            const float x1 = (float) ((juce::jmin (a, b) - from) / span) * getWidth();
            const float x2 = (float) ((juce::jmax (a, b) - from) / span) * getWidth();
            g.fillRect (x1, 0.0f, x2 - x1, (float) getHeight());
        }
        double at (float x) const { return juce::jlimit (0.0, 1.0, from + span * x / juce::jmax (1, getWidth())); }
        void mouseDown (const juce::MouseEvent& e) override { a = b = at (e.position.x); repaint(); }
        void mouseDrag (const juce::MouseEvent& e) override { b = at (e.position.x); repaint(); }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const double p = at (e.position.x);
            span = juce::jlimit (0.005, 1.0, span * (w.deltaY > 0 ? 0.8 : 1.25));
            from = juce::jlimit (0.0, 1.0 - span, p - span * e.position.x / juce::jmax (1, getWidth()));
            repaint();
        }
    };

    struct Row
    {
        juce::TextButton select; juce::ToggleButton arm { "Arm" }, monitor { "Monitor" };
        juce::ComboBox input, takes; juce::Slider gain;
    };

public:
    explicit RecordingStudio (Recorder& r) : rec (r), wave (r)
    {
        for (int i = 0; i < Recorder::numTracks; ++i)
        {
            auto& w = rows[(size_t) i]; auto& t = rec.tracks[(size_t) i];
            for (auto* c : std::initializer_list<juce::Component*> { &w.select, &w.arm, &w.monitor, &w.input, &w.takes, &w.gain }) addAndMakeVisible (c);
            w.select.setButtonText ("Edit " + juce::String (i + 1));
            w.select.onClick = [this, i] { show (i); };
            w.arm.onClick = [&w, &t] { t.armed = w.arm.getToggleState(); };
            w.monitor.onClick = [&w, &t] { t.monitor = w.monitor.getToggleState(); };
            w.input.onChange = [&w, &t] { t.input = w.input.getSelectedId() - 1; };
            w.takes.onChange = [this, &w, &t, i] { { const juce::SpinLock::ScopedLockType sl (rec.lock); t.active = w.takes.getSelectedId() - 1; } show (i); };
            w.gain.setSliderStyle (juce::Slider::LinearHorizontal); w.gain.setRange (0.0, 4.0); w.gain.setValue (1.0);
            w.gain.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            w.gain.onValueChange = [&w, &t] { t.gain = (float) w.gain.getValue(); };
        }
        for (auto* c : std::initializer_list<juce::Component*> { &punch, &pIn, &pOut, &offset, &wave, &trim, &reset, &remove, &save, &level, &fadeIn, &fadeOut })
            addAndMakeVisible (c);
        setup (pIn, 0, 120, " s in", rec.punchIn); setup (pOut, 0, 120, " s out", rec.punchOut); setup (offset, -200, 200, " ms offset", rec.offsetMs);
        punch.onClick = [this] { rec.punch = punch.getToggleState(); };
        auto edit = [] (juce::Slider& s, double max, const char* suffix) { s.setRange (0.0, max, 0.01); s.setTextValueSuffix (suffix); };
        edit (level, 4.0, " x gain"); edit (fadeIn, 5.0, " s fade in"); edit (fadeOut, 5.0, " s fade out");
        level.onValueChange = fadeIn.onValueChange = fadeOut.onValueChange = [this]
        { change ([this] (Take& k) { k.gain = (float) level.getValue(); k.fadeIn = (int) (fadeIn.getValue() * rec.rate); k.fadeOut = (int) (fadeOut.getValue() * rec.rate); }); };
        trim.onClick = [this] { change ([this] (Take& k)
        {
            const int len = k.audio->getNumSamples();
            const int lo = (int) (juce::jmin (wave.a, wave.b) * len), hi = (int) (juce::jmax (wave.a, wave.b) * len);
            if (hi > lo) { k.in = lo; k.out = hi; }
        }); };
        reset.onClick = [this] { change ([] (Take& k) { k.in = 0; k.out = k.audio->getNumSamples(); k.fadeIn = k.fadeOut = 0; k.gain = 1.0f; }); show (wave.track); };
        remove.onClick = [this]
        {
            auto& t = rec.tracks[(size_t) wave.track];
            if (t.active < 0) return;
            { const juce::SpinLock::ScopedLockType sl (rec.lock); t.takes.erase (t.takes.begin() + t.active); t.active = (int) t.takes.size() - 1; }
            refresh(); show (wave.track);
        };
        save.onClick = [this] { exportTake(); };
        show (0); startTimerHz (15); setSize (900, 600);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        g.setColour (juce::Colour (0xff2ea043));
        for (int i = 0; i < Recorder::numTracks; ++i)
            g.fillRect (12, 12 + i * 34 + 29, (int) (juce::jmin (1.0f, meter[(size_t) i]) * (getWidth() - 24)), 3);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int w) { c.setBounds (row.removeFromLeft (w)); row.removeFromLeft (8); };
        for (auto& w : rows)
        {
            auto row = r.removeFromTop (34).withTrimmedBottom (7);
            place (row, w.select, 60); place (row, w.arm, 60); place (row, w.monitor, 90); place (row, w.input, 180); place (row, w.gain, 140); place (row, w.takes, 120);
        }
        auto p = r.removeFromTop (34).withTrimmedBottom (6);
        place (p, punch, 80); place (p, pIn, 200); place (p, pOut, 200); place (p, offset, 220);
        auto bottom = r.removeFromBottom (30); auto sliders = r.removeFromBottom (34);
        place (sliders, level, 250); place (sliders, fadeIn, 250); place (sliders, fadeOut, 250);
        place (bottom, trim, 130); place (bottom, reset, 100); place (bottom, remove, 100); place (bottom, save, 110);
        wave.setBounds (r.reduced (0, 6));
    }

private:
    void setup (juce::Slider& s, double lo, double hi, const char* suffix, std::atomic<float>& value)
    {
        s.setSliderStyle (juce::Slider::IncDecButtons); s.setRange (lo, hi, 0.1); s.setValue (value.load());
        s.setTextValueSuffix (suffix); s.onValueChange = [&s, &value] { value = (float) s.getValue(); };
    }
    template <typename Fn> void change (Fn fn)
    {
        if (auto* k = wave.take()) { const juce::SpinLock::ScopedLockType sl (rec.lock); fn (*k); }
        wave.repaint();
    }
    void show (int i)
    {
        wave.track = i; wave.from = 0.0; wave.span = 1.0; wave.a = wave.b = 0.0;
        if (auto* k = wave.take())
        {
            const double sr = rec.rate, g = k->gain, in = k->fadeIn / sr, out = k->fadeOut / sr;
            level.setValue (g, juce::dontSendNotification); fadeIn.setValue (in, juce::dontSendNotification); fadeOut.setValue (out, juce::dontSendNotification);
        }
        wave.repaint();
    }
    void refresh()
    {
        for (int i = 0; i < Recorder::numTracks; ++i)
        {
            auto& w = rows[(size_t) i]; auto& t = rec.tracks[(size_t) i];
            w.takes.clear (juce::dontSendNotification);
            for (int k = 0; k < (int) t.takes.size(); ++k) w.takes.addItem ("Take " + juce::String (k + 1), k + 1);
            w.takes.setSelectedId (t.active + 1, juce::dontSendNotification);
        }
    }
    void timerCallback() override
    {
        if (rec.collect()) { refresh(); show (wave.track); }
        if (names != rec.inputNames)
        {
            names = rec.inputNames;
            for (int i = 0; i < Recorder::numTracks; ++i)
            {
                auto& box = rows[(size_t) i].input;
                box.clear (juce::dontSendNotification); box.addItemList (names, 1);
                box.setSelectedId (rec.tracks[(size_t) i].input.load() + 1, juce::dontSendNotification);
            }
        }
        for (size_t i = 0; i < meter.size(); ++i) meter[i] = juce::jmax (rec.tracks[i].peak.load(), meter[i] * 0.8f);
        repaint (0, 0, getWidth(), 150);
    }
    void exportTake()
    {
        auto* current = wave.take();
        if (current == nullptr) return;
        const Take k = *current; const double sr = rec.rate;
        chooser = std::make_unique<juce::FileChooser> ("Export take", juce::File(), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting, [k, sr] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file == juce::File()) return;
            file = file.withFileExtension ("wav"); file.deleteFile();
            juce::AudioBuffer<float> out (1, k.out - k.in);
            for (int i = k.in; i < k.out; ++i) out.setSample (0, i - k.in, k.sample (i));
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
            if (stream == nullptr) return;
            std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), sr, 1, 24, {}, 0));
            if (writer != nullptr) { stream.release(); writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples()); }
        });
    }

    Recorder& rec;
    std::array<Row, Recorder::numTracks> rows;
    std::array<float, Recorder::numTracks> meter {};
    juce::ToggleButton punch { "Punch" };
    juce::Slider pIn, pOut, offset, level, fadeIn, fadeOut;
    juce::TextButton trim { "Trim to selection" }, reset { "Reset edits" }, remove { "Delete take" }, save { "Export WAV" };
    Wave wave;
    juce::StringArray names;
    std::unique_ptr<juce::FileChooser> chooser;
};
}
