#pragma once

#include "Library/BandHelperImporter.h"
#include "Library/SongLibraryManager.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace stage
{

/**
 * Auswahl- und Vorschau-Dialog für den Import von Setlisten aus BandHelper-JSON-Exporten.
 * - Links: Durchsuchbare Liste aller gefundenen Setlisten mit Checkbox, Favoriten-Marker & Match-Quote
 * - Rechts: Live-Vorschau der hervorgehobenen Setlist inkl. Runden, Treffern (OSC / Name / Ähnlich) & fehlenden Songs
 */
class BandHelperImportContent : public juce::Component
{
public:
    BandHelperImportContent(SongLibraryManager& libraryRef,
                            BandHelperParseResult parsedResult,
                            std::function<void(const juce::String& statusSummary)> onImportedCallback);
    ~BandHelperImportContent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class SetlistListBox;
    class PreviewListBox;

    struct PreviewRow
    {
        bool isRoundMarker { false };
        bool isPause { false };
        bool matched { false };
        juce::String title;
        juce::String matchedTitle;
        BandHelperMatchSource matchSource { BandHelperMatchSource::Unmatched };
        int songOrdinal { 0 };
    };

    BandHelperImportOptions currentOptions() const noexcept;
    void rebuildFilteredSetlists();
    void rebuildPreview();
    void updateSelectionButtons();
    void toggleSetlistChecked(size_t setlistIndex);
    void setActivePreviewSetlist(size_t setlistIndex);
    void performImport();
    void closeDialog();

    SongLibraryManager& library;
    BandHelperParseResult parsed;
    std::function<void(const juce::String& statusSummary)> onImported;

    std::vector<bool> checkedFlags;
    std::vector<size_t> filteredIndices;
    size_t previewSetlistIndex { 0 };
    bool hasPreviewSetlist { false };
    std::vector<PreviewRow> previewRows;
    int previewMatchedCount { 0 };
    int previewUnmatchedCount { 0 };
    int previewRoundCount { 0 };

    // Linkes Fenster
    juce::TextEditor searchBox;
    juce::TextButton clearSearchBtn { utf8("×") };
    juce::TextButton selectAllBtn   { "Alle" };
    juce::TextButton selectNoneBtn  { "Keine" };
    juce::TextButton selectFavBtn   { "Nur Favoriten" };
    std::unique_ptr<SetlistListBox> setlistList;

    // Rechtes Fenster
    std::unique_ptr<PreviewListBox> previewList;

    // Optionen & Aktionen
    juce::ToggleButton includeRoundsToggle      { utf8("Runden / Sets übernehmen") };
    juce::ToggleButton includePausesToggle      { "Pausen (~) als Runde" };
    juce::ToggleButton skipEmptyRoundsToggle    { "Leere Runden ausblenden" };
    juce::ToggleButton overwriteByNameToggle    { utf8("Gleiche Playlist-Namen überschreiben") };

    juce::TextButton cancelBtn { "Abbrechen" };
    juce::TextButton importBtn { utf8("Ausgewählte importieren (0)") };

    juce::Rectangle<int> headerBounds;
    juce::Rectangle<int> leftPaneBounds;
    juce::Rectangle<int> rightPaneBounds;
    juce::Rectangle<int> footerBounds;
};

class BandHelperImportDialog
{
public:
    static void show(juce::Component* parentComponent,
                     SongLibraryManager& library,
                     BandHelperParseResult parsedResult,
                     std::function<void(const juce::String& statusSummary)> onImported);
};

} // namespace stage
