#include "UI/MainComponent.h"
#include <juce_gui_basics/juce_gui_basics.h>

class StageRecApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "StageRec"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise(const juce::String&) override
    {
        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr && mainWindow->getMainComponent() != nullptr)
        {
            mainWindow->getMainComponent()->requestApplicationQuit([this]() { quit(); });
            return;
        }
        quit();
    }

    void anotherInstanceStarted(const juce::String&) override {}

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name + stagerec::utf8(" — Multitrack-Recorder & Virtual Soundcheck"),
                             stagerec::StageRecColours::bgMain,
                             DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);
            auto* comp = new stagerec::MainComponent();
            mainCompPtr = comp;
            setContentOwned(comp, true);
            setResizable(true, true);
            setResizeLimits(960, 620, 4096, 2560);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }

        stagerec::MainComponent* getMainComponent() const noexcept { return mainCompPtr; }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        stagerec::MainComponent* mainCompPtr { nullptr };
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(StageRecApplication)
