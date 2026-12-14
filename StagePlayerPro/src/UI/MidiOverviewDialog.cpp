#include "MidiOverviewDialog.h"

namespace stage
{

MidiOverviewContent::MidiOverviewContent(SongLibraryManager& libraryRef,
                                         MidiRemoteController& remoteRef,
                                         std::function<void(const SongLibraryItem&)> onRequestLearnForSongCallback,
                                         std::function<void()> onDataChangedCallback)
    : library(libraryRef),
      remote(remoteRef),
      onRequestLearnForSong(std::move(onRequestLearnForSongCallback)),
      onDataChanged(std::move(onDataChangedCallback))
{
    searchBox.setTextToShowWhenEmpty("Song, ID, Bank/PC oder MIDI-Befehl suchen...", StageColours::textMuted);
    searchBox.setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
    searchBox.setColour(juce::TextEditor::outlineColourId, StageColours::border);
    searchBox.setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    searchBox.onTextChange = [this]() { refreshRows(); };
    addAndMakeVisible(searchBox);

    filterAllBtn.onClick = [this]()      { filterMode = FilterMode::All;          refreshRows(); };
    filterAssignedBtn.onClick = [this]() { filterMode = FilterMode::AssignedOnly; refreshRows(); };
    filterConflictsBtn.onClick = [this](){ filterMode = FilterMode::ConflictsOnly; refreshRows(); };
    addAndMakeVisible(filterAllBtn);
    addAndMakeVisible(filterAssignedBtn);
    addAndMakeVisible(filterConflictsBtn);

    tableList.setRowHeight(34);
    tableList.setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
    tableList.setColour(juce::ListBox::outlineColourId, StageColours::border);
    tableList.setOutlineThickness(1);
    addAndMakeVisible(tableList);

    editBankPcBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.38f));
    editBankPcBtn.onClick = [this]()
    {
        const int sel = tableList.getSelectedRow();
        if (sel >= 0 && static_cast<size_t>(sel) < rows.size())
            promptEditBankPcForRow(rows[static_cast<size_t>(sel)]);
    };
    addAndMakeVisible(editBankPcBtn);

    midiLearnBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.38f));
    midiLearnBtn.onClick = [this]()
    {
        const int sel = tableList.getSelectedRow();
        if (sel >= 0 && static_cast<size_t>(sel) < rows.size())
            startMidiLearnForRow(rows[static_cast<size_t>(sel)]);
    };
    addAndMakeVisible(midiLearnBtn);

    clearMapBtn.setColour(juce::TextButton::textColourOffId, StageColours::stopRed);
    clearMapBtn.onClick = [this]()
    {
        const int sel = tableList.getSelectedRow();
        if (sel >= 0 && static_cast<size_t>(sel) < rows.size())
            clearMappingForRow(rows[static_cast<size_t>(sel)]);
    };
    addAndMakeVisible(clearMapBtn);

    refreshRows();
    startTimerHz(10);
    setSize(940, 620);
}

MidiOverviewContent::~MidiOverviewContent()
{
    stopTimer();
    if (armedLearnFolder.isNotEmpty() && remote.getArmedLearnTarget() == MidiLearnTarget::CurrentSongTrigger)
        remote.cancelMidiLearn();
}

void MidiOverviewContent::refreshRows()
{
    rows.clear();
    totalConflictsCount = 0;

    int totalCount = 0;
    int assignedCount = 0;
    const auto filterText = searchBox.getText().trim().toLowerCase();

    for (const auto& item : library.getLibraryItems())
    {
        ++totalCount;
        const auto s = library.getSettingsForSong(item.folderName);
        const bool hasAnyMapping = (item.libraryNumber > 0) || s.customMidiTrigger.isValid();
        if (hasAnyMapping)
            ++assignedCount;

        juce::String conflict;
        if (item.libraryNumber > 0)
        {
            const auto idConf = library.findConflictForFixedSongId(item.libraryNumber, item.folderName);
            if (idConf.isNotEmpty())
                conflict = utf8("Doppelte ID mit: ") + idConf;
        }
        if (s.customMidiTrigger.isValid())
        {
            const auto trigConf = library.findConflictForCustomTrigger(s.customMidiTrigger, item.folderName);
            if (trigConf.isNotEmpty())
            {
                if (conflict.isNotEmpty()) conflict += " | ";
                conflict += utf8("Doppelter Trigger mit: ") + trigConf;
            }
        }

        if (conflict.isNotEmpty())
            ++totalConflictsCount;

        if (filterMode == FilterMode::AssignedOnly && !hasAnyMapping)
            continue;
        if (filterMode == FilterMode::ConflictsOnly && conflict.isEmpty())
            continue;

        if (filterText.isNotEmpty())
        {
            const juce::String bankStr = SongLibraryManager::formatSongIdAsBankPc(item.libraryNumber).toLowerCase();
            const juce::String trigStr = s.customMidiTrigger.toDisplayString().toLowerCase();
            if (!item.title.toLowerCase().contains(filterText)
                && !item.folderName.toLowerCase().contains(filterText)
                && !bankStr.contains(filterText)
                && !trigStr.contains(filterText))
            {
                continue;
            }
        }

        rows.push_back({ item, s, conflict });
    }

    filterAllBtn.setButtonText("Alle (" + juce::String(totalCount) + ")");
    filterAssignedBtn.setButtonText("Belegt (" + juce::String(assignedCount) + ")");
    filterConflictsBtn.setButtonText("Konflikte (" + juce::String(totalConflictsCount) + ")");

    filterAllBtn.setColour(juce::TextButton::buttonColourId,
                           filterMode == FilterMode::All ? StageColours::accentCyan.darker(0.35f) : StageColours::bgCard);
    filterAssignedBtn.setColour(juce::TextButton::buttonColourId,
                                filterMode == FilterMode::AssignedOnly ? StageColours::startGreen.darker(0.35f) : StageColours::bgCard);
    filterConflictsBtn.setColour(juce::TextButton::buttonColourId,
                                 totalConflictsCount > 0
                                     ? StageColours::stopRed.darker(filterMode == FilterMode::ConflictsOnly ? 0.1f : 0.35f)
                                     : StageColours::bgCard);

    tableList.updateContent();
    tableList.repaint();
    repaint();
}

void MidiOverviewContent::timerCallback()
{
    if (armedLearnFolder.isNotEmpty() && remote.getArmedLearnTarget() != MidiLearnTarget::CurrentSongTrigger)
    {
        armedLearnFolder.clear();
        statusBannerText.clear();
        refreshRows();
    }
}

void MidiOverviewContent::applyBankPcWithDuplicateCheck(const juce::String& folderName, int newSongId)
{
    const auto conflictFolder = library.findConflictForFixedSongId(newSongId, folderName);
    if (conflictFolder.isNotEmpty())
    {
        const juce::String msg = utf8("Doppelbelegung erkannt!\n\n")
                               + SongLibraryManager::formatSongIdAsBankPc(newSongId)
                               + utf8("\nist bereits an den Song \"") + conflictFolder + utf8("\" vergeben.\n\n"
                                      "Soll die bisherige Belegung dort entfernt und stattdessen diesem Song zugewiesen werden?");

        auto* aw = new juce::AlertWindow(utf8("MIDI-Doppelbelegung verhindern"),
                                         msg,
                                         juce::MessageBoxIconType::WarningIcon,
                                         this);
        aw->addButton(utf8("Abbrechen (Nicht überschreiben)"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->addButton(utf8("Neu zuweisen (Alte Belegung löschen)"), 1);

        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, folderName, conflictFolder, newSongId](int r)
        {
            if (r == 1)
            {
                // Konflikt-Song auf nächste freie ID oder 0 setzen
                auto otherSettings = library.getSettingsForSong(conflictFolder);
                otherSettings.fixedSongId = 0;
                library.setSettingsForSong(conflictFolder, otherSettings);

                auto mySettings = library.getSettingsForSong(folderName);
                mySettings.fixedSongId = newSongId;
                library.setSettingsForSong(folderName, mySettings);

                statusBannerText = utf8("Belegung verschoben: ") + SongLibraryManager::formatSongIdAsBankPc(newSongId);
                refreshRows();
                if (onDataChanged) onDataChanged();
            }
        }), true);
        return;
    }

    auto s = library.getSettingsForSong(folderName);
    s.fixedSongId = newSongId;
    library.setSettingsForSong(folderName, s);
    statusBannerText = utf8("Gespeichert: ") + SongLibraryManager::formatSongIdAsBankPc(newSongId);
    refreshRows();
    if (onDataChanged) onDataChanged();
}

void MidiOverviewContent::promptEditBankPcForRow(const DisplayRow& row)
{
    const int nextFreeId = library.findNextFreeSongId();
    const int currentId = (row.item.libraryNumber > 0) ? row.item.libraryNumber : nextFreeId;
    const int zb = std::max(0, currentId - 1);
    const int curPc = zb % 128;
    const int curBank = zb / 128;
    const int curLsb = curBank % 128;
    const int curMsb = curBank / 128;

    auto* aw = new juce::AlertWindow(
        utf8("BandHelper Bank+PC / Feste Song-ID festlegen"),
        utf8("Song: \"") + row.item.title + utf8("\"\nNächste komplett freie Belegung: ")
            + SongLibraryManager::formatSongIdAsBankPc(nextFreeId)
            + utf8("\n(Doppelbelegungen werden automatisch erkannt und verhindert!)"),
        juce::MessageBoxIconType::NoIcon,
        this);

    aw->addTextEditor("msb", juce::String(curMsb), "Bank MSB (CC #0, 0-127):");
    aw->addTextEditor("lsb", juce::String(curLsb), "Bank LSB (CC #32, 0-127):");
    aw->addTextEditor("pc",  juce::String(curPc),  "Program Change (0-127):");
    aw->addButton("Speichern", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    const juce::String folderKey = row.item.folderName;
    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, folderKey](int res)
    {
        if (res == 1)
        {
            const int msb = juce::jlimit(0, 127, aw->getTextEditorContents("msb").trim().getIntValue());
            const int lsb = juce::jlimit(0, 127, aw->getTextEditorContents("lsb").trim().getIntValue());
            const int pc  = juce::jlimit(0, 127, aw->getTextEditorContents("pc").trim().getIntValue());
            const int computedId = ((msb * 128) + lsb) * 128 + pc + 1;
            applyBankPcWithDuplicateCheck(folderKey, computedId);
        }
    }), true);
}

void MidiOverviewContent::startMidiLearnForRow(const DisplayRow& row)
{
    armedLearnFolder = row.item.folderName;
    statusBannerText = utf8("MIDI Learn aktiv für \"") + row.item.title
                     + utf8("\": Tippe jetzt den Song in BandHelper an...");
    if (onRequestLearnForSong)
        onRequestLearnForSong(row.item);
    repaint();
}

void MidiOverviewContent::clearMappingForRow(const DisplayRow& row)
{
    const juce::String folderKey = row.item.folderName;
    const juce::String title = row.item.title;

    auto* aw = new juce::AlertWindow(
        utf8("MIDI-Belegung löschen?"),
        utf8("Möchtest du die MIDI-Belegung (Bank+PC / Learn-Trigger) für \"") + title + utf8("\" wirklich löschen?"),
        juce::MessageBoxIconType::WarningIcon,
        this);
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton(utf8("Löschen"), 1);

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, folderKey, title](int res)
    {
        if (res != 1)
            return;

        auto s = library.getSettingsForSong(folderKey);
        s.fixedSongId = 0;
        s.customMidiTrigger.clear();
        library.setSettingsForSong(folderKey, s);
        statusBannerText = utf8("MIDI-Belegung für \"") + title + utf8("\" gelöscht.");
        refreshRows();
        if (onDataChanged) onDataChanged();
    }), true);
}

int MidiOverviewContent::getNumRows()
{
    return static_cast<int>(rows.size());
}

void MidiOverviewContent::paintListBoxItem(int rowNumber,
                                           juce::Graphics& g,
                                           int width,
                                           int height,
                                           bool rowIsSelected)
{
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= rows.size())
        return;

    const auto& r = rows[static_cast<size_t>(rowNumber)];
    const bool hasConflict = r.conflictReason.isNotEmpty();
    const bool isLearning  = (armedLearnFolder.isNotEmpty() && r.item.folderName == armedLearnFolder);

    auto b = juce::Rectangle<float>(2.0f, 1.5f, static_cast<float>(width - 4), static_cast<float>(height - 3));
    if (isLearning)
    {
        g.setColour(StageColours::warningAmber.withAlpha(0.24f));
        g.fillRoundedRectangle(b, 4.5f);
        g.setColour(StageColours::warningAmber);
        g.drawRoundedRectangle(b, 4.5f, 1.2f);
    }
    else if (hasConflict)
    {
        g.setColour(StageColours::stopRed.withAlpha(0.20f));
        g.fillRoundedRectangle(b, 4.5f);
        g.setColour(StageColours::stopRed);
        g.drawRoundedRectangle(b, 4.5f, 1.1f);
    }
    else if (rowIsSelected)
    {
        g.setColour(StageColours::accentCyan.withAlpha(0.20f));
        g.fillRoundedRectangle(b, 4.5f);
    }
    else if ((rowNumber % 2) == 1)
    {
        g.setColour(StageColours::bgPanel.withAlpha(0.55f));
        g.fillRoundedRectangle(b, 4.0f);
    }

    auto inner = juce::Rectangle<int>(10, 0, width - 20, height);

    // Spalte 1: Song-Titel (32%)
    auto colSong = inner.removeFromLeft(static_cast<int>(width * 0.31f));
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    g.drawText(r.item.title, colSong.reduced(0, 2), juce::Justification::centredLeft, true);

    // Spalte 2: Feste BandHelper Bank+PC / Song-ID (28%)
    auto colBank = inner.removeFromLeft(static_cast<int>(width * 0.28f));
    g.setColour(r.item.libraryNumber > 0 ? StageColours::accentCyan : StageColours::textMuted.withAlpha(0.55f));
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle(r.item.libraryNumber > 0 ? "Bold" : "Regular")));
    g.drawText(SongLibraryManager::formatSongIdAsBankPc(r.item.libraryNumber),
               colBank, juce::Justification::centredLeft, true);

    // Spalte 3: Individueller MIDI-Learn-Trigger (22%)
    auto colTrig = inner.removeFromLeft(static_cast<int>(width * 0.22f));
    g.setColour(r.settings.customMidiTrigger.isValid() ? juce::Colour(0xffc084fc) : StageColours::textMuted.withAlpha(0.55f));
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    g.drawText(r.settings.customMidiTrigger.isValid() ? r.settings.customMidiTrigger.toDisplayString() : utf8("—"),
               colTrig, juce::Justification::centredLeft, true);

    // Spalte 4: Status / Konflikt (Rest)
    if (isLearning)
    {
        g.setColour(StageColours::warningAmber);
        g.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
        g.drawText("WARTE AUF MIDI...", inner, juce::Justification::centredRight, true);
    }
    else if (hasConflict)
    {
        g.setColour(StageColours::stopRed.brighter(0.2f));
        g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
        g.drawText(r.conflictReason, inner, juce::Justification::centredRight, true);
    }
    else if (r.item.libraryNumber > 0 || r.settings.customMidiTrigger.isValid())
    {
        g.setColour(StageColours::startGreen);
        g.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
        g.drawText("OK (Eindeutig)", inner, juce::Justification::centredRight, false);
    }
    else
    {
        g.setColour(StageColours::textMuted.withAlpha(0.6f));
        g.setFont(juce::Font(juce::FontOptions(11.8f)));
        g.drawText("Nicht belegt", inner, juce::Justification::centredRight, false);
    }
}

void MidiOverviewContent::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    if (row >= 0 && static_cast<size_t>(row) < rows.size())
        promptEditBankPcForRow(rows[static_cast<size_t>(row)]);
}

void MidiOverviewContent::resized()
{
    auto area = getLocalBounds().reduced(14, 12);

    auto topRow = area.removeFromTop(30);
    filterConflictsBtn.setBounds(topRow.removeFromRight(120));
    topRow.removeFromRight(6);
    filterAssignedBtn.setBounds(topRow.removeFromRight(105));
    topRow.removeFromRight(6);
    filterAllBtn.setBounds(topRow.removeFromRight(95));
    topRow.removeFromRight(10);
    searchBox.setBounds(topRow);

    area.removeFromTop(26); // Tabellen-Spaltenköpfe

    auto bottomRow = area.removeFromBottom(34);
    editBankPcBtn.setBounds(bottomRow.removeFromLeft(185));
    bottomRow.removeFromLeft(8);
    midiLearnBtn.setBounds(bottomRow.removeFromLeft(195));
    bottomRow.removeFromLeft(8);
    clearMapBtn.setBounds(bottomRow.removeFromLeft(140));

    area.removeFromBottom(8);
    tableList.setBounds(area);
}

void MidiOverviewContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgPanel);

    auto area = getLocalBounds().reduced(14, 12);
    area.removeFromTop(34);

    auto headerRow = area.removeFromTop(22);
    const int w = headerRow.getWidth();
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));

    auto hInner = headerRow.reduced(10, 0);
    g.drawText("SONG", hInner.removeFromLeft(static_cast<int>(w * 0.31f)), juce::Justification::centredLeft, false);
    g.drawText("BANDHELPER BANK + PC / ID", hInner.removeFromLeft(static_cast<int>(w * 0.28f)), juce::Justification::centredLeft, false);
    g.drawText("MIDI LEARN TRIGGER", hInner.removeFromLeft(static_cast<int>(w * 0.22f)), juce::Justification::centredLeft, false);
    g.drawText("STATUS", hInner, juce::Justification::centredRight, false);

    // Status-Text rechts neben den unteren Buttons
    auto bottomStatus = getLocalBounds().reduced(14, 12).removeFromBottom(34).withTrimmedLeft(545);
    g.setColour(armedLearnFolder.isNotEmpty() ? StageColours::warningAmber : StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    const juce::String info = statusBannerText.isNotEmpty()
        ? statusBannerText
        : (utf8("Nächste freie ID: ") + SongLibraryManager::formatSongIdAsBankPc(library.findNextFreeSongId()));
    g.drawText(info, bottomStatus, juce::Justification::centredRight, true);
}

void MidiOverviewDialog::show(juce::Component* parentComponent,
                              SongLibraryManager& library,
                              MidiRemoteController& remote,
                              std::function<void(const SongLibraryItem&)> onRequestLearnForSong,
                              std::function<void()> onDataChanged)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new MidiOverviewContent(library, remote,
                                                  std::move(onRequestLearnForSong),
                                                  std::move(onDataChanged)));
    opts.dialogTitle = utf8("Song-MIDI-Belegungsliste & Duplikat-Prüfung");
    opts.dialogBackgroundColour = StageColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(780, 480, 1500, 1000);
}

} // namespace stage
