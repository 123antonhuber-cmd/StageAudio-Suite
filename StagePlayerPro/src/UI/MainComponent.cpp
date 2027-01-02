#include "MainComponent.h"
#include <algorithm>

namespace stage
{

MainComponent::MainComponent(const RuntimeHardening::StartupRecoveryInfo& recoveryInfo)
    : midiRemote(engine, libraryManager),
      oscRemote(libraryManager),
      libraryPanel(libraryManager),
      transportHeader(engine),
      timelineComponent(engine),
      mixerPanel(engine, deviceManager),
      startupRecoveryInfo(recoveryInfo)
{
    StageLookAndFeel::installGermanTranslations();
    juce::LookAndFeel::setDefaultLookAndFeel(&stageLookAndFeel);
    setLookAndFeel(&stageLookAndFeel);
    setWantsKeyboardFocus(true);

    profileBtn.setTooltip(utf8("Hardware-Profile (z. B. Live WING / Zuhause XR18): 1-Klick-Umschaltung inkl. Audio-Routing, Fader, Mutes, MIDI & WING-OSC"));
    profileBtn.onClick = [this]() { showHardwareProfileMenu(&profileBtn); };
    addAndMakeVisible(profileBtn);
    updateProfileButtonAppearance();

    micBoostBtn.setTooltip(utf8("Behringer WING Ansage-Boost (Mikrofone): Klick = sofort umschalten (auch im Live-Lock), Rechtsklick = Optionen & Reset"));
    micBoostBtn.onClick = [this]() { handleManualToggleMicBoost(); };
    micBoostBtn.addMouseListener(this, false);
    addAndMakeVisible(micBoostBtn);
    updateMicBoostButtonAppearance();

    liveLockBtn.setTooltip(utf8("Live-Lock (Bühnenschutz): Sperrt Setup, Routing, Lautstärke-Fader, Cues & Playlist-Bearbeitung und schützt START-Button, STOPP & Leertaste-Stopp per 5s-Doppel-Trigger (MIDI/OSC/Tastatur-Start bleibt 1×; Entsperren per Rückfrage oder Umschalt+Klick)"));
    liveLockBtn.onClick = [this]() { handleLiveLockButtonClick(); };
    addAndMakeVisible(liveLockBtn);
    updateLiveLockButtonAppearance();

    showCheckBtn.setTooltip(utf8("Show-Datenbank, automatische Spur-/Ordner-Prüfung sowie Bühnentest (Audio-Pilotton & MIDI-In Live-Monitor)"));
    showCheckBtn.onClick = [this]() { openShowCheckDialog(0); };
    addAndMakeVisible(showCheckBtn);

    hwRetryBtn.setColour(juce::TextButton::buttonColourId, StageColours::stopRed);
    hwRetryBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    hwRetryBtn.onClick = [this]() { runHardwareWatchdog(true); };
    addChildComponent(hwRetryBtn);

    redundancyActionBtn.setColour(juce::TextButton::buttonColourId, StageColours::stopRed);
    redundancyActionBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    redundancyActionBtn.onClick = [this]()
    {
        const auto st = redundancySync.getStatusSnapshot();
        if (st.role == RedundancyRole::Backup)
        {
            if (st.backupHasTakenOver)
                redundancySync.returnBackupToStandby(buildBackupSyncPayload(true, false));
            else
                redundancySync.triggerManualTakeover(buildBackupSyncPayload(false, true));
        }
        else if (st.role == RedundancyRole::Master && st.masterYieldedToBackup)
        {
            reclaimMasterFromBackup(nullptr);
            return;
        }
        syncOutputSuppressionFromRedundancy();
        updateRedundancyBannerUi();
        publishWebFullState();
        repaint();
    };
    addChildComponent(redundancyActionBtn);

    redundancySync.onMasterStateReceived = [this](const MasterSyncPayload& payload)
    {
        handleIncomingMasterSyncState(payload);
    };
    redundancySync.onBackupStateReceived = [this](const BackupSyncPayload& payload)
    {
        handleIncomingBackupSyncState(payload);
    };
    redundancySync.onBackupHandbackRequested = [this](const BackupSyncPayload& payload)
    {
        if (isMasterAudioInterfaceHealthy())
            reclaimMasterFromBackup(&payload);
    };
    redundancySync.onFailoverStateChanged = [this](const RedundancyStatusSnapshot& status)
    {
        syncOutputSuppressionFromRedundancy();
        if (status.backupHasTakenOver)
        {
            juce::String msg = utf8("BACKUP HAT ÜBERNOMMEN – Ausgänge freigeschaltet!");
            if (status.lastTakeoverReason.isNotEmpty())
                msg += " (" + status.lastTakeoverReason + ")";
            msg += utf8(" [Max-Lücke: ") + juce::String(status.maxObservedPeerGapMs, 0)
                 + " ms, Timeout: " + juce::String(appConfig.data.redundancy.failoverTimeoutMs) + " ms";
            if (status.peerIpAddress.isNotEmpty())
                msg += ", Partner: " + status.peerIpAddress;
            msg += "]";
            ShowBlackboxLog::instance().log(BlackboxLevel::Error, "REDUNDANZ", msg);
            webServer.sendNoticeToClients(utf8("BACKUP AKTIV – HAT ÜBERNOMMEN!"));
        }
        else if (status.backupFailoverAlertPending)
        {
            ShowBlackboxLog::instance().log(BlackboxLevel::Error, "REDUNDANZ", utf8("MASTER-AUSFALL erkannt (warte auf manuelle Übernahme)."));
            webServer.sendNoticeToClients("MASTER AUSGEFALLEN!");
        }
        else if (status.masterYieldedToBackup)
        {
            ShowBlackboxLog::instance().log(BlackboxLevel::Warning, "REDUNDANZ", "Master in Stumm-Yield gewechselt (Backup ist aktiv).");
        }
        updateRedundancyBannerUi();
        publishWebFullState();
        repaint();
    };

    webRemoteBtn.setTooltip(utf8("Öffnet QR-Code, WLAN-Adresse und Einstellungen für die Tablet-/Smartphone-Fernsteuerung"));
    webRemoteBtn.onClick = [this]()
    {
        WebRemoteDialog::show(
            this,
            webServer,
            appConfig.data.webServerEnabled,
            appConfig.data.webServerPort,
            [this](bool enabled, int port) -> bool
            {
                return restartWebServer(enabled, port);
            });
    };
    addAndMakeVisible(webRemoteBtn);

    setupBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.38f));
    setupBtn.setTooltip(utf8("Setup-Menü: Audio & Hardware, Fernsteuerung (MIDI/OSC), Bühnentechnik, Sicherheit & Diagnose, Backup, Ansicht"));
    setupBtn.onClick = [this]() { showSetupMenu(); };
    addAndMakeVisible(setupBtn);

    // Linke Bibliothek- & Setlist-Seitenleiste
    libraryPanel.onChooseRootFolder   = [this]() { promptChooseRootSongsFolder(); };
    libraryPanel.onChooseSingleFolder = [this]() { promptLoadSingleSongFolder(); };
    libraryPanel.onOpenPlaylistEditor = [this]()
    {
        PlaylistEditorDialog::show(this, libraryManager, [this]()
        {
            libraryPanel.refreshList();
            updateFocusedPlaylistPosition();
            libraryPanel.setActiveLoadedState(currentLoadedFolderKey, currentLoadedPlaylistUid);
            triggerNextSongPreload();
            runSilentShowCheck();
            saveConfiguration();
        });
    };
    libraryPanel.onPlaylistsOrModeChanged = [this]()
    {
        updateFocusedPlaylistPosition();
        triggerNextSongPreload();
        runSilentShowCheck();
        saveConfiguration();
    };
    libraryPanel.onSongSelected = [this](const SongLibraryItem& item, const juce::String& entryUid)
    {
        requestLoadSongFolder(item.folder, item.libraryNumber, true, entryUid);
    };
    libraryPanel.onRequestMidiLearnForSong = [this](const SongLibraryItem& item)
    {
        requestLoadSongFolder(item.folder, item.libraryNumber, true, {});
        midiRemote.armMidiLearn(MidiLearnTarget::CurrentSongTrigger);
        footerStatusText = utf8("MIDI Learn aktiv für \"") + item.title
                         + utf8("\": Tippe jetzt den Song in BandHelper an (Bank+PC / CC / Note)!");
        repaint();
    };
    addAndMakeVisible(libraryPanel);

    // Transport & Pro-Song Parameter
    transportHeader.onSpeedChanged = [this](double newRatio)
    {
        updateCurrentSongSetting([newRatio](SongEntrySettings& s) { s.playbackSpeed = newRatio; });
    };
    transportHeader.onSetStartCueAtPlayhead = [this]()
    {
        const double pos = engine.getCurrentPositionSeconds();
        updateCurrentSongSetting([pos](SongEntrySettings& s)
        {
            s.hasStartCue = true;
            s.startCueSeconds = pos;
        });
    };
    transportHeader.onClearStartCue = [this]()
    {
        auto* aw = new juce::AlertWindow(
            utf8("Start-Cue löschen?"),
            utf8("Möchtest du den gesetzten Start-Cue (IN) wirklich löschen?"),
            juce::MessageBoxIconType::WarningIcon,
            this);
        aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->addButton(utf8("Löschen"), 1);

        aw->enterModalState(true, juce::ModalCallbackFunction::create([this](int res)
        {
            if (res == 1)
            {
                updateCurrentSongSetting([](SongEntrySettings& s)
                {
                    s.hasStartCue = false;
                    s.startCueSeconds = 0.0;
                });
            }
        }), true);
    };
    transportHeader.onSetEndCueAtPlayhead = [this]()
    {
        const double pos = engine.getCurrentPositionSeconds();
        if (pos > engine.getEffectiveStartSeconds() + 0.005)
        {
            updateCurrentSongSetting([pos](SongEntrySettings& s)
            {
                s.hasEndCue = true;
                s.endCueSeconds = pos;
            });
        }
    };
    transportHeader.onClearEndCue = [this]()
    {
        auto* aw = new juce::AlertWindow(
            utf8("End-Cue löschen?"),
            utf8("Möchtest du den gesetzten End-Cue (OUT) wirklich löschen?"),
            juce::MessageBoxIconType::WarningIcon,
            this);
        aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->addButton(utf8("Löschen"), 1);

        aw->enterModalState(true, juce::ModalCallbackFunction::create([this](int res)
        {
            if (res == 1)
            {
                updateCurrentSongSetting([](SongEntrySettings& s)
                {
                    s.hasEndCue = false;
                    s.endCueSeconds = 0.0;
                });
            }
        }), true);
    };
    transportHeader.onPlaybackSwitchModeChanged = [this](PlaybackSwitchMode newMode)
    {
        updateCurrentSongSetting([newMode](SongEntrySettings& s)
        {
            s.setSwitchMode(newMode);
        });
        if (newMode != PlaybackSwitchMode::QueueUntilStop && pendingQueuedSong.isValid())
            clearQueuedSong();
    };
    transportHeader.onApplySwitchModeToAllSongs = [this](PlaybackSwitchMode mode)
    {
        libraryManager.applyPlaybackSwitchModeToAllSongs(mode);
        applyCurrentSongSettingsToEngine();
        saveConfiguration();

        juce::String modeLabel = utf8("Sofort wechseln");
        if (mode == PlaybackSwitchMode::QueueUntilStop)
            modeLabel = utf8("nach Stopp (Queue)");
        else if (mode == PlaybackSwitchMode::BlockDuringPlayback)
            modeLabel = utf8("Im Lauf komplett gesperrt");

        footerStatusText = utf8("Für alle Songs übernommen: \"") + modeLabel + "\"";
        repaint();
    };
    transportHeader.onCancelQueuedSong = [this]()
    {
        clearQueuedSong();
        footerStatusText = utf8("Vorgemerkter Song abgebrochen.");
        repaint();
    };
    transportHeader.onOpenSongMixPopup = [this](juce::Component* targetButton)
    {
        openSongMixPopover(targetButton);
    };
    transportHeader.onStartRequested = [this]()
    {
        if (liveLockActive && !engine.isPlaying())
            midiRemote.triggerDoubleStartOnly("App (START-Button)");
        else
            engine.startPlayback("App (START-Button)");
    };
    transportHeader.onStopRequested = [this]()
    {
        if (liveLockActive && engine.isPlaying())
            midiRemote.triggerDoubleStopOnly(MidiRemoteController::StopArmSource::StopButton, "App (STOPP-Button)");
        else
            engine.stopPlayback("App (STOPP-Button)");
    };
    addAndMakeVisible(transportHeader);

    // Kombinierte Wellenform + MIDI-Event-Timeline
    timelineComponent.onSetStartCueAt = [this](double sec)
    {
        updateCurrentSongSetting([sec](SongEntrySettings& s)
        {
            s.hasStartCue = true;
            s.startCueSeconds = sec;
        });
    };
    timelineComponent.onSetEndCueAt = [this](double sec)
    {
        if (sec > engine.getEffectiveStartSeconds() + 0.005)
        {
            updateCurrentSongSetting([sec](SongEntrySettings& s)
            {
                s.hasEndCue = true;
                s.endCueSeconds = sec;
            });
        }
    };
    timelineComponent.onClearStartCue = transportHeader.onClearStartCue;
    timelineComponent.onClearEndCue   = transportHeader.onClearEndCue;
    timelineComponent.onCollapseChanged = [this](bool)
    {
        resized();
        repaint();
        saveConfiguration();
    };
    timelineComponent.getAvailableLightScenes = [this]()
    {
        return stageLightBridge.getSceneLibrary();
    };
    timelineComponent.onRecordOrAddLightCue = [this](const LightCue& cue)
    {
        handleRecordOrAddLightCue(cue);
    };
    timelineComponent.onMoveLightCue = [this](size_t cueIdx, double newTimeSec)
    {
        handleMoveLightCue(cueIdx, newTimeSec);
    };
    timelineComponent.onChangeLightCueScene = [this](size_t cueIdx, const juce::String& sceneId, const juce::String& label)
    {
        handleChangeLightCueScene(cueIdx, sceneId, label);
    };
    timelineComponent.onDeleteLightCue = [this](size_t cueIdx)
    {
        handleDeleteLightCue(cueIdx);
    };
    timelineComponent.onImportLightMidiForCurrentSong = [this]()
    {
        footerStatusText = importDmxc3MidiForCurrentSong();
        repaint();
    };
    timelineComponent.onPlayheadScrubbed = [this](double sec)
    {
        handleTimelineScrubbed(sec);
    };
    timelineComponent.onAddWingCue = [this](const WingCue& cue)
    {
        handleAddWingCue(cue);
    };
    timelineComponent.onMoveWingCue = [this](size_t cueIdx, double newTimeSec)
    {
        handleMoveWingCue(cueIdx, newTimeSec);
    };
    timelineComponent.onChangeWingCueAction = [this](size_t cueIdx, const juce::String& action, const juce::String& label)
    {
        handleChangeWingCueAction(cueIdx, action, label);
    };
    timelineComponent.onDeleteWingCue = [this](size_t cueIdx)
    {
        handleDeleteWingCue(cueIdx);
    };
    timelineComponent.onTestWingCueAction = [this](const juce::String& action)
    {
        wingOscClient.executeCueAction(action);
        footerStatusText = "WING-Test gesendet: " + WingCueTrack::defaultLabelForAction(action);
        repaint();
    };
    timelineComponent.onImportWingMidiForCurrentSong = [this]()
    {
        footerStatusText = importFxMidiForCurrentSong();
        repaint();
    };
    addAndMakeVisible(timelineComponent);

    // Dynamischer Spur-Mixer
    mixerPanel.onConfigurationChanged = [this]() { saveConfiguration(); };
    mixerPanel.onMidiCollapseChanged  = [this](bool) { saveConfiguration(); };
    mixerPanel.onTrackStructureChanged = [this]()
    {
        midiRemote.setHavarieTrackIndex(findHavarieTrackIndex());
        songLoader.clearCache();
        saveConfiguration();
        if (engine.getCurrentSong() != nullptr && !engine.isPlaying())
        {
            requestLoadSongFolder(engine.getCurrentSong()->folder,
                                  engine.getCurrentProgramNumber(),
                                  false,
                                  currentLoadedPlaylistUid);
        }
        runSilentShowCheck();
        publishWebFullState();
    };
    addAndMakeVisible(mixerPanel);

    // MIDI-In Fernsteuerungs-Callbacks
    midiRemote.onRequestSelectSongByNumber = [this](int num, bool targetPl)
    {
        handleRemoteSelectByNumber(num, targetPl);
    };
    midiRemote.onRequestSelectSongByFolder = [this](const juce::String& folderName)
    {
        handleRemoteSelectByFolder(folderName);
    };
    midiRemote.onRequestStepSong = [this](int delta)
    {
        libraryPanel.stepSelectionBy(delta);
    };
    midiRemote.onHavarieMuteToggled = [this]()
    {
        mixerPanel.rebuildAudioOutputChoices();
        saveConfiguration();
    };
    midiRemote.onMatchedMidiAction = [](const juce::String& portName,
                                        const juce::String& rawMsg,
                                        const juce::String& actionText,
                                        bool dryRunBlocked)
    {
        ShowBlackboxLog::instance().log(
            BlackboxLevel::Info,
            "MIDI-IN",
            portName + ": " + rawMsg + " -> " + actionText + (dryRunBlocked ? " [Dry-Run]" : ""));
    };
    midiRemote.onMidiLearned = [this](MidiLearnTarget target, const MidiTriggerBinding& binding)
    {
        if (target == MidiLearnTarget::CurrentSongTrigger && currentLoadedFolderKey.isNotEmpty())
        {
            const auto conflictFolder = libraryManager.findConflictForCustomTrigger(binding, currentLoadedFolderKey);
            if (conflictFolder.isNotEmpty())
            {
                const juce::String targetFolder = currentLoadedFolderKey;
                auto* warn = new juce::AlertWindow(
                    utf8("MIDI-Doppelbelegung verhindern"),
                    utf8("Der gelernte MIDI-Befehl (") + binding.toDisplayString()
                        + utf8(") ist bereits an \"") + conflictFolder
                        + utf8("\" vergeben!\n\nDort entfernen und stattdessen diesem Song zuweisen?"),
                    juce::MessageBoxIconType::WarningIcon,
                    this);
                warn->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                warn->addButton(utf8("Neu zuweisen"), 1);
                warn->enterModalState(true, juce::ModalCallbackFunction::create([this, targetFolder, conflictFolder, binding](int wr)
                {
                    if (wr == 1)
                    {
                        auto other = libraryManager.getSettingsForSong(conflictFolder);
                        other.customMidiTrigger.clear();
                        libraryManager.setSettingsForSong(conflictFolder, other);

                        auto s = libraryManager.getSettingsForSong(targetFolder);
                        s.customMidiTrigger = binding;
                        libraryManager.setSettingsForSong(targetFolder, s);
                        libraryPanel.refreshList();
                        saveConfiguration();
                        footerStatusText = "MIDI Learn neu zugewiesen: " + binding.toDisplayString();
                        repaint();
                    }
                }), true);
                return;
            }

            auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
            s.customMidiTrigger = binding;
            libraryManager.setSettingsForSong(currentLoadedFolderKey, s);
            libraryPanel.refreshList();
        }
        saveConfiguration();
        footerStatusText = "MIDI Learn gespeichert: " + binding.toDisplayString();
        repaint();
    };

    // OSC-Fernsteuerungs-Callbacks (BandHelper / Netzwerk, parallel zu MIDI)
    oscRemote.onRequestSelectSongByFolder = [this](const juce::String& folderName)
    {
        handleRemoteSelectByFolder(folderName);
    };
    oscRemote.onRequestSelectSongByNumber = [this](int num, bool targetPl)
    {
        handleRemoteSelectByNumber(num, targetPl, "OSC");
    };
    oscRemote.onRequestStartStopToggle = [this](const juce::String& senderIp)
    {
        const auto who = oscRemote.resolveSenderDisplayName(senderIp);
        const juce::String oscSource = (who.isNotEmpty() && who != senderIp && senderIp.isNotEmpty())
            ? ("OSC (" + who + " / " + senderIp + ")")
            : ("OSC (" + (who.isNotEmpty() ? who : senderIp) + ")");
        midiRemote.triggerDoubleStopToggle(MidiRemoteController::StopArmSource::Osc, oscSource);
    };
    oscRemote.onRequestHavarieMuteToggle = [this](const juce::String& senderIp)
    {
        const int havIdx = findHavarieTrackIndex();
        if (havIdx >= 0 && static_cast<size_t>(havIdx) < kMaxAudioTrackSlots)
        {
            const bool nowMuted = !engine.isAudioTrackMuted(static_cast<size_t>(havIdx));
            engine.setAudioTrackMuted(static_cast<size_t>(havIdx), nowMuted);
            mixerPanel.rebuildAudioOutputChoices();
            saveConfiguration();
            const auto who = oscRemote.resolveSenderDisplayName(senderIp);
            footerStatusText = "OSC (" + who + "): "
                + (nowMuted ? utf8("Havarie stummgeschaltet") : utf8("Havarie aktiviert"));
            repaint();
        }
    };
    oscRemote.onSongNotFound = [this](const juce::String& query, const juce::String& senderIp)
    {
        const auto who = oscRemote.resolveSenderDisplayName(senderIp);
        footerStatusText = "OSC (" + who + "): Song nicht gefunden: \"" + query + "\"";
        repaint();
    };
    oscRemote.onOscLogEvent = [](const OscLogEntry& entry)
    {
        if (!entry.filteredOut && (entry.matchedAction || entry.address.startsWithIgnoreCase("/stageplayer")))
        {
            const juce::String who = entry.senderName.isNotEmpty()
                ? (entry.senderName + " (" + entry.senderIp + ")")
                : entry.senderIp;
            ShowBlackboxLog::instance().log(
                entry.matchedAction ? BlackboxLevel::Info : BlackboxLevel::Warning,
                "OSC-IN",
                who + ": " + entry.address + " " + entry.argText
                    + " -> " + entry.resolvedActionText
                    + (entry.dryRunBlocked ? " [Dry-Run]" : ""));
        }
    };

    setupWebServerCallbacks();
    initialiseAllSystems();

    startTimerHz(60);
    setSize(1360, 860);
}

MainComponent::~MainComponent()
{
    stopTimer();
    micBoostBtn.removeMouseListener(this);
    redundancySync.stop();
    oscRemote.stop();
    songLoader.cancelBatchPreload();
    stageLightBridge.stop();
    webServer.stop();
    saveConfiguration();

    deviceManager.removeChangeListener(this);
    deviceManager.removeAudioCallback(&engine);
    deviceManager.closeAudioDevice();

    setLookAndFeel(nullptr);
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
}

int MainComponent::findHavarieTrackIndex() const
{
    const auto& defs = mixerPanel.getAudioDefinitions();
    for (size_t i = 0; i < defs.size(); ++i)
    {
        if (defs[i].id.equalsIgnoreCase("havarie"))
            return static_cast<int>(i);
    }
    return -1;
}

void MainComponent::initialiseAllSystems()
{
    const bool hadConfig = appConfig.load();

    // Songs-Hauptordner vorab ermitteln, damit eine portable stageplayer_library.json direkt mitgeladen wird
    juce::File rootDir;
    if (appConfig.data.songsRootFolder.isNotEmpty())
    {
        const juce::File candidate(appConfig.data.songsRootFolder);
        if (candidate.isDirectory())
            rootDir = candidate;
    }
    if (!rootDir.isDirectory())
        rootDir = findBundledDemoRootFolder();

    bool loadedPortable = false;
    if (rootDir.isDirectory() && AppConfig::getPortableLibraryFile(rootDir).existsAsFile())
        loadedPortable = appConfig.loadPortableLibrary(rootDir);

    std::unique_ptr<juce::XmlElement> savedAudioXml;
    if (appConfig.data.audioDeviceStateXml.isNotEmpty())
        savedAudioXml = juce::XmlDocument::parse(appConfig.data.audioDeviceStateXml);

    const juce::String initErr = deviceManager.initialise(0, 64, savedAudioXml.get(), true);
    if (initErr.isNotEmpty())
        footerStatusText = "Audio-Hinweis: " + initErr;

    if (savedAudioXml == nullptr)
    {
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.useDefaultOutputChannels = false;
            setup.outputChannels.clear();
            setup.outputChannels.setRange(0, std::min(64, dev->getOutputChannelNames().size()), true);
            deviceManager.setAudioDeviceSetup(setup, true);
        }
    }

    deviceManager.addAudioCallback(&engine);
    deviceManager.addChangeListener(this);

    mixerPanel.setTrackDefinitions(appConfig.data.audioTrackDefs, appConfig.data.midiTrackDefs);
    midiRemote.setHavarieTrackIndex(findHavarieTrackIndex());

    if (hadConfig && appConfig.data.audioRoutingInitialized)
    {
        for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
        {
            engine.setAudioTrackOutputChannel(i, appConfig.data.audioOutputChannels[i]);
            engine.setAudioTrackGainDb(i, appConfig.data.audioGainDb[i]);
            engine.setAudioTrackMuted(i, appConfig.data.audioMuted[i]);
        }
    }
    else
    {
        int physCount = 2;
        if (auto* dev = deviceManager.getCurrentAudioDevice())
            physCount = dev->getOutputChannelNames().size();

        if (physCount >= 8)
            mixerPanel.applyStageDefaultRouting();
        else
            mixerPanel.applyStereoMixdownRouting();

        appConfig.data.audioRoutingInitialized = true;
    }

    for (size_t m = 0; m < kMaxMidiTrackSlots; ++m)
    {
        engine.getMidiDispatcher().setTrackChannelOverride(m, appConfig.data.midiChannelOverrides[m]);
        if (appConfig.data.midiOutputPortIds[m].isNotEmpty())
            engine.getMidiDispatcher().setTrackOutputPort(m, appConfig.data.midiOutputPortIds[m]);
    }

    mixerPanel.rebuildAudioOutputChoices();
    mixerPanel.rebuildMidiOutputChoices();
    updateAudioDeviceBadgeText();

    libraryManager.setDefaultPlaybackSwitchMode(appConfig.data.defaultPlaybackSwitchMode);
    libraryManager.setAllSongSettings(appConfig.data.songSettings);
    libraryManager.setPlaylists(appConfig.data.playlists);
    libraryManager.setActivePlaylistIndex(appConfig.data.activePlaylistIndex);
    libraryManager.setPlaylistViewActive(appConfig.data.playlistViewActive);

    if (rootDir.isDirectory())
    {
        libraryManager.scanRootFolder(rootDir);
        appConfig.data.songsRootFolder = rootDir.getFullPathName();
    }
    libraryPanel.refreshList();

    midiRemote.applyConfig(appConfig.data.midiRemote);
    transportHeaderHeightPx = juce::jlimit(96, 260, appConfig.data.transportHeaderHeightPx);
    timelineHeightRatio     = juce::jlimit(0.18f, 0.72f, appConfig.data.timelineHeightRatio);
    timelineComponent.setCollapsed(appConfig.data.timelineCollapsed, false);
    timelineComponent.setMidiLanesVisible(appConfig.data.showMidiUi);
    mixerPanel.setMidiSectionCollapsed(appConfig.data.midiMixerCollapsed, false);
    mixerPanel.setMidiSectionVisible(appConfig.data.showMidiUi);
    applyUiScale(appConfig.data.uiScaleFactor, false);
    applyUiTheme(static_cast<StageTheme>(juce::jlimit(0, 3, appConfig.data.uiThemeIndex)), false);
    resized();

    // Web-Remote Server starten (falls aktiviert)
    if (appConfig.data.webServerEnabled)
    {
        if (!webServer.start(appConfig.data.webServerPort))
            footerStatusText = utf8("Hinweis: Web-Remote Port ") + juce::String(appConfig.data.webServerPort) + utf8(" belegt (unter Web-Remote änderbar).");
    }
    updateWebRemoteButtonLabel();

    stageLightBridge.setSceneCacheFile(appConfig.getConfigFile().getSiblingFile("stagelight_scenes_cache.json"));
    if (appConfig.data.stageLightEnabled)
    {
        const juce::String slHost = appConfig.data.stageLightHost.trim();
        if (appConfig.data.stageLightAutoStart && (slHost == "127.0.0.1" || slHost.equalsIgnoreCase("localhost")))
        {
            juce::StreamingSocket probe;
            const bool alreadyUp = probe.connect(slHost, appConfig.data.stageLightPort, 150);
            probe.close();
            if (!alreadyUp)
            {
                std::vector<juce::File> candidates;
                const auto localApp = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getParentDirectory().getChildFile("Local");
                candidates.push_back(localApp.getChildFile("Programs/StageAudio/StageLight/StageLight.exe"));
                candidates.push_back(juce::File("C:\\Program Files\\StageAudio\\StageLight\\StageLight.exe"));
                juce::File dir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
                for (int d = 0; d <= 4; ++d)
                {
                    candidates.push_back(dir.getChildFile("StageLight/StageLight.exe"));
                    candidates.push_back(dir.getChildFile("StageLight/build/StageLight.exe"));
                    const auto p = dir.getParentDirectory();
                    if (p == dir) break;
                    dir = p;
                }
                for (const auto& exe : candidates)
                {
                    if (exe.existsAsFile())
                    {
                        exe.startAsProcess("--no-open");
                        break;
                    }
                }
            }
        }
        stageLightBridge.start(appConfig.data.stageLightHost, appConfig.data.stageLightPort);
    }
    stageLightBridge.attachEngine(&engine);
    stageLightBridge.setLatencyLeadMs(appConfig.data.stageLightLeadMs);

    wingOscClient.configure(appConfig.data.wingOscEnabled,
                            appConfig.data.wingHost,
                            appConfig.data.wingPort,
                            appConfig.data.wingDelayFxSlot,
                            appConfig.data.wingDelayParam,
                            appConfig.data.wingBusBoostDb);
    wingOscClient.configureMicBoost(appConfig.data.wingMicBoostAutoEnabled,
                                    appConfig.data.wingMicBoostDb,
                                    appConfig.data.wingMicBoostChannels);
    updateMicBoostButtonAppearance();

    oscRemote.applyConfig(appConfig.data.oscRemote);

    // Startsong laden (falls Playlist-Ansicht aktiv ist, ersten Song der Playlist mit exakter UID wählen)
    bool loadedInitial = false;
    if (libraryManager.isPlaylistViewActive())
    {
        const auto plSongs = libraryManager.getResolvedActivePlaylistSongsOnly();
        if (!plSongs.empty())
            loadedInitial = requestLoadSongFolder(plSongs.front().songItem.folder,
                                                  plSongs.front().songOrdinal,
                                                  false,
                                                  plSongs.front().entryUid);
    }

    if (!loadedInitial && appConfig.data.lastSongFolder.isNotEmpty())
    {
        const juce::File candidate(appConfig.data.lastSongFolder);
        if (candidate.isDirectory())
        {
            int initialPrg = 1;
            if (const auto* libItem = libraryManager.findByFolderName(candidate.getFileName()))
                initialPrg = libItem->libraryNumber;
            loadedInitial = requestLoadSongFolder(candidate, initialPrg, false, {});
        }
    }

    if (!loadedInitial && !libraryManager.getLibraryItems().empty())
    {
        const auto& first = libraryManager.getLibraryItems().front();
        requestLoadSongFolder(first.folder, first.libraryNumber, false, {});
    }

    if (loadedPortable && footerStatusText.startsWith("Bereit:"))
        footerStatusText += utf8("  •  Show-Datei (stageplayer_library.json) geladen");

    applyRuntimeHardeningSettings();
    if (auto xml = deviceManager.createStateXml())
        lastKnownGoodAudioStateXml = xml->toString();
    if (auto* dev = deviceManager.getCurrentAudioDevice())
        baselineDriverXruns = std::max(0, dev->getXRunCount());

    if (startupRecoveryInfo.hasNewCrashReport)
    {
        ShowBlackboxLog::instance().log(BlackboxLevel::Error,
                                        "RECOVERY",
                                        "Vorheriger Absturz erkannt: " + startupRecoveryInfo.lastCrashSummary);
        footerStatusText = utf8("Hinweis nach Absturz: Crash-Dump gespeichert (Setup -> Show-Log & Diagnose)");
    }
    else if (startupRecoveryInfo.previousDirtyShutdown)
    {
        ShowBlackboxLog::instance().log(BlackboxLevel::Warning,
                                        "RECOVERY",
                                        "Vorherige Sitzung wurde nicht sauber beendet (Stromausfall / harter Abbruch).");
        footerStatusText = utf8("Hinweis: Vorherige Sitzung wurde unerwartet beendet – Show-Log prüfen");
    }

    lastWatchdogCheckMs = juce::Time::currentTimeMillis();
    runHardwareWatchdog(false);
    applyRedundancyAndPreloadSettings();
    tryAutoSelectHardwareProfileOnStartup();
    updateProfileButtonAppearance();

    if (appConfig.data.stageRecBridgeEnabled)
        engine.setRecTapBridgeEnabled(true);

    runSilentShowCheck();
    saveConfiguration();
}

void MainComponent::saveConfiguration()
{
    if (auto xml = deviceManager.createStateXml())
        appConfig.data.audioDeviceStateXml = xml->toString();

    appConfig.data.audioRoutingInitialized = true;
    appConfig.data.audioTrackDefs = mixerPanel.getAudioDefinitions();
    appConfig.data.midiTrackDefs  = mixerPanel.getMidiDefinitions();

    for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
    {
        appConfig.data.audioOutputChannels[i] = engine.getAudioTrackOutputChannel(i);
        appConfig.data.audioGainDb[i]         = engine.getAudioTrackGainDb(i);
        appConfig.data.audioMuted[i]          = engine.isAudioTrackMuted(i);
    }

    for (size_t m = 0; m < kMaxMidiTrackSlots; ++m)
    {
        appConfig.data.midiOutputPortIds[m]    = engine.getMidiDispatcher().getTrackOutputPort(m);
        appConfig.data.midiChannelOverrides[m] = engine.getMidiDispatcher().getTrackChannelOverride(m);
    }

    if (libraryManager.getRootFolder().isDirectory())
        appConfig.data.songsRootFolder = libraryManager.getRootFolder().getFullPathName();

    appConfig.data.playlists           = libraryManager.getPlaylists();
    appConfig.data.activePlaylistIndex = libraryManager.getActivePlaylistIndex();
    appConfig.data.playlistViewActive  = libraryManager.isPlaylistViewActive();
    appConfig.data.songSettings              = libraryManager.getAllSongSettings();
    appConfig.data.defaultPlaybackSwitchMode = libraryManager.getDefaultPlaybackSwitchMode();
    appConfig.data.midiRemote                = midiRemote.getConfig();
    appConfig.data.transportHeaderHeightPx   = transportHeaderHeightPx;
    appConfig.data.timelineHeightRatio       = timelineHeightRatio;
    appConfig.data.timelineCollapsed         = timelineComponent.isCollapsed();
    appConfig.data.midiMixerCollapsed        = mixerPanel.isMidiSectionCollapsed();
    appConfig.data.showMidiUi                = mixerPanel.isMidiSectionVisible();
    appConfig.data.uiScaleFactor             = uiScaleFactor;

    appConfig.save();
    if (libraryManager.getRootFolder().isDirectory())
        appConfig.savePortableLibrary(libraryManager.getRootFolder());

    updateProfileButtonAppearance();
    publishWebFullState();
}

void MainComponent::applyLoadedShowDataToUiAndEngine()
{
    mixerPanel.setTrackDefinitions(appConfig.data.audioTrackDefs, appConfig.data.midiTrackDefs);
    midiRemote.setHavarieTrackIndex(findHavarieTrackIndex());
    mixerPanel.rebuildAudioOutputChoices();
    mixerPanel.rebuildMidiOutputChoices();

    libraryManager.setDefaultPlaybackSwitchMode(appConfig.data.defaultPlaybackSwitchMode);
    libraryManager.setAllSongSettings(appConfig.data.songSettings);
    libraryManager.setPlaylists(appConfig.data.playlists);
    libraryManager.setActivePlaylistIndex(appConfig.data.activePlaylistIndex);
    libraryManager.setPlaylistViewActive(appConfig.data.playlistViewActive);

    midiRemote.applyConfig(appConfig.data.midiRemote);
    songLoader.clearCache();

    if (libraryManager.getRootFolder().isDirectory())
        libraryManager.scanRootFolder(libraryManager.getRootFolder());

    libraryPanel.refreshList();
    updateFocusedPlaylistPosition();
    applyCurrentSongSettingsToEngine();
    triggerNextSongPreload();
    triggerSmartRamPreload();
    runSilentShowCheck();
}

juce::File MainComponent::findBundledDemoRootFolder() const
{
    juce::Array<juce::File> searchRoots;
    searchRoots.add(juce::File::getCurrentWorkingDirectory());
    searchRoots.add(juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory());

    for (auto dir : searchRoots)
    {
        for (int depth = 0; depth < 6 && dir.isDirectory(); ++depth)
        {
            auto demoParent = dir.getChildFile("DemoSongs");
            if (demoParent.isDirectory())
                return demoParent;
            dir = dir.getParentDirectory();
        }
    }
    return {};
}

void MainComponent::promptChooseRootSongsFolder()
{
    juce::File initialDir = libraryManager.getRootFolder().isDirectory()
        ? libraryManager.getRootFolder()
        : juce::File::getSpecialLocation(juce::File::userMusicDirectory);

    activeFolderChooser = std::make_unique<juce::FileChooser>(
        utf8("Songs-Hauptverzeichnis auswählen (enthält 001_Songname, 002_Songname ...)"),
        initialDir);

    constexpr int flags = juce::FileBrowserComponent::openMode
                        | juce::FileBrowserComponent::canSelectDirectories;

    activeFolderChooser->launchAsync(flags, [this](const juce::FileChooser& chooser)
    {
        const auto chosen = chooser.getResult();
        if (chosen.isDirectory())
        {
            const bool hadPortable = AppConfig::getPortableLibraryFile(chosen).existsAsFile();
            if (hadPortable)
            {
                appConfig.loadPortableLibrary(chosen);
                applyLoadedShowDataToUiAndEngine();
            }

            const int count = libraryManager.scanRootFolder(chosen);
            if (!hadPortable)
                libraryManager.setPlaylistViewActive(false);

            libraryPanel.refreshList();
            appConfig.data.songsRootFolder = chosen.getFullPathName();
            saveConfiguration();

            footerStatusText = juce::String(count) + utf8(" Song-Ordner im Hauptverzeichnis erkannt")
                             + (hadPortable ? utf8(" (inkl. portabler stageplayer_library.json)") : "")
                             + ": " + chosen.getFullPathName();
            if (count > 0 && !engine.isPlaying())
                requestLoadSongFolder(libraryManager.getLibraryItems().front().folder,
                                      libraryManager.getLibraryItems().front().libraryNumber,
                                      false,
                                      {});
            triggerSmartRamPreload();
            runSilentShowCheck();
            repaint();
        }
    });
}

void MainComponent::promptLoadSingleSongFolder()
{
    juce::File initialDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    if (appConfig.data.lastSongFolder.isNotEmpty())
    {
        const juce::File prev(appConfig.data.lastSongFolder);
        if (prev.getParentDirectory().isDirectory())
            initialDir = prev.getParentDirectory();
    }

    activeFolderChooser = std::make_unique<juce::FileChooser>(
        utf8("Einzelnen Song-Ordner auswählen"),
        initialDir);

    constexpr int flags = juce::FileBrowserComponent::openMode
                        | juce::FileBrowserComponent::canSelectDirectories;

    activeFolderChooser->launchAsync(flags, [this](const juce::FileChooser& chooser)
    {
        const auto chosen = chooser.getResult();
        if (chosen.isDirectory())
            requestLoadSongFolder(chosen, -1, true, {});
    });
}

void MainComponent::applySongTrackTrimsToEngine(const SongEntrySettings& settings)
{
    const auto& defs = mixerPanel.getAudioDefinitions();
    const size_t count = std::min(defs.size(), kMaxAudioTrackSlots);
    for (size_t i = 0; i < count; ++i)
        engine.setAudioTrackSongTrimDb(i, settings.getTrackGainTrimDb(defs[i].id));
    for (size_t i = count; i < kMaxAudioTrackSlots; ++i)
        engine.setAudioTrackSongTrimDb(i, 0.0f);
}

void MainComponent::openSongMixPopover(juce::Component* targetButton)
{
    const SongData* song = engine.getCurrentSong();
    if (currentLoadedFolderKey.isEmpty() || song == nullptr || targetButton == nullptr)
    {
        footerStatusText = utf8("Bitte zuerst einen Song laden, um den Song-Mix anzupassen.");
        repaint();
        return;
    }

    const auto defs = mixerPanel.getAudioDefinitions();
    std::vector<bool> loadedFlags(defs.size(), false);
    for (size_t i = 0; i < defs.size() && i < song->numAudioTracks && i < kMaxAudioTrackSlots; ++i)
        loadedFlags[i] = song->audioTracks[i].loaded;

    const juce::String folderKey = currentLoadedFolderKey;
    const auto initialSettings = libraryManager.getSettingsForSong(folderKey);

    auto popover = std::make_unique<SongMixPopover>(
        song->title,
        defs,
        std::move(loadedFlags),
        initialSettings,
        [this, folderKey](const juce::String& trackId, float trimDb, bool commitSave)
        {
            if (folderKey != currentLoadedFolderKey)
                return;

            auto s = libraryManager.getSettingsForSong(folderKey);
            s.setTrackGainTrimDb(trackId, trimDb);
            libraryManager.setSettingsForSong(folderKey, s);
            applySongTrackTrimsToEngine(s);
            transportHeader.syncFromSongSettings(s);
            broadcastMasterSyncState("trim", false);
            if (commitSave)
                saveConfiguration();
        },
        [this, folderKey]()
        {
            if (folderKey != currentLoadedFolderKey)
                return;

            auto s = libraryManager.getSettingsForSong(folderKey);
            s.clearAllTrackGainTrims();
            libraryManager.setSettingsForSong(folderKey, s);
            applySongTrackTrimsToEngine(s);
            transportHeader.syncFromSongSettings(s);
            broadcastMasterSyncState("trim", false);
            saveConfiguration();
        });

    const auto targetBounds = getLocalArea(targetButton, targetButton->getLocalBounds());
    juce::CallOutBox::launchAsynchronously(std::move(popover), targetBounds, this);
}

void MainComponent::applyCurrentSongSettingsToEngine()
{
    if (currentLoadedFolderKey.isEmpty())
        return;

    const auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
    engine.setPlaybackSpeed(s.playbackSpeed);
    engine.setStartCue(s.hasStartCue, s.startCueSeconds);
    engine.setEndCue(s.hasEndCue, s.endCueSeconds);
    applySongTrackTrimsToEngine(s);

    transportHeader.syncFromSongSettings(s);
    timelineComponent.refreshFromEngine();
    libraryPanel.refreshList();
    libraryPanel.setActiveLoadedState(currentLoadedFolderKey, currentLoadedPlaylistUid);
}

void MainComponent::updateCurrentSongSetting(std::function<void(SongEntrySettings&)> mutator)
{
    if (currentLoadedFolderKey.isEmpty())
        return;

    auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
    mutator(s);
    libraryManager.setSettingsForSong(currentLoadedFolderKey, s);
    applyCurrentSongSettingsToEngine();
    saveConfiguration();
}

void MainComponent::triggerNextSongPreload()
{
    if (const auto nextItem = libraryPanel.peekNextSongForPreload())
    {
        songLoader.preloadSongInBackground(nextItem->folder,
                                           nextItem->libraryNumber,
                                           mixerPanel.getAudioDefinitions(),
                                           mixerPanel.getMidiDefinitions());
    }
}

void MainComponent::clearQueuedSong()
{
    pendingQueuedSong.clear();
    transportHeader.setQueuedSongInfo({});
    libraryPanel.setQueuedLoadedState({}, {});
    publishWebFullState();
}

void MainComponent::commitPendingQueuedSong()
{
    if (!pendingQueuedSong.isValid())
        return;

    const auto nextSong = pendingQueuedSong;
    pendingQueuedSong.clear();
    transportHeader.setQueuedSongInfo({});
    libraryPanel.setQueuedLoadedState({}, {});

    requestLoadSongFolder(nextSong.folder, nextSong.programNumber, false, nextSong.playlistEntryUid);
}

bool MainComponent::requestLoadSongFolder(const juce::File& folder,
                                          int programNumberOverride,
                                          bool checkPlaybackLock,
                                          const juce::String& playlistEntryUid)
{
    if (!folder.isDirectory())
        return false;

    if (checkPlaybackLock && engine.isPlaying() && currentLoadedFolderKey.isNotEmpty())
    {
        const auto activeSettings = libraryManager.getSettingsForSong(currentLoadedFolderKey);
        const auto swMode = activeSettings.getEffectiveSwitchMode();

        if (swMode == PlaybackSwitchMode::BlockDuringPlayback)
        {
            footerStatusText = utf8("Songwechsel blockiert: Der laufende Song ist während der Wiedergabe gesperrt (zuerst STOPP drücken)!");
            webServer.sendNoticeToClients(utf8("Songwechsel gesperrt (erst STOPP drücken)"));
            libraryPanel.setActiveLoadedState(currentLoadedFolderKey, currentLoadedPlaylistUid);
            repaint();
            return false;
        }

        if (swMode == PlaybackSwitchMode::QueueUntilStop)
        {
            const juce::String targetFolderName = folder.getFileName();
            juce::String targetTitle = targetFolderName;
            int targetPrg = programNumberOverride;
            if (const auto* item = libraryManager.findByFolderName(targetFolderName))
            {
                targetTitle = item->title;
                if (targetPrg <= 0)
                    targetPrg = item->libraryNumber;
            }
            if (targetPrg <= 0)
                targetPrg = 1;

            pendingQueuedSong.folder           = folder;
            pendingQueuedSong.folderName       = targetFolderName;
            pendingQueuedSong.title            = targetTitle;
            pendingQueuedSong.programNumber    = targetPrg;
            pendingQueuedSong.playlistEntryUid = playlistEntryUid;

            // Vorgemerkten Song SOFORT im Hintergrund in den RAM-Cache vorladen -> < 1 ms Wechsel beim Stopp!
            songLoader.preloadSongInBackground(folder,
                                               targetPrg,
                                               mixerPanel.getAudioDefinitions(),
                                               mixerPanel.getMidiDefinitions());

            transportHeader.setQueuedSongInfo(targetTitle);
            libraryPanel.setQueuedLoadedState(targetFolderName, playlistEntryUid);
            libraryPanel.setActiveLoadedState(currentLoadedFolderKey, currentLoadedPlaylistUid);

            footerStatusText = utf8("Nächster Song: ") + targetTitle;
            webServer.sendNoticeToClients(utf8("Nächster Song: ") + targetTitle);
            publishWebFullState();
            repaint();
            return false;
        }
    }

    // Bei normalem/sofortigem Laden etwaigen veralteten Warteschlangen-Eintrag leeren
    if (pendingQueuedSong.isValid())
    {
        pendingQueuedSong.clear();
        transportHeader.setQueuedSongInfo({});
        libraryPanel.setQueuedLoadedState({}, {});
    }

    double targetRate = engine.getDeviceSampleRate();
    if (auto* dev = deviceManager.getCurrentAudioDevice())
        targetRate = dev->getCurrentSampleRate();
    if (targetRate <= 0.0)
        targetRate = 48000.0;

    const int fallbackPrg = (programNumberOverride > 0) ? programNumberOverride : 1;
    auto res = songLoader.loadSongFromFolder(folder,
                                             targetRate,
                                             fallbackPrg,
                                             mixerPanel.getAudioDefinitions(),
                                             mixerPanel.getMidiDefinitions());
    if (!res.succeeded())
    {
        ShowBlackboxLog::instance().log(BlackboxLevel::Error, "SONG", "Laden fehlgeschlagen (" + folder.getFileName() + "): " + res.errorMessage);
        footerStatusText = "Fehler beim Laden: " + res.errorMessage;
        repaint();
        return false;
    }

    ShowBlackboxLog::instance().log(BlackboxLevel::Info,
                                    "SONG",
                                    "Song geladen: \"" + res.song->title + "\" [" + folder.getFileName() + "] ("
                                        + juce::String(res.loadTimeMs, 1) + (res.fromCache ? " ms Cache)" : " ms Disk)"));

    currentLoadedFolderKey = folder.getFileName();
    currentLoadedPlaylistUid = playlistEntryUid;
    updateFocusedPlaylistPosition();
    const juce::String loadedTitle = res.song->title;

    const auto savedSettings = libraryManager.getSettingsForSong(currentLoadedFolderKey);
    engine.setPlaybackSpeed(savedSettings.playbackSpeed);
    engine.setStartCue(savedSettings.hasStartCue, savedSettings.startCueSeconds);
    engine.setEndCue(savedSettings.hasEndCue, savedSettings.endCueSeconds);
    applySongTrackTrimsToEngine(savedSettings);

    engine.setSong(res.song, fallbackPrg);
    midiRemote.resetStartArmState();

    transportHeader.syncFromSongSettings(savedSettings);
    mixerPanel.refreshSongMetadata();
    transportHeader.refreshFromEngine();
    timelineComponent.refreshFromEngine();
    libraryPanel.setActiveLoadedState(currentLoadedFolderKey, currentLoadedPlaylistUid);

    // Sofort den nächsten Song der Playlist/Bibliothek im Hintergrund in den RAM-Cache vorladen!
    triggerNextSongPreload();
    broadcastMasterSyncState("load", true);
    if (res.song->beatMap.isValid())
        stageLightBridge.setActiveBeatMap(std::make_shared<BeatMap>(res.song->beatMap));
    else
        stageLightBridge.setActiveBeatMap(nullptr);
    if (!res.song->lightCues.isEmpty())
        stageLightBridge.setActiveLightCueTrack(std::make_shared<LightCueTrack>(res.song->lightCues));
    else
        stageLightBridge.setActiveLightCueTrack(nullptr);
    timelineComponent.setDisplayLightCuesOverride(nullptr);
    timelineComponent.setDisplayWingCuesOverride(nullptr);
    wingCueScheduler.setWingCueTrack(!res.song->wingCues.isEmpty()
                                         ? std::make_shared<WingCueTrack>(res.song->wingCues)
                                         : nullptr);
    wingOscClient.resetSongAutomationStates();
    if (!engine.isPlaying())
    {
        const double loadBpm = res.song->beatMap.isValid() ? res.song->beatMap.averageBpm : 0.0;
        stageLightBridge.sendTransportState(false, currentLoadedFolderKey, loadedTitle, 0, loadBpm);
    }
    wingDelayTempoTracker.reset();
    syncWingDelayTempoForCurrentSong(true);

    appConfig.data.lastSongFolder = folder.getFullPathName();
    saveConfiguration();

    const juce::String timingBadge = res.fromCache
        ? (" [Sofort-Cache: " + juce::String(res.loadTimeMs, 1) + " ms]")
        : (" [Geladen in " + juce::String(res.loadTimeMs, 0) + " ms]");

    footerStatusText = utf8("Bereit: \"") + loadedTitle + "\"" + timingBadge
                     + utf8("  •  Rechtsklick auf Timeline = Start-/End-Cue  •  Esc = Stopp");
    if (!res.warnings.isEmpty())
        footerStatusText += utf8("  •  Warnung: ") + res.warnings.joinIntoString(", ");

    repaint();
    return true;
}

void MainComponent::handleRemoteSelectByNumber(int oneBasedNumber, bool targetPlaylist, const juce::String& sourceLabel)
{
    if (targetPlaylist)
    {
        const auto plSongs = libraryManager.getResolvedActivePlaylistSongsOnly();
        if (oneBasedNumber >= 1 && static_cast<size_t>(oneBasedNumber) <= plSongs.size())
        {
            const auto& row = plSongs[static_cast<size_t>(oneBasedNumber - 1)];
            requestLoadSongFolder(row.songItem.folder, row.songOrdinal, true, row.entryUid);
        }
        else
        {
            footerStatusText = sourceLabel + " Song-Auswahl: Playlist-Position " + juce::String(oneBasedNumber) + " existiert nicht.";
            repaint();
        }
    }
    else
    {
        if (const auto* item = libraryManager.getByLibraryNumber(oneBasedNumber))
        {
            requestLoadSongFolder(item->folder, item->libraryNumber, true, {});
        }
        else
        {
            footerStatusText = sourceLabel + " Song-Auswahl: Song Nr. " + juce::String(oneBasedNumber) + " nicht in Bibliothek.";
            repaint();
        }
    }
}

void MainComponent::handleRemoteSelectByFolder(const juce::String& folderName)
{
    if (const auto* item = libraryManager.findByFolderName(folderName))
        requestLoadSongFolder(item->folder, item->libraryNumber, true, {});
}

void MainComponent::updateFocusedPlaylistPosition()
{
    const int plIdx = libraryManager.getActivePlaylistIndex();
    if (plIdx != lastFocusedPlaylistIndex)
    {
        lastFocusedPlaylistIndex = plIdx;
        lastFocusedPlaylistRowIndex = -1;
        libraryPanel.resetLastKnownPlaylistRowIndex();
    }

    const auto resolvedRows = libraryManager.getResolvedActivePlaylistRows();
    if (currentLoadedPlaylistUid.isNotEmpty())
    {
        const bool uidExists = std::any_of(resolvedRows.begin(), resolvedRows.end(), [this](const ResolvedPlaylistRow& r)
        {
            return !r.isRoundMarker && r.entryUid == currentLoadedPlaylistUid;
        });
        if (!uidExists)
            currentLoadedPlaylistUid.clear();
    }

    const int targetIdx = SongLibraryManager::findBestPlaylistRowIndex(
        resolvedRows, currentLoadedFolderKey, currentLoadedPlaylistUid, lastFocusedPlaylistRowIndex);

    if (targetIdx >= 0)
    {
        lastFocusedPlaylistRowIndex = targetIdx;
        focusedPlaylistRowUid = resolvedRows[static_cast<size_t>(targetIdx)].entryUid;
    }
    else
    {
        focusedPlaylistRowUid.clear();
    }
}

void MainComponent::updateAudioDeviceBadgeText()
{
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        hasActiveAudioDevice = true;
        const double sr = dev->getCurrentSampleRate();
        const int buf = dev->getCurrentBufferSizeSamples();
        const double latMs = (sr > 0.0) ? (static_cast<double>(buf) * 1000.0 / sr) : 0.0;

        deviceBadgeText = dev->getTypeName() + utf8(" • ") + dev->getName()
                        + utf8(" • ") + juce::String(sr / 1000.0, 1) + " kHz / "
                        + juce::String(buf) + " smp (" + juce::String(latMs, 1) + " ms)";
    }
    else
    {
        hasActiveAudioDevice = false;
        deviceBadgeText = "Kein Audio-Interface aktiv";
    }
}

void MainComponent::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &deviceManager)
    {
        if (isSwitchingHardwareProfile)
            return;

        updateAudioDeviceBadgeText();
        if (auto* dev = deviceManager.getCurrentAudioDevice())
        {
            if (auto xml = deviceManager.createStateXml())
                lastKnownGoodAudioStateXml = xml->toString();
            baselineDriverXruns = std::max(0, dev->getXRunCount());
            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "AUDIO", "Audio-Gerät aktiv: " + deviceBadgeText);
        }
        else
        {
            ShowBlackboxLog::instance().log(BlackboxLevel::Warning, "AUDIO", "Kein aktives Audio-Gerät.");
            broadcastMasterSyncState("takeover", true, true);
        }
        mixerPanel.rebuildAudioOutputChoices();
        saveConfiguration();
        repaint();
    }
}

void MainComponent::timerCallback()
{
    engine.reclaimRetiredSongs();

    const bool playingNow = engine.isPlaying();
    const uint64_t autoStopNow = engine.getAutoStopCounter();
    const uint64_t dropStopNow = engine.getAudioDeviceDropStopCounter();
    if (playingNow != lastObservedEnginePlaying)
    {
        lastObservedEnginePlaying = playingNow;
        const auto* curSong = engine.getCurrentSong();
        const juce::String title = (curSong != nullptr) ? curSong->title : juce::String("Kein Song");
        const int64_t posMs = static_cast<int64_t>(std::llround(std::max(0.0, engine.getCurrentPositionSeconds()) * 1000.0));
        const double activeBpm = (curSong != nullptr && curSong->beatMap.isValid()) ? curSong->beatMap.averageBpm : 0.0;
        stageLightBridge.sendTransportState(playingNow, currentLoadedFolderKey, title, posMs, activeBpm);
        engine.updateRecTapMetadata(liveLockActive, currentLoadedFolderKey, (curSong != nullptr) ? curSong->title : juce::String());
        if (playingNow)
        {
            pendingMicBoostActivateAtMs = 0;
            syncWingDelayTempoForCurrentSong(true);
            lastObservedDeviceDropStopCount = dropStopNow;
            const juce::String startSrc = engine.consumeLastTransportCommandSource(true);
            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "TRANSPORT",
                "Wiedergabe START: \"" + title + "\" [Quelle: " + (startSrc.isNotEmpty() ? startSrc : juce::String("App/System")) + "]");
            broadcastMasterSyncState("start", true);
            if (appConfig.data.wingOscEnabled
                && appConfig.data.wingMicBoostAutoEnabled
                && !redundancySync.shouldSuppressAudioOutput()
                && wingOscClient.getStatus().micBoostActive)
            {
                applyMicBoostState(false, "Song-Start (Auto)");
            }
        }
        else if (dropStopNow != lastObservedDeviceDropStopCount || !isMasterAudioInterfaceHealthy())
        {
            pendingMicBoostActivateAtMs = 0;
            wingCueScheduler.reset();
            wingDelayTempoTracker.reset();
            wingOscClient.resetSongAutomationStates();
            lastObservedDeviceDropStopCount = dropStopNow;
            ShowBlackboxLog::instance().log(BlackboxLevel::Error,
                                            "WATCHDOG",
                                            utf8("Audio-Interface während Wiedergabe getrennt – sofortiges Failover an Backup! (")
                                                + describeMasterAudioHealth() + ")");
            broadcastMasterSyncState("takeover", true, true);
        }
        else if (autoStopNow != lastObservedAutoStopCount)
        {
            wingCueScheduler.reset();
            wingDelayTempoTracker.reset();
            wingOscClient.resetSongAutomationStates();
            lastObservedAutoStopCount = autoStopNow;
            engine.consumeLastTransportCommandSource(false);
            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "TRANSPORT",
                "Wiedergabe AUTO-STOPP (Ende/Cue): \"" + title + "\" [Quelle: Auto-Stopp (Song-Ende/Cue)]");
            broadcastMasterSyncState("stop", true);
            if (appConfig.data.wingOscEnabled
                && appConfig.data.wingMicBoostAutoEnabled
                && !redundancySync.shouldSuppressAudioOutput())
            {
                pendingMicBoostActivateAtMs = juce::Time::currentTimeMillis() + 500;
            }
        }
        else
        {
            wingCueScheduler.reset();
            wingDelayTempoTracker.reset();
            wingOscClient.resetSongAutomationStates();
            const juce::String stopSrc = engine.consumeLastTransportCommandSource(false);
            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "TRANSPORT",
                "Wiedergabe STOPP: \"" + title + "\" [Quelle: " + (stopSrc.isNotEmpty() ? stopSrc : juce::String("App/System")) + "]");
            broadcastMasterSyncState("stop", true);
            if (appConfig.data.wingOscEnabled
                && appConfig.data.wingMicBoostAutoEnabled
                && !redundancySync.shouldSuppressAudioOutput())
            {
                pendingMicBoostActivateAtMs = juce::Time::currentTimeMillis() + 500;
            }
        }
    }

    if (pendingMicBoostActivateAtMs > 0 && juce::Time::currentTimeMillis() >= pendingMicBoostActivateAtMs)
    {
        pendingMicBoostActivateAtMs = 0;
        if (!playingNow
            && appConfig.data.wingOscEnabled
            && appConfig.data.wingMicBoostAutoEnabled
            && !redundancySync.shouldSuppressAudioOutput())
        {
            applyMicBoostState(true, "Song-Ende/Stopp (Auto)");
        }
    }

    if (playingNow && appConfig.data.wingOscEnabled)
    {
        const auto dueWing = wingCueScheduler.poll(true, engine.getCurrentPositionSeconds());
        for (const auto& wCue : dueWing)
            wingOscClient.executeCueAction(wCue.action);
        syncWingDelayTempoForCurrentSong(false);
    }

    // Wenn ein Song vorgemerkt wurde und die Wiedergabe gestoppt hat (manuell, MIDI oder Auto-Stop), sofort laden!
    if (pendingQueuedSong.isValid() && !playingNow)
        commitPendingQueuedSong();

    const double midiStopArmRem = midiRemote.getStopArmedRemainingSeconds();
    const double startArmRem    = midiRemote.getStartArmedRemainingSeconds();
    transportHeader.refreshFromEngine();
    transportHeader.setStopArmedState(midiStopArmRem, static_cast<int>(midiRemote.getStopArmSource()));
    transportHeader.setStartArmedState(startArmRem);
    timelineComponent.refreshFromEngine();
    mixerPanel.updateLiveTelemetry();

    const int64_t nowMs = juce::Time::currentTimeMillis();
    if (nowMs - lastDiagSampleMs >= 120)
    {
        lastDiagSampleMs = nowMs;
        const uint64_t prevXruns = cachedAudioDiag.xrunCount;
        const uint64_t prevClips = cachedAudioDiag.clipSampleCount;

        cachedAudioDiag = engine.consumeAudioDiagnostics();
        int devXruns = 0;
        if (auto* dev = deviceManager.getCurrentAudioDevice())
            devXruns = std::max(0, dev->getXRunCount() - baselineDriverXruns);
        cachedTotalXruns = cachedAudioDiag.xrunCount + static_cast<uint64_t>(devXruns);

        if ((cachedAudioDiag.xrunCount > prevXruns || cachedAudioDiag.clipSampleCount > prevClips)
            && (nowMs - lastDiagLogMs >= 2000))
        {
            lastDiagLogMs = nowMs;
            if (cachedAudioDiag.xrunCount > prevXruns)
                ShowBlackboxLog::instance().log(BlackboxLevel::Warning,
                                                "AUDIO",
                                                "Audio-Dropout / XRun erkannt (Gesamt: " + juce::String(cachedTotalXruns) + ")");
            if (cachedAudioDiag.clipSampleCount > prevClips)
                ShowBlackboxLog::instance().log(BlackboxLevel::Warning,
                                                "LIMITER",
                                                "Ausgangs-Spitze abgefangen (Soft-Limiter GR: -"
                                                    + juce::String(cachedAudioDiag.lastGainReductionDb, 1) + " dB)");
        }
        if (!footerDiagBounds.isEmpty())
            repaint(footerDiagBounds.expanded(4, 2));
    }

    if (nowMs - lastWatchdogCheckMs >= 2500)
    {
        lastWatchdogCheckMs = nowMs;
        runHardwareWatchdog(false);
    }

    if (nowMs - lastRedundancyHeartbeatMs >= 50)
    {
        lastRedundancyHeartbeatMs = nowMs;
        {
            const auto* tapSong = engine.getCurrentSong();
            engine.updateRecTapMetadata(liveLockActive,
                                        currentLoadedFolderKey,
                                        (tapSong != nullptr) ? tapSong->title : juce::String());
        }
        redundancySync.tickWatchdog();
        const auto rSnap = redundancySync.getStatusSnapshot();
        if (rSnap.role == RedundancyRole::Master)
        {
            consecutiveAudioCbStallTicks = (engine.getMillisecondsSinceLastAudioCallback() > 800.0)
                ? std::min(10, consecutiveAudioCbStallTicks + 1)
                : 0;

            if (!isMasterAudioInterfaceHealthy() && !rSnap.masterYieldedToBackup)
            {
                if (nowMs - lastAudioFailoverLogMs >= 2000)
                {
                    lastAudioFailoverLogMs = nowMs;
                    ShowBlackboxLog::instance().log(BlackboxLevel::Error,
                                                    "REDUNDANZ",
                                                    utf8("Master löst Audio-Failover aus: ") + describeMasterAudioHealth());
                }
                broadcastMasterSyncState("takeover", true, true);
            }
            else
            {
                broadcastMasterSyncState("hb", false);
            }
        }
        else if (rSnap.role == RedundancyRole::Backup)
        {
            redundancySync.sendBackupStatus(buildBackupSyncPayload());
        }

        if (rSnap.backupHasTakenOver != lastRedundancyStatus.backupHasTakenOver
            || rSnap.backupFailoverAlertPending != lastRedundancyStatus.backupFailoverAlertPending
            || rSnap.masterYieldedToBackup != lastRedundancyStatus.masterYieldedToBackup
            || rSnap.peerConnected != lastRedundancyStatus.peerConnected
            || rSnap.statusSummary != lastRedundancyStatus.statusSummary)
        {
            lastRedundancyStatus = rSnap;
            syncOutputSuppressionFromRedundancy();
            updateRedundancyBannerUi();
            publishWebFullState();
            repaint();
        }
    }

    const float inPulse = midiRemote.consumeMidiInActivityPulse();
    const float nextIn = std::max(inPulse, midiInLedBrightness * 0.84f);
    if (std::abs(nextIn - midiInLedBrightness) > 0.02f)
    {
        midiInLedBrightness = (nextIn < 0.02f) ? 0.0f : nextIn;
        repaint(0, 0, getWidth(), 54);
    }

    // Web-Remote Live-Telemetrie & Client-Anzeige aktualisieren
    const bool webRun = webServer.isRunning();
    const int webClients = webServer.getConnectedClientCount();
    const int webPort = webServer.getPort();
    if (webRun != lastWebRunning || webClients != lastWebClientCount || webPort != lastWebPort)
    {
        lastWebRunning = webRun;
        lastWebClientCount = webClients;
        lastWebPort = webPort;
        updateWebRemoteButtonLabel();
    }

    if (webRun && webClients > 0)
    {
        float maxMidiOutLed = 0.0f;
        mixerPanel.fillLiveTelemetrySnapshot(cachedTelemetryL, cachedTelemetryR, cachedTelemetryMidi, maxMidiOutLed);

        WebTelemetryPacket pkt;
        pkt.positionSeconds           = engine.getCurrentPositionSeconds();
        pkt.remainingSeconds          = std::max(0.0, engine.getEffectiveEndSeconds() - pkt.positionSeconds);
        pkt.playing                   = playingNow;
        pkt.midiInLed                 = midiInLedBrightness;
        pkt.midiOutLed                = maxMidiOutLed;
        pkt.midiStopArmedRemainingSec = midiStopArmRem;
        pkt.cpuLoadPercent            = cachedAudioDiag.cpuLoadPercent;
        pkt.xrunCount                 = cachedTotalXruns;
        pkt.limiterActive             = cachedAudioDiag.limiterActiveNow;
        pkt.clipLatched               = cachedAudioDiag.clipLatched;
        pkt.meterLeft                 = cachedTelemetryL;
        pkt.meterRight                = cachedTelemetryR;
        pkt.midiTrackLeds             = cachedTelemetryMidi;
        webServer.updateTelemetry(pkt);
    }
}

bool MainComponent::keyStateChanged(bool isKeyDown)
{
    juce::ignoreUnused(isKeyDown);
    if (!juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::spaceKey))
        spaceKeyHeld = false;
    if (!juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::escapeKey))
        escapeKeyHeld = false;
    return false;
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if (key.getModifiers().isCommandDown())
    {
        const auto ch = key.getTextCharacter();
        const int kc = key.getKeyCode();
        if (ch == '+' || ch == '=' || kc == juce::KeyPress::numberPadAdd)
        {
            stepUiScale(+1);
            return true;
        }
        if (ch == '-' || kc == juce::KeyPress::numberPadSubtract)
        {
            stepUiScale(-1);
            return true;
        }
        if (ch == '0' || kc == juce::KeyPress::numberPad0)
        {
            applyUiScale(1.0f, true);
            return true;
        }
    }

    if (key == juce::KeyPress::spaceKey)
    {
        if (liveLockActive)
        {
            if (!appConfig.data.liveLockSpacebarTransportEnabled)
                return true;
            if (spaceKeyHeld)
                return true;
            spaceKeyHeld = true;
            midiRemote.triggerDoubleStopToggle(MidiRemoteController::StopArmSource::Keyboard, "Tastatur (Leertaste)");
            return true;
        }
        engine.toggleStartStop("Tastatur (Leertaste)");
        return true;
    }
    if (key == juce::KeyPress::escapeKey)
    {
        if (liveLockActive && engine.isPlaying())
        {
            if (escapeKeyHeld)
                return true;
            escapeKeyHeld = true;
            midiRemote.triggerDoubleStopOnly(MidiRemoteController::StopArmSource::Keyboard, "Tastatur (Esc)");
            return true;
        }
        engine.stopPlayback("Tastatur (Esc)");
        return true;
    }
    if (key == juce::KeyPress::returnKey)
    {
        engine.startPlayback("Tastatur (Enter)");
        return true;
    }
    return false;
}

void MainComponent::mouseMove(const juce::MouseEvent& event)
{
    const bool overSplitter = headerSplitterBounds.expanded(0, 3).contains(event.getPosition())
                           || (!timelineSplitterBounds.isEmpty() && timelineSplitterBounds.expanded(0, 3).contains(event.getPosition()));
    setMouseCursor(overSplitter ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void MainComponent::mouseDown(const juce::MouseEvent& event)
{
    if (event.originalComponent == &micBoostBtn)
    {
        if (event.mods.isPopupMenu())
            showMicBoostContextMenu();
        return;
    }

    draggingHeaderSplitter = false;
    draggingSplitter = false;

    if (!footerDiagBounds.isEmpty() && footerDiagBounds.expanded(4, 3).contains(event.getPosition()))
    {
        if (event.mods.isPopupMenu())
        {
            engine.resetAudioDiagnosticsCounters();
            if (auto* dev = deviceManager.getCurrentAudioDevice())
                baselineDriverXruns = std::max(0, dev->getXRunCount());
            cachedTotalXruns = 0;
            cachedAudioDiag = engine.consumeAudioDiagnostics();
            footerStatusText = utf8("Audio-Diagnosezähler (XRuns / Clip) zurückgesetzt.");
            repaint();
        }
        else
        {
            openDiagnosticsLogDialog();
        }
        return;
    }

    if (headerSplitterBounds.expanded(0, 3).contains(event.getPosition()))
    {
        draggingHeaderSplitter = true;
        headerDragStartY = event.y;
        headerDragStartHeight = transportHeaderHeightPx;
    }
    else if (!timelineSplitterBounds.isEmpty() && timelineSplitterBounds.expanded(0, 3).contains(event.getPosition()))
    {
        draggingSplitter = true;
        splitterDragStartY = event.y;
        splitterDragStartRatio = timelineHeightRatio;
    }
}

void MainComponent::mouseDrag(const juce::MouseEvent& event)
{
    if (draggingHeaderSplitter)
    {
        const int maxHeaderH = std::min(260, std::max(120, getHeight() - 320));
        transportHeaderHeightPx = juce::jlimit(96, maxHeaderH, headerDragStartHeight + (event.y - headerDragStartY));
        resized();
        repaint();
        return;
    }

    if (!draggingSplitter)
        return;

    const int availH = std::max(240, getHeight() - transportHeaderHeightPx - 90);
    const float deltaRatio = static_cast<float>(event.y - splitterDragStartY) / static_cast<float>(availH);
    timelineHeightRatio = juce::jlimit(0.18f, 0.72f, splitterDragStartRatio + deltaRatio);
    resized();
    repaint(timelineSplitterBounds.expanded(0, 6));
}

void MainComponent::mouseUp(const juce::MouseEvent&)
{
    const bool shouldSave = draggingHeaderSplitter || draggingSplitter;
    draggingHeaderSplitter = false;
    draggingSplitter = false;
    if (shouldSave)
        saveConfiguration();
}

void MainComponent::applyUiScale(float newScaleFactor, bool persistToConfig)
{
    const float clamped = juce::jlimit(0.75f, 1.25f, newScaleFactor);
    const float oldScale = juce::Desktop::getInstance().getGlobalScaleFactor();
    uiScaleFactor = clamped;
    appConfig.data.uiScaleFactor = clamped;

    if (std::abs(oldScale - clamped) > 0.005f)
    {
        if (auto* topWin = dynamic_cast<juce::DocumentWindow*>(getTopLevelComponent()))
        {
            const auto oldBounds = topWin->getBounds();
            const auto* disp = juce::Desktop::getInstance().getDisplays().getDisplayForRect(oldBounds);
            const bool looksMaximised = (disp != nullptr)
                && (oldBounds.getWidth() >= disp->userArea.getWidth() - 16)
                && (oldBounds.getHeight() >= disp->userArea.getHeight() - 16);

            juce::Desktop::getInstance().setGlobalScaleFactor(clamped);

            if (!looksMaximised && !topWin->isFullScreen())
            {
                const float ratio = oldScale / clamped;
                int targetW = static_cast<int>(std::round(static_cast<float>(oldBounds.getWidth()) * ratio));
                int targetH = static_cast<int>(std::round(static_cast<float>(oldBounds.getHeight()) * ratio));

                if (const auto* newDisp = juce::Desktop::getInstance().getDisplays().getDisplayForPoint(oldBounds.getCentre()))
                {
                    targetW = std::min(targetW, newDisp->userArea.getWidth());
                    targetH = std::min(targetH, newDisp->userArea.getHeight());
                }
                topWin->setSize(std::max(900, targetW), std::max(620, targetH));
            }
        }
        else
        {
            juce::Desktop::getInstance().setGlobalScaleFactor(clamped);
        }
    }

    resized();
    repaint();

    if (persistToConfig)
    {
        saveConfiguration();
        footerStatusText = utf8("UI-Skalierung: ") + juce::String(static_cast<int>(std::round(clamped * 100.0f)))
                         + utf8(" %  (Strg + / - / 0 zum Anpassen)");
        repaint();
    }
}

void MainComponent::stepUiScale(int direction)
{
    static constexpr std::array<float, 6> kSteps {{ 0.75f, 0.85f, 0.90f, 1.00f, 1.10f, 1.25f }};
    size_t nearestIdx = 3;
    float bestDist = 99.0f;
    for (size_t i = 0; i < kSteps.size(); ++i)
    {
        const float d = std::abs(kSteps[i] - uiScaleFactor);
        if (d < bestDist)
        {
            bestDist = d;
            nearestIdx = i;
        }
    }

    const int nextIdx = juce::jlimit(0, static_cast<int>(kSteps.size()) - 1,
                                     static_cast<int>(nearestIdx) + (direction >= 0 ? 1 : -1));
    applyUiScale(kSteps[static_cast<size_t>(nextIdx)], true);
}

void MainComponent::applyUiTheme(StageTheme theme, bool persistToConfig)
{
    stageLookAndFeel.applyTheme(theme);
    appConfig.data.uiThemeIndex = static_cast<int>(theme);

    setupBtn.setColour(juce::TextButton::buttonColourId,
                       (theme == StageTheme::StudioLight) ? StageColours::accentCyan : StageColours::accentCyan.darker(0.38f));
    setupBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

    libraryPanel.applyThemeColours();
    transportHeader.applyThemeColours();
    mixerPanel.rebuildAudioOutputChoices();
    mixerPanel.rebuildMidiOutputChoices();
    updateLiveLockButtonAppearance();
    updateProfileButtonAppearance();
    updateShowCheckButtonAppearance();
    updateWebRemoteButtonLabel();

    sendLookAndFeelChange();
    repaint();

    if (persistToConfig)
    {
        saveConfiguration();
        footerStatusText = utf8("Farbdesign aktiviert: ") + StageColours::getThemeDisplayName(theme);
        repaint();
    }
}

void MainComponent::showSetupMenu()
{
    const juce::String lockSuffix = liveLockActive ? utf8(" (Live-Lock)") : juce::String();

    juce::PopupMenu backupSub;
    backupSub.addItem(101, utf8("Show-Daten exportieren... (Playlists, Songs, MIDI-IDs)"));
    backupSub.addItem(102, utf8("Komplett-Backup exportieren... (inkl. Audio-/MIDI-Geräte)"));
    backupSub.addSeparator();
    backupSub.addItem(103, utf8("Backup importieren..."));
    backupSub.addItem(106, utf8("BandHelper Setlisten importieren (.json)...") + lockSuffix, !liveLockActive);
    backupSub.addSeparator();
    backupSub.addItem(104, utf8("Portable Show-Datei (stageplayer_library.json) anzeigen"));
    backupSub.addItem(105, utf8("Lokale config.json im Ordner anzeigen"));

    juce::PopupMenu scaleSub;
    static constexpr std::array<std::pair<float, const char*>, 6> kScaleOpts {{
        { 0.75f, "75 %  (Kompakt – 22\" Full-HD)" },
        { 0.85f, "85 %  (Full-HD Empfohlen)" },
        { 0.90f, "90 %" },
        { 1.00f, "100 % (Standard  •  Strg+0)" },
        { 1.10f, "110 %" },
        { 1.25f, "125 % (Groß – 4K / Bühne)" }
    }};
    for (size_t i = 0; i < kScaleOpts.size(); ++i)
    {
        const bool isCur = std::abs(uiScaleFactor - kScaleOpts[i].first) < 0.02f;
        scaleSub.addItem(300 + static_cast<int>(i), utf8(kScaleOpts[i].second), true, isCur);
    }

    juce::PopupMenu themeSub;
    for (int i = 0; i <= 3; ++i)
    {
        const auto t = static_cast<StageTheme>(i);
        themeSub.addItem(200 + i, StageColours::getThemeDisplayName(t), true, StageColours::activeTheme == t);
    }

    // 1. Audio & Hardware
    juce::PopupMenu audioSub;
    audioSub.addItem(1, utf8("Audio-Interface & Ausgänge...") + lockSuffix, !liveLockActive);
    audioSub.addItem(14, utf8("Hardware-Profile (WING / XR18)...") + lockSuffix, !liveLockActive);
    audioSub.addSeparator();
    audioSub.addItem(15, utf8("StageRec Audio-Bridge (ASIO-Tap 1–48) aktiv") + lockSuffix,
                     !liveLockActive, appConfig.data.stageRecBridgeEnabled);

    // 2. Fernsteuerung (MIDI / OSC) inkl. 2-Klick-OSC-Sender-Schnellwechsel
    const auto oscSt = oscRemote.getStatus();
    const auto oscCfg = oscRemote.getConfig();
    const juce::String oscSuffix = oscSt.listening
        ? (" (UDP " + juce::String(oscSt.listenPort) + utf8(" · ") + oscSt.activeFilterSummary + ")")
        : (oscSt.lastError.isNotEmpty() ? " (Fehler)" : " (Aus)");

    juce::PopupMenu remoteSub;
    remoteSub.addItem(16, utf8("OSC-Fernsteuerung (BandHelper)...") + oscSuffix);

    std::vector<juce::String> oscFilterIps;
    if (oscCfg.enabled)
    {
        juce::PopupMenu oscFilterSub;
        const juce::String activeIp = OscRemoteServer::normalizeIpAddress(oscCfg.activeSenderFilterIp);
        for (const auto& s : oscCfg.allowedSenders)
        {
            const juce::String ip = OscRemoteServer::normalizeIpAddress(s.ipAddress);
            if (ip.isEmpty())
                continue;
            oscFilterIps.push_back(ip);
        }

        if (!oscFilterIps.empty())
        {
            oscFilterSub.addItem(400, utf8("Alle Geräte erlauben (Filter aus)"), true, !oscCfg.ipFilterEnabled);
            oscFilterSub.addItem(401, utf8("Alle eingetragenen Geräte erlauben"),
                                 true, oscCfg.ipFilterEnabled && activeIp.isEmpty());
            oscFilterSub.addSeparator();
            int idx = 0;
            for (const auto& s : oscCfg.allowedSenders)
            {
                const juce::String ip = OscRemoteServer::normalizeIpAddress(s.ipAddress);
                if (ip.isEmpty())
                    continue;
                if (idx >= 16)
                    break;
                const juce::String label = "Nur " + (s.name.trim().isNotEmpty() ? s.name.trim() : ip) + " (" + ip + ")";
                oscFilterSub.addItem(410 + idx, label, true, oscCfg.ipFilterEnabled && activeIp == ip);
                ++idx;
            }
            remoteSub.addSubMenu("OSC-Sender-Filter (" + oscSt.activeFilterSummary + ")", oscFilterSub);
        }
    }

    remoteSub.addSeparator();
    remoteSub.addItem(2, utf8("MIDI & Learn... (Schnittstellen & Steuerung)") + lockSuffix, !liveLockActive);
    remoteSub.addItem(3, utf8("MIDI-Übersichtsliste (Belegungen & Konflikte)"));
    remoteSub.addSeparator();
    remoteSub.addItem(11, utf8("MIDI-Spuren & MIDI-Bereich anzeigen (Optional)"),
                      true, appConfig.data.showMidiUi);

    const juce::String remoteSubTitle = oscSt.listening
        ? (oscSt.ipFilterEnabled
               ? (utf8("Fernsteuerung (MIDI / OSC)  [") + oscSt.activeFilterSummary + "]")
               : (utf8("Fernsteuerung (MIDI / OSC)  [UDP ") + juce::String(oscSt.listenPort) + "]"))
        : utf8("Fernsteuerung (MIDI / OSC)");

    // 3. Bühnentechnik (WING / StageLight)
    const auto wingSt = wingOscClient.getStatus();
    const juce::String wingSuffix = wingSt.enabled
        ? (" (" + wingSt.host + ":" + juce::String(wingSt.port) + ")")
        : " (Aus)";
    const auto slStatus = stageLightBridge.getStatus();
    const juce::String slSuffix = slStatus.connected
        ? (" (Verbunden · " + juce::String(slStatus.sceneCount) + " Szenen)")
        : (slStatus.enabled ? " (Getrennt)" : " (Aus)");

    juce::PopupMenu stageTechSub;
    stageTechSub.addItem(10, utf8("Behringer WING Rack (OSC)...") + wingSuffix);
    stageTechSub.addItem(9, utf8("StageLight (DMX-Bridge)...") + slSuffix);

    // 4. Sicherheit, Redundanz & Diagnose
    juce::PopupMenu safetySub;
    safetySub.addItem(7, utf8("Redundanz, Backup-Sync & RAM-Preload...") + lockSuffix, !liveLockActive);
    safetySub.addItem(8, utf8("Live-Lock: Leertaste (Start/Stopp) aktiv") + lockSuffix,
                      !liveLockActive, appConfig.data.liveLockSpacebarTransportEnabled);
    safetySub.addSeparator();
    safetySub.addItem(4, utf8("Show-Check & Song-Datenbank..."));
    safetySub.addItem(5, utf8("Bühnentest (Pilotton & MIDI-In Monitor)...") + lockSuffix, !liveLockActive);
    safetySub.addItem(6, utf8("Show-Log & Echtzeit-Diagnose (Blackbox)..."));

    // 5. Ansicht & Design
    juce::PopupMenu viewSub;
    viewSub.addSubMenu(utf8("UI-Skalierung (Zoom: ") + juce::String(static_cast<int>(std::round(uiScaleFactor * 100.0f))) + " %)", scaleSub);
    viewSub.addSubMenu(utf8("Design / Farbschema"), themeSub);

    juce::PopupMenu menu;
    menu.addSubMenu(utf8("Audio & Hardware"), audioSub);
    menu.addSubMenu(remoteSubTitle, remoteSub);
    menu.addSubMenu(utf8("Bühnentechnik (WING / StageLight)"), stageTechSub);
    menu.addSubMenu(utf8("Sicherheit, Redundanz & Diagnose"), safetySub);
    menu.addSeparator();
    menu.addSubMenu(utf8("Backup & Show-Export"), backupSub);
    menu.addSubMenu(utf8("Ansicht & Design"), viewSub);
    menu.addSeparator();
    menu.addItem(13, utf8("Handbuch öffnen..."));
    menu.addItem(12, utf8("Über StagePlayer Pro..."));

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&setupBtn), [this, oscFilterIps](int choice)
    {
        if (choice == 1 && !liveLockActive)
        {
            RoutingSetupDialog::show(this, deviceManager, appConfig.getConfigFile());
        }
        else if (choice == 14 && !liveLockActive)
        {
            showHardwareProfileMenu(&setupBtn);
        }
        else if (choice == 2 && !liveLockActive)
        {
            MidiControlDialog::show(this, midiRemote, libraryManager, currentLoadedFolderKey, [this]()
            {
                libraryPanel.refreshList();
                runSilentShowCheck();
                saveConfiguration();
                repaint();
            });
        }
        else if (choice == 3)
        {
            MidiOverviewDialog::show(
                this,
                libraryManager,
                midiRemote,
                [this](const SongLibraryItem& item)
                {
                    requestLoadSongFolder(item.folder, item.libraryNumber, true, {});
                    midiRemote.armMidiLearn(MidiLearnTarget::CurrentSongTrigger);
                    footerStatusText = utf8("MIDI Learn aktiv für \"") + item.title
                                     + utf8("\": Tippe jetzt den Song in BandHelper an!");
                    repaint();
                },
                [this]()
                {
                    libraryPanel.refreshList();
                    runSilentShowCheck();
                    saveConfiguration();
                    repaint();
                });
        }
        else if (choice == 4)
        {
            openShowCheckDialog(0);
        }
        else if (choice == 5 && !liveLockActive)
        {
            openShowCheckDialog(1);
        }
        else if (choice == 6)
        {
            openDiagnosticsLogDialog();
        }
        else if (choice == 7 && !liveLockActive)
        {
            openRedundancyDialog();
        }
        else if (choice == 9)
        {
            StageLightDialog::BeatCallbacks beatCbs;
            beatCbs.getSummary = [this]() { return getCurrentBeatMapSummaryText(); };
            beatCbs.onAnalyzeCurrent = [this]() { return analyzeCurrentSongClickTrack(); };
            beatCbs.onShiftBeatOne = [this]() { return shiftCurrentSongBeatOnePhase(); };
            beatCbs.onAnalyzeLibrary = [this](StageLightDialog::BatchProgressFn onProg)
            {
                analyzeLibraryMissingBeatsAsync(std::move(onProg));
            };
            beatCbs.getLightSummary = [this]() { return getCurrentLightCueSummaryText(); };
            beatCbs.onImportMidiCurrent = [this]() { return importDmxc3MidiForCurrentSong(); };
            beatCbs.onImportMidiLibrary = [this](StageLightDialog::BatchProgressFn onProg)
            {
                importDmxc3MidiLibraryAsync(std::move(onProg));
            };
            beatCbs.onAuditRepertoire = [this]()
            {
                std::vector<juce::File> folders;
                for (const auto& item : libraryManager.getLibraryItems())
                    folders.push_back(item.folder);

                juce::StringArray knownIds;
                for (const auto& sc : stageLightBridge.getSceneLibrary())
                    knownIds.add(sc.id);

                const auto res = LightCueTrack::auditLibraryFolders(folders, knownIds);
                juce::String msg = juce::String(res.totalSongs) + " Songs: "
                    + juce::String(res.songsWithBeats) + "x beats.json, "
                    + juce::String(res.songsWithLights) + "x lights.json ("
                    + juce::String(res.totalLightCues) + " Cues)";
                if (knownIds.isEmpty())
                    msg += utf8(" · Szenen-Check übersprungen (StageLight nicht verbunden)");
                else if (res.missingSceneRefCount > 0)
                    msg += utf8(" · WARNUNG: ") + juce::String(res.missingSceneRefCount)
                        + " unbekannte Szene(n): " + res.missingSceneDetails.joinIntoString(", ");
                else
                    msg += utf8(" · Alle Szenen-IDs gültig");
                return msg;
            };
            beatCbs.onClearLightsCurrent = [this]() { return clearLightsForCurrentSong(); };

            StageLightDialog::show(
                this,
                stageLightBridge,
                appConfig.data.stageLightEnabled,
                appConfig.data.stageLightHost,
                appConfig.data.stageLightPort,
                appConfig.data.stageLightLeadMs,
                appConfig.data.stageLightAutoStart,
                [this](bool enabled, const juce::String& host, int port, int leadMs, bool autoStart)
                {
                    appConfig.data.stageLightEnabled = enabled;
                    appConfig.data.stageLightAutoStart = autoStart;
                    appConfig.data.stageLightHost = host;
                    appConfig.data.stageLightPort = port;
                    appConfig.data.stageLightLeadMs = leadMs;
                    stageLightBridge.setLatencyLeadMs(leadMs);
                    if (enabled)
                        stageLightBridge.start(host, port);
                    else
                        stageLightBridge.stop();
                    saveConfiguration();
                },
                std::move(beatCbs));
        }
        else if (choice == 10)
        {
            openWingOscDialog();
        }
        else if (choice == 16)
        {
            openOscRemoteDialog();
        }
        else if (choice == 400 || choice == 401 || (choice >= 410 && choice < 410 + static_cast<int>(oscFilterIps.size())))
        {
            if (choice == 400)
            {
                appConfig.data.oscRemote.ipFilterEnabled = false;
                appConfig.data.oscRemote.activeSenderFilterIp.clear();
            }
            else if (choice == 401)
            {
                appConfig.data.oscRemote.ipFilterEnabled = true;
                appConfig.data.oscRemote.activeSenderFilterIp.clear();
            }
            else
            {
                appConfig.data.oscRemote.ipFilterEnabled = true;
                appConfig.data.oscRemote.activeSenderFilterIp = oscFilterIps[static_cast<size_t>(choice - 410)];
            }
            oscRemote.applyConfig(appConfig.data.oscRemote);
            saveConfiguration();
            footerStatusText = "OSC-Sender-Filter: " + OscRemoteServer::buildFilterSummary(appConfig.data.oscRemote);
            repaint();
        }
        else if (choice == 8 && !liveLockActive)
        {
            appConfig.data.liveLockSpacebarTransportEnabled = !appConfig.data.liveLockSpacebarTransportEnabled;
            saveConfiguration();
            footerStatusText = appConfig.data.liveLockSpacebarTransportEnabled
                ? utf8("Live-Lock: Start/Stopp über Leertaste AKTIVIERT.")
                : utf8("Live-Lock: Start/Stopp über Leertaste GESPERRT.");
            repaint();
        }
        else if (choice == 11)
        {
            appConfig.data.showMidiUi = !appConfig.data.showMidiUi;
            timelineComponent.setMidiLanesVisible(appConfig.data.showMidiUi);
            mixerPanel.setMidiSectionVisible(appConfig.data.showMidiUi);
            saveConfiguration();
            resized();
            repaint();
            footerStatusText = appConfig.data.showMidiUi
                ? utf8("MIDI-Spuren & MIDI-Bereich eingeblendet.")
                : utf8("MIDI-Spuren & MIDI-Bereich ausgeblendet (nur Audio / Licht / WING FX aktiv).");
        }
        else if (choice == 15 && !liveLockActive)
        {
            appConfig.data.stageRecBridgeEnabled = !appConfig.data.stageRecBridgeEnabled;
            engine.setRecTapBridgeEnabled(appConfig.data.stageRecBridgeEnabled);
            saveConfiguration();
            footerStatusText = appConfig.data.stageRecBridgeEnabled
                ? utf8("StageRec Audio-Bridge (ASIO Shared-Memory Tap) AKTIVIERT.")
                : utf8("StageRec Audio-Bridge DEAKTIVIERT.");
            repaint();
        }
        else if (choice == 101)
        {
            promptExportBackup(false);
        }
        else if (choice == 102)
        {
            promptExportBackup(true);
        }
        else if (choice == 103 && !liveLockActive)
        {
            promptImportBackup();
        }
        else if (choice == 106 && !liveLockActive)
        {
            promptImportBandHelperSetlists();
        }
        else if (choice == 104)
        {
            const auto root = libraryManager.getRootFolder();
            if (root.isDirectory())
            {
                const auto f = AppConfig::getPortableLibraryFile(root);
                if (!f.existsAsFile())
                    appConfig.savePortableLibrary(root);
                f.revealToUser();
            }
            else
            {
                footerStatusText = utf8("Kein Songs-Hauptordner gewählt.");
                repaint();
            }
        }
        else if (choice == 105)
        {
            appConfig.getConfigFile().revealToUser();
        }
        else if (choice >= 200 && choice <= 203)
        {
            applyUiTheme(static_cast<StageTheme>(choice - 200), true);
        }
        else if (choice >= 300 && choice <= 305)
        {
            static constexpr std::array<float, 6> kScaleVals {{ 0.75f, 0.85f, 0.90f, 1.00f, 1.10f, 1.25f }};
            applyUiScale(kScaleVals[static_cast<size_t>(choice - 300)], true);
        }
        else if (choice == 13)
        {
            juce::File searchDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
            juce::File manual;
            for (int depth = 0; depth <= 4; ++depth)
            {
                const juce::File candidate = searchDir.getChildFile("docs").getChildFile("StagePlayerPro_Handbuch.html");
                if (candidate.existsAsFile())
                {
                    manual = candidate;
                    break;
                }
                const juce::File parent = searchDir.getParentDirectory();
                if (parent == searchDir)
                    break;
                searchDir = parent;
            }
            if (manual.existsAsFile())
            {
                manual.startAsProcess();
            }
            else
            {
                juce::AlertWindow::showMessageBoxAsync(
                    juce::MessageBoxIconType::WarningIcon,
                    utf8("Handbuch nicht gefunden"),
                    utf8("Die Datei docs\\StagePlayerPro_Handbuch.html wurde im Programmordner nicht gefunden."));
            }
        }
        else if (choice == 12)
        {
            const juce::String ver = juce::JUCEApplication::getInstance() != nullptr
                ? juce::JUCEApplication::getInstance()->getApplicationVersion()
                : juce::String(JUCE_APPLICATION_VERSION_STRING);
            const juce::String aboutText = utf8("StagePlayer Pro  v") + ver + "\n"
                + utf8("Hersteller: StageAudio\n")
                + utf8("Build-Datum: ") + juce::String(__DATE__) + "\n\n"
                + utf8("Funktionen:\n")
                + utf8("• Multi-Track Audio & MIDI Playback (ASIO / WASAPI)\n")
                + utf8("• StageLight DMX-Bridge & Licht-Timeline\n")
                + utf8("• Behringer WING Rack Direct OSC (Delay-Tempo, FX & Ansage-Boost)\n")
                + utf8("• Redundanz-Sync, Show-Check & Web-Remote");
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::InfoIcon,
                utf8("Über StagePlayer Pro"),
                aboutText);
        }
    });
}

void MainComponent::promptExportBackup(bool includeHardwareSetup)
{
    saveConfiguration();

    const juce::String stamp = juce::Time::getCurrentTime().formatted("%Y-%m-%d_%H%M");
    const juce::String defaultName = (includeHardwareSetup ? "StagePlayer_Komplett_" : "StagePlayer_Show_")
                                   + stamp + ".json";
    juce::File startDir = libraryManager.getRootFolder().isDirectory()
        ? libraryManager.getRootFolder()
        : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);

    activeFolderChooser = std::make_unique<juce::FileChooser>(
        includeHardwareSetup ? utf8("Komplett-Backup speichern") : utf8("Show-Daten exportieren"),
        startDir.getChildFile(defaultName),
        "*.json");

    constexpr int flags = juce::FileBrowserComponent::saveMode
                        | juce::FileBrowserComponent::canSelectFiles
                        | juce::FileBrowserComponent::warnAboutOverwriting;

    activeFolderChooser->launchAsync(flags, [this, includeHardwareSetup](const juce::FileChooser& chooser)
    {
        auto target = chooser.getResult();
        if (target == juce::File())
            return;

        if (!target.hasFileExtension(".json"))
            target = target.withFileExtension(".json");

        if (appConfig.exportBackup(target, includeHardwareSetup))
        {
            footerStatusText = utf8("Backup erfolgreich gespeichert: ") + target.getFullPathName();
        }
        else
        {
            footerStatusText = utf8("Fehler beim Exportieren des Backups nach ") + target.getFullPathName();
        }
        repaint();
    });
}

void MainComponent::promptImportBackup()
{
    juce::File startDir = libraryManager.getRootFolder().isDirectory()
        ? libraryManager.getRootFolder()
        : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);

    activeFolderChooser = std::make_unique<juce::FileChooser>(
        utf8("StagePlayer-Backup (.json) zum Importieren auswählen"),
        startDir,
        "*.json");

    constexpr int chooserFlags = juce::FileBrowserComponent::openMode
                               | juce::FileBrowserComponent::canSelectFiles;

    activeFolderChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (!file.existsAsFile())
            return;

        const bool hasHw = AppConfig::backupContainsHardwareSetup(file);
        auto* aw = new juce::AlertWindow(
            utf8("Backup importieren?"),
            hasHw
                ? utf8("Die Datei enthält Show-Daten UND lokale Geräte-Einstellungen.\n\nBei einem Rechnerwechsel empfiehlt sich 'Nur Show-Daten', damit dein lokales Audio-Interface erhalten bleibt.")
                : utf8("Möchtest du Playlists, Song-IDs, Cues, Tempi und MIDI-Belegungen aus dieser Backup-Datei übernehmen?\nAktuelle Show-Daten werden dabei ersetzt."),
            juce::MessageBoxIconType::QuestionIcon,
            this);

        aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->addButton("Nur Show-Daten", 1);
        if (hasHw)
            aw->addButton("Komplett (inkl. Hardware)", 2);

        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, file](int res)
        {
            if (res == 1)
                finishBackupImport(file, false);
            else if (res == 2)
                finishBackupImport(file, true);
        }), true);
    });
}

void MainComponent::finishBackupImport(const juce::File& file, bool importHardwareSetup)
{
    if (!appConfig.importBackup(file, importHardwareSetup))
    {
        footerStatusText = utf8("Backup-Import fehlgeschlagen: Ungültige JSON-Datei.");
        repaint();
        return;
    }

    if (importHardwareSetup)
    {
        if (appConfig.data.audioDeviceStateXml.isNotEmpty())
        {
            if (auto xml = juce::XmlDocument::parse(appConfig.data.audioDeviceStateXml))
                deviceManager.initialise(0, 64, xml.get(), true);
        }

        for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
        {
            engine.setAudioTrackOutputChannel(i, appConfig.data.audioOutputChannels[i]);
            engine.setAudioTrackGainDb(i, appConfig.data.audioGainDb[i]);
            engine.setAudioTrackMuted(i, appConfig.data.audioMuted[i]);
        }
        for (size_t m = 0; m < kMaxMidiTrackSlots; ++m)
        {
            engine.getMidiDispatcher().setTrackChannelOverride(m, appConfig.data.midiChannelOverrides[m]);
            engine.getMidiDispatcher().setTrackOutputPort(m, appConfig.data.midiOutputPortIds[m]);
        }
        updateAudioDeviceBadgeText();
    }

    applyLoadedShowDataToUiAndEngine();
    saveConfiguration();

    footerStatusText = utf8("Backup importiert (")
                     + (importHardwareSetup ? utf8("Komplett inkl. Hardware") : utf8("Show-Daten"))
                     + "): " + file.getFileName();
    repaint();
}

void MainComponent::promptImportBandHelperSetlists()
{
    juce::File startDir = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");
    if (!startDir.isDirectory())
        startDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);

    activeFolderChooser = std::make_unique<juce::FileChooser>(
        utf8("BandHelper-Exportdatei (.json) zum Setlisten-Import auswählen"),
        startDir,
        "*.json");

    constexpr int chooserFlags = juce::FileBrowserComponent::openMode
                               | juce::FileBrowserComponent::canSelectFiles;

    activeFolderChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (!file.existsAsFile())
            return;

        auto parsed = BandHelperImporter::parseFromFile(file, libraryManager);
        if (!parsed.ok)
        {
            footerStatusText = utf8("BandHelper-Import fehlgeschlagen: ") + parsed.errorMessage;
            repaint();
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::WarningIcon,
                utf8("BandHelper-Import fehlgeschlagen"),
                parsed.errorMessage);
            return;
        }

        BandHelperImportDialog::show(this, libraryManager, std::move(parsed), [this](const juce::String& summary)
        {
            libraryPanel.refreshList();
            updateFocusedPlaylistPosition();
            libraryPanel.setActiveLoadedState(currentLoadedFolderKey, currentLoadedPlaylistUid);
            triggerNextSongPreload();
            runSilentShowCheck();
            saveConfiguration();
            footerStatusText = summary;
            repaint();
        });
    });
}

void MainComponent::setupWebServerCallbacks()
{
    WebServerCallbacks cb;
    cb.onStart = [this]()
    {
        engine.startPlayback("Web-Remote");
        publishWebFullState();
    };
    cb.onStop = [this]()
    {
        engine.stopPlayback("Web-Remote");
        publishWebFullState();
    };
    cb.onStartFromClient = [this](const juce::String& client)
    {
        engine.startPlayback(client.isNotEmpty() ? client : juce::String("Web-Remote"));
        publishWebFullState();
    };
    cb.onStopFromClient = [this](const juce::String& client)
    {
        engine.stopPlayback(client.isNotEmpty() ? client : juce::String("Web-Remote"));
        publishWebFullState();
    };
    cb.onPanic = [this]()
    {
        engine.getMidiDispatcher().triggerManualPanic();
    };
    cb.onToggleMicBoost = [this]()
    {
        handleManualToggleMicBoost();
    };
    cb.onResetMicBoostState = [this]()
    {
        pendingMicBoostActivateAtMs = 0;
        wingOscClient.resetMicBoostStateWithoutMovingFaders();
        updateMicBoostButtonAppearance();
        publishWebFullState();
        webServer.sendNoticeToClients(utf8("Ansage-Boost Status zurückgesetzt (Fader unverändert)"));
        repaint();
    };
    cb.onStepSong = [this](int delta)
    {
        libraryPanel.stepSelectionBy(delta);
    };
    cb.onSelectLibrarySong = [this](const juce::String& folderName)
    {
        if (const auto* item = libraryManager.findByFolderName(folderName))
            requestLoadSongFolder(item->folder, item->libraryNumber, true, {});
    };
    cb.onSelectPlaylistSong = [this](const juce::String& folderName, const juce::String& entryUid, int ordinal)
    {
        if (const auto* item = libraryManager.findByFolderName(folderName))
            requestLoadSongFolder(item->folder, ordinal > 0 ? ordinal : item->libraryNumber, true, entryUid);
    };
    cb.onSelectActivePlaylist = [this](int playlistIndex)
    {
        if (playlistIndex >= 0 && static_cast<size_t>(playlistIndex) < libraryManager.getPlaylists().size())
        {
            libraryManager.setActivePlaylistIndex(playlistIndex);
            libraryManager.setPlaylistViewActive(true);
            libraryPanel.refreshList();
            updateFocusedPlaylistPosition();
            libraryPanel.setActiveLoadedState(currentLoadedFolderKey, currentLoadedPlaylistUid);
            triggerNextSongPreload();
            saveConfiguration();
        }
    };
    cb.onJumpRound = [this](int roundIndex)
    {
        const bool wasPlaying = engine.isPlaying();
        libraryPanel.jumpToRoundIndex(roundIndex, !wasPlaying);

        const auto rounds = libraryManager.getRoundsInActivePlaylist();
        if (roundIndex >= 0 && static_cast<size_t>(roundIndex) < rounds.size())
        {
            const auto& rd = rounds[static_cast<size_t>(roundIndex)];
            const auto rows = libraryManager.getResolvedActivePlaylistRows();
            int roundPos = -1;
            int firstSongPos = -1;
            for (size_t i = 0; i < rows.size(); ++i)
            {
                if (rows[i].entryUid == rd.roundEntryUid)
                    roundPos = static_cast<int>(i);
                else if (roundPos >= 0 && !rows[i].isRoundMarker)
                {
                    firstSongPos = static_cast<int>(i);
                    break;
                }
            }
            if (wasPlaying || firstSongPos < 0)
            {
                if (firstSongPos >= 0)
                    lastFocusedPlaylistRowIndex = firstSongPos;
                else if (roundPos >= 0)
                    lastFocusedPlaylistRowIndex = roundPos;
                publishWebFullState();
            }
        }
    };
    cb.onSetMute = [this](int trackIndex, bool muted)
    {
        if (trackIndex >= 0 && static_cast<size_t>(trackIndex) < mixerPanel.getAudioDefinitions().size())
        {
            engine.setAudioTrackMuted(static_cast<size_t>(trackIndex), muted);
            mixerPanel.rebuildAudioOutputChoices();
            saveConfiguration();
        }
    };
    cb.onSetSolo = [this](int trackIndex, bool solo)
    {
        if (trackIndex >= 0 && static_cast<size_t>(trackIndex) < mixerPanel.getAudioDefinitions().size())
        {
            engine.setAudioTrackSoloed(static_cast<size_t>(trackIndex), solo);
            mixerPanel.rebuildAudioOutputChoices();
            publishWebFullState();
        }
    };
    cb.onSetGainDb = [this](int trackIndex, float gainDb)
    {
        if (liveLockActive)
            return;
        if (trackIndex >= 0 && static_cast<size_t>(trackIndex) < mixerPanel.getAudioDefinitions().size())
        {
            engine.setAudioTrackGainDb(static_cast<size_t>(trackIndex), juce::jlimit(-60.0f, 6.0f, gainDb));
            mixerPanel.rebuildAudioOutputChoices();
            saveConfiguration();
        }
    };
    cb.onSetSongTrimDb = [this](const juce::String& trackId, float trimDb, bool commitSave)
    {
        if (currentLoadedFolderKey.isEmpty() || trackId.isEmpty())
            return;

        const float clamped = juce::jlimit(StageEngine::kMinSongTrimDb, StageEngine::kMaxSongTrimDb, trimDb);
        const float normalized = (std::abs(clamped) < 0.05f) ? 0.0f : clamped;

        auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
        s.setTrackGainTrimDb(trackId, normalized);
        libraryManager.setSettingsForSong(currentLoadedFolderKey, s);
        applySongTrackTrimsToEngine(s);
        transportHeader.syncFromSongSettings(s);
        broadcastMasterSyncState("trim", false);
        if (commitSave)
            saveConfiguration();
    };
    cb.onResetAllSongTrims = [this]()
    {
        if (currentLoadedFolderKey.isEmpty())
            return;

        auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
        s.clearAllTrackGainTrims();
        libraryManager.setSettingsForSong(currentLoadedFolderKey, s);
        applySongTrackTrimsToEngine(s);
        transportHeader.syncFromSongSettings(s);
        broadcastMasterSyncState("trim", false);
        saveConfiguration();
    };

    webServer.setCallbacks(std::move(cb));
}

bool MainComponent::restartWebServer(bool enabled, int port)
{
    appConfig.data.webServerEnabled = enabled;
    appConfig.data.webServerPort = juce::jlimit(1024, 65535, port);

    bool ok = true;
    if (enabled)
    {
        ok = webServer.start(appConfig.data.webServerPort);
        if (ok)
            publishWebFullState();
    }
    else
    {
        webServer.stop();
    }

    updateWebRemoteButtonLabel();
    saveConfiguration();
    return ok;
}

void MainComponent::updateWebRemoteButtonLabel()
{
    const bool run = webServer.isRunning();
    const int clients = webServer.getConnectedClientCount();
    const auto ips = StageWebServer::getLocalIpv4Addresses();
    const juce::String ip = ips.isEmpty() ? "127.0.0.1" : ips[0];

    if (run)
    {
        juce::String lbl = (clients > 0)
            ? ("Web (" + juce::String(clients) + "): :" + juce::String(webServer.getPort()))
            : ("Web: " + ip + ":" + juce::String(webServer.getPort()));
        webRemoteBtn.setButtonText(lbl);
        webRemoteBtn.setColour(juce::TextButton::buttonColourId,
                               clients > 0 ? StageColours::startGreen.darker(0.30f) : StageColours::accentCyan.darker(0.40f));
        webRemoteBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    }
    else
    {
        webRemoteBtn.setButtonText("Web-Remote: AUS");
        webRemoteBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgPanel);
        webRemoteBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    }
}

void MainComponent::runSilentShowCheck()
{
    const auto summary = ShowIntegrityChecker::runCheck(libraryManager,
                                                        mixerPanel.getAudioDefinitions(),
                                                        mixerPanel.getMidiDefinitions());
    lastShowCheckSeverity = summary.overallSeverity;
    lastShowCheckIssuesCount = summary.errorCount + summary.warningCount;
    lastShowCheckSongsCount = summary.totalSongsChecked;
    updateShowCheckButtonAppearance();
}

void MainComponent::updateShowCheckButtonAppearance()
{
    juce::String lbl = "Show-Check: OK";
    juce::Colour bg = StageColours::startGreen.darker(0.35f);
    juce::Colour fg = juce::Colours::white;

    if (lastShowCheckSongsCount == 0 && lastShowCheckSeverity != CheckSeverity::Error)
    {
        lbl = "Show-Check";
        bg = StageColours::bgPanel;
        fg = StageColours::textPrimary;
    }
    else if (lastShowCheckSeverity == CheckSeverity::Error)
    {
        lbl = "Show-Check: Fehler";
        bg = StageColours::stopRed.darker(0.18f);
    }
    else if (lastShowCheckSeverity == CheckSeverity::Warning)
    {
        lbl = "Show-Check: Warn.";
        bg = StageColours::warningAmber.darker(0.32f);
    }

    showCheckBtn.setButtonText(lbl);
    showCheckBtn.setColour(juce::TextButton::buttonColourId, bg);
    showCheckBtn.setColour(juce::TextButton::textColourOffId, fg);
}

void MainComponent::openShowCheckDialog(int initialTabIndex)
{
    ShowCheckDialog::show(this,
                          libraryManager,
                          engine,
                          midiRemote,
                          mixerPanel.getAudioDefinitions(),
                          mixerPanel.getMidiDefinitions(),
                          initialTabIndex,
                          [this]()
                          {
                              libraryPanel.refreshList();
                              runSilentShowCheck();
                              saveConfiguration();
                              repaint();
                          });
}

void MainComponent::publishWebFullState()
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("type", "state");
    root->setProperty("audioActive", hasActiveAudioDevice);

    juce::String shortAudio = "Kein Audio";
    if (auto* dev = deviceManager.getCurrentAudioDevice())
        shortAudio = dev->getName();
    root->setProperty("audioSummary", shortAudio);

    const SongData* song = engine.getCurrentSong();
    const auto settings = currentLoadedFolderKey.isNotEmpty()
        ? libraryManager.getSettingsForSong(currentLoadedFolderKey)
        : SongEntrySettings {};

    root->setProperty("programNumber", engine.getCurrentProgramNumber());
    root->setProperty("songTitle", song != nullptr ? song->title : juce::String("Kein Song geladen"));
    root->setProperty("folderKey", currentLoadedFolderKey);
    root->setProperty("activePlaylistUid", currentLoadedPlaylistUid);
    root->setProperty("focusedPlaylistUid", focusedPlaylistRowUid);
    root->setProperty("focusedPlaylistRowIndex", lastFocusedPlaylistRowIndex);

    juce::String activePlName;
    if (const auto* pl = libraryManager.getActivePlaylist())
        activePlName = pl->name;
    root->setProperty("activePlaylistName", activePlName);
    root->setProperty("activePlaylistIndex", libraryManager.getActivePlaylistIndex());

    juce::Array<juce::var> allPlaylistsArr;
    const auto& allPls = libraryManager.getPlaylists();
    for (size_t i = 0; i < allPls.size(); ++i)
    {
        int songCount = 0;
        int roundCount = 0;
        for (const auto& entry : allPls[i].entries)
        {
            if (entry.isRoundMarker)
                ++roundCount;
            else if (libraryManager.findByFolderName(entry.folderName) != nullptr)
                ++songCount;
        }

        juce::DynamicObject::Ptr pObj = new juce::DynamicObject();
        pObj->setProperty("index", static_cast<int>(i));
        pObj->setProperty("name", allPls[i].name);
        pObj->setProperty("songCount", songCount);
        pObj->setProperty("roundCount", roundCount);
        allPlaylistsArr.add(juce::var(pObj.get()));
    }
    root->setProperty("playlists", allPlaylistsArr);

    root->setProperty("playing", engine.isPlaying());
    root->setProperty("liveLock", liveLockActive);
    root->setProperty("hwAlert", hardwareAlertText);

    const auto wingSt = wingOscClient.getStatus();
    root->setProperty("micBoostConfigured", isMicBoostConfigured());
    root->setProperty("micBoostAuto", wingSt.micBoostAutoEnabled);
    root->setProperty("micBoostActive", wingSt.micBoostActive);
    root->setProperty("micBoostError", wingSt.micBoostError);
    root->setProperty("micBoostDb", static_cast<double>(wingSt.micBoostDb));
    root->setProperty("micBoostChannels", wingOscClient.getMicBoostChannelsSummary());

    const auto rSnap = redundancySync.getStatusSnapshot();
    juce::String rRoleText;
    bool rAlert = false;
    if (rSnap.role == RedundancyRole::Master)
    {
        rRoleText = rSnap.masterYieldedToBackup ? "MASTER STUMM" : (rSnap.peerConnected ? "MASTER SYNC" : "MASTER");
        rAlert = rSnap.masterYieldedToBackup;
    }
    else if (rSnap.role == RedundancyRole::Backup)
    {
        if (rSnap.backupHasTakenOver)
        {
            rRoleText = "BACKUP AKTIV";
            rAlert = true;
        }
        else if (rSnap.backupFailoverAlertPending)
        {
            rRoleText = "MASTER WEG!";
            rAlert = true;
        }
        else
        {
            rRoleText = rSnap.peerConnected ? "BACKUP STANDBY" : "BACKUP WARTE";
        }
    }
    root->setProperty("redundancyRole", rRoleText);
    root->setProperty("redundancyBanner", rSnap.statusSummary);
    root->setProperty("redundancyAlert", rAlert);
    const auto effSwitchMode = settings.getEffectiveSwitchMode();
    root->setProperty("locked", effSwitchMode == PlaybackSwitchMode::BlockDuringPlayback);
    root->setProperty("switchMode", static_cast<int>(effSwitchMode));
    root->setProperty("queuedFolder", pendingQueuedSong.isValid() ? pendingQueuedSong.folderName : juce::String());
    root->setProperty("queuedUid", pendingQueuedSong.isValid() ? pendingQueuedSong.playlistEntryUid : juce::String());
    root->setProperty("queuedTitle", pendingQueuedSong.isValid() ? pendingQueuedSong.title : juce::String());
    root->setProperty("queuedPrg", pendingQueuedSong.isValid() ? pendingQueuedSong.programNumber : 0);
    root->setProperty("speed", engine.getPlaybackSpeed());
    root->setProperty("duration", engine.getTotalDurationSeconds());
    root->setProperty("pos", engine.getCurrentPositionSeconds());
    root->setProperty("hasStartCue", engine.isStartCueEnabled());
    root->setProperty("startCue", engine.getStartCueSeconds());
    root->setProperty("hasEndCue", engine.isEndCueEnabled());
    root->setProperty("endCue", engine.getEndCueSeconds());

    // Kompakte Wellenform-Peaks (bis zu 320 Balken für flüssige Canvas-Darstellung auf Tablets)
    juce::Array<juce::var> waveArr;
    if (song != nullptr && !song->waveformPeaks.empty())
    {
        const auto& src = song->waveformPeaks;
        constexpr size_t kMaxWebPeaks = 320;
        const size_t outCount = std::min(kMaxWebPeaks, src.size());
        waveArr.ensureStorageAllocated(static_cast<int>(outCount));
        for (size_t i = 0; i < outCount; ++i)
        {
            const size_t s0 = (i * src.size()) / outCount;
            const size_t s1 = std::max(s0 + 1, ((i + 1) * src.size()) / outCount);
            float peak = 0.0f;
            for (size_t k = s0; k < s1 && k < src.size(); ++k)
                peak = std::max(peak, src[k]);
            waveArr.add(std::round(peak * 1000.0f) / 1000.0f);
        }
    }
    root->setProperty("waveform", waveArr);

    // Audio-Spuren (Monitoring & Song-Mix)
    juce::Array<juce::var> tracksArr;
    const auto& audioDefs = mixerPanel.getAudioDefinitions();
    for (size_t i = 0; i < audioDefs.size(); ++i)
    {
        const bool isLoaded = (song != nullptr && i < song->numAudioTracks && song->audioTracks[i].loaded);
        juce::DynamicObject::Ptr tObj = new juce::DynamicObject();
        tObj->setProperty("id", audioDefs[i].id);
        tObj->setProperty("name", audioDefs[i].displayName);
        tObj->setProperty("stereo", audioDefs[i].isStereo);
        tObj->setProperty("loaded", isLoaded);
        tObj->setProperty("muted", engine.isAudioTrackMuted(i));
        tObj->setProperty("solo", engine.isAudioTrackSoloed(i));
        tObj->setProperty("gainDb", std::round(engine.getAudioTrackGainDb(i) * 10.0f) / 10.0f);
        tObj->setProperty("trimDb", std::round(settings.getTrackGainTrimDb(audioDefs[i].id) * 10.0f) / 10.0f);
        tracksArr.add(juce::var(tObj.get()));
    }
    root->setProperty("tracks", tracksArr);

    // MIDI-Spuren (Monitoring)
    juce::Array<juce::var> midiTracksArr;
    const auto& midiDefs = mixerPanel.getMidiDefinitions();
    for (size_t m = 0; m < midiDefs.size(); ++m)
    {
        const bool isLoaded = (song != nullptr && m < song->numMidiTracks && song->midiTracks[m].loaded);
        juce::DynamicObject::Ptr mObj = new juce::DynamicObject();
        mObj->setProperty("name", midiDefs[m].displayName);
        mObj->setProperty("loaded", isLoaded);
        midiTracksArr.add(juce::var(mObj.get()));
    }
    root->setProperty("midiTracks", midiTracksArr);

    // Bibliothek
    juce::Array<juce::var> libArr;
    for (const auto& item : libraryManager.getLibraryItems())
    {
        juce::DynamicObject::Ptr lObj = new juce::DynamicObject();
        lObj->setProperty("id", item.libraryNumber);
        lObj->setProperty("folder", item.folderName);
        lObj->setProperty("title", item.title);
        libArr.add(juce::var(lObj.get()));
    }
    root->setProperty("library", libArr);

    // Aktive Playlist (inkl. Runden-Bannern & eindeutigen Entry-UIDs)
    juce::Array<juce::var> plRowsArr;
    for (const auto& row : libraryManager.getResolvedActivePlaylistRows())
    {
        juce::DynamicObject::Ptr rObj = new juce::DynamicObject();
        rObj->setProperty("uid", row.entryUid);
        rObj->setProperty("isRound", row.isRoundMarker);
        rObj->setProperty("roundTitle", row.roundTitle);
        rObj->setProperty("ordinal", row.songOrdinal);
        rObj->setProperty("folder", row.songItem.folderName);
        rObj->setProperty("title", row.songItem.title);
        plRowsArr.add(juce::var(rObj.get()));
    }
    root->setProperty("playlistRows", plRowsArr);

    // Runden-Schnellsprung-Buttons
    juce::Array<juce::var> roundsArr;
    for (const auto& rd : libraryManager.getRoundsInActivePlaylist())
    {
        juce::DynamicObject::Ptr rdObj = new juce::DynamicObject();
        rdObj->setProperty("uid", rd.roundEntryUid);
        rdObj->setProperty("title", rd.roundTitle);
        roundsArr.add(juce::var(rdObj.get()));
    }
    root->setProperty("rounds", roundsArr);

    webServer.publishFullStateJson(juce::JSON::toString(juce::var(root.get()), true));
}

void MainComponent::applyRuntimeHardeningSettings()
{
    RuntimeHardening::setLivePowerAndPriority(appConfig.data.preventSystemSleepEnabled,
                                              appConfig.data.highPriorityAudioEnabled);
    engine.setOutputSoftLimiterEnabled(appConfig.data.outputSoftLimiterEnabled);
    ShowBlackboxLog::instance().log(
        BlackboxLevel::Info,
        "SYSTEM",
        juce::String("Härtung: Standby-Schutz=") + (appConfig.data.preventSystemSleepEnabled ? "EIN" : "AUS")
            + ", Prio=" + (appConfig.data.highPriorityAudioEnabled ? "HOCH" : "NORMAL")
            + ", Soft-Limiter=" + (appConfig.data.outputSoftLimiterEnabled ? "EIN" : "AUS"));
}

void MainComponent::updateLiveLockButtonAppearance()
{
    if (liveLockActive)
    {
        liveLockBtn.setButtonText(utf8("Live-Lock: EIN"));
        liveLockBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.10f));
        liveLockBtn.setColour(juce::TextButton::textColourOffId, StageColours::bgMain);
    }
    else
    {
        liveLockBtn.setButtonText("Live-Lock");
        liveLockBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgPanel);
        liveLockBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    }
}

void MainComponent::setLiveLockEnabled(bool locked)
{
    if (liveLockActive == locked)
        return;

    liveLockActive = locked;
    if (!locked)
        midiRemote.resetStartArmState();
    libraryPanel.setLiveLockEnabled(locked);
    transportHeader.setLiveLockEnabled(locked);
    timelineComponent.setLiveLockEnabled(locked);
    mixerPanel.setLiveLockEnabled(locked);
    profileBtn.setEnabled(!locked);
    updateProfileButtonAppearance();
    updateLiveLockButtonAppearance();

    ShowBlackboxLog::instance().log(BlackboxLevel::Info,
                                    "LIVE-LOCK",
                                    locked ? utf8("Live-Lock AKTIVIERT (Setup, Routing, Lautstärke, Cues, Timeline, Playlist & 2x-Start/Stopp-Schutz).")
                                           : utf8("Live-Lock DEAKTIVIERT."));
    if (locked)
    {
        footerStatusText = appConfig.data.liveLockSpacebarTransportEnabled
            ? utf8("LIVE-LOCK AKTIV: Setup, Routing, Mixer, Timeline & Playlist gesperrt • START-Button & STOPP/Leertaste-Stopp nur per 2x-Bestätigung (5s).")
            : utf8("LIVE-LOCK AKTIV: Setup, Routing, Mixer, Timeline, Playlist & Leertaste gesperrt • START/STOPP-Buttons nur per 2x-Bestätigung (5s).");
    }
    else
    {
        footerStatusText = utf8("Live-Lock aufgehoben – volle Bearbeitung wieder möglich.");
    }
    publishWebFullState();
    repaint();
}

void MainComponent::handleLiveLockButtonClick()
{
    if (!liveLockActive)
    {
        setLiveLockEnabled(true);
        return;
    }

    if (juce::ModifierKeys::getCurrentModifiers().isShiftDown())
    {
        setLiveLockEnabled(false);
        return;
    }

    auto* aw = new juce::AlertWindow(
        utf8("Live-Lock aufheben?"),
        utf8("Der Live-Lock schützt während des Gigs vor versehentlichen Setup-, Routing-, Lautstärke-, Cue- oder Playlist-Änderungen sowie vor versehentlichem Starten/Stoppen.\n\nWirklich entsperren?"),
        juce::MessageBoxIconType::QuestionIcon,
        this);
    aw->addButton("Gesperrt lassen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton("Entsperren", 1);
    aw->enterModalState(true, juce::ModalCallbackFunction::create([this](int res)
    {
        if (res == 1)
            setLiveLockEnabled(false);
    }), true);
}

void MainComponent::requestApplicationQuit(std::function<void()> onConfirmedQuit)
{
    const bool playing = engine.isPlaying();
    if (!playing && !liveLockActive && !appConfig.data.confirmBeforeExitEnabled)
    {
        if (onConfirmedQuit)
            onConfirmedQuit();
        return;
    }

    if (quitConfirmDialogOpen)
        return;

    quitConfirmDialogOpen = true;
    juce::String title = utf8("StagePlayer beenden?");
    juce::String msg = utf8("Möchtest du StagePlayer wirklich schließen?");
    juce::MessageBoxIconType icon = juce::MessageBoxIconType::QuestionIcon;

    if (playing)
    {
        title = utf8("ACHTUNG: Wiedergabe läuft!");
        msg = utf8("Ein Song wird gerade abgespielt!\n\nWenn du StagePlayer jetzt schließt, brechen Audio- und MIDI-Ausgabe sofort ab.\nTrotzdem beenden?");
        icon = juce::MessageBoxIconType::WarningIcon;
    }
    else if (liveLockActive)
    {
        title = utf8("Live-Lock ist aktiv – Beenden?");
        msg = utf8("Der Live-Lock (Bühnenschutz) ist aktiviert.\n\nMöchtest du StagePlayer trotzdem beenden?");
        icon = juce::MessageBoxIconType::WarningIcon;
    }

    auto* aw = new juce::AlertWindow(title, msg, icon, this);
    aw->addButton("Abbrechen (Weiterlaufen)", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton(playing ? utf8("STOPPEN & Beenden") : utf8("Beenden"), 1);
    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, cb = std::move(onConfirmedQuit)](int res)
    {
        quitConfirmDialogOpen = false;
        if (res == 1)
        {
            engine.stopPlayback("App (Programm beenden)");
            if (cb)
                cb();
        }
    }), true);
}

void MainComponent::runHardwareWatchdog(bool forceAudioScan)
{
    juce::StringArray alerts;
    juce::StringArray recoveredEvents;

    // 1. Audio-Interface prüfen (NIEMALS eingreifen, wenn das Gerät gesund läuft!)
    auto* curAudioDev = deviceManager.getCurrentAudioDevice();
    const double cbAgeMs = engine.getMillisecondsSinceLastAudioCallback();
    const bool audioHealthy = (curAudioDev != nullptr && curAudioDev->isOpen() && curAudioDev->isPlaying() && cbAgeMs <= 2500.0);

    if (!audioHealthy || (forceAudioScan && !engine.isPlaying()))
    {
        if (!audioHealthy)
        {
            if (auto* devType = deviceManager.getCurrentDeviceTypeObject())
                devType->scanForDevices();

            std::unique_ptr<juce::XmlElement> xml;
            if (lastKnownGoodAudioStateXml.isNotEmpty())
                xml = juce::XmlDocument::parse(lastKnownGoodAudioStateXml);
            else if (appConfig.data.audioDeviceStateXml.isNotEmpty())
                xml = juce::XmlDocument::parse(appConfig.data.audioDeviceStateXml);

            const juce::String reconnErr = deviceManager.initialise(0, 64, xml.get(), true);
            curAudioDev = deviceManager.getCurrentAudioDevice();
            if (curAudioDev != nullptr && curAudioDev->isOpen() && curAudioDev->isPlaying() && reconnErr.isEmpty())
            {
                updateAudioDeviceBadgeText();
                baselineDriverXruns = std::max(0, curAudioDev->getXRunCount());
                recoveredEvents.add("Audio-Interface wiederverbunden (" + curAudioDev->getName() + ")");
                ShowBlackboxLog::instance().log(BlackboxLevel::Info, "WATCHDOG", "Audio-Interface wiederhergestellt: " + curAudioDev->getName());
            }
            else
            {
                updateAudioDeviceBadgeText();
                alerts.add("Audio-Interface getrennt");
                broadcastMasterSyncState("takeover", true, true);
            }
        }
    }

    // 2. MIDI-In Watchdog
    const auto midiInRep = midiRemote.checkAndReconnectInputs();
    for (const auto& disc : midiInRep.disconnectedPortNames)
        ShowBlackboxLog::instance().log(BlackboxLevel::Warning, "WATCHDOG", "MIDI-In getrennt: " + disc);
    for (const auto& rec : midiInRep.reconnectedPortNames)
    {
        recoveredEvents.add("MIDI-In " + rec);
        ShowBlackboxLog::instance().log(BlackboxLevel::Info, "WATCHDOG", "MIDI-In wiederverbunden: " + rec);
    }
    if (midiInRep.anyConfiguredPortMissing)
        alerts.add("MIDI-In fehlt: " + midiInRep.missingPortLabels.joinIntoString(", "));

    // 3. MIDI-Out Watchdog
    const auto midiOutRep = engine.getMidiDispatcher().checkAndReconnectOutputs();
    for (const auto& disc : midiOutRep.disconnectedPortNames)
        ShowBlackboxLog::instance().log(BlackboxLevel::Warning, "WATCHDOG", "MIDI-Out getrennt: " + disc);
    for (const auto& rec : midiOutRep.reconnectedPortNames)
    {
        recoveredEvents.add("MIDI-Out " + rec);
        ShowBlackboxLog::instance().log(BlackboxLevel::Info, "WATCHDOG", "MIDI-Out wiederverbunden: " + rec);
    }
    if (midiOutRep.anyConfiguredPortMissing)
        alerts.add("MIDI-Out fehlt: " + midiOutRep.missingPortLabels.joinIntoString(", "));

    if (!recoveredEvents.isEmpty())
        mixerPanel.rebuildMidiOutputChoices();

    const juce::String nextAlert = alerts.joinIntoString("  |  ");
    const bool alertChanged = (nextAlert != hardwareAlertText);
    hardwareAlertText = nextAlert;

    if (nextAlert.isNotEmpty())
        lastWatchdogStatusText = nextAlert;
    else if (!recoveredEvents.isEmpty())
        lastWatchdogStatusText = "Wiederverbunden: " + recoveredEvents.joinIntoString(", ");
    else
        lastWatchdogStatusText = "Alle Geräte OK";

    if (alertChanged)
    {
        if (hardwareAlertText.isNotEmpty())
        {
            ShowBlackboxLog::instance().log(BlackboxLevel::Error, "WATCHDOG", "Hardware-Ausfall: " + hardwareAlertText);
            webServer.sendNoticeToClients("HARDWARE-ALARM: " + hardwareAlertText);
        }
        else
        {
            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "WATCHDOG", "Alle Audio-/MIDI-Geräte wieder online.");
            webServer.sendNoticeToClients(utf8("Hardware wieder verbunden: Alle Geräte OK"));
        }

        updateHardwareAlertBannerLayout();
        publishWebFullState();
        repaint();
    }
    else if (!recoveredEvents.isEmpty())
    {
        webServer.sendNoticeToClients("Wiederverbunden: " + recoveredEvents.joinIntoString(", "));
        repaint();
    }
}

void MainComponent::updateHardwareAlertBannerLayout()
{
    const bool showAlert = hardwareAlertText.isNotEmpty();
    if (hwRetryBtn.isVisible() != showAlert)
    {
        hwRetryBtn.setVisible(showAlert);
        resized();
    }
}

void MainComponent::openDiagnosticsLogDialog()
{
    DiagnosticsLogContent::HardwareStatusProvider provider;
    provider.getHardwareAlertText = [this]() { return hardwareAlertText; };
    provider.getLastWatchdogStatus = [this]() { return lastWatchdogStatusText; };
    provider.getLatestAudioDiag = [this]() { return cachedAudioDiag; };
    provider.getTotalXruns = [this]() { return cachedTotalXruns; };
    provider.triggerWatchdogCheckNow = [this]() { runHardwareWatchdog(true); };
    provider.applyRuntimeSettings = [this]()
    {
        applyRuntimeHardeningSettings();
        saveConfiguration();
        repaint();
    };
    provider.resetAudioDiagCounters = [this]()
    {
        engine.resetAudioDiagnosticsCounters();
        if (auto* dev = deviceManager.getCurrentAudioDevice())
            baselineDriverXruns = std::max(0, dev->getXRunCount());
        cachedTotalXruns = 0;
        cachedAudioDiag = engine.consumeAudioDiagnostics();
        repaint();
    };

    DiagnosticsLogDialog::show(this,
                               appConfig.data,
                               engine,
                               deviceManager,
                               midiRemote,
                               std::move(provider));
}

void MainComponent::syncOutputSuppressionFromRedundancy()
{
    const bool supAudio = redundancySync.shouldSuppressAudioOutput();
    const bool supMidi = redundancySync.shouldSuppressMidiOutput();
    engine.setGlobalOutputSuppressed(supAudio);
    engine.getMidiDispatcher().setOutputSuppressed(supMidi);
}

void MainComponent::applyRedundancyAndPreloadSettings()
{
    redundancySync.applyConfig(appConfig.data.redundancy);
    engine.configureLifeSignOutput(appConfig.data.lifeSignEnabled,
                                   appConfig.data.lifeSignOutputChannel,
                                   appConfig.data.lifeSignLevelDb,
                                   1000.0f);
    songLoader.setCacheBudgetMegabytes(appConfig.data.ramCacheBudgetMb);
    syncOutputSuppressionFromRedundancy();
    lastRedundancyStatus = redundancySync.getStatusSnapshot();
    updateRedundancyBannerUi();
    triggerSmartRamPreload();
}

bool MainComponent::isMasterAudioHardDisconnected() const
{
    auto* curAudioDev = deviceManager.getCurrentAudioDevice();
    return !hasActiveAudioDevice
        || curAudioDev == nullptr
        || !curAudioDev->isOpen()
        || !curAudioDev->isPlaying()
        || !engine.isAudioDeviceRunning()
        || hardwareAlertText.indexOf("Audio-Interface") >= 0;
}

bool MainComponent::isMasterAudioInterfaceHealthy() const
{
    if (isMasterAudioHardDisconnected())
        return false;

    const double cbAgeMs = engine.getMillisecondsSinceLastAudioCallback();
    if (cbAgeMs > 800.0 && consecutiveAudioCbStallTicks >= 3)
        return false;

    return true;
}

juce::String MainComponent::describeMasterAudioHealth() const
{
    auto* curAudioDev = deviceManager.getCurrentAudioDevice();
    const bool devPresent = (curAudioDev != nullptr);
    const bool devOpen = devPresent && curAudioDev->isOpen();
    const bool devPlay = devPresent && curAudioDev->isPlaying();
    const double cbAgeMs = engine.getMillisecondsSinceLastAudioCallback();

    juce::String txt;
    txt << "hasDev=" << (hasActiveAudioDevice ? 1 : 0)
        << ", open=" << (devOpen ? 1 : 0)
        << ", playing=" << (devPlay ? 1 : 0)
        << ", engRun=" << (engine.isAudioDeviceRunning() ? 1 : 0)
        << ", cbAge=" << juce::String(cbAgeMs, 0) << "ms"
        << ", stallTicks=" << juce::String(consecutiveAudioCbStallTicks);
    if (hardwareAlertText.isNotEmpty())
        txt << ", hwAlert=" << hardwareAlertText;
    return txt;
}

MasterSyncPayload MainComponent::buildMasterSyncPayload(const juce::String& eventKind, bool forceTakeover) const
{
    MasterSyncPayload payload;
    payload.eventKind = eventKind;
    payload.playing = engine.isPlaying();
    payload.folderName = currentLoadedFolderKey;
    payload.programNumber = engine.getCurrentProgramNumber();
    payload.positionSeconds = engine.getCurrentPositionSeconds();
    payload.playbackSpeed = engine.getPlaybackSpeed();
    payload.hasStartCue = engine.isStartCueEnabled();
    payload.startCueSeconds = engine.getStartCueSeconds();
    payload.hasEndCue = engine.isEndCueEnabled();
    payload.endCueSeconds = engine.getEndCueSeconds();
    payload.masterAudioHealthy = isMasterAudioInterfaceHealthy() && !forceTakeover;
    payload.takeoverRequested = forceTakeover;

    if (currentLoadedFolderKey.isNotEmpty())
        payload.trackGainTrimDb = libraryManager.getSettingsForSong(currentLoadedFolderKey).trackGainTrimDb;

    return payload;
}

BackupSyncPayload MainComponent::buildBackupSyncPayload(bool handbackToMaster, bool manualTakeover) const
{
    BackupSyncPayload payload;
    payload.valid = true;
    payload.handbackToMaster = handbackToMaster;
    payload.manualTakeover = manualTakeover;
    payload.folderName = currentLoadedFolderKey;
    payload.programNumber = engine.getCurrentProgramNumber();
    payload.playing = engine.isPlaying();
    payload.positionSeconds = engine.getCurrentPositionSeconds();
    payload.playbackSpeed = engine.getPlaybackSpeed();
    payload.hasStartCue = engine.isStartCueEnabled();
    payload.startCueSeconds = engine.getStartCueSeconds();
    payload.hasEndCue = engine.isEndCueEnabled();
    payload.endCueSeconds = engine.getEndCueSeconds();

    if (currentLoadedFolderKey.isNotEmpty())
        payload.trackGainTrimDb = libraryManager.getSettingsForSong(currentLoadedFolderKey).trackGainTrimDb;

    return payload;
}

void MainComponent::broadcastMasterSyncState(const juce::String& eventKind, bool criticalRepeat, bool forceTakeover)
{
    if (suppressMasterSyncBroadcast)
        return;

    const auto st = redundancySync.getStatusSnapshot();
    if (st.role != RedundancyRole::Master)
        return;

    redundancySync.sendMasterState(buildMasterSyncPayload(eventKind, forceTakeover), criticalRepeat);
}

void MainComponent::handleIncomingMasterSyncState(const MasterSyncPayload& payload)
{
    if (payload.eventKind == "keepalive")
        return;

    if (payload.takeoverRequested || !payload.masterAudioHealthy)
        return;

    const auto st = redundancySync.getStatusSnapshot();
    if (st.role != RedundancyRole::Backup || st.backupHasTakenOver)
        return;

    const juce::ScopedValueSetter<bool> guard(suppressMasterSyncBroadcast, true);

    if (payload.folderName.isNotEmpty() && payload.folderName != currentLoadedFolderKey)
    {
        if (const auto* item = libraryManager.findByFolderName(payload.folderName))
            requestLoadSongFolder(item->folder, payload.programNumber > 0 ? payload.programNumber : item->libraryNumber, false, {});
    }

    if (currentLoadedFolderKey.isNotEmpty() && payload.folderName == currentLoadedFolderKey)
    {
        engine.setPlaybackSpeed(payload.playbackSpeed);
        engine.setStartCue(payload.hasStartCue, payload.startCueSeconds);
        engine.setEndCue(payload.hasEndCue, payload.endCueSeconds);

        auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
        s.playbackSpeed = payload.playbackSpeed;
        s.hasStartCue = payload.hasStartCue;
        s.startCueSeconds = payload.startCueSeconds;
        s.hasEndCue = payload.hasEndCue;
        s.endCueSeconds = payload.endCueSeconds;
        s.trackGainTrimDb = payload.trackGainTrimDb;
        libraryManager.setSettingsForSong(currentLoadedFolderKey, s);
        applySongTrackTrimsToEngine(s);
        transportHeader.syncFromSongSettings(s);
        timelineComponent.refreshFromEngine();
    }

    const bool localPlaying = engine.isPlaying();
    if (payload.playing && !localPlaying)
    {
        if (payload.positionSeconds > 0.05)
            engine.seekToSeconds(payload.positionSeconds);
        engine.startPlayback("Redundanz (Master-Sync)");
    }
    else if (!payload.playing && localPlaying)
    {
        engine.stopPlayback("Redundanz (Master-Sync)");
    }
    else if (payload.playing && localPlaying)
    {
        if (std::abs(engine.getCurrentPositionSeconds() - payload.positionSeconds) > 0.065)
            engine.seekToSeconds(payload.positionSeconds);
    }
}

void MainComponent::handleIncomingBackupSyncState(const BackupSyncPayload& payload)
{
    if (!payload.valid)
        return;

    const auto st = redundancySync.getStatusSnapshot();
    if (st.role != RedundancyRole::Master || !st.masterYieldedToBackup)
        return;

    const juce::ScopedValueSetter<bool> guard(suppressMasterSyncBroadcast, true);

    if (payload.folderName.isNotEmpty() && payload.folderName != currentLoadedFolderKey)
    {
        if (const auto* item = libraryManager.findByFolderName(payload.folderName))
            requestLoadSongFolder(item->folder, payload.programNumber > 0 ? payload.programNumber : item->libraryNumber, false, {});
    }

    if (currentLoadedFolderKey.isNotEmpty() && payload.folderName == currentLoadedFolderKey)
    {
        engine.setPlaybackSpeed(payload.playbackSpeed);
        engine.setStartCue(payload.hasStartCue, payload.startCueSeconds);
        engine.setEndCue(payload.hasEndCue, payload.endCueSeconds);

        auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
        s.playbackSpeed = payload.playbackSpeed;
        s.hasStartCue = payload.hasStartCue;
        s.startCueSeconds = payload.startCueSeconds;
        s.hasEndCue = payload.hasEndCue;
        s.endCueSeconds = payload.endCueSeconds;
        s.trackGainTrimDb = payload.trackGainTrimDb;
        libraryManager.setSettingsForSong(currentLoadedFolderKey, s);
        applySongTrackTrimsToEngine(s);
        transportHeader.syncFromSongSettings(s);
        timelineComponent.refreshFromEngine();
    }

    if (!isMasterAudioInterfaceHealthy())
        return;

    const bool localPlaying = engine.isPlaying();
    if (payload.playing && !localPlaying)
    {
        if (payload.positionSeconds > 0.05)
            engine.seekToSeconds(payload.positionSeconds);
        engine.startPlayback("Redundanz (Master-Sync)");
        lastObservedEnginePlaying = engine.isPlaying();
        if (lastObservedEnginePlaying)
        {
            engine.consumeLastTransportCommandSource(true);
            const auto* curSong = engine.getCurrentSong();
            const juce::String title = (curSong != nullptr) ? curSong->title : juce::String("Kein Song");
            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "TRANSPORT",
                "Wiedergabe START: \"" + title + "\" [Quelle: Redundanz (Master-Sync)]");
        }
    }
    else if (!payload.playing && localPlaying)
    {
        engine.stopPlayback("Redundanz (Master-Sync)");
        lastObservedEnginePlaying = engine.isPlaying();
        if (!lastObservedEnginePlaying)
        {
            engine.consumeLastTransportCommandSource(false);
            const auto* curSong = engine.getCurrentSong();
            const juce::String title = (curSong != nullptr) ? curSong->title : juce::String("Kein Song");
            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "TRANSPORT",
                "Wiedergabe STOPP: \"" + title + "\" [Quelle: Redundanz (Master-Sync)]");
        }
    }
    else if (payload.playing && localPlaying)
    {
        if (std::abs(engine.getCurrentPositionSeconds() - payload.positionSeconds) > 0.065)
            engine.seekToSeconds(payload.positionSeconds);
    }
}

void MainComponent::reclaimMasterFromBackup(const BackupSyncPayload* preferredBackupState)
{
    const BackupSyncPayload bState = (preferredBackupState != nullptr && preferredBackupState->valid)
        ? *preferredBackupState
        : redundancySync.getLatestPeerBackupState();

    {
        const juce::ScopedValueSetter<bool> guard(suppressMasterSyncBroadcast, true);

        if (bState.valid && isMasterAudioInterfaceHealthy())
        {
            if (bState.folderName.isNotEmpty() && bState.folderName != currentLoadedFolderKey)
            {
                if (const auto* item = libraryManager.findByFolderName(bState.folderName))
                    requestLoadSongFolder(item->folder, bState.programNumber > 0 ? bState.programNumber : item->libraryNumber, false, {});
            }

            if (bState.folderName.isNotEmpty() && bState.folderName == currentLoadedFolderKey)
            {
                engine.setPlaybackSpeed(bState.playbackSpeed);
                engine.setStartCue(bState.hasStartCue, bState.startCueSeconds);
                engine.setEndCue(bState.hasEndCue, bState.endCueSeconds);

                auto s = libraryManager.getSettingsForSong(currentLoadedFolderKey);
                s.playbackSpeed = bState.playbackSpeed;
                s.hasStartCue = bState.hasStartCue;
                s.startCueSeconds = bState.startCueSeconds;
                s.hasEndCue = bState.hasEndCue;
                s.endCueSeconds = bState.endCueSeconds;
                s.trackGainTrimDb = bState.trackGainTrimDb;
                libraryManager.setSettingsForSong(currentLoadedFolderKey, s);
                applySongTrackTrimsToEngine(s);
                transportHeader.syncFromSongSettings(s);
                timelineComponent.refreshFromEngine();

                if (bState.playing)
                {
                    const double elapsedSec = (bState.receivedAtMs > 0)
                        ? std::clamp(static_cast<double>(RedundancySyncManager::currentMonotonicMillis() - bState.receivedAtMs) / 1000.0, 0.0, 1.5)
                        : 0.0;
                    const double targetPos = std::max(0.0, bState.positionSeconds + elapsedSec * bState.playbackSpeed);

                    if (!engine.isPlaying())
                    {
                        engine.seekToSeconds(targetPos);
                        engine.startPlayback("Redundanz (Master-Sync)");
                        if (engine.isPlaying())
                        {
                            engine.consumeLastTransportCommandSource(true);
                            const auto* curSong = engine.getCurrentSong();
                            const juce::String title = (curSong != nullptr) ? curSong->title : juce::String("Kein Song");
                            ShowBlackboxLog::instance().log(BlackboxLevel::Info, "TRANSPORT",
                                "Wiedergabe START: \"" + title + "\" [Quelle: Redundanz (Master-Sync)]");
                        }
                    }
                    else if (std::abs(engine.getCurrentPositionSeconds() - targetPos) > 0.065)
                    {
                        engine.seekToSeconds(targetPos);
                    }
                    lastObservedEnginePlaying = engine.isPlaying();
                }
            }
        }
    }

    MasterSyncPayload reclaimPayload = buildMasterSyncPayload("reclaim", false);
    reclaimPayload.reclaimMaster = true;
    redundancySync.reclaimMasterControl(reclaimPayload);

    syncOutputSuppressionFromRedundancy();
    updateRedundancyBannerUi();
    publishWebFullState();
    repaint();
}

void MainComponent::triggerSmartRamPreload()
{
    if (!appConfig.data.ramPreloadEnabled)
    {
        songLoader.cancelBatchPreload();
        return;
    }

    std::vector<SongLoader::PreloadTarget> targets;
    std::vector<juce::String> seenFolders;
    auto addUnique = [&](const SongLibraryItem& item)
    {
        if (!item.folder.isDirectory())
            return;
        for (const auto& s : seenFolders)
            if (s == item.folderName)
                return;
        seenFolders.push_back(item.folderName);
        targets.push_back({ item.folder, item.libraryNumber });
    };

    if (libraryManager.isPlaylistViewActive())
    {
        const auto plSongs = libraryManager.getResolvedActivePlaylistSongsOnly();
        size_t startIdx = 0;
        for (size_t i = 0; i < plSongs.size(); ++i)
        {
            if (plSongs[i].songItem.folderName == currentLoadedFolderKey)
            {
                startIdx = i;
                break;
            }
        }
        for (size_t k = 0; k < plSongs.size(); ++k)
            addUnique(plSongs[(startIdx + k) % plSongs.size()].songItem);
    }

    const auto& libItems = libraryManager.getLibraryItems();
    size_t libStart = 0;
    for (size_t i = 0; i < libItems.size(); ++i)
    {
        if (libItems[i].folderName == currentLoadedFolderKey)
        {
            libStart = i;
            break;
        }
    }
    for (size_t k = 0; k < libItems.size(); ++k)
        addUnique(libItems[(libStart + k) % libItems.size()]);

    if (!targets.empty())
        songLoader.queueBatchPreload(targets, mixerPanel.getAudioDefinitions(), mixerPanel.getMidiDefinitions());
}

void MainComponent::updateRedundancyBannerUi()
{
    const auto st = redundancySync.getStatusSnapshot();
    const bool showBanner = (st.role != RedundancyRole::Off);

    if (!showBanner)
    {
        if (redundancyActionBtn.isVisible() || !redundancyBannerBounds.isEmpty())
        {
            redundancyActionBtn.setVisible(false);
            resized();
        }
        return;
    }

    bool showBtn = false;
    juce::String btnText;
    juce::Colour btnCol = StageColours::bgCardHover;
    if (st.role == RedundancyRole::Backup)
    {
        showBtn = true;
        if (st.backupHasTakenOver)
        {
            btnText = utf8("Zurück in Standby");
            btnCol = StageColours::bgCardHover;
        }
        else
        {
            btnText = utf8("JETZT ÜBERNEHMEN");
            btnCol = StageColours::stopRed;
        }
    }
    else if (st.role == RedundancyRole::Master && st.masterYieldedToBackup)
    {
        showBtn = true;
        btnText = utf8("Master wieder aktivieren");
        btnCol = StageColours::startGreen.darker(0.35f);
    }

    redundancyActionBtn.setButtonText(btnText);
    redundancyActionBtn.setColour(juce::TextButton::buttonColourId, btnCol);
    redundancyActionBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);

    const bool needResize = redundancyBannerBounds.isEmpty() || (redundancyActionBtn.isVisible() != showBtn);
    redundancyActionBtn.setVisible(showBtn);
    if (showBtn)
        redundancyActionBtn.toFront(false);
    if (needResize)
        resized();
}

void MainComponent::openRedundancyDialog()
{
    RedundancyContent::Actions actions;
    actions.applySettingsAndSave = [this]()
    {
        applyRedundancyAndPreloadSettings();
        saveConfiguration();
        repaint();
    };
    actions.triggerBatchPreloadNow = [this]()
    {
        triggerSmartRamPreload();
    };
    actions.clearRamCacheNow = [this]()
    {
        songLoader.clearCache();
        repaint();
    };
    actions.triggerTakeoverNow = [this]()
    {
        redundancySync.triggerManualTakeover(buildBackupSyncPayload(false, true));
        syncOutputSuppressionFromRedundancy();
        updateRedundancyBannerUi();
        publishWebFullState();
        repaint();
    };
    actions.returnToStandbyNow = [this]()
    {
        redundancySync.returnBackupToStandby(buildBackupSyncPayload(true, false));
        syncOutputSuppressionFromRedundancy();
        updateRedundancyBannerUi();
        publishWebFullState();
        repaint();
    };
    actions.reclaimMasterNow = [this]()
    {
        reclaimMasterFromBackup(nullptr);
    };

    RedundancyDialog::show(this,
                           appConfig.data,
                           engine,
                           songLoader,
                           deviceManager,
                           redundancySync,
                           mixerPanel.getAudioDefinitions(),
                           std::move(actions));
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced(12, 10);

    auto topBar = area.removeFromTop(36);
    setupBtn.setBounds(topBar.removeFromRight(106));
    topBar.removeFromRight(6);
    webRemoteBtn.setBounds(topBar.removeFromRight(174));
    topBar.removeFromRight(6);
    showCheckBtn.setBounds(topBar.removeFromRight(138));
    topBar.removeFromRight(6);
    liveLockBtn.setBounds(topBar.removeFromRight(114));
    topBar.removeFromRight(6);
    profileBtn.setBounds(topBar.removeFromRight(150));
    topBar.removeFromRight(6);
    micBoostBtn.setBounds(topBar.removeFromRight(142));

    if (appConfig.data.redundancy.role != RedundancyRole::Off)
    {
        area.removeFromTop(6);
        redundancyBannerBounds = area.removeFromTop(30);
        if (redundancyActionBtn.isVisible())
            redundancyActionBtn.setBounds(redundancyBannerBounds.reduced(6, 3).removeFromRight(180));
    }
    else
    {
        redundancyBannerBounds = {};
        redundancyActionBtn.setVisible(false);
    }

    if (hardwareAlertText.isNotEmpty())
    {
        area.removeFromTop(6);
        hwAlertBannerBounds = area.removeFromTop(32);
        hwRetryBtn.setVisible(true);
        hwRetryBtn.setBounds(hwAlertBannerBounds.reduced(6, 4).removeFromRight(116));
    }
    else
    {
        hwAlertBannerBounds = {};
        hwRetryBtn.setVisible(false);
    }

    area.removeFromTop(8);
    area.removeFromBottom(24);

    const int sidebarW = juce::jlimit(265, 345, static_cast<int>(area.getWidth() * 0.24f));
    libraryPanel.setBounds(area.removeFromLeft(sidebarW));
    area.removeFromLeft(10);

    const int minRestBelowHeader = timelineComponent.isCollapsed() ? 220 : 290;
    const int maxHeaderH = std::min(260, std::max(104, area.getHeight() - minRestBelowHeader));
    const int headerH = juce::jlimit(96, maxHeaderH, transportHeaderHeightPx);
    transportHeader.setBounds(area.removeFromTop(headerH));
    headerSplitterBounds = area.removeFromTop(10);

    if (timelineComponent.isCollapsed())
    {
        timelineComponent.setBounds(area.removeFromTop(TimelineWaveformComponent::kCollapsedHeightPx));
        timelineSplitterBounds = {};
        area.removeFromTop(8);
        mixerPanel.setBounds(area);
    }
    else
    {
        const int minMixerH = mixerPanel.isMidiSectionCollapsed() ? 140 : 175;
        const int maxTimelineH = std::max(110, area.getHeight() - minMixerH - 10);
        const int timelineH = juce::jlimit(110, maxTimelineH, static_cast<int>(area.getHeight() * timelineHeightRatio));

        timelineComponent.setBounds(area.removeFromTop(timelineH));
        timelineSplitterBounds = area.removeFromTop(10);
        mixerPanel.setBounds(area);
    }
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgMain);

    auto area = getLocalBounds().reduced(12, 10);
    auto topBar = area.removeFromTop(36);
    topBar.removeFromRight(106 + 6 + 174 + 6 + 138 + 6 + 114 + 6 + 150 + 6 + 142 + 10);

    auto titleArea = topBar.removeFromLeft(204);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(19.5f).withStyle("Bold")));
    g.drawText("STAGEPLAYER", titleArea.removeFromLeft(146), juce::Justification::centredLeft, false);

    auto msBadge = titleArea.withSizeKeepingCentre(48, 21).toFloat();
    g.setColour(StageColours::warningAmber.withAlpha(0.20f));
    g.fillRoundedRectangle(msBadge, 4.0f);
    g.setColour(StageColours::warningAmber);
    g.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
    g.drawText("PRO", msBadge, juce::Justification::centred, false);

    auto midiInPill = topBar.removeFromRight(98).withSizeKeepingCentre(94, 28).toFloat();
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(midiInPill, 14.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(midiInPill, 14.0f, 1.0f);
    g.setColour(juce::Colour(0xff1e293b).interpolatedWith(StageColours::accentCyan, midiInLedBrightness));
    g.fillEllipse(midiInPill.getX() + 9.0f, midiInPill.getCentreY() - 5.0f, 10.0f, 10.0f);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(11.2f).withStyle("Bold")));
    g.drawText("MIDI-IN", midiInPill.withTrimmedLeft(23.0f), juce::Justification::centredLeft, false);

    topBar.removeFromRight(6);

    if (topBar.getWidth() >= 54)
    {
        auto pill = topBar.withHeight(28).withCentre({ topBar.getCentreX(), topBar.getCentreY() }).toFloat();
        g.setColour(StageColours::bgPanel);
        g.fillRoundedRectangle(pill, 14.0f);
        g.setColour(StageColours::border);
        g.drawRoundedRectangle(pill, 14.0f, 1.0f);

        auto led = juce::Rectangle<float>(pill.getX() + 10.0f, pill.getCentreY() - 5.0f, 10.0f, 10.0f);
        g.setColour(hasActiveAudioDevice ? StageColours::startGreen : StageColours::stopRed);
        g.fillEllipse(led);

        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(11.8f)));
        g.drawText(deviceBadgeText,
                   pill.withTrimmedLeft(25.0f).withTrimmedRight(10.0f),
                   juce::Justification::centredLeft,
                   true);
    }

    // Redundanz-Statusbanner (LAN Master/Backup-Sync & Übernahme)
    if (!redundancyBannerBounds.isEmpty())
    {
        const auto st = redundancySync.getStatusSnapshot();
        const auto rb = redundancyBannerBounds.toFloat();

        juce::Colour bgCol = StageColours::accentCyan.withAlpha(0.16f);
        juce::Colour bdCol = StageColours::accentCyan;
        juce::Colour txCol = StageColours::textPrimary;

        if (st.backupHasTakenOver || st.backupFailoverAlertPending)
        {
            bgCol = StageColours::stopRed.withAlpha(0.28f);
            bdCol = StageColours::stopRed;
            txCol = juce::Colour(0xfffee2e2);
        }
        else if (st.masterYieldedToBackup)
        {
            bgCol = StageColours::warningAmber.withAlpha(0.24f);
            bdCol = StageColours::warningAmber;
            txCol = juce::Colour(0xfffef3c7);
        }
        else if (st.peerConnected)
        {
            bgCol = StageColours::startGreen.withAlpha(0.18f);
            bdCol = StageColours::startGreen;
        }

        g.setColour(bgCol);
        g.fillRoundedRectangle(rb, 7.0f);
        g.setColour(bdCol);
        g.drawRoundedRectangle(rb, 7.0f, 1.5f);

        auto txtRect = redundancyBannerBounds.reduced(12, 2);
        if (redundancyActionBtn.isVisible())
            txtRect.removeFromRight(190);

        g.setColour(txCol);
        g.setFont(juce::Font(juce::FontOptions(12.4f).withStyle("Bold")));
        juce::String bannerTxt = "REDUNDANZ: " + st.statusSummary;
        if (engine.isLifeSignCurrentlyEmitting())
            bannerTxt += "  |  Life-Sign Out " + juce::String(engine.getLifeSignOutputChannel() + 1) + " AKTIV";
        g.drawText(bannerTxt, txtRect, juce::Justification::centredLeft, true);
    }

    // Hardware-Ausfall-Warnbanner
    if (!hwAlertBannerBounds.isEmpty() && hardwareAlertText.isNotEmpty())
    {
        const auto br = hwAlertBannerBounds.toFloat();
        g.setColour(StageColours::stopRed.withAlpha(0.24f));
        g.fillRoundedRectangle(br, 7.0f);
        g.setColour(StageColours::stopRed);
        g.drawRoundedRectangle(br, 7.0f, 1.6f);

        auto textRect = hwAlertBannerBounds.reduced(12, 2).withTrimmedRight(124);
        g.setColour(juce::Colour(0xfffee2e2));
        g.setFont(juce::Font(juce::FontOptions(12.8f).withStyle("Bold")));
        g.drawText("HARDWARE-WARNUNG: " + hardwareAlertText, textRect, juce::Justification::centredLeft, true);
    }

    // Dezente Ziehgriffe (Header <-> Timeline und Timeline <-> Spur-Mixer)
    if (!headerSplitterBounds.isEmpty())
    {
        auto handle = headerSplitterBounds.withSizeKeepingCentre(64, 4).toFloat();
        g.setColour(StageColours::accentCyan.withAlpha(0.55f));
        g.fillRoundedRectangle(handle, 2.0f);
    }
    if (!timelineSplitterBounds.isEmpty())
    {
        auto handle = timelineSplitterBounds.withSizeKeepingCentre(54, 4).toFloat();
        g.setColour(StageColours::border.brighter(0.25f));
        g.fillRoundedRectangle(handle, 2.0f);
    }

    auto footerRect = getLocalBounds().reduced(14, 5).removeFromBottom(20);
    const int diagW = std::min(340, std::max(250, footerRect.getWidth() / 3));
    footerDiagBounds = footerRect.removeFromRight(diagW);
    footerRect.removeFromRight(10);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.8f)));
    g.drawText(footerStatusText, footerRect, juce::Justification::centredLeft, true);

    // Echtzeit-Diagnose-Leiste rechts im Footer (Klick = Show-Log & Diagnose, Rechtsklick = Reset)
    auto diagArea = footerDiagBounds;
    auto drawDiagPill = [&](const juce::String& text, juce::Colour bg, juce::Colour borderCol, juce::Colour txtCol, int w)
    {
        auto r = diagArea.removeFromRight(w).reduced(0, 1).toFloat();
        diagArea.removeFromRight(5);
        g.setColour(bg);
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(borderCol);
        g.drawRoundedRectangle(r, 4.0f, 1.0f);
        g.setColour(txtCol);
        g.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
        g.drawText(text, r, juce::Justification::centred, false);
    };

    const bool guardOn = RuntimeHardening::isSleepPreventionActive();
    drawDiagPill(guardOn ? "GUARD" : "SLEEP!",
                 guardOn ? StageColours::startGreen.withAlpha(0.18f) : StageColours::warningAmber.withAlpha(0.22f),
                 guardOn ? StageColours::startGreen : StageColours::warningAmber,
                 guardOn ? StageColours::startGreen : StageColours::warningAmber,
                 54);

    juce::String limText = cachedAudioDiag.softLimiterEnabled ? "LIM" : "LIM AUS";
    juce::Colour limBg = StageColours::bgPanel;
    juce::Colour limBd = StageColours::border;
    juce::Colour limTx = StageColours::textMuted;
    if (cachedAudioDiag.clipLatched)
    {
        limText = cachedAudioDiag.softLimiterEnabled
            ? ("CLIP -" + juce::String(cachedAudioDiag.lastGainReductionDb, 1))
            : "CLIP!";
        limBg = StageColours::stopRed.withAlpha(0.24f);
        limBd = StageColours::stopRed;
        limTx = StageColours::stopRed.brighter(0.25f);
    }
    else if (cachedAudioDiag.limiterActiveNow)
    {
        limBg = StageColours::warningAmber.withAlpha(0.22f);
        limBd = StageColours::warningAmber;
        limTx = StageColours::warningAmber;
    }
    drawDiagPill(limText, limBg, limBd, limTx, 76);

    const bool hasXruns = (cachedTotalXruns > 0);
    drawDiagPill("XRUN: " + juce::String(cachedTotalXruns),
                 hasXruns ? StageColours::stopRed.withAlpha(0.22f) : StageColours::bgPanel,
                 hasXruns ? StageColours::stopRed : StageColours::border,
                 hasXruns ? StageColours::stopRed.brighter(0.25f) : StageColours::textMuted,
                 68);

    const bool highCpu = (cachedAudioDiag.cpuLoadPercent >= 65.0f);
    drawDiagPill("CPU " + juce::String(static_cast<int>(std::round(cachedAudioDiag.cpuLoadPercent))) + "%",
                 highCpu ? StageColours::warningAmber.withAlpha(0.22f) : StageColours::bgPanel,
                 highCpu ? StageColours::warningAmber : StageColours::border,
                 highCpu ? StageColours::warningAmber : StageColours::textPrimary,
                 60);
}

juce::String MainComponent::getCurrentBeatMapSummaryText() const
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr)
        return utf8("Kein Song geladen.");
    if (!song->beatMap.isValid())
        return utf8("Keine beats.json für \"") + song->title + utf8("\" vorhanden.");

    const int qualPct = static_cast<int>(std::lround(song->beatMap.confidence * 100.0));
    return utf8("beats.json: ")
        + juce::String(song->beatMap.averageBpm, 1) + " BPM · "
        + juce::String(static_cast<int>(song->beatMap.beats.size())) + " Beats · Kanal: "
        + song->beatMap.channelMode + utf8(" · Qualität ") + juce::String(qualPct) + "%";
}

juce::String MainComponent::analyzeCurrentSongClickTrack()
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return utf8("Kein gültiger Song-Ordner geladen.");

    const juce::File songFolder = song->folder;
    const auto audioDefs = mixerPanel.getAudioDefinitions();

    BeatMap map;
    juce::String errMsg;
    if (!ClickBeatAnalyzer::analyzeAndSaveForSongFolder(songFolder, audioDefs, map, &errMsg))
        return errMsg;

    stageLightBridge.setActiveBeatMap(std::make_shared<BeatMap>(map));

    if (!engine.isPlaying())
        requestLoadSongFolder(songFolder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);

    return utf8("Analysiert & gespeichert (beats.json): ")
        + juce::String(map.averageBpm, 1) + " BPM, "
        + juce::String(static_cast<int>(map.beats.size())) + " Beats, Kanal: " + map.channelMode;
}

juce::String MainComponent::shiftCurrentSongBeatOnePhase()
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory() || !song->beatMap.isValid())
        return utf8("Keine gültige beats.json geladen (zuerst analysieren).");

    const juce::File songFolder = song->folder;
    BeatMap shifted = song->beatMap;
    shifted.shiftBeatOnePhase(1);
    const juce::File targetFile = BeatMap::getBeatsFileForSongFolder(songFolder);
    if (!shifted.saveToFile(targetFile))
        return utf8("Konnte beats.json nicht speichern.");

    stageLightBridge.setActiveBeatMap(std::make_shared<BeatMap>(shifted));

    if (!engine.isPlaying())
        requestLoadSongFolder(songFolder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);

    return utf8("Beat-1 um +1 verschoben und in beats.json gespeichert.");
}

void MainComponent::analyzeLibraryMissingBeatsAsync(std::function<void(const juce::String&)> onProgress)
{
    struct BatchItem
    {
        juce::File folder;
        juce::String title;
    };
    std::vector<BatchItem> todo;
    for (const auto& item : libraryManager.getLibraryItems())
    {
        if (item.folder.isDirectory() && !BeatMap::getBeatsFileForSongFolder(item.folder).existsAsFile())
            todo.push_back({ item.folder, item.title });
    }

    if (todo.empty())
    {
        if (onProgress)
            onProgress(utf8("Alle Songs der Bibliothek besitzen bereits eine beats.json."));
        return;
    }

    const auto audioDefs = mixerPanel.getAudioDefinitions();
    const juce::String activeFolder = currentLoadedFolderKey;
    juce::Component::SafePointer<MainComponent> safeComp(this);

    std::thread([todo = std::move(todo), audioDefs, activeFolder, safeComp, onProgress = std::move(onProgress)]()
    {
        int okCount = 0;
        int failCount = 0;
        const int total = static_cast<int>(todo.size());

        for (int i = 0; i < total; ++i)
        {
            if (onProgress)
                onProgress(utf8("Laufend (") + juce::String(i + 1) + "/" + juce::String(total) + "): " + todo[static_cast<size_t>(i)].title);

            BeatMap map;
            juce::String err;
            if (ClickBeatAnalyzer::analyzeAndSaveForSongFolder(todo[static_cast<size_t>(i)].folder, audioDefs, map, &err))
            {
                ++okCount;
                if (todo[static_cast<size_t>(i)].folder.getFileName() == activeFolder)
                {
                    auto sharedMap = std::make_shared<BeatMap>(map);
                    juce::MessageManager::callAsync([safeComp, sharedMap]()
                    {
                        if (safeComp == nullptr)
                            return;
                        safeComp->stageLightBridge.setActiveBeatMap(sharedMap);
                        if (!safeComp->engine.isPlaying() && safeComp->engine.getCurrentSong() != nullptr)
                        {
                            safeComp->requestLoadSongFolder(safeComp->engine.getCurrentSong()->folder,
                                                            safeComp->engine.getCurrentProgramNumber(),
                                                            false,
                                                            safeComp->currentLoadedPlaylistUid);
                        }
                    });
                }
            }
            else
            {
                ++failCount;
            }
        }

        if (onProgress)
        {
            onProgress(utf8("Fertig: ") + juce::String(okCount) + utf8(" analysiert, ")
                       + juce::String(failCount) + utf8(" ohne Clickspur."));
        }
    }).detach();
}

void MainComponent::applyUpdatedLightCueTrack(const juce::File& songFolder, const LightCueTrack& track)
{
    const juce::File dst = LightCueTrack::getLightsFileForSongFolder(songFolder);
    if (track.isEmpty())
    {
        if (dst.existsAsFile())
            dst.deleteFile();
        stageLightBridge.setActiveLightCueTrack(nullptr);
    }
    else
    {
        track.saveToFile(dst);
        stageLightBridge.setActiveLightCueTrack(std::make_shared<LightCueTrack>(track));
    }

    timelineComponent.setDisplayLightCuesOverride(&track);
    if (!engine.isPlaying() && engine.getCurrentSong() != nullptr && engine.getCurrentSong()->folder == songFolder)
        requestLoadSongFolder(songFolder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);
}

juce::String MainComponent::getCurrentLightCueSummaryText() const
{
    const auto liveTrack = stageLightBridge.getActiveLightCueTrack();
    if (liveTrack != nullptr && !liveTrack->isEmpty())
    {
        return utf8("lights.json aktiv: ") + juce::String(static_cast<int>(liveTrack->cues.size()))
            + " Cues (" + (liveTrack->sourceInfo.isNotEmpty() ? liveTrack->sourceInfo : juce::String("manuell")) + ")";
    }

    const auto* song = engine.getCurrentSong();
    if (song == nullptr)
        return utf8("Kein Song geladen.");
    if (song->lightCues.isEmpty())
        return utf8("Keine lights.json für \"") + song->title + utf8("\" vorhanden.");
    return utf8("lights.json: ") + juce::String(static_cast<int>(song->lightCues.cues.size())) + " Cues";
}

void MainComponent::handleRecordOrAddLightCue(const LightCue& cue)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory() || cue.sceneId.isEmpty())
        return;

    LightCueTrack updated;
    if (const auto liveTrack = stageLightBridge.getActiveLightCueTrack())
        updated = *liveTrack;
    else
        updated = song->lightCues;

    updated.sourceInfo = (cue.source == "record") ? "live_record" : "manual_edit";
    updated.addOrReplaceCue(cue, 0.045);

    stageLightBridge.sendTriggerScene(cue.sceneId, cue.fadeMs);
    applyUpdatedLightCueTrack(song->folder, updated);
    footerStatusText = utf8("Licht-Cue gespeichert: ") + (cue.label.isNotEmpty() ? cue.label : cue.sceneId)
                     + " @ " + juce::String(cue.timeSec, 2) + " s";
    repaint();
}

void MainComponent::handleMoveLightCue(size_t cueIndex, double newTimeSec)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return;

    LightCueTrack updated;
    if (const auto liveTrack = stageLightBridge.getActiveLightCueTrack())
        updated = *liveTrack;
    else
        updated = song->lightCues;

    if (!updated.moveCue(cueIndex, newTimeSec))
        return;

    applyUpdatedLightCueTrack(song->folder, updated);
    footerStatusText = utf8("Licht-Cue verschoben auf ") + juce::String(std::max(0.0, newTimeSec), 2) + " s";
    repaint();
}

void MainComponent::handleChangeLightCueScene(size_t cueIndex, const juce::String& sceneId, const juce::String& label)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory() || sceneId.isEmpty())
        return;

    LightCueTrack updated;
    if (const auto liveTrack = stageLightBridge.getActiveLightCueTrack())
        updated = *liveTrack;
    else
        updated = song->lightCues;

    if (cueIndex >= updated.cues.size())
        return;

    updated.cues[cueIndex].sceneId = sceneId;
    updated.cues[cueIndex].label = label;
    stageLightBridge.sendTriggerScene(sceneId, updated.cues[cueIndex].fadeMs);
    applyUpdatedLightCueTrack(song->folder, updated);
    footerStatusText = utf8("Licht-Cue geändert: ") + label;
    repaint();
}

void MainComponent::handleDeleteLightCue(size_t cueIndex)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return;

    LightCueTrack updated;
    if (const auto liveTrack = stageLightBridge.getActiveLightCueTrack())
        updated = *liveTrack;
    else
        updated = song->lightCues;

    if (!updated.removeCueAt(cueIndex))
        return;

    applyUpdatedLightCueTrack(song->folder, updated);
    footerStatusText = utf8("Licht-Cue entfernt.");
    repaint();
}

void MainComponent::handleTimelineScrubbed(double sec)
{
    if (engine.isPlaying())
        return;

    const auto* song = engine.getCurrentSong();
    const auto liveTrack = stageLightBridge.getActiveLightCueTrack();
    const LightCueTrack* track = (liveTrack != nullptr && !liveTrack->isEmpty())
        ? liveTrack.get()
        : ((song != nullptr && !song->lightCues.isEmpty()) ? &song->lightCues : nullptr);

    if (track == nullptr)
        return;

    const int idx = track->findCueIndexAtOrBefore(std::max(0.0, sec));
    if (idx >= 0 && static_cast<size_t>(idx) < track->cues.size())
    {
        const auto& c = track->cues[static_cast<size_t>(idx)];
        stageLightBridge.sendTriggerScene(c.sceneId, c.fadeMs);
    }
}

juce::String MainComponent::importDmxc3MidiForCurrentSong()
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return utf8("Kein gültiger Song-Ordner geladen.");

    const juce::File songFolder = song->folder;
    const auto midiDefs = mixerPanel.getMidiDefinitions();
    LightCueTrack imported;
    juce::String summary;
    if (!Dmxc3MidiLightImporter::importAndSaveForSongFolder(songFolder, midiDefs, imported, &summary, true))
        return summary;

    stageLightBridge.setActiveLightCueTrack(std::make_shared<LightCueTrack>(imported));
    timelineComponent.setDisplayLightCuesOverride(&imported);
    if (!engine.isPlaying())
        requestLoadSongFolder(songFolder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);

    return summary;
}

juce::String MainComponent::clearLightsForCurrentSong()
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return utf8("Kein gültiger Song-Ordner geladen.");

    LightCueTrack emptyTrack;
    applyUpdatedLightCueTrack(song->folder, emptyTrack);
    return utf8("lights.json für \"") + song->title + utf8("\" entfernt.");
}

void MainComponent::importDmxc3MidiLibraryAsync(std::function<void(const juce::String&)> onProgress)
{
    struct BatchItem
    {
        juce::File folder;
        juce::String title;
    };
    std::vector<BatchItem> todo;
    for (const auto& item : libraryManager.getLibraryItems())
    {
        if (item.folder.isDirectory())
            todo.push_back({ item.folder, item.title });
    }

    if (todo.empty())
    {
        if (onProgress)
            onProgress(utf8("Keine Songs in der Bibliothek gefunden."));
        return;
    }

    const auto midiDefs = mixerPanel.getMidiDefinitions();
    const juce::String activeFolder = currentLoadedFolderKey;
    juce::Component::SafePointer<MainComponent> safeComp(this);

    std::thread([todo = std::move(todo), midiDefs, activeFolder, safeComp, onProgress = std::move(onProgress)]()
    {
        int okCount = 0;
        int skipCount = 0;
        const int total = static_cast<int>(todo.size());

        for (int i = 0; i < total; ++i)
        {
            if (onProgress)
                onProgress(utf8("Laufend (") + juce::String(i + 1) + "/" + juce::String(total) + "): " + todo[static_cast<size_t>(i)].title);

            LightCueTrack track;
            juce::String msg;
            if (Dmxc3MidiLightImporter::importAndSaveForSongFolder(todo[static_cast<size_t>(i)].folder, midiDefs, track, &msg, true))
            {
                ++okCount;
                if (todo[static_cast<size_t>(i)].folder.getFileName() == activeFolder)
                {
                    auto sharedTrack = std::make_shared<LightCueTrack>(track);
                    juce::MessageManager::callAsync([safeComp, sharedTrack]()
                    {
                        if (safeComp == nullptr)
                            return;
                        safeComp->stageLightBridge.setActiveLightCueTrack(sharedTrack);
                        safeComp->timelineComponent.setDisplayLightCuesOverride(sharedTrack.get());
                        if (!safeComp->engine.isPlaying() && safeComp->engine.getCurrentSong() != nullptr)
                        {
                            safeComp->requestLoadSongFolder(safeComp->engine.getCurrentSong()->folder,
                                                            safeComp->engine.getCurrentProgramNumber(),
                                                            false,
                                                            safeComp->currentLoadedPlaylistUid);
                        }
                    });
                }
            }
            else
            {
                ++skipCount;
            }
        }

        if (onProgress)
        {
            onProgress(utf8("Fertig: ") + juce::String(okCount) + utf8(" importiert, ")
                       + juce::String(skipCount) + utf8(" ohne Licht-MIDI."));
        }
    }).detach();
}

void MainComponent::syncWingDelayTempoForCurrentSong(bool forceImmediate)
{
    if (!appConfig.data.wingOscEnabled)
        return;
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->beatMap.isValid())
        return;

    double ms = 0.0;
    if (wingDelayTempoTracker.update(song->beatMap,
                                     engine.getCurrentPositionSeconds(),
                                     engine.getPlaybackSpeed(),
                                     song->wingCues.delayNoteDivision,
                                     forceImmediate,
                                     ms))
    {
        wingOscClient.sendDelayTimeMs(ms);
    }
}

juce::String MainComponent::getCurrentWingSummaryText() const
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr)
        return utf8("Kein Song geladen.");
    const juce::String bpmTxt = song->beatMap.isValid()
        ? (juce::String(song->beatMap.averageBpm, 1) + " BPM -> "
           + juce::String(WingCueTrack::calculateDelayMs(song->beatMap.averageBpm, song->wingCues.delayNoteDivision), 1) + " ms")
        : juce::String("Keine beats.json");
    return "wing.json: " + juce::String(static_cast<int>(song->wingCues.cues.size()))
         + " FX-Cues | Delay (" + song->wingCues.delayNoteDivision + "): " + bpmTxt;
}

void MainComponent::applyUpdatedWingCueTrack(const juce::File& songFolder, const WingCueTrack& track)
{
    const juce::File dst = WingCueTrack::getWingFileForSongFolder(songFolder);
    track.saveToFile(dst);
    wingCueScheduler.setWingCueTrack(!track.isEmpty() ? std::make_shared<WingCueTrack>(track) : nullptr);
    timelineComponent.setDisplayWingCuesOverride(&track);
    songLoader.clearCache();

    if (!engine.isPlaying() && engine.getCurrentSong() != nullptr && engine.getCurrentSong()->folder == songFolder)
        requestLoadSongFolder(songFolder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);
}

void MainComponent::handleAddWingCue(const WingCue& cue)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory() || cue.action.isEmpty())
        return;

    WingCueTrack updated = song->wingCues;
    if (const auto liveTrack = wingCueScheduler.getWingCueTrack())
        updated = *liveTrack;

    updated.sourceInfo = "manual_edit";
    updated.addOrReplaceCue(cue, 0.045);

    applyUpdatedWingCueTrack(song->folder, updated);
    footerStatusText = utf8("WING-Cue gespeichert: ")
                     + (cue.label.isNotEmpty() ? cue.label : WingCueTrack::defaultLabelForAction(cue.action))
                     + " @ " + juce::String(cue.timeSec, 2) + " s";
    repaint();
}

void MainComponent::handleMoveWingCue(size_t cueIndex, double newTimeSec)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return;

    WingCueTrack updated = song->wingCues;
    if (const auto liveTrack = wingCueScheduler.getWingCueTrack())
        updated = *liveTrack;

    if (!updated.moveCue(cueIndex, newTimeSec))
        return;

    applyUpdatedWingCueTrack(song->folder, updated);
    footerStatusText = utf8("WING-Cue verschoben auf ") + juce::String(std::max(0.0, newTimeSec), 2) + " s";
    repaint();
}

void MainComponent::handleChangeWingCueAction(size_t cueIndex, const juce::String& action, const juce::String& label)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory() || action.isEmpty())
        return;

    WingCueTrack updated = song->wingCues;
    if (const auto liveTrack = wingCueScheduler.getWingCueTrack())
        updated = *liveTrack;

    if (cueIndex >= updated.cues.size())
        return;

    updated.cues[cueIndex].action = action;
    updated.cues[cueIndex].label = label.isNotEmpty() ? label : WingCueTrack::defaultLabelForAction(action);
    updated.sourceInfo = "manual_edit";
    applyUpdatedWingCueTrack(song->folder, updated);
    footerStatusText = utf8("WING-Cue geändert: ") + updated.cues[cueIndex].label;
    repaint();
}

void MainComponent::handleDeleteWingCue(size_t cueIndex)
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return;

    WingCueTrack updated = song->wingCues;
    if (const auto liveTrack = wingCueScheduler.getWingCueTrack())
        updated = *liveTrack;

    if (!updated.removeCueAt(cueIndex))
        return;

    applyUpdatedWingCueTrack(song->folder, updated);
    footerStatusText = utf8("WING-Cue entfernt.");
    repaint();
}

juce::String MainComponent::importFxMidiForCurrentSong()
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return utf8("Kein gültiger Song-Ordner geladen.");

    const juce::File songFolder = song->folder;
    const auto midiDefs = mixerPanel.getMidiDefinitions();
    WingCueTrack imported;
    juce::String summary;
    if (!WingCueTrack::importAndSaveForSongFolder(songFolder, midiDefs, imported, &summary))
        return summary;

    wingCueScheduler.setWingCueTrack(std::make_shared<WingCueTrack>(imported));
    timelineComponent.setDisplayWingCuesOverride(&imported);
    songLoader.clearCache();
    if (!engine.isPlaying())
        requestLoadSongFolder(songFolder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);
    return summary;
}

juce::String MainComponent::clearWingForCurrentSong()
{
    const auto* song = engine.getCurrentSong();
    if (song == nullptr || !song->folder.isDirectory())
        return utf8("Kein gültiger Song-Ordner geladen.");

    WingCueTrack emptyTrack;
    emptyTrack.delayNoteDivision = song->wingCues.delayNoteDivision;
    emptyTrack.saveToFile(WingCueTrack::getWingFileForSongFolder(song->folder));
    wingCueScheduler.setWingCueTrack(nullptr);
    timelineComponent.setDisplayWingCuesOverride(&emptyTrack);
    songLoader.clearCache();
    if (!engine.isPlaying())
        requestLoadSongFolder(song->folder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);
    return utf8("WING-Cues für \"") + song->title + utf8("\" entfernt.");
}

void MainComponent::importFxMidiLibraryAsync(std::function<void(const juce::String&)> onProgress)
{
    struct BatchItem
    {
        juce::File folder;
        juce::String title;
    };
    std::vector<BatchItem> todo;
    for (const auto& item : libraryManager.getLibraryItems())
    {
        if (item.folder.isDirectory())
            todo.push_back({ item.folder, item.title });
    }

    if (todo.empty())
    {
        if (onProgress)
            onProgress(utf8("Keine Songs in der Bibliothek gefunden."));
        return;
    }

    const auto midiDefs = mixerPanel.getMidiDefinitions();
    const juce::String activeFolder = currentLoadedFolderKey;
    juce::Component::SafePointer<MainComponent> safeComp(this);

    std::thread([todo = std::move(todo), midiDefs, activeFolder, safeComp, onProgress = std::move(onProgress)]()
    {
        int okCount = 0;
        int skipCount = 0;
        const int total = static_cast<int>(todo.size());

        for (int i = 0; i < total; ++i)
        {
            if (onProgress)
                onProgress(utf8("Laufend (") + juce::String(i + 1) + "/" + juce::String(total) + "): " + todo[static_cast<size_t>(i)].title);

            WingCueTrack track;
            juce::String msg;
            if (WingCueTrack::importAndSaveForSongFolder(todo[static_cast<size_t>(i)].folder, midiDefs, track, &msg))
            {
                ++okCount;
                if (todo[static_cast<size_t>(i)].folder.getFileName() == activeFolder)
                {
                    auto sharedTrack = std::make_shared<WingCueTrack>(track);
                    juce::MessageManager::callAsync([safeComp, sharedTrack]()
                    {
                        if (safeComp == nullptr)
                            return;
                        safeComp->wingCueScheduler.setWingCueTrack(sharedTrack);
                        if (!safeComp->engine.isPlaying() && safeComp->engine.getCurrentSong() != nullptr)
                        {
                            safeComp->requestLoadSongFolder(safeComp->engine.getCurrentSong()->folder,
                                                            safeComp->engine.getCurrentProgramNumber(),
                                                            false,
                                                            safeComp->currentLoadedPlaylistUid);
                        }
                    });
                }
            }
            else
            {
                ++skipCount;
            }
        }

        if (onProgress)
        {
            onProgress(utf8("Fertig: ") + juce::String(okCount) + utf8(" importiert, ")
                       + juce::String(skipCount) + utf8(" ohne FX-MIDI."));
        }
    }).detach();
}

void MainComponent::updateProfileButtonAppearance()
{
    const auto* activeProf = appConfig.data.findHardwareProfileById(appConfig.data.activeHardwareProfileId);
    if (activeProf != nullptr)
    {
        const bool dirty = !appConfig.data.isCurrentHardwareMatchingProfile(*activeProf);
        juce::String label = "Profil: " + activeProf->name;
        if (activeProf->locked)
            label += utf8(" [FIX]");
        if (dirty)
            label += " *";

        profileBtn.setButtonText(label);

        if (dirty)
        {
            profileBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.35f));
            profileBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        }
        else
        {
            profileBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.45f));
            profileBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        }
    }
    else
    {
        const juce::String emptyLabel = appConfig.data.hardwareProfiles.empty()
            ? utf8("Profile ▾")
            : utf8("Profil: Benutzerdef.");
        profileBtn.setButtonText(emptyLabel);
        profileBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgPanel);
        profileBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    }
}

void MainComponent::showHardwareProfileMenu(juce::Component* targetComp)
{
    if (liveLockActive)
        return;

    juce::PopupMenu menu;
    const auto& profiles = appConfig.data.hardwareProfiles;
    if (profiles.empty())
    {
        menu.addItem(-1, utf8("(Noch keine Hardware-Profile gespeichert)"), false, false);
    }
    else
    {
        for (size_t i = 0; i < profiles.size(); ++i)
        {
            const auto& p = profiles[i];
            const bool isActive = (p.id == appConfig.data.activeHardwareProfileId);
            juce::String itemText = p.name;
            if (p.locked)
                itemText += utf8("  [Schreibschutz]");
            if (p.audioDeviceName.isNotEmpty())
                itemText += "  (" + p.audioDeviceName + ")";
            menu.addItem(1000 + static_cast<int>(i), itemText, true, isActive);
        }
    }

    const auto* activeProf = appConfig.data.findHardwareProfileById(appConfig.data.activeHardwareProfileId);
    const bool hasActive = (activeProf != nullptr);
    const bool activeLocked = (activeProf != nullptr && activeProf->locked);

    menu.addSeparator();
    menu.addItem(10, utf8("Aktuelles Setup als neues Profil speichern..."));

    if (hasActive)
    {
        const juce::String updateLabel = activeLocked
            ? (utf8("Aktives Profil \"") + activeProf->name + utf8("\" aktualisieren (Schreibschutz aktiv)"))
            : (utf8("Aktives Profil \"") + activeProf->name + utf8("\" mit aktuellem Setup überschreiben"));
        menu.addItem(11, updateLabel, !activeLocked);
        menu.addItem(12,
                     utf8("Schreibschutz für \"") + activeProf->name + "\"",
                     true,
                     activeLocked);
        menu.addItem(13, utf8("Aktives Profil umbenennen..."));
        menu.addItem(14,
                     activeLocked
                         ? (utf8("Aktives Profil löschen... (Schreibschutz aktiv)"))
                         : (utf8("Aktives Profil \"") + activeProf->name + utf8("\" löschen...")),
                     !activeLocked);
    }
    else
    {
        menu.addItem(11, utf8("Aktives Profil aktualisieren"), false);
        menu.addItem(12, utf8("Schreibschutz aktivieren"), false);
        menu.addItem(13, utf8("Aktives Profil umbenennen..."), false);
        menu.addItem(14, utf8("Aktives Profil löschen..."), false);
    }

    menu.addSeparator();
    menu.addItem(20,
                 utf8("Beim Start automatisch nach Audio-Interface wählen"),
                 true,
                 appConfig.data.autoSwitchHardwareProfileOnStartup);

    auto options = juce::PopupMenu::Options().withTargetComponent(targetComp != nullptr ? targetComp : &profileBtn);
    menu.showMenuAsync(options, [this](int choice)
    {
        if (choice >= 1000)
        {
            const size_t idx = static_cast<size_t>(choice - 1000);
            if (idx < appConfig.data.hardwareProfiles.size())
                activateHardwareProfile(appConfig.data.hardwareProfiles[idx].id, false);
        }
        else if (choice == 10)
        {
            promptSaveNewHardwareProfile();
        }
        else if (choice == 11)
        {
            updateActiveHardwareProfileFromCurrent();
        }
        else if (choice == 12)
        {
            toggleActiveHardwareProfileLock();
        }
        else if (choice == 13)
        {
            promptRenameActiveHardwareProfile();
        }
        else if (choice == 14)
        {
            promptDeleteActiveHardwareProfile();
        }
        else if (choice == 20)
        {
            appConfig.data.autoSwitchHardwareProfileOnStartup = !appConfig.data.autoSwitchHardwareProfileOnStartup;
            saveConfiguration();
            footerStatusText = appConfig.data.autoSwitchHardwareProfileOnStartup
                ? utf8("Auto-Erkennung von Hardware-Profilen beim Start AKTIVIERT.")
                : utf8("Auto-Erkennung von Hardware-Profilen beim Start DEAKTIVIERT.");
            repaint();
        }
    });
}

bool MainComponent::activateHardwareProfile(const juce::String& profileId, bool isAutoStartup)
{
    if (!isAutoStartup)
    {
        if (liveLockActive)
        {
            footerStatusText = utf8("Profilwechsel im Live-Lock gesperrt.");
            repaint();
            return false;
        }
        if (engine.isPlaying())
        {
            footerStatusText = utf8("Profilwechsel während der Wiedergabe gesperrt — bitte erst stoppen.");
            repaint();
            return false;
        }
    }

    const auto* found = appConfig.data.findHardwareProfileById(profileId);
    if (found == nullptr)
        return false;

    const HardwareProfile profile = *found;
    juce::ScopedValueSetter<bool> switchGuard(isSwitchingHardwareProfile, true);

    appConfig.data.applyHardwareProfileToData(profile);

    if (profile.audioDeviceStateXml.isNotEmpty())
    {
        if (auto xml = juce::XmlDocument::parse(profile.audioDeviceStateXml))
        {
            const juce::String initErr = deviceManager.initialise(0, 64, xml.get(), true);
            if (initErr.isNotEmpty())
            {
                ShowBlackboxLog::instance().log(BlackboxLevel::Warning,
                                                "PROFILE",
                                                "Audio-Hinweis bei Profil \"" + profile.name + "\": " + initErr);
            }
        }
    }

    updateAudioDeviceBadgeText();
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        if (auto xml = deviceManager.createStateXml())
            lastKnownGoodAudioStateXml = xml->toString();
        baselineDriverXruns = std::max(0, dev->getXRunCount());
    }

    for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
    {
        engine.setAudioTrackOutputChannel(i, appConfig.data.audioOutputChannels[i]);
        engine.setAudioTrackGainDb(i, appConfig.data.audioGainDb[i]);
        engine.setAudioTrackMuted(i, appConfig.data.audioMuted[i]);
    }

    for (size_t m = 0; m < kMaxMidiTrackSlots; ++m)
    {
        engine.getMidiDispatcher().setTrackChannelOverride(m, appConfig.data.midiChannelOverrides[m]);
        engine.getMidiDispatcher().setTrackOutputPort(m, appConfig.data.midiOutputPortIds[m]);
    }

    midiRemote.applyConfig(appConfig.data.midiRemote);
    wingOscClient.configure(appConfig.data.wingOscEnabled,
                            appConfig.data.wingHost,
                            appConfig.data.wingPort,
                            appConfig.data.wingDelayFxSlot,
                            appConfig.data.wingDelayParam,
                            appConfig.data.wingBusBoostDb);
    wingOscClient.configureMicBoost(appConfig.data.wingMicBoostAutoEnabled,
                                    appConfig.data.wingMicBoostDb,
                                    appConfig.data.wingMicBoostChannels);
    updateMicBoostButtonAppearance();

    applyRedundancyAndPreloadSettings();

    mixerPanel.rebuildAudioOutputChoices();
    mixerPanel.rebuildMidiOutputChoices();

    ShowBlackboxLog::instance().log(
        BlackboxLevel::Info,
        "PROFILE",
        (isAutoStartup ? "Auto-Profil beim Start geladen: \"" : "Hardware-Profil aktiviert: \"")
            + profile.name + "\" (" + deviceBadgeText + ")");

    updateProfileButtonAppearance();
    if (!isAutoStartup)
        saveConfiguration();

    footerStatusText = (isAutoStartup ? utf8("Auto-Profil erkannt & geladen: \"")
                                      : utf8("Hardware-Profil aktiviert: \""))
                     + profile.name + "\"";
    repaint();
    return true;
}

void MainComponent::tryAutoSelectHardwareProfileOnStartup()
{
    if (!appConfig.data.autoSwitchHardwareProfileOnStartup || appConfig.data.hardwareProfiles.empty())
        return;

    struct DiscoveredDevice
    {
        juce::String type;
        juce::String name;
    };
    std::vector<DiscoveredDevice> available;

    const auto& types = deviceManager.getAvailableDeviceTypes();
    for (auto* t : types)
    {
        if (t == nullptr)
            continue;
        t->scanForDevices();
        const auto typeName = t->getTypeName();
        const auto outNames = t->getDeviceNames(false);
        for (const auto& dn : outNames)
            available.push_back({ typeName, dn });
    }

    std::vector<juce::String> matchingIds;
    for (const auto& prof : appConfig.data.hardwareProfiles)
    {
        if (prof.audioDeviceName.isEmpty())
            continue;

        const bool present = std::any_of(available.begin(), available.end(), [&](const DiscoveredDevice& d)
        {
            if (!d.name.equalsIgnoreCase(prof.audioDeviceName))
                return false;
            return prof.audioDeviceType.isEmpty() || d.type.equalsIgnoreCase(prof.audioDeviceType);
        });

        if (present)
            matchingIds.push_back(prof.id);
    }

    if (matchingIds.empty())
        return;

    juce::String targetId = matchingIds.front();
    for (const auto& mid : matchingIds)
    {
        if (mid == appConfig.data.activeHardwareProfileId)
        {
            targetId = mid;
            break;
        }
    }

    const auto* targetProf = appConfig.data.findHardwareProfileById(targetId);
    if (targetProf == nullptr)
        return;

    auto* curDev = deviceManager.getCurrentAudioDevice();
    const bool alreadyOnTargetDevice = (appConfig.data.activeHardwareProfileId == targetId)
                                    && (curDev != nullptr)
                                    && curDev->getName().equalsIgnoreCase(targetProf->audioDeviceName);
    if (!alreadyOnTargetDevice)
        activateHardwareProfile(targetId, true);
}

void MainComponent::promptSaveNewHardwareProfile()
{
    saveConfiguration();

    juce::String curType, curDev;
    AppConfigData::extractAudioDeviceIdentity(appConfig.data.audioDeviceStateXml, curType, curDev);
    const juce::String suggested = curDev.isNotEmpty()
        ? curDev
        : ("Profil " + juce::String(appConfig.data.hardwareProfiles.size() + 1));

    auto* aw = new juce::AlertWindow(
        utf8("Hardware-Profil speichern"),
        utf8("Speichert das komplette aktuelle Hardware-Setup (Audio-Interface, Kanal-Routing, Fader, Mutes, MIDI-Ports, Life-Sign & WING-OSC) als eigenständiges Profil.\n\nGespeicherte Profile werden später NIEMALS automatisch überschrieben."),
        juce::MessageBoxIconType::NoIcon,
        this);
    aw->addTextEditor("name", suggested, "Profil-Name:");
    aw->addButton("Speichern", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int res)
    {
        if (res != 1)
            return;

        const juce::String name = aw->getTextEditorContents("name").trim();
        if (name.isEmpty())
            return;

        saveConfiguration();
        auto prof = appConfig.data.captureCurrentHardwareProfile(name, {}, false);
        appConfig.data.hardwareProfiles.push_back(prof);
        appConfig.data.activeHardwareProfileId = prof.id;
        saveConfiguration();

        footerStatusText = utf8("Neues Hardware-Profil gespeichert: \"") + prof.name + "\"";
        repaint();
    }), true);
}

void MainComponent::updateActiveHardwareProfileFromCurrent()
{
    auto* existing = appConfig.data.findHardwareProfileById(appConfig.data.activeHardwareProfileId);
    if (existing == nullptr)
        return;

    if (existing->locked)
    {
        footerStatusText = utf8("Profil \"") + existing->name + utf8("\" ist schreibgeschützt!");
        repaint();
        return;
    }

    const juce::String profName = existing->name;
    const juce::String profId   = existing->id;

    saveConfiguration();
    if (auto* target = appConfig.data.findHardwareProfileById(profId))
    {
        *target = appConfig.data.captureCurrentHardwareProfile(profName, profId, false);
        saveConfiguration();
        footerStatusText = utf8("Hardware-Profil aktualisiert: \"") + profName + "\"";
        repaint();
    }
}

void MainComponent::toggleActiveHardwareProfileLock()
{
    auto* existing = appConfig.data.findHardwareProfileById(appConfig.data.activeHardwareProfileId);
    if (existing == nullptr)
        return;

    existing->locked = !existing->locked;
    const juce::String profName = existing->name;
    const bool nowLocked = existing->locked;
    saveConfiguration();

    footerStatusText = nowLocked
        ? (utf8("Schreibschutz für Profil \"") + profName + utf8("\" AKTIVIERT."))
        : (utf8("Schreibschutz für Profil \"") + profName + utf8("\" aufgehoben."));
    repaint();
}

void MainComponent::promptRenameActiveHardwareProfile()
{
    const auto* existing = appConfig.data.findHardwareProfileById(appConfig.data.activeHardwareProfileId);
    if (existing == nullptr)
        return;

    const juce::String profId = existing->id;
    auto* aw = new juce::AlertWindow(
        utf8("Hardware-Profil umbenennen"),
        utf8("Neuer Name für das Profil:"),
        juce::MessageBoxIconType::NoIcon,
        this);
    aw->addTextEditor("name", existing->name, "Profil-Name:");
    aw->addButton("Speichern", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, profId](int res)
    {
        if (res != 1)
            return;

        const juce::String newName = aw->getTextEditorContents("name").trim();
        if (newName.isEmpty())
            return;

        if (auto* target = appConfig.data.findHardwareProfileById(profId))
        {
            target->name = newName;
            saveConfiguration();
            footerStatusText = utf8("Hardware-Profil umbenannt in \"") + newName + "\"";
            repaint();
        }
    }), true);
}

void MainComponent::promptDeleteActiveHardwareProfile()
{
    const auto* existing = appConfig.data.findHardwareProfileById(appConfig.data.activeHardwareProfileId);
    if (existing == nullptr)
        return;

    if (existing->locked)
    {
        footerStatusText = utf8("Profil \"") + existing->name + utf8("\" ist schreibgeschützt — erst Schreibschutz aufheben.");
        repaint();
        return;
    }

    const juce::String profId   = existing->id;
    const juce::String profName = existing->name;

    auto* aw = new juce::AlertWindow(
        utf8("Hardware-Profil löschen?"),
        utf8("Möchtest du das Hardware-Profil \"") + profName + utf8("\" wirklich löschen?\nDie Show-Daten (Songs, Playlists, Cues) bleiben unverändert erhalten."),
        juce::MessageBoxIconType::WarningIcon,
        this);
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton(utf8("Löschen"), 1);

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, profId, profName](int res)
    {
        if (res != 1)
            return;

        auto& vec = appConfig.data.hardwareProfiles;
        vec.erase(std::remove_if(vec.begin(), vec.end(), [&](const HardwareProfile& p) { return p.id == profId; }),
                  vec.end());
        if (appConfig.data.activeHardwareProfileId == profId)
            appConfig.data.activeHardwareProfileId.clear();

        saveConfiguration();
        footerStatusText = utf8("Hardware-Profil gelöscht: \"") + profName + "\"";
        repaint();
    }), true);
}

void MainComponent::openOscRemoteDialog()
{
    const auto* curSong = engine.getCurrentSong();
    const juce::String curTitle = (curSong != nullptr) ? curSong->title : juce::String("9 to 5");
    OscRemoteDialog::show(
        this,
        oscRemote,
        appConfig.data.oscRemote,
        curTitle,
        [this](const OscRemoteConfig& newCfg)
        {
            appConfig.data.oscRemote = newCfg;
            oscRemote.applyConfig(newCfg);
            saveConfiguration();
            const auto st = oscRemote.getStatus();
            if (st.lastError.isNotEmpty())
                footerStatusText = "OSC-Fehler: " + st.lastError;
            else if (st.listening)
                footerStatusText = utf8("OSC-Fernsteuerung aktiv auf UDP-Port ") + juce::String(st.listenPort) + ".";
            else
                footerStatusText = utf8("OSC-Fernsteuerung deaktiviert.");
            repaint();
        });
}

void MainComponent::openWingOscDialog()
{
    WingOscDialog::Callbacks wCbs;
    wCbs.getWingSongSummary = [this]() { return getCurrentWingSummaryText(); };
    wCbs.getCurrentNoteDivision = [this]()
    {
        const auto* song = engine.getCurrentSong();
        return (song != nullptr && song->wingCues.delayNoteDivision.isNotEmpty())
            ? song->wingCues.delayNoteDivision
            : juce::String("1/4");
    };
    wCbs.onChangeNoteDivision = [this](const juce::String& noteDiv) -> juce::String
    {
        const auto* song = engine.getCurrentSong();
        if (song == nullptr || !song->folder.isDirectory())
            return utf8("Kein Song-Ordner geladen.");
        WingCueTrack track = song->wingCues;
        const juce::File wf = WingCueTrack::getWingFileForSongFolder(song->folder);
        if (wf.existsAsFile())
            WingCueTrack::loadFromFile(wf, track);
        track.delayNoteDivision = noteDiv;
        if (!track.saveToFile(wf))
            return utf8("Fehler beim Speichern von wing.json.");
        wingCueScheduler.setWingCueTrack(!track.isEmpty() ? std::make_shared<WingCueTrack>(track) : nullptr);
        syncWingDelayTempoForCurrentSong();
        if (!engine.isPlaying())
        {
            songLoader.clearCache();
            requestLoadSongFolder(song->folder, engine.getCurrentProgramNumber(), false, currentLoadedPlaylistUid);
        }
        return "Delay-Notenwert gesetzt: " + noteDiv;
    };
    wCbs.onTestDelayNow = [this]() -> juce::String
    {
        const auto* song = engine.getCurrentSong();
        if (song == nullptr || !song->beatMap.isValid())
            return utf8("Keine gültige beats.json für aktuellen Song vorhanden.");
        const double bpm = WingDelayTempoTracker::resolveSongBpmAtPosition(
            song->beatMap, engine.getCurrentPositionSeconds()) * std::max(0.5, engine.getPlaybackSpeed());
        const double ms = WingCueTrack::calculateDelayMs(bpm, song->wingCues.delayNoteDivision);
        if (ms <= 0.0)
            return "Delay-Sync für diesen Song ist deaktiviert (Aus).";
        wingOscClient.sendDelayTimeMs(ms);
        return wingOscClient.getStatus().lastMessage;
    };
    wCbs.onImportFxMidiCurrent = [this]() { return importFxMidiForCurrentSong(); };
    wCbs.onImportFxMidiLibrary = [this](WingOscDialog::BatchProgressFn onProg)
    {
        importFxMidiLibraryAsync(std::move(onProg));
    };
    wCbs.onClearWingCurrent = [this]() { return clearWingForCurrentSong(); };

    WingOscDialog::show(
        this,
        wingOscClient,
        appConfig.data.wingOscEnabled,
        appConfig.data.wingHost,
        appConfig.data.wingPort,
        appConfig.data.wingDelayFxSlot,
        appConfig.data.wingDelayParam,
        appConfig.data.wingBusBoostDb,
        appConfig.data.wingMicBoostAutoEnabled,
        appConfig.data.wingMicBoostDb,
        appConfig.data.wingMicBoostChannels,
        [this](bool enabled,
               const juce::String& host,
               int port,
               int delayFxSlot,
               const juce::String& delayParam,
               float busBoostDb,
               bool micBoostAutoEnabled,
               float micBoostDb,
               const std::array<int, 4>& micBoostChannels)
        {
            appConfig.data.wingOscEnabled = enabled;
            appConfig.data.wingHost = host;
            appConfig.data.wingPort = port;
            appConfig.data.wingDelayFxSlot = delayFxSlot;
            appConfig.data.wingDelayParam = delayParam;
            appConfig.data.wingBusBoostDb = busBoostDb;
            appConfig.data.wingMicBoostAutoEnabled = micBoostAutoEnabled;
            appConfig.data.wingMicBoostDb = micBoostDb;
            appConfig.data.wingMicBoostChannels = micBoostChannels;

            wingOscClient.configure(enabled, host, port, delayFxSlot, delayParam, busBoostDb);
            wingOscClient.configureMicBoost(micBoostAutoEnabled, micBoostDb, micBoostChannels);
            syncWingDelayTempoForCurrentSong();
            updateMicBoostButtonAppearance();
            saveConfiguration();
        },
        std::move(wCbs));
}

bool MainComponent::isMicBoostConfigured() const
{
    if (!appConfig.data.wingOscEnabled)
        return false;
    for (int ch : appConfig.data.wingMicBoostChannels)
    {
        if (ch >= 1 && ch <= 40)
            return true;
    }
    return false;
}

void MainComponent::updateMicBoostButtonAppearance()
{
    const auto st = wingOscClient.getStatus();
    if (!isMicBoostConfigured())
    {
        micBoostBtn.setButtonText("MIC: AUS");
        micBoostBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgPanel);
        micBoostBtn.setColour(juce::TextButton::textColourOffId, StageColours::textMuted);
    }
    else if (st.micBoostError)
    {
        micBoostBtn.setButtonText("MIC: WING-FEHLER!");
        micBoostBtn.setColour(juce::TextButton::buttonColourId, StageColours::stopRed);
        micBoostBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    }
    else if (st.micBoostActive)
    {
        micBoostBtn.setButtonText("ANSAGE +" + juce::String(st.micBoostDb, 1) + " dB");
        micBoostBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber);
        micBoostBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff0f172a));
    }
    else
    {
        micBoostBtn.setButtonText("MIC NORMAL");
        micBoostBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.45f));
        micBoostBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    }
}

void MainComponent::applyMicBoostState(bool active, const juce::String& reason)
{
    bool newState = active;
    const bool ok = wingOscClient.setMicBoostActive(active, &newState);
    const auto st = wingOscClient.getStatus();

    if (ok)
    {
        ShowBlackboxLog::instance().log(
            BlackboxLevel::Info,
            "WING-MIC",
            (newState ? "Ansage-Boost AN (" : "Ansage-Boost AUS (") + reason + ", " + wingOscClient.getMicBoostChannelsSummary() + ")");
    }
    else
    {
        ShowBlackboxLog::instance().log(
            BlackboxLevel::Warning,
            "WING-MIC",
            "Fehler bei " + reason + ": " + st.lastMessage);
    }

    footerStatusText = st.lastMessage;
    updateMicBoostButtonAppearance();
    publishWebFullState();
    repaint();
}

void MainComponent::handleManualToggleMicBoost()
{
    pendingMicBoostActivateAtMs = 0;
    if (!isMicBoostConfigured())
    {
        openWingOscDialog();
        return;
    }

    const bool targetActive = !wingOscClient.getStatus().micBoostActive;
    applyMicBoostState(targetActive, "Manuell");
}

void MainComponent::showMicBoostContextMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, utf8("Automatik aktiv (Song-Start/Stopp)"), true, appConfig.data.wingMicBoostAutoEnabled);
    menu.addItem(2, utf8("Status auf Normal zurücksetzen (ohne Fader zu bewegen)"));
    menu.addSeparator();
    menu.addItem(3, utf8("Behringer WING Einstellungen..."));

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&micBoostBtn),
                       [this](int choice)
    {
        if (choice == 1)
        {
            pendingMicBoostActivateAtMs = 0;
            appConfig.data.wingMicBoostAutoEnabled = !appConfig.data.wingMicBoostAutoEnabled;
            wingOscClient.configureMicBoost(appConfig.data.wingMicBoostAutoEnabled,
                                            appConfig.data.wingMicBoostDb,
                                            appConfig.data.wingMicBoostChannels);
            updateMicBoostButtonAppearance();
            saveConfiguration();
            footerStatusText = appConfig.data.wingMicBoostAutoEnabled
                ? utf8("Ansage-Boost Automatik AKTIVIERT.")
                : utf8("Ansage-Boost Automatik PAUSIERT (nur manuell).");
            repaint();
        }
        else if (choice == 2)
        {
            pendingMicBoostActivateAtMs = 0;
            wingOscClient.resetMicBoostStateWithoutMovingFaders();
            updateMicBoostButtonAppearance();
            publishWebFullState();
            footerStatusText = wingOscClient.getStatus().lastMessage;
            repaint();
        }
        else if (choice == 3)
        {
            openWingOscDialog();
        }
    });
}

} // namespace stage
