#include "TargetCardComponent.h"
#include "StageSyncLookAndFeel.h"

namespace stagesync
{

TargetCardComponent::TargetCardComponent(TargetKind kind)
    : targetKind(kind)
{
    titleLabel.setFont(juce::Font(juce::FontOptions(17.0f).withStyle("Bold")));
    titleLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
    addAndMakeVisible(titleLabel);

    subtitleLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    subtitleLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(subtitleLabel);

    statusHeadlineLabel.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));
    addAndMakeVisible(statusHeadlineLabel);

    statusDetailLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    statusDetailLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    statusDetailLabel.setMinimumHorizontalScale(0.85f);
    addAndMakeVisible(statusDetailLabel);

    specialBadgeLabel.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
    specialBadgeLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(specialBadgeLabel);

    primaryPathLabel.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
    primaryPathLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(primaryPathLabel);

    primaryPathEditor.setReadOnly(false);
    primaryPathEditor.setFont(juce::Font(juce::FontOptions(12.5f)));
    primaryPathEditor.onReturnKey = [this]()
    {
        if (onPathsOrRetentionChanged)
        {
            const int wId = warnCombo.getSelectedId();
            onPathsOrRetentionChanged(targetKind, primaryPathEditor.getText().trim(), secondaryPathEditor.getText().trim(),
                                      retentionCombo.getSelectedId(), (wId == 9999) ? 0 : wId);
        }
    };
    primaryPathEditor.onFocusLost = [this]()
    {
        if (onPathsOrRetentionChanged)
        {
            const int wId = warnCombo.getSelectedId();
            onPathsOrRetentionChanged(targetKind, primaryPathEditor.getText().trim(), secondaryPathEditor.getText().trim(),
                                      retentionCombo.getSelectedId(), (wId == 9999) ? 0 : wId);
        }
    };
    addAndMakeVisible(primaryPathEditor);

    primaryBrowseBtn.setButtonText(targetKind == TargetKind::UsbSsd ? utf8("Wählen / Init...") : utf8("Wählen..."));
    primaryBrowseBtn.onClick = [this]()
    {
        if (onBrowsePrimary)
            onBrowsePrimary(targetKind);
    };
    addAndMakeVisible(primaryBrowseBtn);

    if (targetKind == TargetKind::BackupPc)
    {
        titleLabel.setText(utf8("1. Backup-PC (LAN / Freigabe)"), juce::dontSendNotification);
        subtitleLabel.setText(utf8("1:1 Live-Spiegel + _StageSync_History"), juce::dontSendNotification);
        primaryPathLabel.setText(utf8("Stageplayer-Zielordner (z. B. \\\\BACKUP-PC\\Live System\\Stageplayer)"), juce::dontSendNotification);

        secondaryPathLabel.setText(utf8("StageLight-Config Ziel (optional, z. B. \\\\BACKUP-PC\\StageLight\\config)"), juce::dontSendNotification);
        secondaryPathLabel.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
        secondaryPathLabel.setColour(juce::Label::textColourId, Colours::textMuted);
        addAndMakeVisible(secondaryPathLabel);

        secondaryPathEditor.setFont(juce::Font(juce::FontOptions(12.5f)));
        secondaryPathEditor.onReturnKey = [this]()
        {
            if (onPathsOrRetentionChanged)
            {
                const int wId = warnCombo.getSelectedId();
                onPathsOrRetentionChanged(targetKind, primaryPathEditor.getText().trim(), secondaryPathEditor.getText().trim(),
                                          retentionCombo.getSelectedId(), (wId == 9999) ? 0 : wId);
            }
        };
        secondaryPathEditor.onFocusLost = [this]()
        {
            if (onPathsOrRetentionChanged)
            {
                const int wId = warnCombo.getSelectedId();
                onPathsOrRetentionChanged(targetKind, primaryPathEditor.getText().trim(), secondaryPathEditor.getText().trim(),
                                          retentionCombo.getSelectedId(), (wId == 9999) ? 0 : wId);
            }
        };
        addAndMakeVisible(secondaryPathEditor);

        secondaryBrowseBtn.setButtonText(utf8("Wählen..."));
        secondaryBrowseBtn.onClick = [this]()
        {
            if (onBrowseSecondary)
                onBrowseSecondary(targetKind);
        };
        addAndMakeVisible(secondaryBrowseBtn);

        syncBtn.setButtonText(utf8("Jetzt synchronisieren..."));
    }
    else if (targetKind == TargetKind::UsbSsd)
    {
        titleLabel.setText(utf8("2. Externe USB-SSD"), juce::dontSendNotification);
        subtitleLabel.setText(utf8("NTFS Hardlink-Snapshots (0 Byte für Unverändertes)"), juce::dontSendNotification);
        primaryPathLabel.setText(utf8("Backup-Ordner auf USB-SSD (auto-erkannt per GUID)"), juce::dontSendNotification);
        syncBtn.setButtonText(utf8("Snapshot erstellen..."));

        usbPullBtn.setButtonText(utf8("Vom USB auf diesen PC syncen..."));
        usbPullBtn.setTooltip(utf8("Aktualisiert diesen PC (z. B. Backup-PC) mit dem neuesten Snapshot vom USB-Medium – inkl. Diff-Vorschau, Sicherheitsbackup & Schutz der lokalen Audio-/Hardware-Config"));
        usbPullBtn.setColour(juce::TextButton::buttonColourId, Colours::accentCyan.withAlpha(0.26f));
        usbPullBtn.onClick = [this]()
        {
            if (onPullFromUsbToLocal)
                onPullFromUsbToLocal();
        };
        addAndMakeVisible(usbPullBtn);
    }
    else
    {
        titleLabel.setText(utf8("3. Cloud-Ordner"), juce::dontSendNotification);
        subtitleLabel.setText(utf8("Current\\ + History\\ (OneDrive / Google Drive / Dropbox)"), juce::dontSendNotification);
        primaryPathLabel.setText(utf8("Lokaler Cloud-Backup-Ordner"), juce::dontSendNotification);
        syncBtn.setButtonText(utf8("In Cloud-Ordner sichern..."));
    }

    groupsHeaderLabel.setText(utf8("Enthaltene Datenpakete:"), juce::dontSendNotification);
    groupsHeaderLabel.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
    groupsHeaderLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(groupsHeaderLabel);

    groupsViewport.setViewedComponent(&groupsContent, false);
    groupsViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(groupsViewport);

    retentionLabel.setText(targetKind == TargetKind::UsbSsd ? utf8("Max. Snapshots:") : utf8("Max. Historie:"), juce::dontSendNotification);
    retentionLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    retentionLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(retentionLabel);

    for (int count : { 5, 10, 15, 20, 30, 50 })
        retentionCombo.addItem(juce::String(count) + utf8(" Versionen"), count);
    retentionCombo.onChange = [this]()
    {
        if (onPathsOrRetentionChanged)
        {
            const int wId = warnCombo.getSelectedId();
            onPathsOrRetentionChanged(targetKind, primaryPathEditor.getText().trim(), secondaryPathEditor.getText().trim(),
                                      retentionCombo.getSelectedId(), (wId == 9999) ? 0 : wId);
        }
    };
    addAndMakeVisible(retentionCombo);

    warnLabel.setText(utf8("Warnung nach:"), juce::dontSendNotification);
    warnLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    warnLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(warnLabel);

    for (int days : { 3, 7, 14, 30 })
        warnCombo.addItem(juce::String(days) + " Tage", days);
    warnCombo.addItem("Aus", 9999);
    warnCombo.onChange = [this]()
    {
        if (onPathsOrRetentionChanged)
        {
            const int wId = warnCombo.getSelectedId();
            onPathsOrRetentionChanged(targetKind, primaryPathEditor.getText().trim(), secondaryPathEditor.getText().trim(),
                                      retentionCombo.getSelectedId(), (wId == 9999) ? 0 : wId);
        }
    };
    addAndMakeVisible(warnCombo);

    previewBtn.setButtonText(utf8("Vorschau (Diff)"));
    previewBtn.onClick = [this]()
    {
        if (onPreviewDiff)
            onPreviewDiff(targetKind);
    };
    addAndMakeVisible(previewBtn);

    syncBtn.setColour(juce::TextButton::buttonColourId, Colours::startBtnBg);
    syncBtn.setColour(juce::TextButton::textColourOffId, Colours::startBtnText);
    syncBtn.onClick = [this]()
    {
        if (onSyncNow)
            onSyncNow(targetKind);
    };
    addAndMakeVisible(syncBtn);

    verifyBtn.setButtonText(utf8("SHA-256 Prüfen"));
    verifyBtn.onClick = [this]()
    {
        if (onVerifySha256)
            onVerifySha256(targetKind);
    };
    addAndMakeVisible(verifyBtn);
}

juce::Colour TargetCardComponent::getAmpelColour(AmpelState s) const noexcept
{
    switch (s)
    {
        case AmpelState::Unconfigured: return Colours::offlineSlate;
        case AmpelState::Offline:      return Colours::offlineSlate;
        case AmpelState::GreenOk:      return Colours::startGreen;
        case AmpelState::AmberWarning: return Colours::warningAmber;
        case AmpelState::RedError:     return Colours::stopRed;
    }
    return Colours::offlineSlate;
}

void TargetCardComponent::rebuildGroupToggles(const TargetConfig& target, const std::vector<SourceGroup>& groups)
{
    bool needsRebuild = (groupRows.size() != groups.size());
    if (!needsRebuild)
    {
        for (size_t i = 0; i < groups.size(); ++i)
        {
            if (groupRows[i].groupId != groups[i].id)
            {
                needsRebuild = true;
                break;
            }
        }
    }

    if (needsRebuild)
    {
        groupRows.clear();
        groupsContent.removeAllChildren();

        for (const auto& g : groups)
        {
            GroupToggleRow row;
            row.groupId = g.id;
            row.toggle = std::make_unique<juce::ToggleButton>();
            const juce::String gid = g.id;
            auto* rawToggle = row.toggle.get();
            row.toggle->onClick = [this, gid, rawToggle]()
            {
                if (onGroupToggled)
                    onGroupToggled(targetKind, gid, rawToggle->getToggleState());
            };
            groupsContent.addAndMakeVisible(*row.toggle);
            groupRows.push_back(std::move(row));
        }
    }

    for (size_t i = 0; i < groups.size(); ++i)
    {
        const auto& g = groups[i];
        auto* btn = groupRows[i].toggle.get();
        if (targetKind == TargetKind::BackupPc && g.forbidOnBackupPc)
        {
            btn->setButtonText(g.displayName + utf8(" [Aus – schützt Backup-Rolle]"));
            btn->setToggleState(false, juce::dontSendNotification);
            btn->setEnabled(false);
        }
        else
        {
            btn->setButtonText(g.displayName);
            btn->setToggleState(target.isGroupEnabled(g.id), juce::dontSendNotification);
            btn->setEnabled(!isBusy);
        }
    }

    const int rowH = 26;
    const int contentW = std::max(100, groupsViewport.getMaximumVisibleWidth());
    const int totalH = std::max(40, static_cast<int>(groupRows.size()) * rowH);
    groupsContent.setSize(contentW, totalH);
    for (size_t i = 0; i < groupRows.size(); ++i)
        groupRows[i].toggle->setBounds(0, static_cast<int>(i) * rowH, contentW, rowH);
}

void TargetCardComponent::updateFromState(const TargetConfig& target,
                                          const std::vector<SourceGroup>& groups,
                                          const TargetHealthInfo& health,
                                          bool busy)
{
    currentHealth = health;
    isBusy = busy;

    statusHeadlineLabel.setText(health.headline, juce::dontSendNotification);
    statusHeadlineLabel.setColour(juce::Label::textColourId, getAmpelColour(health.state));
    statusDetailLabel.setText(health.detail, juce::dontSendNotification);

    if (!primaryPathEditor.hasKeyboardFocus(true))
    {
        const juce::String pathToShow = (targetKind == TargetKind::UsbSsd && health.resolvedPath.isDirectory())
            ? health.resolvedPath.getFullPathName()
            : target.primaryPath;
        primaryPathEditor.setText(pathToShow, juce::dontSendNotification);
    }

    if (targetKind == TargetKind::BackupPc && !secondaryPathEditor.hasKeyboardFocus(true))
        secondaryPathEditor.setText(target.secondaryStageLightPath, juce::dontSendNotification);

    if (targetKind == TargetKind::BackupPc)
    {
        specialBadgeLabel.setText(utf8("Backup-PC App-Config & Redundanz-Rolle bleiben geschützt"), juce::dontSendNotification);
        specialBadgeLabel.setColour(juce::Label::textColourId, Colours::accentCyan);
    }
    else if (targetKind == TargetKind::UsbSsd)
    {
        if (health.resolvedPath.isDirectory())
        {
            const juce::String root = health.resolvedPath.getFullPathName().substring(0, 2);
            specialBadgeLabel.setText(utf8("Auto-Erkennung: Verbunden auf Laufwerk ") + root, juce::dontSendNotification);
            specialBadgeLabel.setColour(juce::Label::textColourId, Colours::startGreen);
        }
        else if (target.usbVolumeGuid.isNotEmpty())
        {
            specialBadgeLabel.setText(utf8("Auto-Erkennung aktiv (GUID gespeichert – SSD einstecken)"), juce::dontSendNotification);
            specialBadgeLabel.setColour(juce::Label::textColourId, Colours::warningAmber);
        }
        else
        {
            specialBadgeLabel.setText(utf8("Hinweis: Zielordner wählen, um SSD-Kennung anzulegen"), juce::dontSendNotification);
            specialBadgeLabel.setColour(juce::Label::textColourId, Colours::textMuted);
        }
    }
    else
    {
        if (health.activeCloudProcesses.isEmpty())
        {
            specialBadgeLabel.setText(utf8("Bühnen-Check: Kein Cloud-Client aktiv (sicher)"), juce::dontSendNotification);
            specialBadgeLabel.setColour(juce::Label::textColourId, Colours::startGreen);
        }
        else
        {
            specialBadgeLabel.setText(utf8("Aktiv: ") + health.activeCloudProcesses.joinIntoString(", ")
                                      + utf8(" (auf Bühne beenden!)"), juce::dontSendNotification);
            specialBadgeLabel.setColour(juce::Label::textColourId, Colours::warningAmber);
        }
    }

    if (retentionCombo.getItemId(0) != 0)
    {
        if (retentionCombo.indexOfItemId(target.maxVersionsToKeep) >= 0)
            retentionCombo.setSelectedId(target.maxVersionsToKeep, juce::dontSendNotification);
        else
            retentionCombo.setSelectedId(15, juce::dontSendNotification);
    }

    if (warnCombo.getItemId(0) != 0)
    {
        const int targetWarnId = (target.warnAfterDays <= 0) ? 9999 : target.warnAfterDays;
        if (warnCombo.indexOfItemId(targetWarnId) >= 0)
            warnCombo.setSelectedId(targetWarnId, juce::dontSendNotification);
        else
            warnCombo.setSelectedId(7, juce::dontSendNotification);
    }

    rebuildGroupToggles(target, groups);

    primaryPathEditor.setEnabled(!busy);
    primaryBrowseBtn.setEnabled(!busy);
    secondaryPathEditor.setEnabled(!busy);
    secondaryBrowseBtn.setEnabled(!busy);
    retentionCombo.setEnabled(!busy);
    warnCombo.setEnabled(!busy);
    previewBtn.setEnabled(!busy);
    syncBtn.setEnabled(!busy);
    usbPullBtn.setEnabled(!busy);
    verifyBtn.setEnabled(!busy);

    repaint();
}

void TargetCardComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(Colours::bgPanel);
    g.fillRoundedRectangle(bounds, 10.0f);
    g.setColour(Colours::border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.0f);

    // Status box background + Ampel LED
    const juce::Rectangle<float> statusBox(12.0f, 56.0f, bounds.getWidth() - 24.0f, 52.0f);
    g.setColour(Colours::bgCard);
    g.fillRoundedRectangle(statusBox, 7.0f);
    g.setColour(Colours::border.withAlpha(0.75f));
    g.drawRoundedRectangle(statusBox, 7.0f, 1.0f);

    const juce::Colour ledCol = getAmpelColour(currentHealth.state);
    const juce::Rectangle<float> ledRect(statusBox.getX() + 12.0f, statusBox.getCentreY() - 8.0f, 16.0f, 16.0f);
    g.setColour(ledCol.withAlpha(0.25f));
    g.fillEllipse(ledRect.expanded(4.0f));
    g.setColour(ledCol);
    g.fillEllipse(ledRect);
}

void TargetCardComponent::resized()
{
    auto area = getLocalBounds().reduced(14, 12);

    titleLabel.setBounds(area.removeFromTop(22));
    subtitleLabel.setBounds(area.removeFromTop(18));
    area.removeFromTop(6);

    auto statusArea = area.removeFromTop(52);
    statusArea.removeFromLeft(36);
    statusHeadlineLabel.setBounds(statusArea.removeFromTop(22).reduced(0, 2));
    statusDetailLabel.setBounds(statusArea.removeFromTop(24).reduced(0, 1));
    area.removeFromTop(6);

    specialBadgeLabel.setBounds(area.removeFromTop(20));
    area.removeFromTop(8);

    primaryPathLabel.setBounds(area.removeFromTop(17));
    auto pRow = area.removeFromTop(28);
    primaryBrowseBtn.setBounds(pRow.removeFromRight(106));
    pRow.removeFromRight(6);
    primaryPathEditor.setBounds(pRow);
    area.removeFromTop(8);

    if (targetKind == TargetKind::BackupPc)
    {
        secondaryPathLabel.setBounds(area.removeFromTop(17));
        auto sRow = area.removeFromTop(28);
        secondaryBrowseBtn.setBounds(sRow.removeFromRight(106));
        sRow.removeFromRight(6);
        secondaryPathEditor.setBounds(sRow);
        area.removeFromTop(8);
    }

    if (targetKind == TargetKind::UsbSsd)
    {
        auto bottomBtns = area.removeFromBottom(104);
        auto row3 = bottomBtns.removeFromBottom(30);
        bottomBtns.removeFromBottom(6);
        auto row2 = bottomBtns.removeFromBottom(32);
        bottomBtns.removeFromBottom(6);
        auto row1 = bottomBtns;

        const int halfW = (row1.getWidth() - 6) / 2;
        previewBtn.setBounds(row1.removeFromLeft(halfW));
        row1.removeFromLeft(6);
        verifyBtn.setBounds(row1);
        syncBtn.setBounds(row2);
        usbPullBtn.setBounds(row3);
    }
    else
    {
        auto bottomBtns = area.removeFromBottom(68);
        auto row2 = bottomBtns.removeFromBottom(32);
        bottomBtns.removeFromBottom(6);
        auto row1 = bottomBtns;

        const int halfW = (row1.getWidth() - 6) / 2;
        previewBtn.setBounds(row1.removeFromLeft(halfW));
        row1.removeFromLeft(6);
        verifyBtn.setBounds(row1);
        syncBtn.setBounds(row2);
    }

    area.removeFromBottom(8);
    auto warnRow = area.removeFromBottom(24);
    warnLabel.setBounds(warnRow.removeFromLeft(110));
    warnCombo.setBounds(warnRow);
    area.removeFromBottom(4);
    auto retRow = area.removeFromBottom(24);
    retentionLabel.setBounds(retRow.removeFromLeft(110));
    retentionCombo.setBounds(retRow);
    area.removeFromBottom(6);

    groupsHeaderLabel.setBounds(area.removeFromTop(19));
    area.removeFromTop(4);
    groupsViewport.setBounds(area);
    const int contentW = std::max(100, groupsViewport.getMaximumVisibleWidth());
    groupsContent.setSize(contentW, std::max(40, static_cast<int>(groupRows.size()) * 26));
    for (size_t i = 0; i < groupRows.size(); ++i)
        groupRows[i].toggle->setBounds(0, static_cast<int>(i) * 26, contentW, 26);
}

} // namespace stagesync
