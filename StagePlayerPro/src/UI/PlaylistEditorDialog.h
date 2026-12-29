#pragma once

#include "Library/SongLibraryManager.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace stage
{

/**
 * Zweiseitiger Drag-&-Drop-Playlist- & Runden-Editor ("Bearbeiten"-Modus mit 2 Fenstern):
 * - Links: Durchsuchbare Gesamtbibliothek (Songs per Drag & Drop nach rechts ziehen oder doppelklicken)
 * - Rechts: Aktive Gig-Playlist inkl. Runden-Marken (per Drag & Drop frei sortierbar, Runden einfügen/umbenennen)
 */
class PlaylistEditorContent : public juce::Component,
                              public juce::DragAndDropContainer
{
public:
    PlaylistEditorContent(SongLibraryManager& libraryRef,
                          std::function<void()> onPlaylistChangedCallback);
    ~PlaylistEditorContent() override;

    void refreshBothPanes();

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    class LibrarySourceList;
    class PlaylistTargetList;
    class DraggableRoundBadge;

    void notifyModified();
    void rebuildLibraryFiltered();
    void rebuildPlaylistCombo();
    void promptNewPlaylist();
    void promptRenamePlaylist();
    void deleteCurrentPlaylist();
    void promptInsertRound(int insertAtIndex = -1);
    void promptRenameRound(int rawEntryIndex, const juce::String& currentTitle);
    void promptImportBandHelper();

    SongLibraryManager& library;
    std::function<void()> onPlaylistChanged;

    // Linkes Fenster: Bibliothek
    juce::TextEditor searchBox;
    juce::TextButton clearSearchBtn { utf8("×") };
    std::unique_ptr<LibrarySourceList> leftList;
    std::vector<SongLibraryItem> filteredLibraryItems;

    // Rechtes Fenster: Gig-Playlist + Runden
    juce::ComboBox playlistBox;
    juce::TextButton newPlBtn      { "+ Neu" };
    juce::TextButton renamePlBtn   { "Name" };
    juce::TextButton deletePlBtn   { utf8("Löschen") };
    juce::TextButton addRoundBtn   { "+ Runde" };
    juce::TextButton importBandHelperBtn { "BandHelper Import..." };
    std::unique_ptr<juce::FileChooser> importFileChooser;
    std::unique_ptr<DraggableRoundBadge> dragRoundBadge;
    std::unique_ptr<PlaylistTargetList> rightList;
    std::vector<ResolvedPlaylistRow> playlistRows;

    juce::Rectangle<int> leftPaneBounds;
    juce::Rectangle<int> rightPaneBounds;
    bool suppressCombo { false };
};

class PlaylistEditorDialog
{
public:
    static void show(juce::Component* parentComponent,
                     SongLibraryManager& library,
                     std::function<void()> onPlaylistChanged);
};

} // namespace stage
