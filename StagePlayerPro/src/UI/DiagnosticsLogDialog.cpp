#include "DiagnosticsLogDialog.h"
#include <algorithm>
#include <cmath>

namespace stage
{

void DiagnosticsLogContent::LogListModel::paintListBoxItem(int rowNumber,
                                                           juce::Graphics& g,
                                                           int width,
                                                           int height,
                                                           bool rowIsSelected)
{
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= owner.filteredLogEntries.size())
        return;

    const auto& entry = owner.filteredLogEntries[static_cast<size_t>(rowNumber)];

    if (rowIsSelected)
        g.fillAll(StageColours::accentCyan.withAlpha(0.18f));
    else if ((rowNumber % 2) == 1)
        g.fillAll(StageColours::bgCard.withAlpha(0.55f));
    else
        g.fillAll(StageColours::bgMain);

    juce::Colour textCol = StageColours::textPrimary;
    if (entry.level == BlackboxLevel::Error)
        textCol = StageColours::stopRed.brighter(0.25f);
    else if (entry.level == BlackboxLevel::Warning)
        textCol = StageColours::warningAmber.brighter(0.15f);

    g.setColour(textCol);
    g.setFont(juce::Font(juce::FontOptions(12.2f)));
    g.drawText(entry.formatLine(), 8, 0, std::max(10, width - 16), height, juce::Justification::centredLeft, true);
}

DiagnosticsLogContent::DiagnosticsLogContent(AppConfigData& configDataRef,
                                             StageEngine& engineRef,
                                             juce::AudioDeviceManager& deviceManagerRef,
                                             MidiRemoteController& midiRemoteRef,
                                             HardwareStatusProvider provider)
    : configData(configDataRef),
      engine(engineRef),
      deviceManager(deviceManagerRef),
      midiRemote(midiRemoteRef),
      hwProvider(std::move(provider))
{
    auto styleToggle = [](juce::ToggleButton& tb)
    {
        tb.setColour(juce::ToggleButton::textColourId, StageColours::textPrimary);
        tb.setColour(juce::ToggleButton::tickColourId, StageColours::accentCyan);
    };

    sleepPreventToggle.setToggleState(configData.preventSystemSleepEnabled, juce::dontSendNotification);
    sleepPreventToggle.onClick = [this]()
    {
        configData.preventSystemSleepEnabled = sleepPreventToggle.getToggleState();
        if (hwProvider.applyRuntimeSettings)
            hwProvider.applyRuntimeSettings();
        refreshDiagnostics();
    };
    styleToggle(sleepPreventToggle);
    addAndMakeVisible(sleepPreventToggle);

    highPriorityToggle.setToggleState(configData.highPriorityAudioEnabled, juce::dontSendNotification);
    highPriorityToggle.onClick = [this]()
    {
        configData.highPriorityAudioEnabled = highPriorityToggle.getToggleState();
        if (hwProvider.applyRuntimeSettings)
            hwProvider.applyRuntimeSettings();
        refreshDiagnostics();
    };
    styleToggle(highPriorityToggle);
    addAndMakeVisible(highPriorityToggle);

    confirmExitToggle.setToggleState(configData.confirmBeforeExitEnabled, juce::dontSendNotification);
    confirmExitToggle.onClick = [this]()
    {
        configData.confirmBeforeExitEnabled = confirmExitToggle.getToggleState();
        if (hwProvider.applyRuntimeSettings)
            hwProvider.applyRuntimeSettings();
        refreshDiagnostics();
    };
    styleToggle(confirmExitToggle);
    addAndMakeVisible(confirmExitToggle);

    liveLockSpaceToggle.setToggleState(configData.liveLockSpacebarTransportEnabled, juce::dontSendNotification);
    liveLockSpaceToggle.onClick = [this]()
    {
        configData.liveLockSpacebarTransportEnabled = liveLockSpaceToggle.getToggleState();
        if (hwProvider.applyRuntimeSettings)
            hwProvider.applyRuntimeSettings();
        refreshDiagnostics();
    };
    styleToggle(liveLockSpaceToggle);
    addAndMakeVisible(liveLockSpaceToggle);

    systemStatusLabel.setJustificationType(juce::Justification::topLeft);
    systemStatusLabel.setFont(juce::Font(juce::FontOptions(11.8f)));
    systemStatusLabel.setColour(juce::Label::textColourId, StageColours::textMuted);
    addAndMakeVisible(systemStatusLabel);

    softLimiterToggle.setToggleState(configData.outputSoftLimiterEnabled, juce::dontSendNotification);
    softLimiterToggle.onClick = [this]()
    {
        configData.outputSoftLimiterEnabled = softLimiterToggle.getToggleState();
        if (hwProvider.applyRuntimeSettings)
            hwProvider.applyRuntimeSettings();
        refreshDiagnostics();
    };
    styleToggle(softLimiterToggle);
    addAndMakeVisible(softLimiterToggle);

    resetDiagBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    resetDiagBtn.onClick = [this]()
    {
        if (hwProvider.resetAudioDiagCounters)
            hwProvider.resetAudioDiagCounters();
        else
            engine.resetAudioDiagnosticsCounters();
        refreshDiagnostics();
    };
    addAndMakeVisible(resetDiagBtn);

    audioDiagLabel.setJustificationType(juce::Justification::topLeft);
    audioDiagLabel.setFont(juce::Font(juce::FontOptions(11.8f)));
    audioDiagLabel.setColour(juce::Label::textColourId, StageColours::textPrimary);
    addAndMakeVisible(audioDiagLabel);

    checkHardwareNowBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    checkHardwareNowBtn.onClick = [this]()
    {
        if (hwProvider.triggerWatchdogCheckNow)
            hwProvider.triggerWatchdogCheckNow();
        refreshDiagnostics();
        refreshLogEntries(true);
    };
    addAndMakeVisible(checkHardwareNowBtn);

    openCrashFolderBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    openCrashFolderBtn.onClick = []()
    {
        const auto dir = RuntimeHardening::getDefaultCrashDirectory();
        if (!dir.isDirectory())
            dir.createDirectory();
        dir.revealToUser();
    };
    addAndMakeVisible(openCrashFolderBtn);

    hwStatusLabel.setJustificationType(juce::Justification::topLeft);
    hwStatusLabel.setFont(juce::Font(juce::FontOptions(11.8f)));
    hwStatusLabel.setColour(juce::Label::textColourId, StageColours::textPrimary);
    addAndMakeVisible(hwStatusLabel);

    filterAllBtn.setButtonText(utf8("Alle Einträge"));
    filterAllBtn.onClick = [this]()
    {
        onlyWarningsAndErrors = false;
        refreshLogEntries(true);
    };
    addAndMakeVisible(filterAllBtn);

    filterWarnErrBtn.onClick = [this]()
    {
        onlyWarningsAndErrors = true;
        refreshLogEntries(true);
    };
    addAndMakeVisible(filterWarnErrBtn);

    openLogFolderBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    openLogFolderBtn.onClick = []()
    {
        const auto dir = ShowBlackboxLog::instance().getLogDirectory();
        if (dir.isDirectory())
            dir.revealToUser();
        else
            ShowBlackboxLog::getDefaultLogDirectory().revealToUser();
    };
    addAndMakeVisible(openLogFolderBtn);

    closeBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    closeBtn.onClick = [this]()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(0);
    };
    addAndMakeVisible(closeBtn);

    logListBox.setRowHeight(22);
    logListBox.setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
    logListBox.setColour(juce::ListBox::outlineColourId, StageColours::border);
    logListBox.setOutlineThickness(1);
    addAndMakeVisible(logListBox);

    refreshDiagnostics();
    refreshLogEntries(true);
    startTimerHz(4);
    setSize(900, 620);
}

DiagnosticsLogContent::~DiagnosticsLogContent()
{
    stopTimer();
}

void DiagnosticsLogContent::timerCallback()
{
    refreshDiagnostics();
    refreshLogEntries(false);
}

void DiagnosticsLogContent::refreshDiagnostics()
{
    const bool sleepOn = RuntimeHardening::isSleepPreventionActive();
    const bool prioOn  = RuntimeHardening::isHighPriorityActive();
    const bool mmcssOn = RuntimeHardening::isAudioThreadProAudioRegistered();

    juce::String sysTxt;
    sysTxt << utf8("Standby-Schutz: ") << (sleepOn ? "AKTIV" : "Aus") << "\n"
           << utf8("Prozess-Priorität: ") << (prioOn ? "Hoch (HIGH)" : "Normal") << "\n"
           << "MMCSS Pro Audio: " << (mmcssOn ? "AKTIV" : "Standard/Inaktiv");
    systemStatusLabel.setText(sysTxt, juce::dontSendNotification);

    const auto diag = hwProvider.getLatestAudioDiag ? hwProvider.getLatestAudioDiag() : engine.consumeAudioDiagnostics();
    uint64_t totalXruns = diag.xrunCount;
    if (hwProvider.getTotalXruns)
    {
        totalXruns = hwProvider.getTotalXruns();
    }
    else if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        totalXruns += static_cast<uint64_t>(std::max(0, dev->getXRunCount()));
    }

    const float peakDb = (diag.masterPeakLinear > 1.0e-5f)
        ? juce::Decibels::gainToDecibels(diag.masterPeakLinear, -60.0f)
        : -60.0f;

    juce::String diagTxt;
    diagTxt << "Audio-CPU: " << juce::String(diag.cpuLoadPercent, 1) << " % (Peak "
            << juce::String(diag.peakCpuLoadPercent, 1) << " %)\n"
            << "XRuns / Dropouts: " << juce::String(totalXruns)
            << "  |  Callback-Alter: " << juce::String(diag.msSinceLastCallback, 0) << " ms\n"
            << "Master-Peak: " << juce::String(peakDb, 1) << " dBFS"
            << (diag.clipLatched ? ("  |  CLIP (" + juce::String(diag.clipSampleCount) + " smp)") : "  |  Kein Clipping");
    audioDiagLabel.setText(diagTxt, juce::dontSendNotification);
    audioDiagLabel.setColour(juce::Label::textColourId,
                             (diag.clipLatched || totalXruns > 0) ? StageColours::warningAmber : StageColours::textPrimary);

    juce::String audioDevTxt = "Kein Audio-Interface";
    if (auto* dev = deviceManager.getCurrentAudioDevice())
        audioDevTxt = dev->getName() + (dev->isPlaying() ? " (aktiv)" : " (gestoppt)");

    const int midiInCnt = midiRemote.getOpenInputCount();
    const int crashCnt = RuntimeHardening::getCrashDumpFileCount(RuntimeHardening::getDefaultCrashDirectory());
    const juce::String alert = hwProvider.getHardwareAlertText ? hwProvider.getHardwareAlertText() : juce::String();
    const juce::String wdLast = hwProvider.getLastWatchdogStatus ? hwProvider.getLastWatchdogStatus() : juce::String("OK");

    juce::String hwTxt;
    hwTxt << "Audio: " << audioDevTxt << "\n"
          << "MIDI-In Ports offen: " << juce::String(midiInCnt)
          << "  |  Minidumps: " << juce::String(crashCnt) << "\n"
          << "Watchdog: " << (alert.isNotEmpty() ? alert : wdLast);
    hwStatusLabel.setText(hwTxt, juce::dontSendNotification);
    hwStatusLabel.setColour(juce::Label::textColourId,
                            alert.isNotEmpty() ? StageColours::stopRed.brighter(0.2f) : StageColours::textPrimary);
}

void DiagnosticsLogContent::refreshLogEntries(bool forceScrollToBottom)
{
    filterAllBtn.setColour(juce::TextButton::buttonColourId,
                           !onlyWarningsAndErrors ? StageColours::accentCyan.darker(0.32f) : StageColours::bgCard);
    filterWarnErrBtn.setColour(juce::TextButton::buttonColourId,
                               onlyWarningsAndErrors ? StageColours::warningAmber.darker(0.25f) : StageColours::bgCard);

    const auto all = ShowBlackboxLog::instance().getRecentEntries();
    const int64_t newestTs = all.empty() ? 0 : all.back().timestampMs;

    if (!forceScrollToBottom && newestTs == lastSeenNewestTimestampMs && all.size() == lastSeenTotalCount)
        return;

    lastSeenNewestTimestampMs = newestTs;
    lastSeenTotalCount = all.size();

    filteredLogEntries.clear();
    filteredLogEntries.reserve(all.size());
    for (const auto& e : all)
    {
        if (!onlyWarningsAndErrors || e.level != BlackboxLevel::Info)
            filteredLogEntries.push_back(e);
    }

    logListBox.updateContent();
    if (!filteredLogEntries.empty())
        logListBox.scrollToEnsureRowIsOnscreen(static_cast<int>(filteredLogEntries.size()) - 1);
    logListBox.repaint();
}

void DiagnosticsLogContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgPanel);

    auto area = getLocalBounds().reduced(12);
    auto cardsRow = area.removeFromTop(212);
    const int cardGap = 10;
    const int cardW = (cardsRow.getWidth() - cardGap * 2) / 3;

    const std::array<juce::String, 3> titles {
        utf8("1. System & Energie"),
        utf8("2. Audio-Ausgangsschutz"),
        utf8("3. Hardware & Blackbox")
    };

    for (size_t i = 0; i < 3; ++i)
    {
        auto card = cardsRow.removeFromLeft(cardW);
        if (i < 2)
            cardsRow.removeFromLeft(cardGap);

        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(card.toFloat(), 8.0f);
        g.setColour(StageColours::border);
        g.drawRoundedRectangle(card.toFloat(), 8.0f, 1.0f);

        g.setColour(StageColours::accentCyan);
        g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
        g.drawText(titles[i], card.reduced(10, 7).removeFromTop(20), juce::Justification::centredLeft, false);
    }

    area.removeFromTop(10);
    auto logTitleRow = area.removeFromTop(24);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
    g.drawText(utf8("Asynchrones Show-Log (Blackbox – außerhalb des Audio-Threads)"),
               logTitleRow.removeFromLeft(440), juce::Justification::centredLeft, false);
}

void DiagnosticsLogContent::resized()
{
    auto area = getLocalBounds().reduced(12);
    auto cardsRow = area.removeFromTop(212);
    const int cardGap = 10;
    const int cardW = (cardsRow.getWidth() - cardGap * 2) / 3;

    // Karte 1
    {
        auto c1 = cardsRow.removeFromLeft(cardW).reduced(10, 8);
        c1.removeFromTop(24);
        sleepPreventToggle.setBounds(c1.removeFromTop(24));
        c1.removeFromTop(2);
        highPriorityToggle.setBounds(c1.removeFromTop(24));
        c1.removeFromTop(2);
        confirmExitToggle.setBounds(c1.removeFromTop(24));
        c1.removeFromTop(2);
        liveLockSpaceToggle.setBounds(c1.removeFromTop(24));
        c1.removeFromTop(6);
        systemStatusLabel.setBounds(c1);
    }
    cardsRow.removeFromLeft(cardGap);

    // Karte 2
    {
        auto c2 = cardsRow.removeFromLeft(cardW).reduced(10, 8);
        c2.removeFromTop(24);
        softLimiterToggle.setBounds(c2.removeFromTop(26));
        c2.removeFromTop(6);
        audioDiagLabel.setBounds(c2.removeFromTop(68));
        c2.removeFromTop(6);
        resetDiagBtn.setBounds(c2.removeFromTop(28).removeFromLeft(160));
    }
    cardsRow.removeFromLeft(cardGap);

    // Karte 3
    {
        auto c3 = cardsRow.reduced(10, 8);
        c3.removeFromTop(24);
        hwStatusLabel.setBounds(c3.removeFromTop(92));
        c3.removeFromTop(8);
        auto btnRow = c3.removeFromTop(28);
        const int half = (btnRow.getWidth() - 6) / 2;
        checkHardwareNowBtn.setBounds(btnRow.removeFromLeft(half));
        btnRow.removeFromLeft(6);
        openCrashFolderBtn.setBounds(btnRow);
    }

    area.removeFromTop(10);
    auto logHeader = area.removeFromTop(28);
    filterWarnErrBtn.setBounds(logHeader.removeFromRight(170));
    logHeader.removeFromRight(6);
    filterAllBtn.setBounds(logHeader.removeFromRight(112));

    area.removeFromTop(6);
    auto footer = area.removeFromBottom(32);
    closeBtn.setBounds(footer.removeFromRight(120));
    footer.removeFromRight(8);
    openLogFolderBtn.setBounds(footer.removeFromLeft(160));

    area.removeFromBottom(8);
    logListBox.setBounds(area);
}

void DiagnosticsLogDialog::show(juce::Component* parentComponent,
                                AppConfigData& configDataRef,
                                StageEngine& engineRef,
                                juce::AudioDeviceManager& deviceManagerRef,
                                MidiRemoteController& midiRemoteRef,
                                DiagnosticsLogContent::HardwareStatusProvider provider)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new DiagnosticsLogContent(configDataRef,
                                                    engineRef,
                                                    deviceManagerRef,
                                                    midiRemoteRef,
                                                    std::move(provider)));
    opts.dialogTitle = utf8("Show-Log, Echtzeit-Diagnose & Laufzeit-Härtung");
    opts.dialogBackgroundColour = StageColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(820, 520, 1500, 1000);
}

} // namespace stage
