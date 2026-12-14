#pragma once
#include "Theme.h"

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
        setVisible (true);
        toFront (true);
    }

    void closeButtonPressed() override
    {
        setVisible (false);
        if (closeCallback) closeCallback();
    }

private:
    std::function<void()> closeCallback;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FloatingPanelWindow)
};
}
