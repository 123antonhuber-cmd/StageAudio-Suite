#include "SourceSettingsDialog.h"
#include "StageSyncLookAndFeel.h"
#include <algorithm>

namespace stagesync
{

SourceSettingsDialog::SourceSettingsDialog(const SyncConfig& initialConfig)
    : workingGroups(initialConfig.sourceGroups),
      workingCustomBackupPcPaths(initialConfig.getTarget(TargetKind::BackupPc).customBackupPcGroupPaths)
{
    titleLabel.setText(utf8("Quell-Ordner & optionale Zusatzpakete verwalten"), juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions(15.0f).withStyle("Bold")));
    titleLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
    addAndMakeVisible(titleLabel);

    quickAddLabel.setText(utf8("Schnell hinzufügen aus C:\\Daten\\Live System:"), juce::dontSendNotification);
    quickAddLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    quickAddLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(quickAddLabel);

    addMixingStationBtn.setButtonText("+ Mixing Station");
    addMixingStationBtn.onClick = [this]()
    {
        addExtraFolderGroup("Mixing Station", "C:\\Daten\\Live System\\Mixing Station", "LiveSystem/Mixing Station");
    };
    addAndMakeVisible(addMixingStationBtn);

    addDmxControlBtn.setButtonText("+ DMX Control");
    addDmxControlBtn.onClick = [this]()
    {
        addExtraFolderGroup("DMX Control", "C:\\Daten\\Live System\\DMX Control", "LiveSystem/DMX Control");
    };
    addAndMakeVisible(addDmxControlBtn);

    addReaperBtn.setButtonText("+ Reaper");
    addReaperBtn.onClick = [this]()
    {
        addExtraFolderGroup("Reaper", "C:\\Daten\\Live System\\Reaper", "LiveSystem/Reaper");
    };
    addAndMakeVisible(addReaperBtn);

    addCustomFolderBtn.setButtonText(utf8("+ Beliebigen Ordner..."));
    addCustomFolderBtn.onClick = [this]()
    {
        syncEditorsToWorkingData();
        activeChooser = std::make_shared<juce::FileChooser>(
            utf8("Zusätzlichen Quellordner wählen"),
            juce::File("C:\\Daten\\Live System"));
        auto safeThis = juce::Component::SafePointer<SourceSettingsDialog>(this);
        activeChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                   [safeThis](const juce::FileChooser& fc)
        {
            if (safeThis == nullptr)
                return;
            const juce::File dir = fc.getResult();
            if (dir.isDirectory())
            {
                const juce::String name = dir.getFileName();
                safeThis->addExtraFolderGroup(name, dir.getFullPathName(), "Custom/" + name);
            }
        });
    };
    addAndMakeVisible(addCustomFolderBtn);

    listViewport.setViewedComponent(&listContent, false);
    listViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(listViewport);

    saveBtn.setButtonText(utf8("Übernehmen & Speichern"));
    saveBtn.setColour(juce::TextButton::buttonColourId, Colours::startBtnBg);
    saveBtn.setColour(juce::TextButton::textColourOffId, Colours::startBtnText);
    saveBtn.onClick = [this]()
    {
        syncEditorsToWorkingData();
        if (onSave)
            onSave(workingGroups, workingCustomBackupPcPaths);
    };
    addAndMakeVisible(saveBtn);

    cancelBtn.setButtonText(utf8("Abbrechen"));
    cancelBtn.onClick = [this]()
    {
        if (onCancel)
            onCancel();
    };
    addAndMakeVisible(cancelBtn);

    rebuildRows();
    setSize(880, 560);
}

void SourceSettingsDialog::syncEditorsToWorkingData()
{
    for (size_t i = 0; i < rows.size() && i < workingGroups.size(); ++i)
    {
        workingGroups[i].sourcePath = rows[i]->sourceEditor.getText().trim();
        if (!workingGroups[i].isBuiltIn)
        {
            const juce::String dst = rows[i]->backupPcDestEditor.getText().trim();
            if (dst.isNotEmpty())
                workingCustomBackupPcPaths[workingGroups[i].id] = dst;
            else
                workingCustomBackupPcPaths.erase(workingGroups[i].id);
        }
    }
}

void SourceSettingsDialog::addExtraFolderGroup(const juce::String& displayName,
                                               const juce::String& folderPath,
                                               const juce::String& slug)
{
    syncEditorsToWorkingData();
    for (const auto& g : workingGroups)
    {
        if (g.sourcePath.equalsIgnoreCase(folderPath))
            return;
    }

    SourceGroup g;
    g.id = "custom_" + juce::String(juce::Time::currentTimeMillis());
    g.displayName = displayName;
    g.sourcePath = folderPath;
    g.archiveSlug = slug;
    g.isBuiltIn = false;
    g.forbidOnBackupPc = false;
    workingGroups.push_back(std::move(g));
    rebuildRows();
}

void SourceSettingsDialog::rebuildRows()
{
    rows.clear();
    listContent.removeAllChildren();

    for (size_t i = 0; i < workingGroups.size(); ++i)
    {
        auto row = std::make_unique<GroupRowUI>();
        row->group = workingGroups[i];

        row->nameLabel.setText(row->group.displayName + "  [" + row->group.archiveSlug + "]", juce::dontSendNotification);
        row->nameLabel.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
        row->nameLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
        listContent.addAndMakeVisible(row->nameLabel);

        row->sourceEditor.setText(row->group.sourcePath, juce::dontSendNotification);
        listContent.addAndMakeVisible(row->sourceEditor);

        row->browseBtn.setButtonText(utf8("Ordner..."));
        auto* rawEditor = &row->sourceEditor;
        row->browseBtn.onClick = [this, rawEditor]()
        {
            activeChooser = std::make_shared<juce::FileChooser>(
                utf8("Quellordner auswählen"),
                juce::File(rawEditor->getText()));
            auto safeThis = juce::Component::SafePointer<SourceSettingsDialog>(this);
            activeChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                       [safeThis, rawEditor](const juce::FileChooser& fc)
            {
                if (safeThis == nullptr)
                    return;
                const auto dir = fc.getResult();
                if (dir.isDirectory())
                    rawEditor->setText(dir.getFullPathName(), juce::dontSendNotification);
            });
        };
        listContent.addAndMakeVisible(row->browseBtn);

        if (!row->group.isBuiltIn)
        {
            row->backupPcDestEditor.setTextToShowWhenEmpty(utf8("Optional: Zielpfad am Backup-PC (z. B. \\\\BACKUP-PC\\Live System\\...)"), Colours::textMuted);
            auto it = workingCustomBackupPcPaths.find(row->group.id);
            if (it != workingCustomBackupPcPaths.end())
                row->backupPcDestEditor.setText(it->second, juce::dontSendNotification);
            listContent.addAndMakeVisible(row->backupPcDestEditor);

            row->removeBtn.setButtonText(utf8("Entfernen"));
            row->removeBtn.setColour(juce::TextButton::buttonColourId, Colours::stopBtnBg);
            row->removeBtn.setColour(juce::TextButton::textColourOffId, Colours::stopBtnText);
            const juce::String gid = row->group.id;
            row->removeBtn.onClick = [this, gid]()
            {
                syncEditorsToWorkingData();
                workingGroups.erase(
                    std::remove_if(workingGroups.begin(), workingGroups.end(),
                                   [&](const SourceGroup& g) { return g.id == gid; }),
                    workingGroups.end());
                workingCustomBackupPcPaths.erase(gid);
                rebuildRows();
            };
            listContent.addAndMakeVisible(row->removeBtn);
        }

        rows.push_back(std::move(row));
    }

    resized();
}

void SourceSettingsDialog::paint(juce::Graphics& g)
{
    g.fillAll(Colours::bgMain);
}

void SourceSettingsDialog::resized()
{
    auto area = getLocalBounds().reduced(16);
    titleLabel.setBounds(area.removeFromTop(24));
    area.removeFromTop(8);

    auto quickRow = area.removeFromTop(28);
    quickAddLabel.setBounds(quickRow.removeFromLeft(245));
    addMixingStationBtn.setBounds(quickRow.removeFromLeft(125));
    quickRow.removeFromLeft(6);
    addDmxControlBtn.setBounds(quickRow.removeFromLeft(115));
    quickRow.removeFromLeft(6);
    addReaperBtn.setBounds(quickRow.removeFromLeft(90));
    quickRow.removeFromLeft(6);
    addCustomFolderBtn.setBounds(quickRow);

    area.removeFromTop(10);

    auto bottomRow = area.removeFromBottom(32);
    cancelBtn.setBounds(bottomRow.removeFromRight(120));
    bottomRow.removeFromRight(8);
    saveBtn.setBounds(bottomRow.removeFromRight(210));

    area.removeFromBottom(10);
    listViewport.setBounds(area);

    const int w = std::max(400, listViewport.getMaximumVisibleWidth() - 6);
    int y = 4;
    for (auto& row : rows)
    {
        const int rowH = row->group.isBuiltIn ? 54 : 88;
        row->nameLabel.setBounds(4, y, w - 8, 20);
        if (row->group.isBuiltIn)
        {
            row->sourceEditor.setBounds(4, y + 22, w - 104, 26);
            row->browseBtn.setBounds(w - 94, y + 22, 90, 26);
        }
        else
        {
            row->sourceEditor.setBounds(4, y + 22, w - 198, 26);
            row->browseBtn.setBounds(w - 188, y + 22, 90, 26);
            row->removeBtn.setBounds(w - 92, y + 22, 88, 26);
            row->backupPcDestEditor.setBounds(4, y + 54, w - 8, 26);
        }
        y += rowH + 8;
    }
    listContent.setSize(w, std::max(100, y));
}

void SourceSettingsDialog::showModal(juce::Component* parent,
                                     const SyncConfig& config,
                                     std::function<void(const std::vector<SourceGroup>&, const std::map<juce::String, juce::String>&)> onApply)
{
    auto* dlg = new SourceSettingsDialog(config);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(dlg);
    opts.dialogTitle = utf8("Quell-Ordner & Pakete – StageSync");
    opts.dialogBackgroundColour = Colours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;

    auto* dw = opts.launchAsync();
    if (dw == nullptr)
        return;

    if (parent != nullptr)
        dw->centreAroundComponent(parent, dlg->getWidth(), dlg->getHeight());

    dlg->onSave = [dw, onApply](const std::vector<SourceGroup>& newGroups,
                                const std::map<juce::String, juce::String>& customPcPaths)
    {
        dw->exitModalState(1);
        dw->setVisible(false);
        if (onApply)
            onApply(newGroups, customPcPaths);
    };
    dlg->onCancel = [dw]()
    {
        dw->exitModalState(0);
        dw->setVisible(false);
    };
}

} // namespace stagesync
