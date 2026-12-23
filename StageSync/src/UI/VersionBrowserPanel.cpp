#include "VersionBrowserPanel.h"
#include "Core/SyncEngine.h"
#include "StageSyncLookAndFeel.h"

namespace stagesync
{

VersionBrowserPanel::VersionBrowserPanel(const SyncConfig& configRef)
    : config(configRef)
{
    targetLabel.setText(utf8("Versionen von Ziel:"), juce::dontSendNotification);
    targetLabel.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    targetLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(targetLabel);

    targetCombo.addItem(utf8("Externe USB-SSD (Voll-Snapshots)"), 2);
    targetCombo.addItem(utf8("Cloud-Ordner (Änderungs-Historie)"), 3);
    targetCombo.addItem(utf8("Backup-PC (_StageSync_History)"), 1);
    targetCombo.setSelectedId(2, juce::dontSendNotification);
    targetCombo.onChange = [this]() { refreshRuns(); };
    addAndMakeVisible(targetCombo);

    refreshBtn.setButtonText(utf8("Aktualisieren"));
    refreshBtn.onClick = [this]() { refreshRuns(); };
    addAndMakeVisible(refreshBtn);

    openExplorerBtn.setButtonText(utf8("Im Explorer öffnen"));
    openExplorerBtn.onClick = [this]()
    {
        if (selectedRunIdx >= 0 && static_cast<size_t>(selectedRunIdx) < runs.size())
            runs[static_cast<size_t>(selectedRunIdx)].folder.revealToUser();
    };
    addAndMakeVisible(openExplorerBtn);

    syncSnapshotToPcBtn.setButtonText(utf8("Ganzen Snapshot auf PC syncen..."));
    syncSnapshotToPcBtn.setTooltip(utf8("Spiegelt den gewählten USB-Snapshot komplett auf diesen PC (inkl. Diff-Vorschau, Sicherheitsbackup & Schutz der lokalen Audio-/Hardware-Config)"));
    syncSnapshotToPcBtn.setColour(juce::TextButton::buttonColourId, Colours::accentCyan.withAlpha(0.26f));
    syncSnapshotToPcBtn.setEnabled(false);
    syncSnapshotToPcBtn.onClick = [this]()
    {
        if (selectedRunIdx >= 0 && static_cast<size_t>(selectedRunIdx) < runs.size() && onSyncFullSnapshotToLocal)
            onSyncFullSnapshotToLocal(runs[static_cast<size_t>(selectedRunIdx)].folder);
    };
    addAndMakeVisible(syncSnapshotToPcBtn);

    runsHeaderLabel.setText(utf8("Gespeicherte Stände / Versionen"), juce::dontSendNotification);
    runsHeaderLabel.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    runsHeaderLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
    addAndMakeVisible(runsHeaderLabel);

    runsTable.setModel(&runsModel);
    runsTable.setRowHeight(26);
    auto& rh = runsTable.getHeader();
    rh.addColumn(utf8("Zeitpunkt / Run-ID"), 1, 195, 130, 320);
    rh.addColumn(utf8("Typ"), 2, 100, 70, 140);
    rh.addColumn(utf8("Notiz"), 3, 135, 80, 260);
    rh.addColumn(utf8("Größe"), 4, 80, 60, 120);
    addAndMakeVisible(runsTable);

    filesHeaderLabel.setText(utf8("Dateien in ausgewählter Version"), juce::dontSendNotification);
    filesHeaderLabel.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    filesHeaderLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
    addAndMakeVisible(filesHeaderLabel);

    searchEditor.setTextToShowWhenEmpty(utf8("Song oder Datei suchen, z. B. Gute Laune oder lights.json..."), Colours::textMuted);
    searchEditor.onTextChange = [this]() { refreshFilesForSelectedRun(); };
    addAndMakeVisible(searchEditor);

    filesTable.setModel(&filesModel);
    filesTable.setRowHeight(24);
    auto& fh = filesTable.getHeader();
    fh.addColumn(utf8("Paket"), 1, 155, 100, 250);
    fh.addColumn(utf8("Relativer Pfad"), 2, 340, 180, 750);
    fh.addColumn(utf8("Stand"), 3, 85, 65, 110);
    fh.addColumn(utf8("Größe"), 4, 80, 60, 120);
    addAndMakeVisible(filesTable);

    infoHintLabel.setText(utf8("Hinweis: Vor jeder Wiederherstellung wird die aktuelle Live-Datei automatisch gesichert."),
                          juce::dontSendNotification);
    infoHintLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    infoHintLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(infoHintLabel);

    restoreFileBtn.setButtonText(utf8("Ausgewählte Datei wiederherstellen"));
    restoreFileBtn.setColour(juce::TextButton::buttonColourId, Colours::startBtnBg);
    restoreFileBtn.setColour(juce::TextButton::textColourOffId, Colours::startBtnText);
    restoreFileBtn.onClick = [this]() { performRestore(false); };
    addAndMakeVisible(restoreFileBtn);

    restoreFolderBtn.setButtonText(utf8("Ganzen Song-/Unterordner wiederherstellen"));
    restoreFolderBtn.onClick = [this]() { performRestore(true); };
    addAndMakeVisible(restoreFolderBtn);
}

TargetKind VersionBrowserPanel::getSelectedTargetKind() const noexcept
{
    const int id = targetCombo.getSelectedId();
    if (id == 1) return TargetKind::BackupPc;
    if (id == 3) return TargetKind::CloudFolder;
    return TargetKind::UsbSsd;
}

void VersionBrowserPanel::refreshRuns()
{
    runs = SyncEngine::listVersions(config.getTarget(getSelectedTargetKind()));
    selectedRunIdx = runs.empty() ? -1 : 0;
    selectedFileIdx = -1;
    runsTable.updateContent();
    if (selectedRunIdx >= 0)
        runsTable.selectRow(0);
    else
        filesInRun.clear();

    refreshFilesForSelectedRun();
    openExplorerBtn.setEnabled(selectedRunIdx >= 0);
    updateSnapshotSyncButtonState();
}

void VersionBrowserPanel::updateSnapshotSyncButtonState()
{
    const bool validSnap = (getSelectedTargetKind() == TargetKind::UsbSsd)
        && selectedRunIdx >= 0
        && static_cast<size_t>(selectedRunIdx) < runs.size()
        && runs[static_cast<size_t>(selectedRunIdx)].isFullSnapshot;
    syncSnapshotToPcBtn.setEnabled(validSnap);
}

void VersionBrowserPanel::refreshFilesForSelectedRun()
{
    filesInRun.clear();
    selectedFileIdx = -1;

    if (selectedRunIdx >= 0 && static_cast<size_t>(selectedRunIdx) < runs.size())
    {
        filesInRun = SyncEngine::listFilesInVersion(runs[static_cast<size_t>(selectedRunIdx)], searchEditor.getText());
    }

    filesTable.updateContent();
    filesTable.repaint();
    restoreFileBtn.setEnabled(false);
    restoreFolderBtn.setEnabled(false);
}

void VersionBrowserPanel::performRestore(bool entireSongFolder)
{
    if (selectedRunIdx < 0 || static_cast<size_t>(selectedRunIdx) >= runs.size())
        return;
    if (selectedFileIdx < 0 || static_cast<size_t>(selectedFileIdx) >= filesInRun.size())
        return;

    const auto& run = runs[static_cast<size_t>(selectedRunIdx)];
    const auto& entry = filesInRun[static_cast<size_t>(selectedFileIdx)];

    juce::String whatText = entry.groupSlug + "/" + entry.relativePath;
    if (entireSongFolder)
    {
        const int slashPos = entry.relativePath.indexOfChar('/');
        if (slashPos > 0)
            whatText = entry.groupSlug + "/" + entry.relativePath.substring(0, slashPos) + "/*";
    }

    const bool confirmed = juce::AlertWindow::showOkCancelBox(
        juce::MessageBoxIconType::QuestionIcon,
        utf8("Version wiederherstellen?"),
        utf8("Soll folgender Stand auf den Haupt-PC zurückgespielt werden?\n\n")
        + whatText + utf8("\nAus Version: ") + run.runId
        + utf8("\n\nBestehende Live-Dateien werden zuvor automatisch in RestoreSafetyBackup gesichert."),
        utf8("Jetzt wiederherstellen"),
        utf8("Abbrechen"),
        this);

    if (!confirmed)
        return;

    juce::String msg;
    const bool ok = SyncEngine::restoreFileOrFolder(
        config.sourceGroups,
        run,
        entry.groupSlug,
        entry.relativePath,
        entireSongFolder,
        SyncEngine::getDefaultRestoreSafetyBackupDir(),
        msg);

    if (onLogMessage)
        onLogMessage((ok ? "[Restore OK] " : "[Restore FEHLER] ") + msg.replace("\n", " "));

    juce::AlertWindow::showMessageBoxAsync(
        ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
        ok ? utf8("Wiederherstellung abgeschlossen") : utf8("Wiederherstellung fehlgeschlagen"),
        msg);
}

int VersionBrowserPanel::RunsTableModel::getNumRows()
{
    return static_cast<int>(owner.runs.size());
}

void VersionBrowserPanel::RunsTableModel::paintRowBackground(juce::Graphics& g, int rowNumber, int, int, bool rowIsSelected)
{
    if (rowIsSelected)
        g.fillAll(Colours::accentCyan.withAlpha(0.24f));
    else if (rowNumber % 2 == 1)
        g.fillAll(Colours::bgPanel.withAlpha(0.55f));
    else
        g.fillAll(Colours::bgInput);
}

void VersionBrowserPanel::RunsTableModel::paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool)
{
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= owner.runs.size())
        return;
    const auto& r = owner.runs[static_cast<size_t>(rowNumber)];
    g.setFont(juce::Font(juce::FontOptions(12.2f)));

    juce::String txt;
    juce::Colour col = Colours::textPrimary;
    if (columnId == 1)
        txt = r.runId;
    else if (columnId == 2)
    {
        txt = r.isFullSnapshot ? utf8("Snapshot") : utf8("Historie");
        col = r.isFullSnapshot ? Colours::accentCyan : Colours::warningAmber;
    }
    else if (columnId == 3)
    {
        txt = r.note.isNotEmpty() ? r.note : "-";
        col = Colours::textMuted;
    }
    else if (columnId == 4)
    {
        txt = formatByteSize(r.totalBytes);
        col = Colours::textMuted;
    }

    g.setColour(col);
    g.drawFittedText(txt, 8, 0, std::max(4, width - 12), height, juce::Justification::centredLeft, 1);
}

void VersionBrowserPanel::RunsTableModel::selectedRowsChanged(int lastRowSelected)
{
    owner.selectedRunIdx = lastRowSelected;
    owner.openExplorerBtn.setEnabled(lastRowSelected >= 0);
    owner.updateSnapshotSyncButtonState();
    owner.refreshFilesForSelectedRun();
}

int VersionBrowserPanel::FilesTableModel::getNumRows()
{
    return static_cast<int>(owner.filesInRun.size());
}

void VersionBrowserPanel::FilesTableModel::paintRowBackground(juce::Graphics& g, int rowNumber, int, int, bool rowIsSelected)
{
    if (rowIsSelected)
        g.fillAll(Colours::accentCyan.withAlpha(0.24f));
    else if (rowNumber % 2 == 1)
        g.fillAll(Colours::bgPanel.withAlpha(0.55f));
    else
        g.fillAll(Colours::bgInput);
}

void VersionBrowserPanel::FilesTableModel::paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool)
{
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= owner.filesInRun.size())
        return;
    const auto& f = owner.filesInRun[static_cast<size_t>(rowNumber)];
    g.setFont(juce::Font(juce::FontOptions(12.2f)));

    juce::String txt;
    juce::Colour col = Colours::textPrimary;
    if (columnId == 1)
    {
        txt = f.groupSlug;
        col = Colours::textMuted;
    }
    else if (columnId == 2)
    {
        txt = f.relativePath;
    }
    else if (columnId == 3)
    {
        txt = f.changeKind;
        col = (f.changeKind == "deleted") ? Colours::stopRed
            : (f.changeKind == "modified") ? Colours::warningAmber
            : Colours::startGreen;
    }
    else if (columnId == 4)
    {
        txt = formatByteSize(f.sizeBytes);
        col = Colours::textMuted;
    }

    g.setColour(col);
    g.drawFittedText(txt, 8, 0, std::max(4, width - 12), height, juce::Justification::centredLeft, 1);
}

void VersionBrowserPanel::FilesTableModel::selectedRowsChanged(int lastRowSelected)
{
    owner.selectedFileIdx = lastRowSelected;
    const bool hasFile = (lastRowSelected >= 0 && static_cast<size_t>(lastRowSelected) < owner.filesInRun.size());
    owner.restoreFileBtn.setEnabled(hasFile);
    bool hasSubFolder = false;
    if (hasFile)
        hasSubFolder = owner.filesInRun[static_cast<size_t>(lastRowSelected)].relativePath.containsChar('/');
    owner.restoreFolderBtn.setEnabled(hasFile && hasSubFolder);
}

void VersionBrowserPanel::paint(juce::Graphics& g)
{
    g.setColour(Colours::bgPanel);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 10.0f);
    g.setColour(Colours::border);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 10.0f, 1.0f);
}

void VersionBrowserPanel::resized()
{
    auto area = getLocalBounds().reduced(14);

    auto topRow = area.removeFromTop(30);
    syncSnapshotToPcBtn.setBounds(topRow.removeFromRight(265));
    topRow.removeFromRight(8);
    targetLabel.setBounds(topRow.removeFromLeft(140));
    targetCombo.setBounds(topRow.removeFromLeft(290));
    topRow.removeFromLeft(10);
    refreshBtn.setBounds(topRow.removeFromLeft(120));
    topRow.removeFromLeft(8);
    openExplorerBtn.setBounds(topRow.removeFromLeft(155));

    area.removeFromTop(10);

    auto bottomRow = area.removeFromBottom(32);
    restoreFolderBtn.setBounds(bottomRow.removeFromRight(290));
    bottomRow.removeFromRight(8);
    restoreFileBtn.setBounds(bottomRow.removeFromRight(255));
    bottomRow.removeFromRight(10);
    infoHintLabel.setBounds(bottomRow);

    area.removeFromBottom(10);

    const int leftW = juce::jlimit(360, 520, area.getWidth() * 42 / 100);
    auto leftPane = area.removeFromLeft(leftW);
    area.removeFromLeft(12);
    auto rightPane = area;

    runsHeaderLabel.setBounds(leftPane.removeFromTop(22));
    leftPane.removeFromTop(6);
    runsTable.setBounds(leftPane);

    filesHeaderLabel.setBounds(rightPane.removeFromTop(22));
    rightPane.removeFromTop(6);
    searchEditor.setBounds(rightPane.removeFromTop(28));
    rightPane.removeFromTop(6);
    filesTable.setBounds(rightPane);
}

} // namespace stagesync
