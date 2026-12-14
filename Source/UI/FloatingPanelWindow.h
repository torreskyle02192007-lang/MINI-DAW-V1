#pragma once
#include "Theme.h"
#include "../Curves.h"

namespace daw
{
/** A non-owning, resizable floating host for an existing workspace component.
    The panel remains owned by MainComponent; closing this host asks the owner to dock it again. */
class FloatingPanelWindow final : public juce::DocumentWindow
{
public:
    FloatingPanelWindow (const juce::String& title, juce::Component& panel,
                         std::function<void()> onClose, juce::Rectangle<int> initialBounds)
        : juce::DocumentWindow (title, theme::panel, juce::DocumentWindow::allButtons),
          closeCallback (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        setResizable (true, true);
        setResizeLimits (360, 220, 2600, 1800);
        setContentNonOwned (&panel, false);
        setBounds (initialBounds);
        juce::Desktop::getInstance().getAnimator().fadeIn (this, 180);
        toFront (true);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.getKeyCode() == juce::KeyPress::F11Key) { toggleFullScreen (this); return true; }
        return juce::DocumentWindow::keyPressed (key);
    }

    ~FloatingPanelWindow() override { leaveFullScreen(); }

    void closeButtonPressed() override
    {
        leaveFullScreen();
        setVisible (false);
        if (closeCallback) closeCallback();
    }

private:
    void leaveFullScreen() { if (juce::Desktop::getInstance().getKioskModeComponent() == this) toggleFullScreen (this); }
    std::function<void()> closeCallback;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FloatingPanelWindow)
};
}
