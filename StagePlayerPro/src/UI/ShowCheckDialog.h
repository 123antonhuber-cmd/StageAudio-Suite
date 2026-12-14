#pragma once

#include "Engine/StageEngine.h"
#include "Library/ShowIntegrityChecker.h"
#include "Library/SongLibraryManager.h"
#include "Midi/MidiRemoteController.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stage
{

class ShowCheckContent : public juce::Component,
                         private juce::Timer
{
public:
    ShowCheckContent(SongLibraryManager& library,
                     StageEngine& engine,
                     MidiRemoteController& midiRemote,
                     const std::vector<AudioTrackDefinition>& audioDefs,
                     const std::vector<MidiTrackDefinition>& midiDefs,
                     int initialTabIndex,
                     std::function<void()> onDataChanged);

    ~ShowCheckContent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class SongReportModel : public juce::ListBoxModel
    {
    public:
        explicit SongReportModel(ShowCheckContent& o) : owner(o) {}
        int getNumRows() override { return static_cast<int>(owner.filteredIndices.size()); }
        void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
        void selectedRowsChanged(int lastRowSelected) override;
        void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    private:
        ShowCheckContent& owner;
    };

    class MidiLogModel : public juce::ListBoxModel
    {
    public:
        explicit MidiLogModel(ShowCheckContent& o) : owner(o) {}
        int getNumRows() override { return static_cast<int>(owner.midiLogSnapshot.size()); }
        void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    private:
        ShowCheckContent& owner;
    };

    class TrackExpectationRow;
    class TrackExpectationContainer;
    class PilotTrackRow;
    class PilotTrackContainer;

    enum class FilterMode
    {
        All = 0,
        IssuesOnly,
        MissingExpectedOnly,
        UnregisteredOnly
    };

    void timerCallback() override;
    void setActiveTab(int tabIdx);
    void runIntegrityCheck(bool keepSelection);
    void applyFilterAndPopulate();
    void rebuildDetailPanel();
    void rebuildPilotToneRows();
    void refreshPilotToneStates();
    void refreshMidiMonitorState(bool forceRepaint);
    void notifyDataChanged();

    SongLibraryManager& library;
    StageEngine& engine;
    MidiRemoteController& midiRemote;
    std::vector<AudioTrackDefinition> audioDefs;
    std::vector<MidiTrackDefinition> midiDefs;
    std::function<void()> onDataChanged;

    int activeTabIndex { 0 };
    FilterMode filterMode { FilterMode::All };
    ShowCheckSummary currentSummary;
    std::vector<size_t> filteredIndices;
    juce::String selectedFolderName;

    // Header / Tabs
    juce::TextButton tabCheckBtn { utf8("1. Show-Datenbank & Prüfung") };
    juce::TextButton tabStageTestBtn { utf8("2. Bühnentest (Pilotton & MIDI-In)") };

    // Tab 1: Show-Datenbank & Prüfung
    juce::TextEditor searchBox;
    juce::TextButton filterAllBtn { "Alle" };
    juce::TextButton filterIssuesBtn { utf8("Fehler/Warn.") };
    juce::TextButton filterMissingBtn { "Fehlende Spuren" };
    juce::TextButton filterUnregBtn { "Nicht in DB" };
    juce::TextButton registerAllBtn { utf8("Alle vom Ordner übernehmen") };
    juce::TextButton rescanBtn { utf8("Erneut prüfen") };

    SongReportModel songListModel { *this };
    juce::ListBox songListBox { "ShowCheckSongList", &songListModel };

    // Detailpanel rechts (Tab 1)
    juce::Label detailTitleLabel;
    juce::Label detailMetaLabel;
    juce::TextButton registerSongBtn { utf8("Spuren vom Ordner übernehmen") };
    juce::TextButton unregisterSongBtn { "Aus DB entfernen" };
    std::unique_ptr<juce::Viewport> detailTracksViewport;
    std::unique_ptr<TrackExpectationContainer> detailTracksContainer;
    juce::TextEditor detailMessagesBox;

    // Tab 2: Bühnentest (Pilotton & MIDI-In)
    juce::TextButton levelMinus24Btn { "-24 dB" };
    juce::TextButton levelMinus18Btn { "-18 dB" };
    juce::TextButton levelMinus12Btn { "-12 dB" };
    juce::TextButton stopAllPilotBtn { utf8("ALLE PILOTTÖNE STOPPEN") };
    float pilotLevelDb { -18.0f };
    int lastObservedPilotTrack { -2 };
    bool lastObservedPlaying { false };

    std::unique_ptr<juce::Viewport> pilotViewport;
    std::unique_ptr<PilotTrackContainer> pilotContainer;
    std::vector<PilotTrackRow*> pilotRowPtrs;

    juce::ToggleButton dryRunToggle { utf8("Dry-Run-Testmodus (Sicher: zeigt Aktion an, startet keinen Song)") };
    juce::Label midiPortsLabel;
    juce::TextButton rescanMidiBtn { "Ports neu scannen" };
    juce::TextButton clearMidiLogBtn { utf8("Log löschen") };

    std::vector<MidiRemoteController::MidiInLogEntry> midiLogSnapshot;
    MidiLogModel midiLogModel { *this };
    juce::ListBox midiLogListBox { "StageTestMidiLog", &midiLogModel };
};

class ShowCheckDialog
{
public:
    static void show(juce::Component* parentComponent,
                     SongLibraryManager& library,
                     StageEngine& engine,
                     MidiRemoteController& midiRemote,
                     const std::vector<AudioTrackDefinition>& audioDefs,
                     const std::vector<MidiTrackDefinition>& midiDefs,
                     int initialTabIndex,
                     std::function<void()> onDataChanged);
};

} // namespace stage
