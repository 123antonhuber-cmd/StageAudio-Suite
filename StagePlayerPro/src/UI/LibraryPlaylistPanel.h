#pragma once

#include "Library/SongLibraryManager.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <optional>
#include <vector>

namespace stage
{

class LibraryPlaylistPanel : public juce::Component,
                             public juce::ListBoxModel
{
public:
    explicit LibraryPlaylistPanel(SongLibraryManager& libraryRef);

    void refreshList();
    void applyThemeColours();
    void setLiveLockEnabled(bool locked);
    bool isLiveLockEnabled() const noexcept { return liveLockActive; }

    /**
     * Markiert die tatsächlich aktive Song-Instanz:
     * - Wurde der Song aus einer Playlist geladen, ist playlistEntryUid gesetzt ->
     *   selbst wenn derselbe Song mehrfach in der Playlist liegt, wird NUR diese Position markiert!
     */
    void setActiveLoadedState(const juce::String& folderName, const juce::String& playlistEntryUid);
    void setQueuedLoadedState(const juce::String& folderName, const juce::String& playlistEntryUid);
    void resetLastKnownPlaylistRowIndex() noexcept { lastKnownPlaylistRowIndex = -1; }
    const juce::String& getActivePlaylistEntryUid() const noexcept { return activePlaylistEntryUid; }

    void stepSelectionBy(int delta);
    void jumpToRoundIndex(int roundIndexInList, bool allowLoadFirstSong);

    std::optional<SongLibraryItem> peekNextSongForPreload() const;

    std::function<void()> onChooseRootFolder;
    std::function<void()> onChooseSingleFolder;
    std::function<void()> onOpenPlaylistEditor;
    std::function<void(const SongLibraryItem& item, const juce::String& playlistEntryUid)> onSongSelected;
    std::function<void(const SongLibraryItem& item)> onRequestMidiLearnForSong;
    std::function<void()> onPlaylistsOrModeChanged;

    // --- juce::ListBoxModel ---
    int getNumRows() override;
    void paintListBoxItem(int rowNumber,
                          juce::Graphics& g,
                          int width,
                          int height,
                          bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& event) override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void rebuildDisplayedItems();
    void rebuildPlaylistAndRoundSelectors();
    void addSelectedLibrarySongToPlaylist();
    void promptEditFixedSongId(const SongLibraryItem& item);

    SongLibraryManager& library;

    juce::TextButton chooseRootBtn   { utf8("Hauptordner...") };
    juce::TextButton rescanBtn       { utf8("↻") };
    juce::TextButton singleFolderBtn { "Einzelsong..." };

    juce::TextButton libraryTabBtn   { "Bibliothek (0)" };
    juce::TextButton playlistTabBtn  { "Playlist" };

    juce::TextEditor searchBox;
    juce::TextButton clearSearchBtn  { utf8("×") };

    // Playlist-Auswahl, 2-Fenster-Editor & Runden-Schnellsprung
    juce::ComboBox playlistSelector;
    juce::TextButton openEditorBtn   { "Bearbeiten..." };
    juce::ComboBox roundJumpSelector;

    juce::TextButton addToPlaylistBtn { utf8("+ Zur aktiven Playlist hinzufügen") };

    juce::ListBox listBox { "SongList", this };

    juce::TextButton prevSongBtn { utf8("◀ Zurück") };
    juce::TextButton nextSongBtn { utf8("Weiter ▶") };

    // Gefilterte Ansichtsdaten (entweder Bibliothek oder Playlist inkl. Runden)
    std::vector<SongLibraryItem> displayedLibraryItems;
    std::vector<ResolvedPlaylistRow> displayedPlaylistRows;
    std::vector<PlaylistRoundJumpInfo> availableRounds;

    juce::String activeLoadedFolderName;
    juce::String activePlaylistEntryUid;
    juce::String queuedFolderName;
    juce::String queuedPlaylistEntryUid;
    int lastKnownPlaylistRowIndex { -1 };
    bool suppressComboCallbacks { false };
    bool liveLockActive { false };
};

} // namespace stage
