#pragma once

#include "Core/SyncConfig.h"
#include "Core/SyncEngine.h"
#include "StageSyncLookAndFeel.h"
#include "TargetCardComponent.h"
#include "VersionBrowserPanel.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace stagesync
{

class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;

    StageSyncLookAndFeel lookAndFeel;
    SyncConfig config;

    std::array<std::optional<DiffPlan>, 3> cachedDiffs;
    std::array<std::unique_ptr<TargetCardComponent>, 3> cards;

    juce::Label appTitleLabel;
    juce::Label appSubtitleLabel;
    juce::TextButton manualBtn;
    juce::TextButton sourceSettingsBtn;
    juce::TextButton checkAllBtn;
    juce::TextButton syncAllDueBtn;

    juce::TextButton tabSyncBtn;
    juce::TextButton tabVersionsBtn;
    int activeTabIndex { 0 };

    VersionBrowserPanel versionBrowser;

    juce::Label progressPhaseLabel;
    juce::Label progressFileLabel;
    double progressBarValue { 0.0 };
    juce::ProgressBar progressBar { progressBarValue };
    juce::TextButton cancelJobBtn;
    juce::TextEditor logEditor;

    std::thread workerThread;
    std::atomic<bool> jobRunning { false };
    std::atomic<bool> cancelRequested { false };
    std::mutex progressMutex;
    SyncProgress sharedProgress;
    int slowPollCounter { 0 };

    std::shared_ptr<juce::FileChooser> activeChooser;

    void refreshCards();
    void switchTab(int tabIdx);
    void appendLog(const juce::String& line);
    void openManual();

    void browsePrimaryPath(TargetKind kind);
    void browseSecondaryPath(TargetKind kind);

    void startCheckAllTargets();
    void startSyncAllDueTargets();
    void executeBatchSync(const std::vector<TargetKind>& kindsToSync, const juce::String& userNote);
    void startDiffPreview(TargetKind kind, bool syncActionMode);
    void startExecuteSync(TargetKind kind, const juce::String& userNote);
    void startUsbPullPreview(const juce::File& explicitSnapshotDir = {});
    void startExecuteUsbPull(const juce::File& snapshotDir, const juce::String& userNote);
    void startVerifySha256(TargetKind kind);
    void joinFinishedWorkerIfNeeded();
};

} // namespace stagesync
