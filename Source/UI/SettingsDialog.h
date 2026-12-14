#pragma once
#include "Theme.h"

namespace daw
{
/** Non-modal dialog hosting JUCE's built-in device selector (driver type: ASIO / CoreAudio /
    WASAPI..., input/output device, sample rate, buffer size, MIDI inputs). The DialogWindow
    deletes itself when closed; the AudioDeviceManager outlives it. */
inline void showAudioSettings (juce::AudioDeviceManager& dm, juce::Component* centreAround)
{
    auto* selector = new juce::AudioDeviceSelectorComponent (dm,
                                                             0, 8,     // inputs: for recording
                                                             0, 2,     // outputs: up to a stereo pair
                                                             true,     // show MIDI inputs (used from Phase 2)
                                                             false,    // MIDI outputs
                                                             true,     // channels as stereo pairs
                                                             false);   // show advanced options (buffer size)
    selector->setSize (520, 460);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (selector);
    o.dialogTitle = "Audio / MIDI Settings";
    o.dialogBackgroundColour = theme::background;
    o.componentToCentreAround = centreAround;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}
}
