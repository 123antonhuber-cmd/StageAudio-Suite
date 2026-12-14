#pragma once

#include "Library/LibraryTypes.h"
#include "Library/SongLibraryManager.h"
#include "Engine/SongLoader.h"
#include <juce_core/juce_core.h>
#include <cstdint>
#include <vector>

namespace stage
{

enum class CheckSeverity
{
    Ok = 0,
    Warning,
    Error
};

struct TrackCheckStatus
{
    juce::String trackId;
    juce::String displayName;
    bool isMidi { false };
    bool expected { false };
    bool foundOnDisk { false };
    bool readable { false };
    int64_t fileSizeBytes { 0 };
    double durationSeconds { 0.0 };
    juce::String fileName;
    juce::String issueText;
};

struct SongCheckReport
{
    juce::String folderName;
    juce::String displayTitle;
    int effectiveSongId { 0 };
    bool registeredInDb { false };
    bool folderExists { false };
    bool inAnyPlaylist { false };
    juce::StringArray playlistNames;
    CheckSeverity severity { CheckSeverity::Ok };
    std::vector<TrackCheckStatus> audioTracks;
    std::vector<TrackCheckStatus> midiTracks;
    juce::StringArray messages;

    bool isHealthy() const noexcept { return severity == CheckSeverity::Ok; }
};

struct ShowCheckSummary
{
    int totalSongsChecked { 0 };
    int registeredCount { 0 };
    int okCount { 0 };
    int warningCount { 0 };
    int errorCount { 0 };
    int unregisteredOnDiskCount { 0 };
    int missingExpectedTracksCount { 0 };
    CheckSeverity overallSeverity { CheckSeverity::Ok };
    std::vector<SongCheckReport> reports;
    juce::StringArray globalMessages;
};

/**
 * Prüft alle registrierten Songs, Playlists und Ordner auf Vollständigkeit,
 * erwartete Audio-/MIDI-Spuren, lesbare Datei-Header, Cue-Plausibilität und MIDI-Konflikte.
 */
class ShowIntegrityChecker
{
public:
    static ShowCheckSummary runCheck(const SongLibraryManager& library,
                                     const std::vector<AudioTrackDefinition>& audioDefs,
                                     const std::vector<MidiTrackDefinition>& midiDefs);

    static bool registerSongFromDisk(SongLibraryManager& library,
                                     const juce::String& folderName,
                                     const std::vector<AudioTrackDefinition>& audioDefs,
                                     const std::vector<MidiTrackDefinition>& midiDefs);

    static int registerAllLibrarySongsFromDisk(SongLibraryManager& library,
                                               const std::vector<AudioTrackDefinition>& audioDefs,
                                               const std::vector<MidiTrackDefinition>& midiDefs);
};

} // namespace stage
