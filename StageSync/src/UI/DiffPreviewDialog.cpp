#include "DiffPreviewDialog.h"
#include "StageSyncLookAndFeel.h"

namespace stagesync
{

DiffPreviewDialog::DiffPreviewDialog(const juce::String& targetTitle,
                                     const DiffPlan& plan,
                                     bool syncActionMode,
                                     const juce::String& customConfirmButtonText)
    : diffPlan(plan)
{
    summaryLabel.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
    summaryLabel.setColour(juce::Label::textColourId, Colours::textPrimary);
    summaryLabel.setText(
        targetTitle + utf8("  |  +") + juce::String(plan.addedCount) + utf8(" neu, ~")
        + juce::String(plan.modifiedCount) + utf8(" geändert, -")
        + juce::String(plan.deletedCount) + utf8(" gelöscht, =")
        + juce::String(plan.unchangedCount) + utf8(" unverändert  |  Transfer: ")
        + formatByteSize(plan.bytesToCopy),
        juce::dontSendNotification);
    addAndMakeVisible(summaryLabel);

    warningsLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    warningsLabel.setColour(juce::Label::textColourId, Colours::warningAmber);
    if (!plan.warnings.isEmpty())
        warningsLabel.setText(utf8("Hinweise: ") + plan.warnings.joinIntoString(" | "), juce::dontSendNotification);
    addAndMakeVisible(warningsLabel);

    filterEditor.setTextToShowWhenEmpty(utf8("Pfad filtern (z. B. Gute Laune, lights.json)..."), Colours::textMuted);
    filterEditor.onTextChange = [this]() { rebuildFilteredIndices(); };
    addAndMakeVisible(filterEditor);

    actionFilterCombo.addItem(utf8("Alle Änderungen"), 1);
    actionFilterCombo.addItem(utf8("Nur NEU"), 2);
    actionFilterCombo.addItem(utf8("Nur GEÄNDERT"), 3);
    actionFilterCombo.addItem(utf8("Nur GELÖSCHT"), 4);
    actionFilterCombo.setSelectedId(1, juce::dontSendNotification);
    actionFilterCombo.onChange = [this]() { rebuildFilteredIndices(); };
    addAndMakeVisible(actionFilterCombo);

    table.setModel(this);
    table.setColour(juce::ListBox::backgroundColourId, Colours::bgInput);
    table.setRowHeight(24);
    auto& hdr = table.getHeader();
    hdr.addColumn(utf8("Aktion"), 1, 95, 80, 120);
    hdr.addColumn(utf8("Datenpaket"), 2, 190, 120, 320);
    hdr.addColumn(utf8("Relativer Dateipfad"), 3, 470, 200, 900);
    hdr.addColumn(utf8("Größe"), 4, 95, 70, 130);
    addAndMakeVisible(table);

    noteLabel.setText(utf8("Versions-Notiz (optional, z. B. \"Vor Sommer-Gig\"):"), juce::dontSendNotification);
    noteLabel.setFont(juce::Font(juce::FontOptions(12.5f)));
    noteLabel.setColour(juce::Label::textColourId, Colours::textMuted);
    addAndMakeVisible(noteLabel);

    noteEditor.setTextToShowWhenEmpty(utf8("z. B. Stand nach Probe / Vor Gig"), Colours::textMuted);
    addAndMakeVisible(noteEditor);

    startSyncBtn.setButtonText(customConfirmButtonText.isNotEmpty()
        ? customConfirmButtonText
        : (syncActionMode ? utf8("Synchronisation jetzt starten") : utf8("Diese Änderungen jetzt synchronisieren")));
    startSyncBtn.setColour(juce::TextButton::buttonColourId, Colours::startBtnBg);
    startSyncBtn.setColour(juce::TextButton::textColourOffId, Colours::startBtnText);
    startSyncBtn.onClick = [this]()
    {
        if (onConfirmSync)
            onConfirmSync(noteEditor.getText().trim());
    };
    addAndMakeVisible(startSyncBtn);

    closeBtn.setButtonText(utf8("Schließen / Abbrechen"));
    closeBtn.onClick = [this]()
    {
        if (onCancel)
            onCancel();
    };
    addAndMakeVisible(closeBtn);

    rebuildFilteredIndices();
    setSize(900, 560);
}

void DiffPreviewDialog::rebuildFilteredIndices()
{
    filteredIndices.clear();
    const juce::String q = filterEditor.getText().trim().toLowerCase();
    const int mode = actionFilterCombo.getSelectedId();

    for (size_t i = 0; i < diffPlan.entries.size(); ++i)
    {
        const auto& e = diffPlan.entries[i];
        if (mode == 2 && e.action != DiffAction::Added)    continue;
        if (mode == 3 && e.action != DiffAction::Modified) continue;
        if (mode == 4 && e.action != DiffAction::Deleted)  continue;

        if (q.isNotEmpty()
            && !e.relativePath.toLowerCase().contains(q)
            && !e.groupName.toLowerCase().contains(q))
        {
            continue;
        }
        filteredIndices.push_back(i);
    }

    table.updateContent();
    table.repaint();
}

int DiffPreviewDialog::getNumRows()
{
    return static_cast<int>(filteredIndices.size());
}

void DiffPreviewDialog::paintRowBackground(juce::Graphics& g, int rowNumber, int, int, bool rowIsSelected)
{
    if (rowIsSelected)
        g.fillAll(Colours::accentCyan.withAlpha(0.22f));
    else if (rowNumber % 2 == 1)
        g.fillAll(Colours::bgPanel.withAlpha(0.55f));
    else
        g.fillAll(Colours::bgInput);
}

void DiffPreviewDialog::paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool)
{
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= filteredIndices.size())
        return;

    const auto& e = diffPlan.entries[filteredIndices[static_cast<size_t>(rowNumber)]];
    g.setFont(juce::Font(juce::FontOptions(12.5f)));

    juce::String text;
    juce::Colour col = Colours::textPrimary;

    if (columnId == 1)
    {
        if (e.action == DiffAction::Added)
        {
            text = utf8("NEU");
            col = Colours::startGreen;
        }
        else if (e.action == DiffAction::Modified)
        {
            text = utf8("GEÄNDERT");
            col = Colours::warningAmber;
        }
        else
        {
            text = utf8("GELÖSCHT");
            col = Colours::stopRed;
        }
    }
    else if (columnId == 2)
    {
        text = e.groupName;
        col = Colours::textMuted;
    }
    else if (columnId == 3)
    {
        text = e.relativePath;
    }
    else if (columnId == 4)
    {
        text = (e.action == DiffAction::Deleted)
            ? ("-" + formatByteSize(e.oldSizeBytes))
            : formatByteSize(e.sizeBytes);
        col = Colours::textMuted;
    }

    g.setColour(col);
    g.drawFittedText(text, 8, 0, std::max(4, width - 12), height, juce::Justification::centredLeft, 1);
}

void DiffPreviewDialog::paint(juce::Graphics& g)
{
    g.fillAll(Colours::bgMain);
}

void DiffPreviewDialog::resized()
{
    auto area = getLocalBounds().reduced(16);
    summaryLabel.setBounds(area.removeFromTop(26));

    if (warningsLabel.getText().isNotEmpty())
        warningsLabel.setBounds(area.removeFromTop(22));
    else
        warningsLabel.setBounds(0, 0, 0, 0);

    area.removeFromTop(8);
    auto filterRow = area.removeFromTop(28);
    actionFilterCombo.setBounds(filterRow.removeFromRight(180));
    filterRow.removeFromRight(8);
    filterEditor.setBounds(filterRow);
    area.removeFromTop(8);

    auto bottomRow = area.removeFromBottom(34);
    closeBtn.setBounds(bottomRow.removeFromRight(180));
    bottomRow.removeFromRight(10);
    startSyncBtn.setBounds(bottomRow.removeFromRight(260));

    area.removeFromBottom(10);
    auto noteRow = area.removeFromBottom(28);
    noteLabel.setBounds(noteRow.removeFromLeft(310));
    noteEditor.setBounds(noteRow);

    area.removeFromBottom(10);
    table.setBounds(area);
}

void DiffPreviewDialog::showModal(juce::Component* parent,
                                  const juce::String& targetTitle,
                                  const DiffPlan& plan,
                                  bool syncActionMode,
                                  std::function<void(const juce::String& userNote)> onStartSync,
                                  const juce::String& customConfirmButtonText)
{
    auto* dlg = new DiffPreviewDialog(targetTitle, plan, syncActionMode, customConfirmButtonText);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(dlg);
    opts.dialogTitle = utf8("Änderungs-Vorschau – ") + targetTitle;
    opts.dialogBackgroundColour = Colours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;

    auto* dw = opts.launchAsync();
    if (dw == nullptr)
        return;

    if (parent != nullptr)
        dw->centreAroundComponent(parent, dlg->getWidth(), dlg->getHeight());

    dlg->onConfirmSync = [dw, onStartSync](const juce::String& note)
    {
        dw->exitModalState(1);
        dw->setVisible(false);
        if (onStartSync)
            onStartSync(note);
    };
    dlg->onCancel = [dw]()
    {
        dw->exitModalState(0);
        dw->setVisible(false);
    };
}

} // namespace stagesync
