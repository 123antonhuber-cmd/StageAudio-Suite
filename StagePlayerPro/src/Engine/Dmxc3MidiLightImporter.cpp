#include "Dmxc3MidiLightImporter.h"
#include "SongLoader.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace stage
{

namespace
{

struct CueRef
{
    const char* sceneId;
    const char* label;
};

struct ProgramMapping
{
    int programKey;
    std::vector<CueRef> cues;
};

const ProgramMapping* resolveDmxc3Program(int note, int velocity)
{
    // Mapping entspricht exakt DMX_Controll_für_Export.zip (MidiSettings.xml + SceneLists.xml)
    static const ProgramMapping kProg01 { 1,  { { "dmxc3_01_song_pause", "01: Song Pause" } } };
    static const ProgramMapping kProg02 { 2,  { { "dmxc3_tri_blau_pink_fanning", "Tri Blau Pink Fanning" },
                                                { "dmxc3_tri_pink_halb_blau_fanning", "Tri Pink Halb blau Fanning" } } };
    static const ProgramMapping kProg03 { 3,  { { "dmxc3_fanning_rot_pink_statisch", "Fanning >< Rot Pink" },
                                                { "dmxc3_fanningfade_rpbt_8_beat", "FanningFade RPBT 8" } } };
    static const ProgramMapping kProg04 { 4,  { { "dmxc3_fanning_blau_t_rkis_statisch", "Fanning >< Blau Türkis" },
                                                { "dmxc3_chase_rot_t_rkis", "Chase Rot türkis" } } };
    static const ProgramMapping kProg05 { 5,  { { "dmxc3_fade_blau_gelb", "Fade Blau Gelb" },
                                                { "dmxc3_chase_blau_gelb", "Chase # Blau Gelb" } } };
    static const ProgramMapping kProg06 { 6,  { { "dmxc3_chase_bgy", "Chase >< BGY" },
                                                { "dmxc3_wechsel_full_bgy", "Wechsel Full BGY" } } };
    static const ProgramMapping kProg07 { 7,  { { "dmxc3_matrix_feuer", "Matrix Feuer" },
                                                { "dmxc3_matrix_lila_feuer", "Matrix lila Feuer" },
                                                { "dmxc3_matrix_wasser", "Matrix Wasser" } } };
    static const ProgramMapping kProg08 { 8,  { { "dmxc3_wechsel_fan_aw_ga_16", "Wechsel Fan AW GA 16" },
                                                { "dmxc3_chase_gr_n_amber", "Chase # Grün Amber" } } };
    static const ProgramMapping kProg09 { 9,  { { "dmxc3_lila_feuer", "Lila Feuer" },
                                                { "dmxc3_wechsel_fan_wp_vw_8", "Wechsel Fan WP VW 8" },
                                                { "dmxc3_pink_weiss_lauflicht", "Pink Weiss Lauflicht" } } };
    static const ProgramMapping kProg10 { 10, { { "dmxc3_matrix_wasser", "Matrix Wasser" },
                                                { "dmxc3_chase_weiss_durch_blau_1324_8", "Chase weiss durch blau" } } };
    static const ProgramMapping kProg11 { 11, { { "dmxc3_fade_pink_gr_n_alle", "Fade Pink Grün alle" },
                                                { "dmxc3_chase_pink_gr_n", "Chase # Pink Grün" },
                                                { "dmxc3_fannbeat_pink_green", "FannBeat Pink Green" } } };
    static const ProgramMapping kProg12 { 12, { { "dmxc3_fade_alle_360", "FADE alle 360" },
                                                { "dmxc3_fadefann_effekt_rpbt", "FADEFANN RPBT" } } };
    static const ProgramMapping kProg13 { 13, { { "dmxc3_fade_360", "FADE # 360" },
                                                { "dmxc3_fadefann_effekt_rggt", "FADEFANN RGGT" } } };
    static const ProgramMapping kProg14 { 14, { { "dmxc3_fanning_blau_t_rkis_statisch", "Fanning Blau Türkis" } } };
    static const ProgramMapping kProg15 { 15, { { "dmxc3_fanning_rot_pink_statisch", "Fanning Rot Pink" } } };
    static const ProgramMapping kProg16 { 16, { { "dmxc3_fanning_t_rkis_gr_n_statisch", "Fanning Türkis Grün" } } };
    static const ProgramMapping kProg17 { 17, { { "dmxc3_fanning_pink_t_rkis", "Fanning Pink Türkis" } } };
    static const ProgramMapping kProg18 { 18, { { "dmxc3_fanning_rot_gelb", "Fanning Rot Gelb" } } };
    static const ProgramMapping kProg19 { 19, { { "dmxc3_matrix_feuer", "Matrix Feuer" },
                                                { "dmxc3_chase_weiss_durch_rot_1324_8", "Chase weiss durch rot" },
                                                { "dmxc3_chase_rot_weiss", "Chase # Rot weiss" } } };
    static const ProgramMapping kProg20 { 20, { { "dmxc3_setpause_blau", "Setpause blau" },
                                                { "dmxc3_frontlicht_dim_30", "Frontlicht Dim 30" } } };
    static const ProgramMapping kProg21 { 21, { { "dmxc3_fanning_pink_blau_statisch", "Fanning Pink Blau" },
                                                { "dmxc3_frontlicht_dim_100", "Frontlicht Dim 100" } } };

    switch (note)
    {
        case 3:  return &kProg01;
        case 5:  return &kProg02;
        case 7:  return &kProg03;
        case 9:  return &kProg04;
        case 11: return &kProg05;
        case 13: return &kProg06;
        case 15: return &kProg07;
        case 17: return &kProg08;
        case 19: return &kProg09;
        case 21: return &kProg10;
        case 23: return &kProg11;
        case 25: return &kProg12;
        case 27: return &kProg13;
        case 29: return &kProg14;
        case 31: return &kProg15;
        case 33: return &kProg16;
        case 35: return (velocity >= 115) ? &kProg21 : &kProg17; // Vel 127 = Setstart, Vel 96 = 17 Go
        case 37: return &kProg18;
        case 39: return &kProg19;
        case 40: return &kProg20; // 20 Go & Pause beide auf 20 Song Setpause
        default: return nullptr;
    }
}

} // namespace

LightCueTrack Dmxc3MidiLightImporter::convertMidiEvents(const std::vector<TimedMidiEvent>& events,
                                                        int* ignoredTapSyncOut,
                                                        int* unmappedNotesOut)
{
    LightCueTrack track;
    track.version = 1;
    track.sourceInfo = "dmxc3_midi_import";

    int ignoredTapSync = 0;
    int unmappedNotes = 0;

    int activeProgramKey = -1;
    size_t stepIndex = 0;
    int lastNote = -1;
    double lastTimeSec = -10.0;

    std::vector<TimedMidiEvent> sorted = events;
    std::stable_sort(sorted.begin(), sorted.end(), [](const TimedMidiEvent& a, const TimedMidiEvent& b)
    {
        return a.timeSeconds < b.timeSeconds;
    });

    for (const auto& ev : sorted)
    {
        if (ev.size < 2)
            continue;
        const uint8_t status = static_cast<uint8_t>(ev.bytes[0] & 0xF0u);
        const int note = static_cast<int>(ev.bytes[1]);
        const int vel = (ev.size >= 3) ? static_cast<int>(ev.bytes[2]) : 0;

        if (status != 0x90u || vel <= 0)
            continue;

        // Tap (Note 1) & Sync (Note 2) bewusst ignorieren — Takt/BPM kommt ab Phase 6 aus beats.json
        if (note == 1 || note == 2)
        {
            ++ignoredTapSync;
            continue;
        }

        // Prellschutz für doppelte Note-On innerhalb 40 ms
        if (note == lastNote && (ev.timeSeconds - lastTimeSec) < 0.040)
            continue;
        lastNote = note;
        lastTimeSec = ev.timeSeconds;

        const ProgramMapping* prog = resolveDmxc3Program(note, vel);
        if (prog == nullptr || prog->cues.empty())
        {
            ++unmappedNotes;
            continue;
        }

        if (prog->programKey != activeProgramKey)
        {
            activeProgramKey = prog->programKey;
            stepIndex = 0;
        }
        else
        {
            stepIndex = (stepIndex + 1u) % prog->cues.size();
        }

        const auto& ref = prog->cues[stepIndex];
        LightCue cue;
        cue.timeSec = std::max(0.0, ev.timeSeconds);
        cue.sceneId = ref.sceneId;
        cue.label = utf8(ref.label);
        cue.fadeMs = -1;
        cue.source = "dmxc3_midi";
        track.cues.push_back(std::move(cue));
    }

    track.sortCues();
    if (ignoredTapSyncOut)
        *ignoredTapSyncOut = ignoredTapSync;
    if (unmappedNotesOut)
        *unmappedNotesOut = unmappedNotes;
    return track;
}

juce::File Dmxc3MidiLightImporter::findLightMidiFileInSongFolder(const juce::File& songFolder,
                                                                 const std::vector<MidiTrackDefinition>& midiDefs)
{
    if (!songFolder.isDirectory())
        return {};

    juce::Array<juce::File> files;
    songFolder.findChildFiles(files, juce::File::findFiles, false);

    for (const auto& def : midiDefs)
    {
        if (def.id.equalsIgnoreCase("light")
            || def.displayName.containsIgnoreCase("light")
            || def.displayName.containsIgnoreCase("licht"))
        {
            const auto found = SongLoader::findMidiFileForDef(files, def);
            if (found.existsAsFile())
                return found;
        }
    }

    MidiTrackDefinition fallback;
    fallback.id = "light";
    fallback.matchStems = { "light", "licht", "dmx", "lights" };
    return SongLoader::findMidiFileForDef(files, fallback);
}

bool Dmxc3MidiLightImporter::importAndSaveForSongFolder(const juce::File& songFolder,
                                                        const std::vector<MidiTrackDefinition>& midiDefs,
                                                        LightCueTrack& outTrack,
                                                        juce::String* summaryOut,
                                                        bool overwriteExisting)
{
    const juce::File dstFile = LightCueTrack::getLightsFileForSongFolder(songFolder);
    if (!overwriteExisting && dstFile.existsAsFile())
    {
        if (summaryOut)
            *summaryOut = utf8("lights.json existiert bereits (übersprungen).");
        return LightCueTrack::loadFromFile(dstFile, outTrack);
    }

    const juce::File midiFileObj = findLightMidiFileInSongFolder(songFolder, midiDefs);
    if (!midiFileObj.existsAsFile())
    {
        if (summaryOut)
            *summaryOut = utf8("Keine Licht-MIDI-Datei (light.mid / licht.mid) gefunden.");
        return false;
    }

    juce::FileInputStream stream(midiFileObj);
    if (!stream.openedOk())
    {
        if (summaryOut)
            *summaryOut = utf8("Konnte MIDI-Datei nicht öffnen: ") + midiFileObj.getFileName();
        return false;
    }

    juce::MidiFile mf;
    if (!mf.readFrom(stream))
    {
        if (summaryOut)
            *summaryOut = utf8("Ungültiges MIDI-Format: ") + midiFileObj.getFileName();
        return false;
    }
    mf.convertTimestampTicksToSeconds();

    std::vector<TimedMidiEvent> events;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        const auto* seq = mf.getTrack(t);
        if (seq == nullptr)
            continue;
        for (int i = 0; i < seq->getNumEvents(); ++i)
        {
            const auto* holder = seq->getEventPointer(i);
            if (holder == nullptr)
                continue;
            const auto& msg = holder->message;
            if (msg.isMetaEvent() || msg.isSysEx())
                continue;
            const int rawSize = msg.getRawDataSize();
            if (rawSize < 1 || rawSize > 3)
                continue;
            const uint8_t* raw = msg.getRawData();
            TimedMidiEvent ev;
            ev.timeSeconds = std::max(0.0, msg.getTimeStamp());
            ev.size = static_cast<uint8_t>(rawSize);
            ev.bytes[0] = raw[0];
            ev.bytes[1] = (rawSize > 1) ? raw[1] : 0;
            ev.bytes[2] = (rawSize > 2) ? raw[2] : 0;
            events.push_back(ev);
        }
    }

    int ignoredTapSync = 0;
    int unmapped = 0;
    LightCueTrack converted = convertMidiEvents(events, &ignoredTapSync, &unmapped);
    if (converted.cues.empty())
    {
        if (summaryOut)
        {
            *summaryOut = utf8("Keine verwertbaren DMXC3-Go-Befehle in ") + midiFileObj.getFileName()
                        + " (" + juce::String(ignoredTapSync) + " Tap/Sync, " + juce::String(unmapped) + " unbekannt).";
        }
        return false;
    }

    converted.sourceInfo = "dmxc3_midi:" + midiFileObj.getFileName();
    if (!converted.saveToFile(dstFile))
    {
        if (summaryOut)
            *summaryOut = utf8("Konnte lights.json nicht speichern: ") + dstFile.getFullPathName();
        return false;
    }

    outTrack = std::move(converted);
    if (summaryOut)
    {
        *summaryOut = utf8("Importiert: ") + juce::String(static_cast<int>(outTrack.cues.size()))
                    + utf8(" Cues aus ") + midiFileObj.getFileName()
                    + " (" + juce::String(ignoredTapSync) + " Tap/Sync ignoriert)";
    }
    return true;
}

} // namespace stage
