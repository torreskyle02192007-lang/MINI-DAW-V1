#pragma once
#include "Theme.h"
#include "../AudioEngine.h"
#include <map>
#include <set>

namespace daw
{
class Arranger final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    Arranger (SequencerModel& m, AudioEngine& e) : model (m), state (m.advanced), engine (e)
    {
        setWantsKeyboardFocus (true);
        for (auto* c : std::initializer_list<juce::Component*> { &gain, &pitch, &stretch, &loop, &addTrack }) addAndMakeVisible (c);
        setup (gain, 0.0, 4.0, " x gain", &ArrangementClip::gain);
        setup (pitch, -12.0, 12.0, " semitones", &ArrangementClip::pitch);
        setup (stretch, 0.25, 4.0, " x length", &ArrangementClip::stretch);
        loop.onClick = [this] { edit ([this] (ArrangementClip& c) { c.loop = loop.getToggleState(); }); };
        addTrack.onClick = [this] { state.addTrack(); repaint(); };
        setSize (1000, 600);
    }

    void resized() override
    {
        auto r = getLocalBounds().removeFromTop (30).reduced (4, 2);
        addTrack.setBounds (r.removeFromLeft (80));
        for (auto* s : { &gain, &pitch, &stretch }) s->setBounds (r.removeFromLeft (220).reduced (4, 0));
        loop.setBounds (r.removeFromLeft (110));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff171b22));
        for (int b = (int) scroll; xOf (b) < getWidth(); ++b)
        {
            g.setColour (juce::Colours::white.withAlpha (b % 4 == 0 ? 0.2f : 0.06f));
            g.drawVerticalLine ((int) xOf (b), 50.0f, (float) getHeight());
            if (b % 4 == 0) g.drawText (juce::String (b / 4 + 1), (int) xOf (b) + 3, 32, 40, 16, juce::Justification::left);
        }
        for (int t = firstTrack; t < (int) state.tracks.size() && yOf (t) < getHeight(); ++t)
        {
            g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawHorizontalLine (yOf (t), 0.0f, (float) getWidth());
        }
        for (const auto& c : state.clips)
        {
            if (c.track < firstTrack) continue;
            const auto r = box (c);
            g.setColour (juce::Colour (c.audio ? 0xff2f7d6d : 0xff5b4b9a)); g.fillRoundedRectangle (r, 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.7f));
            if (c.audio) drawWave (g, c, r);
            g.drawText (c.name.isNotEmpty() ? c.name : "Pattern " + juce::String (c.pattern + 1), r.reduced (4), juce::Justification::topLeft);
            const float in = (float) (c.fadeIn * zoom), out = (float) (c.fadeOut * zoom);
            g.drawLine (r.getX(), r.getBottom(), r.getX() + in, r.getY());
            g.drawLine (r.getRight() - out, r.getY(), r.getRight(), r.getBottom());
            g.fillRect (r.getX() + in - 3, r.getY(), 6.0f, 6.0f); g.fillRect (r.getRight() - out - 3, r.getY(), 6.0f, 6.0f);
            juce::Path env;
            for (int i = 0; i < 4; ++i)
            {
                const juce::Point<float> p (r.getX() + r.getWidth() * i / 3.0f, r.getBottom() - r.getHeight() * c.env[(size_t) i]);
                if (i == 0) env.startNewSubPath (p); else env.lineTo (p);
            }
            g.setColour (juce::Colours::orange.withAlpha (0.8f)); g.strokePath (env, juce::PathStrokeType (1.5f));
            if (selected.count (c.id) > 0) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r, 4.0f, 2.0f); }
        }
        for (const auto& mk : state.markers)
        {
            g.setColour (juce::Colours::yellow); g.drawVerticalLine ((int) xOf (mk.beat), 30.0f, (float) getHeight());
            g.drawText (mk.name, (int) xOf (mk.beat) + 3, 46, 100, 14, juce::Justification::left);
        }
        g.setColour (juce::Colours::cyan); g.drawVerticalLine ((int) xOf (cursor), 50.0f, (float) getHeight());
        if (mode == 6) { g.setColour (juce::Colours::white.withAlpha (0.15f)); g.fillRect (band); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus(); mode = 0; last = e.position; cursor = snap (beatAt (e.position.x));
        if (e.position.y < 64.0f) { selectSection (beatAt (e.position.x), e.mods.isPopupMenu()); repaint(); return; }
        auto* c = hit (e.position);
        if (c == nullptr) { selected.clear(); mode = 6; anchor = e.position; band = {}; repaint(); return; }
        if (e.mods.isCommandDown() || e.mods.isShiftDown()) { if (! selected.erase (c->id)) selected.insert (c->id); }
        else if (selected.count (c->id) == 0) selected = { c->id };
        const auto r = box (*c); const float x = e.position.x;
        active = c->id; state.checkpoint();
        if (e.mods.isAltDown()) mode = 7;
        else if (e.position.y < r.getY() + 10 && std::abs (x - (r.getX() + (float) (c->fadeIn * zoom))) < 8) mode = 4;
        else if (e.position.y < r.getY() + 10 && std::abs (x - (r.getRight() - (float) (c->fadeOut * zoom))) < 8) mode = 5;
        else mode = x > r.getRight() - 6 ? 2 : x < r.getX() + 6 ? 3 : 1;
        gain.setValue (c->gain, juce::dontSendNotification); pitch.setValue (c->pitch, juce::dontSendNotification);
        stretch.setValue (c->stretch, juce::dontSendNotification); loop.setToggleState (c->loop, juce::dontSendNotification);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (mode == 6)
        {
            band = juce::Rectangle<float> (anchor, e.position); selected.clear();
            for (const auto& c : state.clips) if (c.track >= firstTrack && band.intersects (box (c))) selected.insert (c.id);
            repaint(); return;
        }
        const double delta = snap ((e.position.x - last.x) / zoom);
        const int rows = (int) ((e.position.y - last.y) / rowH);
        for (auto& c : state.clips)
        {
            if (mode == 1 && selected.count (c.id) > 0)
            {
                c.startBeat = juce::jmax (0.0, c.startBeat + delta);
                c.track = juce::jlimit (0, (int) state.tracks.size() - 1, c.track + rows);
            }
            if (c.id != active) continue;
            const auto r = box (c);
            const double fromStart = juce::jlimit (0.0, c.lengthBeats, (e.position.x - r.getX()) / zoom);
            if (mode == 2) c.lengthBeats = juce::jmax (0.25, c.lengthBeats + delta);
            if (mode == 3)
            {
                const double d = juce::jlimit (-juce::jmin (c.startBeat, c.sourceOffsetBeats * c.stretch), c.lengthBeats - 0.25, delta);
                c.startBeat += d; c.lengthBeats -= d; c.sourceOffsetBeats += d / c.stretch;
            }
            if (mode == 4) c.fadeIn = (float) fromStart;
            if (mode == 5) c.fadeOut = (float) (c.lengthBeats - fromStart);
            if (mode == 7)
                c.env[(size_t) juce::jlimit (0, 3, juce::roundToInt (fromStart / c.lengthBeats * 3.0))]
                    = juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight());
        }
        if (std::abs (delta) > 0.0) last.x += (float) (delta * zoom);
        if (rows != 0) last.y += (float) (rows * rowH);
        state.publishRuntime(); repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { mode = 0; repaint(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.position.y < 64.0f || hit (e.position) != nullptr) return;
        state.addClip (trackAt (e.position.y), snap (beatAt (e.position.x)), 4.0, false, model.currentPattern.load());
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown()) zoom = juce::jlimit (6.0, 160.0, zoom * (w.deltaY > 0 ? 1.2 : 0.83));
        else if (e.mods.isShiftDown()) scroll = juce::jmax (0.0, scroll - w.deltaY * 8.0);
        else firstTrack = juce::jlimit (0, juce::jmax (0, (int) state.tracks.size() - 1), firstTrack - (w.deltaY > 0 ? 1 : -1));
        repaint();
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        const bool cmd = k.getModifiers().isCommandDown();
        const int code = k.getKeyCode();
        if (cmd && code == 'C') copy();
        else if (cmd && code == 'V') paste (cursor);
        else if (cmd && code == 'D') { copy(); double end = 0; for (auto& c : clipboard) end = juce::jmax (end, c.startBeat + c.lengthBeats); paste (end); }
        else if (cmd && code == 'Z') state.undo();
        else if (code == juce::KeyPress::deleteKey) { for (int id : selected) state.deleteClip (id); selected.clear(); }
        else if (code == 'S') { for (int id : selected) state.splitClip (id, cursor); }
        else if (code == 'M') { state.checkpoint(); state.markers.push_back ({ cursor, "Section " + juce::String (state.markers.size() + 1) }); }
        else return false;
        repaint(); return true;
    }

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        int track = trackAt ((float) y);
        for (const auto& path : files)
        {
            int slot = 0;
            while (slot < AudioClipStore::numClips && engine.getAudioClipInfo (slot).loaded) ++slot;
            juce::String error;
            const juce::File file (path);
            if (slot == AudioClipStore::numClips || ! engine.loadAudioClip (slot, file, error)) continue;
            engine.setArrangerOnly (slot);
            const double beats = engine.audioSeconds (slot) * model.bpm.load() / 60.0;
            while (track >= (int) state.tracks.size()) state.addTrack();
            const int id = state.addClip (track++, snap (beatAt ((float) x)), juce::jmax (0.25, beats), true, -1, slot);
            for (auto& c : state.clips) if (c.id == id) c.name = file.getFileNameWithoutExtension();
            peaks.erase (slot);
        }
        repaint();
    }

private:
    static constexpr int rowH = 54;
    static double snap (double b) { return std::round (b * 4.0) / 4.0; }
    float xOf (double beat) const { return (float) ((beat - scroll) * zoom); }
    double beatAt (float x) const { return juce::jmax (0.0, scroll + x / zoom); }
    int yOf (int track) const { return 64 + (track - firstTrack) * rowH; }
    int trackAt (float y) const { return juce::jmax (0, firstTrack + (int) ((y - 64.0f) / rowH)); }
    juce::Rectangle<float> box (const ArrangementClip& c) const
    { return { xOf (c.startBeat), (float) yOf (c.track) + 2, (float) (c.lengthBeats * zoom), rowH - 4.0f }; }
    ArrangementClip* hit (juce::Point<float> p)
    {
        for (auto it = state.clips.rbegin(); it != state.clips.rend(); ++it)
            if (it->track >= firstTrack && box (*it).contains (p)) return &*it;
        return nullptr;
    }
    void drawWave (juce::Graphics& g, const ArrangementClip& c, juce::Rectangle<float> r)
    {
        auto& p = peaks[c.sourceSlot];
        if (p.empty()) p = engine.audioPeaks (c.sourceSlot, 2048);
        const double seconds = engine.audioSeconds (c.sourceSlot);
        if (p.empty() || seconds <= 0.0) return;
        for (float x = juce::jmax (0.0f, r.getX()); x < juce::jmin ((float) getWidth(), r.getRight()); x += 1.0f)
        {
            const double t = (c.sourceOffsetBeats + (x - r.getX()) / zoom / c.stretch) * 60.0 / model.bpm.load();
            const int i = (int) (t / seconds * (double) p.size());
            if (! juce::isPositiveAndBelow (i, (int) p.size())) continue;
            const float h = juce::jmin (1.0f, p[(size_t) i] * c.gain) * r.getHeight() * 0.45f;
            g.drawVerticalLine ((int) x, r.getCentreY() - h, r.getCentreY() + h);
        }
    }
    // a marker starts a section that runs to the next marker
    void selectSection (double beat, bool remove)
    {
        int found = -1; double from = -1.0, to = 1.0e9;
        for (int i = 0; i < (int) state.markers.size(); ++i)
        {
            const double b = state.markers[(size_t) i].beat;
            if (b <= beat && b > from) { from = b; found = i; }
            if (b > beat) to = juce::jmin (to, b);
        }
        if (found < 0) return;
        if (remove) { state.checkpoint(); state.markers.erase (state.markers.begin() + found); return; }
        selected.clear();
        for (const auto& c : state.clips) if (c.startBeat >= from && c.startBeat < to) selected.insert (c.id);
    }
    void copy() { clipboard.clear(); for (const auto& c : state.clips) if (selected.count (c.id) > 0) clipboard.push_back (c); }
    void paste (double at)
    {
        if (clipboard.empty()) return;
        state.checkpoint();
        double first = 1.0e9; for (const auto& c : clipboard) first = juce::jmin (first, c.startBeat);
        selected.clear();
        for (auto c : clipboard) { c.startBeat += at - first; c.id = state.nextClipId++; selected.insert (c.id); state.clips.push_back (c); }
        state.publishRuntime();
    }
    template <typename Fn> void edit (Fn fn)
    {
        for (auto& c : state.clips) if (selected.count (c.id) > 0) fn (c);
        state.publishRuntime(); repaint();
    }
    void setup (juce::Slider& s, double lo, double hi, const char* suffix, float ArrangementClip::* field)
    {
        s.setSliderStyle (juce::Slider::LinearBar); s.setRange (lo, hi, 0.01);
        s.setValue (lo < 0 ? 0.0 : 1.0); s.setTextValueSuffix (suffix);
        s.onDragStart = [this] { state.checkpoint(); };
        s.onValueChange = [this, &s, field] { edit ([&] (ArrangementClip& c) { c.*field = (float) s.getValue(); }); };
    }

    SequencerModel& model; AdvancedWorkflowState& state; AudioEngine& engine;
    juce::Slider gain, pitch, stretch; juce::ToggleButton loop { "Loop pattern" }; juce::TextButton addTrack { "+ Track" };
    std::set<int> selected; std::vector<ArrangementClip> clipboard; std::map<int, std::vector<float>> peaks;
    juce::Point<float> last, anchor; juce::Rectangle<float> band;
    double zoom = 28.0, scroll = 0.0, cursor = 0.0; int firstTrack = 0, mode = 0, active = 0;
};
}
