#pragma once
#include "Theme.h"

namespace daw
{
/** Song arrangement: 4 lanes x 64 bars. Click/drag to paint the selected pattern;
    right-click erases. Ctrl+wheel zooms around the pointer; Shift+wheel scrolls. */
class PlaylistView : public juce::Component, private juce::Timer
{
public:
    explicit PlaylistView (SequencerModel& m) : model (m)
    {
        setWantsKeyboardFocus (true);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        const float cw = cellW(), lh = laneH();
        g.setColour (theme::textMuted);
        g.setFont (11.0f);
        g.drawText ("ARRANGEMENT", 7, 0, labelW - 8, headerH, juce::Justification::centredLeft);
        g.setColour (theme::accent.withAlpha (0.9f));
        g.drawText ("Zoom " + juce::String (zoom, 1) + "x", getWidth() - 74, 0, 68, headerH,
                    juce::Justification::centredRight);

        const int first = firstVisibleBar();
        const int last = juce::jmin (kPlaylistBars, first + visibleBars());
        for (int bar = first; bar < last; ++bar)
        {
            const float x = labelW + (bar - firstBar) * cw;
            if (bar % 4 == 0)
            {
                g.setColour (theme::textMuted);
                g.drawText (juce::String (bar + 1), (int) x + 2, 0, (int) (cw * 4), headerH,
                            juce::Justification::centredLeft);
            }
            g.setColour (bar % 4 == 0 ? theme::border : theme::border.withAlpha (0.35f));
            g.drawVerticalLine ((int) x, (float) headerH, (float) getHeight());
        }

        const int playBar = (model.playing.load() && model.songMode.load()) ? model.currentBar.load() : -1;
        for (int lane = 0; lane < kPlaylistLanes; ++lane)
        {
            const float y = headerH + lane * lh;
            g.setColour (theme::panelRaised);
            g.fillRect (0.0f, y, (float) labelW - 2.0f, lh - 1.0f);
            g.setColour (theme::textMuted);
            g.drawText ("Track " + juce::String (lane + 1), 7, (int) y, labelW - 10, (int) lh,
                        juce::Justification::centredLeft);
            for (int bar = first; bar < last; ++bar)
            {
                const float x = labelW + (bar - firstBar) * cw;
                auto r = juce::Rectangle<float> (x, y, cw, lh).reduced (1.0f);
                const int pat = model.playlist[(size_t) lane][(size_t) bar].load (std::memory_order_relaxed);
                g.setColour (pat >= 0 ? theme::patternColours[pat]
                                      : ((bar / 4) % 2 == 0 ? theme::cellOffA : theme::cellOffB));
                g.fillRoundedRectangle (r, 3.0f);
                if (pat >= 0 && cw >= 13.0f)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.72f));
                    g.drawText ("P" + juce::String (pat + 1), r, juce::Justification::centred);
                }
            }
        }

        if (playBar >= first && playBar < last)
        {
            const float x = labelW + (playBar - firstBar) * cw;
            g.setColour (theme::accent.withAlpha (0.22f));
            g.fillRect (juce::Rectangle<float> (x, (float) headerH, cw, lh * kPlaylistLanes));
            g.setColour (theme::accent);
            g.drawVerticalLine ((int) x, (float) headerH, (float) getHeight());
        }

        // Scroll-position overview bar.
        // Selected arrangement cell outline.
        if (selectedBar >= first && selectedBar < last)
        {
            const int lo = juce::jmin (selectedBar, rangeEnd), hi = juce::jmax (selectedBar, rangeEnd);
            for (int b = lo; b <= hi; ++b)
            {
                if (b < first || b >= last) continue;
                const float rx = labelW + (b - firstBar) * cw;
                const float ry = headerH + selectedLane * lh;
                g.setColour (theme::accent.withAlpha (0.10f));
                g.fillRect (juce::Rectangle<float> (rx + 1.0f, ry + 1.0f, cw - 2.0f, lh - 2.0f));
            }
            const float sx = labelW + (selectedBar - firstBar) * cw;
            const float sy = headerH + selectedLane * lh;
            g.setColour (theme::accent);
            g.drawRoundedRectangle (juce::Rectangle<float> (sx + 1.0f, sy + 1.0f, cw - 2.0f, lh - 2.0f), 3.0f, 1.5f);
        }

        const float overviewY = (float) getHeight() - 3.0f;
        g.setColour (theme::border);
        g.fillRect ((float) labelW, overviewY, (float) getWidth() - labelW, 2.0f);
        const float thumbW = juce::jmax (12.0f, ((float) visibleBars() / kPlaylistBars) * ((float) getWidth() - labelW));
        const float thumbX = labelW + ((float) firstBar / kPlaylistBars) * ((float) getWidth() - labelW);
        g.setColour (theme::accent);
        g.fillRect (thumbX, overviewY, juce::jmin (thumbW, (float) getWidth() - thumbX - 1.0f), 2.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (e.mods.isMiddleButtonDown())
        {
            panning = true;
            panStartX = e.x;
            panStartBar = firstBar;
            return;
        }
        auto c = cellAt (e.getPosition());
        if (c.x < 0) return;
        if (e.mods.isShiftDown()) rangeEnd = c.x;
        else { selectedBar = c.x; rangeEnd = c.x; }
        selectedLane = c.y;
        const int cur = model.currentPattern.load();
        const int existing = model.playlist[(size_t) c.y][(size_t) c.x].load();
        paintValue = (e.mods.isPopupMenu() || existing == cur) ? -1 : cur;
        apply (c);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (panning)
        {
            const int bars = juce::roundToInt ((float) (panStartX - e.x) / juce::jmax (1.0f, cellW()));
            setFirstBar (panStartBar + bars);
            return;
        }
        auto c = cellAt (e.getPosition());
        if (c.x >= 0) apply (c);
    }

    void mouseUp (const juce::MouseEvent&) override { panning = false; }

    bool keyPressed (const juce::KeyPress& key) override
    {
        // Non-destructive bar-level arrangement editing. The clipboard is local to this view.
        const int code = key.getKeyCode();
        if (key.getModifiers().isCommandDown() && code == 'C')
        {
            sectionClipboard.clear();
            const int lo = juce::jmin (selectedBar, rangeEnd), hi = juce::jmax (selectedBar, rangeEnd);
            for (int b = lo; b <= hi; ++b)
                sectionClipboard.push_back (model.playlist[(size_t) selectedLane][(size_t) b].load());
            return true;
        }
        if (key.getModifiers().isCommandDown() && code == 'V')
        {
            for (size_t i = 0; i < sectionClipboard.size() && selectedBar + (int) i < kPlaylistBars; ++i)
                model.playlist[(size_t) selectedLane][(size_t) (selectedBar + (int) i)].store (sectionClipboard[i]);
            rangeEnd = juce::jmin (kPlaylistBars - 1, selectedBar + (int) sectionClipboard.size() - 1);
            repaint(); return true;
        }
        if (code == 'D')
        {
            const int lo = juce::jmin (selectedBar, rangeEnd), hi = juce::jmax (selectedBar, rangeEnd);
            const int length = hi - lo + 1;
            const int dest = juce::jmin (kPlaylistBars - length, hi + 1);
            std::vector<int> copy;
            for (int b = lo; b <= hi; ++b) copy.push_back (model.playlist[(size_t) selectedLane][(size_t) b].load());
            for (int i = 0; i < length; ++i) model.playlist[(size_t) selectedLane][(size_t) (dest + i)].store (copy[(size_t) i]);
            selectedBar = dest; rangeEnd = dest + length - 1; repaint(); return true;
        }
        if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
        { model.playlist[(size_t) selectedLane][(size_t) selectedBar].store (-1); repaint(); return true; }
        return false;
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (e.mods.isCtrlDown())
        {
            const int anchor = barAtX (e.x);
            zoom = juce::jlimit (1.0f, 8.0f, zoom * (wheel.deltaY > 0.0f ? 1.2f : 1.0f / 1.2f));
            const int newVisible = visibleBars();
            firstBar = juce::jlimit (0, juce::jmax (0, kPlaylistBars - newVisible),
                                      anchor - juce::roundToInt ((float) (e.x - labelW) / cellW()));
        }
        else
        {
            const float delta = (e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
                                  ? (std::abs (wheel.deltaX) > 0.0f ? wheel.deltaX : wheel.deltaY)
                                  : wheel.deltaY;
            setFirstBar (firstBar - juce::roundToInt (delta * 6.0f));
        }
        repaint();
    }

private:
    static constexpr int labelW = 76, headerH = 22;
    float zoom = 1.0f;
    int firstBar = 0;
    bool panning = false;
    int panStartX = 0, panStartBar = 0;
    int selectedBar = 0, rangeEnd = 0, selectedLane = 0;
    std::vector<int> sectionClipboard;

    int visibleBars() const
    {
        const float base = (float) juce::jmax (1, getWidth() - labelW) / (float) kPlaylistBars;
        return juce::jlimit (1, kPlaylistBars, (int) std::ceil ((float) (getWidth() - labelW) / (base * zoom)));
    }
    int firstVisibleBar() const { return juce::jlimit (0, kPlaylistBars - 1, firstBar); }
    float cellW() const { return (float) juce::jmax (1, getWidth() - labelW) / (float) visibleBars(); }
    float laneH() const { return (float) juce::jmax (1, getHeight() - headerH - 4) / (float) kPlaylistLanes; }
    int barAtX (int x) const
    { return juce::jlimit (0, kPlaylistBars - 1, firstBar + (int) ((float) (x - labelW) / cellW())); }
    void setFirstBar (int b) { firstBar = juce::jlimit (0, juce::jmax (0, kPlaylistBars - visibleBars()), b); repaint(); }

    juce::Point<int> cellAt (juce::Point<int> p) const
    {
        if (p.x < labelW || p.y < headerH || p.x >= getWidth() || p.y >= getHeight() - 3) return { -1, -1 };
        const int bar = barAtX (p.x);
        const int lane = (int) ((float) (p.y - headerH) / laneH());
        if (! juce::isPositiveAndBelow (lane, kPlaylistLanes)) return { -1, -1 };
        return { bar, lane };
    }

    void apply (juce::Point<int> c)
    {
        model.playlist[(size_t) c.y][(size_t) c.x].store (paintValue);
        repaint();
    }

    void timerCallback() override { repaint(); }
    SequencerModel& model;
    int paintValue = -1;
};
}
