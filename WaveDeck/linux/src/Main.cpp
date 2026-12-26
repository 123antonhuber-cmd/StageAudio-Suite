#include "UI/MainComponent.h"

namespace wavedeck
{

class WaveDeckApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "WaveDeck"; }
    const juce::String getApplicationVersion() override { return "1.3.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String& commandLine) override
    {
        int inst = 1;
        if (commandLine.contains("--instance="))
        {
            inst = juce::jmax(1, commandLine.fromFirstOccurrenceOf("--instance=", false, false)
                                        .upToFirstOccurrenceOf(" ", false, false).getIntValue());
        }
        mainWindow_ = std::make_unique<MainWindow>("WaveDeck [" + juce::String(inst) + u8("] \xe2\x80\x94 Pro Audio Mediaplayer"), inst);
    }

    void shutdown() override
    {
        mainWindow_.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow(const juce::String& name, int inst)
            : juce::DocumentWindow(name, juce::Colour(0xff0d1118), juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);
            setContentOwned(new MainComponent(inst), true);
            setResizable(true, true);
            setResizeLimits(960, 600, 3840, 2160);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

    std::unique_ptr<MainWindow> mainWindow_;
};

} // namespace wavedeck

START_JUCE_APPLICATION(wavedeck::WaveDeckApplication)
