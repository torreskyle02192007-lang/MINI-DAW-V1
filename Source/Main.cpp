#include "MainComponent.h"

class MiniDawApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Mini DAW"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String&) override
    {
        lnf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
        lnf.setColour (juce::Slider::thumbColourId,             daw::theme::accent);
        lnf.setColour (juce::Slider::rotarySliderFillColourId,  daw::theme::accent);
        lnf.setColour (juce::Slider::trackColourId,             daw::theme::accent.darker (0.3f));
        lnf.setColour (juce::TextButton::buttonColourId,        juce::Colour (0xff2c3039));
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

        window = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        window = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, daw::theme::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new daw::MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (900, 560, 4000, 4000);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            auto& desktop = juce::Desktop::getInstance();
            if (key.getKeyCode() == juce::KeyPress::F11Key) { daw::toggleFullScreen (this); return true; }
            if (key == juce::KeyPress::escapeKey && desktop.getKioskModeComponent() == this) { daw::toggleFullScreen (this); return true; }
            return DocumentWindow::keyPressed (key);
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    juce::LookAndFeel_V4 lnf;               // declared before window: outlives it
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (MiniDawApplication)
