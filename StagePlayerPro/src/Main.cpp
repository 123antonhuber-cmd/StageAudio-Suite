#include "System/RuntimeHardening.h"
#include "System/ShowBlackboxLog.h"
#include "UI/MainComponent.h"
#include "UI/StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

class StagePlayerApplication : public juce::JUCEApplication
{
public:
    StagePlayerApplication() = default;

    const juce::String getApplicationName() override       { return "StagePlayerPro"; }
    const juce::String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override             { return false; }

    static juce::File getAppStateDirectory()
    {
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("StagePlayerPro");
    }

    void initialise(const juce::String& /*commandLine*/) override
    {
        const auto logDir = stage::ShowBlackboxLog::getDefaultLogDirectory();
        const auto crashDir = stage::RuntimeHardening::getDefaultCrashDirectory();
        const auto stateDir = getAppStateDirectory();

        stage::ShowBlackboxLog::instance().start(logDir);
        stage::RuntimeHardening::installCrashHandler(crashDir);
        const auto recoveryInfo = stage::RuntimeHardening::markSessionStartedAndInspectPrevious(stateDir, crashDir);

        stage::ShowBlackboxLog::instance().log(stage::BlackboxLevel::Info,
                                               "SYSTEM",
                                               "StagePlayer Pro gestartet (v" + getApplicationVersion() + ")");

        mainWindow = std::make_unique<MainWindow>("StagePlayer Pro", recoveryInfo);
    }

    void shutdown() override
    {
        mainWindow.reset();
        stage::RuntimeHardening::restoreNormalPowerAndPriority();
        stage::RuntimeHardening::markSessionCleanShutdown(getAppStateDirectory());
        stage::ShowBlackboxLog::instance().log(stage::BlackboxLevel::Info, "SYSTEM", "StagePlayer sauber beendet.");
        stage::ShowBlackboxLog::instance().stop();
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

    void anotherInstanceStarted(const juce::String& /*commandLine*/) override {}

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow(const juce::String& name,
                   const stage::RuntimeHardening::StartupRecoveryInfo& recoveryInfo)
            : DocumentWindow(name + stage::utf8(" — Multi-Track Live Backing, MIDI & Light Player"),
                             stage::StageColours::bgMain,
                             DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);
            auto* comp = new stage::MainComponent(recoveryInfo);
            mainCompPtr = comp;
            setContentOwned(comp, true);
            setResizable(true, true);
            setResizeLimits(900, 620, 4096, 2560);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }

        stage::MainComponent* getMainComponent() const noexcept { return mainCompPtr; }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        stage::MainComponent* mainCompPtr { nullptr };
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(StagePlayerApplication)
