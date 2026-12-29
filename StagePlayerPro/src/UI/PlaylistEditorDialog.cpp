#include "PlaylistEditorDialog.h"
#include "BandHelperImportDialog.h"
#include "Library/BandHelperImporter.h"
#include <algorithm>

namespace stage
{

// =============================================================================
// Ziehbare Runden-Vorlage ("=== Neue Runde hierher ziehen ===")
// =============================================================================
class PlaylistEditorContent::DraggableRoundBadge : public juce::Component,
                                                   public juce::SettableTooltipClient
{
public:
    explicit DraggableRoundBadge(PlaylistEditorContent& o) : owner(o)
    {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        setTooltip(utf8("Ziehe dieses Feld per Drag & Drop an die gewünschte Stelle in der Playlist rechts (oder klicke darauf)"));
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(StageColours::warningAmber.withAlpha(0.18f));
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(StageColours::warningAmber);
        g.drawRoundedRectangle(b, 6.0f, 1.2f);
        g.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
        g.drawText(utf8("☰  Runden-Marke ziehen"), b, juce::Justification::centred, false);
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() > 4 && !owner.isDragAndDropActive())
            owner.startDragging("NEW_ROUND", this);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!e.mouseWasDraggedSinceMouseDown())
            owner.promptInsertRound(-1);
    }

private:
    PlaylistEditorContent& owner;
};

// =============================================================================
// Linkes Fenster: Gesamtbibliothek (Drag-Quelle + Drop-Ziel zum Entfernen aus Playlist)
// =============================================================================
class PlaylistEditorContent::LibrarySourceList : public juce::ListBox,
                                                 public juce::ListBoxModel,
                                                 public juce::DragAndDropTarget
{
public:
    explicit LibrarySourceList(PlaylistEditorContent& o)
        : juce::ListBox("LibrarySource", nullptr), owner(o)
    {
        setModel(this);
        setRowHeight(34);
        setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
        setColour(juce::ListBox::outlineColourId, StageColours::border);
        setOutlineThickness(1);
    }

    int getNumRows() override
    {
        return static_cast<int>(owner.filteredLibraryItems.size());
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.filteredLibraryItems.size())
            return;

        const auto& item = owner.filteredLibraryItems[static_cast<size_t>(row)];
        auto b = juce::Rectangle<float>(2.0f, 1.5f, static_cast<float>(width - 4), static_cast<float>(height - 3));

        if (selected)
            g.setColour(StageColours::accentCyan.withAlpha(0.22f));
        else if ((row % 2) == 1)
            g.setColour(StageColours::bgPanel.withAlpha(0.55f));
        else
            g.setColour(StageColours::bgCard.withAlpha(0.35f));
        g.fillRoundedRectangle(b, 4.5f);

        auto inner = juce::Rectangle<int>(10, 0, width - 18, height);

        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.5f)));
        g.drawText(utf8("⇢ ziehen"), inner.removeFromRight(58), juce::Justification::centredRight, false);

        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(13.5f)));
        g.drawText(item.title, inner, juce::Justification::centredLeft, true);
    }

    juce::var getDragSourceDescription(const juce::SparseSet<int>& selectedRows) override
    {
        if (selectedRows.isEmpty())
            return {};
        const int r = selectedRows[0];
        if (r < 0 || static_cast<size_t>(r) >= owner.filteredLibraryItems.size())
            return {};
        return "LIB_SONG:" + owner.filteredLibraryItems[static_cast<size_t>(r)].folderName;
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.filteredLibraryItems.size())
            return;
        owner.library.insertSongIntoActivePlaylist(owner.filteredLibraryItems[static_cast<size_t>(row)].folderName, -1);
        owner.refreshBothPanes();
        owner.notifyModified();
    }

    // Zieht man einen Eintrag aus der rechten Playlist zurück nach links -> aus Playlist entfernen!
    bool isInterestedInDragSource(const SourceDetails& details) override
    {
        return details.description.toString().startsWith("PL_ROW:");
    }

    void itemDropped(const SourceDetails& details) override
    {
        const auto desc = details.description.toString();
        if (desc.startsWith("PL_ROW:"))
        {
            const int rawIdx = desc.substring(7).getIntValue();
            if (owner.library.removeEntryFromActivePlaylist(rawIdx))
            {
                owner.refreshBothPanes();
                owner.notifyModified();
            }
        }
    }

private:
    PlaylistEditorContent& owner;
};

// =============================================================================
// Rechtes Fenster: Aktive Gig-Playlist & Runden (Drag-Quelle + präzises Drop-Ziel)
// =============================================================================
class PlaylistEditorContent::PlaylistTargetList : public juce::ListBox,
                                                  public juce::ListBoxModel,
                                                  public juce::DragAndDropTarget
{
public:
    explicit PlaylistTargetList(PlaylistEditorContent& o)
        : juce::ListBox("PlaylistTarget", nullptr), owner(o)
    {
        setModel(this);
        setRowHeight(36);
        setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
        setColour(juce::ListBox::outlineColourId, StageColours::border);
        setOutlineThickness(1);
    }

    int getNumRows() override
    {
        return static_cast<int>(owner.playlistRows.size());
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.playlistRows.size())
            return;

        const auto& item = owner.playlistRows[static_cast<size_t>(row)];
        auto b = juce::Rectangle<float>(3.0f, 2.0f, static_cast<float>(width - 6), static_cast<float>(height - 4));

        if (item.isRoundMarker)
        {
            // Markante Runden-Trennmarke
            g.setColour(selected ? StageColours::warningAmber.withAlpha(0.34f)
                                 : StageColours::warningAmber.withAlpha(0.18f));
            g.fillRoundedRectangle(b, 5.0f);
            g.setColour(StageColours::warningAmber);
            g.drawRoundedRectangle(b, 5.0f, 1.3f);

            auto inner = juce::Rectangle<int>(12, 0, width - 20, height);
            auto delRect = inner.removeFromRight(26);
            g.setColour(StageColours::stopRed);
            g.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));
            g.drawText("x", delRect, juce::Justification::centred, false);

            g.setColour(StageColours::warningAmber.brighter(0.25f));
            g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
            g.drawText(utf8("━━  ") + item.roundTitle.toUpperCase() + utf8("  ━━   (Doppelklick zum Umbenennen)"),
                       inner, juce::Justification::centredLeft, true);
            return;
        }

        if (selected)
            g.setColour(StageColours::startGreen.withAlpha(0.22f));
        else if ((row % 2) == 1)
            g.setColour(StageColours::bgPanel.withAlpha(0.60f));
        else
            g.setColour(StageColours::bgCard.withAlpha(0.45f));
        g.fillRoundedRectangle(b, 4.5f);

        auto inner = juce::Rectangle<int>(10, 0, width - 18, height);

        // Löschen-Symbol rechts
        auto delRect = inner.removeFromRight(26);
        g.setColour(StageColours::stopRed.withAlpha(0.85f));
        g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
        g.drawText("x", delRect, juce::Justification::centred, false);

        // Drag-Griff + laufende Songnummer in der Playlist
        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(12.5f)));
        g.drawText(utf8("☰"), inner.removeFromLeft(20), juce::Justification::centredLeft, false);

        g.setColour(StageColours::startGreen);
        g.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
        g.drawText(juce::String::formatted("%03d", item.songOrdinal),
                   inner.removeFromLeft(40), juce::Justification::centredLeft, false);

        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.5f)));
        g.drawText(item.songItem.folderName, inner.removeFromRight(135), juce::Justification::centredRight, true);
        inner.removeFromRight(8);

        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(13.5f)));
        g.drawText(item.songItem.title, inner, juce::Justification::centredLeft, true);
    }

    juce::var getDragSourceDescription(const juce::SparseSet<int>& selectedRows) override
    {
        if (selectedRows.isEmpty())
            return {};
        const int r = selectedRows[0];
        if (r < 0 || static_cast<size_t>(r) >= owner.playlistRows.size())
            return {};
        return "PL_ROW:" + juce::String(owner.playlistRows[static_cast<size_t>(r)].rawEntryIndex);
    }

    void listBoxItemClicked(int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.playlistRows.size())
            return;

        // Klick auf das 'x' ganz rechts löscht den Eintrag direkt
        if (e.x >= getWidth() - 38)
        {
            const int rawIdx = owner.playlistRows[static_cast<size_t>(row)].rawEntryIndex;
            if (owner.library.removeEntryFromActivePlaylist(rawIdx))
            {
                owner.refreshBothPanes();
                owner.notifyModified();
            }
        }
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.playlistRows.size() || e.x >= getWidth() - 38)
            return;

        const auto& r = owner.playlistRows[static_cast<size_t>(row)];
        if (r.isRoundMarker)
            owner.promptRenameRound(r.rawEntryIndex, r.roundTitle);
    }

    bool isInterestedInDragSource(const SourceDetails& details) override
    {
        const auto d = details.description.toString();
        return d.startsWith("LIB_SONG:") || d.startsWith("PL_ROW:") || d == "NEW_ROUND";
    }

    int computeInsertRowFromY(int localY) const
    {
        const int scrollY = getViewport() != nullptr ? getViewport()->getViewPositionY() : 0;
        const int contentY = localY + scrollY;
        const int rh = std::max(1, getRowHeight());
        return juce::jlimit(0, static_cast<int>(owner.playlistRows.size()), (contentY + rh / 2) / rh);
    }

    int rowIndexToRawInsertIndex(int visualInsertRow) const
    {
        if (visualInsertRow <= 0 || owner.playlistRows.empty())
            return 0;
        if (static_cast<size_t>(visualInsertRow) >= owner.playlistRows.size())
        {
            const auto* pl = owner.library.getActivePlaylist();
            return (pl != nullptr) ? static_cast<int>(pl->entries.size()) : 0;
        }
        return owner.playlistRows[static_cast<size_t>(visualInsertRow)].rawEntryIndex;
    }

    void itemDragEnter(const SourceDetails& details) override
    {
        hoverInsertRow = computeInsertRowFromY(details.localPosition.y);
        repaint();
    }

    void itemDragMove(const SourceDetails& details) override
    {
        const int nextRow = computeInsertRowFromY(details.localPosition.y);
        if (nextRow != hoverInsertRow)
        {
            hoverInsertRow = nextRow;
            repaint();
        }
    }

    void itemDragExit(const SourceDetails&) override
    {
        hoverInsertRow = -1;
        repaint();
    }

    void itemDropped(const SourceDetails& details) override
    {
        const int visRow = computeInsertRowFromY(details.localPosition.y);
        const int rawInsertIdx = rowIndexToRawInsertIndex(visRow);
        hoverInsertRow = -1;

        const auto desc = details.description.toString();
        if (desc.startsWith("LIB_SONG:"))
        {
            const auto folder = desc.substring(9);
            owner.library.insertSongIntoActivePlaylist(folder, rawInsertIdx);
            owner.refreshBothPanes();
            owner.notifyModified();
        }
        else if (desc.startsWith("PL_ROW:"))
        {
            const int fromRaw = desc.substring(7).getIntValue();
            owner.library.moveEntryInActivePlaylist(fromRaw, rawInsertIdx);
            owner.refreshBothPanes();
            owner.notifyModified();
        }
        else if (desc == "NEW_ROUND")
        {
            owner.promptInsertRound(rawInsertIdx);
        }

        repaint();
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        if (hoverInsertRow < 0)
            return;

        const int scrollY = getViewport() != nullptr ? getViewport()->getViewPositionY() : 0;
        const int y = hoverInsertRow * getRowHeight() - scrollY;
        const float yf = static_cast<float>(juce::jlimit(2, getHeight() - 3, y));

        g.setColour(StageColours::accentCyan);
        g.fillRect(juce::Rectangle<float>(8.0f, yf - 1.5f, static_cast<float>(getWidth() - 16), 3.0f));
        g.fillEllipse(5.0f, yf - 4.0f, 8.0f, 8.0f);
        g.fillEllipse(static_cast<float>(getWidth() - 13), yf - 4.0f, 8.0f, 8.0f);
    }

private:
    PlaylistEditorContent& owner;
    int hoverInsertRow { -1 };
};

// =============================================================================
// PlaylistEditorContent Implementierung
// =============================================================================
PlaylistEditorContent::PlaylistEditorContent(SongLibraryManager& libraryRef,
                                             std::function<void()> onPlaylistChangedCallback)
    : library(libraryRef),
      onPlaylistChanged(std::move(onPlaylistChangedCallback))
{
    if (library.getPlaylists().empty())
        library.createPlaylist("Gig-Playlist 1");

    setWantsKeyboardFocus(true);

    searchBox.setTextToShowWhenEmpty("Bibliothek durchsuchen...", StageColours::textMuted);
    searchBox.setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
    searchBox.setColour(juce::TextEditor::outlineColourId, StageColours::border);
    searchBox.setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    searchBox.onTextChange = [this]()
    {
        clearSearchBtn.setEnabled(searchBox.getText().isNotEmpty());
        rebuildLibraryFiltered();
        leftList->updateContent();
        leftList->repaint();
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

    leftList = std::make_unique<LibrarySourceList>(*this);
    addAndMakeVisible(*leftList);

    playlistBox.onChange = [this]()
    {
        if (suppressCombo) return;
        library.setActivePlaylistIndex(playlistBox.getSelectedItemIndex());
        refreshBothPanes();
        notifyModified();
    };
    addAndMakeVisible(playlistBox);

    newPlBtn.onClick = [this]() { promptNewPlaylist(); };
    addAndMakeVisible(newPlBtn);

    renamePlBtn.onClick = [this]() { promptRenamePlaylist(); };
    addAndMakeVisible(renamePlBtn);

    deletePlBtn.setColour(juce::TextButton::textColourOffId, StageColours::stopRed);
    deletePlBtn.onClick = [this]() { deleteCurrentPlaylist(); };
    addAndMakeVisible(deletePlBtn);

    addRoundBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.38f));
    addRoundBtn.setTooltip(utf8("Fügt eine neue Runden-Marke (z. B. Runde 1, Runde 2, Zugabe) ans Ende oder unter die Auswahl ein"));
    addRoundBtn.onClick = [this]()
    {
        const int sel = rightList->getSelectedRow();
        int rawIdx = -1;
        if (sel >= 0 && static_cast<size_t>(sel) < playlistRows.size())
            rawIdx = playlistRows[static_cast<size_t>(sel)].rawEntryIndex + 1;
        promptInsertRound(rawIdx);
    };
    addAndMakeVisible(addRoundBtn);

    importBandHelperBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.38f));
    importBandHelperBtn.setTooltip(utf8("Setlisten aus einer BandHelper-Exportdatei (.json) importieren"));
    importBandHelperBtn.onClick = [this]() { promptImportBandHelper(); };
    addAndMakeVisible(importBandHelperBtn);

    dragRoundBadge = std::make_unique<DraggableRoundBadge>(*this);
    addAndMakeVisible(*dragRoundBadge);

    rightList = std::make_unique<PlaylistTargetList>(*this);
    addAndMakeVisible(*rightList);

    refreshBothPanes();
    setSize(980, 660);
}

PlaylistEditorContent::~PlaylistEditorContent() = default;

void PlaylistEditorContent::notifyModified()
{
    if (onPlaylistChanged)
        onPlaylistChanged();
}

void PlaylistEditorContent::rebuildLibraryFiltered()
{
    filteredLibraryItems.clear();
    const auto filter = searchBox.getText().trim().toLowerCase();

    for (const auto& item : library.getLibraryItems())
    {
        if (filter.isEmpty()
            || item.title.toLowerCase().contains(filter)
            || item.folderName.toLowerCase().contains(filter)
            || juce::String(item.libraryNumber).contains(filter))
        {
            filteredLibraryItems.push_back(item);
        }
    }
}

void PlaylistEditorContent::rebuildPlaylistCombo()
{
    juce::ScopedValueSetter<bool> guard(suppressCombo, true);
    playlistBox.clear(juce::dontSendNotification);

    const auto& pls = library.getPlaylists();
    for (size_t i = 0; i < pls.size(); ++i)
        playlistBox.addItem(pls[i].name, static_cast<int>(i) + 1);

    if (library.getActivePlaylistIndex() >= 0 && static_cast<size_t>(library.getActivePlaylistIndex()) < pls.size())
        playlistBox.setSelectedItemIndex(library.getActivePlaylistIndex(), juce::dontSendNotification);
}

void PlaylistEditorContent::refreshBothPanes()
{
    rebuildLibraryFiltered();
    rebuildPlaylistCombo();
    playlistRows = library.getResolvedActivePlaylistRows();

    leftList->updateContent();
    leftList->repaint();
    rightList->updateContent();
    rightList->repaint();
    repaint();
}

void PlaylistEditorContent::promptNewPlaylist()
{
    auto* aw = new juce::AlertWindow("Neue Gig-Playlist anlegen",
                                     "Name der neuen Playlist:",
                                     juce::MessageBoxIconType::NoIcon,
                                     this);
    aw->addTextEditor("name", "Gig " + juce::String(library.getPlaylists().size() + 1), "Name:");
    aw->addButton("Erstellen", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int r)
    {
        if (r == 1)
        {
            library.createPlaylist(aw->getTextEditorContents("name"));
            refreshBothPanes();
            notifyModified();
        }
    }), true);
}

void PlaylistEditorContent::promptRenamePlaylist()
{
    const auto* pl = library.getActivePlaylist();
    if (pl == nullptr) return;

    auto* aw = new juce::AlertWindow("Playlist umbenennen",
                                     "Neuer Name der Playlist:",
                                     juce::MessageBoxIconType::NoIcon,
                                     this);
    aw->addTextEditor("name", pl->name, "Name:");
    aw->addButton("Speichern", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int r)
    {
        if (r == 1)
        {
            library.renamePlaylist(library.getActivePlaylistIndex(), aw->getTextEditorContents("name"));
            refreshBothPanes();
            notifyModified();
        }
    }), true);
}

void PlaylistEditorContent::deleteCurrentPlaylist()
{
    const auto* pl = library.getActivePlaylist();
    if (pl == nullptr)
        return;

    const juce::String plName = pl->name;
    auto* aw = new juce::AlertWindow(
        utf8("Playlist löschen?"),
        utf8("Möchtest du die gesamte Playlist \"") + plName + utf8("\" wirklich unwiderruflich löschen?"),
        juce::MessageBoxIconType::WarningIcon,
        this);
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton(utf8("Löschen"), 1);

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this](int res)
    {
        if (res == 1 && library.deletePlaylist(library.getActivePlaylistIndex()))
        {
            if (library.getPlaylists().empty())
                library.createPlaylist("Gig-Playlist 1");
            refreshBothPanes();
            notifyModified();
        }
    }), true);
}

void PlaylistEditorContent::promptInsertRound(int insertAtIndex)
{
    const int nextNum = static_cast<int>(library.getRoundsInActivePlaylist().size()) + 1;
    auto* aw = new juce::AlertWindow(utf8("Runden-Marke einfügen"),
                                     utf8("Name der Runde (z. B. Runde 1, Dinner, Party, Zugabe):"),
                                     juce::MessageBoxIconType::NoIcon,
                                     this);
    aw->addTextEditor("title", "Runde " + juce::String(nextNum), "Runden-Titel:");
    aw->addButton(utf8("Einfügen"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, insertAtIndex](int r)
    {
        if (r == 1)
        {
            library.insertRoundIntoActivePlaylist(aw->getTextEditorContents("title"), insertAtIndex);
            refreshBothPanes();
            notifyModified();
        }
    }), true);
}

void PlaylistEditorContent::promptRenameRound(int rawEntryIndex, const juce::String& currentTitle)
{
    auto* aw = new juce::AlertWindow("Runde umbenennen",
                                     "Neuer Name dieser Runde:",
                                     juce::MessageBoxIconType::NoIcon,
                                     this);
    aw->addTextEditor("title", currentTitle, "Runden-Titel:");
    aw->addButton("Speichern", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, rawEntryIndex](int r)
    {
        if (r == 1)
        {
            library.renameRoundInActivePlaylist(rawEntryIndex, aw->getTextEditorContents("title"));
            refreshBothPanes();
            notifyModified();
        }
    }), true);
}

void PlaylistEditorContent::promptImportBandHelper()
{
    juce::File startDir = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Downloads");
    if (!startDir.isDirectory())
        startDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);

    importFileChooser = std::make_unique<juce::FileChooser>(
        utf8("BandHelper-Exportdatei (.json) zum Setlisten-Import auswählen"),
        startDir,
        "*.json");

    constexpr int chooserFlags = juce::FileBrowserComponent::openMode
                               | juce::FileBrowserComponent::canSelectFiles;

    importFileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (!file.existsAsFile())
            return;

        auto parsed = BandHelperImporter::parseFromFile(file, library);
        if (!parsed.ok)
        {
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::WarningIcon,
                utf8("BandHelper-Import fehlgeschlagen"),
                parsed.errorMessage);
            return;
        }

        BandHelperImportDialog::show(this, library, std::move(parsed), [this](const juce::String&)
        {
            refreshBothPanes();
            notifyModified();
        });
    });
}

bool PlaylistEditorContent::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        const int sel = rightList->getSelectedRow();
        if (sel >= 0 && static_cast<size_t>(sel) < playlistRows.size())
        {
            if (library.removeEntryFromActivePlaylist(playlistRows[static_cast<size_t>(sel)].rawEntryIndex))
            {
                refreshBothPanes();
                notifyModified();
                return true;
            }
        }
    }
    return false;
}

void PlaylistEditorContent::resized()
{
    auto area = getLocalBounds().reduced(14, 12);
    area.removeFromBottom(24); // Hinweistext unten

    const int leftW = static_cast<int>(area.getWidth() * 0.43f);
    leftPaneBounds = area.removeFromLeft(leftW);
    area.removeFromLeft(14);
    rightPaneBounds = area;

    // Linkes Fenster Layout
    auto lInner = leftPaneBounds.reduced(12, 10);
    lInner.removeFromTop(26); // Titel
    auto searchRow = lInner.removeFromTop(28);
    dragRoundBadge->setBounds(searchRow.removeFromRight(158));
    searchRow.removeFromRight(6);
    clearSearchBtn.setBounds(searchRow.removeFromRight(28));
    searchRow.removeFromRight(4);
    searchBox.setBounds(searchRow);
    lInner.removeFromTop(8);
    leftList->setBounds(lInner);

    // Rechtes Fenster Layout
    auto rInner = rightPaneBounds.reduced(12, 10);
    auto rTitleRow = rInner.removeFromTop(26); // Titel + BandHelper-Import
    importBandHelperBtn.setBounds(rTitleRow.removeFromRight(142).withHeight(24));
    auto plBar = rInner.removeFromTop(28);
    addRoundBtn.setBounds(plBar.removeFromRight(80));
    plBar.removeFromRight(6);
    deletePlBtn.setBounds(plBar.removeFromRight(66));
    plBar.removeFromRight(4);
    renamePlBtn.setBounds(plBar.removeFromRight(52));
    plBar.removeFromRight(4);
    newPlBtn.setBounds(plBar.removeFromRight(54));
    plBar.removeFromRight(6);
    playlistBox.setBounds(plBar);

    rInner.removeFromTop(8);
    rightList->setBounds(rInner);
}

void PlaylistEditorContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgMain);

    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(leftPaneBounds.toFloat(), 10.0f);
    g.fillRoundedRectangle(rightPaneBounds.toFloat(), 10.0f);

    g.setColour(StageColours::border);
    g.drawRoundedRectangle(leftPaneBounds.toFloat().reduced(0.5f), 10.0f, 1.2f);
    g.drawRoundedRectangle(rightPaneBounds.toFloat().reduced(0.5f), 10.0f, 1.2f);

    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
    g.drawText("1. GESAMTBIBLIOTHEK (" + juce::String(library.getLibraryItems().size()) + " SONGS)",
               leftPaneBounds.reduced(12, 10).removeFromTop(22),
               juce::Justification::centredLeft, false);

    int songCount = 0;
    int roundCount = 0;
    for (const auto& r : playlistRows)
    {
        if (r.isRoundMarker) ++roundCount;
        else ++songCount;
    }

    g.drawText("2. GIG-PLAYLIST (" + juce::String(songCount) + " SONGS, " + juce::String(roundCount) + " RUNDEN)",
               rightPaneBounds.reduced(12, 10).removeFromTop(22).withTrimmedRight(150),
               juce::Justification::centredLeft, true);

    auto footer = getLocalBounds().reduced(16, 6).removeFromBottom(20);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    g.drawText(utf8("Tipp: Songs oder Runden-Marken einfach per Drag & Drop nach rechts an jede Position ziehen • Rechts frei umsortieren • Doppelklick auf Runde benennt sie um."),
               footer, juce::Justification::centredLeft, true);
}

void PlaylistEditorDialog::show(juce::Component* parentComponent,
                                SongLibraryManager& library,
                                std::function<void()> onPlaylistChanged)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new PlaylistEditorContent(library, std::move(onPlaylistChanged)));
    opts.dialogTitle = utf8("Playlist & Runden bearbeiten (Drag & Drop)");
    opts.dialogBackgroundColour = StageColours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(820, 520, 1800, 1200);
}

} // namespace stage
