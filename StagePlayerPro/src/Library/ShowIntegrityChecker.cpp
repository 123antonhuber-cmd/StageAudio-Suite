#include "ShowIntegrityChecker.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <memory>
#include <set>

namespace stage
{

namespace
{

void elevateSeverity(CheckSeverity& current, CheckSeverity incoming) noexcept
{
    if (static_cast<int>(incoming) > static_cast<int>(current))
        current = incoming;
}

} // namespace

ShowCheckSummary ShowIntegrityChecker::runCheck(const SongLibraryManager& library,
                                                const std::vector<AudioTrackDefinition>& audioDefs,
                                                const std::vector<MidiTrackDefinition>& midiDefs)
{
    ShowCheckSummary summary;

    const auto rootFolder = library.getRootFolder();
    const bool rootValid = rootFolder.isDirectory();
    if (!rootValid)
    {
        summary.globalMessages.add(utf8("Songs-Hauptordner existiert nicht oder ist nicht gesetzt."));
        summary.overallSeverity = CheckSeverity::Error;
    }

    // Vereinigungsmenge aller bekannten Song-Ordner sammeln:
    // 1) Physisch auf Festplatte gefundene Ordner
    // 2) In der Show-Datenbank / songSettings eingetragene Ordner
    // 3) In Playlists referenzierte Song-Ordner
    std::set<juce::String> folderSet;
    for (const auto& item : library.getLibraryItems())
    {
        if (item.folderName.isNotEmpty())
            folderSet.insert(item.folderName);
    }
    for (const auto& [folderName, settings] : library.getAllSongSettings())
    {
        if (folderName.isNotEmpty()
            && (settings.registeredInShowDb
                || !settings.expectedAudioTrackIds.empty()
                || !settings.expectedMidiTrackIds.empty()
                || settings.fixedSongId > 0
                || settings.customMidiTrigger.isValid()))
        {
            folderSet.insert(folderName);
        }
    }
    for (const auto& pl : library.getPlaylists())
    {
        for (const auto& entry : pl.entries)
        {
            if (!entry.isRoundMarker && entry.folderName.isNotEmpty())
                folderSet.insert(entry.folderName);
        }
    }

    std::vector<juce::String> sortedFolders(folderSet.begin(), folderSet.end());
    std::sort(sortedFolders.begin(), sortedFolders.end(),
              [](const juce::String& a, const juce::String& b)
              {
                  return a.compareNatural(b) < 0;
              });

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    for (const auto& folderName : sortedFolders)
    {
        SongCheckReport report;
        report.folderName = folderName;

        const SongLibraryItem* libItem = library.findByFolderName(folderName);
        const auto settings = library.getSettingsForSong(folderName);
        report.registeredInDb = settings.registeredInShowDb;

        juce::File songFolder;
        if (libItem != nullptr)
        {
            songFolder = libItem->folder;
            report.displayTitle = libItem->title;
            report.effectiveSongId = libItem->libraryNumber;
        }
        else
        {
            if (rootValid)
                songFolder = rootFolder.getChildFile(folderName);
            int parsedProg = 0;
            SongLoader::parseFolderName(folderName, 0, parsedProg, report.displayTitle);
            report.effectiveSongId = (settings.fixedSongId > 0) ? settings.fixedSongId : parsedProg;
        }

        report.folderExists = songFolder.isDirectory();

        // Playlist-Zugehörigkeit ermitteln
        for (const auto& pl : library.getPlaylists())
        {
            for (const auto& entry : pl.entries)
            {
                if (!entry.isRoundMarker && entry.folderName == folderName)
                {
                    report.inAnyPlaylist = true;
                    report.playlistNames.addIfNotAlreadyThere(pl.name);
                    break;
                }
            }
        }

        juce::Array<juce::File> childFiles;
        if (report.folderExists)
            songFolder.findChildFiles(childFiles, juce::File::findFiles, false);

        double maxAudioDurationSec = 0.0;
        int readableAudioCount = 0;

        // 1. Audiospuren prüfen (nur Header, kein Full-Decode)
        report.audioTracks.reserve(audioDefs.size());
        for (const auto& def : audioDefs)
        {
            TrackCheckStatus st;
            st.trackId = def.id;
            st.displayName = def.displayName;
            st.isMidi = false;
            st.expected = settings.isAudioTrackExpected(def.id);

            const juce::File matchedFile = report.folderExists
                ? SongLoader::findAudioFileForDef(childFiles, def)
                : juce::File();

            if (matchedFile.existsAsFile())
            {
                st.foundOnDisk = true;
                st.fileName = matchedFile.getFileName();
                st.fileSizeBytes = matchedFile.getSize();

                if (st.fileSizeBytes <= 0)
                {
                    st.readable = false;
                    st.issueText = utf8("Leere Audio-Datei (0 Bytes)");
                }
                else
                {
                    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(matchedFile));
                    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
                    {
                        st.readable = false;
                        st.issueText = utf8("Audio-Header nicht lesbar oder beschädigt");
                    }
                    else
                    {
                        st.readable = true;
                        st.durationSeconds = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
                        maxAudioDurationSec = std::max(maxAudioDurationSec, st.durationSeconds);
                        ++readableAudioCount;
                    }
                }
            }

            if (st.expected && !st.foundOnDisk)
            {
                elevateSeverity(report.severity, CheckSeverity::Error);
                report.messages.add(utf8("Erwartete Audiospur fehlt: ") + def.displayName);
                ++summary.missingExpectedTracksCount;
            }
            else if (st.foundOnDisk && !st.readable)
            {
                elevateSeverity(report.severity, CheckSeverity::Error);
                report.messages.add(def.displayName + ": " + st.issueText);
            }
            else if (report.registeredInDb && !st.expected && st.foundOnDisk)
            {
                elevateSeverity(report.severity, CheckSeverity::Warning);
                report.messages.add(utf8("Nicht registrierte Audiospur gefunden: ") + def.displayName + " (" + st.fileName + ")");
            }

            report.audioTracks.push_back(std::move(st));
        }

        // 2. MIDI-Spuren prüfen
        report.midiTracks.reserve(midiDefs.size());
        for (const auto& def : midiDefs)
        {
            TrackCheckStatus st;
            st.trackId = def.id;
            st.displayName = def.displayName;
            st.isMidi = true;
            st.expected = settings.isMidiTrackExpected(def.id);

            const juce::File matchedFile = report.folderExists
                ? SongLoader::findMidiFileForDef(childFiles, def)
                : juce::File();

            if (matchedFile.existsAsFile())
            {
                st.foundOnDisk = true;
                st.fileName = matchedFile.getFileName();
                st.fileSizeBytes = matchedFile.getSize();

                if (st.fileSizeBytes <= 0)
                {
                    st.readable = false;
                    st.issueText = utf8("Leere MIDI-Datei (0 Bytes)");
                }
                else
                {
                    juce::FileInputStream stream(matchedFile);
                    juce::MidiFile midiFile;
                    if (!stream.openedOk() || !midiFile.readFrom(stream))
                    {
                        st.readable = false;
                        st.issueText = utf8("MIDI-Datei ungültig oder beschädigt");
                    }
                    else
                    {
                        st.readable = true;
                        midiFile.convertTimestampTicksToSeconds();
                        double lastTs = 0.0;
                        for (int t = 0; t < midiFile.getNumTracks(); ++t)
                        {
                            if (const auto* track = midiFile.getTrack(t))
                            {
                                if (track->getNumEvents() > 0)
                                    lastTs = std::max(lastTs, track->getEndTime());
                            }
                        }
                        st.durationSeconds = lastTs;
                    }
                }
            }

            if (st.expected && !st.foundOnDisk)
            {
                elevateSeverity(report.severity, CheckSeverity::Error);
                report.messages.add(utf8("Erwartete MIDI-Spur fehlt: ") + def.displayName);
                ++summary.missingExpectedTracksCount;
            }
            else if (st.foundOnDisk && !st.readable)
            {
                elevateSeverity(report.severity, CheckSeverity::Error);
                report.messages.add(def.displayName + ": " + st.issueText);
            }
            else if (report.registeredInDb && !st.expected && st.foundOnDisk)
            {
                elevateSeverity(report.severity, CheckSeverity::Warning);
                report.messages.add(utf8("Nicht registrierte MIDI-Spur gefunden: ") + def.displayName + " (" + st.fileName + ")");
            }

            report.midiTracks.push_back(std::move(st));
        }

        // 3. Ordner- und Registrierungsprüfungen
        if (!report.folderExists)
        {
            elevateSeverity(report.severity, CheckSeverity::Error);
            if (report.inAnyPlaylist)
                report.messages.add(utf8("Song-Ordner fehlt auf Festplatte (in Playlist verwendet: ")
                                    + report.playlistNames.joinIntoString(", ") + ")!");
            else
                report.messages.add(utf8("Registrierter Song-Ordner fehlt auf Festplatte!"));
        }
        else
        {
            if (readableAudioCount == 0)
            {
                elevateSeverity(report.severity, CheckSeverity::Error);
                report.messages.add(utf8("Keine lesbare Audiospur im Song-Ordner gefunden."));
            }

            if (!report.registeredInDb)
            {
                ++summary.unregisteredOnDiskCount;
                elevateSeverity(report.severity, CheckSeverity::Warning);
                report.messages.add(utf8("Song ist noch nicht in der Show-Datenbank registriert."));
            }
            else if (settings.expectedAudioTrackIds.empty() && settings.expectedMidiTrackIds.empty())
            {
                elevateSeverity(report.severity, CheckSeverity::Warning);
                report.messages.add(utf8("In Show-Datenbank registriert, aber keine erwarteten Spuren festgelegt."));
            }
        }

        // 4. Cue-Plausibilität
        if (settings.hasStartCue && settings.startCueSeconds < 0.0)
        {
            elevateSeverity(report.severity, CheckSeverity::Error);
            report.messages.add(utf8("Start-Cue ist negativ."));
        }
        if (settings.hasEndCue && settings.endCueSeconds < 0.0)
        {
            elevateSeverity(report.severity, CheckSeverity::Error);
            report.messages.add(utf8("End-Cue ist negativ."));
        }
        const double effectiveStart = settings.hasStartCue ? settings.startCueSeconds : 0.0;
        if (settings.hasEndCue && settings.endCueSeconds <= effectiveStart + 0.05)
        {
            elevateSeverity(report.severity, CheckSeverity::Error);
            report.messages.add(utf8("End-Cue liegt vor oder direkt auf dem Start-Cue."));
        }
        if (maxAudioDurationSec > 0.0)
        {
            if (settings.hasStartCue && settings.startCueSeconds >= maxAudioDurationSec)
            {
                elevateSeverity(report.severity, CheckSeverity::Error);
                report.messages.add(utf8("Start-Cue liegt hinter dem Song-Ende."));
            }
            if (settings.hasEndCue && settings.endCueSeconds > maxAudioDurationSec + 0.5)
            {
                elevateSeverity(report.severity, CheckSeverity::Warning);
                report.messages.add(utf8("End-Cue liegt hinter der längsten Audiospur."));
            }
        }

        // 5. MIDI-ID & Custom-Trigger Konflikte
        if (report.folderExists && report.effectiveSongId > 0)
        {
            const juce::String conflict = library.findConflictForFixedSongId(report.effectiveSongId, folderName);
            if (conflict.isNotEmpty())
            {
                elevateSeverity(report.severity, CheckSeverity::Warning);
                report.messages.add(utf8("Doppelte Song-ID ") + juce::String(report.effectiveSongId)
                                    + utf8(" (Konflikt mit ") + conflict + ")");
            }
        }
        if (report.folderExists && settings.customMidiTrigger.isValid())
        {
            const juce::String conflict = library.findConflictForCustomTrigger(settings.customMidiTrigger, folderName);
            if (conflict.isNotEmpty())
            {
                elevateSeverity(report.severity, CheckSeverity::Warning);
                report.messages.add(utf8("MIDI-Trigger ") + settings.customMidiTrigger.toDisplayString()
                                    + utf8(" kollidiert mit ") + conflict);
            }
        }

        // Statistik fortschreiben
        ++summary.totalSongsChecked;
        if (report.registeredInDb)
            ++summary.registeredCount;

        if (report.severity == CheckSeverity::Error)
            ++summary.errorCount;
        else if (report.severity == CheckSeverity::Warning)
            ++summary.warningCount;
        else
            ++summary.okCount;

        elevateSeverity(summary.overallSeverity, report.severity);
        summary.reports.push_back(std::move(report));
    }

    return summary;
}

bool ShowIntegrityChecker::registerSongFromDisk(SongLibraryManager& library,
                                                const juce::String& folderName,
                                                const std::vector<AudioTrackDefinition>& audioDefs,
                                                const std::vector<MidiTrackDefinition>& midiDefs)
{
    const SongLibraryItem* item = library.findByFolderName(folderName);
    if (item == nullptr || !item->folder.isDirectory())
        return false;

    juce::Array<juce::File> childFiles;
    item->folder.findChildFiles(childFiles, juce::File::findFiles, false);

    auto settings = library.getSettingsForSong(folderName);
    settings.registeredInShowDb = true;
    settings.expectedAudioTrackIds.clear();
    settings.expectedMidiTrackIds.clear();

    for (const auto& def : audioDefs)
    {
        if (SongLoader::findAudioFileForDef(childFiles, def).existsAsFile())
            settings.setAudioTrackExpected(def.id, true);
    }

    for (const auto& def : midiDefs)
    {
        if (SongLoader::findMidiFileForDef(childFiles, def).existsAsFile())
            settings.setMidiTrackExpected(def.id, true);
    }

    library.setSettingsForSong(folderName, settings);
    return true;
}

int ShowIntegrityChecker::registerAllLibrarySongsFromDisk(SongLibraryManager& library,
                                                          const std::vector<AudioTrackDefinition>& audioDefs,
                                                          const std::vector<MidiTrackDefinition>& midiDefs)
{
    int count = 0;
    for (const auto& item : library.getLibraryItems())
    {
        if (registerSongFromDisk(library, item.folderName, audioDefs, midiDefs))
            ++count;
    }
    return count;
}

} // namespace stage
