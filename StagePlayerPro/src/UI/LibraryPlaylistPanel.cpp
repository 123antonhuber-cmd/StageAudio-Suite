#include "LibraryPlaylistPanel.h"
#include <cmath>

namespace stage
{

LibraryPlaylistPanel::LibraryPlaylistPanel(SongLibraryManager& libraryRef)
    : library(libraryRef)
{
    chooseRootBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.42f));
    chooseRootBtn.setTooltip(utf8("Hauptverzeichnis mit den Song-Unterordnern wählen"));
    chooseRootBtn.onClick = [this]() { if (onChooseRootFolder) onChooseRootFolder(); };
    addAndMakeVisible(chooseRootBtn);

    rescanBtn.setTooltip("Song-Hauptordner neu einlesen");
    rescanBtn.onClick = [this]()
    {
        if (library.getRootFolder().isDirectory())
        {
            library.scanRootFolder(library.getRootFolder());
            refreshList();
        }
    };
    addAndMakeVisible(rescanBtn);

    singleFolderBtn.setTooltip("Einzelnen Song-Ordner direkt laden");
    singleFolderBtn.onClick = [this]() { if (onChooseSingleFolder) onChooseSingleFolder(); };
    addAndMakeVisible(singleFolderBtn);

    libraryTabBtn.onClick = [this]()
    {
        library.setPlaylistViewActive(false);
        refreshList();
        if (onPlaylistsOrModeChanged) onPlaylistsOrModeChanged();
    };
    addAndMakeVisible(libraryTabBtn);

    playlistTabBtn.onClick = [this]()
    {
        library.setPlaylistViewActive(true);
        if (library.getPlaylists().empty())
            library.createPlaylist("Gig-Playlist 1");
        refreshList();
        if (onPlaylistsOrModeChanged) onPlaylistsOrModeChanged();
    };
    addAndMakeVisible(playlistTabBtn);

    searchBox.setTextToShowWhenEmpty("Song oder Runde suchen...", StageColours::textMuted);
    searchBox.setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
    searchBox.setColour(juce::TextEditor::outlineColourId, StageColours::border);
    searchBox.setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    searchBox.onTextChange = [this]()
    {
        clearSearchBtn.setEnabled(searchBox.getText().isNotEmpty());
        rebuildDisplayedItems();
        listBox.updateContent();
        listBox.repaint();
    };
    addAndMakeVisible(searchBox);

    clearSearchBtn.setTooltip(utf8("Suchbegriff löschen"));
    clearSearchBtn.setEnabled(false);
    clearSearchBtn.onClick = [this]()
    {
        if (searchBox.getText().isNotEmpty())
            searchBox.setText({}, true);
        searchBox.grabKeyboardFocus();
    };
    addAndMakeVisible(clearSearchBtn);

    playlistSelector.onChange = [this]()
    {
        if (suppressComboCallbacks)
            return;
        lastKnownPlaylistRowIndex = -1;
        library.setActivePlaylistIndex(playlistSelector.getSelectedItemIndex());
        refreshList();
        if (onPlaylistsOrModeChanged) onPlaylistsOrModeChanged();
    };
    addAndMakeVisible(playlistSelector);

    openEditorBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.38f));
    openEditorBtn.setTooltip(utf8("Öffnet den 2-Fenster Drag-&-Drop-Editor für Playlists und Runden"));
    openEditorBtn.onClick = [this]() { if (onOpenPlaylistEditor) onOpenPlaylistEditor(); };
    addAndMakeVisible(openEditorBtn);

    roundJumpSelector.setTextWhenNothingSelected("Runde anspringen...");
    roundJumpSelector.setTooltip(utf8("Springt sofort zur gewählten Gig-Runde in der Playlist"));
    roundJumpSelector.onChange = [this]()
    {
        if (suppressComboCallbacks)
            return;
        const int sel = roundJumpSelector.getSelectedItemIndex();
        if (sel >= 0 && static_cast<size_t>(sel) < availableRounds.size())
            jumpToRoundIndex(sel, true);
    };
    addAndMakeVisible(roundJumpSelector);

    addToPlaylistBtn.onClick = [this]() { addSelectedLibrarySongToPlaylist(); };
    addAndMakeVisible(addToPlaylistBtn);

    listBox.setRowHeight(36);
    listBox.setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
    listBox.setColour(juce::ListBox::outlineColourId, StageColours::border);
    listBox.setOutlineThickness(1);
    addAndMakeVisible(listBox);

    prevSongBtn.onClick = [this]() { stepSelectionBy(-1); };
    addAndMakeVisible(prevSongBtn);

    nextSongBtn.onClick = [this]() { stepSelectionBy(1); };
    addAndMakeVisible(nextSongBtn);

    applyThemeColours();
    refreshList();
}

void LibraryPlaylistPanel::setLiveLockEnabled(bool locked)
{
    liveLockActive = locked;
    chooseRootBtn.setEnabled(!locked);
    rescanBtn.setEnabled(!locked);
    singleFolderBtn.setEnabled(!locked);
    openEditorBtn.setEnabled(!locked);
    addToPlaylistBtn.setEnabled(!locked);
}

void LibraryPlaylistPanel::applyThemeColours()
{
    const bool light = StageColours::sidebarIsLight;
    const juce::Colour btnBg = StageColours::sidebarButtonBg;
    const juce::Colour btnTxt = StageColours::sidebarText;

    auto styleSidebarButton = [&](juce::TextButton& b, juce::Colour bg, juce::Colour txt)
    {
        b.setColour(juce::TextButton::buttonColourId, bg);
        b.setColour(juce::TextButton::textColourOffId, txt);
    };

    styleSidebarButton(chooseRootBtn, light ? juce::Colour(0xff0284c7) : StageColours::accentCyan.darker(0.42f),
                       juce::Colours::white);
    styleSidebarButton(rescanBtn, btnBg, btnTxt);
    styleSidebarButton(singleFolderBtn, btnBg, btnTxt);
    styleSidebarButton(openEditorBtn, light ? juce::Colour(0xff0284c7) : StageColours::accentCyan.darker(0.38f),
                       juce::Colours::white);
    styleSidebarButton(addToPlaylistBtn, btnBg, btnTxt);
    styleSidebarButton(clearSearchBtn, btnBg, btnTxt);
    styleSidebarButton(prevSongBtn, btnBg, btnTxt);
    styleSidebarButton(nextSongBtn, btnBg, btnTxt);

    searchBox.setTextToShowWhenEmpty("Song oder Runde suchen...", StageColours::sidebarTextMuted);
    searchBox.setColour(juce::TextEditor::backgroundColourId, StageColours::sidebarControlBg);
    searchBox.setColour(juce::TextEditor::outlineColourId, StageColours::sidebarBorder);
    searchBox.setColour(juce::TextEditor::textColourId, StageColours::sidebarText);
    searchBox.applyColourToAllText(StageColours::sidebarText, true);

    auto styleCombo = [&](juce::ComboBox& c)
    {
        c.setColour(juce::ComboBox::backgroundColourId, StageColours::sidebarControlBg);
        c.setColour(juce::ComboBox::textColourId, StageColours::sidebarText);
        c.setColour(juce::ComboBox::outlineColourId, StageColours::sidebarBorder);
        c.setColour(juce::ComboBox::arrowColourId, StageColours::sidebarNumber);
    };
    styleCombo(playlistSelector);
    styleCombo(roundJumpSelector);

    listBox.setColour(juce::ListBox::backgroundColourId, StageColours::sidebarListBg);
    listBox.setColour(juce::ListBox::outlineColourId, StageColours::sidebarBorder);

    refreshList();
    repaint();
}

void LibraryPlaylistPanel::setActiveLoadedState(const juce::String& folderName,
                                                const juce::String& playlistEntryUid)
{
    activeLoadedFolderName = folderName;
    activePlaylistEntryUid = playlistEntryUid;

    if (library.isPlaylistViewActive())
    {
        const int targetRow = SongLibraryManager::findBestPlaylistRowIndex(
            displayedPlaylistRows, activeLoadedFolderName, activePlaylistEntryUid, lastKnownPlaylistRowIndex);
        if (targetRow >= 0)
        {
            lastKnownPlaylistRowIndex = targetRow;
            listBox.selectRow(targetRow, false, true);
        }
    }
    else if (!library.isPlaylistViewActive() && activeLoadedFolderName.isNotEmpty())
    {
        for (size_t i = 0; i < displayedLibraryItems.size(); ++i)
        {
            if (displayedLibraryItems[i].folderName == activeLoadedFolderName)
            {
                listBox.selectRow(static_cast<int>(i), false, true);
                break;
            }
        }
    }

    listBox.repaint();
}

void LibraryPlaylistPanel::setQueuedLoadedState(const juce::String& folderName,
                                                const juce::String& playlistEntryUid)
{
    queuedFolderName = folderName;
    queuedPlaylistEntryUid = playlistEntryUid;
    listBox.repaint();
}

std::optional<SongLibraryItem> LibraryPlaylistPanel::peekNextSongForPreload() const
{
    if (library.isPlaylistViewActive())
    {
        const auto allRows = library.getResolvedActivePlaylistRows();
        if (allRows.empty())
            return std::nullopt;

        const int foundIdx = SongLibraryManager::findBestPlaylistRowIndex(
            allRows, activeLoadedFolderName, activePlaylistEntryUid, lastKnownPlaylistRowIndex);

        for (size_t i = static_cast<size_t>(std::max(0, foundIdx + 1)); i < allRows.size(); ++i)
        {
            if (!allRows[i].isRoundMarker)
                return allRows[i].songItem;
        }
        return std::nullopt;
    }

    const auto& lib = library.getLibraryItems();
    for (size_t i = 0; i + 1 < lib.size(); ++i)
    {
        if (lib[i].folderName == activeLoadedFolderName)
            return lib[i + 1];
    }
    return std::nullopt;
}

void LibraryPlaylistPanel::stepSelectionBy(int delta)
{
    if (delta == 0)
        return;

    if (library.isPlaylistViewActive())
    {
        // Nur echte Song-Zeilen (Runden-Banner beim Vor-/Zurückschalten überspringen!)
        std::vector<size_t> songRowIndices;
        for (size_t i = 0; i < displayedPlaylistRows.size(); ++i)
            if (!displayedPlaylistRows[i].isRoundMarker)
                songRowIndices.push_back(i);

        if (songRowIndices.empty())
            return;

        const int targetRowIdx = SongLibraryManager::findBestPlaylistRowIndex(
            displayedPlaylistRows, activeLoadedFolderName, activePlaylistEntryUid, lastKnownPlaylistRowIndex);
        int currentSongSlot = -1;
        if (targetRowIdx >= 0)
        {
            for (size_t s = 0; s < songRowIndices.size(); ++s)
            {
                if (static_cast<int>(songRowIndices[s]) == targetRowIdx)
                {
                    currentSongSlot = static_cast<int>(s);
                    break;
                }
            }
        }

        const int targetSlot = juce::jlimit(0, static_cast<int>(songRowIndices.size()) - 1,
                                            (currentSongSlot < 0) ? 0 : (currentSongSlot + delta));
        const auto& targetRow = displayedPlaylistRows[songRowIndices[static_cast<size_t>(targetSlot)]];
        listBox.selectRow(static_cast<int>(songRowIndices[static_cast<size_t>(targetSlot)]));
        if (onSongSelected)
            onSongSelected(targetRow.songItem, targetRow.entryUid);
    }
    else
    {
        if (displayedLibraryItems.empty())
            return;

        int curIdx = -1;
        for (size_t i = 0; i < displayedLibraryItems.size(); ++i)
        {
            if (displayedLibraryItems[i].folderName == activeLoadedFolderName)
            {
                curIdx = static_cast<int>(i);
                break;
            }
        }

        const int nextIdx = juce::jlimit(0, static_cast<int>(displayedLibraryItems.size()) - 1,
                                         (curIdx < 0) ? 0 : (curIdx + delta));
        listBox.selectRow(nextIdx);
        if (onSongSelected)
            onSongSelected(displayedLibraryItems[static_cast<size_t>(nextIdx)], {});
    }
}

void LibraryPlaylistPanel::jumpToRoundIndex(int roundIndexInList, bool allowLoadFirstSong)
{
    if (roundIndexInList < 0 || static_cast<size_t>(roundIndexInList) >= availableRounds.size())
        return;

    // Falls Suchfilter aktiv war, kurz leeren, damit die gesamte Runde sichtbar ist
    if (searchBox.getText().isNotEmpty())
        searchBox.setText({}, true);

    const auto& roundInfo = availableRounds[static_cast<size_t>(roundIndexInList)];

    // Zu Runden-Zeile scrollen (ganz nach oben ins Sichtfeld holen)
    int roundVisualRow = -1;
    int firstSongVisualRow = -1;
    for (size_t i = 0; i < displayedPlaylistRows.size(); ++i)
    {
        if (displayedPlaylistRows[i].entryUid == roundInfo.roundEntryUid)
            roundVisualRow = static_cast<int>(i);
        else if (roundVisualRow >= 0 && firstSongVisualRow < 0 && !displayedPlaylistRows[i].isRoundMarker)
            firstSongVisualRow = static_cast<int>(i);
    }

    if (roundVisualRow >= 0)
    {
        lastKnownPlaylistRowIndex = (firstSongVisualRow >= 0) ? firstSongVisualRow : roundVisualRow;
        if (auto* vp = listBox.getViewport())
            vp->setViewPosition(0, roundVisualRow * listBox.getRowHeight());
        listBox.selectRow(lastKnownPlaylistRowIndex, true, true);
    }

    if (allowLoadFirstSong && firstSongVisualRow >= 0 && onSongSelected)
    {
        const auto& targetSongRow = displayedPlaylistRows[static_cast<size_t>(firstSongVisualRow)];
        onSongSelected(targetSongRow.songItem, targetSongRow.entryUid);
    }
}

void LibraryPlaylistPanel::rebuildPlaylistAndRoundSelectors()
{
    juce::ScopedValueSetter<bool> guard(suppressComboCallbacks, true);

    playlistSelector.clear(juce::dontSendNotification);
    const auto& pls = library.getPlaylists();
    for (size_t i = 0; i < pls.size(); ++i)
        playlistSelector.addItem(pls[i].name, static_cast<int>(i) + 1);

    if (library.getActivePlaylistIndex() >= 0 && static_cast<size_t>(library.getActivePlaylistIndex()) < pls.size())
        playlistSelector.setSelectedItemIndex(library.getActivePlaylistIndex(), juce::dontSendNotification);

    roundJumpSelector.clear(juce::dontSendNotification);
    availableRounds = library.getRoundsInActivePlaylist();
    for (size_t r = 0; r < availableRounds.size(); ++r)
        roundJumpSelector.addItem(juce::String(r + 1) + ". " + availableRounds[r].roundTitle, static_cast<int>(r) + 1);

    roundJumpSelector.setEnabled(!availableRounds.empty());
    roundJumpSelector.setTextWhenNothingSelected(
        availableRounds.empty() ? "Keine Runden gesetzt" : "Runde anspringen...");
}

void LibraryPlaylistPanel::rebuildDisplayedItems()
{
    displayedLibraryItems.clear();
    displayedPlaylistRows.clear();

    const juce::String filter = searchBox.getText().trim().toLowerCase();

    if (!library.isPlaylistViewActive())
    {
        for (const auto& item : library.getLibraryItems())
        {
            if (filter.isEmpty()
                || item.title.toLowerCase().contains(filter)
                || item.folderName.toLowerCase().contains(filter)
                || juce::String(item.libraryNumber).contains(filter))
            {
                displayedLibraryItems.push_back(item);
            }
        }
    }
    else
    {
        for (auto& row : library.getResolvedActivePlaylistRows())
        {
            if (filter.isEmpty())
            {
                displayedPlaylistRows.push_back(std::move(row));
            }
            else if (row.isRoundMarker)
            {
                if (row.roundTitle.toLowerCase().contains(filter))
                    displayedPlaylistRows.push_back(std::move(row));
            }
            else if (row.songItem.title.toLowerCase().contains(filter)
                     || row.songItem.folderName.toLowerCase().contains(filter)
                     || juce::String(row.songOrdinal).contains(filter))
            {
                displayedPlaylistRows.push_back(std::move(row));
            }
        }
    }
}

void LibraryPlaylistPanel::refreshList()
{
    const bool plMode = library.isPlaylistViewActive();
    const bool light = StageColours::sidebarIsLight;

    libraryTabBtn.setButtonText("Bibliothek (" + juce::String(library.getLibraryItems().size()) + ")");
    libraryTabBtn.setColour(juce::TextButton::buttonColourId,
                            !plMode ? (light ? juce::Colour(0xff0284c7) : StageColours::accentCyan.darker(0.35f))
                                    : StageColours::sidebarButtonBg);
    libraryTabBtn.setColour(juce::TextButton::textColourOffId,
                            !plMode ? juce::Colours::white : StageColours::sidebarText);

    playlistTabBtn.setColour(juce::TextButton::buttonColourId,
                             plMode ? (light ? juce::Colour(0xff059669) : StageColours::startGreen.darker(0.35f))
                                    : StageColours::sidebarButtonBg);
    playlistTabBtn.setColour(juce::TextButton::textColourOffId,
                             plMode ? juce::Colours::white : StageColours::sidebarText);

    playlistSelector.setVisible(plMode);
    openEditorBtn.setVisible(plMode);
    roundJumpSelector.setVisible(plMode);
    addToPlaylistBtn.setVisible(!plMode);

    rebuildPlaylistAndRoundSelectors();
    rebuildDisplayedItems();
    listBox.updateContent();
    resized();
    repaint();
}

void LibraryPlaylistPanel::addSelectedLibrarySongToPlaylist()
{
    const int sel = listBox.getSelectedRow();
    if (sel < 0 || static_cast<size_t>(sel) >= displayedLibraryItems.size())
        return;

    if (library.getPlaylists().empty())
        library.createPlaylist("Gig-Playlist 1");

    if (library.addSongToActivePlaylist(displayedLibraryItems[static_cast<size_t>(sel)].folderName))
    {
        rebuildPlaylistAndRoundSelectors();
        if (onPlaylistsOrModeChanged) onPlaylistsOrModeChanged();
    }
}

void LibraryPlaylistPanel::promptEditFixedSongId(const SongLibraryItem& item)
{
    auto settings = library.getSettingsForSong(item.folderName);
    const int currentId = (settings.fixedSongId > 0) ? settings.fixedSongId : item.parsedPrefixNumber;
    const int zeroBased = std::max(0, currentId - 1);
    const int curPc  = (currentId > 0) ? (zeroBased % 128) : 0;
    const int curBank = (currentId > 0) ? (zeroBased / 128) : 0;
    const int curLsb = curBank % 128;
    const int curMsb = curBank / 128;

    auto* aw = new juce::AlertWindow(
        utf8("BandHelper Bank+PC / Feste Song-ID"),
        utf8("Song: \"") + item.title + utf8("\"\n"
             "Diese Zuweisung ist fest mit diesem Song verknüpft und ändert sich niemals, "
             "wenn andere Songs gelöscht oder hinzugefügt werden.\n"
             "(Bank MSB/LSB/PC jeweils 0–127 aus BandHelper; alle leer/negativ = Ordnernummer verwenden)"),
        juce::MessageBoxIconType::NoIcon,
        this);

    aw->addTextEditor("msb", juce::String(curMsb), "Bank MSB (CC #0, 0-127):");
    aw->addTextEditor("lsb", juce::String(curLsb), "Bank LSB (CC #32, 0-127):");
    aw->addTextEditor("pc",  juce::String(curPc),  "Program Change (0-127):");
    aw->addButton("Speichern", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton(utf8("Zurücksetzen"), 2);
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    const juce::String folderKey = item.folderName;
    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, folderKey](int res)
    {
        if (res == 1)
        {
            const int msb = juce::jlimit(0, 127, aw->getTextEditorContents("msb").trim().getIntValue());
            const int lsb = juce::jlimit(0, 127, aw->getTextEditorContents("lsb").trim().getIntValue());
            const int pc  = juce::jlimit(0, 127, aw->getTextEditorContents("pc").trim().getIntValue());

            const int computedId = ((msb * 128) + lsb) * 128 + pc + 1;
            const auto conflictFolder = library.findConflictForFixedSongId(computedId, folderKey);
            if (conflictFolder.isNotEmpty())
            {
                auto* warn = new juce::AlertWindow(
                    utf8("MIDI-Doppelbelegung verhindern"),
                    SongLibraryManager::formatSongIdAsBankPc(computedId)
                        + utf8(" ist bereits an \"") + conflictFolder
                        + utf8("\" vergeben!\n\nDort entfernen und diesem Song zuweisen?"),
                    juce::MessageBoxIconType::WarningIcon,
                    this);
                warn->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                warn->addButton(utf8("Neu zuweisen"), 1);
                warn->enterModalState(true, juce::ModalCallbackFunction::create([this, folderKey, conflictFolder, computedId](int wr)
                {
                    if (wr == 1)
                    {
                        auto other = library.getSettingsForSong(conflictFolder);
                        other.fixedSongId = 0;
                        library.setSettingsForSong(conflictFolder, other);

                        auto s = library.getSettingsForSong(folderKey);
                        s.fixedSongId = computedId;
                        library.setSettingsForSong(folderKey, s);
                        refreshList();
                        if (onPlaylistsOrModeChanged) onPlaylistsOrModeChanged();
                    }
                }), true);
                return;
            }

            auto s = library.getSettingsForSong(folderKey);
            s.fixedSongId = computedId;
            library.setSettingsForSong(folderKey, s);
            refreshList();
            if (onPlaylistsOrModeChanged) onPlaylistsOrModeChanged();
        }
        else if (res == 2)
        {
            auto s = library.getSettingsForSong(folderKey);
            s.fixedSongId = 0;
            library.setSettingsForSong(folderKey, s);
            refreshList();
            if (onPlaylistsOrModeChanged) onPlaylistsOrModeChanged();
        }
    }), true);
}

int LibraryPlaylistPanel::getNumRows()
{
    return library.isPlaylistViewActive()
        ? static_cast<int>(displayedPlaylistRows.size())
        : static_cast<int>(displayedLibraryItems.size());
}

void LibraryPlaylistPanel::paintListBoxItem(int rowNumber,
                                            juce::Graphics& g,
                                            int width,
                                            int height,
                                            bool rowIsSelected)
{
    auto bounds = juce::Rectangle<float>(2.0f, 1.5f, static_cast<float>(width - 4), static_cast<float>(height - 3));

    if (library.isPlaylistViewActive())
    {
        if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= displayedPlaylistRows.size())
            return;

        const auto& row = displayedPlaylistRows[static_cast<size_t>(rowNumber)];
        if (row.isRoundMarker)
        {
            g.setColour(StageColours::warningAmber.withAlpha(StageColours::sidebarIsLight ? 0.28f : 0.22f));
            g.fillRoundedRectangle(bounds, 5.0f);
            g.setColour(StageColours::warningAmber);
            g.drawRoundedRectangle(bounds, 5.0f, 1.3f);

            g.setColour(StageColours::sidebarIsLight ? juce::Colour(0xff92400e) : StageColours::warningAmber.brighter(0.3f));
            g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
            g.drawText(utf8("━━  ") + row.roundTitle.toUpperCase() + utf8("  ━━"),
                       bounds.reduced(8.0f, 0.0f), juce::Justification::centred, true);
            return;
        }

        // 1. Wurde eine konkrete Playlist-Position gewählt -> NUR diese eine UID grün markieren!
        // 2. Wurde der Song per Bibliothek/MIDI geladen (keine UID) -> alle Vorkommen in der Playlist grün markieren!
        const bool isExactActive = (activePlaylistEntryUid.isNotEmpty()
                                    && row.entryUid == activePlaylistEntryUid);
        const bool isLibraryMatchActive = (activePlaylistEntryUid.isEmpty()
                                           && activeLoadedFolderName.isNotEmpty()
                                           && row.songItem.folderName == activeLoadedFolderName);
        const bool isHighlighted = isExactActive || isLibraryMatchActive;

        int libraryMatchCount = 0;
        if (isLibraryMatchActive)
        {
            for (const auto& r : displayedPlaylistRows)
                if (!r.isRoundMarker && r.songItem.folderName == activeLoadedFolderName)
                    ++libraryMatchCount;
        }

        const bool isQueuedExact = (queuedPlaylistEntryUid.isNotEmpty()
                                    && row.entryUid == queuedPlaylistEntryUid);
        const bool isQueuedByFolder = (queuedPlaylistEntryUid.isEmpty()
                                       && queuedFolderName.isNotEmpty()
                                       && row.songItem.folderName == queuedFolderName);
        const bool isQueuedRow = !isHighlighted && (isQueuedExact || isQueuedByFolder);

        const auto& item = row.songItem;
        const auto settings = library.getSettingsForSong(item.folderName);

        if (isHighlighted)
        {
            g.setColour(StageColours::startGreen.withAlpha(StageColours::sidebarIsLight ? 0.28f : 0.22f));
            g.fillRoundedRectangle(bounds, 5.0f);
            g.setColour(StageColours::startGreen);
            g.drawRoundedRectangle(bounds, 5.0f, 1.6f);
        }
        else if (isQueuedRow)
        {
            g.setColour(StageColours::warningAmber.withAlpha(StageColours::sidebarIsLight ? 0.26f : 0.20f));
            g.fillRoundedRectangle(bounds, 5.0f);
            g.setColour(StageColours::warningAmber);
            g.drawRoundedRectangle(bounds, 5.0f, 1.5f);
        }
        else if (rowIsSelected)
        {
            g.setColour(StageColours::sidebarNumber.withAlpha(0.16f));
            g.fillRoundedRectangle(bounds, 5.0f);
        }
        else if ((rowNumber % 2) == 1)
        {
            g.setColour(StageColours::sidebarRowAlt);
            g.fillRoundedRectangle(bounds, 4.0f);
        }

        auto inner = juce::Rectangle<int>(8, 0, width - 14, height);
        g.setColour(isHighlighted ? (StageColours::sidebarIsLight ? juce::Colour(0xff047857) : StageColours::startGreen)
                                  : (isQueuedRow ? (StageColours::sidebarIsLight ? juce::Colour(0xffb45309) : StageColours::warningAmber)
                                                 : StageColours::sidebarNumber));
        g.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
        g.drawText(juce::String::formatted("%03d", row.songOrdinal),
                   inner.removeFromLeft(40), juce::Justification::centredLeft, false);

        auto drawMiniTag = [&](const juce::String& txt, juce::Colour col)
        {
            const int w = std::max(30, txt.length() * 7 + 8);
            auto tagRect = inner.removeFromRight(w).withSizeKeepingCentre(w - 2, 18).toFloat();
            inner.removeFromRight(3);
            g.setColour(col.withAlpha(StageColours::sidebarIsLight ? 0.22f : 0.20f));
            g.fillRoundedRectangle(tagRect, 3.5f);
            g.setColour(StageColours::sidebarIsLight ? col.darker(0.35f) : col);
            g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
            g.drawText(txt, tagRect, juce::Justification::centred, false);
        };

        if (isQueuedRow)
            drawMiniTag(utf8("NÄCHSTER"), StageColours::warningAmber);
        if (isLibraryMatchActive && libraryMatchCount > 1)
            drawMiniTag(juce::String(libraryMatchCount) + utf8("×"), StageColours::startGreen);
        const auto swMode = settings.getEffectiveSwitchMode();
        if (swMode == PlaybackSwitchMode::BlockDuringPlayback)
            drawMiniTag("SPERRE", StageColours::warningAmber);
        else if (swMode == PlaybackSwitchMode::QueueUntilStop)
            drawMiniTag("QUEUE", StageColours::accentCyan);
        if (std::abs(settings.playbackSpeed - 1.0) >= 0.005)
            drawMiniTag(juce::String(static_cast<int>(std::round(settings.playbackSpeed * 100.0))) + "%", StageColours::accentCyan);
        if (settings.hasStartCue || settings.hasEndCue)
            drawMiniTag("CUE", StageColours::startGreen);

        g.setColour(StageColours::sidebarText);
        g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle((isHighlighted || isQueuedRow) ? "Bold" : "Regular")));
        g.drawText(item.title, inner, juce::Justification::centredLeft, true);
        return;
    }

    // Gesamtbibliothek-Modus
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= displayedLibraryItems.size())
        return;

    const auto& item = displayedLibraryItems[static_cast<size_t>(rowNumber)];
    const bool isActiveLoaded = (activePlaylistEntryUid.isEmpty() && item.folderName == activeLoadedFolderName);
    const bool isQueuedLib = (!isActiveLoaded && queuedFolderName.isNotEmpty() && item.folderName == queuedFolderName);
    const auto settings = library.getSettingsForSong(item.folderName);

    if (isActiveLoaded)
    {
        g.setColour(StageColours::startGreen.withAlpha(StageColours::sidebarIsLight ? 0.28f : 0.20f));
        g.fillRoundedRectangle(bounds, 5.0f);
        g.setColour(StageColours::startGreen);
        g.drawRoundedRectangle(bounds, 5.0f, 1.5f);
    }
    else if (isQueuedLib)
    {
        g.setColour(StageColours::warningAmber.withAlpha(StageColours::sidebarIsLight ? 0.26f : 0.20f));
        g.fillRoundedRectangle(bounds, 5.0f);
        g.setColour(StageColours::warningAmber);
        g.drawRoundedRectangle(bounds, 5.0f, 1.5f);
    }
    else if (rowIsSelected)
    {
        g.setColour(StageColours::sidebarNumber.withAlpha(0.18f));
        g.fillRoundedRectangle(bounds, 5.0f);
    }
    else if ((rowNumber % 2) == 1)
    {
        g.setColour(StageColours::sidebarRowAlt);
        g.fillRoundedRectangle(bounds, 4.0f);
    }

    auto inner = juce::Rectangle<int>(10, 0, width - 16, height);

    auto drawMiniTag = [&](const juce::String& txt, juce::Colour col)
    {
        const int w = std::max(30, txt.length() * 7 + 8);
        auto tagRect = inner.removeFromRight(w).withSizeKeepingCentre(w - 2, 18).toFloat();
        inner.removeFromRight(3);
        g.setColour(col.withAlpha(StageColours::sidebarIsLight ? 0.22f : 0.20f));
        g.fillRoundedRectangle(tagRect, 3.5f);
        g.setColour(StageColours::sidebarIsLight ? col.darker(0.35f) : col);
        g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
        g.drawText(txt, tagRect, juce::Justification::centred, false);
    };

    if (isQueuedLib)
        drawMiniTag(utf8("NÄCHSTER"), StageColours::warningAmber);
    const auto swModeLib = settings.getEffectiveSwitchMode();
    if (swModeLib == PlaybackSwitchMode::BlockDuringPlayback)
        drawMiniTag("SPERRE", StageColours::warningAmber);
    else if (swModeLib == PlaybackSwitchMode::QueueUntilStop)
        drawMiniTag("QUEUE", StageColours::accentCyan);
    if (std::abs(settings.playbackSpeed - 1.0) >= 0.005)
        drawMiniTag(juce::String(static_cast<int>(std::round(settings.playbackSpeed * 100.0))) + "%", StageColours::accentCyan);
    if (settings.hasStartCue || settings.hasEndCue)
        drawMiniTag("CUE", StageColours::startGreen);
    if (settings.customMidiTrigger.isValid())
        drawMiniTag("MIDI", juce::Colour(0xff9333ea));

    g.setColour(StageColours::sidebarText);
    g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle((isActiveLoaded || isQueuedLib) ? "Bold" : "Regular")));
    g.drawText(item.title, inner, juce::Justification::centredLeft, true);
}

void LibraryPlaylistPanel::listBoxItemClicked(int row, const juce::MouseEvent& event)
{
    if (library.isPlaylistViewActive())
    {
        if (row < 0 || static_cast<size_t>(row) >= displayedPlaylistRows.size())
            return;

        const auto& plRow = displayedPlaylistRows[static_cast<size_t>(row)];
        if (plRow.isRoundMarker)
        {
            // Klick direkt auf Runden-Banner -> Ersten Song dieser Runde laden!
            for (size_t i = static_cast<size_t>(row) + 1; i < displayedPlaylistRows.size(); ++i)
            {
                if (displayedPlaylistRows[i].isRoundMarker)
                    break;
                listBox.selectRow(static_cast<int>(i));
                if (onSongSelected)
                    onSongSelected(displayedPlaylistRows[i].songItem, displayedPlaylistRows[i].entryUid);
                return;
            }
            return;
        }

        if (onSongSelected)
            onSongSelected(plRow.songItem, plRow.entryUid);
        return;
    }

    if (row < 0 || static_cast<size_t>(row) >= displayedLibraryItems.size())
        return;

    if (event.mods.isPopupMenu())
    {
        if (liveLockActive)
            return;
        const auto clickedItem = displayedLibraryItems[static_cast<size_t>(row)];
        juce::PopupMenu m;
        m.addItem(1, utf8("Zur aktiven Playlist hinzufügen"));
        m.addSeparator();
        m.addItem(2, utf8("BandHelper Bank+PC / Feste Song-ID festlegen..."));
        m.addItem(3, utf8("Per MIDI Learn direkt aus BandHelper übernehmen"));
        m.showMenuAsync(juce::PopupMenu::Options(), [this, clickedItem](int r)
        {
            if (r == 1) addSelectedLibrarySongToPlaylist();
            else if (r == 2) promptEditFixedSongId(clickedItem);
            else if (r == 3 && onRequestMidiLearnForSong) onRequestMidiLearnForSong(clickedItem);
        });
        return;
    }

    if (onSongSelected)
        onSongSelected(displayedLibraryItems[static_cast<size_t>(row)], {});
}

void LibraryPlaylistPanel::resized()
{
    auto area = getLocalBounds().reduced(10, 10);

    auto topRow = area.removeFromTop(28);
    singleFolderBtn.setBounds(topRow.removeFromRight(92));
    topRow.removeFromRight(4);
    rescanBtn.setBounds(topRow.removeFromRight(30));
    topRow.removeFromRight(4);
    chooseRootBtn.setBounds(topRow);

    area.removeFromTop(6);
    auto tabRow = area.removeFromTop(28);
    const int halfW = (tabRow.getWidth() - 4) / 2;
    libraryTabBtn.setBounds(tabRow.removeFromLeft(halfW));
    tabRow.removeFromLeft(4);
    playlistTabBtn.setBounds(tabRow);

    area.removeFromTop(6);
    auto searchRow = area.removeFromTop(26);
    clearSearchBtn.setBounds(searchRow.removeFromRight(26));
    searchRow.removeFromRight(4);
    searchBox.setBounds(searchRow);
    area.removeFromTop(6);

    if (library.isPlaylistViewActive())
    {
        auto plRow = area.removeFromTop(28);
        openEditorBtn.setBounds(plRow.removeFromRight(96));
        plRow.removeFromRight(5);
        playlistSelector.setBounds(plRow);

        area.removeFromTop(5);
        roundJumpSelector.setBounds(area.removeFromTop(27));
        area.removeFromTop(6);
    }
    else
    {
        addToPlaylistBtn.setBounds(area.removeFromTop(26));
        area.removeFromTop(6);
    }

    auto bottomNav = area.removeFromBottom(32);
    const int navHalf = (bottomNav.getWidth() - 6) / 2;
    prevSongBtn.setBounds(bottomNav.removeFromLeft(navHalf));
    bottomNav.removeFromLeft(6);
    nextSongBtn.setBounds(bottomNav);

    area.removeFromBottom(6);
    listBox.setBounds(area);
}

void LibraryPlaylistPanel::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(StageColours::sidebarPanel);
    g.fillRoundedRectangle(bounds, 10.0f);
    g.setColour(StageColours::sidebarBorder);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.4f);
}

} // namespace stage
