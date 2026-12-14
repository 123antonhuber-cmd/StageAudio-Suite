#include "RedundancyDialog.h"
#include <algorithm>
#include <cmath>

namespace stage
{

namespace
{

juce::String formatBytesGb(size_t bytes)
{
    const double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1.0)
        return juce::String(gb, 2) + " GB";
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    return juce::String(mb, 0) + " MB";
}

} // namespace

RedundancyContent::RedundancyContent(AppConfigData& configDataRef,
                                     StageEngine& engineRef,
                                     SongLoader& songLoaderRef,
                                     juce::AudioDeviceManager& deviceManagerRef,
                                     RedundancySyncManager& syncManagerRef,
                                     const std::vector<AudioTrackDefinition>& audioDefsRef,
                                     Actions actionsIn)
    : configData(configDataRef),
      engine(engineRef),
      songLoader(songLoaderRef),
      deviceManager(deviceManagerRef),
      syncManager(syncManagerRef),
      audioDefs(audioDefsRef),
      actions(std::move(actionsIn))
{
    const juce::ScopedValueSetter<bool> guard(suppressUiCallbacks, true);

    auto styleToggle = [](juce::ToggleButton& tb)
    {
        tb.setColour(juce::ToggleButton::textColourId, StageColours::textPrimary);
        tb.setColour(juce::ToggleButton::tickColourId, StageColours::accentCyan);
    };

    // --- Sektion 1: LAN-Sync ---
    roleBox.addItem("Aus (Einzel-PC)", 1);
    roleBox.addItem(utf8("Master (Haupt-PC – sendet Show-Zustand)"), 2);
    roleBox.addItem(utf8("Backup (Ersatz-PC – folgt Master per LAN)"), 3);
    roleBox.setSelectedId(static_cast<int>(configData.redundancy.role) + 1, juce::dontSendNotification);
    roleBox.onChange = [this]()
    {
        if (suppressUiCallbacks)
            return;
        applyNetworkFieldsFromUi();
    };
    addAndMakeVisible(roleBox);

    backupModeBox.addItem(utf8("Direkt ans Pult: Auto-Übernahme (Standby stumm)"), 1);
    backupModeBox.addItem(utf8("Direkt ans Pult: Manuelle Übernahme (Standby stumm)"), 2);
    backupModeBox.addItem(utf8("Hardware-Switcher: Audio parallel laut"), 3);
    backupModeBox.setSelectedId(static_cast<int>(configData.redundancy.backupOutputMode) + 1, juce::dontSendNotification);
    backupModeBox.onChange = [this]()
    {
        if (suppressUiCallbacks)
            return;
        applyNetworkFieldsFromUi();
    };
    addAndMakeVisible(backupModeBox);

    muteMidiStandbyToggle.setToggleState(configData.redundancy.muteMidiInStandby, juce::dontSendNotification);
    muteMidiStandbyToggle.onClick = [this]()
    {
        if (!suppressUiCallbacks)
            applyNetworkFieldsFromUi();
    };
    styleToggle(muteMidiStandbyToggle);
    addAndMakeVisible(muteMidiStandbyToggle);

    auto styleEdit = [](juce::TextEditor& ed, const juce::String& txt, const juce::String& hint)
    {
        ed.setText(txt, false);
        ed.setTextToShowWhenEmpty(hint, StageColours::textMuted);
        ed.setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
        ed.setColour(juce::TextEditor::outlineColourId, StageColours::border);
        ed.setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    };

    styleEdit(peerAddressEdit, configData.redundancy.peerAddress, "255.255.255.255");
    styleEdit(syncPortEdit, juce::String(configData.redundancy.syncPort), "45454");
    styleEdit(timeoutMsEdit, juce::String(configData.redundancy.failoverTimeoutMs), "750");
    timeoutMsEdit.setTooltip(utf8("Failover-Timeout in ms (Empfohlen: 600–1000 ms im LAN, 1000–1500 ms im WLAN)"));
    addAndMakeVisible(peerAddressEdit);
    addAndMakeVisible(syncPortEdit);
    addAndMakeVisible(timeoutMsEdit);

    applyNetBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    applyNetBtn.onClick = [this]() { applyNetworkFieldsFromUi(); };
    addAndMakeVisible(applyNetBtn);

    takeoverBtn.setColour(juce::TextButton::buttonColourId, StageColours::stopRed);
    takeoverBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    takeoverBtn.onClick = [this]()
    {
        if (actions.triggerTakeoverNow)
            actions.triggerTakeoverNow();
        refreshLiveStatus();
    };
    addAndMakeVisible(takeoverBtn);

    standbyBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    standbyBtn.onClick = [this]()
    {
        if (actions.returnToStandbyNow)
            actions.returnToStandbyNow();
        refreshLiveStatus();
    };
    addAndMakeVisible(standbyBtn);

    reclaimMasterBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.35f));
    reclaimMasterBtn.onClick = [this]()
    {
        if (actions.reclaimMasterNow)
            actions.reclaimMasterNow();
        refreshLiveStatus();
    };
    addAndMakeVisible(reclaimMasterBtn);

    syncStatusLabel.setJustificationType(juce::Justification::topLeft);
    syncStatusLabel.setFont(juce::Font(juce::FontOptions(12.2f)));
    addAndMakeVisible(syncStatusLabel);

    // --- Sektion 2: Life-Sign-Ausgang ---
    lifeSignToggle.setToggleState(configData.lifeSignEnabled, juce::dontSendNotification);
    lifeSignToggle.onClick = [this]()
    {
        if (suppressUiCallbacks)
            return;
        configData.lifeSignEnabled = lifeSignToggle.getToggleState();
        if (actions.applySettingsAndSave)
            actions.applySettingsAndSave();
        refreshLiveStatus();
    };
    styleToggle(lifeSignToggle);
    addAndMakeVisible(lifeSignToggle);

    populateAudioChannels();
    lifeSignChannelBox.onChange = [this]()
    {
        if (suppressUiCallbacks)
            return;
        const int sel = lifeSignChannelBox.getSelectedId();
        configData.lifeSignOutputChannel = (sel >= 100) ? (sel - 100) : -1;
        if (actions.applySettingsAndSave)
            actions.applySettingsAndSave();
        refreshLiveStatus();
    };
    addAndMakeVisible(lifeSignChannelBox);

    lifeSignLevelBox.addItem("-24 dB", 1);
    lifeSignLevelBox.addItem("-18 dB", 2);
    lifeSignLevelBox.addItem("-12 dB (Empfohlen)", 3);
    lifeSignLevelBox.addItem("-6 dB", 4);
    int lvlId = 3;
    if (configData.lifeSignLevelDb <= -21.0f) lvlId = 1;
    else if (configData.lifeSignLevelDb <= -15.0f) lvlId = 2;
    else if (configData.lifeSignLevelDb >= -9.0f) lvlId = 4;
    lifeSignLevelBox.setSelectedId(lvlId, juce::dontSendNotification);
    lifeSignLevelBox.onChange = [this]()
    {
        if (suppressUiCallbacks)
            return;
        static constexpr std::array<float, 4> kDbVals {{ -24.0f, -18.0f, -12.0f, -6.0f }};
        const int idx = juce::jlimit(0, 3, lifeSignLevelBox.getSelectedId() - 1);
        configData.lifeSignLevelDb = kDbVals[static_cast<size_t>(idx)];
        if (actions.applySettingsAndSave)
            actions.applySettingsAndSave();
        refreshLiveStatus();
    };
    addAndMakeVisible(lifeSignLevelBox);

    lifeSignStatusLabel.setJustificationType(juce::Justification::centredLeft);
    lifeSignStatusLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    addAndMakeVisible(lifeSignStatusLabel);

    // --- Sektion 3: RAM-Budget-Preloader ---
    ramPreloadToggle.setToggleState(configData.ramPreloadEnabled, juce::dontSendNotification);
    ramPreloadToggle.onClick = [this]()
    {
        if (suppressUiCallbacks)
            return;
        configData.ramPreloadEnabled = ramPreloadToggle.getToggleState();
        if (actions.applySettingsAndSave)
            actions.applySettingsAndSave();
        refreshLiveStatus();
    };
    styleToggle(ramPreloadToggle);
    addAndMakeVisible(ramPreloadToggle);

    static constexpr std::array<int, 6> kBudgetsMb {{ 0, 2048, 4096, 8192, 16384, 32768 }};
    ramBudgetBox.addItem(utf8("Auto (40 % freier RAM – Sicher)"), 1);
    ramBudgetBox.addItem("2 GB RAM-Budget", 2);
    ramBudgetBox.addItem("4 GB RAM-Budget", 3);
    ramBudgetBox.addItem("8 GB RAM-Budget", 4);
    ramBudgetBox.addItem("16 GB RAM-Budget", 5);
    ramBudgetBox.addItem("32 GB RAM-Budget", 6);
    int budgetSel = 1;
    for (size_t i = 0; i < kBudgetsMb.size(); ++i)
    {
        if (configData.ramCacheBudgetMb == kBudgetsMb[i])
        {
            budgetSel = static_cast<int>(i) + 1;
            break;
        }
    }
    ramBudgetBox.setSelectedId(budgetSel, juce::dontSendNotification);
    ramBudgetBox.onChange = [this]()
    {
        if (suppressUiCallbacks)
            return;
        const int idx = juce::jlimit(0, 5, ramBudgetBox.getSelectedId() - 1);
        configData.ramCacheBudgetMb = kBudgetsMb[static_cast<size_t>(idx)];
        if (actions.applySettingsAndSave)
            actions.applySettingsAndSave();
        refreshLiveStatus();
    };
    addAndMakeVisible(ramBudgetBox);

    preloadNowBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    preloadNowBtn.onClick = [this]()
    {
        if (actions.triggerBatchPreloadNow)
            actions.triggerBatchPreloadNow();
        refreshLiveStatus();
    };
    addAndMakeVisible(preloadNowBtn);

    clearCacheBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    clearCacheBtn.onClick = [this]()
    {
        if (actions.clearRamCacheNow)
            actions.clearRamCacheNow();
        refreshLiveStatus();
    };
    addAndMakeVisible(clearCacheBtn);

    ramStatusLabel.setJustificationType(juce::Justification::topLeft);
    ramStatusLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    addAndMakeVisible(ramStatusLabel);

    closeBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    closeBtn.onClick = [this]()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(0);
    };
    addAndMakeVisible(closeBtn);

    refreshLiveStatus();
    startTimerHz(4);
    setSize(900, 620);
}

RedundancyContent::~RedundancyContent()
{
    stopTimer();
}

void RedundancyContent::populateAudioChannels()
{
    lifeSignChannelBox.clear(juce::dontSendNotification);
    lifeSignChannelBox.addItem("Kein Life-Sign-Kanal (Aus)", 1);

    int physCount = std::max(8, engine.getAvailablePhysicalOutputCount());
    juce::StringArray names;
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        names = dev->getOutputChannelNames();
        physCount = std::max(physCount, names.size());
    }
    physCount = juce::jlimit(2, kMaxPhysicalOutputs, physCount);

    for (int ch = 0; ch < physCount; ++ch)
    {
        juce::String lbl = "Out " + juce::String(ch + 1);
        if (ch < names.size() && names[ch].isNotEmpty())
            lbl += " (" + names[ch] + ")";
        lifeSignChannelBox.addItem(lbl, 100 + ch);
    }

    const int cur = configData.lifeSignOutputChannel;
    lifeSignChannelBox.setSelectedId((cur >= 0 && cur < physCount) ? (100 + cur) : 1, juce::dontSendNotification);
}

void RedundancyContent::applyNetworkFieldsFromUi()
{
    configData.redundancy.role = static_cast<RedundancyRole>(juce::jlimit(0, 2, roleBox.getSelectedId() - 1));
    configData.redundancy.backupOutputMode = static_cast<BackupOutputMode>(juce::jlimit(0, 2, backupModeBox.getSelectedId() - 1));
    configData.redundancy.muteMidiInStandby = muteMidiStandbyToggle.getToggleState();

    const juce::String ip = peerAddressEdit.getText().trim();
    configData.redundancy.peerAddress = ip.isNotEmpty() ? ip : juce::String("255.255.255.255");

    const int p = syncPortEdit.getText().trim().getIntValue();
    configData.redundancy.syncPort = juce::jlimit(1024, 65535, p > 0 ? p : 45454);

    const int to = timeoutMsEdit.getText().trim().getIntValue();
    configData.redundancy.failoverTimeoutMs = juce::jlimit(150, 5000, to > 0 ? to : 750);

    if (actions.applySettingsAndSave)
        actions.applySettingsAndSave();
    refreshLiveStatus();
}

void RedundancyContent::timerCallback()
{
    refreshLiveStatus();
}

void RedundancyContent::refreshLiveStatus()
{
    const auto st = syncManager.getStatusSnapshot();
    const bool isBackup = (st.role == RedundancyRole::Backup);
    const bool isMaster = (st.role == RedundancyRole::Master);

    backupModeBox.setEnabled(isBackup);
    muteMidiStandbyToggle.setEnabled(isBackup);
    takeoverBtn.setEnabled(isBackup && !st.backupHasTakenOver);
    standbyBtn.setEnabled(isBackup && st.backupHasTakenOver);
    reclaimMasterBtn.setEnabled(isMaster && st.masterYieldedToBackup);

    juce::String sTxt;
    sTxt << "Status: " << st.statusSummary << "\n"
         << "Pakete gesendet: " << juce::String(st.packetsSent)
         << "  |  empfangen: " << juce::String(st.packetsReceived);
    if (st.peerIpAddress.isNotEmpty())
        sTxt << "  |  Partner: " << st.peerIpAddress
             << " (" << juce::String(st.lastPeerPacketAgeMs, 0) << " ms, Max: "
             << juce::String(st.maxObservedPeerGapMs, 0) << " ms"
             << (st.usingDirectUnicast ? ", Unicast" : "") << ")";
    if (st.peerLoadedFolder.isNotEmpty())
        sTxt << "\nPartner-Song: " << st.peerLoadedFolder << (st.peerPlaying ? utf8(" [LÄUFT]") : " [BEREIT]");
    syncStatusLabel.setText(sTxt, juce::dontSendNotification);

    juce::Colour sCol = StageColours::textPrimary;
    if (st.backupHasTakenOver || st.backupFailoverAlertPending || st.masterYieldedToBackup)
        sCol = StageColours::warningAmber;
    else if (st.peerConnected)
        sCol = StageColours::startGreen;
    syncStatusLabel.setColour(juce::Label::textColourId, sCol);

    // Life-Sign Status & Konflikt-Hinweis
    const int lsCh = engine.getLifeSignOutputChannel();
    bool channelConflict = false;
    juce::String conflictTrackName;
    if (configData.lifeSignEnabled && lsCh >= 0)
    {
        for (size_t i = 0; i < audioDefs.size() && i < kMaxAudioTrackSlots; ++i)
        {
            const int firstCh = engine.getAudioTrackOutputChannel(i);
            if (firstCh >= 0)
            {
                const int span = audioDefs[i].isStereo ? 2 : 1;
                if (lsCh >= firstCh && lsCh < firstCh + span)
                {
                    channelConflict = true;
                    conflictTrackName = audioDefs[i].displayName;
                    break;
                }
            }
        }
    }

    juce::String lsTxt;
    if (!engine.isLifeSignEnabled() || lsCh < 0)
        lsTxt = "Life-Sign-Ausgang: AUS";
    else if (engine.isGlobalOutputSuppressed())
        lsTxt = "Life-Sign auf Out " + juce::String(lsCh + 1) + " PAUSIERT (Standby-Mute aktiv)";
    else if (engine.isLifeSignCurrentlyEmitting())
        lsTxt = "Life-Sign SENDET 1 kHz dauerhaft auf Out " + juce::String(lsCh + 1);
    else
        lsTxt = "Life-Sign bereit auf Out " + juce::String(lsCh + 1);

    if (channelConflict)
        lsTxt += utf8("  •  WARNUNG: Out ") + juce::String(lsCh + 1) + " ist auch an \"" + conflictTrackName + "\" geroutet!";

    lifeSignStatusLabel.setText(lsTxt, juce::dontSendNotification);
    lifeSignStatusLabel.setColour(juce::Label::textColourId,
                                  channelConflict ? StageColours::stopRed.brighter(0.2f)
                                                  : (engine.isLifeSignCurrentlyEmitting() ? StageColours::startGreen : StageColours::textMuted));

    // RAM-Cache Status
    const auto mem = RuntimeHardening::querySystemMemoryInfo();
    const auto stats = songLoader.getCacheStats();

    juce::String rTxt;
    rTxt << "System-RAM: " << juce::String(static_cast<double>(mem.availablePhysicalMb) / 1024.0, 1)
         << " GB frei / " << juce::String(static_cast<double>(mem.totalPhysicalMb) / 1024.0, 1) << " GB gesamt\n"
         << "Song-Cache: " << juce::String(stats.cachedSongCount) << " Songs im RAM ("
         << formatBytesGb(stats.cachedBytes) << " / Budget " << formatBytesGb(stats.budgetBytes) << ")";
    if (stats.batchPreloadActive)
        rTxt << utf8("  •  Preload aktiv (noch ") << juce::String(stats.batchRemainingCount) << ")";
    ramStatusLabel.setText(rTxt, juce::dontSendNotification);
    ramStatusLabel.setColour(juce::Label::textColourId,
                             stats.batchPreloadActive ? StageColours::accentCyan : StageColours::textPrimary);
}

void RedundancyContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgPanel);

    auto area = getLocalBounds().reduced(14);
    auto drawSection = [&](int height, const juce::String& title)
    {
        auto box = area.removeFromTop(height).toFloat();
        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(box, 8.0f);
        g.setColour(StageColours::border);
        g.drawRoundedRectangle(box, 8.0f, 1.0f);

        g.setColour(StageColours::accentCyan);
        g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
        g.drawText(title, box.reduced(12, 8).removeFromTop(20), juce::Justification::centredLeft, false);
        area.removeFromTop(10);
    };

    drawSection(258, utf8("1. Master / Backup-Synchronisation über LAN (Hot-Standby & Auto-Takeover)"));
    drawSection(134, utf8("2. Dauerhafter Life-Sign-Ausgang (für Hardware-Switcher wie PlayAUDIO1U / Radial SW8)"));
    drawSection(146, utf8("3. RAM-Budget-Preloader (BandHelper-Bibliothek & aktive Runde im RAM vorhalten)"));
}

void RedundancyContent::resized()
{
    auto area = getLocalBounds().reduced(14);

    // Sektion 1
    {
        auto s1 = area.removeFromTop(258).reduced(12, 10);
        s1.removeFromTop(26);

        auto row1 = s1.removeFromTop(28);
        const int half = (row1.getWidth() - 10) / 2;
        roleBox.setBounds(row1.removeFromLeft(half));
        row1.removeFromLeft(10);
        backupModeBox.setBounds(row1);

        s1.removeFromTop(8);
        auto row2 = s1.removeFromTop(28);
        muteMidiStandbyToggle.setBounds(row2.removeFromLeft(310));
        row2.removeFromLeft(8);
        peerAddressEdit.setBounds(row2.removeFromLeft(160));
        row2.removeFromLeft(6);
        syncPortEdit.setBounds(row2.removeFromLeft(78));
        row2.removeFromLeft(6);
        timeoutMsEdit.setBounds(row2.removeFromLeft(72));
        row2.removeFromLeft(8);
        applyNetBtn.setBounds(row2);

        s1.removeFromTop(8);
        auto row3 = s1.removeFromTop(30);
        takeoverBtn.setBounds(row3.removeFromLeft(190));
        row3.removeFromLeft(8);
        standbyBtn.setBounds(row3.removeFromLeft(165));
        row3.removeFromLeft(8);
        reclaimMasterBtn.setBounds(row3.removeFromLeft(195));

        s1.removeFromTop(8);
        syncStatusLabel.setBounds(s1);
    }
    area.removeFromTop(10);

    // Sektion 2
    {
        auto s2 = area.removeFromTop(134).reduced(12, 10);
        s2.removeFromTop(26);

        auto row1 = s2.removeFromTop(28);
        lifeSignToggle.setBounds(row1.removeFromLeft(420));
        row1.removeFromLeft(8);
        lifeSignChannelBox.setBounds(row1.removeFromLeft(240));
        row1.removeFromLeft(8);
        lifeSignLevelBox.setBounds(row1);

        s2.removeFromTop(8);
        lifeSignStatusLabel.setBounds(s2);
    }
    area.removeFromTop(10);

    // Sektion 3
    {
        auto s3 = area.removeFromTop(146).reduced(12, 10);
        s3.removeFromTop(26);

        auto row1 = s3.removeFromTop(28);
        ramPreloadToggle.setBounds(row1.removeFromLeft(370));
        row1.removeFromLeft(8);
        ramBudgetBox.setBounds(row1.removeFromLeft(220));
        row1.removeFromLeft(8);
        preloadNowBtn.setBounds(row1.removeFromLeft(118));
        row1.removeFromLeft(6);
        clearCacheBtn.setBounds(row1);

        s3.removeFromTop(8);
        ramStatusLabel.setBounds(s3);
    }

    auto footer = getLocalBounds().reduced(14, 10).removeFromBottom(32);
    closeBtn.setBounds(footer.removeFromRight(120));
}

void RedundancyDialog::show(juce::Component* parentComponent,
                            AppConfigData& configDataRef,
                            StageEngine& engineRef,
                            SongLoader& songLoaderRef,
                            juce::AudioDeviceManager& deviceManagerRef,
                            RedundancySyncManager& syncManagerRef,
                            const std::vector<AudioTrackDefinition>& audioDefs,
                            RedundancyContent::Actions actions)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new RedundancyContent(configDataRef,
                                                engineRef,
                                                songLoaderRef,
                                                deviceManagerRef,
                                                syncManagerRef,
                                                audioDefs,
                                                std::move(actions)));
    opts.dialogTitle = utf8("Redundanz, Backup-Sync, Life-Sign & RAM-Preload");
    opts.dialogBackgroundColour = StageColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(840, 580, 1400, 960);
}

} // namespace stage
