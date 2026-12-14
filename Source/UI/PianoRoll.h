#pragma once
#include "Theme.h"

namespace daw
{
/** Polyphonic 16-step piano roll. Notes can overlap, stack into chords, and have
    independent lengths and velocities. Right-click deletes; drag moves/resizes. */
class PianoRollComponent : public juce::Component, private juce::Timer
{
public:
    explicit PianoRollComponent (SequencerModel& m) : model (m)
    {
        for (auto& p : model.patterns) p.migrateLegacyNotes();
        setSize (900, 560);
        setWantsKeyboardFocus (true);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        constexpr int rows = kBassHigh - kBassLow + 1;
        constexpr int visibleSteps = 64;
        const auto gb = gridBounds();
        const float cw = gb.getWidth() / (float) visibleSteps;
        const float rh = gb.getHeight() / (float) rows;
        const auto& P = pat();

        for (int r = 0; r < rows; ++r)
        {
            const int pitch = kBassHigh - r;
            const int pc = pitch % 12;
            const bool black = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
            const float y = gb.getY() + (float) r * rh;
            const bool inCMajor = (pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11);
            auto rowColour = black ? juce::Colour (0xff1d2026) : juce::Colour (0xff262a32);
            if (scaleHighlight && ! inCMajor) rowColour = rowColour.darker (0.35f);
            g.setColour (rowColour);
            g.fillRect (gb.getX(), y, gb.getWidth(), rh);
            auto key = juce::Rectangle<float> (0.0f, y, (float) keyW, rh);
            g.setColour (black ? juce::Colour (0xff111317) : juce::Colour (0xffd8dbe0));
            g.fillRect (key.withTrimmedBottom (0.5f));
            if (pc == 0)
            {
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.drawHorizontalLine ((int) (y + rh), gb.getX(), gb.getRight());
                g.setColour (juce::Colours::black); g.setFont (10.0f);
                g.drawText (juce::MidiMessage::getMidiNoteName (pitch, true, true, 5), key.reduced (4.0f, 0.0f),
                            juce::Justification::centredRight);
            }
        }

        for (int step = 0; step <= visibleSteps; ++step)
        {
            g.setColour (juce::Colours::white.withAlpha (step % 4 == 0 ? 0.18f : 0.06f));
            g.drawVerticalLine ((int) (gb.getX() + (float) step * cw), gb.getY(), gb.getBottom());
        }

        g.setColour (juce::Colour (0xff9aa0ac)); g.setFont (11.0f);
        g.drawText ("Pattern " + juce::String (model.currentPattern.load() + 1)
                    + " — Click/drag · Shift-paint · right-click delete · S scale · C major · M minor · R arp · Q quantize | view " + juce::String (viewStartStep),
                    6, 0, getWidth() - 12, headerH, juce::Justification::centredLeft);

        for (int i = 0; i < kMaxPolyNotes; ++i)
        {
            const auto& note = P.polyNotes[(size_t) i];
            if (! note.active.load()) continue;
            const int pitch = note.pitch.load();
            if (pitch < kBassLow || pitch > kBassHigh) continue;
            const int absoluteStep = note.startStep.load();
            if (absoluteStep + note.length.load() <= viewStartStep || absoluteStep >= viewStartStep + visibleSteps) continue;
            const int step = absoluteStep - viewStartStep;
            const int len = juce::jmin (note.length.load(), viewStartStep + visibleSteps - absoluteStep);
            const float velocity = (float) note.velocity.load() / 127.0f;
            auto nr = juce::Rectangle<float> (gb.getX() + (float) step * cw + 1.0f,
                                              gb.getY() + (float) (kBassHigh - pitch) * rh + 1.0f,
                                              (float) len * cw - 2.0f, rh - 2.0f);
            g.setColour (theme::trackColours[kNumDrums].withAlpha (0.35f + 0.65f * velocity));
            g.fillRoundedRectangle (nr, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.55f)); g.drawRoundedRectangle (nr, 3.0f, 1.0f);
            if (i == activeNoteIndex)
            { g.setColour (juce::Colours::white); g.drawRoundedRectangle (nr.expanded (1.0f), 3.0f, 1.5f); }
        }

        // Per-note velocity lane at the bottom of the piano roll.
        auto vb = velocityBounds();
        g.setColour (juce::Colour (0xff171a20)); g.fillRect (vb);
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.setFont (10.0f);
        g.drawText (modulationLane ? "Modulation — click/drag bars to edit" : "Velocity — click/drag bars to edit", 4, (int) vb.getY() + 2, keyW - 8, 16,
                    juce::Justification::centredLeft);
        for (int step = 0; step <= visibleSteps; ++step)
        {
            const float x = gb.getX() + (float) step * cw;
            g.setColour (juce::Colours::white.withAlpha (step % 4 == 0 ? 0.18f : 0.06f));
            g.drawVerticalLine ((int) x, (int) vb.getY(), (int) vb.getBottom());
        }
        for (int i = 0; i < kMaxPolyNotes; ++i)
        {
            const auto& note = P.polyNotes[(size_t) i];
            if (! note.active.load()) continue;
            const int absoluteStep = note.startStep.load();
            const int step = absoluteStep - viewStartStep;
            if (step < 0 || step >= visibleSteps) continue;
            int rank = 0, count = 0;
            for (int j = 0; j < kMaxPolyNotes; ++j)
            {
                const auto& other = P.polyNotes[(size_t) j];
                if (other.active.load() && other.startStep.load() == absoluteStep)
                {
                    if (j < i) ++rank;
                    ++count;
                }
            }
            count = juce::jmax (1, count);
            const float groupWidth = cw * 0.78f;
            const float barWidth = groupWidth / (float) count;
            const float x = gb.getX() + (float) step * cw + cw * 0.11f + (float) rank * barWidth;
            const float value = (float) (modulationLane ? note.modulation.load() : note.velocity.load()) / 127.0f;
            const float h = value * (vb.getHeight() - 20.0f);
            auto bar = juce::Rectangle<float> (x, vb.getBottom() - 4.0f - h, juce::jmax (2.0f, barWidth - 2.0f), h);
            g.setColour (i == activeNoteIndex ? juce::Colours::white : theme::trackColours[kNumDrums]);
            g.fillRoundedRectangle (bar, 2.0f);
        }

        const int cur = model.currentStep.load();
        if (cur >= 0 && model.playing.load())
        {
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.fillRect (juce::Rectangle<float> (gb.getX() + (float) (cur - viewStartStep) * cw, gb.getY(), cw, gb.getHeight()));
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (velocityBounds().contains (e.position))
        {
            activeNoteIndex = velocityNoteAt (e.position.x);
            if (activeNoteIndex >= 0) { mode = Mode::velocity; setVelocityAt (e.position.y); repaint(); }
            return;
        }
        if (! gridBounds().contains (e.position)) return;
        const int step = stepAtX (e.position.x), pitch = pitchAtY (e.position.y);
        auto& P = pat();
        const int found = noteAt (step, pitch, e.position.x);
        if (e.mods.isPopupMenu() || e.mods.isCtrlDown())
        {
            if (found >= 0) P.polyNotes[(size_t) found].active.store (false);
            activeNoteIndex = -1; repaint(); return;
        }
        if (found >= 0)
        {
            activeNoteIndex = found;
            auto& note = P.polyNotes[(size_t) found];
            const int start = note.startStep.load(), len = note.length.load();
            const float right = gridBounds().getX() + (float) (start + len - viewStartStep) * cellW();
            mode = (e.position.x >= right - 8.0f) ? Mode::resize : Mode::move;
            grabOffset = step - start;
        }
        else
        {
            activeNoteIndex = P.addPolyNote (step, pitch, 1, 100);
            P.lengthSteps.store (juce::jmax (P.lengthSteps.load(), step + 1));
            mode = e.mods.isShiftDown() ? Mode::paint : Mode::resize;
            lastPaintStep = step;
        }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (mode == Mode::none || activeNoteIndex < 0) return;
        if (mode == Mode::velocity) { setVelocityAt (e.position.y); repaint(); return; }
        if (! gridBounds().contains (e.position)) return;
        const int step = stepAtX (e.position.x), pitch = pitchAtY (e.position.y);
        if (mode == Mode::paint) {
            if (step != lastPaintStep) { const int created = pat().addPolyNote (step, pitch, 1, 100); if (created >= 0) { activeNoteIndex = created; lastPaintStep = step; } }
            pat().lengthSteps.store (juce::jmax (pat().lengthSteps.load(), step + 1)); repaint(); return;
        }
        auto& note = pat().polyNotes[(size_t) activeNoteIndex];
        const int start = note.startStep.load();
        if (mode == Mode::resize)
        {
            note.length.store (juce::jlimit (1, kMaxPatternSteps - start, step - start + 1));
            pat().lengthSteps.store (juce::jmax (pat().lengthSteps.load(), start + note.length.load()));
        }
        else
        {
            note.startStep.store (juce::jlimit (0, kMaxPatternSteps - 1, step - grabOffset));
            pat().lengthSteps.store (juce::jmax (pat().lengthSteps.load(), note.startStep.load() + note.length.load()));
            note.pitch.store (pitch);
        }
        model.lastBassPitch.store (pitch);
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { mode = Mode::none; }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override { viewStartStep = juce::jlimit (0, kMaxPatternSteps - visibleSteps, viewStartStep + (wheel.deltaY < 0 ? 16 : -16)); repaint(); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const int code = key.getKeyCode();
        if (code == 'S') { scaleHighlight = ! scaleHighlight; repaint(); return true; }
        if (code == 'V') { modulationLane = ! modulationLane; repaint(); return true; }
        if (code == 'Q') { const int q = juce::jmax (1, 16 / juce::jlimit (1, 16, model.advanced.gridDivision)); for (auto& n : pat().polyNotes) if (n.active.load()) n.startStep.store ((n.startStep.load() / q) * q); repaint(); return true; }
        if (code == 'R' && activeNoteIndex >= 0) { const auto& root = pat().polyNotes[(size_t) activeNoteIndex]; const int pitch = root.pitch.load(), start = root.startStep.load(), len = root.length.load(), vel = root.velocity.load(); for (int i=1;i<4;++i) pat().addPolyNote (start + i * juce::jmax (1, len), juce::jlimit (0,127,pitch + (i%2 ? 12 : 7)), len, vel); repaint(); return true; }
        if (code == '[' || code == ']')
        {
            const int current = model.advanced.gridDivision;
            const int next = code == ']' ? juce::jmin (16, current * 2) : juce::jmax (1, current / 2);
            model.advanced.setGridDivision (next); repaint(); return true;
        }
        if (activeNoteIndex < 0) return false;
        auto& note = pat().polyNotes[(size_t) activeNoteIndex];
        if (code == 'C' || code == 'M' || code == 'D' || code == 'A' || (code >= '1' && code <= '9'))
        {
            const int root = note.pitch.load(), step = note.startStep.load(), len = note.length.load();
            const int velocity = note.velocity.load();
            const ChordDefinition* chord = nullptr;
            if (code >= '1' && code <= '9')
            {
                const int index = code - '1';
                if (juce::isPositiveAndBelow (index, (int) model.advanced.chords.size()))
                    chord = &model.advanced.chords[(size_t) index];
            }
            else
            {
                const juce::String wanted = code == 'C' ? "Major" : code == 'M' ? "Minor" : code == 'D' ? "Diminished" : "Augmented";
                for (const auto& c : model.advanced.chords) if (c.name == wanted) { chord = &c; break; }
            }
            if (chord != nullptr)
                for (size_t i = 1; i < chord->intervals.size(); ++i)
                    pat().addPolyNote (step, juce::jlimit (0, 127, root + chord->intervals[i]), len, velocity);
            repaint(); return true;
        }
        return false;
    }

private:
    enum class Mode { none, move, resize, velocity, paint };
    static constexpr int keyW = 56, headerH = 22, velocityH = 88, visibleSteps = 64;
    Pattern& pat() { return model.patterns[(size_t) model.currentPattern.load()]; }
    const Pattern& pat() const { return model.patterns[(size_t) model.currentPattern.load()]; }
    juce::Rectangle<float> gridBounds() const
    { return getLocalBounds().toFloat().withTrimmedLeft ((float) keyW).withTrimmedTop ((float) headerH).withTrimmedBottom ((float) velocityH); }
    juce::Rectangle<float> velocityBounds() const
    { return { (float) keyW, (float) (getHeight() - velocityH), (float) (getWidth() - keyW), (float) velocityH }; }
    float cellW() const { return gridBounds().getWidth() / (float) visibleSteps; }
    int stepAtX (float x) const
    {
        const int raw = juce::jlimit (0, visibleSteps - 1, (int) ((x - gridBounds().getX()) / cellW()));
        const int divisions = juce::jlimit (1, 16, model.advanced.gridDivision);
        const int quantum = juce::jmax (1, 16 / divisions);
        return viewStartStep + (raw / quantum) * quantum;
    }
    int pitchAtY (float y) const
    {
        const auto gb = gridBounds();
        const int row = juce::jlimit (0, kBassHigh - kBassLow,
            (int) ((y - gb.getY()) / (gb.getHeight() / (float) (kBassHigh - kBassLow + 1))));
        return kBassHigh - row;
    }
    int velocityNoteAt (float x) const
    {
        const auto gb = gridBounds();
        const float cw = cellW();
        const int step = viewStartStep + juce::jlimit (0, visibleSteps - 1, (int) ((x - gb.getX()) / cw));
        auto& P = pat();
        int count = 0;
        for (const auto& note : P.polyNotes)
            if (note.active.load() && note.startStep.load() == step) ++count;
        if (count == 0) return -1;
        const float groupX = gb.getX() + (float) (step - viewStartStep) * cw + cw * 0.11f;
        const float groupWidth = cw * 0.78f;
        const int wantedRank = juce::jlimit (0, count - 1,
            (int) ((x - groupX) / juce::jmax (1.0f, groupWidth) * (float) count));
        int rank = 0;
        for (int i = 0; i < kMaxPolyNotes; ++i)
        {
            const auto& note = P.polyNotes[(size_t) i];
            if (! note.active.load() || note.startStep.load() != step) continue;
            if (rank == wantedRank) return i;
            ++rank;
        }
        return -1;
    }
    void setVelocityAt (float y)
    {
        if (activeNoteIndex < 0) return;
        const auto vb = velocityBounds();
        const float norm = juce::jlimit (0.0f, 1.0f, (vb.getBottom() - 4.0f - y) / (vb.getHeight() - 20.0f));
        if (modulationLane) pat().polyNotes[(size_t) activeNoteIndex].modulation.store (juce::jlimit (0, 127, (int) std::lround (norm * 127.0f)));
        else pat().polyNotes[(size_t) activeNoteIndex].velocity.store (juce::jlimit (1, 127, (int) std::lround (norm * 127.0f)));
    }

    int noteAt (int step, int pitch, float x) const
    {
        const auto& P = pat();
        for (int i = kMaxPolyNotes - 1; i >= 0; --i)
        {
            const auto& n = P.polyNotes[(size_t) i];
            if (! n.active.load() || n.pitch.load() != pitch) continue;
            const int start = n.startStep.load(), len = n.length.load();
            if (start <= step && start + len > step)
            {
                const float edge = gridBounds().getX() + (float) (start + len - viewStartStep) * cellW();
                if (x <= edge + 2.0f) return i;
            }
        }
        return -1;
    }
    void timerCallback() override { repaint(); }

    SequencerModel& model;
    Mode mode = Mode::none;
    int activeNoteIndex = -1, grabOffset = 0, lastPaintStep = -1;
    bool scaleHighlight = false, modulationLane = false;
    int viewStartStep = 0;
};

class PianoRollWindow : public juce::DocumentWindow
{
public:
    explicit PianoRollWindow (SequencerModel& m)
        : DocumentWindow ("Piano roll — Polyphonic MIDI", theme::background,
                          DocumentWindow::closeButton | DocumentWindow::minimiseButton)
    {
        setUsingNativeTitleBar (true); setContentOwned (new PianoRollComponent (m), true);
        setResizable (true, true); centreWithSize (900, 560); setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};
} // namespace daw
