#pragma once

#include "LightCueTrack.h"
#include "SongData.h"
#include "TrackTypes.h"
#include <vector>

namespace stage
{

/**
 * Konvertiert bestehende Licht-MIDI-Spuren (aus DMXControl 3 REAPER-Projekten)
 * automatisch in zeitgestempelte Einzel-Szenen für <Song-Ordner>/lights.json.
 *
 * Zuordnung stammt aus DMX_Controll_für_Export.zip (MidiSettings.xml + SceneLists.xml):
 * - Note 1 (Tap) & Note 2 (Sync) werden ignoriert (Beat/BPM kommt ab Phase 6 aus beats.json)
 * - Notes 3, 5, 7, 9, ... 40 (inkl. Setstart Note 35 Vel>=115 / Pause Note 40) starten das
 *   zugehörige Song-Programm bei Cue 1 und schalten bei wiederholtem Trigger weiter (mit Wrap-Around).
 * Die originale .mid-Datei wird dabei niemals verändert.
 */
class Dmxc3MidiLightImporter
{
public:
    static LightCueTrack convertMidiEvents(const std::vector<TimedMidiEvent>& events,
                                           int* ignoredTapSyncOut = nullptr,
                                           int* unmappedNotesOut = nullptr);

    static juce::File findLightMidiFileInSongFolder(const juce::File& songFolder,
                                                    const std::vector<MidiTrackDefinition>& midiDefs);

    static bool importAndSaveForSongFolder(const juce::File& songFolder,
                                           const std::vector<MidiTrackDefinition>& midiDefs,
                                           LightCueTrack& outTrack,
                                           juce::String* summaryOut = nullptr,
                                           bool overwriteExisting = true);
};

} // namespace stage
