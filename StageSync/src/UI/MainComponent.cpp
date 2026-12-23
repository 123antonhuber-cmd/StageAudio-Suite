#include "MainComponent.h"
#include "Core/UsbDriveDetector.h"
#include "DiffPreviewDialog.h"
#include "SourceSettingsDialog.h"

namespace stagesync
{

MainComponent::MainComponent()
    : versionBrowser(config)
{
    setLookAndFeel(&lookAndFeel);

    config.load();
    config.save();

    appTitleLabel.setText("StageSync", juce::dontSendNotification);
    appTitleLabel.setFont(juce::Font(juce::FontOptions(24.0f).withStyle("Bold")));
    appTitleLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
    addAndMakeVisible(appTitleLabel);

    appSubtitleLabel.setText(utf8("Live-System Synchronisation, Versionierung & 3-2-1-Backup"), juce::dontSendNotification);
    appSubtitleLabel.setFont(juce::Font(juce::FontOptions(13.0f)));
    appSubtitleLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(appSubtitleLabel);

    manualBtn.setButtonText(utf8("Handbuch"));
    manualBtn.setTooltip(utf8("Öffnet das StageSync-Handbuch im Browser"));
    manualBtn.onClick = [this]() { openManual(); };
    addAndMakeVisible(manualBtn);

    sourceSettingsBtn.setButtonText(utf8("Quellen & Ordner..."));
    sourceSettingsBtn.onClick = [this]()
    {
        if (jobRunning.load())
            return;
        SourceSettingsDialog::showModal(this, config,
                                        [this](const std::vector<SourceGroup>& newGroups,
                                               const std::map<juce::String, juce::String>& customPcPaths)
        {
            config.sourceGroups = newGroups;
            config.getTarget(TargetKind::BackupPc).customBackupPcGroupPaths = customPcPaths;
            for (auto& t : config.targets)
            {
                for (const auto& g : config.sourceGroups)
                {
                    if (t.enabledGroups.find(g.id) == t.enabledGroups.end())
                        t.enabledGroups[g.id] = (t.kind != TargetKind::BackupPc) || !g.forbidOnBackupPc;
                }
                if (t.kind == TargetKind::BackupPc)
                    t.enabledGroups["host_appconfig"] = false;
            }
            config.save();
            cachedDiffs[0].reset();
            cachedDiffs[1].reset();
            cachedDiffs[2].reset();
            refreshCards();
            appendLog(utf8("Quell-Konfiguration aktualisiert."));
        });
    };
    addAndMakeVisible(sourceSettingsBtn);

    checkAllBtn.setButtonText(utf8("Alle Ziele prüfen"));
    checkAllBtn.setColour(juce::TextButton::buttonColourId, Colours::accentCyan.withAlpha(0.22f));
    checkAllBtn.onClick = [this]() { startCheckAllTargets(); };
    addAndMakeVisible(checkAllBtn);

    syncAllDueBtn.setButtonText(utf8("Alle fälligen syncen..."));
    syncAllDueBtn.setColour(juce::TextButton::buttonColourId, Colours::startBtnBg);
    syncAllDueBtn.setColour(juce::TextButton::textColourOffId, Colours::startBtnText);
    syncAllDueBtn.setTooltip(utf8("Prüft alle erreichbaren Ziele und synchronisiert fällige Ziele gesammelt nach Bestätigung"));
    syncAllDueBtn.onClick = [this]() { startSyncAllDueTargets(); };
    addAndMakeVisible(syncAllDueBtn);

    tabSyncBtn.setButtonText(utf8("1. Übersicht & Synchronisation"));
    tabSyncBtn.onClick = [this]() { switchTab(0); };
    addAndMakeVisible(tabSyncBtn);

    tabVersionsBtn.setButtonText(utf8("2. Versionen & Wiederherstellung"));
    tabVersionsBtn.onClick = [this]() { switchTab(1); };
    addAndMakeVisible(tabVersionsBtn);

    const TargetKind kinds[3] = { TargetKind::BackupPc, TargetKind::UsbSsd, TargetKind::CloudFolder };
    for (size_t i = 0; i < 3; ++i)
    {
        cards[i] = std::make_unique<TargetCardComponent>(kinds[i]);
        auto* card = cards[i].get();

        card->onPathsOrRetentionChanged = [this](TargetKind k, const juce::String& p1, const juce::String& p2, int maxVer, int warnDays)
        {
            auto& t = config.getTarget(k);
            bool changed = false;
            if (t.primaryPath != p1)
            {
                t.primaryPath = p1;
                changed = true;
            }
            if (k == TargetKind::BackupPc && t.secondaryStageLightPath != p2)
            {
                t.secondaryStageLightPath = p2;
                changed = true;
            }
            if (maxVer > 0 && t.maxVersionsToKeep != maxVer)
            {
                t.maxVersionsToKeep = maxVer;
                changed = true;
            }
            if (warnDays >= 0 && t.warnAfterDays != warnDays)
            {
                t.warnAfterDays = warnDays;
                changed = true;
            }
            if (changed)
            {
                if (k == TargetKind::UsbSsd && p1.isNotEmpty())
                {
                    const juce::File f(p1);
                    if (f.isDirectory())
                    {
                        juce::String err;
                        UsbDriveDetector::initializeUsbTargetFolder(f, t.usbVolumeGuid, t.usbRelativeFolder, err);
                    }
                }
                cachedDiffs[static_cast<size_t>(k)].reset();
                config.save();
                refreshCards();
            }
        };

        card->onGroupToggled = [this](TargetKind k, const juce::String& gid, bool enabled)
        {
            auto& t = config.getTarget(k);
            t.enabledGroups[gid] = enabled;
            if (k == TargetKind::BackupPc)
                t.enabledGroups["host_appconfig"] = false;
            cachedDiffs[static_cast<size_t>(k)].reset();
            config.save();
            refreshCards();
        };

        card->onBrowsePrimary = [this](TargetKind k) { browsePrimaryPath(k); };
        card->onBrowseSecondary = [this](TargetKind k) { browseSecondaryPath(k); };
        card->onPreviewDiff = [this](TargetKind k) { startDiffPreview(k, false); };
        card->onSyncNow = [this](TargetKind k) { startDiffPreview(k, true); };
        if (kinds[i] == TargetKind::UsbSsd)
            card->onPullFromUsbToLocal = [this]() { startUsbPullPreview({}); };
        card->onVerifySha256 = [this](TargetKind k) { startVerifySha256(k); };

        addAndMakeVisible(*card);
    }

    versionBrowser.onLogMessage = [this](const juce::String& msg) { appendLog(msg); };
    versionBrowser.onSyncFullSnapshotToLocal = [this](const juce::File& folder) { startUsbPullPreview(folder); };
    addChildComponent(versionBrowser);

    progressPhaseLabel.setText(utf8("Bereit."), juce::dontSendNotification);
    progressPhaseLabel.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
    progressPhaseLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
    addAndMakeVisible(progressPhaseLabel);

    progressFileLabel.setText({}, juce::dontSendNotification);
    progressFileLabel.setFont(juce::Font(juce::FontOptions(11.8f)));
    progressFileLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(progressFileLabel);

    progressBar.setPercentageDisplay(true);
    addAndMakeVisible(progressBar);

    cancelJobBtn.setButtonText(utf8("Abbrechen"));
    cancelJobBtn.setColour(juce::TextButton::buttonColourId, Colours::stopBtnBg);
    cancelJobBtn.setColour(juce::TextButton::textColourOffId, Colours::stopBtnText);
    cancelJobBtn.setEnabled(false);
    cancelJobBtn.onClick = [this]()
    {
        cancelRequested.store(true, std::memory_order_release);
        appendLog(utf8("Abbruch angefordert..."));
    };
    addAndMakeVisible(cancelJobBtn);

    logEditor.setMultiLine(true);
    logEditor.setReadOnly(true);
    logEditor.setScrollbarsShown(true);
    logEditor.setFont(juce::Font(juce::FontOptions(12.0f)));
    addAndMakeVisible(logEditor);

    appendLog(utf8("StageSync gestartet. Konfiguration: ") + config.getConfigFile().getFullPathName());

    switchTab(0);
    refreshCards();
    startTimer(50);

    setSize(1240, 820);
}

MainComponent::~MainComponent()
{
    stopTimer();
    cancelRequested.store(true, std::memory_order_release);
    if (workerThread.joinable())
        workerThread.join();
    setLookAndFeel(nullptr);
}

void MainComponent::joinFinishedWorkerIfNeeded()
{
    if (!jobRunning.load(std::memory_order_acquire) && workerThread.joinable())
        workerThread.join();
}

void MainComponent::switchTab(int tabIdx)
{
    activeTabIndex = tabIdx;
    const bool syncVisible = (tabIdx == 0);
    for (auto& c : cards)
        c->setVisible(syncVisible);
    versionBrowser.setVisible(!syncVisible);

    tabSyncBtn.setColour(juce::TextButton::buttonColourId,
                         syncVisible ? Colours::accentCyan.withAlpha(0.28f) : Colours::bgCard);
    tabVersionsBtn.setColour(juce::TextButton::buttonColourId,
                             !syncVisible ? Colours::accentCyan.withAlpha(0.28f) : Colours::bgCard);

    if (!syncVisible)
        versionBrowser.refreshRuns();

    resized();
    repaint();
}

void MainComponent::appendLog(const juce::String& line)
{
    const juce::String stamped = "[" + juce::Time::getCurrentTime().formatted("%H:%M:%S") + "] " + line;
    if (logEditor.getTotalNumChars() > 0)
        logEditor.moveCaretToEnd();
    logEditor.insertTextAtCaret(stamped + "\n");
}

void MainComponent::openManual()
{
    juce::File searchDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    juce::File manual;
    for (int depth = 0; depth <= 4; ++depth)
    {
        const juce::File candidate = searchDir.getChildFile("docs").getChildFile("StageSync_Handbuch.html");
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
            utf8("Die Datei docs\\StageSync_Handbuch.html wurde im Programmordner nicht gefunden."));
    }
}

void MainComponent::refreshCards()
{
    const bool busy = jobRunning.load(std::memory_order_acquire);
    for (size_t i = 0; i < 3; ++i)
    {
        const DiffPlan* diffPtr = cachedDiffs[i].has_value() ? &(*cachedDiffs[i]) : nullptr;
        const auto health = SyncEngine::evaluateTargetHealth(config.targets[i], diffPtr);
        cards[i]->updateFromState(config.targets[i], config.sourceGroups, health, busy);
    }

    sourceSettingsBtn.setEnabled(!busy);
    checkAllBtn.setEnabled(!busy);
    syncAllDueBtn.setEnabled(!busy);
    cancelJobBtn.setEnabled(busy);
}

void MainComponent::browsePrimaryPath(TargetKind kind)
{
    if (jobRunning.load())
        return;

    auto& t = config.getTarget(kind);
    const juce::String title = (kind == TargetKind::BackupPc)
        ? utf8("Stageplayer-Ordner auf Backup-PC wählen")
        : (kind == TargetKind::UsbSsd)
            ? utf8("Backup-Ordner auf externer USB-SSD wählen / anlegen")
            : utf8("Lokalen Cloud-Backup-Ordner wählen");

    activeChooser = std::make_shared<juce::FileChooser>(title, juce::File(t.primaryPath));
    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    activeChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                               [safeThis, kind](const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        const juce::File chosen = fc.getResult();
        if (chosen == juce::File())
            return;

        auto& target = safeThis->config.getTarget(kind);
        target.primaryPath = chosen.getFullPathName();

        if (kind == TargetKind::UsbSsd)
        {
            juce::String err;
            target.usbVolumeGuid.clear();
            if (!UsbDriveDetector::initializeUsbTargetFolder(chosen, target.usbVolumeGuid, target.usbRelativeFolder, err))
            {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       utf8("USB-SSD Einrichtung"), err);
            }
            else
            {
                safeThis->appendLog(utf8("USB-SSD initialisiert: ") + chosen.getFullPathName()
                                    + " (GUID: " + target.usbVolumeGuid + ")");
            }
        }
        else
        {
            safeThis->appendLog(target.displayName + utf8(" Ziel gesetzt: ") + chosen.getFullPathName());
        }

        safeThis->cachedDiffs[static_cast<size_t>(kind)].reset();
        safeThis->config.save();
        safeThis->refreshCards();
    });
}

void MainComponent::browseSecondaryPath(TargetKind kind)
{
    if (jobRunning.load() || kind != TargetKind::BackupPc)
        return;

    auto& t = config.getTarget(kind);
    activeChooser = std::make_shared<juce::FileChooser>(
        utf8("StageLight-Config Zielordner auf Backup-PC wählen"),
        juce::File(t.secondaryStageLightPath));
    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    activeChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                               [safeThis](const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;
        const juce::File chosen = fc.getResult();
        if (chosen == juce::File())
            return;

        safeThis->config.getTarget(TargetKind::BackupPc).secondaryStageLightPath = chosen.getFullPathName();
        safeThis->cachedDiffs[0].reset();
        safeThis->config.save();
        safeThis->refreshCards();
        safeThis->appendLog(utf8("Backup-PC StageLight-Ziel gesetzt: ") + chosen.getFullPathName());
    });
}

void MainComponent::startCheckAllTargets()
{
    if (jobRunning.load())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    const auto targetsCopy = config.targets;

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();
    appendLog(utf8("Prüfe alle Ziele..."));

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, groupsCopy, targetsCopy]()
    {
        std::array<std::optional<DiffPlan>, 3> results;
        for (size_t i = 0; i < 3; ++i)
        {
            if (cancelRequested.load(std::memory_order_acquire))
                break;

            const auto health = SyncEngine::evaluateTargetHealth(targetsCopy[i], nullptr);
            if (health.state == AmpelState::Unconfigured || health.state == AmpelState::Offline)
                continue;

            auto plan = SyncEngine::computeDiffPlan(groupsCopy, targetsCopy[i], &cancelRequested,
                [this](const SyncProgress& p)
                {
                    std::lock_guard<std::mutex> lock(progressMutex);
                    sharedProgress = p;
                });
            results[i] = std::move(plan);
        }

        juce::MessageManager::callAsync([safeThis, results]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(utf8("Prüfung abgeschlossen."), juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);

            for (size_t i = 0; i < 3; ++i)
            {
                if (results[i].has_value())
                {
                    safeThis->cachedDiffs[i] = results[i];
                    const auto& p = *results[i];
                    if (p.ok)
                    {
                        safeThis->appendLog(safeThis->config.targets[i].displayName + ": +" + juce::String(p.addedCount)
                                            + utf8(" neu, ~") + juce::String(p.modifiedCount)
                                            + utf8(" geändert, -") + juce::String(p.deletedCount) + utf8(" gelöscht"));
                    }
                    else
                    {
                        safeThis->appendLog(safeThis->config.targets[i].displayName + ": " + p.errorMessage);
                    }
                }
            }
            safeThis->refreshCards();
        });
    });
}

void MainComponent::startSyncAllDueTargets()
{
    if (jobRunning.load())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    const auto targetsCopy = config.targets;

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();
    appendLog(utf8("Prüfe erreichbare Ziele für Sammel-Sync..."));

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, groupsCopy, targetsCopy]()
    {
        std::array<std::optional<DiffPlan>, 3> results;
        for (size_t i = 0; i < 3; ++i)
        {
            if (cancelRequested.load(std::memory_order_acquire))
                break;

            const auto health = SyncEngine::evaluateTargetHealth(targetsCopy[i], nullptr);
            if (health.state == AmpelState::Unconfigured || health.state == AmpelState::Offline)
                continue;

            results[i] = SyncEngine::computeDiffPlan(groupsCopy, targetsCopy[i], &cancelRequested,
                [this](const SyncProgress& p)
                {
                    std::lock_guard<std::mutex> lock(progressMutex);
                    sharedProgress = p;
                });
        }

        juce::MessageManager::callAsync([safeThis, results]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(utf8("Bereit."), juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);

            std::vector<TargetKind> dueKinds;
            juce::String summaryLines;
            for (size_t i = 0; i < 3; ++i)
            {
                if (!results[i].has_value())
                    continue;
                safeThis->cachedDiffs[i] = results[i];
                const auto& p = *results[i];
                if (p.ok && p.hasChanges())
                {
                    dueKinds.push_back(static_cast<TargetKind>(i));
                    summaryLines += "• " + safeThis->config.targets[i].displayName + ": +"
                        + juce::String(p.addedCount) + utf8(" neu, ~")
                        + juce::String(p.modifiedCount) + utf8(" geändert, -")
                        + juce::String(p.deletedCount) + utf8(" gelöscht (")
                        + formatByteSize(p.bytesToCopy) + ")\n";
                }
            }
            safeThis->refreshCards();

            if (dueKinds.empty())
            {
                juce::AlertWindow::showMessageBoxAsync(
                    juce::MessageBoxIconType::InfoIcon,
                    utf8("Alle fälligen Ziele synchronisieren"),
                    utf8("Alle erreichbaren Ziele sind bereits 100 % synchron."));
                return;
            }

            auto* aw = new juce::AlertWindow(
                utf8("Fällige Ziele synchronisieren?"),
                utf8("Folgende erreichbare Ziele haben ausstehende Änderungen:\n\n") + summaryLines,
                juce::MessageBoxIconType::QuestionIcon,
                safeThis);
            aw->addTextEditor("note", "", utf8("Gemeinsame Versions-Notiz (optional, z. B. Nach Probe):"));
            aw->addButton(utf8("Alle fälligen synchronisieren"), 1, juce::KeyPress(juce::KeyPress::returnKey));
            aw->addButton(utf8("Abbrechen"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
            aw->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, aw, dueKinds](int rc)
            {
                const juce::String note = (rc == 1) ? aw->getTextEditorContents("note").trim() : juce::String();
                delete aw;
                if (rc == 1 && safeThis != nullptr)
                    safeThis->executeBatchSync(dueKinds, note);
            }), false);
        });
    });
}

void MainComponent::executeBatchSync(const std::vector<TargetKind>& kindsToSync, const juce::String& userNote)
{
    if (jobRunning.load() || kindsToSync.empty())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    auto targetsCopy = config.targets;

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();
    appendLog(utf8("Starte Sammel-Synchronisation..."));

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, kindsToSync, groupsCopy, targetsCopy, userNote]() mutable
    {
        std::vector<std::pair<TargetKind, SyncResult>> batchResults;
        for (TargetKind k : kindsToSync)
        {
            if (cancelRequested.load(std::memory_order_acquire))
                break;
            auto& tgt = targetsCopy[static_cast<size_t>(k)];
            auto res = SyncEngine::executeSync(groupsCopy, tgt, userNote, &cancelRequested,
                [this](const SyncProgress& p)
                {
                    std::lock_guard<std::mutex> lock(progressMutex);
                    sharedProgress = p;
                });
            batchResults.push_back({ k, res });
        }

        juce::MessageManager::callAsync([safeThis, targetsCopy, batchResults]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(utf8("Sammel-Sync abgeschlossen."), juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);

            juce::String errSummary;
            for (const auto& [k, res] : batchResults)
            {
                const size_t idx = static_cast<size_t>(k);
                const auto& tgt = targetsCopy[idx];
                if (res.ok)
                {
                    safeThis->config.getTarget(k) = tgt;
                    safeThis->cachedDiffs[idx] = DiffPlan {
                        k, tgt.primaryPath, true, {}, {}, {}, 0, 0, 0,
                        res.totalMirroredFiles, res.totalMirroredBytes, 0
                    };
                    safeThis->appendLog(tgt.displayName + " OK (" + res.runId + "): "
                                        + juce::String(res.copiedFiles) + utf8(" kopiert, ")
                                        + juce::String(res.hardlinkedFiles) + " Hardlinks.");
                }
                else
                {
                    safeThis->appendLog(tgt.displayName + " FEHLER: " + res.errorMessage);
                    errSummary += tgt.displayName + ": " + res.errorMessage + "\n";
                }
            }
            safeThis->config.save();
            if (safeThis->activeTabIndex == 1)
                safeThis->versionBrowser.refreshRuns();
            safeThis->refreshCards();

            if (errSummary.isNotEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       utf8("Sammel-Sync Hinweise"), errSummary);
            }
        });
    });
}

void MainComponent::startDiffPreview(TargetKind kind, bool syncActionMode)
{
    if (jobRunning.load())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    const auto targetCopy = config.getTarget(kind);

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, kind, syncActionMode, groupsCopy, targetCopy]()
    {
        auto plan = SyncEngine::computeDiffPlan(groupsCopy, targetCopy, &cancelRequested,
            [this](const SyncProgress& p)
            {
                std::lock_guard<std::mutex> lock(progressMutex);
                sharedProgress = p;
            });

        juce::MessageManager::callAsync([safeThis, kind, syncActionMode, targetCopy, plan]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(utf8("Bereit."), juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);

            if (!plan.ok)
            {
                safeThis->refreshCards();
                safeThis->appendLog(targetCopy.displayName + " – " + plan.errorMessage);
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       targetCopy.displayName, plan.errorMessage);
                return;
            }

            safeThis->cachedDiffs[static_cast<size_t>(kind)] = plan;
            safeThis->refreshCards();

            DiffPreviewDialog::showModal(safeThis, targetCopy.displayName, plan, syncActionMode,
                                         [safeThis, kind](const juce::String& note)
            {
                if (safeThis != nullptr)
                    safeThis->startExecuteSync(kind, note);
            });
        });
    });
}

void MainComponent::startExecuteSync(TargetKind kind, const juce::String& userNote)
{
    if (jobRunning.load())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    auto targetCopy = config.getTarget(kind);

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();
    appendLog(utf8("Starte Synchronisation für ") + targetCopy.displayName + "...");

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, kind, groupsCopy, targetCopy, userNote]() mutable
    {
        auto res = SyncEngine::executeSync(groupsCopy, targetCopy, userNote, &cancelRequested,
            [this](const SyncProgress& p)
            {
                std::lock_guard<std::mutex> lock(progressMutex);
                sharedProgress = p;
            });

        juce::MessageManager::callAsync([safeThis, kind, targetCopy, res]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(res.ok ? utf8("Synchronisation abgeschlossen.") : utf8("Fehler."),
                                                 juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);

            if (res.ok)
            {
                safeThis->config.getTarget(kind) = targetCopy;
                safeThis->config.save();
                safeThis->cachedDiffs[static_cast<size_t>(kind)] = DiffPlan {
                    kind, targetCopy.primaryPath, true, {}, {}, {}, 0, 0, 0,
                    res.totalMirroredFiles, res.totalMirroredBytes, 0
                };

                const juce::String summary =
                    targetCopy.displayName + " OK (" + res.runId + "): "
                    + juce::String(res.copiedFiles) + utf8(" kopiert (") + formatByteSize(res.copiedBytes) + "), "
                    + juce::String(res.hardlinkedFiles) + " Hardlinks, "
                    + juce::String(res.archivedOldFiles) + utf8(" archiviert, ")
                    + juce::String(res.deletedFiles) + utf8(" gelöscht, ")
                    + juce::String(res.prunedVersions) + utf8(" alte Versionen bereinigt.");
                safeThis->appendLog(summary);

                if (safeThis->activeTabIndex == 1)
                    safeThis->versionBrowser.refreshRuns();
            }
            else
            {
                safeThis->appendLog(targetCopy.displayName + " FEHLER: " + res.errorMessage);
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       utf8("Synchronisation fehlgeschlagen"), res.errorMessage);
            }
            safeThis->refreshCards();
        });
    });
}

void MainComponent::startUsbPullPreview(const juce::File& explicitSnapshotDir)
{
    if (jobRunning.load())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    const auto usbTargetCopy = config.getTarget(TargetKind::UsbSsd);

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();
    appendLog(utf8("Prüfe USB-Snapshot für Import auf diesen PC..."));

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, groupsCopy, usbTargetCopy, explicitSnapshotDir]()
    {
        auto plan = SyncEngine::computeUsbPullDiffPlan(groupsCopy, usbTargetCopy, explicitSnapshotDir, &cancelRequested,
            [this](const SyncProgress& p)
            {
                std::lock_guard<std::mutex> lock(progressMutex);
                sharedProgress = p;
            });

        juce::File discoveredUsbRoot;
        juce::String discoveredGuid;
        if (plan.ok && usbTargetCopy.usbVolumeGuid.trim().isEmpty())
        {
            const juce::File candidateRoot = juce::File(plan.resolvedTargetRoot).getParentDirectory().getParentDirectory();
            const juce::String guid = UsbDriveDetector::readTargetGuidFromFolder(candidateRoot);
            if (guid.isNotEmpty())
            {
                discoveredUsbRoot = candidateRoot;
                discoveredGuid = guid;
            }
        }

        juce::MessageManager::callAsync([safeThis, plan, discoveredUsbRoot, discoveredGuid]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(utf8("Bereit."), juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);

            if (!plan.ok)
            {
                safeThis->refreshCards();
                safeThis->appendLog(utf8("USB → Dieser PC: ") + plan.errorMessage);
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       utf8("USB → Dieser PC"), plan.errorMessage);
                return;
            }

            if (discoveredGuid.isNotEmpty()
                && safeThis->config.getTarget(TargetKind::UsbSsd).usbVolumeGuid.trim().isEmpty())
            {
                auto& usbTarget = safeThis->config.getTarget(TargetKind::UsbSsd);
                usbTarget.primaryPath = discoveredUsbRoot.getFullPathName();
                usbTarget.usbVolumeGuid = discoveredGuid;
                if (usbTarget.usbRelativeFolder.trim().isEmpty())
                    usbTarget.usbRelativeFolder = discoveredUsbRoot.getFileName();
                safeThis->config.save();
                safeThis->appendLog(utf8("StageSync USB-Medium automatisch erkannt: ") + discoveredUsbRoot.getFullPathName());
            }

            safeThis->refreshCards();

            const juce::File snapshotDir(plan.resolvedTargetRoot);
            const juce::String title = utf8("USB → Dieser PC (Snapshot ") + snapshotDir.getFileName() + ")";
            DiffPreviewDialog::showModal(safeThis, title, plan, true,
                                         [safeThis, snapshotDir](const juce::String& note)
            {
                if (safeThis != nullptr)
                    safeThis->startExecuteUsbPull(snapshotDir, note);
            }, utf8("Auf diesen PC einspielen"));
        });
    });
}

void MainComponent::startExecuteUsbPull(const juce::File& snapshotDir, const juce::String& userNote)
{
    if (jobRunning.load())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    const auto usbTargetCopy = config.getTarget(TargetKind::UsbSsd);

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();
    appendLog(utf8("Starte USB → Dieser PC Synchronisation aus Snapshot ") + snapshotDir.getFileName() + "...");

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, groupsCopy, usbTargetCopy, snapshotDir, userNote]()
    {
        auto res = SyncEngine::executeUsbPullToLocalPc(groupsCopy,
                                                       usbTargetCopy,
                                                       snapshotDir,
                                                       userNote,
                                                       SyncEngine::getDefaultRestoreSafetyBackupDir(),
                                                       &cancelRequested,
            [this](const SyncProgress& p)
            {
                std::lock_guard<std::mutex> lock(progressMutex);
                sharedProgress = p;
            });

        juce::MessageManager::callAsync([safeThis, snapshotDir, res]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(res.ok ? utf8("USB-Import abgeschlossen.") : utf8("Fehler."),
                                                 juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);

            if (res.ok)
            {
                safeThis->cachedDiffs[static_cast<size_t>(TargetKind::UsbSsd)].reset();
                const juce::String summary =
                    utf8("USB → Dieser PC OK (") + snapshotDir.getFileName() + "): "
                    + juce::String(res.copiedFiles) + utf8(" kopiert (") + formatByteSize(res.copiedBytes) + "), "
                    + juce::String(res.archivedOldFiles) + utf8(" in RestoreSafetyBackup gesichert, ")
                    + juce::String(res.deletedFiles) + utf8(" gelöscht.");
                safeThis->appendLog(summary);

                juce::String boxMsg = utf8("Der Snapshot \"") + snapshotDir.getFileName() + utf8("\" wurde erfolgreich auf diesen PC eingespielt.\n\n")
                    + utf8("Kopiert: ") + juce::String(res.copiedFiles) + " (" + formatByteSize(res.copiedBytes) + ")\n"
                    + utf8("Vorherige Dateien gesichert: ") + juce::String(res.archivedOldFiles) + "\n"
                    + utf8("Gelöscht: ") + juce::String(res.deletedFiles) + "\n\n"
                    + utf8("Deine lokale StagePlayerPro App-Config (Audio-/Hardware-Routing & Redundanz-Rolle) blieb unangetastet.");
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                                                       utf8("USB-Synchronisation abgeschlossen"),
                                                       boxMsg);
            }
            else
            {
                safeThis->appendLog(utf8("USB → Dieser PC FEHLER: ") + res.errorMessage);
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                       utf8("USB-Synchronisation fehlgeschlagen"),
                                                       res.errorMessage);
            }
            safeThis->refreshCards();
        });
    });
}

void MainComponent::startVerifySha256(TargetKind kind)
{
    if (jobRunning.load())
        return;
    joinFinishedWorkerIfNeeded();

    const auto groupsCopy = config.sourceGroups;
    const auto targetCopy = config.getTarget(kind);

    cancelRequested.store(false, std::memory_order_release);
    jobRunning.store(true, std::memory_order_release);
    refreshCards();
    appendLog(utf8("Starte SHA-256 Tiefenprüfung für ") + targetCopy.displayName + "...");

    auto safeThis = juce::Component::SafePointer<MainComponent>(this);
    workerThread = std::thread([this, safeThis, groupsCopy, targetCopy]()
    {
        auto vr = SyncEngine::verifyTargetSha256(groupsCopy, targetCopy, &cancelRequested,
            [this](const SyncProgress& p)
            {
                std::lock_guard<std::mutex> lock(progressMutex);
                sharedProgress = p;
            });

        juce::MessageManager::callAsync([safeThis, targetCopy, vr]()
        {
            if (safeThis == nullptr)
                return;
            safeThis->jobRunning.store(false, std::memory_order_release);
            safeThis->progressBarValue = 0.0;
            safeThis->progressPhaseLabel.setText(utf8("SHA-256 Prüfung beendet."), juce::dontSendNotification);
            safeThis->progressFileLabel.setText({}, juce::dontSendNotification);
            safeThis->refreshCards();

            if (vr.cancelled)
            {
                safeThis->appendLog(utf8("SHA-256 Prüfung abgebrochen."));
                return;
            }

            juce::String msg = targetCopy.displayName + "\n\n"
                + utf8("Geprüfte Dateien: ") + juce::String(vr.checkedFiles) + "\n"
                + utf8("Fehlende Dateien: ") + juce::String(vr.missingFiles) + "\n"
                + utf8("Abweichende Prüfsummen: ") + juce::String(vr.mismatchedFiles);

            if (!vr.errorDetails.isEmpty())
                msg += "\n\n" + vr.errorDetails.joinIntoString("\n");

            safeThis->appendLog(targetCopy.displayName + (vr.ok ? " SHA-256 OK (" : " SHA-256 FEHLER (")
                                + juce::String(vr.checkedFiles) + utf8(" geprüft, ")
                                + juce::String(vr.mismatchedFiles) + " defekt, "
                                + juce::String(vr.missingFiles) + " fehlend)");

            juce::AlertWindow::showMessageBoxAsync(
                vr.ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                vr.ok ? utf8("SHA-256 Prüfung erfolgreich") : utf8("SHA-256 Abweichungen gefunden"),
                msg);
        });
    });
}

void MainComponent::timerCallback()
{
    if (jobRunning.load(std::memory_order_acquire))
    {
        SyncProgress p;
        {
            std::lock_guard<std::mutex> lock(progressMutex);
            p = sharedProgress;
        }
        progressBarValue = p.fraction;
        progressPhaseLabel.setText(p.phaseText, juce::dontSendNotification);
        progressFileLabel.setText(p.currentFile, juce::dontSendNotification);
        return;
    }

    joinFinishedWorkerIfNeeded();

    if (++slowPollCounter >= 60) // ~3s
    {
        slowPollCounter = 0;
        if (activeTabIndex == 0)
            refreshCards();
    }
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(Colours::bgMain);
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced(14);

    auto header = area.removeFromTop(48);
    syncAllDueBtn.setBounds(header.removeFromRight(175).reduced(0, 6));
    header.removeFromRight(8);
    checkAllBtn.setBounds(header.removeFromRight(140).reduced(0, 6));
    header.removeFromRight(8);
    sourceSettingsBtn.setBounds(header.removeFromRight(150).reduced(0, 6));
    header.removeFromRight(8);
    manualBtn.setBounds(header.removeFromRight(98).reduced(0, 6));
    header.removeFromRight(12);

    appTitleLabel.setBounds(header.removeFromTop(26));
    appSubtitleLabel.setBounds(header);

    area.removeFromTop(8);
    auto tabRow = area.removeFromTop(30);
    tabSyncBtn.setBounds(tabRow.removeFromLeft(250));
    tabRow.removeFromLeft(8);
    tabVersionsBtn.setBounds(tabRow.removeFromLeft(270));
    area.removeFromTop(10);

    auto bottomPanel = area.removeFromBottom(128);
    auto progRow = bottomPanel.removeFromTop(26);
    cancelJobBtn.setBounds(progRow.removeFromRight(110));
    progRow.removeFromRight(8);
    progressBar.setBounds(progRow.removeFromRight(240));
    progRow.removeFromRight(10);
    progressPhaseLabel.setBounds(progRow.removeFromLeft(220));
    progressFileLabel.setBounds(progRow);

    bottomPanel.removeFromTop(6);
    logEditor.setBounds(bottomPanel);
    area.removeFromBottom(10);

    if (activeTabIndex == 0)
    {
        const int gap = 12;
        const int cardW = (area.getWidth() - gap * 2) / 3;
        cards[0]->setBounds(area.removeFromLeft(cardW));
        area.removeFromLeft(gap);
        cards[1]->setBounds(area.removeFromLeft(cardW));
        area.removeFromLeft(gap);
        cards[2]->setBounds(area);
    }
    else
    {
        versionBrowser.setBounds(area);
    }
}

} // namespace stagesync
