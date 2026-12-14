#pragma once
#include "Theme.h"
#include "../SequencerModel.h"

namespace daw
{
/** Click: add point. Drag: move. Right-click: delete. Alt-drag or wheel: bend the segment. */
class CurveCanvas final : public juce::Component, private juce::Timer
{
public:
    explicit CurveCanvas (SequencerModel& m) : model (m) { startTimerHz (60); }
    void setLane (int l) { lane = l; drag = hover = -1; repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto& c = model.curves[(size_t) lane];
        auto a = area();
        g.setColour (juce::Colour (0xff171b22)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        for (int i = 0; i <= 16; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (i % 4 == 0 ? 0.22f : 0.07f));
            g.drawVerticalLine ((int) (a.getX() + a.getWidth() * i / 16.0f), a.getY(), a.getBottom());
        }
        for (int i = 0; i <= 4; ++i) g.drawHorizontalLine ((int) (a.getY() + a.getHeight() * i / 4.0f), a.getX(), a.getRight());
        juce::Path p;
        for (int i = 0; i < kCurveRes; ++i)
        {
            const auto pt = screen ((float) i / (kCurveRes - 1), c.table[(size_t) i].load());
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        const auto colour = juce::Colour (0xff4bd6b0);
        auto fill = p; fill.lineTo (a.getBottomRight()); fill.lineTo (a.getBottomLeft()); fill.closeSubPath();
        g.setColour (colour.withAlpha (0.14f)); g.fillPath (fill);
        g.setColour (colour); g.strokePath (p, juce::PathStrokeType (2.5f));
        for (int i = 0; i < (int) c.points.size(); ++i)
        {
            const float r = i == hover ? 5.0f + 3.0f * glow : 5.0f;
            const auto pt = screen (c.points[(size_t) i].x, c.points[(size_t) i].y);
            g.setColour (i == hover ? juce::Colours::white : colour); g.fillEllipse (pt.x - r, pt.y - r, r * 2, r * 2);
        }
        if (head >= 0.0f)
        {
            const auto pt = screen (head, c.at (head));
            g.setColour (juce::Colours::orange); g.drawVerticalLine ((int) pt.x, a.getY(), a.getBottom());
            g.fillEllipse (pt.x - 4, pt.y - 4, 8, 8);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; glow = 0; repaint(); } }
    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& c = model.curves[(size_t) lane];
        const int h = hit (e.position);
        if (e.mods.isAltDown()) { drag = -1; bendIndex = segment (e.position.x); startBend = c.points[(size_t) bendIndex].bend; return; }
        bendIndex = -1;
        if (e.mods.isPopupMenu())
        {
            if (h > 0 && h < (int) c.points.size() - 1) { c.points.erase (c.points.begin() + h); hover = -1; changed(); }
            drag = -1; return;
        }
        drag = h;
        if (h < 0 && (int) c.points.size() < kCurveMaxPoints)
        {
            drag = segment (e.position.x) + 1;
            c.points.insert (c.points.begin() + drag, { 0, 0, 0 });
            move (e.position);
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (bendIndex >= 0) setBend (bendIndex, startBend - e.getDistanceFromDragStartY() / 100.0f);
        else if (drag >= 0) move (e.position);
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int s = segment (e.position.x);
        setBend (s, model.curves[(size_t) lane].points[(size_t) s].bend + w.deltaY);
    }
private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (14.0f); }
    juce::Point<float> screen (float x, float y) const
    { auto a = area(); return { a.getX() + x * a.getWidth(), a.getBottom() - y * a.getHeight() }; }
    int hit (juce::Point<float> m) const
    {
        const auto& p = model.curves[(size_t) lane].points;
        for (int i = 0; i < (int) p.size(); ++i) if (screen (p[(size_t) i].x, p[(size_t) i].y).getDistanceFrom (m) < 9.0f) return i;
        return -1;
    }
    int segment (float mx) const
    {
        const auto& p = model.curves[(size_t) lane].points;
        int s = 0; while (s + 2 < (int) p.size() && screen (p[(size_t) s + 1].x, 0).x < mx) ++s;
        return s;
    }
    void move (juce::Point<float> m)
    {
        auto& p = model.curves[(size_t) lane].points;
        auto a = area(); auto& pt = p[(size_t) drag];
        pt.y = juce::jlimit (0.0f, 1.0f, (a.getBottom() - m.y) / a.getHeight());
        if (drag > 0 && drag < (int) p.size() - 1)
            pt.x = juce::jlimit (p[(size_t) drag - 1].x, p[(size_t) drag + 1].x, (m.x - a.getX()) / a.getWidth());
        else pt.x = drag == 0 ? 0.0f : 1.0f;
        changed();
    }
    void setBend (int s, float b) { model.curves[(size_t) lane].points[(size_t) s].bend = juce::jlimit (-1.0f, 1.0f, b); changed(); }
    void changed() { model.curves[(size_t) lane].bake(); repaint(); }
    void timerCallback() override
    {
        if (! isShowing()) return;
        const int step = model.currentStep.load();
        const float next = step < 0 ? -1.0f : step / 16.0f;
        // ease towards the playing step so the playhead glides
        head = (next < 0 || next < head - 0.5f || head < 0) ? next : head + (next - head) * 0.3f;
        glow += (1.0f - glow) * 0.2f;
        repaint();
    }
    SequencerModel& model;
    int lane = 0, drag = -1, hover = -1, bendIndex = -1;
    float head = -1.0f, glow = 0.0f, startBend = 0.0f;
};

class AutomationStudio final : public juce::Component
{
public:
    explicit AutomationStudio (SequencerModel& m) : model (m), canvas (m)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &laneBox, &typeBox, &targetBox, &param, &on, &copy, &paste, &clear, &full, &help, &canvas })
            addAndMakeVisible (c);
        for (int i = 0; i < kCurveLanes; ++i) laneBox.addItem ("Clip " + juce::String (i + 1), i + 1);
        typeBox.addItemList ({ "Track volume", "Track pan", "Track low-pass filter", "Plugin parameter", "Mixer volume", "Mixer pan" }, 1);
        param.setSliderStyle (juce::Slider::IncDecButtons); param.setRange (0, 2047, 1); param.setTextValueSuffix (" param");
        help.setText ("Click: add point. Drag: move. Right-click: delete. Alt-drag / wheel: Bezier bend. F11: full screen.", juce::dontSendNotification);
        laneBox.onChange = [this] { sync(); };
        typeBox.onChange = [this] { auto& c = lane(); c.type = typeBox.getSelectedId() - 1; c.target = 0; c.reset (c.type); sync(); };
        targetBox.onChange = [this] { lane().target = targetBox.getSelectedId() - 1; };
        param.onValueChange = [this] { lane().parameter = (int) param.getValue(); };
        on.onClick = [this] { lane().enabled = on.getToggleState(); };
        copy.onClick = [this] { clip = lane().encode(); clipType = lane().type; };
        paste.onClick = [this] { if (clip.isEmpty()) return; lane().type = clipType; lane().decode (clip); sync(); };
        clear.onClick = [this] { lane().reset (lane().type); canvas.repaint(); };
        full.onClick = [this] { toggleFullScreen (getTopLevelComponent()); };
        laneBox.setSelectedId (1);
        setSize (900, 560);
    }
    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (32), bar = r.removeFromBottom (32);
        help.setBounds (r.removeFromBottom (26));
        r.removeFromTop (8); canvas.setBounds (r);
        auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int w) { c.setBounds (row.removeFromLeft (w)); row.removeFromLeft (8); };
        place (top, laneBox, 100); place (top, typeBox, 180); place (top, targetBox, 120); place (top, param, 140); place (top, on, 90);
        place (bar, copy, 100); place (bar, paste, 100); place (bar, clear, 80); place (bar, full, 110);
    }
private:
    CurveLane& lane() { return model.curves[(size_t) juce::jmax (0, laneBox.getSelectedId() - 1)]; }
    void sync()
    {
        auto& c = lane(); const int t = c.type;
        typeBox.setSelectedId (t + 1, juce::dontSendNotification);
        targetBox.clear (juce::dontSendNotification);
        if (t <= curveFilter) for (int i = 0; i < kNumTracks; ++i) targetBox.addItem (kTrackNames[i], i + 1);
        else for (int i = 0; i < kNumInserts; ++i) targetBox.addItem (i == 0 ? juce::String ("Master") : "Insert " + juce::String (i), i + 1);
        targetBox.setSelectedId (c.target + 1, juce::dontSendNotification);
        param.setValue (c.parameter, juce::dontSendNotification); param.setEnabled (t == curvePlugin);
        on.setToggleState (c.enabled, juce::dontSendNotification);
        canvas.setLane (laneBox.getSelectedId() - 1);
    }
    SequencerModel& model;
    juce::ComboBox laneBox, typeBox, targetBox;
    juce::Slider param;
    juce::ToggleButton on { "Enable" };
    juce::TextButton copy { "Copy clip" }, paste { "Paste clip" }, clear { "Reset" }, full { "Full screen" };
    juce::Label help;
    juce::String clip; int clipType = 0;
    CurveCanvas canvas;
};

class AutomationStudioWindow final : public juce::DocumentWindow
{
public:
    explicit AutomationStudioWindow (SequencerModel& m)
        : juce::DocumentWindow ("MiniDAW - Automation Studio", theme::background, juce::DocumentWindow::allButtons)
    { setUsingNativeTitleBar (true); setContentOwned (new AutomationStudio (m), true); setResizable (true, true);
      setResizeLimits (720, 400, 4000, 3000); centreWithSize (getWidth(), getHeight()); }
    ~AutomationStudioWindow() override { leaveFullScreen(); }
    void open()
    {
        if (! isVisible()) juce::Desktop::getInstance().getAnimator().fadeIn (this, 180);
        toFront (true);
    }
    void closeButtonPressed() override { leaveFullScreen(); setVisible (false); }
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.getKeyCode() == juce::KeyPress::F11Key) { toggleFullScreen (this); return true; }
        if (key == juce::KeyPress::escapeKey) { leaveFullScreen(); return true; }
        return false;
    }
private:
    void leaveFullScreen() { if (juce::Desktop::getInstance().getKioskModeComponent() == this) toggleFullScreen (this); }
};
}
