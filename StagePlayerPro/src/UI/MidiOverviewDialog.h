#pragma once

#include "Library/SongLibraryManager.h"
#include "Midi/MidiRemoteController.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stage
{

/**
 * Übersichtliche Tabelle aller Songs der Bibliothek mit ihrer jeweiligen
 * MIDI-Belegung (Bank MSB/LSB/PC + individueller MIDI-Learn-Trigger) sowie
 * automatischer Konfliktprüfung gegen Doppelbelegungen.
 */
class MidiOverviewContent : public juce::Component,
                            public juce::ListBoxModel,
                            private juce::Timer
{
public:
    MidiOverviewContent(SongLibraryManager& libraryRef,
                        MidiRemoteController& remoteRef,
                        std::function<void(const SongLibraryItem&)> onRequestLearnForSongCallback,
                        std::function<void()> onDataChangedCallback);
    ~MidiOverviewContent() override;

    void refreshRows();

    int getNumRows() override;
    void paintListBoxItem(int rowNumber,
                          juce::Graphics& g,
                          int width,
                          int height,
                          bool rowIsSelected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent& e) override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct DisplayRow
    {
        SongLibraryItem item;
        SongEntrySettings settings;
        juce::String conflictReason; // Leer = OK, sonst Beschreibung der Doppelbelegung
    };

    enum class FilterMode { All, AssignedOnly, ConflictsOnly };

    void timerCallback() override;
    void promptEditBankPcForRow(const DisplayRow& row);
    void startMidiLearnForRow(const DisplayRow& row);
    void clearMappingForRow(const DisplayRow& row);
    void applyBankPcWithDuplicateCheck(const juce::String& folderName, int newSongId);

    SongLibraryManager& library;
    MidiRemoteController& remote;
    std::function<void(const SongLibraryItem&)> onRequestLearnForSong;
    std::function<void()> onDataChanged;

    juce::TextEditor searchBox;
    juce::TextButton filterAllBtn       { "Alle" };
    juce::TextButton filterAssignedBtn  { "Belegt" };
    juce::TextButton filterConflictsBtn { "Konflikte (0)" };

    juce::ListBox tableList { "MidiOverviewList", this };

    juce::TextButton editBankPcBtn { "Bank+PC / ID setzen..." };
    juce::TextButton midiLearnBtn  { "MIDI Learn (BandHelper)" };
    juce::TextButton clearMapBtn   { utf8("Belegung löschen") };

    std::vector<DisplayRow> rows;
    FilterMode filterMode { FilterMode::All };
    juce::String armedLearnFolder;
    juce::String statusBannerText;
    int totalConflictsCount { 0 };
};

class MidiOverviewDialog
{
public:
    static void show(juce::Component* parentComponent,
                     SongLibraryManager& library,
                     MidiRemoteController& remote,
                     std::function<void(const SongLibraryItem&)> onRequestLearnForSong,
                     std::function<void()> onDataChanged);
};

} // namespace stage
