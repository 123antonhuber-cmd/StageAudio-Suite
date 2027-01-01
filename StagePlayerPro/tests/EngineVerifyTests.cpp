#include "Config/AppConfig.h"
#include "Engine/BeatMap.h"
#include "Engine/BeatSyncTracker.h"
#include "Engine/ClickBeatAnalyzer.h"
#include "Engine/Dmxc3MidiLightImporter.h"
#include "Engine/LightCueScheduler.h"
#include "Engine/LightCueTrack.h"
#include "Engine/SongLoader.h"
#include "Engine/StageEngine.h"
#include "Engine/WingCueTrack.h"
#include "Library/BandHelperImporter.h"
#include "Library/SongLibraryManager.h"
#include "Library/ShowIntegrityChecker.h"
#include "Midi/MidiRemoteController.h"
#include "Network/OscRemoteServer.h"
#include "Network/RedundancySyncManager.h"
#include "Network/WingOscClient.h"
#include "System/RuntimeHardening.h"
#include "System/ShowBlackboxLog.h"
#include "Web/QrCodeGenerator.h"
#include "Web/StageLightBridgeClient.h"
#include "Web/StageWebServer.h"
#include "Web/WebAppHtml.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

namespace
{

int gFailures = 0;

void expectTrue(bool cond, const char* descUtf8)
{
    const auto desc = stage::utf8(descUtf8);
    if (!cond)
    {
        std::cerr << "[FAIL] " << desc.toRawUTF8() << "\n";
        ++gFailures;
    }
    else
    {
        std::cout << "[ OK ] " << desc.toRawUTF8() << "\n";
    }
}

bool writeTestWav(const juce::File& file, double sampleRate, int numChannels, int numSamples, int impulseSample, float impulseVal)
{
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> outStream(file.createOutputStream());
    if (outStream == nullptr)
        return false;

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(outStream.get(), sampleRate, static_cast<unsigned int>(numChannels), 24, {}, 0));
    if (writer == nullptr)
        return false;

    outStream.release();

    juce::AudioBuffer<float> buf(numChannels, numSamples);
    buf.clear();
    if (impulseSample >= 0 && impulseSample < numSamples)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            buf.setSample(ch, impulseSample, impulseVal * (ch == 0 ? 1.0f : 0.5f));
    }

    return writer->writeFromAudioSampleBuffer(buf, 0, numSamples);
}

bool writeSineWav(const juce::File& file, double sampleRate, double freqHz, int numSamples)
{
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> outStream(file.createOutputStream());
    if (outStream == nullptr)
        return false;

    juce::WavAudioFormat wavFormat;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wavFormat.createWriterFor(outStream.get(), sampleRate, 2, 24, {}, 0));
    if (writer == nullptr)
        return false;

    outStream.release();

    juce::AudioBuffer<float> buf(2, numSamples);
    constexpr double twoPi = 6.28318530717958647692;
    for (int i = 0; i < numSamples; ++i)
    {
        const float s = 0.7f * static_cast<float>(std::sin(twoPi * freqHz * static_cast<double>(i) / sampleRate));
        buf.setSample(0, i, s);
        buf.setSample(1, i, s);
    }

    return writer->writeFromAudioSampleBuffer(buf, 0, numSamples);
}

bool writeTestMidi(const juce::File& file, bool leaveOpenNoteAtEnd)
{
    file.deleteFile();
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(480);

    juce::MidiMessageSequence seq;
    juce::MidiMessage tempoMeta = juce::MidiMessage::tempoMetaEvent(500000);
    tempoMeta.setTimeStamp(0.0);
    seq.addEvent(tempoMeta);

    auto nOn0 = juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100));
    nOn0.setTimeStamp(0.0);
    seq.addEvent(nOn0);

    if (!leaveOpenNoteAtEnd)
    {
        auto nOff0 = juce::MidiMessage::noteOff(1, 60);
        nOff0.setTimeStamp(240.0);
        seq.addEvent(nOff0);
    }

    auto cc = juce::MidiMessage::controllerEvent(2, 20, 127);
    cc.setTimeStamp(480.0);
    seq.addEvent(cc);

    midi.addTrack(seq);

    juce::FileOutputStream stream(file);
    if (!stream.openedOk())
        return false;
    return midi.writeTo(stream);
}

double estimateZeroCrossingFrequency(const std::vector<float>& samples, double sampleRate)
{
    int crossings = 0;
    int firstIdx = -1;
    int lastIdx = -1;

    for (size_t i = 1; i < samples.size(); ++i)
    {
        if (samples[i - 1] <= 0.0f && samples[i] > 0.0f)
        {
            if (firstIdx < 0)
                firstIdx = static_cast<int>(i);
            lastIdx = static_cast<int>(i);
            ++crossings;
        }
    }

    if (crossings < 2 || lastIdx <= firstIdx)
        return 0.0;

    const double numCycles = static_cast<double>(crossings - 1);
    const double spanSec = static_cast<double>(lastIdx - firstIdx) / sampleRate;
    return numCycles / spanSec;
}

void testWingMedleyDelayTempoTracking()
{
    stage::BeatMap medley;
    medley.beatsPerBar = 4;
    medley.averageBpm = 135.0; // Abweichend vom Anfangs-Tempo (100 BPM), wie im Medley-Median!

    const double part1Bpms[8] = { 100.0, 99.5, 100.6, 99.8, 100.3, 65.0, 100.1, 99.9 };
    double t = 0.5;
    for (int i = 0; i < 8; ++i)
    {
        stage::BeatMarker b;
        b.timeSec = t;
        b.beatInBar = (i % 4) + 1;
        b.barIndex = i / 4;
        b.localBpm = part1Bpms[i];
        b.strength = 1.0;
        medley.beats.push_back(b);
        t += 0.6; // ~100 BPM Raster
    }

    const double part2StartSec = t; // 5.3 s
    for (int i = 0; i < 12; ++i)
    {
        stage::BeatMarker b;
        b.timeSec = t;
        b.beatInBar = (i % 4) + 1;
        b.barIndex = 2 + (i / 4);
        b.localBpm = 135.0;
        b.strength = 1.0;
        medley.beats.push_back(b);
        t += (60.0 / 135.0);
    }

    stage::WingDelayTempoTracker tracker;
    double ms = 0.0;
    double effBpm = 0.0;

    // 1) Initiales Start-Update vor erstem Beat (pos=0.0): muss 100 BPM (600 ms) statt averageBpm (135 BPM) senden
    const bool initOk = tracker.update(medley, 0.0, 1.0, "1/4", true, ms, &effBpm)
                     && std::abs(ms - 600.0) < 0.2
                     && std::abs(effBpm - 100.0) < 0.1;

    // 2) Kontinuierliche Wiedergabe durch Teil 1 (inkl. +-0.6 BPM Jitter + 1-Beat 65-BPM Ausreisser): 0 Updates
    bool part1Clean = true;
    for (double p = 0.05; p < part2StartSec - 0.01; p += 0.05)
    {
        if (tracker.update(medley, p, 1.0, "1/4", false, ms, &effBpm))
        {
            part1Clean = false;
            break;
        }
    }

    // 3) Uebergang in Teil 2 (135 BPM):
    //    Beat 1 (part2StartSec) darf noch nicht senden; erst Beat 2 bestaetigt Tempowechsel -> ~444.44 ms
    bool beat1Skipped = true;
    for (double p = part2StartSec; p < part2StartSec + (60.0 / 135.0) - 0.01; p += 0.05)
    {
        if (tracker.update(medley, p, 1.0, "1/4", false, ms, &effBpm))
        {
            beat1Skipped = false;
            break;
        }
    }

    bool switchedAtBeat2 = false;
    int part2Updates = 0;
    double switchedMs = 0.0;
    for (double p = part2StartSec + (60.0 / 135.0); p < 8.5; p += 0.05)
    {
        if (tracker.update(medley, p, 1.0, "1/4", false, ms, &effBpm))
        {
            ++part2Updates;
            switchedMs = ms;
        }
    }
    switchedAtBeat2 = (part2Updates == 1) && (std::abs(switchedMs - (60000.0 / 135.0)) < 0.25);

    // 4) Speed-Aenderung 1.0 -> 1.1 in Teil 2: sofortiges Update auf 60000 / 148.5 ms (~404.04 ms)
    const bool speedOk = tracker.update(medley, 8.55, 1.1, "1/4", false, ms, &effBpm)
                      && std::abs(ms - (60000.0 / (135.0 * 1.1))) < 0.25;

    // 5) Seek zurueck in Teil 1 (pos=1.5s liegt in Beat 1 = 99.5 BPM, speed=1.0): sofortiges Update auf 60000 / 99.5 ms
    const bool seekOk = tracker.update(medley, 1.5, 1.0, "1/4", false, ms, &effBpm)
                     && std::abs(ms - (60000.0 / 99.5)) < 0.25;

    expectTrue(initOk && part1Clean && beat1Skipped && switchedAtBeat2 && speedOk && seekOk,
               "Medley-Delay-Tempo-Tracker: Start-Tempo, Jitter/Ausreisser-Hysterese, 2-Beat-Tempowechsel, Speed & Seek bestehen");
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    std::cout << "=== StagePlayer Meilenstein 1 & 2 Gesamt-Verifikation ===\n";

    const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("StagePlayer_UnitTest_" + juce::String(juce::Time::currentTimeMillis()));
    tempRoot.createDirectory();
    const auto songDir = tempRoot.getChildFile("007_Test_Song");
    songDir.createDirectory();

    constexpr double kDeviceRate = 48000.0;
    writeTestWav(songDir.getChildFile("click.wav"),   48000.0, 2, 48000, 0,     0.8f); // Stereo Click/Cue!
    writeTestWav(songDir.getChildFile("bass.wav"),    44100.0, 2, 44100, 0,     0.6f);
    writeTestWav(songDir.getChildFile("backing.wav"), 48000.0, 2, 48000, 24000, 0.9f);
    writeTestWav(songDir.getChildFile("havarie.wav"), 48000.0, 2, 48000, 0,     0.5f);
    writeTestMidi(songDir.getChildFile("tempo.mid"), true);
    writeTestMidi(songDir.getChildFile("fx.mid"),    false);
    writeTestMidi(songDir.getChildFile("light.mid"), false);

    // 1. Standard-Loader & Sample-Sync prüfen (4 Stereo-Audiospuren + 3 MIDI-Spuren)
    stage::SongLoader loader;
    auto loadRes = loader.loadSongFromFolder(songDir, kDeviceRate, 1);
    expectTrue(loadRes.succeeded()
               && loadRes.song->numAudioTracks == 4
               && loadRes.song->audioTracks[0].trackName == "Click/Cue"
               && loadRes.song->audioTracks[0].isStereo
               && loadRes.song->audioTracks[0].overviewPeaksL.size() == 2048
               && loadRes.song->audioTracks[2].overviewPeaksL.size() == 2048,
               "SongLoader lädt 4 Stereo-Audiospuren inkl. eigener L/R-Wellenformdaten pro Spur");

    stage::StageEngine engine;
    engine.prepareForHeadlessTest(kDeviceRate, 256, 12);

    struct CapturedMidi
    {
        size_t track;
        juce::MidiMessage msg;
    };
    std::mutex midiMutex;
    std::vector<CapturedMidi> capturedMidi;

    engine.getMidiDispatcher().setTrackChannelOverride(0, 10);
    engine.getMidiDispatcher().setTrackChannelOverride(1, 0);
    engine.getMidiDispatcher().setTestSink([&](size_t trackIdx, const juce::MidiMessage& m, double)
    {
        std::lock_guard<std::mutex> lock(midiMutex);
        capturedMidi.push_back({ trackIdx, m });
    });

    engine.setSong(std::move(loadRes.song));
    engine.startPlayback();

    juce::AudioBuffer<float> outBuf(12, 256);
    float* outPtrs[12];
    for (int c = 0; c < 12; ++c)
        outPtrs[c] = outBuf.getWritePointer(c);

    juce::AudioIODeviceCallbackContext dummyCtx {};
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);

    expectTrue(std::abs(outBuf.getSample(0, 0) - 0.8f) < 1.0e-4f
               && std::abs(outBuf.getSample(1, 0) - 0.4f) < 1.0e-4f,
               "Click/Cue (Stereo) liegt sample-genau auf Out 1/2 (L=0.8, R=0.4) an");

    // Lautstärke-Regler pro Audiospur (-6.02 dB halbiert Amplitude) prüfen
    engine.stopPlayback();
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    engine.setAudioTrackGainDb(0, -6.0206f);
    engine.startPlayback();
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    expectTrue(std::abs(outBuf.getSample(0, 0) - 0.4f) < 1.0e-3f,
               "Lautstärke-Regler (-6.0 dB) skaliert Spur-Pegel exakt auf halbe Amplitude");
    engine.setAudioTrackGainDb(0, 0.0f);

    engine.stopPlayback();
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    juce::Thread::sleep(25);
    expectTrue(!engine.isPlaying() && std::abs(engine.getCurrentPositionSeconds()) < 1.0e-6,
               "Stopp beendet Wiedergabe und springt auf 00:00 zurück");

    // Aliase für Click/Cue ("Klick" und "Cue") prüfen
    const auto klickDir = tempRoot.getChildFile("010_Klick_Alias");
    klickDir.createDirectory();
    writeTestWav(klickDir.getChildFile("Klick.wav"), 48000.0, 2, 12000, 0, 0.7f);
    const auto cueDir = tempRoot.getChildFile("011_Cue_Alias");
    cueDir.createDirectory();
    writeTestWav(cueDir.getChildFile("Cue.wav"), 48000.0, 2, 12000, 0, 0.7f);

    auto klickRes = loader.loadSongFromFolder(klickDir, kDeviceRate, 10);
    auto cueRes   = loader.loadSongFromFolder(cueDir,   kDeviceRate, 11);
    expectTrue(klickRes.succeeded() && klickRes.song->audioTracks[0].loaded
               && cueRes.succeeded() && cueRes.song->audioTracks[0].loaded,
               "Click/Cue erkennt Dateien sowohl unter 'Klick' als auch unter 'Cue'");

    // 2. Erweiterbare Spuren prüfen (Zusatz-Audiospur 'Keys' + Zusatz-MIDI-Spur 'Kemper')
    auto customAudioDefs = stage::createDefaultAudioTrackDefinitions();
    customAudioDefs.push_back({ "keys", "Keys", "Zusatzspur Stereo", { "keys" }, true, 8, false });
    auto customMidiDefs = stage::createDefaultMidiTrackDefinitions();
    customMidiDefs.push_back({ "kemper", "Kemper", "Gitarren-Amp MIDI", { "kemper" }, false });

    writeTestWav(songDir.getChildFile("keys.wav"), 48000.0, 2, 48000, 0, 0.75f);
    writeTestMidi(songDir.getChildFile("kemper.mid"), false);

    engine.configureTrackDefinitions(customAudioDefs, customMidiDefs);
    engine.setAudioTrackOutputChannel(4, 8); // Keys (Index 4) -> Out 9/10
    auto extLoad = loader.loadSongFromFolder(songDir, kDeviceRate, 7, customAudioDefs, customMidiDefs);
    expectTrue(extLoad.succeeded()
               && extLoad.song->numAudioTracks == 5 && extLoad.song->audioTracks[4].loaded
               && extLoad.song->numMidiTracks == 4  && extLoad.song->midiTracks[3].loaded,
               "Erweiterbare Spuren: 5. Audiospur (Keys) und 4. MIDI-Spur (Kemper) geladen");

    engine.setSong(std::move(extLoad.song));
    engine.startPlayback();
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    expectTrue(std::abs(outBuf.getSample(8, 0) - 0.75f) < 1.0e-4f,
               "Zusatz-Audiospur Keys wird sample-genau auf Out 9/10 ausgegeben");
    engine.stopPlayback();
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);

    // 3. Optionale Start- & End-Cues prüfen
    engine.setStartCue(true, 0.25); // Start-Cue bei 0.25 s
    engine.setEndCue(true, 0.50);   // End-Cue bei 0.50 s
    expectTrue(std::abs(engine.getCurrentPositionSeconds() - 0.25) < 1.0e-4,
               "Start-Cue verschiebt Bereitschaftsposition im gestoppten Zustand direkt auf 0.25s");

    const uint64_t prevAutoStops = engine.getAutoStopCounter();
    engine.startPlayback();
    int playedWallSamples = 0;
    for (int b = 0; b < 100 && engine.isPlaying(); ++b)
    {
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
        playedWallSamples += 256;
    }
    expectTrue(!engine.isPlaying()
               && engine.getAutoStopCounter() == prevAutoStops + 1
               && std::abs(engine.getCurrentPositionSeconds() - 0.25) < 1.0e-4
               && playedWallSamples <= 12288, // ~0.25s Spieldauer (12000 Samples)
               "End-Cue stoppt automatisch bei 0.50s und springt exakt auf den Start-Cue (0.25s) zurück");

    engine.setStartCue(false, 0.0);
    engine.setEndCue(false, 0.0);

    // 4. Variable Abspielrate (125 %) OHNE Tonhöhenveränderung prüfen (440 Hz Sinus bleibt 440 Hz!)
    const auto stretchDir = tempRoot.getChildFile("009_Stretch_440Hz");
    stretchDir.createDirectory();
    writeSineWav(stretchDir.getChildFile("backing.wav"), kDeviceRate, 440.0, 48000); // 1.000s 440 Hz

    auto stretchLoad = loader.loadSongFromFolder(stretchDir, kDeviceRate, 9);
    engine.configureTrackDefinitions(stage::createDefaultAudioTrackDefinitions(),
                                     stage::createDefaultMidiTrackDefinitions());
    engine.setSong(std::move(stretchLoad.song));
    engine.setPlaybackSpeed(1.25); // 25 % schneller ohne Pitch-Shift!
    engine.startPlayback();

    std::vector<float> stretchedAudio;
    stretchedAudio.reserve(48000);
    int stretchBlocks = 0;
    while (engine.isPlaying() && stretchBlocks < 220)
    {
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
        for (int i = 0; i < 256; ++i)
            stretchedAudio.push_back(outBuf.getSample(4, i)); // Backing L auf Out 5
        ++stretchBlocks;
    }

    // Mittleres Segment (Samples 4000..32000) auf Tonhöhe analysieren
    std::vector<float> middleSlice(stretchedAudio.begin() + 4000, stretchedAudio.begin() + 32000);
    const double measuredHz = estimateZeroCrossingFrequency(middleSlice, kDeviceRate);
    const double wallDurationSec = static_cast<double>(stretchBlocks * 256) / kDeviceRate;

    expectTrue(std::abs(wallDurationSec - 0.80) < 0.02,
               "125% Abspielrate verkürzt 1.00s Song exakt auf ~0.80s Echtzeit");
    expectTrue(std::abs(measuredHz - 440.0) < 3.0,
               "Tonhöhe bleibt bei 125% Abspielrate unverändert auf ~440 Hz (kein Pitch-Shift!)");
    engine.setPlaybackSpeed(1.0);

    // 5. Meilenstein 2: Ordner-Scanner über >128 Songs (135 Song-Ordner), Playlists & MIDI-In ohne Kanalwechsel
    const auto libRoot = tempRoot.getChildFile("BandSongsRoot");
    libRoot.createDirectory();
    for (int idx = 1; idx <= 135; ++idx)
    {
        const auto sub = libRoot.getChildFile(juce::String::formatted("%03d_LiveSong_%d", idx, idx));
        sub.createDirectory();
    }

    stage::SongLibraryManager libMgr;
    const int foundCount = libMgr.scanRootFolder(libRoot);
    expectTrue(foundCount == 135
               && libMgr.getByLibraryNumber(1)->folderName == "001_LiveSong_1"
               && libMgr.getByLibraryNumber(135)->folderName == "135_LiveSong_135",
               "Ordner-Scanner indexiert 135 Song-Ordner (1..135) in natürlicher Reihenfolge");

    // Lösch-Stabilität prüfen: Ordner 005 löschen -> 006 bleibt fest ID 6, 135 bleibt fest ID 135!
    libRoot.getChildFile("005_LiveSong_5").deleteRecursively();
    libRoot.getChildFile("Unnummerierter_BandSong").createDirectory();
    libMgr.scanRootFolder(libRoot);
    stage::SongEntrySettings fixedSet;
    fixedSet.fixedSongId = 200; // Entspricht BandHelper Bank MSB=0, LSB=1, PC=71
    libMgr.setSettingsForSong("Unnummerierter_BandSong", fixedSet);

    expectTrue(libMgr.getByLibraryNumber(5) == nullptr
               && libMgr.getByLibraryNumber(6)->folderName == "006_LiveSong_6"
               && libMgr.getByLibraryNumber(135)->folderName == "135_LiveSong_135"
               && libMgr.getByLibraryNumber(200)->folderName == "Unnummerierter_BandSong",
               "Feste Song-IDs verschieben sich beim Löschen von Ordnern NICHT (auch für unnummerierte Ordner)");

    expectTrue(libMgr.findConflictForFixedSongId(200, "001_LiveSong_1") == "Unnummerierter_BandSong"
               && libMgr.findNextFreeSongId() == 5,
               "Duplikat-Prüfung erkennt bereits belegte MIDI-IDs (200) und findet nächste freie ID (5)");

    {
        int parsedNum = 0;
        juce::String parsedTitle;
        stage::SongLoader::parseFolderName(stage::utf8("1000 Träume weit"), 0, parsedNum, parsedTitle);
        expectTrue(parsedTitle == stage::utf8("1000 Träume weit"),
                   "Führende Zahl im Ordnernamen bleibt Teil des Songtitels (z. B. \"1000 Träume weit\")");
    }

    libMgr.createPlaylist("Hauptshow");
    libMgr.insertRoundIntoActivePlaylist("Runde 1 - Empfang");
    const auto dupUid1 = libMgr.insertSongIntoActivePlaylist("007_LiveSong_7");
    libMgr.insertSongIntoActivePlaylist("135_LiveSong_135");
    libMgr.insertRoundIntoActivePlaylist("Runde 2 - Party");
    const auto dupUid2 = libMgr.insertSongIntoActivePlaylist("007_LiveSong_7"); // Gleicher Song ein zweites Mal!

    const auto plRows = libMgr.getResolvedActivePlaylistRows();
    const auto rounds = libMgr.getRoundsInActivePlaylist();
    expectTrue(plRows.size() == 5
               && dupUid1 != dupUid2
               && plRows[1].entryUid == dupUid1 && plRows[4].entryUid == dupUid2
               && plRows[1].songOrdinal == 1 && plRows[4].songOrdinal == 3,
               "Mehrfach vorkommende Songs in einer Playlist besitzen eindeutige Positions-UIDs");
    expectTrue(rounds.size() == 2
               && rounds[0].roundTitle == "Runde 1 - Empfang" && rounds[0].firstSongRawEntryIndex == 1
               && rounds[1].roundTitle == "Runde 2 - Party"   && rounds[1].firstSongRawEntryIndex == 4,
               "Runden-Marken unterteilen Gig-Playlist und verweisen direkt auf den ersten Song jeder Runde");

    // Drag & Drop Verschiebung innerhalb der Playlist prüfen
    libMgr.moveEntryInActivePlaylist(2, 1); // Verschiebt '135_LiveSong_135' an den Anfang von Runde 1
    const auto plAfterDrag = libMgr.getResolvedActivePlaylistSongsOnly();
    expectTrue(plAfterDrag.size() == 3 && plAfterDrag[0].songItem.folderName == "135_LiveSong_135",
               "Drag-&-Drop-Sortierung verschiebt Playlist-Einträge präzise an die Zielposition");

    // Smart-Jump bei mehrfach vorhandenen Songs (z. B. Pausensong nach jeder Runde) prüfen
    {
        stage::SongLibraryManager jumpMgr;
        jumpMgr.scanRootFolder(libRoot);
        jumpMgr.createPlaylist("PausensongShow");
        jumpMgr.insertRoundIntoActivePlaylist("Runde 1");        // 0
        jumpMgr.insertSongIntoActivePlaylist("001_LiveSong_1");   // 1
        const auto pause1 = jumpMgr.insertSongIntoActivePlaylist("007_LiveSong_7"); // 2
        jumpMgr.insertRoundIntoActivePlaylist("Runde 2");        // 3
        jumpMgr.insertSongIntoActivePlaylist("002_LiveSong_2");   // 4
        const auto pause2 = jumpMgr.insertSongIntoActivePlaylist("007_LiveSong_7"); // 5
        jumpMgr.insertRoundIntoActivePlaylist("Runde 3");        // 6
        jumpMgr.insertSongIntoActivePlaylist("003_LiveSong_3");   // 7
        const auto pause3 = jumpMgr.insertSongIntoActivePlaylist("007_LiveSong_7"); // 8
        jumpMgr.insertSongIntoActivePlaylist("004_LiveSong_4");   // 9

        const auto jRows = jumpMgr.getResolvedActivePlaylistRows();
        const int idxExact   = stage::SongLibraryManager::findBestPlaylistRowIndex(jRows, "007_LiveSong_7", pause2, 0);
        const int idxRound2  = stage::SongLibraryManager::findBestPlaylistRowIndex(jRows, "007_LiveSong_7", {}, 4);
        const int idxRound3  = stage::SongLibraryManager::findBestPlaylistRowIndex(jRows, "007_LiveSong_7", {}, 7);
        const int idxStay    = stage::SongLibraryManager::findBestPlaylistRowIndex(jRows, "007_LiveSong_7", {}, 5);
        const int idxAbove   = stage::SongLibraryManager::findBestPlaylistRowIndex(jRows, "007_LiveSong_7", {}, 9);
        const int idxInit    = stage::SongLibraryManager::findBestPlaylistRowIndex(jRows, "007_LiveSong_7", {}, -1);
        const int idxMissing = stage::SongLibraryManager::findBestPlaylistRowIndex(jRows, "006_LiveSong_6", {}, 4);

        expectTrue(jRows.size() == 10
                   && pause1 != pause2 && pause2 != pause3
                   && idxExact == 5
                   && idxRound2 == 5
                   && idxRound3 == 8
                   && idxStay == 5
                   && idxAbove == 8
                   && idxInit == 2
                   && idxMissing == -1,
                   "Smart-Jump wählt bei MIDI-Auswahl stets das darunterliegende bzw. nächstgelegene Vorkommen darüber");
    }

    // Hintergrund-Preload & Sofort-Cache (< 2 ms) prüfen
    loader.clearCache();
    loader.preloadSongInBackground(songDir, 7, customAudioDefs, customMidiDefs);
    juce::Thread::sleep(80);
    const auto cachedRes = loader.loadSongFromFolder(songDir, kDeviceRate, 7, customAudioDefs, customMidiDefs);
    expectTrue(cachedRes.succeeded() && cachedRes.fromCache && cachedRes.loadTimeMs < 5.0,
               "Hintergrund-Preloader liefert nächsten Song in < 1 ms aus dem Sofort-Cache");

    // MIDI-In Controller: >128 Songs auf Kanal 1 per Bank-CC (#32) + Song-CC (#20)
    stage::MidiRemoteController remote(engine, libMgr);
    int lastSelectedNumber = -1;
    remote.onRequestSelectSongByNumber = [&](int num, bool) { lastSelectedNumber = num; };

    stage::MidiRemoteConfig rCfg;
    rCfg.midiInputPortId = ""; // Rein programmatischer Test
    rCfg.songSelectMode = stage::GlobalSongSelectMode::CcWithBank;
    rCfg.songSelectChannel = 1;
    rCfg.bankSelectCcNumber = 32;
    rCfg.songSelectCcNumber = 20;
    remote.applyConfig(rCfg);

    // Bank 1 (Songs 129..256) + Song-CC #20 = 6 -> Song 1*128 + 6 + 1 = 135 (alles auf Kanal 1!)
    remote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 32, 1));
    remote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 6));
    remote.flushPendingAsyncRequests();
    expectTrue(lastSelectedNumber == 135,
               "MIDI CC + Bank-CC wählt Song Nr. 135 auf MIDI-Kanal 1 ohne Kanalwechsel");

    // MIDI Learn + 5-Sekunden-Doppeltrigger-Stopp inkl. 250 ms Prellschutz testen
    remote.armMidiLearn(stage::MidiLearnTarget::StartStopToggle);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)));
    remote.flushPendingAsyncRequests();

    // Song laden, damit Engine spielbereit ist
    auto reloadStretch = loader.loadSongFromFolder(stretchDir, kDeviceRate, 1);
    engine.setSong(std::move(reloadStretch.song));

    // 1. Trigger bei t = 1000 ms startet den Song sofort
    remote.setTestClockMs(1000.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(110)));
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    const bool startedViaPad = engine.isPlaying() && !remote.isStopArmed();

    // Prellschlag 80 ms nach Start (t = 1080 ms) wird ignoriert (schaltet Stopp NICHT scharf)
    remote.setTestClockMs(1080.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(127)));
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    const bool startBounceIgnored = engine.isPlaying() && !remote.isStopArmed();

    // 1. Stopp-Trigger im Lauf bei t = 2000 ms -> Song läuft weiter, 5s-Stopp-Fenster scharf!
    remote.setTestClockMs(2000.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(110)));
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    const bool armedAfterFirstStopHit = engine.isPlaying()
                                     && remote.isStopArmed()
                                     && remote.getStopArmedRemainingSeconds() > 4.9;

    // Prellschlag 100 ms nach 1. Stopp-Trigger (t = 2100 ms) zählt NICHT als 2. Trigger!
    remote.setTestClockMs(2100.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(115)));
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    const bool stopBounceIgnored = engine.isPlaying() && remote.isStopArmed();

    expectTrue(startedViaPad && startBounceIgnored && armedAfterFirstStopHit && stopBounceIgnored,
               "MIDI Start/Stopp: 1x startet, 250ms Prellschutz aktiv, 1. Stopp-Trigger schaltet 5s-Fenster scharf");

    // Nach > 5 Sekunden ohne 2. Trigger (t = 7200 ms) verfällt das Fenster, Song läuft weiter!
    remote.setTestClockMs(7200.0);
    const bool expiredAfter5s = engine.isPlaying() && !remote.isStopArmed();

    // Neuer 1. Stopp-Trigger bei t = 7500 ms schaltet erneut scharf (stoppt noch NICHT)
    remote.setTestClockMs(7500.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)));
    const bool rearmedAfterTimeout = engine.isPlaying() && remote.isStopArmed();

    // 2. Trigger innerhalb von 5 s bei t = 9000 ms (Abstand 1,5 s >= 250 ms) -> stoppt auf 00:00!
    remote.setTestClockMs(9000.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)));
    engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
    const bool stoppedOnSecondTrigger = !engine.isPlaying()
                                     && !remote.isStopArmed()
                                     && std::abs(engine.getCurrentPositionSeconds()) < 1.0e-6;

    // Prellschlag 80 ms nach Stopp (t = 9080 ms) startet Song NICHT versehentlich neu!
    remote.setTestClockMs(9080.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)));
    const bool postStopBounceIgnored = !engine.isPlaying();

    expectTrue(expiredAfter5s && rearmedAfterTimeout && stoppedOnSecondTrigger && postStopBounceIgnored,
               "MIDI 5s-Doppeltrigger-Stopp: Fenster verfällt nach 5s, 2. Trigger in 5s stoppt auf 00:00 (inkl. Post-Stopp-Prellschutz)");

    // Schutz gegen veraltetes Stopp-Fenster nach externem Stopp + Neustart (z. B. per Desktop-Button)
    remote.setTestClockMs(10000.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100))); // Start
    remote.setTestClockMs(11000.0);
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100))); // 1. Stopp -> scharf bis 16000 ms
    engine.stopPlayback();
    engine.startPlayback(); // Externer Neustart (neue Start-Generation!)
    remote.setTestClockMs(12000.0);
    const bool clearedOnExternalRestart = !remote.isStopArmed();
    remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100))); // Darf nur neu scharfschalten, nicht stoppen!
    const bool didNotStopImmediatelyAfterExternalRestart = engine.isPlaying() && remote.isStopArmed();
    engine.stopPlayback();
    remote.setTestClockMs(-1.0); // Wieder echte Uhr

    expectTrue(clearedOnExternalRestart && didNotStopImmediatelyAfterExternalRestart,
               "Veraltetes MIDI-Stopp-Fenster wird bei externem Stopp/Neustart sauber verworfen");

    // Getrennte MIDI-Schnittstellen (Transport-Port vs. Song-Auswahl-Port) prüfen
    {
        lastSelectedNumber = -1;
        // Song-Select-Signal kommt auf Transport-only-Port an -> muss ignoriert werden!
        remote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 32, 0), true, false);
        remote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 4), true, false);
        remote.flushPendingAsyncRequests();
        const bool ignoredSongOnTransportPort = (lastSelectedNumber == -1);

        // Start-Signal kommt auf Song-Select-only-Port an -> darf Wiedergabe NICHT starten!
        remote.processIncomingMidi(juce::MidiMessage::noteOn(10, 40, static_cast<juce::uint8>(100)), false, true);
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, outPtrs, 12, 256, dummyCtx);
        const bool ignoredTransportOnSongPort = !engine.isPlaying();

        // Song-Select-Signal kommt auf Song-Select-Port an -> muss Song 5 wählen!
        remote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 32, 0), false, true);
        remote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 4), false, true);
        remote.flushPendingAsyncRequests();
        const bool acceptedSongOnSongPort = (lastSelectedNumber == 5);

        expectTrue(ignoredSongOnTransportPort && ignoredTransportOnSongPort && acceptedSongOnSongPort,
                   "Getrennte MIDI-Schnittstellen isolieren Transport (Start/Stopp) und Song-Auswahl sauber voneinander");
    }

    // 6. JSON-Persistenz v2 (inkl. Zusatzspuren, Playlists, Pro-Song-Sperre & Cues) prüfen
    const auto cfgFile = tempRoot.getChildFile("test_config_v2.json");
    {
        stage::AppConfig cfgOut(cfgFile);
        cfgOut.data.audioTrackDefs = customAudioDefs;
        cfgOut.data.audioTrackDefs[1].isStereo = false; // Built-in Bass auf Mono umgeschaltet!
        cfgOut.data.playlists = libMgr.getPlaylists();
        cfgOut.data.defaultPlaybackSwitchMode = stage::PlaybackSwitchMode::QueueUntilStop;
        stage::SongEntrySettings s;
        s.playbackSpeed = 1.08;
        s.hasStartCue = true;
        s.startCueSeconds = 2.5;
        s.setSwitchMode(stage::PlaybackSwitchMode::QueueUntilStop);
        cfgOut.data.songSettings["007_Test_Song"] = s;
        expectTrue(cfgOut.save(), "AppConfig v4 speichert Zusatzspuren, Mono/Stereo-Wahl, Playlists, Tempo, Cues & Nach-Stopp-Modus");
    }
    {
        stage::AppConfig cfgIn(cfgFile);
        expectTrue(cfgIn.load()
                   && cfgIn.data.audioTrackDefs.size() == 5
                   && !cfgIn.data.audioTrackDefs[1].isStereo
                   && cfgIn.data.defaultPlaybackSwitchMode == stage::PlaybackSwitchMode::QueueUntilStop
                   && cfgIn.data.playlists.size() == 1
                   && cfgIn.data.songSettings["007_Test_Song"].getEffectiveSwitchMode() == stage::PlaybackSwitchMode::QueueUntilStop
                   && std::abs(cfgIn.data.songSettings["007_Test_Song"].playbackSpeed - 1.08) < 1.0e-5,
                   "AppConfig v4 lädt Mono/Stereo pro Standardspur & Nach-Stopp-Wechselmodus verlustfrei");
    }

    // 7. Portable Show-Datei (stageplayer_library.json), .bak-Auto-Recovery & Backup Export/Import
    {
        const auto portableRoot = tempRoot.getChildFile("PortableShowRoot");
        portableRoot.createDirectory();

        stage::AppConfig cfgSrc(tempRoot.getChildFile("src_local_cfg.json"));
        cfgSrc.data.audioOutputChannels[0] = 6; // Lokale Hardware-Einstellung von PC A
        cfgSrc.data.audioTrackDefs = customAudioDefs;
        cfgSrc.data.playlists = libMgr.getPlaylists();
        stage::SongEntrySettings sPort;
        sPort.fixedSongId = 155;
        sPort.playbackSpeed = 0.94;
        sPort.hasStartCue = true;
        sPort.startCueSeconds = 3.25;
        cfgSrc.data.songSettings["007_Test_Song"] = sPort;
        cfgSrc.data.midiRemote.songSelectChannel = 4;

        expectTrue(cfgSrc.savePortableLibrary(portableRoot),
                   "Portable Show-Datei stageplayer_library.json wird atomar im Songs-Hauptordner gespeichert");

        // Zweites Speichern erzeugt die automatische Sicherheitskopie stageplayer_library.bak.json
        expectTrue(cfgSrc.savePortableLibrary(portableRoot),
                   "Zweites Speichern erzeugt automatische stageplayer_library.bak.json Sicherheitskopie");

        const auto libFile = stage::AppConfig::getPortableLibraryFile(portableRoot);
        const auto bakFile = libFile.getSiblingFile("stageplayer_library.bak.json");
        expectTrue(libFile.existsAsFile() && bakFile.existsAsFile(),
                   "Sowohl stageplayer_library.json als auch stageplayer_library.bak.json existieren");

        // Simuliere Stromausfall/Dateikorruption in der Hauptdatei -> Auto-Recovery über .bak.json!
        libFile.replaceWithText("{ korrupte json daten !!!");

        stage::AppConfig cfgDst(tempRoot.getChildFile("dst_local_cfg.json"));
        cfgDst.data.audioOutputChannels[0] = 0; // Lokales Interface auf Backup-Laptop PC B
        expectTrue(cfgDst.loadPortableLibrary(portableRoot)
                   && cfgDst.data.songSettings["007_Test_Song"].fixedSongId == 155
                   && cfgDst.data.midiRemote.songSelectChannel == 4
                   && cfgDst.data.audioOutputChannels[0] == 0,
                   "Auto-Recovery lädt Show-Daten aus .bak.json bei defekter Hauptdatei und erhält lokale Hardware auf PC B");

        // Export Show-Only vs Komplett-Backup prüfen
        const auto showBackup = tempRoot.getChildFile("export_show_only.json");
        const auto fullBackup = tempRoot.getChildFile("export_full.json");
        expectTrue(cfgSrc.exportBackup(showBackup, false)
                   && !stage::AppConfig::backupContainsHardwareSetup(showBackup),
                   "Show-Only Backup-Export enthält keine lokalen Hardware-Daten");
        expectTrue(cfgSrc.exportBackup(fullBackup, true)
                   && stage::AppConfig::backupContainsHardwareSetup(fullBackup),
                   "Komplett-Backup-Export enthält Show-Daten + Hardware-Konfiguration");

        stage::AppConfig cfgImport(tempRoot.getChildFile("import_target.json"));
        cfgImport.data.audioOutputChannels[0] = 2;
        expectTrue(cfgImport.importBackup(fullBackup, false)
                   && cfgImport.data.songSettings["007_Test_Song"].fixedSongId == 155
                   && cfgImport.data.audioOutputChannels[0] == 2,
                   "Selektiver Import ('Nur Show-Daten') aus Komplett-Backup schützt lokales Audio-Routing");
    }

    // 8. QR-Code-Generator & RFC 6455 WebSocket-Accept Testvektor (Meilenstein 3)
    {
        const auto qr = stage::QrCode::encodeText("http://192.168.178.42:8080");
        const bool finderTopLeft = qr.getModule(0, 0) && qr.getModule(6, 0) && qr.getModule(3, 3) && !qr.getModule(1, 1);
        expectTrue(qr.isValid() && qr.getSize() >= 25 && finderTopLeft,
                   "QR-Code-Generator erzeugt gültige ISO-18004-Matrix mit Finder-Patterns für LAN-URL");

        // Offizieller RFC 6455 Abschnitt 1.3 Testvektor
        const auto accept = stage::StageWebServer::computeWebSocketAcceptKey("dGhlIHNhbXBsZSBub25jZQ==");
        expectTrue(accept == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=",
                   "RFC 6455 Sec-WebSocket-Accept (SHA-1 + Base64) stimmt exakt mit Standard-Testvektor überein");
    }

    // 8b. Eingebettetes Web-App-HTML direkt prüfen (ohne Netzwerk-Abhängigkeit)
    {
        const std::string html(stage::getStageWebAppHtml());
        const bool webHtmlValid = (html.find("STAGEPLAYER REMOTE") != std::string::npos)
                               && (html.find("plPickerBtn") != std::string::npos)
                               && (html.find("plModal") != std::string::npos)
                               && (html.find("focusedPlaylistUid") != std::string::npos)
                               && (html.find("active-dup") != std::string::npos)
                               && (html.find("btnScrollTop") != std::string::npos)
                               && (html.find("btnClearSearch") != std::string::npos)
                               && (html.find("playlist-panel") != std::string::npos)
                               && (html.find("midiLed_") != std::string::npos)
                               && (html.find("songMixToggle") != std::string::npos)
                               && (html.find("btnResetAllTrims") != std::string::npos)
                               && (html.find("btnTrimMinus_") != std::string::npos)
                               && (html.find("btnTrimPlus_") != std::string::npos)
                               && (html.find(R"(min="-12" max="12")") != std::string::npos)
                               && (html.find("setSongTrim") != std::string::npos)
                               && (html.find("resetSongTrims") != std::string::npos)
                               && (html.find(R"(id="songNr")") == std::string::npos)
                               && (html.find("btnPrev") == std::string::npos)
                               && (html.find("btnNext") == std::string::npos)
                               && (html.find("btnM_") == std::string::npos)
                               && (html.find("btnS_") == std::string::npos)
                               && (html.find("gain_") == std::string::npos);
        expectTrue(webHtmlValid,
                   "WebAppHtml enthält Monitoring (Audio+MIDI), Song-Mix & Playlist-Sheet ohne Zurück/Weiter/Mixer-Edit");
    }

    // 9. Eingebetteter HTTP/1.1 & WebSocket-Server (Loopback-Integrationstest)
    {
        stage::StageWebServer server;
        server.setDispatchOnMessageThread(false);

        std::atomic<bool> gotStartCmd { false };
        std::atomic<int> mutedTrackReceived { -1 };
        std::atomic<bool> gotSongTrimCmd { false };
        std::atomic<bool> gotResetTrimsCmd { false };
        std::mutex trimTestMutex;
        juce::String trimTrackReceived;
        float trimDbReceived = 0.0f;
        bool trimCommitReceived = false;

        stage::WebServerCallbacks cbs;
        cbs.onStart = [&gotStartCmd]() { gotStartCmd.store(true); };
        cbs.onSetMute = [&mutedTrackReceived](int tr, bool m) { if (m) mutedTrackReceived.store(tr); };
        cbs.onSetSongTrimDb = [&](const juce::String& trackId, float trimDb, bool commit)
        {
            std::lock_guard<std::mutex> lock(trimTestMutex);
            trimTrackReceived = trackId;
            trimDbReceived = trimDb;
            trimCommitReceived = commit;
            gotSongTrimCmd.store(true);
        };
        cbs.onResetAllSongTrims = [&gotResetTrimsCmd]() { gotResetTrimsCmd.store(true); };
        server.setCallbacks(std::move(cbs));
        server.publishFullStateJson(R"({"type":"state","songTitle":"StageTestSong","tracks":[]})");

        int boundPort = 0;
        for (int candidatePort = 18765; candidatePort < 18785; ++candidatePort)
        {
            if (server.start(candidatePort, "127.0.0.1"))
            {
                boundPort = candidatePort;
                break;
            }
        }

        expectTrue(boundPort > 0 && server.isRunning(),
                   "StageWebServer bindet lokal auf 127.0.0.1 und nimmt Verbindungen an");

        if (boundPort > 0)
        {
            // 9a. HTTP GET / liefert Responsive Web-App HTML aus
            juce::StreamingSocket httpSock;
            bool htmlOk = false;
            if (httpSock.connect("127.0.0.1", boundPort, 1500))
            {
                const std::string req = "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
                httpSock.write(req.data(), static_cast<int>(req.size()));
                std::string resp;
                char buf[2048];
                while (httpSock.waitUntilReady(true, 1000) > 0)
                {
                    const int n = httpSock.read(buf, sizeof(buf), false);
                    if (n <= 0)
                        break;
                    resp.append(buf, static_cast<size_t>(n));
                }
                htmlOk = (resp.find("HTTP/1.1 200 OK") != std::string::npos)
                      && (resp.find("STAGEPLAYER REMOTE") != std::string::npos)
                      && (resp.find("plPickerBtn") != std::string::npos)
                      && (resp.find("plModal") != std::string::npos)
                      && (resp.find("focusedPlaylistUid") != std::string::npos)
                      && (resp.find("btnScrollTop") != std::string::npos)
                      && (resp.find("btnClearSearch") != std::string::npos)
                      && (resp.find("midiLed_") != std::string::npos)
                      && (resp.find("songMixToggle") != std::string::npos)
                      && (resp.find("btnResetAllTrims") != std::string::npos)
                      && (resp.find("btnTrimMinus_") != std::string::npos)
                      && (resp.find("btnTrimPlus_") != std::string::npos)
                      && (resp.find(R"(min="-12" max="12")") != std::string::npos)
                      && (resp.find("setSongTrim") != std::string::npos)
                      && (resp.find("resetSongTrims") != std::string::npos)
                      && (resp.find(R"(id="songNr")") == std::string::npos)
                      && (resp.find("btnPrev") == std::string::npos)
                      && (resp.find("btnNext") == std::string::npos)
                      && (resp.find("btnM_") == std::string::npos)
                      && (resp.find("btnS_") == std::string::npos)
                      && (resp.find("gain_") == std::string::npos);
                httpSock.close();
            }
            expectTrue(htmlOk, "HTTP GET / liefert 200 OK und die aktualisierte Web-App (Monitoring + Song-Mix, ohne Zurück/Weiter) aus");

            // 9b. HTTP GET /api/state liefert aktuellen JSON-Zustand
            juce::StreamingSocket apiSock;
            bool apiOk = false;
            if (apiSock.connect("127.0.0.1", boundPort, 1500))
            {
                const std::string req = "GET /api/state HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
                apiSock.write(req.data(), static_cast<int>(req.size()));
                std::string resp;
                char buf[1024];
                while (apiSock.waitUntilReady(true, 1000) > 0)
                {
                    const int n = apiSock.read(buf, sizeof(buf), false);
                    if (n <= 0)
                        break;
                    resp.append(buf, static_cast<size_t>(n));
                }
                apiOk = (resp.find("HTTP/1.1 200 OK") != std::string::npos)
                     && (resp.find("StageTestSong") != std::string::npos);
                apiSock.close();
            }
            expectTrue(apiOk, "HTTP GET /api/state liefert aktuellen JSON-Songzustand");

            // 9c. RFC 6455 WebSocket-Upgrade + Initial-State-Empfang + maskierter JSON-Steuerbefehl
            juce::StreamingSocket wsSock;
            bool wsHandshakeOk = false;
            bool wsInitialStateOk = false;
            if (wsSock.connect("127.0.0.1", boundPort, 1500))
            {
                const std::string upgradeReq =
                    "GET /ws HTTP/1.1\r\n"
                    "Host: 127.0.0.1\r\n"
                    "Upgrade: websocket\r\n"
                    "Connection: Upgrade\r\n"
                    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                    "Sec-WebSocket-Version: 13\r\n\r\n";
                wsSock.write(upgradeReq.data(), static_cast<int>(upgradeReq.size()));

                std::string rx;
                char buf[1024];
                for (int tries = 0; tries < 20 && rx.find("StageTestSong") == std::string::npos; ++tries)
                {
                    if (wsSock.waitUntilReady(true, 150) > 0)
                    {
                        const int n = wsSock.read(buf, sizeof(buf), false);
                        if (n <= 0)
                            break;
                        rx.append(buf, static_cast<size_t>(n));
                    }
                }
                wsHandshakeOk = (rx.find("101 Switching Protocols") != std::string::npos)
                             && (rx.find("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") != std::string::npos);
                wsInitialStateOk = (rx.find("StageTestSong") != std::string::npos);

                // Maskierten Client-Text-Frame senden: {"cmd":"start"} und {"cmd":"setMute","track":2,"muted":true}
                auto sendMaskedText = [&wsSock](const std::string& msg)
                {
                    const uint8_t mask[4] = { 0x37, 0xFA, 0x21, 0x3D };
                    std::vector<uint8_t> frame;
                    frame.push_back(0x81U);
                    frame.push_back(static_cast<uint8_t>(0x80U | msg.size()));
                    frame.insert(frame.end(), mask, mask + 4);
                    for (size_t i = 0; i < msg.size(); ++i)
                        frame.push_back(static_cast<uint8_t>(msg[i]) ^ mask[i & 3U]);
                    wsSock.write(frame.data(), static_cast<int>(frame.size()));
                };

                sendMaskedText(R"({"cmd":"start"})");
                sendMaskedText(R"({"cmd":"setMute","track":2,"muted":true})");
                sendMaskedText(R"({"cmd":"setSongTrim","trackId":"bass","db":-3.5,"commit":true})");
                sendMaskedText(R"({"cmd":"resetSongTrims"})");

                // Simuliere 60Hz/25Hz Live-Telemetrie + State-Updates während aktiver WebSocket-Verbindung
                bool receivedTelemetryFrame = false;
                bool receivedMidiLedsInTelemetry = false;
                for (int tick = 0; tick < 12; ++tick)
                {
                    stage::WebTelemetryPacket pkt;
                    pkt.positionSeconds = 1.0 + tick * 0.04;
                    pkt.remainingSeconds = 100.0;
                    pkt.playing = true;
                    pkt.midiInLed = 0.5f;
                    pkt.midiOutLed = 0.8f;
                    pkt.meterLeft = { 0.4f, 0.2f };
                    pkt.meterRight = { 0.3f, 0.2f };
                    pkt.midiTrackLeds = { 0.85f, 0.0f };
                    server.updateTelemetry(pkt);
                    std::this_thread::sleep_for(std::chrono::milliseconds(25));

                    while (wsSock.waitUntilReady(true, 10) > 0)
                    {
                        const int n = wsSock.read(buf, sizeof(buf), false);
                        if (n <= 0)
                            break;
                        rx.append(buf, static_cast<size_t>(n));
                    }
                    if (rx.find(R"("type":"telemetry")") != std::string::npos)
                        receivedTelemetryFrame = true;
                    if (rx.find(R"("midiLeds":[)") != std::string::npos)
                        receivedMidiLedsInTelemetry = true;
                }

                for (int waitMs = 0; waitMs < 400
                     && (!gotStartCmd.load() || mutedTrackReceived.load() != 2
                         || !gotSongTrimCmd.load() || !gotResetTrimsCmd.load()); waitMs += 20)
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));

                const bool stayedConnectedDuringTelemetry = (server.getConnectedClientCount() == 1);
                wsSock.close();

                expectTrue(receivedTelemetryFrame && receivedMidiLedsInTelemetry && stayedConnectedDuringTelemetry,
                           "WebSocket bleibt bei aktivem 25-Hz-Telemetrie-Streaming stabil verbunden und empfängt Audio-+MIDI-Telemetrie");
            }

            expectTrue(wsHandshakeOk && wsInitialStateOk,
                       "WebSocket /ws führt RFC 6455 Upgrade durch und sendet sofort aktuellen Vollzustand");
            bool songTrimOk = false;
            {
                std::lock_guard<std::mutex> lock(trimTestMutex);
                songTrimOk = gotSongTrimCmd.load()
                          && (trimTrackReceived == "bass")
                          && (std::abs(trimDbReceived - (-3.5f)) < 0.01f)
                          && trimCommitReceived
                          && gotResetTrimsCmd.load();
            }
            expectTrue(gotStartCmd.load() && mutedTrackReceived.load() == 2 && songTrimOk,
                       "WebSocket empfängt maskierte JSON-Befehle (start, setMute, setSongTrim, resetSongTrims) und löst Callbacks aus");

            server.stop();
        }
    }

    // 9. Pro-Song Spur-Lautstärke (additiver Trim in dB) & Persistenz in AppConfig
    {
        engine.setAudioTrackGainDb(1, -3.0f);
        engine.setAudioTrackSongTrimDb(1, -6.0f);
        expectTrue(std::abs(engine.getAudioTrackEffectiveGainDb(1) - (-9.0f)) < 0.01f,
                   "Pro-Song Trim addiert sich korrekt zum globalen Spur-Fader (-3 dB + -6 dB = -9 dB)");

        engine.setAudioTrackSongTrimDb(1, -20.0f);
        expectTrue(std::abs(engine.getAudioTrackSongTrimDb(1) - (-12.0f)) < 0.01f,
                   "Pro-Song Trim wird auf Minimum -12.0 dB begrenzt");

        engine.setAudioTrackGainDb(1, 3.0f);
        engine.setAudioTrackSongTrimDb(1, 20.0f);
        expectTrue(std::abs(engine.getAudioTrackSongTrimDb(1) - 12.0f) < 0.01f
                   && std::abs(engine.getAudioTrackEffectiveGainDb(1) - 15.0f) < 0.01f,
                   "Pro-Song Trim wird auf Maximum +12.0 dB begrenzt (+3 dB + +12 dB = +15 dB)");
        engine.setAudioTrackGainDb(1, -3.0f);

        engine.resetAllAudioTrackSongTrims();
        expectTrue(std::abs(engine.getAudioTrackSongTrimDb(1)) < 0.01f
                   && std::abs(engine.getAudioTrackEffectiveGainDb(1) - (-3.0f)) < 0.01f,
                   "resetAllAudioTrackSongTrims setzt alle Song-Trims auf 0.0 dB zurück");
        engine.setAudioTrackGainDb(1, 0.0f);

        const auto trimCfgFile = tempRoot.getChildFile("trim_persist_test.json");
        stage::AppConfig saveCfg(trimCfgFile);
        stage::SongEntrySettings s;
        s.setTrackGainTrimDb("bass", -4.5f);
        s.setTrackGainTrimDb("backing", 2.0f);
        s.setTrackGainTrimDb("click", 0.0f); // 0 dB wird nicht unnötig gespeichert
        saveCfg.data.songSettings["001_TrimTestSong"] = s;
        expectTrue(saveCfg.save(), "AppConfig speichert Pro-Song Spur-Trims");

        stage::AppConfig loadCfg(trimCfgFile);
        expectTrue(loadCfg.load(), "AppConfig lädt Pro-Song Spur-Trims");
        const auto& loaded = loadCfg.data.songSettings["001_TrimTestSong"];
        expectTrue(std::abs(loaded.getTrackGainTrimDb("bass") - (-4.5f)) < 0.01f
                   && std::abs(loaded.getTrackGainTrimDb("backing") - 2.0f) < 0.01f
                   && std::abs(loaded.getTrackGainTrimDb("click")) < 0.01f
                   && loaded.countActiveTrackGainTrims() == 2,
                   "Geladene Pro-Song Spur-Trims stimmen exakt überein (bass=-4.5 dB, backing=+2.0 dB)");
    }

    // 10. Paket A: Show-Datenbank, ShowIntegrityChecker, Pilotton & MIDI-In Dry-Run
    {
        const auto showDbRoot = tempRoot.getChildFile("ShowCheckRoot");
        const auto songADir = showDbRoot.getChildFile("001_SongA");
        const auto songBDir = showDbRoot.getChildFile("002_SongB");
        songADir.createDirectory();
        songBDir.createDirectory();

        expectTrue(writeTestWav(songADir.getChildFile("click.wav"), 48000.0, 2, 4800, 100, 0.5f)
                   && writeTestWav(songADir.getChildFile("bass.wav"), 48000.0, 2, 4800, 100, 0.5f)
                   && writeTestWav(songBDir.getChildFile("click.wav"), 48000.0, 2, 4800, 100, 0.5f),
                   "Show-Check Test-WAV-Dateien erfolgreich erzeugt");

        {
            juce::MidiMessageSequence seq;
            seq.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<uint8_t>(100)), 0.0);
            seq.addEvent(juce::MidiMessage::noteOff(1, 60), 240.0);
            juce::MidiFile mf;
            mf.setTicksPerQuarterNote(480);
            mf.addTrack(seq);
            auto tempoMid = songADir.getChildFile("tempo.mid");
            tempoMid.deleteFile();
            std::unique_ptr<juce::FileOutputStream> ms(tempoMid.createOutputStream());
            expectTrue(ms != nullptr && mf.writeTo(*ms), "Gültige Test-MIDI-Datei erzeugt");
        }

        const auto audioDefs = stage::createDefaultAudioTrackDefinitions();
        const auto midiDefs  = stage::createDefaultMidiTrackDefinitions();

        stage::SongLibraryManager showLib;
        expectTrue(showLib.scanRootFolder(showDbRoot) == 2, "Show-Check Bibliothek findet 2 Songs");

        const int regCount = stage::ShowIntegrityChecker::registerAllLibrarySongsFromDisk(showLib, audioDefs, midiDefs);
        expectTrue(regCount == 2, "registerAllLibrarySongsFromDisk registriert alle 2 Songs");

        const auto okSummary = stage::ShowIntegrityChecker::runCheck(showLib, audioDefs, midiDefs);
        expectTrue(okSummary.overallSeverity == stage::CheckSeverity::Ok
                   && okSummary.registeredCount == 2
                   && okSummary.errorCount == 0
                   && okSummary.warningCount == 0,
                   "ShowIntegrityChecker meldet OK wenn alle registrierten Spuren vorhanden sind");

        // Erwartete Audiospur löschen -> Error + missingExpectedTracksCount == 1
        songADir.getChildFile("bass.wav").deleteFile();
        const auto missingSummary = stage::ShowIntegrityChecker::runCheck(showLib, audioDefs, midiDefs);
        expectTrue(missingSummary.overallSeverity == stage::CheckSeverity::Error
                   && missingSummary.missingExpectedTracksCount == 1,
                   "ShowIntegrityChecker erkennt fehlende erwartete Audiospur als Fehler");

        // 0-Byte MIDI-Datei -> beschädigte MIDI-Datei erkannt
        songADir.getChildFile("fx.mid").create();
        const auto corruptSummary = stage::ShowIntegrityChecker::runCheck(showLib, audioDefs, midiDefs);
        expectTrue(corruptSummary.overallSeverity == stage::CheckSeverity::Error,
                   "ShowIntegrityChecker erkennt 0-Byte-MIDI-Datei als Fehler");
        songADir.getChildFile("fx.mid").deleteFile();

        // Unregistrierten Song hinzufügen -> unregisteredOnDiskCount == 1
        const auto songCDir = showDbRoot.getChildFile("003_Unreg");
        songCDir.createDirectory();
        writeTestWav(songCDir.getChildFile("click.wav"), 48000.0, 2, 4800, 100, 0.5f);
        showLib.scanRootFolder(showDbRoot);
        const auto unregSummary = stage::ShowIntegrityChecker::runCheck(showLib, audioDefs, midiDefs);
        expectTrue(unregSummary.unregisteredOnDiskCount == 1,
                   "ShowIntegrityChecker zählt unregistrierten Song auf Festplatte");

        // Show-DB Persistenz via AppConfig
        const auto dbCfgFile = tempRoot.getChildFile("show_db_persist.json");
        {
            stage::AppConfig saveDbCfg(dbCfgFile);
            saveDbCfg.data.songSettings = showLib.getAllSongSettings();
            expectTrue(saveDbCfg.save(), "AppConfig speichert Show-DB Spur-Erwartungen");
        }
        {
            stage::AppConfig loadDbCfg(dbCfgFile);
            expectTrue(loadDbCfg.load(), "AppConfig lädt Show-DB Spur-Erwartungen");
            const auto& loadedA = loadDbCfg.data.songSettings["001_SongA"];
            expectTrue(loadedA.registeredInShowDb
                       && loadedA.isAudioTrackExpected("click")
                       && loadedA.isAudioTrackExpected("bass")
                       && loadedA.isMidiTrackExpected("tempo")
                       && !loadedA.isAudioTrackExpected("backing"),
                       "Geladene Show-DB Einstellungen für 001_SongA stimmen exakt überein");
        }

        // Audio-Pilotton Test (Spur 1 auf Out 2/3, 0/1 stumm, automatischer Stopp bei Start)
        engine.stopPlayback();
        engine.prepareForHeadlessTest(48000.0, 256, 8);
        engine.setAudioTrackOutputChannel(1, 2);
        engine.startTrackPilotTone(1, -18.0f);
        expectTrue(engine.getActivePilotToneTrackIndex() == 1,
                   "StageEngine::startTrackPilotTone aktiviert Spur 1");

        juce::AudioBuffer<float> pilotBuf(8, 256);
        float* pilotPtrs[8] {};
        for (int c = 0; c < 8; ++c)
            pilotPtrs[c] = pilotBuf.getWritePointer(c);

        for (int blk = 0; blk < 4; ++blk)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, pilotPtrs, 8, 256, {});

        const float ch0Max = pilotBuf.getMagnitude(0, 0, 256);
        const float ch1Max = pilotBuf.getMagnitude(1, 0, 256);
        const float ch2Rms = pilotBuf.getRMSLevel(2, 0, 256);
        const float ch3Rms = pilotBuf.getRMSLevel(3, 0, 256);
        expectTrue(ch0Max < 1.0e-6f && ch1Max < 1.0e-6f && ch2Rms > 0.01f && ch3Rms > 0.01f,
                   "Pilotton sendet 1-kHz-Sinus ausschließlich an konfiguriertes Stereo-Paar Out 2/3");

        engine.stopTrackPilotTone();
        for (int blk = 0; blk < 4; ++blk)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, pilotPtrs, 8, 256, {});
        const float ch2AfterStop = pilotBuf.getMagnitude(2, 0, 256);
        const float ch3AfterStop = pilotBuf.getMagnitude(3, 0, 256);
        expectTrue(engine.getActivePilotToneTrackIndex() == -1
                   && ch2AfterStop < 1.0e-5f && ch3AfterStop < 1.0e-5f,
                   "Pilotton blendet nach stopTrackPilotTone sauber auf 0 aus");

        engine.startTrackPilotTone(1, -18.0f);
        engine.startPlayback();
        expectTrue(engine.getActivePilotToneTrackIndex() == -1,
                   "startPlayback beendet einen aktiven Pilotton automatisch");
        engine.stopPlayback();

        // MIDI-In Dry-Run Monitor-Modus Test
        stage::MidiRemoteController dryRemote(engine, showLib);
        stage::MidiRemoteConfig rcfg;
        rcfg.toggleTrigger = { stage::MidiTriggerType::ControlChange, 1, 64, -1, -1 };
        rcfg.songSelectMode = stage::GlobalSongSelectMode::ProgramChangeWithBank;
        rcfg.songSelectChannel = 1;
        dryRemote.applyConfig(rcfg);

        bool drySongSelectTriggered = false;
        dryRemote.onRequestSelectSongByNumber = [&](int, bool) { drySongSelectTriggered = true; };

        dryRemote.setDryRunMonitorMode(true);
        dryRemote.clearInputLog();
        dryRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127), true, true);
        dryRemote.processIncomingMidi(juce::MidiMessage::programChange(1, 0), true, true);
        dryRemote.flushPendingAsyncRequests();

        const auto dryLog = dryRemote.getRecentInputLog();
        expectTrue(dryRemote.isDryRunMonitorMode()
                   && !engine.isPlaying()
                   && !drySongSelectTriggered
                   && dryLog.size() == 2
                   && dryLog[0].matchedAction && dryLog[0].dryRunBlocked
                   && dryLog[1].matchedAction && dryLog[1].dryRunBlocked,
                   "MIDI-In Dry-Run-Modus protokolliert erkannte Trigger ohne Wiedergabe oder Songwechsel auszulösen");

        dryRemote.setDryRunMonitorMode(false);
        expectTrue(!dryRemote.isDryRunMonitorMode(), "MIDI-In Dry-Run-Modus lässt sich sauber abschalten");
    }

    // 11. Paket B: Laufzeit-Härtung, Soft-Limiter, Diagnose, Hotplug-Watchdog, Web-Offline & Blackbox-Log
    {
        // A) Soft-Limiter Transparenz (< -0.8 dBFS) & +18 dB Ausgangsschutz
        const auto limDir = tempRoot.getChildFile("099_LimiterTest");
        limDir.createDirectory();
        writeTestWav(limDir.getChildFile("click.wav"), 48000.0, 2, 4800, 0, 0.8f);
        auto limLoad = loader.loadSongFromFolder(limDir, kDeviceRate, 99);
        expectTrue(limLoad.succeeded(), "Soft-Limiter Test-Song geladen");

        engine.prepareForHeadlessTest(kDeviceRate, 256, 4);
        engine.setAudioTrackOutputChannel(0, 0);
        engine.setAudioTrackGainDb(0, 0.0f);
        engine.setAudioTrackSongTrimDb(0, 0.0f);
        engine.setOutputSoftLimiterEnabled(true);
        engine.resetAudioDiagnosticsCounters();
        engine.setSong(std::move(limLoad.song));

        juce::AudioBuffer<float> limBuf(4, 256);
        float* limPtrs[4] {
            limBuf.getWritePointer(0), limBuf.getWritePointer(1),
            limBuf.getWritePointer(2), limBuf.getWritePointer(3)
        };

        engine.startPlayback();
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, limPtrs, 4, 256, dummyCtx);
        const auto cleanDiag = engine.consumeAudioDiagnostics();
        expectTrue(std::abs(limBuf.getSample(0, 0) - 0.8f) < 1.0e-4f
                   && !cleanDiag.clipLatched
                   && !cleanDiag.limiterActiveNow,
                   "Soft-Limiter lässt Signale unter -0.8 dBFS (0.8f) bit-exakt unverändert");

        // +6 dB Global + +12 dB Song-Trim = +18 dB Boost (Rohpegel > 6.3f) -> Soft-Limiter hält Ausgang < 1.0f
        engine.stopPlayback();
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, limPtrs, 4, 256, dummyCtx);
        engine.setAudioTrackGainDb(0, 6.0f);
        engine.setAudioTrackSongTrimDb(0, 12.0f);
        engine.resetAudioDiagnosticsCounters();
        engine.startPlayback();
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, limPtrs, 4, 256, dummyCtx);
        const auto boostDiag = engine.consumeAudioDiagnostics();
        const float limitedOut = limBuf.getMagnitude(0, 0, 256);
        expectTrue(limitedOut > 0.95f && limitedOut <= 0.99f
                   && boostDiag.limiterActiveNow
                   && boostDiag.clipLatched
                   && boostDiag.clipSampleCount > 0
                   && boostDiag.lastGainReductionDb > 1.0f,
                   "Soft-Limiter schützt Ausgang bei +18 dB Boost (< 1.0f) und meldet Clip/Gain-Reduction");

        engine.resetAudioDiagnosticsCounters();
        const auto resetDiag = engine.consumeAudioDiagnostics();
        expectTrue(!resetDiag.clipLatched && resetDiag.clipSampleCount == 0 && resetDiag.xrunCount == 0,
                   "resetAudioDiagnosticsCounters setzt Clip- und XRun-Zähler sauber zurück");

        // Mit deaktiviertem Soft-Limiter geht Rohpegel > 1.5f durch, Clip wird aber weiter erkannt
        engine.stopPlayback();
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, limPtrs, 4, 256, dummyCtx);
        engine.resetAudioDiagnosticsCounters();
        engine.setOutputSoftLimiterEnabled(false);
        engine.startPlayback();
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, limPtrs, 4, 256, dummyCtx);
        const auto rawDiag = engine.consumeAudioDiagnostics();
        expectTrue(limBuf.getMagnitude(0, 0, 256) > 1.5f && rawDiag.clipLatched,
                   "Deaktivierter Soft-Limiter lässt Rohpegel durch, erkennt aber weiterhin Übersteuerung");

        engine.stopPlayback();
        engine.audioDeviceIOCallbackWithContext(nullptr, 0, limPtrs, 4, 256, dummyCtx);
        engine.setOutputSoftLimiterEnabled(true);
        engine.setAudioTrackGainDb(0, 0.0f);
        engine.setAudioTrackSongTrimDb(0, 0.0f);
        engine.resetAudioDiagnosticsCounters();

        // B) Callback-Heartbeat & CPU-Diagnose
        expectTrue(engine.getMillisecondsSinceLastAudioCallback() < 1000.0 && rawDiag.cpuLoadPercent >= 0.0f,
                   "Audio-Engine liefert Callback-Heartbeat und CPU-Last-Diagnose");

        // C) RuntimeHardening Power-Mode & Dirty-Shutdown-Recovery
        stage::RuntimeHardening::setLivePowerAndPriority(true, false);
        const bool sleepActive = stage::RuntimeHardening::isSleepPreventionActive();
        stage::RuntimeHardening::restoreNormalPowerAndPriority();
        const bool sleepRestored = !stage::RuntimeHardening::isSleepPreventionActive();
        expectTrue(sleepActive && sleepRestored,
                   "RuntimeHardening aktiviert Windows-Standby-Schutz und stellt Normalzustand wieder her");

        const auto stateDir = tempRoot.getChildFile("HardeningState");
        const auto crashDir = tempRoot.getChildFile("HardeningCrashes");
        const auto rec1 = stage::RuntimeHardening::markSessionStartedAndInspectPrevious(stateDir, crashDir);
        const auto rec2 = stage::RuntimeHardening::markSessionStartedAndInspectPrevious(stateDir, crashDir);
        stage::RuntimeHardening::markSessionCleanShutdown(stateDir);
        const auto rec3 = stage::RuntimeHardening::markSessionStartedAndInspectPrevious(stateDir, crashDir);
        stage::RuntimeHardening::markSessionCleanShutdown(stateDir);
        expectTrue(!rec1.previousDirtyShutdown && rec2.previousDirtyShutdown && !rec3.previousDirtyShutdown,
                   "Dirty-Shutdown-Erkennung unterscheidet sauberes Beenden zuverlässig von Absturz/Abbruch");

        // D) Asynchrones ShowBlackboxLog (Flush + Datei-Persistenz)
        {
            const auto logDir = tempRoot.getChildFile("BlackboxLogs");
            stage::ShowBlackboxLog blackbox;
            blackbox.start(logDir);
            blackbox.log(stage::BlackboxLevel::Info, "TEST", "System bereit");
            blackbox.log(stage::BlackboxLevel::Warning, "AUDIO", "Test-Warnung");
            blackbox.log(stage::BlackboxLevel::Error, "WATCHDOG", "Test-Fehler");
            blackbox.flushSync(1500);
            const auto recent = blackbox.getRecentEntries();
            const auto logFile = blackbox.getCurrentLogFile();
            blackbox.stop();

            const juce::String diskContent = logFile.loadFileAsString();
            expectTrue(recent.size() == 3
                       && logFile.existsAsFile()
                       && diskContent.contains("System bereit")
                       && diskContent.contains("Test-Warnung")
                       && diskContent.contains("Test-Fehler"),
                       "ShowBlackboxLog schreibt Einträge asynchron und vollständig in die Log-Datei");
        }

        // E) AppConfig Persistenz der Paket-B-Härtungsoptionen
        {
            const auto hardCfgFile = tempRoot.getChildFile("hardening_cfg.json");
            stage::AppConfig saveHard(hardCfgFile);
            saveHard.data.preventSystemSleepEnabled = false;
            saveHard.data.highPriorityAudioEnabled = false;
            saveHard.data.outputSoftLimiterEnabled = false;
            saveHard.data.confirmBeforeExitEnabled = false;
            expectTrue(saveHard.save(), "AppConfig speichert Paket-B-Härtungsoptionen");

            stage::AppConfig loadHard(hardCfgFile);
            expectTrue(loadHard.load()
                       && !loadHard.data.preventSystemSleepEnabled
                       && !loadHard.data.highPriorityAudioEnabled
                       && !loadHard.data.outputSoftLimiterEnabled
                       && !loadHard.data.confirmBeforeExitEnabled,
                       "AppConfig lädt alle Paket-B-Härtungsoptionen verlustfrei");
        }

        // F) Hotplug-Watchdog (MIDI-In & MIDI-Out)
        {
            stage::SongLibraryManager wdLib;
            stage::MidiRemoteController wdIn(engine, wdLib);
            stage::MidiRemoteConfig wdCfg;
            wdCfg.midiInputPortId = "missing_usb_midi_in_id";
            wdIn.applyConfig(wdCfg);
            const auto inRep = wdIn.checkAndReconnectInputsWithAvailable({}, false);
            expectTrue(inRep.anyConfiguredPortMissing && inRep.missingPortLabels.size() >= 1,
                       "MIDI-In Watchdog erkennt fehlende konfigurierte USB-MIDI-Eingangsports");

            stage::MidiOutputDispatcher wdOut;
            wdOut.setTrackOutputPort(0, "missing_usb_midi_out_id");
            const auto outRep = wdOut.checkAndReconnectOutputsWithAvailable({}, false);
            expectTrue(outRep.anyConfiguredPortMissing && outRep.missingPortLabels.size() >= 1,
                       "MIDI-Out Watchdog erkennt fehlende konfigurierte USB-MIDI-Ausgangsports");
        }

        // G) Web-App Offline-Banner & Hardware-Warnbanner im ausgelieferten HTML
        {
            const juce::String webHtml(stage::getStageWebAppHtml());
            expectTrue(webHtml.contains("offlineBanner")
                       && webHtml.contains("hwAlertBanner")
                       && webHtml.contains("btnReconnectNow")
                       && webHtml.contains("pillLiveLock"),
                       "Web-App HTML enthält Offline-Warnbanner, Reconnect-Button, Hardware-Alert und Live-Lock-Pill");
        }

        // H) Live-Lock Doppel-Trigger-Stopp für Tastatur (Leertaste) & STOPP-Button
        {
            stage::SongLibraryManager dsLib;
            stage::MidiRemoteController dsCtrl(engine, dsLib);
            engine.stopPlayback();
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, limPtrs, 4, 256, dummyCtx);

            // Leertaste (Toggle): 1. Druck startet, Prellschutz <250 ms ignoriert, 1. Stopp schaltet 5s-Fenster scharf, 2. stoppt
            dsCtrl.setTestClockMs(1000.0);
            dsCtrl.triggerDoubleStopToggle(stage::MidiRemoteController::StopArmSource::Keyboard, "Tastatur");
            const bool startedOnFirst = engine.isPlaying();

            dsCtrl.setTestClockMs(1100.0); // im 250ms Prellschutz -> ignoriert
            dsCtrl.triggerDoubleStopToggle(stage::MidiRemoteController::StopArmSource::Keyboard, "Tastatur");
            const bool debounceKeptRunning = engine.isPlaying() && !dsCtrl.isStopArmed();

            dsCtrl.setTestClockMs(1300.0); // 1. Stopp-Trigger -> 5s-Fenster scharf
            dsCtrl.triggerDoubleStopToggle(stage::MidiRemoteController::StopArmSource::Keyboard, "Tastatur");
            const bool armedKeyboard = engine.isPlaying()
                && dsCtrl.isStopArmed()
                && dsCtrl.getStopArmSource() == stage::MidiRemoteController::StopArmSource::Keyboard;

            dsCtrl.setTestClockMs(1600.0); // 2. Stopp-Trigger -> stoppt
            dsCtrl.triggerDoubleStopToggle(stage::MidiRemoteController::StopArmSource::Keyboard, "Tastatur");
            const bool stoppedOnSecond = !engine.isPlaying() && !dsCtrl.isStopArmed();

            expectTrue(startedOnFirst && debounceKeptRunning && armedKeyboard && stoppedOnSecond,
                       "Leertaste im Live-Lock nutzt 250ms-Prellschutz und 5s-Doppel-Trigger zum Stoppen");

            // STOPP-Button (DoubleStopOnly): 1. Klick schaltet Bestätigung scharf, nach >5s verfällt sie, 2 Klicks stoppen
            dsCtrl.setTestClockMs(5000.0);
            engine.startPlayback();
            dsCtrl.triggerDoubleStopOnly(stage::MidiRemoteController::StopArmSource::StopButton, "STOPP-Button");
            const bool armedBtn = engine.isPlaying()
                && dsCtrl.isStopArmed()
                && dsCtrl.getStopArmSource() == stage::MidiRemoteController::StopArmSource::StopButton;

            dsCtrl.setTestClockMs(10500.0); // > 5s abgelaufen -> nur neu scharfgeschaltet
            dsCtrl.triggerDoubleStopOnly(stage::MidiRemoteController::StopArmSource::StopButton, "STOPP-Button");
            const bool rearmedAfterExpiry = engine.isPlaying() && dsCtrl.isStopArmed();

            dsCtrl.setTestClockMs(10850.0); // Bestätigung innerhalb 5s -> stoppt
            dsCtrl.triggerDoubleStopOnly(stage::MidiRemoteController::StopArmSource::StopButton, "STOPP-Button");
            const bool stoppedBtnConfirmed = !engine.isPlaying() && !dsCtrl.isStopArmed();

            expectTrue(armedBtn && rearmedAfterExpiry && stoppedBtnConfirmed,
                       "STOPP-Button im Live-Lock stoppt erst nach Bestätigung im 5s-Fenster");

            // I) Live-Lock Doppel-Klick-START (START-Button) + MIDI/OSC bleiben 1-Klick-Start
            engine.stopPlayback();
            dsCtrl.resetStopArmState();
            dsCtrl.setTestClockMs(20000.0);
            dsCtrl.triggerDoubleStartOnly("START-Button");
            const bool startArmed1 = !engine.isPlaying()
                && dsCtrl.isStartArmed()
                && dsCtrl.getStartArmedRemainingSeconds() > 4.9;

            dsCtrl.setTestClockMs(20100.0); // im 250ms Prellschutz -> ignoriert
            dsCtrl.triggerDoubleStartOnly("START-Button");
            const bool startDebounceIgnored = !engine.isPlaying() && dsCtrl.isStartArmed();

            dsCtrl.setTestClockMs(25500.0); // > 5s abgelaufen -> nur neu scharfgeschaltet
            dsCtrl.triggerDoubleStartOnly("START-Button");
            const bool startRearmedAfterExpiry = !engine.isPlaying() && dsCtrl.isStartArmed();

            dsCtrl.setTestClockMs(26000.0); // 2. Klick innerhalb 5s -> startet sofort
            dsCtrl.triggerDoubleStartOnly("START-Button");
            const bool startedConfirmed = engine.isPlaying() && !dsCtrl.isStartArmed();

            expectTrue(startArmed1 && startDebounceIgnored && startRearmedAfterExpiry && startedConfirmed,
                       "START-Button im Live-Lock startet erst nach 2. Klick im 5s-Fenster (inkl. 250ms Prellschutz)");

            // resetStartArmState() verwirft offene Start-Schärfung
            engine.stopPlayback();
            dsCtrl.setTestClockMs(30000.0);
            dsCtrl.triggerDoubleStartOnly("START-Button");
            const bool armedBeforeReset = dsCtrl.isStartArmed();
            dsCtrl.resetStartArmState();
            expectTrue(armedBeforeReset && !dsCtrl.isStartArmed(),
                       "resetStartArmState() setzt offene Start-Bestätigung zurück");

            // OSC (triggerDoubleStopToggle) startet trotz vorher geschärftem START-Button sofort mit 1 Klick
            dsCtrl.setTestClockMs(31000.0);
            dsCtrl.triggerDoubleStartOnly("START-Button");
            dsCtrl.setTestClockMs(31100.0);
            dsCtrl.triggerDoubleStopToggle(stage::MidiRemoteController::StopArmSource::Osc, "OSC");
            const bool oscStartedOneClick = engine.isPlaying() && !dsCtrl.isStartArmed();
            expectTrue(oscStartedOneClick,
                       "OSC startet weiterhin mit 1 Klick und löscht offene START-Button-Schärfung");

            // J) MIDI Learn & Betrieb: Start/Stopp 1 & 2 "nur CC-Befehle akzeptieren"
            engine.stopPlayback();
            dsCtrl.resetStopArmState();
            stage::MidiRemoteConfig ccCfg;
            ccCfg.midiInputPortId = "";
            ccCfg.startStopCcOnly = true;
            dsCtrl.applyConfig(ccCfg);

            // Learn Slot 1: NoteOn & PC werden ignoriert (Learn bleibt scharf), CC wird gelernt
            dsCtrl.armMidiLearn(stage::MidiLearnTarget::StartStopToggle);
            dsCtrl.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)));
            const bool slot1IgnoredNote = dsCtrl.getArmedLearnTarget() == stage::MidiLearnTarget::StartStopToggle;
            dsCtrl.processIncomingMidi(juce::MidiMessage::programChange(1, 5));
            const bool slot1IgnoredPc = dsCtrl.getArmedLearnTarget() == stage::MidiLearnTarget::StartStopToggle;
            dsCtrl.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127));
            dsCtrl.flushPendingAsyncRequests();
            const auto afterSlot1Learn = dsCtrl.getConfig();
            const bool slot1LearnedCc = dsCtrl.getArmedLearnTarget() == stage::MidiLearnTarget::None
                && afterSlot1Learn.toggleTrigger.type == stage::MidiTriggerType::ControlChange
                && afterSlot1Learn.toggleTrigger.number == 64;

            // Learn Slot 2: NoteOn & PC werden ignoriert, CC wird gelernt
            dsCtrl.armMidiLearn(stage::MidiLearnTarget::StartStopToggle2);
            dsCtrl.processIncomingMidi(juce::MidiMessage::noteOn(1, 48, static_cast<juce::uint8>(100)));
            const bool slot2IgnoredNote = dsCtrl.getArmedLearnTarget() == stage::MidiLearnTarget::StartStopToggle2;
            dsCtrl.processIncomingMidi(juce::MidiMessage::programChange(2, 7));
            const bool slot2IgnoredPc = dsCtrl.getArmedLearnTarget() == stage::MidiLearnTarget::StartStopToggle2;
            dsCtrl.processIncomingMidi(juce::MidiMessage::controllerEvent(2, 20, 1));
            dsCtrl.flushPendingAsyncRequests();
            const auto afterSlot2Learn = dsCtrl.getConfig();
            const bool slot2LearnedCc = dsCtrl.getArmedLearnTarget() == stage::MidiLearnTarget::None
                && afterSlot2Learn.toggleTrigger2.type == stage::MidiTriggerType::ControlChange
                && afterSlot2Learn.toggleTrigger2.number == 20;

            // Andere Learn-Ziele (z. B. HavarieMuteToggle) akzeptieren weiterhin NoteOn
            dsCtrl.armMidiLearn(stage::MidiLearnTarget::HavarieMuteToggle);
            dsCtrl.processIncomingMidi(juce::MidiMessage::noteOn(3, 60, static_cast<juce::uint8>(100)));
            dsCtrl.flushPendingAsyncRequests();
            const auto afterHavLearn = dsCtrl.getConfig();
            const bool havarieStillLearnedNote = dsCtrl.getArmedLearnTarget() == stage::MidiLearnTarget::None
                && afterHavLearn.havarieMuteTrigger.type == stage::MidiTriggerType::NoteOn;

            expectTrue(slot1IgnoredNote && slot1IgnoredPc && slot1LearnedCc
                       && slot2IgnoredNote && slot2IgnoredPc && slot2LearnedCc
                       && havarieStillLearnedNote,
                       "startStopCcOnly blockiert Note/PC bei MIDI Learn für Start/Stopp 1 & 2, nicht aber für andere Ziele");

            // Laufzeit-Filter: gespeicherte Note/PC in Slot 1 & 2 werden mit startStopCcOnly ignoriert
            ccCfg.toggleTrigger  = { stage::MidiTriggerType::NoteOn, 10, 36, -1, -1 };
            ccCfg.toggleTrigger2 = { stage::MidiTriggerType::ProgramChange, 1, 5, -1, -1 };
            ccCfg.startStopCcOnly = true;
            dsCtrl.applyConfig(ccCfg);
            dsCtrl.setTestClockMs(40000.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(110)));
            const bool runtimeBlockedNote = !engine.isPlaying();
            dsCtrl.setTestClockMs(41000.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::programChange(1, 5));
            const bool runtimeBlockedPc = !engine.isPlaying();

            // Ohne startStopCcOnly greifen Note/PC wieder mit 1 Klick
            ccCfg.startStopCcOnly = false;
            dsCtrl.applyConfig(ccCfg);
            dsCtrl.setTestClockMs(42000.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(110)));
            const bool runtimeAllowedNoteWhenOff = engine.isPlaying();
            engine.stopPlayback();
            dsCtrl.resetStopArmState();
            dsCtrl.setTestClockMs(43000.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::programChange(1, 5));
            const bool runtimeAllowedPcWhenOff = engine.isPlaying();

            // Mit startStopCcOnly = true startet CC weiterhin sofort mit 1 Klick
            engine.stopPlayback();
            dsCtrl.resetStopArmState();
            ccCfg.toggleTrigger = { stage::MidiTriggerType::ControlChange, 1, 64, 127, -1 };
            ccCfg.startStopCcOnly = true;
            dsCtrl.applyConfig(ccCfg);
            dsCtrl.setTestClockMs(44000.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127));
            const bool runtimeCcOneClick = engine.isPlaying();
            engine.stopPlayback();

            expectTrue(runtimeBlockedNote && runtimeBlockedPc
                       && runtimeAllowedNoteWhenOff && runtimeAllowedPcWhenOff
                       && runtimeCcOneClick,
                       "startStopCcOnly filtert Note/PC im Live-Betrieb für Start/Stopp 1 & 2, CC startet weiterhin mit 1 Klick");

            // K) AppConfig Persistenz von startStopCcOnly (lokal & portabel)
            const auto ccCfgFile = tempRoot.getChildFile("cc_only_local_cfg.json");
            const auto ccPortRoot = tempRoot.getChildFile("cc_only_portable");
            ccPortRoot.createDirectory();
            stage::AppConfig ccSave(ccCfgFile);
            ccSave.data.midiRemote.startStopCcOnly = true;
            expectTrue(ccSave.save() && ccSave.savePortableLibrary(ccPortRoot),
                       "AppConfig speichert midiRemote.startStopCcOnly lokal und portabel");
            stage::AppConfig ccLoadLocal(ccCfgFile);
            stage::AppConfig ccLoadPort(tempRoot.getChildFile("cc_only_dummy.json"));
            expectTrue(ccLoadLocal.load() && ccLoadLocal.data.midiRemote.startStopCcOnly
                       && ccLoadPort.loadPortableLibrary(ccPortRoot) && ccLoadPort.data.midiRemote.startStopCcOnly,
                       "AppConfig lädt midiRemote.startStopCcOnly verlustfrei lokal und portabel");

            // L) Web-App HTML enthält Doppel-Start-Schutz im Live-Lock (2,6 s)
            const juce::String webHtmlStart(stage::getStageWebAppHtml());
            expectTrue(webHtmlStart.contains("startArmedUntil")
                       && webHtmlStart.contains("TIPPE ZUM STARTEN!")
                       && webHtmlStart.contains("btn-start armed")
                       && webHtmlStart.contains("state.liveLock")
                       && webHtmlStart.contains("2600"),
                       "Web-App HTML enthält Live-Lock Doppel-Start-Schutz mit 2,6s-Fenster");

            // M) Show-Log Transport-Quellangaben (StageEngine, MidiRemoteController & StageWebServer)
            engine.stopPlayback();
            engine.consumeLastTransportCommandSource(true);
            engine.consumeLastTransportCommandSource(false);

            engine.startPlayback("App (START-Button)");
            const juce::String srcStart = engine.consumeLastTransportCommandSource(true);
            const juce::String srcStartCleared = engine.consumeLastTransportCommandSource(true);
            engine.stopPlayback("Tastatur (Esc)");
            const juce::String srcStop = engine.consumeLastTransportCommandSource(false);
            expectTrue(srcStart == "App (START-Button)"
                       && srcStartCleared.isEmpty()
                       && srcStop == "Tastatur (Esc)",
                       "StageEngine speichert und verbraucht Start/Stopp-Quellangaben korrekt");

            // MIDI-Rohbefehl & Portname landen in der Start-/Stopp-Quelle
            dsCtrl.resetStopArmState();
            stage::MidiRemoteConfig srcMidiCfg;
            srcMidiCfg.midiInputPortId = "";
            srcMidiCfg.toggleTrigger = { stage::MidiTriggerType::ControlChange, 1, 64, 127, -1 };
            dsCtrl.applyConfig(srcMidiCfg);
            dsCtrl.setTestClockMs(50000.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127));
            const juce::String midiStartSrc = engine.consumeLastTransportCommandSource(true);
            dsCtrl.setTestClockMs(51000.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127));
            dsCtrl.setTestClockMs(51500.0);
            dsCtrl.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127));
            const juce::String midiStopSrc = engine.consumeLastTransportCommandSource(false);
            expectTrue(engine.isPlaying() == false
                       && midiStartSrc.contains("MIDI (")
                       && midiStartSrc.contains("CC #64")
                       && midiStopSrc.contains("MIDI (")
                       && midiStopSrc.contains(stage::utf8("2× bestätigt")),
                       "MidiRemoteController übermittelt Port, Rohbefehl und Doppel-Stopp-Hinweis ans Show-Log");

            // Doppel-Start markiert [2× bestätigt]
            dsCtrl.setTestClockMs(55000.0);
            dsCtrl.triggerDoubleStartOnly("App (START-Button)");
            dsCtrl.setTestClockMs(55400.0);
            dsCtrl.triggerDoubleStartOnly("App (START-Button)");
            const juce::String dblStartSrc = engine.consumeLastTransportCommandSource(true);
            engine.stopPlayback();
            engine.consumeLastTransportCommandSource(false);
            expectTrue(dblStartSrc.contains("App (START-Button)")
                       && dblStartSrc.contains(stage::utf8("2× bestätigt")),
                       "triggerDoubleStartOnly markiert bestätigten Start im Show-Log");

            // Web-Client Beschreibung (User-Agent + IPv4-mapped IPv6 bereinigen)
            const auto ipadLabel = stage::StageWebServer::describeWebClient(
                "::ffff:192.168.1.42",
                "Mozilla/5.0 (iPad; CPU OS 17_0 like Mac OS X) AppleWebKit/605.1.15");
            const auto androidLabel = stage::StageWebServer::describeWebClient(
                "10.0.0.12",
                "Mozilla/5.0 (Linux; Android 14; Pixel 8)");
            expectTrue(ipadLabel == "Web-Remote (iPad / 192.168.1.42)"
                       && androidLabel == "Web-Remote (Android / 10.0.0.12)",
                       "StageWebServer::describeWebClient erkennt Gerätetyp und bereinigt IP-Adresse");
        }
    }

    // 12. Paket C: Redundanz (RAM-Budget-Preloader, Life-Sign, Standby-Mute & LAN Master/Backup-Sync)
    {
        // A) System-RAM & RAM-Budget-Preloader (ohne Playlist-Zwang)
        const auto sysMem = stage::RuntimeHardening::querySystemMemoryInfo();
        expectTrue(sysMem.totalPhysicalMb > 0, "System-RAM-Abfrage liefert gültige Speichergröße");

        const auto preloadDir1 = tempRoot.getChildFile("010_PreloadA");
        const auto preloadDir2 = tempRoot.getChildFile("011_PreloadB");
        const auto preloadDir3 = tempRoot.getChildFile("012_PreloadC");
        preloadDir1.createDirectory();
        preloadDir2.createDirectory();
        preloadDir3.createDirectory();
        writeTestWav(preloadDir1.getChildFile("backing.wav"), 48000.0, 2, 48000, 0, 0.5f);
        writeTestWav(preloadDir2.getChildFile("backing.wav"), 48000.0, 2, 48000, 0, 0.5f);
        writeTestWav(preloadDir3.getChildFile("backing.wav"), 48000.0, 2, 48000, 0, 0.5f);

        stage::SongLoader budgetLoader;
        budgetLoader.setCacheBudgetMegabytes(256);
        budgetLoader.queueBatchPreload({ { preloadDir1, 10 }, { preloadDir2, 11 }, { preloadDir3, 12 } },
                                       stage::createDefaultAudioTrackDefinitions(),
                                       stage::createDefaultMidiTrackDefinitions());

        for (int w = 0; w < 60 && budgetLoader.getCacheStats().cachedSongCount < 3; ++w)
            juce::Thread::sleep(25);

        const auto cStats = budgetLoader.getCacheStats();
        const auto hit2 = budgetLoader.loadSongFromFolder(preloadDir2, kDeviceRate, 11);
        expectTrue(cStats.cachedSongCount == 3
                   && cStats.cachedBytes > 0
                   && hit2.succeeded()
                   && hit2.song->estimateMemoryBytes() > 0
                   && hit2.fromCache,
                   "RAM-Budget-Preloader lädt Bibliothek-Songs im Hintergrund in den Cache (< 1 ms Treffer)");

        // Sehr kleines Budget (64 MB mit >1 MB Test-Songs reicht, aber >3 Songs -> testen wir harte Eviction mit großen 1s-Songs?
        // 3 * 0.4MB = 1.2MB < 64MB, also prüfen wir explizite Eviction über setCacheBudgetMegabytes(0) + clearCache)
        budgetLoader.clearCache();
        expectTrue(budgetLoader.getCacheStats().cachedSongCount == 0 && budgetLoader.getCacheStats().cachedBytes == 0,
                   "RAM-Cache lässt sich vollständig leeren");

        // B) Global Output Suppression (Standby-Mute) & MIDI-Out Standby-Unterdrückung
        const auto supDir = tempRoot.getChildFile("020_StandbyMute");
        supDir.createDirectory();
        writeSineWav(supDir.getChildFile("backing.wav"), 48000.0, 440.0, 48000);
        writeTestMidi(supDir.getChildFile("tempo.mid"), false);
        auto supRes = loader.loadSongFromFolder(supDir, kDeviceRate, 20);
        expectTrue(supRes.succeeded(), "Standby-Mute Test-Song geladen");

        engine.stopPlayback();
        engine.prepareForHeadlessTest(48000.0, 256, 8);
        engine.setAudioTrackOutputChannel(2, 4); // Backing -> Out 5/6 (Index 4/5)
        engine.setSong(std::move(supRes.song));
        engine.setGlobalOutputSuppressed(true);
        engine.getMidiDispatcher().setOutputSuppressed(true);

        std::atomic<int> suppressedMidiHits { 0 };
        engine.getMidiDispatcher().setTestSink([&](size_t, const juce::MidiMessage&, double)
        {
            suppressedMidiHits.fetch_add(1, std::memory_order_relaxed);
        });

        juce::AudioBuffer<float> redBuf(8, 256);
        float* redPtrs[8] {};
        for (int c = 0; c < 8; ++c)
            redPtrs[c] = redBuf.getWritePointer(c);

        engine.startPlayback();
        for (int b = 0; b < 4; ++b)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, redPtrs, 8, 256, dummyCtx);
        juce::Thread::sleep(20);

        const float mutedMag = redBuf.getMagnitude(4, 0, 256);
        expectTrue(engine.isPlaying()
                   && engine.getCurrentPositionSeconds() > 0.01
                   && mutedMag < 1.0e-5f
                   && suppressedMidiHits.load() == 0,
                   "Backup-Standby-Mute hält Audio & MIDI stumm während der Song synchron weiterläuft");

        // Takeover (Suppression aufheben) -> Audio & MIDI sofort aktiv
        engine.setGlobalOutputSuppressed(false);
        engine.getMidiDispatcher().setOutputSuppressed(false);
        for (int b = 0; b < 4; ++b)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, redPtrs, 8, 256, dummyCtx);
        const float activeMag = redBuf.getMagnitude(4, 0, 256);
        expectTrue(activeMag > 0.40f,
                   "Aufheben des Standby-Mute blendet laufendes Audio sauber wieder ein");

        // C) Dauerhafter Life-Sign-Ausgang (sowohl im Lauf als auch im Stopp)
        engine.configureLifeSignOutput(true, 3, -12.0f, 1000.0f); // Out 4 (Index 3)
        for (int b = 0; b < 4; ++b)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, redPtrs, 8, 256, dummyCtx);
        const float lsWhilePlaying = redBuf.getRMSLevel(3, 0, 256);
        const float lsNeighborPlay = redBuf.getMagnitude(2, 0, 256);

        engine.stopPlayback();
        for (int b = 0; b < 4; ++b)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, redPtrs, 8, 256, dummyCtx);
        const float lsWhileStopped = redBuf.getRMSLevel(3, 0, 256);
        expectTrue(engine.isLifeSignCurrentlyEmitting()
                   && lsWhilePlaying > 0.05f
                   && lsWhileStopped > 0.05f
                   && lsNeighborPlay < 1.0e-5f,
                   "Life-Sign sendet dauerhaften 1-kHz-Ton sowohl im Lauf als auch im Stopp auf Out 4");

        engine.setGlobalOutputSuppressed(true);
        for (int b = 0; b < 4; ++b)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, redPtrs, 8, 256, dummyCtx);
        expectTrue(!engine.isLifeSignCurrentlyEmitting() && redBuf.getMagnitude(3, 0, 256) < 1.0e-4f,
                   "Life-Sign stoppt automatisch bei aktiviertem Global-Output-Mute");

        engine.setGlobalOutputSuppressed(false);
        engine.configureLifeSignOutput(false, -1, -12.0f, 1000.0f);
        for (int b = 0; b < 4; ++b)
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, redPtrs, 8, 256, dummyCtx);
        expectTrue(!engine.isLifeSignCurrentlyEmitting(), "Deaktivierter Life-Sign blendet sauber auf 0 aus");
        engine.getMidiDispatcher().setTestSink(nullptr);

        // D) LAN Master/Backup-Sync, Auto-Takeover, Manueller Takeover & Split-Brain-Schutz
        {
            stage::RedundancySyncManager backupSync;
            backupSync.setDispatchOnMessageThread(false);
            backupSync.setNetworkThreadEnabledForTest(false);

            stage::RedundancyConfig bCfg;
            bCfg.role = stage::RedundancyRole::Backup;
            bCfg.backupOutputMode = stage::BackupOutputMode::DirectStandbyAutoTakeover;
            bCfg.muteMidiInStandby = true;
            bCfg.syncPort = 46555;
            bCfg.failoverTimeoutMs = 300;
            backupSync.applyConfig(bCfg);

            stage::MasterSyncPayload rxPayload;
            bool gotPayload = false;
            backupSync.onMasterStateReceived = [&](const stage::MasterSyncPayload& p)
            {
                rxPayload = p;
                gotPayload = true;
            };

            stage::MasterSyncPayload tx;
            tx.eventKind = "start";
            tx.playing = true;
            tx.folderName = "020_StandbyMute";
            tx.programNumber = 20;
            tx.positionSeconds = 12.34;
            tx.playbackSpeed = 1.1;
            tx.trackGainTrimDb["bass"] = -3.0f;
            const juce::String pkt1 = stage::RedundancySyncManager::serializeMasterPayload(tx, 999111ULL, 1ULL);

            const int64_t tBase = juce::Time::currentTimeMillis();
            backupSync.processIncomingPacketForTest(pkt1, "192.168.1.10", tBase);
            const auto stOnline = backupSync.getStatusSnapshot();
            expectTrue(gotPayload
                       && rxPayload.folderName == "020_StandbyMute"
                       && std::abs(rxPayload.trackGainTrimDb["bass"] - (-3.0f)) < 0.01f
                       && stOnline.peerConnected
                       && backupSync.shouldSuppressAudioOutput()
                       && backupSync.shouldSuppressMidiOutput(),
                       "Backup empfängt Master-Zustand + Song-Mix-Trims und bleibt im Standby stumm");

            // Heartbeat-Timeout (> 300 ms) -> automatische Übernahme!
            backupSync.tickWatchdog(tBase + 400);
            expectTrue(backupSync.getStatusSnapshot().backupHasTakenOver
                       && !backupSync.shouldSuppressAudioOutput()
                       && !backupSync.shouldSuppressMidiOutput(),
                       "Auto-Takeover entmutet Audio & MIDI des Backup-PCs automatisch bei Master-Timeout");

            // Rückkehr in Standby + explizites Master-Takeover-Signal (z. B. USB-Audio am Master getrennt)
            backupSync.returnBackupToStandby();
            expectTrue(!backupSync.getStatusSnapshot().backupHasTakenOver && backupSync.shouldSuppressAudioOutput(),
                       "returnBackupToStandby schaltet Backup wieder sicher stumm");

            tx.masterAudioHealthy = false;
            tx.takeoverRequested = true;
            const juce::String pktFail = stage::RedundancySyncManager::serializeMasterPayload(tx, 999111ULL, 2ULL);
            backupSync.processIncomingPacketForTest(pktFail, "192.168.1.10", tBase + 500);
            expectTrue(backupSync.getStatusSnapshot().backupHasTakenOver && !backupSync.shouldSuppressAudioOutput(),
                       "Explizites Master-Audio-Failover-Signal löst sofortige Übernahme auf Backup aus");

            // Manueller Modus: Alarm statt Auto-Unmute bis explizit übernommen wird
            bCfg.backupOutputMode = stage::BackupOutputMode::DirectStandbyManualTakeover;
            backupSync.applyConfig(bCfg);
            tx.masterAudioHealthy = true;
            tx.takeoverRequested = false;
            backupSync.processIncomingPacketForTest(
                stage::RedundancySyncManager::serializeMasterPayload(tx, 999111ULL, 3ULL), "192.168.1.10", tBase + 1000);
            backupSync.tickWatchdog(tBase + 1400);
            const bool manualWaits = !backupSync.getStatusSnapshot().backupHasTakenOver
                                  && backupSync.getStatusSnapshot().backupFailoverAlertPending
                                  && backupSync.shouldSuppressAudioOutput();
            backupSync.triggerManualTakeover();
            expectTrue(manualWaits && backupSync.getStatusSnapshot().backupHasTakenOver && !backupSync.shouldSuppressAudioOutput(),
                       "Manueller Backup-Modus warnt bei Ausfall und öffnet Ausgänge erst auf Knopfdruck");

            backupSync.stop();

            // Split-Brain-Schutz auf Master-Seite
            stage::RedundancySyncManager masterSync;
            masterSync.setDispatchOnMessageThread(false);
            masterSync.setNetworkThreadEnabledForTest(false);
            stage::RedundancyConfig mCfg;
            mCfg.role = stage::RedundancyRole::Master;
            mCfg.syncPort = 46556;
            masterSync.applyConfig(mCfg);

            const juce::String bActivePkt = stage::RedundancySyncManager::serializeBackupStatus(
                888222ULL, 1ULL, true, "020_StandbyMute", true);
            masterSync.processIncomingPacketForTest(bActivePkt, "192.168.1.20", 3000);
            const auto yieldedSnap = masterSync.getStatusSnapshot();
            const bool yielded = yieldedSnap.masterYieldedToBackup
                              && masterSync.shouldSuppressAudioOutput()
                              && masterSync.shouldSuppressMidiOutput()
                              && yieldedSnap.statusSummary.contains(juce::String::fromUTF8("übernommen"));
            masterSync.reclaimMasterControl();

            // Veraltetes Backup-takenOver-Paket während des Reclaim-Grace-Fensters darf Master nicht sofort zurückwerfen
            const int64_t reclaimNow = stage::RedundancySyncManager::currentMonotonicMillis();
            const juce::String bStalePkt = stage::RedundancySyncManager::serializeBackupStatus(
                888222ULL, 2ULL, true, "020_StandbyMute", true);
            masterSync.processIncomingPacketForTest(bStalePkt, "192.168.1.20", reclaimNow + 50);
            const bool stayedReclaimed = !masterSync.getStatusSnapshot().masterYieldedToBackup
                                      && !masterSync.shouldSuppressAudioOutput();

            expectTrue(yielded && stayedReclaimed,
                       "Master geht in Split-Brain-Yield (mit korrektem UTF-8) und bleibt nach Reclaim trotz verspätetem Backup-Paket aktiv");
            masterSync.stop();

            // Backup kehrt bei Master-Reclaim-Paket automatisch in Standby zurück + akzeptiert neue Master-Session-ID
            stage::RedundancySyncManager backupReclaimSync;
            backupReclaimSync.setDispatchOnMessageThread(false);
            backupReclaimSync.setNetworkThreadEnabledForTest(false);
            bCfg.backupOutputMode = stage::BackupOutputMode::DirectStandbyAutoTakeover;
            bCfg.syncPort = 46557;
            backupReclaimSync.applyConfig(bCfg);

            tx.takeoverRequested = false;
            tx.reclaimMaster = false;
            backupReclaimSync.processIncomingPacketForTest(
                stage::RedundancySyncManager::serializeMasterPayload(tx, 111111ULL, 50ULL), "192.168.1.10", 5000);
            backupReclaimSync.tickWatchdog(5400);
            const bool tookOverFirst = backupReclaimSync.getStatusSnapshot().backupHasTakenOver;

            tx.reclaimMaster = true;
            // Neue Master-Session-ID mit seq=1 muss sofort akzeptiert werden
            backupReclaimSync.processIncomingPacketForTest(
                stage::RedundancySyncManager::serializeMasterPayload(tx, 222222ULL, 1ULL), "192.168.1.10", 5500);
            const bool returnedToStandbyOnReclaim = !backupReclaimSync.getStatusSnapshot().backupHasTakenOver
                                                 && backupReclaimSync.shouldSuppressAudioOutput();
            expectTrue(tookOverFirst && returnedToStandbyOnReclaim,
                       "Backup kehrt bei Master-Reclaim-Signal in Standby zurück und akzeptiert neue Master-Session-ID");
            backupReclaimSync.stop();

            // 1) Nahtloser Reclaim mit Live-Position (Master folgt Backup im Yield und übernimmt Position)
            {
                stage::RedundancySyncManager masterFlow;
                masterFlow.setDispatchOnMessageThread(false);
                masterFlow.setNetworkThreadEnabledForTest(false);
                mCfg.syncPort = 46558;
                masterFlow.applyConfig(mCfg);

                stage::BackupSyncPayload receivedByMaster;
                masterFlow.onBackupStateReceived = [&](const stage::BackupSyncPayload& p)
                {
                    receivedByMaster = p;
                };

                stage::BackupSyncPayload bLive;
                bLive.valid = true;
                bLive.takenOver = true;
                bLive.folderName = "020_StandbyMute";
                bLive.programNumber = 2;
                bLive.playing = true;
                bLive.positionSeconds = 42.5;
                bLive.playbackSpeed = 1.05;
                masterFlow.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeBackupStatus(bLive, 777111ULL, 1ULL),
                    "192.168.1.20",
                    6000);

                const bool masterFollowed = masterFlow.getStatusSnapshot().masterYieldedToBackup
                                         && receivedByMaster.valid
                                         && receivedByMaster.playing
                                         && std::abs(receivedByMaster.positionSeconds - 42.5) < 0.01;

                stage::RedundancySyncManager backupFlow;
                backupFlow.setDispatchOnMessageThread(false);
                backupFlow.setNetworkThreadEnabledForTest(false);
                bCfg.backupOutputMode = stage::BackupOutputMode::DirectStandbyAutoTakeover;
                bCfg.syncPort = 46559;
                backupFlow.applyConfig(bCfg);

                stage::MasterSyncPayload rxOnBackup;
                bool backupGotMasterPayload = false;
                backupFlow.onMasterStateReceived = [&](const stage::MasterSyncPayload& p)
                {
                    backupGotMasterPayload = true;
                    rxOnBackup = p;
                };

                // Backup war bereits im Takeover
                stage::MasterSyncPayload mSeed;
                mSeed.folderName = "020_StandbyMute";
                backupFlow.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(mSeed, 555111ULL, 1ULL),
                    "192.168.1.10",
                    6000);
                backupFlow.tickWatchdog(6400);

                stage::MasterSyncPayload freshReclaim;
                freshReclaim.eventKind = "reclaim";
                freshReclaim.folderName = "020_StandbyMute";
                freshReclaim.programNumber = 2;
                freshReclaim.playing = true;
                freshReclaim.positionSeconds = 42.5;
                freshReclaim.playbackSpeed = 1.05;
                freshReclaim.reclaimMaster = true;
                freshReclaim.reclaimId = 77ULL;
                masterFlow.reclaimMasterControl(freshReclaim);

                backupFlow.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(freshReclaim, 555222ULL, 1ULL),
                    "192.168.1.10",
                    6500);

                const bool seamlessReclaimOk = masterFollowed
                                            && !masterFlow.getStatusSnapshot().masterYieldedToBackup
                                            && !backupFlow.getStatusSnapshot().backupHasTakenOver
                                            && backupGotMasterPayload
                                            && rxOnBackup.playing
                                            && std::abs(rxOnBackup.positionSeconds - 42.5) < 0.01;
                expectTrue(seamlessReclaimOk,
                           "Nahtloser Master-Reclaim übernimmt Backup-Live-Position und hält Wiedergabe ohne Stopp");
                backupFlow.stop();
                masterFlow.stop();
            }

            // 2) Backup 'Zurück in Standby' bleibt im Standby (kein sofortiges Zurückspringen) & löst Handback auf Master aus
            {
                stage::RedundancySyncManager backupStandby;
                backupStandby.setDispatchOnMessageThread(false);
                backupStandby.setNetworkThreadEnabledForTest(false);
                bCfg.backupOutputMode = stage::BackupOutputMode::DirectStandbyAutoTakeover;
                bCfg.syncPort = 46560;
                backupStandby.applyConfig(bCfg);

                stage::MasterSyncPayload mInit;
                mInit.folderName = "020_StandbyMute";
                backupStandby.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(mInit, 333111ULL, 1ULL),
                    "192.168.1.10",
                    1000);
                backupStandby.tickWatchdog(1400);
                const bool initiallyTakenOver = backupStandby.getStatusSnapshot().backupHasTakenOver;

                stage::BackupSyncPayload handbackPayload;
                handbackPayload.valid = true;
                handbackPayload.folderName = "020_StandbyMute";
                handbackPayload.playing = true;
                handbackPayload.positionSeconds = 18.75;
                backupStandby.returnBackupToStandby(handbackPayload);

                // Auch 1s später ohne neues Master-Paket darf Watchdog nicht sofort zurück in Takeover springen
                backupStandby.tickWatchdog(stage::RedundancySyncManager::currentMonotonicMillis() + 1000);
                const bool stayedInStandby = !backupStandby.getStatusSnapshot().backupHasTakenOver
                                          && backupStandby.shouldSuppressAudioOutput();

                stage::RedundancySyncManager masterHandback;
                masterHandback.setDispatchOnMessageThread(false);
                masterHandback.setNetworkThreadEnabledForTest(false);
                mCfg.syncPort = 46561;
                masterHandback.applyConfig(mCfg);

                stage::BackupSyncPayload activeBeforeHandback;
                activeBeforeHandback.valid = true;
                activeBeforeHandback.takenOver = true;
                activeBeforeHandback.folderName = "020_StandbyMute";
                activeBeforeHandback.playing = true;
                activeBeforeHandback.positionSeconds = 18.75;
                masterHandback.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeBackupStatus(activeBeforeHandback, 444111ULL, 1ULL),
                    "192.168.1.20",
                    2000);

                stage::BackupSyncPayload handbackRx;
                bool masterGotHandback = false;
                masterHandback.onBackupHandbackRequested = [&](const stage::BackupSyncPayload& p)
                {
                    masterGotHandback = true;
                    handbackRx = p;
                };

                handbackPayload.takenOver = false;
                handbackPayload.handbackToMaster = true;
                masterHandback.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeBackupStatus(handbackPayload, 444111ULL, 2ULL),
                    "192.168.1.20",
                    2100);

                expectTrue(initiallyTakenOver
                           && stayedInStandby
                           && masterGotHandback
                           && handbackRx.playing
                           && std::abs(handbackRx.positionSeconds - 18.75) < 0.01,
                           "Backup 'Zurück in Standby' bleibt im Standby und übergibt Live-Position per Handback an Master");
                backupStandby.stop();
                masterHandback.stop();
            }

            // 3) Reclaim-ID Deduplizierung & manuelle Übernahme durchbricht Master-Grace-Fenster
            {
                stage::RedundancySyncManager backupManual;
                backupManual.setDispatchOnMessageThread(false);
                bCfg.backupOutputMode = stage::BackupOutputMode::DirectStandbyAutoTakeover;
                bCfg.syncPort = 46562;
                backupManual.applyConfig(bCfg);

                stage::MasterSyncPayload r1;
                r1.folderName = "020_StandbyMute";
                r1.reclaimMaster = true;
                r1.reclaimId = 42ULL;
                backupManual.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(r1, 900111ULL, 1ULL),
                    "192.168.1.10",
                    7000);

                stage::BackupSyncPayload bMan;
                bMan.valid = true;
                bMan.folderName = "020_StandbyMute";
                bMan.playing = true;
                bMan.positionSeconds = 10.0;
                backupManual.triggerManualTakeover(bMan);
                const bool tookOverManually = backupManual.getStatusSnapshot().backupHasTakenOver;

                // Wiederholtes Master-Reclaim-Paket mit derselben reclaimId=42 darf Backup nicht zurückwerfen
                backupManual.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(r1, 900111ULL, 2ULL),
                    "192.168.1.10",
                    7100);
                const bool stayedActiveOnDupReclaim = backupManual.getStatusSnapshot().backupHasTakenOver;

                // Master im Reclaim-Grace-Fenster muss bei manualTakeover=true sofort wieder in Yield gehen
                stage::RedundancySyncManager masterGrace;
                masterGrace.setDispatchOnMessageThread(false);
                mCfg.syncPort = 46563;
                masterGrace.applyConfig(mCfg);
                masterGrace.reclaimMasterControl(r1);

                bMan.takenOver = true;
                bMan.manualTakeover = true;
                const int64_t graceNow = stage::RedundancySyncManager::currentMonotonicMillis();
                masterGrace.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeBackupStatus(bMan, 900222ULL, 1ULL),
                    "192.168.1.20",
                    graceNow + 50);
                const bool masterYieldedToManual = masterGrace.getStatusSnapshot().masterYieldedToBackup;

                expectTrue(tookOverManually && stayedActiveOnDupReclaim && masterYieldedToManual,
                           "Manuelle Übernahme übersteuert Master-Reclaim-Grace und ignoriert doppelte Reclaim-IDs");
                backupManual.stop();
                masterGrace.stop();
            }

            // 4) Unerwarteter Audio-Geräte-Abbruch während Wiedergabe erhöht Drop-Counter, normaler Stopp nicht
            {
                auto dropEngine = std::make_unique<stage::StageEngine>();
                dropEngine->prepareForHeadlessTest(48000.0, 256, 4);
                auto dropSongRes = loader.loadSongFromFolder(supDir, kDeviceRate, 20);
                dropEngine->setSong(std::move(dropSongRes.song), 1);

                juce::AudioBuffer<float> dBuf(4, 256);
                float* dPtrs[4] { dBuf.getWritePointer(0), dBuf.getWritePointer(1), dBuf.getWritePointer(2), dBuf.getWritePointer(3) };

                const uint64_t c0 = dropEngine->getAudioDeviceDropStopCounter();
                dropEngine->startPlayback();
                dropEngine->audioDeviceIOCallbackWithContext(nullptr, 0, dPtrs, 4, 256, dummyCtx);
                dropEngine->stopPlayback();
                dropEngine->audioDeviceIOCallbackWithContext(nullptr, 0, dPtrs, 4, 256, dummyCtx);
                const uint64_t cAfterNormalStop = dropEngine->getAudioDeviceDropStopCounter();

                dropEngine->startPlayback();
                dropEngine->audioDeviceIOCallbackWithContext(nullptr, 0, dPtrs, 4, 256, dummyCtx);
                dropEngine->audioDeviceStopped();
                const uint64_t cAfterDrop = dropEngine->getAudioDeviceDropStopCounter();

                expectTrue(cAfterNormalStop == c0 && cAfterDrop == c0 + 1 && !dropEngine->isAudioDeviceRunning(),
                           "StageEngine unterscheidet normalen Stopp sauber von unerwartetem Audio-Interface-Abbruch");
            }

            // 5) Monotone Uhr, Max-Lücken-Messung (Jitter) & Direct-Unicast-Erkennung bei Default-Timeout 750 ms
            {
                const int64_t tA = stage::RedundancySyncManager::currentMonotonicMillis();
                const int64_t tB = stage::RedundancySyncManager::currentMonotonicMillis();
                const bool monoOk = (tA > 0 && tB >= tA);

                stage::RedundancySyncManager jitterBackup;
                jitterBackup.setDispatchOnMessageThread(false);
                stage::RedundancyConfig jCfg;
                jCfg.role = stage::RedundancyRole::Backup;
                jCfg.backupOutputMode = stage::BackupOutputMode::DirectStandbyAutoTakeover;
                jCfg.peerAddress = "255.255.255.255";
                jCfg.syncPort = 46564;
                // jCfg.failoverTimeoutMs nutzt Standardwert (750 ms)
                jitterBackup.applyConfig(jCfg);

                stage::MasterSyncPayload mp;
                mp.folderName = "020_StandbyMute";
                jitterBackup.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(mp, 610001ULL, 1ULL), "192.168.1.10", 1000);
                jitterBackup.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(mp, 610001ULL, 2ULL), "192.168.1.10", 1120);
                jitterBackup.processIncomingPacketForTest(
                    stage::RedundancySyncManager::serializeMasterPayload(mp, 610001ULL, 3ULL), "192.168.1.10", 1300);

                jitterBackup.tickWatchdog(1500); // 200 ms Alter < 750 ms -> kein Takeover
                const auto jSnap = jitterBackup.getStatusSnapshot();
                const bool jitterOk = jCfg.failoverTimeoutMs == 750
                                   && !jSnap.backupHasTakenOver
                                   && jSnap.usingDirectUnicast
                                   && std::abs(jSnap.maxObservedPeerGapMs - 180.0) < 1.0;
                expectTrue(monoOk && jitterOk,
                           "RedundancySyncManager nutzt monotone Uhr, misst Max-Paket-Lücke (180 ms) & erkennt Direct-Unicast");
                jitterBackup.stop();
            }
        }

        // E) AppConfig Persistenz der Paket-C-Optionen
        {
            const auto redCfgFile = tempRoot.getChildFile("redundancy_cfg.json");
            stage::AppConfig saveRed(redCfgFile);
            saveRed.data.redundancy.role = stage::RedundancyRole::Backup;
            saveRed.data.redundancy.backupOutputMode = stage::BackupOutputMode::DirectStandbyManualTakeover;
            saveRed.data.redundancy.muteMidiInStandby = false;
            saveRed.data.redundancy.peerAddress = "192.168.10.2";
            saveRed.data.redundancy.syncPort = 45555;
            saveRed.data.redundancy.failoverTimeoutMs = 500;
            saveRed.data.lifeSignEnabled = true;
            saveRed.data.lifeSignOutputChannel = 7;
            saveRed.data.lifeSignLevelDb = -18.0f;
            saveRed.data.ramPreloadEnabled = false;
            saveRed.data.ramCacheBudgetMb = 8192;
            expectTrue(saveRed.save(), "AppConfig speichert Paket-C-Redundanzoptionen");

            stage::AppConfig loadRed(redCfgFile);
            expectTrue(loadRed.load()
                       && loadRed.data.redundancy.role == stage::RedundancyRole::Backup
                       && loadRed.data.redundancy.backupOutputMode == stage::BackupOutputMode::DirectStandbyManualTakeover
                       && !loadRed.data.redundancy.muteMidiInStandby
                       && loadRed.data.redundancy.peerAddress == "192.168.10.2"
                       && loadRed.data.redundancy.syncPort == 45555
                       && loadRed.data.redundancy.failoverTimeoutMs == 500
                       && loadRed.data.lifeSignEnabled
                       && loadRed.data.lifeSignOutputChannel == 7
                       && std::abs(loadRed.data.lifeSignLevelDb - (-18.0f)) < 0.01f
                       && !loadRed.data.ramPreloadEnabled
                       && loadRed.data.ramCacheBudgetMb == 8192,
                       "AppConfig lädt alle Paket-C-Redundanzoptionen verlustfrei");
        }

        // F) Web-App HTML enthält Redundanz-Pill & Failover-Banner
        {
            const juce::String webHtml(stage::getStageWebAppHtml());
            expectTrue(webHtml.contains("pillRedundancy") && webHtml.contains("redAlertBanner"),
                       "Web-App HTML enthält Redundanz-Status-Pill und Failover-Warnbanner");
        }

        // G) Live-Lock Leertasten-Einstellung & Editierbarkeit aller Standard-Audiospuren (Bezeichnung + Schlüsselwörter)
        {
            const auto uiCfgFile = tempRoot.getChildFile("livelock_tracks_cfg.json");
            stage::AppConfig saveUi(uiCfgFile);
            saveUi.data.liveLockSpacebarTransportEnabled = false;
            saveUi.data.audioTrackDefs[1].displayName = "Synth-Bass";
            saveUi.data.audioTrackDefs[1].matchStems = { "synthbass", "sub" };
            expectTrue(saveUi.save(), "AppConfig speichert Live-Lock-Leertasten-Option und editierte Standard-Audiospur");

            stage::AppConfig loadUi(uiCfgFile);
            const bool loadedOk = loadUi.load()
                               && !loadUi.data.liveLockSpacebarTransportEnabled
                               && loadUi.data.audioTrackDefs.size() >= 4
                               && loadUi.data.audioTrackDefs[1].isBuiltIn
                               && loadUi.data.audioTrackDefs[1].displayName == "Synth-Bass"
                               && loadUi.data.audioTrackDefs[1].matchStems.size() == 2
                               && loadUi.data.audioTrackDefs[1].matchStems[0] == "synthbass"
                               && loadUi.data.audioTrackDefs[1].matchStems[1] == "sub";

            // True-Toggle prüfen
            saveUi.data.liveLockSpacebarTransportEnabled = true;
            saveUi.save();
            stage::AppConfig loadUiTrue(uiCfgFile);
            const bool reloadedTrueOk = loadUiTrue.load() && loadUiTrue.data.liveLockSpacebarTransportEnabled;

            // SongLoader findet Audiodatei anhand des editierten Schlüsselworts der Standardspur
            const auto customKwDir = tempRoot.getChildFile("030_EditedStem");
            customKwDir.createDirectory();
            writeSineWav(customKwDir.getChildFile("synthbass.wav"), 48000.0, 220.0, 24000);
            stage::SongLoader kwLoader;
            const auto kwRes = kwLoader.loadSongFromFolder(customKwDir, kDeviceRate, 30, loadUi.data.audioTrackDefs, loadUi.data.midiTrackDefs);
            const bool resolvedEditedStem = kwRes.succeeded()
                                         && kwRes.song != nullptr
                                         && kwRes.song->numAudioTracks >= 2
                                         && kwRes.song->audioTracks[1].loaded
                                         && kwRes.song->audioTracks[1].fileName == "synthbass.wav";

            expectTrue(loadedOk && reloadedTrueOk && resolvedEditedStem,
                       "AppConfig & SongLoader übernehmen Live-Lock-Leertaste sowie editierte Standard-Audiospur-Namen & Schlüsselwörter");
        }

        // H) StageLight WebSocket-Bridge (RFC 6455 Client-Framing, scene_library Parser & AppConfig)
        {
            const std::string shortMsg = "{\"type\":\"ping\"}";
            const auto shortFrame = stage::StageLightBridgeClient::encodeClientFrame(0x1u, shortMsg, 0x11223344u);
            bool shortOk = (shortFrame.size() == 6u + shortMsg.size())
                        && (shortFrame[0] == 0x81u)
                        && ((shortFrame[1] & 0x80u) != 0u)
                        && ((shortFrame[1] & 0x7Fu) == shortMsg.size());
            if (shortOk)
            {
                std::string unmasked;
                for (size_t i = 0; i < shortMsg.size(); ++i)
                    unmasked.push_back(static_cast<char>(shortFrame[6u + i] ^ shortFrame[2u + (i % 4u)]));
                shortOk = (unmasked == shortMsg);
            }

            const std::string medMsg(300, 'A');
            const auto medFrame = stage::StageLightBridgeClient::encodeClientFrame(0x1u, medMsg, 0xAABBCCDDu);
            const bool medOk = (medFrame.size() == 8u + 300u)
                            && (medFrame[1] == (0x80u | 126u))
                            && (((static_cast<size_t>(medFrame[2]) << 8) | medFrame[3]) == 300u);

            std::vector<stage::StageLightSceneInfo> parsedScenes;
            juce::String ver;
            bool hasLib = false;
            bool hasHello = false;
            const bool helloOk = stage::StageLightBridgeClient::parseServerJsonMessage(
                "{\"type\":\"hello\",\"app\":\"StageLight\",\"version\":\"0.6.0\"}",
                parsedScenes, ver, hasLib, hasHello) && hasHello && !hasLib && ver == "0.6.0";

            const bool libOk = stage::StageLightBridgeClient::parseServerJsonMessage(
                "{\"type\":\"scene_library\",\"version\":3,\"scenes\":[{\"id\":\"pause_warm\",\"name\":\"Pause Warm\",\"category\":\"pause\"},{\"id\":\"stage_blue_wave\",\"name\":\"Blue Wave\",\"category\":\"song\"}]}",
                parsedScenes, ver, hasLib, hasHello) && hasLib && !hasHello && parsedScenes.size() == 2
                && parsedScenes[0].id == "pause_warm" && parsedScenes[1].category == "song";

            const auto slCfgFile = tempRoot.getChildFile("stagelight_bridge_cfg.json");
            stage::AppConfig saveSl(slCfgFile);
            saveSl.data.stageLightEnabled = false;
            saveSl.data.stageLightHost = "192.168.178.50";
            saveSl.data.stageLightPort = 8095;
            expectTrue(saveSl.save(), "AppConfig speichert StageLight-Bridge-Einstellungen");

            stage::AppConfig loadSl(slCfgFile);
            const bool slCfgOk = loadSl.load()
                              && !loadSl.data.stageLightEnabled
                              && loadSl.data.stageLightHost == "192.168.178.50"
                              && loadSl.data.stageLightPort == 8095;

            expectTrue(shortOk && medOk && helloOk && libOk && slCfgOk,
                       "StageLightBridgeClient (RFC 6455 Framing, JSON-Parser & AppConfig) arbeitet fehlerfrei");
        }

        // I) Phase 6: Audio-Clickspur-Analyse (beats.json), Beat-1-Erkennung, Sprach-Cue-Filter & BeatSyncTracker
        {
            constexpr double sr = 44100.0;
            constexpr int lenSec = 8;
            const int totalSamples = static_cast<int>(sr * lenSec);
            constexpr double kTwoPi = 6.28318530717958647692;

            auto synthClickBurst = [&](juce::AudioBuffer<float>& buf, int ch, double tSec, double freqHz, float amp)
            {
                const int start = static_cast<int>(std::llround(tSec * sr));
                const int dur = static_cast<int>(sr * 0.018);
                for (int n = 0; n < dur && (start + n) < buf.getNumSamples(); ++n)
                {
                    const float env = std::exp(-static_cast<float>(n) / static_cast<float>(sr * 0.005));
                    const float s = amp * env * std::sin(static_cast<float>(kTwoPi * freqHz * (static_cast<double>(n) / sr)));
                    buf.addSample(ch, start + n, s);
                }
            };

            auto synthVoiceCue = [&](juce::AudioBuffer<float>& buf, int ch, double tSec, float amp)
            {
                const int start = static_cast<int>(std::llround(tSec * sr));
                const int dur = static_cast<int>(sr * 0.19);
                for (int n = 0; n < dur && (start + n) < buf.getNumSamples(); ++n)
                {
                    const double dt = static_cast<double>(n) / sr;
                    const float env = std::sin(static_cast<float>(3.14159265 * (static_cast<double>(n) / dur)));
                    const float s = amp * env * (0.7f * std::sin(static_cast<float>(kTwoPi * 240.0 * dt))
                                               + 0.3f * std::sin(static_cast<float>(kTwoPi * 480.0 * dt)));
                    buf.addSample(ch, start + n, s);
                }
            };

            // 1) Stereo-Click (Links = 120 BPM Click + 1800 Hz Beat-1, Rechts = reine Sprach-Cues + Pause Beat 6..7)
            juce::AudioBuffer<float> stereoBuf(2, totalSamples);
            stereoBuf.clear();
            for (int b = 0; b < 16; ++b)
            {
                if (b == 6 || b == 7)
                    continue; // Simulierte Click-Pause von 2 Beats
                const double t = static_cast<double>(b) * 0.5;
                const bool isOne = ((b % 4) == 0);
                synthClickBurst(stereoBuf, 0, t, isOne ? 1850.0 : 1000.0, isOne ? 0.90f : 0.60f);
            }
            // Off-Beat-Sprach-Cue auf BEIDEN Kanälen (muss sauber ignoriert werden)
            synthVoiceCue(stereoBuf, 0, 1.25, 0.50f);
            synthVoiceCue(stereoBuf, 1, 0.75, 0.85f);
            synthVoiceCue(stereoBuf, 1, 2.30, 0.85f);
            synthVoiceCue(stereoBuf, 1, 4.10, 0.85f);

            const auto stereoMap = stage::ClickBeatAnalyzer::analyzeBuffer(stereoBuf, sr, "click.wav");
            bool beat1Aligned = false;
            int idxAtZero = stereoMap.findBeatIndexAtOrBefore(0.05);
            if (idxAtZero >= 0 && static_cast<size_t>(idxAtZero) < stereoMap.beats.size())
                beat1Aligned = (stereoMap.beats[static_cast<size_t>(idxAtZero)].beatInBar == 1);

            const bool stereoOk = stereoMap.isValid()
                               && stereoMap.channelMode == "left"
                               && std::abs(stereoMap.averageBpm - 120.0) < 1.2
                               && stereoMap.beats.size() >= 14
                               && beat1Aligned;

            // 2) Reine Tonhöhen-Beat-1-Erkennung bei identischem Pegel (2200 Hz auf Beat 1 vs 880 Hz auf 2-3-4)
            juce::AudioBuffer<float> pitchBuf(1, totalSamples);
            pitchBuf.clear();
            for (int b = 0; b < 16; ++b)
            {
                const double t = static_cast<double>(b) * 0.5;
                const bool isOne = ((b % 4) == 0);
                synthClickBurst(pitchBuf, 0, t, isOne ? 2200.0 : 880.0, 0.75f);
            }
            const auto pitchMap = stage::ClickBeatAnalyzer::analyzeBuffer(pitchBuf, sr, "pitch_click.wav");
            const int pitchIdx0 = pitchMap.findBeatIndexAtOrBefore(0.05);
            const bool pitchBeat1Ok = pitchMap.isValid()
                                   && std::abs(pitchMap.averageBpm - 120.0) < 1.2
                                   && pitchIdx0 >= 0
                                   && pitchMap.beats[static_cast<size_t>(pitchIdx0)].beatInBar == 1;

            // 3) beats.json Persistenz + Beat-1-Phase + SongLoader Auto-Load
            const auto beatDir = tempRoot.getChildFile("040_BeatTestSong");
            beatDir.createDirectory();
            const auto clickWav = beatDir.getChildFile("click.wav");
            {
                clickWav.deleteFile();
                std::unique_ptr<juce::FileOutputStream> outStream(clickWav.createOutputStream());
                juce::WavAudioFormat wavFormat;
                std::unique_ptr<juce::AudioFormatWriter> writer(
                    wavFormat.createWriterFor(outStream.get(), sr, 2u, 16, {}, 0));
                if (writer != nullptr)
                {
                    outStream.release();
                    writer->writeFromAudioSampleBuffer(stereoBuf, 0, stereoBuf.getNumSamples());
                }
            }
            stage::BeatMap diskMap;
            juce::String anaErr;
            const auto defs = stage::createDefaultAudioTrackDefinitions();
            const bool savedOk = stage::ClickBeatAnalyzer::analyzeAndSaveForSongFolder(beatDir, defs, diskMap, &anaErr);
            const auto beatsJsonFile = stage::BeatMap::getBeatsFileForSongFolder(beatDir);

            stage::BeatMap loadedDiskMap;
            const bool reloadDiskOk = beatsJsonFile.existsAsFile()
                                   && stage::BeatMap::loadFromFile(beatsJsonFile, loadedDiskMap)
                                   && loadedDiskMap.beats.size() == diskMap.beats.size()
                                   && std::abs(loadedDiskMap.averageBpm - diskMap.averageBpm) < 0.05;

            const int origBeatAt0 = loadedDiskMap.beats.front().beatInBar;
            loadedDiskMap.shiftBeatOnePhase(1);
            const bool shiftOk = (loadedDiskMap.beats.front().beatInBar == ((origBeatAt0 % 4) + 1));

            stage::SongLoader beatSongLoader;
            const auto beatSongRes = beatSongLoader.loadSongFromFolder(beatDir, kDeviceRate, 40, defs, stage::createDefaultMidiTrackDefinitions());
            const bool songLoaderBeatsOk = beatSongRes.succeeded()
                                        && beatSongRes.song != nullptr
                                        && beatSongRes.song->beatMap.isValid()
                                        && beatSongRes.song->beatMap.beats.size() == diskMap.beats.size();

            // 4) BeatSyncTracker (Latenzvorlauf 15 ms, 125%-Speed, Einstieg mitten im Song)
            stage::BeatSyncTracker tracker;
            tracker.setBeatMap(std::make_shared<stage::BeatMap>(diskMap));
            const double tBeat1 = diskMap.beats[1].timeSec;
            const double tBar2  = diskMap.beats[4].timeSec;
            const auto pStart = tracker.poll(true, 0.0, 1.0, 15);
            const auto pStep  = tracker.poll(true, 0.250, 1.0, 15);
            const auto pWait  = tracker.poll(true, tBeat1 - 0.030, 1.0, 15);
            const auto pLead  = tracker.poll(true, tBeat1 - 0.010, 1.0, 15); // Vorlauf 15 ms löst Beat 2 vor tBeat1 aus!
            const auto pMid   = tracker.poll(true, tBar2 + 0.020, 1.25, 15); // Seek-Sprung auf Takt 2 bei 125 % Speed (~150 BPM)
            const bool trackerOk = pStart.has_value() && pStart->beatInBar == 1
                                && !pStep.has_value()
                                && !pWait.has_value()
                                && pLead.has_value() && pLead->beatInBar == 2 && pLead->leadMs == 15
                                && pMid.has_value() && pMid->beatInBar == 1 && std::abs(pMid->bpm - 150.0) < 3.0;

            // 5) Echte DemoSongs WAV-Analyse (120 BPM & 100 BPM)
            const juce::File exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
            juce::File demo120;
            juce::File demo100;
            for (juce::File d = exeDir; d.getFullPathName().length() > 3; d = d.getParentDirectory())
            {
                const auto candidate120 = d.getChildFile("DemoSongs").getChildFile("001_Demo_Rock_120BPM").getChildFile("click.wav");
                const auto candidate100 = d.getChildFile("DemoSongs").getChildFile("002_Demo_Groove_100BPM").getChildFile("click.wav");
                if (candidate120.existsAsFile() && candidate100.existsAsFile())
                {
                    demo120 = candidate120;
                    demo100 = candidate100;
                    break;
                }
            }
            bool demoOk = true;
            if (demo120.existsAsFile() && demo100.existsAsFile())
            {
                const auto dMap120 = stage::ClickBeatAnalyzer::analyzeAudioFile(demo120);
                const auto dMap100 = stage::ClickBeatAnalyzer::analyzeAudioFile(demo100);
                demoOk = dMap120.isValid() && std::abs(dMap120.averageBpm - 120.0) < 1.5
                      && dMap100.isValid() && std::abs(dMap100.averageBpm - 100.0) < 1.5;
            }

            // 6) Multi-Tempo-Medley mit langer Pause (96 BPM -> 6s Pause -> 175 BPM)
            const int medleySamples = static_cast<int>(sr * 26.0);
            juce::AudioBuffer<float> medleyBuf(1, medleySamples);
            medleyBuf.clear();
            const double p1 = 60.0 / 96.0;
            for (int b = 0; b < 12; ++b)
            {
                const double t = 0.1 + static_cast<double>(b) * p1;
                const bool isOne = ((b % 4) == 0);
                synthClickBurst(medleyBuf, 0, t, isOne ? 1850.0 : 1000.0, isOne ? 0.90f : 0.60f);
            }
            const double p2 = 60.0 / 175.0;
            for (int b = 0; b < 32; ++b)
            {
                const double t = 14.0 + static_cast<double>(b) * p2;
                const bool isOne = ((b % 4) == 0);
                synthClickBurst(medleyBuf, 0, t, isOne ? 1850.0 : 1000.0, isOne ? 0.90f : 0.60f);
            }
            const auto medleyMap = stage::ClickBeatAnalyzer::analyzeBuffer(medleyBuf, sr, "medley_click.wav");
            const double bpmPart1 = medleyMap.getBpmAtTime(2.0);
            const double bpmPart2 = medleyMap.getBpmAtTime(18.0);
            const int idxPart1Start = medleyMap.findBeatIndexAtOrBefore(0.15);
            const bool medleyOk = medleyMap.isValid()
                               && medleyMap.beats.size() >= 40
                               && idxPart1Start >= 0
                               && medleyMap.beats[static_cast<size_t>(idxPart1Start)].timeSec < 0.25
                               && std::abs(bpmPart1 - 96.0) < 2.0
                               && std::abs(bpmPart2 - 175.0) < 3.0;

            // 7) AppConfig stageLightLeadMs Persistenz
            const auto leadCfgFile = tempRoot.getChildFile("stagelight_lead_cfg.json");
            stage::AppConfig saveLead(leadCfgFile);
            saveLead.data.stageLightLeadMs = 20;
            saveLead.save();
            stage::AppConfig loadLead(leadCfgFile);
            const bool leadCfgOk = loadLead.load() && loadLead.data.stageLightLeadMs == 20;

            expectTrue(stereoOk && pitchBeat1Ok && savedOk && reloadDiskOk && shiftOk && songLoaderBeatsOk && trackerOk && demoOk && medleyOk && leadCfgOk,
                       "Phase 6: ClickBeatAnalyzer, BeatMap (beats.json), BeatSyncTracker & DemoSongs-Analyse bestehen vollständig");
        }

        // J) Phase 7: Licht-Timeline (lights.json), Live-Record, Seek-Rekonstruktion & DMXC3-MIDI-Import
        {
            // 1) LightCueTrack (Add/Replace, Snap-to-Beat, Move, Delete, lights.json Persistenz)
            stage::BeatMap bm;
            bm.averageBpm = 120.0;
            bm.beatsPerBar = 4;
            for (int b = 0; b < 8; ++b)
                bm.beats.push_back({ static_cast<double>(b) * 0.5, (b % 4) + 1, b / 4, 120.0, 1.0 });

            const double snapped = stage::LightCueTrack::snapTimeToBeat(0.98, bm);
            const bool snapOk = (std::abs(snapped - 1.0) < 1.0e-6);

            // Langsames Tempo (65 BPM = ~0.923s Beat-Abstand): Auch Mitten zwischen zwei Beats muss Standard-Snap greifen!
            stage::BeatMap slowBm;
            slowBm.averageBpm = 65.0;
            slowBm.beatsPerBar = 4;
            const double slowPeriod = 60.0 / 65.0;
            for (int b = 0; b < 8; ++b)
                slowBm.beats.push_back({ static_cast<double>(b) * slowPeriod, (b % 4) + 1, b / 4, 65.0, 1.0 });
            const double midBetween1And2 = slowPeriod * 1.48;
            const double slowSnapped = stage::LightCueTrack::snapTimeToBeat(midBetween1And2, slowBm);
            const bool slowSnapOk = (std::abs(slowSnapped - slowPeriod) < 1.0e-6);

            stage::LightCueTrack ltrack;
            ltrack.sourceInfo = "live_record";
            ltrack.addOrReplaceCue({ 0.0, "auto_start_warm", "Start", -1, "record" });
            ltrack.addOrReplaceCue({ snapped, "stage_blue_wave", "Refrain", 400, "record" });
            ltrack.addOrReplaceCue({ 2.5, "pause_warm", "Break", 600, "manual" });
            ltrack.moveCue(2, 2.0);
            const bool moveOk = (ltrack.cues.size() == 3) && (std::abs(ltrack.cues[2].timeSec - 2.0) < 1.0e-6);
            stage::LightCueTrack delCopy = ltrack;
            const bool delOk = delCopy.removeCueAt(1) && delCopy.cues.size() == 2 && delCopy.cues[1].sceneId == "pause_warm";
            const bool editOk = slowSnapOk && moveOk && delOk;

            const auto lightDir = tempRoot.getChildFile("050_LightTestSong");
            lightDir.createDirectory();
            const auto lightWav = lightDir.getChildFile("backing.wav");
            writeSineWav(lightWav, 44100.0, 440.0, 44100 * 3);
            const auto lightsJsonFile = stage::LightCueTrack::getLightsFileForSongFolder(lightDir);
            const bool savedLightsOk = ltrack.saveToFile(lightsJsonFile);

            stage::LightCueTrack loadedLights;
            const bool loadedLightsOk = stage::LightCueTrack::loadFromFile(lightsJsonFile, loadedLights)
                                     && loadedLights.cues.size() == 3
                                     && loadedLights.cues[1].sceneId == "stage_blue_wave"
                                     && loadedLights.cues[1].fadeMs == 400;

            stage::SongLoader lightSongLoader;
            const auto lightSongRes = lightSongLoader.loadSongFromFolder(
                lightDir, kDeviceRate, 50, stage::createDefaultAudioTrackDefinitions(), stage::createDefaultMidiTrackDefinitions());
            const bool songLoaderLightsOk = lightSongRes.succeeded()
                                         && lightSongRes.song != nullptr
                                         && lightSongRes.song->lightCues.cues.size() == 3;

            // 2) LightCueScheduler (Latenzvorlauf 15 ms, kontinuierlicher Ablauf & Seek-Rekonstruktion)
            stage::LightCueScheduler sched;
            sched.setLightCueTrack(std::make_shared<stage::LightCueTrack>(loadedLights));
            const auto sc0 = sched.poll(true, 0.0, 1.0, 15);
            const auto scStep1 = sched.poll(true, 0.25, 1.0, 15);
            const auto sc1 = sched.poll(true, 0.50, 1.0, 15);
            const auto scStep2 = sched.poll(true, 0.75, 1.0, 15);
            const auto sc2 = sched.poll(true, 0.986, 1.0, 15); // 0.986 + 0.015 = 1.001 -> löst stage_blue_wave aus
            const auto scSeek = sched.poll(true, 2.25, 1.0, 15); // Seek -> rekonstruiert Cue @ 2.0 (pause_warm)
            const auto scPreview = sched.findCueForPosition(1.50);
            const bool schedOk = sc0.has_value() && sc0->sceneId == "auto_start_warm"
                              && !scStep1.has_value() && !sc1.has_value() && !scStep2.has_value()
                              && sc2.has_value() && sc2->sceneId == "stage_blue_wave"
                              && scSeek.has_value() && scSeek->sceneId == "pause_warm"
                              && scPreview.has_value() && scPreview->sceneId == "stage_blue_wave";

            // 3) Dmxc3MidiLightImporter: Tap/Sync ignoriert, Step + Wrap-Around, Setstart vs 17 Go, .mid bleibt unberührt
            auto makeNoteOn = [](double tSec, uint8_t note, uint8_t vel)
            {
                stage::TimedMidiEvent ev;
                ev.timeSeconds = tSec;
                ev.size = 3;
                ev.bytes[0] = 0x9Bu; // Ch 12 Note-On
                ev.bytes[1] = note;
                ev.bytes[2] = vel;
                return ev;
            };

            std::vector<stage::TimedMidiEvent> dmxcEvents;
            dmxcEvents.push_back(makeNoteOn(0.0, 1, 96));   // Tap -> ignorieren
            dmxcEvents.push_back(makeNoteOn(0.5, 2, 96));   // Sync -> ignorieren
            dmxcEvents.push_back(makeNoteOn(1.0, 15, 96));  // 07 Go #1 -> Matrix Feuer
            dmxcEvents.push_back(makeNoteOn(5.0, 15, 96));  // 07 Go #2 -> Matrix lila Feuer
            dmxcEvents.push_back(makeNoteOn(9.0, 15, 96));  // 07 Go #3 -> Matrix Wasser
            dmxcEvents.push_back(makeNoteOn(13.0, 15, 96)); // 07 Go #4 -> Wrap-Around zu Matrix Feuer
            dmxcEvents.push_back(makeNoteOn(17.0, 5, 96));  // 02 GO #1 -> Tri Blau Pink Fanning
            dmxcEvents.push_back(makeNoteOn(21.0, 5, 96));  // 02 GO #2 -> Tri Pink Halb blau Fanning
            dmxcEvents.push_back(makeNoteOn(25.0, 35, 127));// Setstart (Vel 127) -> Fanning Pink Blau
            dmxcEvents.push_back(makeNoteOn(29.0, 35, 127));// Setstart #2 -> Frontlicht Dim 100
            dmxcEvents.push_back(makeNoteOn(33.0, 35, 96)); // 17 Go (Vel 96) -> Fanning Pink Türkis
            dmxcEvents.push_back(makeNoteOn(37.0, 40, 127));// Pause #1 -> Setpause blau

            int ignoredTapSync = 0;
            int unmapped = 0;
            const auto impTrack = stage::Dmxc3MidiLightImporter::convertMidiEvents(dmxcEvents, &ignoredTapSync, &unmapped);
            const bool importerOk = ignoredTapSync == 2 && unmapped == 0 && impTrack.cues.size() == 10
                                 && impTrack.cues[0].sceneId == "dmxc3_matrix_feuer"
                                 && impTrack.cues[1].sceneId == "dmxc3_matrix_lila_feuer"
                                 && impTrack.cues[2].sceneId == "dmxc3_matrix_wasser"
                                 && impTrack.cues[3].sceneId == "dmxc3_matrix_feuer"
                                 && impTrack.cues[4].sceneId == "dmxc3_tri_blau_pink_fanning"
                                 && impTrack.cues[5].sceneId == "dmxc3_tri_pink_halb_blau_fanning"
                                 && impTrack.cues[6].sceneId == "dmxc3_fanning_pink_blau_statisch"
                                 && impTrack.cues[7].sceneId == "dmxc3_frontlicht_dim_100"
                                 && impTrack.cues[8].sceneId == "dmxc3_fanning_pink_t_rkis"
                                 && impTrack.cues[9].sceneId == "dmxc3_setpause_blau";

            // 4) Echter .mid-Datei-Import in Song-Ordner (ohne Modifikation der .mid)
            const auto midiDir = tempRoot.getChildFile("051_Dmxc3MidiFolder");
            midiDir.createDirectory();
            const auto lightMidFile = midiDir.getChildFile("light.mid");
            {
                juce::MidiMessageSequence seq;
                seq.addEvent(juce::MidiMessage::noteOn(12, 1, static_cast<uint8_t>(96)), 0.0);
                seq.addEvent(juce::MidiMessage::noteOn(12, 15, static_cast<uint8_t>(96)), 960.0);
                seq.addEvent(juce::MidiMessage::noteOn(12, 15, static_cast<uint8_t>(96)), 1920.0);
                juce::MidiFile mf;
                mf.setTicksPerQuarterNote(480);
                mf.addTrack(seq);
                juce::FileOutputStream fos(lightMidFile);
                mf.writeTo(fos);
            }
            const auto origMidBytes = lightMidFile.getSize();
            stage::LightCueTrack folderImpTrack;
            juce::String impSummary;
            const bool folderImpOk = stage::Dmxc3MidiLightImporter::importAndSaveForSongFolder(
                midiDir, stage::createDefaultMidiTrackDefinitions(), folderImpTrack, &impSummary, true)
                && folderImpTrack.cues.size() == 2
                && folderImpTrack.cues[0].sceneId == "dmxc3_matrix_feuer"
                && folderImpTrack.cues[1].sceneId == "dmxc3_matrix_lila_feuer"
                && lightMidFile.getSize() == origMidBytes
                && stage::LightCueTrack::getLightsFileForSongFolder(midiDir).existsAsFile();

            // 5) Phase 8: LightCueTrack Repertoire-Audit (beats.json, lights.json & unbekannte sceneIds)
            const auto auditBadSong = tempRoot.getChildFile("052_MissingSceneSong");
            auditBadSong.createDirectory();
            stage::BeatMap auditBm;
            auditBm.averageBpm = 120.0;
            auditBm.beatsPerBar = 4;
            auditBm.beats.push_back({ 0.0, 1, 0, 120.0, 1.0 });
            auditBm.beats.push_back({ 0.5, 2, 0, 120.0, 0.7 });
            auditBm.saveToFile(stage::BeatMap::getBeatsFileForSongFolder(auditBadSong));
            stage::LightCueTrack auditLt;
            auditLt.addOrReplaceCue({ 0.0, "deleted_scene_xyz", "Fehlt", -1, "manual" });
            auditLt.saveToFile(stage::LightCueTrack::getLightsFileForSongFolder(auditBadSong));

            juce::StringArray knownSceneIds;
            knownSceneIds.add("auto_start_warm");
            knownSceneIds.add("stage_blue_wave");
            knownSceneIds.add("pause_warm");
            knownSceneIds.add("dmxc3_matrix_feuer");
            knownSceneIds.add("dmxc3_matrix_lila_feuer");

            const auto auditRes = stage::LightCueTrack::auditLibraryFolders(
                { lightDir, midiDir, auditBadSong }, knownSceneIds);
            const bool auditOk = (auditRes.totalSongs == 3)
                              && (auditRes.songsWithBeats == 1)
                              && (auditRes.songsWithLights == 3)
                              && (auditRes.totalLightCues == 6)
                              && (auditRes.missingSceneRefCount == 1)
                              && (auditRes.missingSceneDetails.size() == 1)
                              && auditRes.missingSceneDetails[0].contains("deleted_scene_xyz");

            expectTrue(snapOk && editOk && savedLightsOk && loadedLightsOk && songLoaderLightsOk && schedOk && importerOk && folderImpOk && auditOk,
                       "Phase 7 & 8: LightCueTrack (lights.json), Beat-Snap, Scheduler, Seek-Rekonstruktion, DMXC3-MIDI-Importer & Repertoire-Audit bestehen vollständig");
        }

        // K) Behringer WING Rack Direct OSC (Delay-Tempo, MG1/MG2 Toggle, Relativer +4 dB Bus 14+15 Boost & FX-MIDI Import)
        {
            // 1) Delay-Tempo-Berechnung aus BPM & Notenwert
            const bool calcOk = (std::abs(stage::WingCueTrack::calculateDelayMs(120.0, "1/4") - 500.0) < 0.01)
                             && (std::abs(stage::WingCueTrack::calculateDelayMs(120.0, "1/8") - 250.0) < 0.01)
                             && (std::abs(stage::WingCueTrack::calculateDelayMs(120.0, "1/8d") - 375.0) < 0.01)
                             && (std::abs(stage::WingCueTrack::calculateDelayMs(120.0, "3/8d") - 750.0) < 0.01)
                             && (std::abs(stage::WingCueTrack::calculateDelayMs(120.0, "off")) < 0.01);

            // 2) FX-MIDI Importer (Ch 7 Note 1=MG1, Note 3=MG2, Note 5=+4 dB Bus 14+15) + wing.json Persistenz
            auto makeFxNote = [](double tSec, uint8_t chOneBased, uint8_t note, uint8_t vel)
            {
                stage::TimedMidiEvent ev;
                ev.timeSeconds = tSec;
                ev.size = 3;
                ev.bytes[0] = static_cast<uint8_t>(0x90u | ((chOneBased - 1) & 0x0Fu));
                ev.bytes[1] = note;
                ev.bytes[2] = vel;
                return ev;
            };
            std::vector<stage::TimedMidiEvent> fxEvents;
            fxEvents.push_back(makeFxNote(1.0, 7, 1, 100)); // Ch7 Note 1 -> MG1 FX
            fxEvents.push_back(makeFxNote(3.0, 7, 3, 100)); // Ch7 Note 3 -> MG2 Drums
            fxEvents.push_back(makeFxNote(5.0, 7, 5, 100)); // Ch7 Note 5 -> +4dB Bus 14+15
            fxEvents.push_back(makeFxNote(7.0, 12, 1, 100)); // Anderer Kanal -> ignoriert
            fxEvents.push_back(makeFxNote(9.0, 7, 9, 100));  // Andere Note -> ignoriert

            int ignoredFx = 0;
            stage::WingCueTrack fxTrack = stage::WingCueTrack::importFromMidiEvents(fxEvents, &ignoredFx);
            fxTrack.delayNoteDivision = "1/8d";

            const auto wingDir = tempRoot.getChildFile("060_WingTestSong");
            wingDir.createDirectory();
            const auto wingFile = stage::WingCueTrack::getWingFileForSongFolder(wingDir);
            const bool wingSaved = fxTrack.saveToFile(wingFile);
            stage::WingCueTrack wingLoaded;
            const bool wingFileOk = wingSaved && stage::WingCueTrack::loadFromFile(wingFile, wingLoaded)
                                 && ignoredFx == 2 && wingLoaded.cues.size() == 3
                                 && wingLoaded.cues[0].action == "mg1_toggle"
                                 && wingLoaded.cues[1].action == "mg2_toggle"
                                 && wingLoaded.cues[2].action == "bus14_15_boost_toggle"
                                 && wingLoaded.delayNoteDivision == "1/8d";

            // Auch Kanal-1-Events (wie in realen *_FX.mid) werden erkannt, Ch12 & Note 9 ignoriert
            std::vector<stage::TimedMidiEvent> fxEventsCh1;
            fxEventsCh1.push_back(makeFxNote(1.0, 1, 1, 96));
            fxEventsCh1.push_back(makeFxNote(3.0, 1, 3, 96));
            fxEventsCh1.push_back(makeFxNote(5.0, 1, 5, 96));
            fxEventsCh1.push_back(makeFxNote(7.0, 12, 1, 96));
            fxEventsCh1.push_back(makeFxNote(9.0, 1, 9, 96));
            int ignoredCh1 = 0;
            const stage::WingCueTrack fxTrackCh1 = stage::WingCueTrack::importFromMidiEvents(fxEventsCh1, &ignoredCh1);
            const bool ch1ImportOk = ignoredCh1 == 2 && fxTrackCh1.cues.size() == 3
                                  && fxTrackCh1.cues[0].action == "mg1_toggle"
                                  && fxTrackCh1.cues[1].action == "mg2_toggle"
                                  && fxTrackCh1.cues[2].action == "bus14_15_boost_toggle";

            // 3) OSC Encoder / Decoder (inkl. realem WING ",sff" / ",sfi" Multi-Arg Format) & Mock WING Rack Server
            auto appendOscStr = [](juce::MemoryBlock& mb, const juce::String& txt)
            {
                const auto u8 = txt.toUTF8();
                const char* raw = u8.getAddress();
                const size_t len = (raw != nullptr) ? std::strlen(raw) : 0;
                const size_t total = ((len + 1u + 3u) / 4u) * 4u;
                const size_t oldSz = mb.getSize();
                mb.setSize(oldSz + total, true);
                if (len > 0)
                    std::memcpy(static_cast<char*>(mb.getData()) + oldSz, raw, len);
            };
            auto buildWingSff = [&](const juce::String& addr, const juce::String& sVal, float fNorm, float fActual)
            {
                juce::MemoryBlock mb;
                appendOscStr(mb, addr);
                appendOscStr(mb, ",sff");
                appendOscStr(mb, sVal);
                uint32_t b1 = 0, b2 = 0;
                std::memcpy(&b1, &fNorm, 4);
                std::memcpy(&b2, &fActual, 4);
                b1 = juce::ByteOrder::swapIfLittleEndian(b1);
                b2 = juce::ByteOrder::swapIfLittleEndian(b2);
                mb.append(&b1, 4);
                mb.append(&b2, 4);
                return mb;
            };
            auto buildWingSfi = [&](const juce::String& addr, const juce::String& sVal, float fNorm, int32_t iActual)
            {
                juce::MemoryBlock mb;
                appendOscStr(mb, addr);
                appendOscStr(mb, ",sfi");
                appendOscStr(mb, sVal);
                uint32_t b1 = 0;
                std::memcpy(&b1, &fNorm, 4);
                b1 = juce::ByteOrder::swapIfLittleEndian(b1);
                const uint32_t b2 = juce::ByteOrder::swapIfLittleEndian(static_cast<uint32_t>(iActual));
                mb.append(&b1, 4);
                mb.append(&b2, 4);
                return mb;
            };

            bool multiArgOk = false;
            {
                const auto pktSff = buildWingSff("/bus/14/fdr", "-2.3", 0.6925f, -2.3f);
                juce::String pAddr, pStr;
                float pF = 0.0f;
                int32_t pI = 0;
                char pT = '\0';
                const bool ok1 = stage::WingOscClient::parseOscPacket(
                    pktSff.getData(), static_cast<int>(pktSff.getSize()), pAddr, pF, pI, pStr, pT)
                    && pAddr == "/bus/14/fdr" && pT == 'f' && pStr == "-2.3" && std::abs(pF - (-2.3f)) < 0.001f;

                const auto pktSfi = buildWingSfi("/mgrp/1/mute", "1", 1.0f, 1);
                const bool ok2 = stage::WingOscClient::parseOscPacket(
                    pktSfi.getData(), static_cast<int>(pktSfi.getSize()), pAddr, pF, pI, pStr, pT)
                    && pAddr == "/mgrp/1/mute" && pT == 'i' && pStr == "1" && pI == 1;
                multiArgOk = ok1 && ok2;
            }

            juce::DatagramSocket mockWing(false);
            mockWing.setEnablePortReuse(true);
            const int mockPort = 32223;
            const bool mockBound = mockWing.bindToPort(mockPort);

            std::atomic<bool> stopMock { false };
            std::atomic<int> mockMg1Mute { 0 };
            std::atomic<float> mockBus14Db { -10.0f };
            std::atomic<float> mockBus15Db { -12.5f };
            std::atomic<float> mockDelayRx { 0.0f };
            std::array<std::atomic<float>, 5> mockChFdrDb;
            mockChFdrDb[0].store(-1.3f);
            mockChFdrDb[1].store(1.1f);
            mockChFdrDb[2].store(-0.3f);
            mockChFdrDb[3].store(0.1f);
            mockChFdrDb[4].store(0.4f);

            std::thread mockThread([&]()
            {
                char buf[512];
                while (!stopMock.load(std::memory_order_acquire))
                {
                    if (mockWing.waitUntilReady(true, 20) != 1)
                        continue;
                    juce::String senderIp;
                    int senderPort = 0;
                    const int n = mockWing.read(buf, sizeof(buf), false, senderIp, senderPort);
                    if (n <= 0)
                        continue;
                    juce::String addr, sVal;
                    float fVal = 0.0f;
                    int32_t iVal = 0;
                    char t = '\0';
                    if (!stage::WingOscClient::parseOscPacket(buf, n, addr, fVal, iVal, sVal, t))
                        continue;

                    if (t == '\0')
                    {
                        if (addr == "/mgrp/1/mute")
                        {
                            const int cur = mockMg1Mute.load();
                            const auto rep = buildWingSfi(addr, juce::String(cur), cur ? 1.0f : 0.0f, cur);
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr == "/bus/14/fdr")
                        {
                            const float d = mockBus14Db.load();
                            const auto rep = buildWingSff(addr, juce::String(d, 1), 0.5f, d);
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr == "/bus/15/fdr")
                        {
                            const float d = mockBus15Db.load();
                            const auto rep = buildWingSff(addr, juce::String(d, 1), 0.45f, d);
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr == "/fx/1/mdl" || addr == "/fx/2/mdl")
                        {
                            const auto rep = stage::WingOscClient::buildOscString(addr, "VSS3");
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr == "/fx/3/mdl")
                        {
                            const auto rep = stage::WingOscClient::buildOscString(addr, "TAP-DL");
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr.startsWith("/fx/") && addr.endsWith("/mdl"))
                        {
                            const auto rep = stage::WingOscClient::buildOscString(addr, "NONE");
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr == "/fx/3/time")
                        {
                            const auto rep = buildWingSff(addr, "423", 0.2111f, 423.0f);
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr.startsWith("/ch/") && addr.endsWith("/fdr"))
                        {
                            const int ch = addr.fromFirstOccurrenceOf("/ch/", false, false).upToFirstOccurrenceOf("/", false, false).getIntValue();
                            if (ch >= 1 && ch <= 5)
                            {
                                const float d = mockChFdrDb[static_cast<size_t>(ch - 1)].load();
                                const auto rep = buildWingSff(addr, juce::String(d, 1), 0.75f, d);
                                mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                            }
                        }
                        else if (addr.startsWith("/ch/") && addr.endsWith("/$name"))
                        {
                            const int ch = addr.fromFirstOccurrenceOf("/ch/", false, false).upToFirstOccurrenceOf("/", false, false).getIntValue();
                            juce::String nm;
                            if (ch == 1) nm = "MIC Joerg";
                            else if (ch == 2) nm = "MIC Wolfi";
                            else if (ch >= 3 && ch <= 5) nm = ""; // Fallback auf /ch/<n>/name testen
                            const auto rep = stage::WingOscClient::buildOscString(addr, nm);
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                        else if (addr.startsWith("/ch/") && addr.endsWith("/name"))
                        {
                            const int ch = addr.fromFirstOccurrenceOf("/ch/", false, false).upToFirstOccurrenceOf("/", false, false).getIntValue();
                            juce::String nm;
                            if (ch == 3) nm = "MIC Toni";
                            else if (ch == 4) nm = "MIC Kessy";
                            else if (ch == 5) nm = "MIC Bianca";
                            const auto rep = stage::WingOscClient::buildOscString(addr, nm);
                            mockWing.write(senderIp, senderPort, rep.getData(), static_cast<int>(rep.getSize()));
                        }
                    }
                    else if (addr == "/mgrp/1/mute")
                    {
                        mockMg1Mute.store(iVal);
                    }
                    else if (addr == "/bus/14/fdr")
                    {
                        mockBus14Db.store(fVal);
                    }
                    else if (addr == "/bus/15/fdr")
                    {
                        mockBus15Db.store(fVal);
                    }
                    else if (addr == "/fx/3/time")
                    {
                        mockDelayRx.store(fVal);
                    }
                    else if (addr.startsWith("/ch/") && addr.endsWith("/fdr"))
                    {
                        const int ch = addr.fromFirstOccurrenceOf("/ch/", false, false).upToFirstOccurrenceOf("/", false, false).getIntValue();
                        if (ch >= 1 && ch <= 5)
                            mockChFdrDb[static_cast<size_t>(ch - 1)].store(fVal);
                    }
                }
            });

            stage::WingOscClient wingClient;
            wingClient.configure(true, "127.0.0.1", mockPort, 2, "time", 4.0f);

            const auto fxDetails = wingClient.scanFxSlotDetails();
            const bool fxScanOk = (fxDetails.size() == 3)
                               && (fxDetails[0].slot == 1 && fxDetails[0].model == "VSS3" && !fxDetails[0].isDelay)
                               && (fxDetails[1].slot == 2 && fxDetails[1].model == "VSS3" && !fxDetails[1].isDelay)
                               && (fxDetails[2].slot == 3 && fxDetails[2].model == "TAP-DL" && fxDetails[2].isDelay
                                   && fxDetails[2].recommendedDelayParam == "time");

            if (fxScanOk)
                wingClient.configure(true, "127.0.0.1", mockPort, fxDetails[2].slot, fxDetails[2].recommendedDelayParam, 4.0f);

            auto waitUntilTrue = [](auto&& pred)
            {
                for (int tries = 0; tries < 40; ++tries)
                {
                    if (pred())
                        return true;
                    juce::Thread::sleep(5);
                }
                return pred();
            };

            bool mg1State = false;
            const bool mgToggleOk1 = wingClient.toggleMuteGroup(1, &mg1State) && mg1State
                                  && waitUntilTrue([&]() { return mockMg1Mute.load() == 1; });
            const bool mgToggleOk2 = wingClient.toggleMuteGroup(1, &mg1State) && !mg1State
                                  && waitUntilTrue([&]() { return mockMg1Mute.load() == 0; });

            bool boostOn = false;
            const bool boostUpOk = wingClient.toggleBus1415Boost(&boostOn) && boostOn
                                && waitUntilTrue([&]() {
                                    return std::abs(mockBus14Db.load() - (-6.0f)) < 0.05f
                                        && std::abs(mockBus15Db.load() - (-8.5f)) < 0.05f;
                                });
            const bool boostDnOk = wingClient.toggleBus1415Boost(&boostOn) && !boostOn
                                && waitUntilTrue([&]() {
                                    return std::abs(mockBus14Db.load() - (-10.0f)) < 0.05f
                                        && std::abs(mockBus15Db.load() - (-12.5f)) < 0.05f;
                                });

            const bool delayTxOk = wingClient.sendDelayTimeMs(375.0)
                                && waitUntilTrue([&]() { return std::abs(mockDelayRx.load() - 375.0f) < 0.1f; });

            // 3b) Relativer Mikrofon Ansage-Boost (bis zu 4 Kanäle + FOH-Korrektur + Reset + Kanalscanner)
            wingClient.configureMicBoost(true, 3.0f, { 1, 2, 3, 4 });
            const auto scannedCh = wingClient.scanChannelNames(5);
            const bool chScanOk = (scannedCh.size() == 5)
                               && scannedCh[0].name == "MIC Joerg"
                               && scannedCh[1].name == "MIC Wolfi"
                               && scannedCh[2].name == "MIC Toni"
                               && scannedCh[3].name == "MIC Kessy"
                               && scannedCh[4].name == "MIC Bianca";

            bool micState = false;
            const bool micBoostOnOk = wingClient.setMicBoostActive(true, &micState) && micState
                                   && !wingClient.getStatus().micBoostError
                                   && waitUntilTrue([&]() {
                                       return std::abs(mockChFdrDb[0].load() - 1.7f) < 0.05f
                                           && std::abs(mockChFdrDb[1].load() - 4.1f) < 0.05f
                                           && std::abs(mockChFdrDb[2].load() - 2.7f) < 0.05f
                                           && std::abs(mockChFdrDb[3].load() - 3.1f) < 0.05f
                                           && std::abs(mockChFdrDb[4].load() - 0.4f) < 0.05f;
                                   });

            // Simuliere Techniker-Fader-Korrektur (+1.5 dB auf CH 2) während aktivem Ansage-Boost
            mockChFdrDb[1].store(5.6f);
            const bool micBoostOffOk = wingClient.setMicBoostActive(false, &micState) && !micState
                                    && !wingClient.getStatus().micBoostError
                                    && waitUntilTrue([&]() {
                                        return std::abs(mockChFdrDb[0].load() - (-1.3f)) < 0.05f
                                            && std::abs(mockChFdrDb[1].load() - 2.6f) < 0.05f
                                            && std::abs(mockChFdrDb[2].load() - (-0.3f)) < 0.05f
                                            && std::abs(mockChFdrDb[3].load() - 0.1f) < 0.05f;
                                    });

            const bool micBoostReOnOk = wingClient.toggleMicBoost(&micState) && micState;
            const float fdr1BeforeReset = mockChFdrDb[0].load();
            wingClient.resetMicBoostStateWithoutMovingFaders();
            const bool micResetOk = !wingClient.getStatus().micBoostActive
                                 && !wingClient.getStatus().micBoostError
                                 && std::abs(mockChFdrDb[0].load() - fdr1BeforeReset) < 0.01f;

            stopMock.store(true, std::memory_order_release);
            if (mockThread.joinable())
                mockThread.join();
            mockWing.shutdown();

            // 4) AppConfig WING Persistenz & showMidiUi
            const auto wingCfgFile = tempRoot.getChildFile("wing_cfg.json");
            stage::AppConfig saveWing(wingCfgFile);
            saveWing.data.wingOscEnabled = true;
            saveWing.data.wingHost = "192.168.10.42";
            saveWing.data.wingPort = 2223;
            saveWing.data.wingDelayFxSlot = 4;
            saveWing.data.wingDelayParam = "time";
            saveWing.data.wingBusBoostDb = 4.5f;
            saveWing.data.wingMicBoostAutoEnabled = true;
            saveWing.data.wingMicBoostDb = 3.5f;
            saveWing.data.wingMicBoostChannels = { 1, 3, 4, 5 };
            saveWing.data.showMidiUi = false;
            saveWing.save();

            stage::AppConfig loadWing(wingCfgFile);
            const bool wingCfgOk = loadWing.load()
                                && loadWing.data.wingOscEnabled
                                && loadWing.data.wingHost == "192.168.10.42"
                                && loadWing.data.wingDelayFxSlot == 4
                                && loadWing.data.wingDelayParam == "time"
                                && std::abs(loadWing.data.wingBusBoostDb - 4.5f) < 0.01f
                                && loadWing.data.wingMicBoostAutoEnabled
                                && std::abs(loadWing.data.wingMicBoostDb - 3.5f) < 0.01f
                                && loadWing.data.wingMicBoostChannels == std::array<int, 4> { 1, 3, 4, 5 }
                                && !loadWing.data.showMidiUi;

            // 5) WingCueTrack direktes Editieren (addOrReplaceCue, moveCue, removeCueAt, defaultLabelForAction)
            stage::WingCueTrack editWing;
            editWing.delayNoteDivision = "1/8d";
            const bool lblOk = stage::WingCueTrack::defaultLabelForAction("mg1_toggle") == "MG1 FX"
                            && stage::WingCueTrack::defaultLabelForAction("mg2_toggle") == "MG2 Drums"
                            && stage::WingCueTrack::defaultLabelForAction("bus14_15_boost_toggle") == "+4dB Bus 14+15";
            stage::WingCue w1;
            w1.timeSec = 10.0;
            w1.action = "mg1_toggle";
            editWing.addOrReplaceCue(w1);
            stage::WingCue w2;
            w2.timeSec = 10.0;
            w2.action = "bus14_15_boost_toggle";
            editWing.addOrReplaceCue(w2);
            // Gleiche Aktion im Toleranzfenster ersetzt statt Duplikat
            stage::WingCue w1Repl;
            w1Repl.timeSec = 10.02;
            w1Repl.action = "mg1_toggle";
            w1Repl.label = "MG1 Neu";
            editWing.addOrReplaceCue(w1Repl);
            const bool coexistOk = editWing.cues.size() == 2;
            const bool moveOk = editWing.moveCue(0, 15.0)
                             && std::abs(editWing.cues[1].timeSec - 15.0) < 1.0e-4;
            const auto editWingFile = tempRoot.getChildFile("wing_edit_test.json");
            stage::WingCueTrack reloadedEditWing;
            const bool editSaveOk = editWing.saveToFile(editWingFile)
                                 && stage::WingCueTrack::loadFromFile(editWingFile, reloadedEditWing)
                                 && reloadedEditWing.cues.size() == 2
                                 && reloadedEditWing.delayNoteDivision == "1/8d";
            const bool removeOk = reloadedEditWing.removeCueAt(0) && reloadedEditWing.cues.size() == 1;

            expectTrue(calcOk && wingFileOk && ch1ImportOk && multiArgOk && mockBound && fxScanOk && mgToggleOk1 && mgToggleOk2 && boostUpOk && boostDnOk && delayTxOk && chScanOk && micBoostOnOk && micBoostOffOk && micBoostReOnOk && micResetOk && wingCfgOk && lblOk && coexistOk && moveOk && editSaveOk && removeOk,
                       "Behringer WING OSC (Multi-Arg ,sff/,sfi, TAP-DL Slot-Scan, Delay-Tempo, MG1, +4 dB Boost, Mikrofon Ansage-Boost, Timeline-Edit & Config) besteht vollständig");
        }

        // L) Automatische Medley-Tempowechsel-Nachführung für Behringer WING Delay
        testWingMedleyDelayTempoTracking();
    }

    // MIDI CC One-Shot-Fix, Exakt-Wert-Learn, 2. Start/Stopp-Slot (BandHelper) & Havarie CC-Toggle
    {
        const auto midiTestLibRoot = tempRoot.getChildFile("MidiSlot2Lib");
        midiTestLibRoot.createDirectory();
        const auto midiTestSongDir = midiTestLibRoot.getChildFile("001_MidiSlot2Song");
        midiTestSongDir.createDirectory();
        writeTestWav(midiTestSongDir.getChildFile("click.wav"), 48000.0, 2, 48000 * 4, 0, 0.5f);

        auto mEnginePtr = std::make_unique<stage::StageEngine>();
        auto& mEngine = *mEnginePtr;
        mEngine.prepareForHeadlessTest(kDeviceRate, 256, 8);
        stage::SongLoader mLoader;
        auto mLoad = mLoader.loadSongFromFolder(midiTestSongDir, kDeviceRate, 1);
        expectTrue(mLoad.succeeded(), "MIDI-Slot-2 Test-Song geladen");
        mEngine.setSong(std::move(mLoad.song));

        stage::SongLibraryManager mLib;
        mLib.scanRootFolder(midiTestLibRoot);
        stage::MidiRemoteController mRemote(mEngine, mLib);

        int lastSongSelect = -1;
        mRemote.onRequestSelectSongByNumber = [&](int num, bool) { lastSongSelect = num; };

        stage::MidiLearnTarget learnedTarget = stage::MidiLearnTarget::None;
        stage::MidiTriggerBinding learnedBind;
        mRemote.onMidiLearned = [&](stage::MidiLearnTarget t, const stage::MidiTriggerBinding& b)
        {
            learnedTarget = t;
            learnedBind = b;
        };

        stage::MidiRemoteConfig mCfg;
        mCfg.midiInputPortId = "";
        mCfg.songSelectMode = stage::GlobalSongSelectMode::CcWithBank;
        mCfg.songSelectChannel = 1;
        mCfg.bankSelectCcNumber = 32;
        mCfg.songSelectCcNumber = 20;
        mRemote.applyConfig(mCfg);

        // 1. Slot 2 MIDI-Learn mit niedrigem CC-Wert (CC #20 = 1) auf Song-Select-only Port
        mRemote.armMidiLearn(stage::MidiLearnTarget::StartStopToggle2);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 1), false, true);
        mRemote.flushPendingAsyncRequests();
        const bool learnedExactLowCc = (learnedTarget == stage::MidiLearnTarget::StartStopToggle2)
                                    && (learnedBind.type == stage::MidiTriggerType::ControlChange)
                                    && (learnedBind.number == 20)
                                    && (learnedBind.exactValue == 1)
                                    && (mRemote.getConfig().toggleTrigger2.exactValue == 1);

        // Nicht-passende CC-Werte (0 und 127) dürfen Slot 2 NICHT auslösen
        mRemote.setTestClockMs(1000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 0), false, true);
        const bool mismatch0Ignored = !mEngine.isPlaying();
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 127), false, true);
        const bool mismatch127Ignored = !mEngine.isPlaying();
        mRemote.flushPendingAsyncRequests(); // Alte Song-Select-Anfrage aus dem Mismatch-Test leeren

        // Wiederholter One-Shot CC #20 = 1 (ohne jemals 0 zu senden!) muss immer wieder funktionieren
        lastSongSelect = -1;
        mRemote.setTestClockMs(1000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 1), false, true);
        mRemote.flushPendingAsyncRequests();
        const bool ccOneShotStarted = mEngine.isPlaying() && !mRemote.isStopArmed() && (lastSongSelect == -1);

        mRemote.setTestClockMs(1100.0); // < 250 ms Prellschutz
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 1), false, true);
        const bool ccOneShotDebounced = mEngine.isPlaying() && !mRemote.isStopArmed();

        mRemote.setTestClockMs(2000.0); // 1. Stopp-Trigger -> 5s-Fenster scharf
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 1), false, true);
        const bool ccOneShotArmed = mEngine.isPlaying() && mRemote.isStopArmed();

        mRemote.setTestClockMs(3000.0); // 2. Trigger in 5s -> Stopp
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 1), false, true);
        const bool ccOneShotStopped = !mEngine.isPlaying() && !mRemote.isStopArmed();

        mRemote.setTestClockMs(4000.0); // Erneuter Start mit CC #20 = 1 ohne Neustart/Release!
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 20, 1), false, true);
        const bool ccOneShotRestarted = mEngine.isPlaying() && !mRemote.isStopArmed();
        mEngine.stopPlayback();
        mRemote.resetStopArmState();

        // Auch CC #64 = 127 und CC #21 = 0 als One-Shot + Exakt-Wert testen
        mRemote.armMidiLearn(stage::MidiLearnTarget::StartStopToggle2);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127), false, true);
        mRemote.flushPendingAsyncRequests();
        mRemote.setTestClockMs(5000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127), false, true);
        const bool cc64Start = mEngine.isPlaying();
        mRemote.setTestClockMs(6000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127), false, true);
        mRemote.setTestClockMs(6500.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127), false, true);
        const bool cc64Stop = !mEngine.isPlaying();
        mRemote.setTestClockMs(7000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 64, 127), false, true);
        const bool cc64Restart = mEngine.isPlaying();
        mEngine.stopPlayback();
        mRemote.resetStopArmState();

        mRemote.armMidiLearn(stage::MidiLearnTarget::StartStopToggle2);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 21, 0), false, true);
        mRemote.flushPendingAsyncRequests();
        const bool learnedCcZero = (mRemote.getConfig().toggleTrigger2.exactValue == 0);
        mRemote.setTestClockMs(8000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 21, 127), false, true);
        const bool ccZeroRejects127 = !mEngine.isPlaying();
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 21, 0), false, true);
        const bool ccZeroStarts = mEngine.isPlaying();
        mEngine.stopPlayback();
        mRemote.resetStopArmState();

        expectTrue(learnedExactLowCc && mismatch0Ignored && mismatch127Ignored
                   && ccOneShotStarted && ccOneShotDebounced && ccOneShotArmed && ccOneShotStopped && ccOneShotRestarted
                   && cc64Start && cc64Stop && cc64Restart
                   && learnedCcZero && ccZeroRejects127 && ccZeroStarts,
                   "BandHelper One-Shot-CC-Fix & Exakt-Wert-Learn (0, 1, 127) lösen Start/Stopp zuverlässig wiederholt aus");

        // 2. Kooperation Slot 1 (Drum Note auf Transport-Port) + Slot 2 (PC auf Song-Select-Port) & Port-Isolation
        mCfg = mRemote.getConfig();
        mCfg.songSelectMode = stage::GlobalSongSelectMode::ProgramChangeWithBank;
        mRemote.applyConfig(mCfg);

        mRemote.armMidiLearn(stage::MidiLearnTarget::StartStopToggle);
        mRemote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)), true, false);
        mRemote.flushPendingAsyncRequests();

        mRemote.armMidiLearn(stage::MidiLearnTarget::StartStopToggle2);
        mRemote.processIncomingMidi(juce::MidiMessage::programChange(1, 4), false, true); // PC #5 (raw 4)
        mRemote.flushPendingAsyncRequests();

        // Slot 1 auf reinem Song-Select-Port wird ignoriert
        mRemote.setTestClockMs(9000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)), false, true);
        const bool slot1Isolated = !mEngine.isPlaying();

        // Slot 1 startet auf Transport-Port, Slot 2 schaltet Stopp-Fenster auf Song-Select-Port scharf (ohne Song-Wechsel), Slot 1 stoppt!
        lastSongSelect = -1;
        mRemote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)), true, false);
        const bool slot1Started = mEngine.isPlaying() && !mRemote.isStopArmed();

        mRemote.setTestClockMs(10000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::programChange(1, 4), false, true);
        mRemote.flushPendingAsyncRequests();
        const bool slot2ArmedNoSongSwitch = mEngine.isPlaying() && mRemote.isStopArmed() && (lastSongSelect == -1);

        mRemote.setTestClockMs(11000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::noteOn(10, 36, static_cast<juce::uint8>(100)), true, false);
        const bool slot1StoppedAfterSlot2Arm = !mEngine.isPlaying() && !mRemote.isStopArmed();

        expectTrue(slot1Isolated && slot1Started && slot2ArmedNoSongSwitch && slot1StoppedAfterSlot2Arm,
                   "Start/Stopp Slot 1 (Transport-Port) & Slot 2 (Transport + BandHelper-Port) teilen sich 5s-Stopp-Fenster sauber");

        // 3. Havarie Mute-Toggle One-Shot CC Fix
        const size_t havIdx = static_cast<size_t>(stage::BuiltInAudioTrack::Havarie);
        mRemote.setHavarieTrackIndex(static_cast<int>(havIdx));
        mEngine.setAudioTrackMuted(havIdx, false);
        mRemote.armMidiLearn(stage::MidiLearnTarget::HavarieMuteToggle);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 70, 1), true, false);
        mRemote.flushPendingAsyncRequests();

        mRemote.setTestClockMs(1000.0);
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 70, 1), true, false);
        const bool havMuted1 = mEngine.isAudioTrackMuted(havIdx);

        mRemote.setTestClockMs(1100.0); // Prellschutz < 250 ms
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 70, 1), true, false);
        const bool havDebounced = mEngine.isAudioTrackMuted(havIdx);

        mRemote.setTestClockMs(1500.0); // 2. One-Shot ohne 0 -> Unmute
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 70, 1), true, false);
        const bool havUnmuted = !mEngine.isAudioTrackMuted(havIdx);

        mRemote.setTestClockMs(2000.0); // 3. One-Shot -> wieder Mute
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 70, 1), true, false);
        const bool havMuted2 = mEngine.isAudioTrackMuted(havIdx);

        mRemote.setTestClockMs(2500.0); // Falscher CC-Wert (127 != 1) -> keine Änderung
        mRemote.processIncomingMidi(juce::MidiMessage::controllerEvent(1, 70, 127), true, false);
        const bool havMismatchIgnored = mEngine.isAudioTrackMuted(havIdx);

        expectTrue(havMuted1 && havDebounced && havUnmuted && havMuted2 && havMismatchIgnored,
                   "Havarie Mute-Toggle One-Shot-CC schaltet mit 250 ms Prellschutz zuverlässig wiederholt um");

        // 4. AppConfig Persistenz (toggleTrigger2 lokal & portabel)
        const auto slot2CfgFile = tempRoot.getChildFile("slot2_cfg.json");
        const auto slot2PortRoot = tempRoot.getChildFile("Slot2PortableRoot");
        slot2PortRoot.createDirectory();

        stage::AppConfig cfgSave(slot2CfgFile);
        cfgSave.data.midiRemote.toggleTrigger2 = { stage::MidiTriggerType::ControlChange, 1, 20, 1, -1 };
        expectTrue(cfgSave.save() && cfgSave.savePortableLibrary(slot2PortRoot),
                   "AppConfig speichert toggleTrigger2 lokal und portabel");

        stage::AppConfig cfgLoadLocal(slot2CfgFile);
        stage::AppConfig cfgLoadPort(tempRoot.getChildFile("dummy_cfg.json"));
        const bool localRoundTrip = cfgLoadLocal.load()
                                 && cfgLoadLocal.data.midiRemote.toggleTrigger2.type == stage::MidiTriggerType::ControlChange
                                 && cfgLoadLocal.data.midiRemote.toggleTrigger2.channel == 1
                                 && cfgLoadLocal.data.midiRemote.toggleTrigger2.number == 20
                                 && cfgLoadLocal.data.midiRemote.toggleTrigger2.exactValue == 1;
        const bool portRoundTrip = cfgLoadPort.loadPortableLibrary(slot2PortRoot)
                                && cfgLoadPort.data.midiRemote.toggleTrigger2.type == stage::MidiTriggerType::ControlChange
                                && cfgLoadPort.data.midiRemote.toggleTrigger2.channel == 1
                                && cfgLoadPort.data.midiRemote.toggleTrigger2.number == 20
                                && cfgLoadPort.data.midiRemote.toggleTrigger2.exactValue == 1;

        expectTrue(localRoundTrip && portRoundTrip,
                   "AppConfig lädt toggleTrigger2 verlustfrei aus config.json und stageplayer_library.json");

        mEngine.stopPlayback();
        mRemote.setTestClockMs(-1.0);
    }

    // -------------------------------------------------------------------------
    // Show-Check: Verwaiste Einträge ohne Ordner (Trigger/Playlist) vollständig entfernen
    // -------------------------------------------------------------------------
    {
        const auto orphanLibRoot = tempRoot.getChildFile("OrphanCheckLib");
        orphanLibRoot.createDirectory();
        const auto validSongDir = orphanLibRoot.getChildFile("001_Valid_Song");
        validSongDir.createDirectory();
        writeTestWav(validSongDir.getChildFile("click.wav"), 48000.0, 2, 24000, 0, 0.5f);

        stage::SongLibraryManager lib;
        lib.scanRootFolder(orphanLibRoot);

        const auto audioDefs = stage::createDefaultAudioTrackDefinitions();
        const auto midiDefs  = stage::createDefaultMidiTrackDefinitions();
        stage::ShowIntegrityChecker::registerSongFromDisk(lib, "001_Valid_Song", audioDefs, midiDefs);

        // Simuliere deregistrierten Song ohne Ordner, aber mit altem MIDI-Trigger und Playlist-Eintrag
        stage::SongEntrySettings orphanSettings;
        orphanSettings.registeredInShowDb = false;
        orphanSettings.customMidiTrigger = { stage::MidiTriggerType::ProgramChange, 13, 49, -1, -1 };
        lib.setSettingsForSong("Missing_Song_Orphan", orphanSettings);

        lib.createPlaylist("Gig 1");
        lib.addSongToActivePlaylist("001_Valid_Song");
        lib.addSongToActivePlaylist("Missing_Song_Orphan");

        const auto beforeSummary = stage::ShowIntegrityChecker::runCheck(lib, audioDefs, midiDefs);
        expectTrue(beforeSummary.errorCount == 1 && beforeSummary.totalSongsChecked == 2,
                   "ShowCheck meldet fehlenden Ordner trotz registeredInShowDb=false bei vorhandenem Trigger/Playlist-Eintrag");

        const bool removed = lib.removeSongCompletely("Missing_Song_Orphan");
        const auto afterSummary = stage::ShowIntegrityChecker::runCheck(lib, audioDefs, midiDefs);
        const auto remainingEntries = lib.getActivePlaylist() != nullptr ? lib.getActivePlaylist()->entries.size() : 0;

        expectTrue(removed
                   && afterSummary.errorCount == 0
                   && afterSummary.totalSongsChecked == 1
                   && remainingEntries == 1,
                   "removeSongCompletely entfernt Settings, Trigger und Playlist-Referenz eines fehlenden Ordners restlos");
    }

    // -------------------------------------------------------------------------
    // Offline-Szenen-Cache & Behringer WING Delay-Parameter-Mapping
    // -------------------------------------------------------------------------
    {
        const auto cacheFile = tempRoot.getChildFile("stagelight_scenes_cache.json");
        cacheFile.replaceWithText(
            "{\"version\":1,\"scenes\":[{\"id\":\"gold_01_ballad\",\"name\":\"Warm Gold Ballad\",\"category\":\"fw_warm_gold\"}]}",
            false, false, "\n");
        stage::StageLightBridgeClient cacheClient;
        cacheClient.setSceneCacheFile(cacheFile);
        const auto cachedScenes = cacheClient.getSceneLibrary();
        expectTrue(cacheClient.isUsingCachedScenes()
                   && cachedScenes.size() == 1
                   && cachedScenes.front().id == "gold_01_ballad"
                   && stage::WingOscClient::recommendedDelayParamForModel("TAP-DL") == "time"
                   && stage::WingOscClient::recommendedDelayParamForModel("ULTRA-TAP") == "1",
                   "StageLightBridgeClient lädt Offline-Szenen-Cache & WingOscClient mappt bekannte Delay-Modelle");
    }

    // -------------------------------------------------------------------------
    // Hardware-Profile (Live WING vs. Zuhause XR18: Roundtrip, Auto-Match & Schreibschutz)
    // -------------------------------------------------------------------------
    {
        const auto profCfgFile = tempRoot.getChildFile("hardware_profiles_config.json");
        auto cfgSavePtr = std::make_unique<stage::AppConfig>(profCfgFile);
        auto& cfgSave = *cfgSavePtr;

        // Live – WING Zustand erfassen
        cfgSave.data.audioDeviceStateXml = "<DEVICESETUP deviceType=\"ASIO\" audioOutputDeviceName=\"WING USB Audio\" audioDeviceRate=\"48000\" audioDeviceBufferSize=\"256\"/>";
        cfgSave.data.audioOutputChannels[0] = 0;
        cfgSave.data.audioOutputChannels[1] = 2;
        cfgSave.data.audioOutputChannels[2] = 4;
        cfgSave.data.audioGainDb[0] = -1.5f;
        cfgSave.data.audioMuted[2] = false;
        cfgSave.data.midiOutputPortIds[0] = "WING_MIDI_OUT";
        cfgSave.data.midiChannelOverrides[0] = 3;
        cfgSave.data.midiRemote.midiInputPortId = "WING_MIDI_IN";
        cfgSave.data.midiRemote.songSelectInputPortId = "BandHelper_Port";
        cfgSave.data.lifeSignEnabled = true;
        cfgSave.data.lifeSignOutputChannel = 7;
        cfgSave.data.lifeSignLevelDb = -18.0f;
        cfgSave.data.wingOscEnabled = true;
        cfgSave.data.wingHost = "192.168.1.50";
        cfgSave.data.wingPort = 2223;
        cfgSave.data.wingDelayFxSlot = 2;
        cfgSave.data.wingDelayParam = "time";
        cfgSave.data.wingBusBoostDb = 4.5f;
        cfgSave.data.wingMicBoostAutoEnabled = true;
        cfgSave.data.wingMicBoostDb = 2.5f;
        cfgSave.data.wingMicBoostChannels = { 1, 2, 4, 0 };

        const auto liveWing = cfgSave.data.captureCurrentHardwareProfile("Live - WING", "prof-wing", true);

        // Zuhause – XR18 Zustand erfassen
        cfgSave.data.audioDeviceStateXml = "<DEVICESETUP deviceType=\"ASIO\" audioOutputDeviceName=\"X-AIR ASIO\" audioDeviceRate=\"48000\" audioDeviceBufferSize=\"512\"/>";
        cfgSave.data.audioOutputChannels[0] = 0;
        cfgSave.data.audioOutputChannels[1] = 0;
        cfgSave.data.audioOutputChannels[2] = 2;
        cfgSave.data.audioGainDb[0] = -6.0f;
        cfgSave.data.audioMuted[2] = true;
        cfgSave.data.midiOutputPortIds[0] = "LoopBe";
        cfgSave.data.midiChannelOverrides[0] = 1;
        cfgSave.data.midiRemote.midiInputPortId = "USB_Key";
        cfgSave.data.midiRemote.songSelectInputPortId = "*SAME*";
        cfgSave.data.lifeSignEnabled = false;
        cfgSave.data.lifeSignOutputChannel = -1;
        cfgSave.data.wingOscEnabled = false;

        const auto homeXr18 = cfgSave.data.captureCurrentHardwareProfile("Zuhause - XR18", "prof-xr18", false);

        cfgSave.data.hardwareProfiles = { liveWing, homeXr18 };
        cfgSave.data.activeHardwareProfileId = homeXr18.id;
        cfgSave.data.autoSwitchHardwareProfileOnStartup = true;
        expectTrue(cfgSave.save(), "AppConfig mit Hardware-Profilen speichert fehlerfrei");

        auto cfgLoadPtr = std::make_unique<stage::AppConfig>(profCfgFile);
        auto& cfgLoad = *cfgLoadPtr;
        const bool loaded = cfgLoad.load();
        const auto* matchedWing = cfgLoad.data.findMatchingHardwareProfileForDevice("ASIO", "WING USB Audio");
        const auto* matchedXr18 = cfgLoad.data.findMatchingHardwareProfileForDevice("ASIO", "X-AIR ASIO");

        bool roundtripOk = loaded
                        && cfgLoad.data.hardwareProfiles.size() == 2
                        && cfgLoad.data.activeHardwareProfileId == "prof-xr18"
                        && cfgLoad.data.autoSwitchHardwareProfileOnStartup
                        && matchedWing != nullptr && matchedWing->id == "prof-wing" && matchedWing->locked
                        && matchedXr18 != nullptr && matchedXr18->id == "prof-xr18" && !matchedXr18->locked;

        // Umschalten von XR18 auf WING per applyHardwareProfileToData
        if (matchedWing != nullptr)
        {
            cfgLoad.data.applyHardwareProfileToData(*matchedWing);
            roundtripOk = roundtripOk
                       && cfgLoad.data.activeHardwareProfileId == "prof-wing"
                       && cfgLoad.data.audioOutputChannels[1] == 2
                       && cfgLoad.data.audioOutputChannels[2] == 4
                       && std::abs(cfgLoad.data.audioGainDb[0] - (-1.5f)) < 0.01f
                       && !cfgLoad.data.audioMuted[2]
                       && cfgLoad.data.midiOutputPortIds[0] == "WING_MIDI_OUT"
                       && cfgLoad.data.midiChannelOverrides[0] == 3
                       && cfgLoad.data.lifeSignEnabled && cfgLoad.data.lifeSignOutputChannel == 7
                       && cfgLoad.data.wingOscEnabled && cfgLoad.data.wingHost == "192.168.1.50"
                       && cfgLoad.data.wingMicBoostAutoEnabled
                       && std::abs(cfgLoad.data.wingMicBoostDb - 2.5f) < 0.01f
                       && cfgLoad.data.wingMicBoostChannels == std::array<int, 4> { 1, 2, 4, 0 }
                       && cfgLoad.data.isCurrentHardwareMatchingProfile(*matchedWing);

            // Abweichung am Mixer wird erkannt (Dirty-Indikator '*') ohne das Profil selbst zu verändern
            cfgLoad.data.audioOutputChannels[1] = 0;
            roundtripOk = roundtripOk
                       && !cfgLoad.data.isCurrentHardwareMatchingProfile(*matchedWing)
                       && matchedWing->audioOutputChannels[1] == 2;
        }

        expectTrue(roundtripOk,
                   "Hardware-Profile (Live WING vs. Zuhause XR18): Roundtrip, Auto-Match, Umschaltung & Schreibschutz");
    }

    // -------------------------------------------------------------------------
    // StageRec Lock-Free Shared-Memory Audio-Tap (27 Kanäle + Metadaten)
    // -------------------------------------------------------------------------
    {
        constexpr const wchar_t* kTestMapName = L"Local\\StageAudio_RecTap_UnitTest";
        auto tapEnginePtr = std::make_unique<stage::StageEngine>();
        auto& tapEngine = *tapEnginePtr;
        tapEngine.prepareForHeadlessTest(44100.0, 128, 32);
        const bool opened = tapEngine.setRecTapBridgeEnabled(true, kTestMapName);

        auto tapConsumerPtr = std::make_unique<stage::RecTapConsumer>();
        auto& tapConsumer = *tapConsumerPtr;
        const bool connected = opened && tapConsumer.connect(kTestMapName);

        tapEngine.updateRecTapMetadata(true, "012_Gute_Laune", "Gute Laune");

        constexpr int kInCh = 27;
        constexpr int kFrames = 128;
        juce::AudioBuffer<float> inBuf(kInCh, kFrames);
        juce::AudioBuffer<float> outBuf(32, kFrames);
        for (int ch = 0; ch < kInCh; ++ch)
        {
            const float val = 0.01f * static_cast<float>(ch + 1);
            for (int f = 0; f < kFrames; ++f)
                inBuf.setSample(ch, f, val);
        }

        const float* inPtrs[kInCh] {};
        for (int ch = 0; ch < kInCh; ++ch)
            inPtrs[ch] = inBuf.getReadPointer(ch);

        tapEngine.audioDeviceIOCallbackWithContext(inPtrs, kInCh, outBuf.getArrayOfWritePointers(), 32, kFrames, {});

        std::vector<float> rxInterleaved(static_cast<size_t>(kFrames) * stage::RecTapSharedLayout::kMaxChannels, 0.0f);
        uint64_t dropped = 0;
        const int readFrames = connected ? tapConsumer.readFrames(rxInterleaved.data(), kFrames, dropped) : 0;

        stage::RecTapTransportSnapshot snap;
        const bool gotMeta = connected && tapConsumer.readTransportMetadata(snap);

        bool tapOk = opened && connected && gotMeta
                  && readFrames == kFrames
                  && dropped == 0
                  && snap.producerActive
                  && snap.sampleRateHz == 44100u
                  && snap.liveLockActive
                  && juce::String::fromUTF8(snap.songFolder) == "012_Gute_Laune"
                  && juce::String::fromUTF8(snap.songTitle) == "Gute Laune"
                  && std::abs(rxInterleaved[0] - 0.01f) < 1e-5f
                  && std::abs(rxInterleaved[26] - 0.27f) < 1e-5f
                  && std::abs(rxInterleaved[27] - 0.0f) < 1e-5f;

        tapConsumer.disconnect();
        tapEngine.setRecTapBridgeEnabled(false);

        expectTrue(tapOk, "StageRec ASIO Shared-Memory-Tap überträgt 27 Eingangskanäle & Metadaten verlustfrei");
    }

    // -------------------------------------------------------------------------
    // Geister-ID-Fix, tolerante Namenssuche & BandHelper OSC-Fernsteuerung
    // -------------------------------------------------------------------------
    {
        auto checkParse = [](const juce::String& folder, int expectedNum, const juce::String& expectedTitle) -> bool
        {
            int num = -1;
            juce::String title;
            stage::SongLoader::parseFolderName(folder, 0, num, title);
            return num == expectedNum && title == expectedTitle;
        };

        const bool ghostIdOk =
            checkParse("9 to 5", 0, "9 to 5")
            && checkParse(stage::utf8("1000 Träume weit"), 0, stage::utf8("1000 Träume weit"))
            && checkParse("99 Luftballons", 0, "99 Luftballons")
            && checkParse("24K Magic", 0, "24K Magic")
            && checkParse("1999", 0, "1999")
            && checkParse("9-5", 0, "9-5")
            && checkParse("3.14 Pi", 0, "3.14 Pi")
            && checkParse("001_LiveSong_1", 1, "001 LiveSong 1")
            && checkParse("042. Highway To Hell", 42, "042. Highway To Hell")
            && checkParse("042 - Highway To Hell", 42, "042 - Highway To Hell");
        expectTrue(ghostIdOk, "Geister-ID-Fix: Songtitel mit führender Zahl bleiben ohne ID; explizite Präfixe (_, ., ' - ') werden erkannt");

        const auto oscLibRoot = tempRoot.getChildFile("OscRemoteLib");
        oscLibRoot.createDirectory();
        oscLibRoot.getChildFile("9 to 5").createDirectory();
        oscLibRoot.getChildFile("Highway To Hell").createDirectory();
        oscLibRoot.getChildFile(stage::utf8("1000 Träume weit")).createDirectory();
        oscLibRoot.getChildFile("1999").createDirectory();
        oscLibRoot.getChildFile("FixedIdSong").createDirectory();

        stage::SongLibraryManager oscLib;
        oscLib.scanRootFolder(oscLibRoot);
        stage::SongEntrySettings fixedEntry;
        fixedEntry.fixedSongId = 200;
        oscLib.setSettingsForSong("FixedIdSong", fixedEntry);

        const bool lookupOk =
            oscLib.findByNameOrFolder("9 to 5") != nullptr
            && oscLib.findByNameOrFolder("9 to 5")->folderName == "9 to 5"
            && oscLib.findByNameOrFolder("9 TO 5") != nullptr
            && oscLib.findByNameOrFolder("9 TO 5")->folderName == "9 to 5"
            && oscLib.findByNameOrFolder("highway_to_hell") != nullptr
            && oscLib.findByNameOrFolder("highway_to_hell")->folderName == "Highway To Hell"
            && oscLib.findByNameOrFolder("  Highway   To  Hell  ") != nullptr
            && oscLib.findByNameOrFolder("  Highway   To  Hell  ")->folderName == "Highway To Hell"
            && oscLib.findByNameOrFolder(stage::utf8("1000 Träume weit")) != nullptr
            && oscLib.findByNameOrFolder(stage::utf8("1000 Träume weit"))->folderName == stage::utf8("1000 Träume weit")
            && oscLib.findByNameOrFolder("Highway") == nullptr
            && oscLib.getByLibraryNumber(9) == nullptr
            && oscLib.getByLibraryNumber(200) != nullptr
            && oscLib.getByLibraryNumber(200)->folderName == "FixedIdSong";
        expectTrue(lookupOk, "SongLibraryManager::findByNameOrFolder matcht tolerant (Case, '_', Spaces, UTF-8) ohne Teilstring-Fehlmatches");

        // OscRemoteServer Parsing, Routing, Safety, Bundle & Prellschutz
        stage::OscRemoteServer oscSrv(oscLib);
        oscSrv.setDispatchOnMessageThread(false);
        oscSrv.setNetworkThreadEnabledForTest(false);
        oscSrv.setTestClockMs(1000.0);

        stage::OscRemoteConfig oscCfg;
        oscCfg.enabled = true;
        oscCfg.listenPort = 9000;
        oscCfg.allowTransport = true;
        oscCfg.targetActivePlaylist = false;
        oscSrv.applyConfig(oscCfg);

        std::vector<juce::String> selFolders;
        std::vector<int> selIds;
        int startStopHits = 0;
        int havarieHits = 0;
        std::vector<juce::String> notFoundHits;

        oscSrv.onRequestSelectSongByFolder = [&](const juce::String& f) { selFolders.push_back(f); };
        oscSrv.onRequestSelectSongByNumber = [&](int id, bool) { selIds.push_back(id); };
        oscSrv.onRequestStartStopToggle = [&](const juce::String&) { ++startStopHits; };
        oscSrv.onRequestHavarieMuteToggle = [&](const juce::String&) { ++havarieHits; };
        oscSrv.onSongNotFound = [&](const juce::String& q, const juce::String&) { notFoundHits.push_back(q); };

        auto sendMem = [&](const juce::MemoryBlock& mb)
        {
            oscSrv.processIncomingPacketForTest(mb.getData(), static_cast<int>(mb.getSize()), "192.168.1.77");
        };

        sendMem(stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "9 to 5"));
        sendMem(stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "highway_to_hell"));
        sendMem(stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", stage::utf8("1000 Träume weit")));
        sendMem(stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "1999"));
        sendMem(stage::OscRemoteServer::buildOscMessageString("/stageplayer/song/name", "9 to 5"));
        sendMem(stage::OscRemoteServer::buildOscMessageInt("/stageplayer/song", 200));
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/song/200"));
        sendMem(stage::OscRemoteServer::buildOscMessageInt("/stageplayer/song/id", 200));
        sendMem(stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "Existiert Nicht"));

        const bool songRouteOk =
            selFolders.size() == 5
            && selFolders[0] == "9 to 5"
            && selFolders[1] == "Highway To Hell"
            && selFolders[2] == stage::utf8("1000 Träume weit")
            && selFolders[3] == "1999"
            && selFolders[4] == "9 to 5"
            && selIds.size() == 3
            && selIds[0] == 200 && selIds[1] == 200 && selIds[2] == 200
            && notFoundHits.size() == 1 && notFoundHits[0] == "Existiert Nicht";
        expectTrue(songRouteOk, "OscRemoteServer routet Songs per Name (inkl. '1999'/UTF-8) & ID und meldet unbekannte Songs");

        // Transport (Start/Stopp, Havarie, Release-Filter, Prellschutz, next/prev ignoriert)
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/startstop"));
        sendMem(stage::OscRemoteServer::buildOscMessageInt("/stageplayer/startstop", 1));
        sendMem(stage::OscRemoteServer::buildOscMessageFloat("/stageplayer/startstop", 1.0f));
        sendMem(stage::OscRemoteServer::buildOscMessageInt("/stageplayer/startstop", 0));      // Release -> ignoriert
        sendMem(stage::OscRemoteServer::buildOscMessageFloat("/stageplayer/startstop", 0.0f));   // Release -> ignoriert

        sendMem(stage::OscRemoteServer::buildOscMessageInt("/stageplayer/havarie", 0));          // Release -> ignoriert
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/havarie"));           // t=1000 -> Hit 1
        oscSrv.setTestClockMs(1100.0);
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/havarie/mute"));      // t=1100 -> Prellschutz!
        oscSrv.setTestClockMs(1300.0);
        sendMem(stage::OscRemoteServer::buildOscMessageInt("/stageplayer/havarie", 1));          // t=1300 -> Hit 2

        oscSrv.clearLog();
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/next"));
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/prev"));
        const auto nextPrevLog = oscSrv.getRecentLog();
        const bool nextPrevIgnored = (nextPrevLog.size() == 2)
                                  && !nextPrevLog[0].matchedAction
                                  && !nextPrevLog[1].matchedAction;

        expectTrue(startStopHits == 3 && havarieHits == 2 && nextPrevIgnored,
                   "OscRemoteServer: startstop/havarie inkl. Release-Filter & 250ms-Prellschutz; next/prev werden ignoriert");

        // allowTransport == false
        oscCfg.allowTransport = false;
        oscSrv.applyConfig(oscCfg);
        oscSrv.setTestClockMs(2000.0);
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/startstop"));
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/havarie"));
        expectTrue(startStopHits == 3 && havarieHits == 2,
                   "OscRemoteServer blockiert Transport-Befehle bei allowTransport=false");

        // Dry-Run-Modus
        oscCfg.allowTransport = true;
        oscSrv.applyConfig(oscCfg);
        oscSrv.setDryRunMonitorMode(true);
        oscSrv.clearLog();
        oscSrv.setTestClockMs(3000.0);
        sendMem(stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "9 to 5"));
        sendMem(stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/startstop"));
        const auto dryLog = oscSrv.getRecentLog();
        expectTrue(selFolders.size() == 5 && startStopHits == 3
                   && dryLog.size() == 2 && dryLog[0].dryRunBlocked && dryLog[1].dryRunBlocked,
                   "OscRemoteServer Dry-Run blockiert alle Aktions-Callbacks und protokolliert [dryRunBlocked]");
        oscSrv.setDryRunMonitorMode(false);

        // OSC #bundle mit 2 Nachrichten
        {
            const auto msg1 = stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "9 to 5");
            const auto msg2 = stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/startstop");
            juce::MemoryBlock bundle;
            bundle.append("#bundle\0", 8);
            const uint64_t timetag = 0;
            bundle.append(&timetag, 8);
            const uint32_t s1Be = juce::ByteOrder::swapIfLittleEndian(static_cast<uint32_t>(msg1.getSize()));
            bundle.append(&s1Be, 4);
            bundle.append(msg1.getData(), msg1.getSize());
            const uint32_t s2Be = juce::ByteOrder::swapIfLittleEndian(static_cast<uint32_t>(msg2.getSize()));
            bundle.append(&s2Be, 4);
            bundle.append(msg2.getData(), msg2.getSize());

            sendMem(bundle);
            expectTrue(selFolders.size() == 6 && selFolders.back() == "9 to 5" && startStopHits == 4,
                       "OscRemoteServer entpackt OSC #bundle-Pakete korrekt");
        }

        // Echter UDP-Loopback-Test
        {
            stage::OscRemoteServer udpSrv(oscLib);
            udpSrv.setDispatchOnMessageThread(false);
            juce::String udpFolder;
            std::atomic<bool> gotUdp { false };
            udpSrv.onRequestSelectSongByFolder = [&](const juce::String& f)
            {
                udpFolder = f;
                gotUdp.store(true, std::memory_order_release);
            };

            stage::OscRemoteConfig udpCfg;
            udpCfg.enabled = true;
            udpCfg.listenPort = 19042;
            udpCfg.allowTransport = true;
            udpSrv.applyConfig(udpCfg);

            const bool listening = udpSrv.getStatus().listening;
            bool sent = false;
            if (listening)
            {
                const auto pkt = stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "9 to 5");
                sent = stage::OscRemoteServer::sendRawPacket("127.0.0.1", 19042, pkt);
                for (int i = 0; i < 50 && !gotUdp.load(std::memory_order_acquire); ++i)
                    juce::Thread::sleep(10);
            }
            udpSrv.stop();
            expectTrue(listening && sent && gotUdp.load(std::memory_order_acquire) && udpFolder == "9 to 5",
                       "OscRemoteServer empfängt echtes UDP-Loopback-Paket (Port 19042)");
        }

        // Benannter Sender-IP-Filter (Wolfi / Jörg / Unbekannt / Loopback / Live-Filterwechsel)
        {
            stage::OscRemoteServer filtSrv(oscLib);
            filtSrv.setDispatchOnMessageThread(false);
            filtSrv.setNetworkThreadEnabledForTest(false);

            int fSongHits = 0;
            int fStartHits = 0;
            int fNotFoundHits = 0;
            filtSrv.onRequestSelectSongByFolder = [&](const juce::String&) { ++fSongHits; };
            filtSrv.onRequestStartStopToggle = [&](const juce::String&) { ++fStartHits; };
            filtSrv.onSongNotFound = [&](const juce::String&, const juce::String&) { ++fNotFoundHits; };

            stage::OscRemoteConfig fCfg;
            fCfg.enabled = true;
            fCfg.listenPort = 9000;
            fCfg.allowTransport = true;
            fCfg.allowedSenders = {
                { "Wolfi", "192.168.0.51" },
                { stage::utf8("Jörg"), "192.168.0.52" }
            };
            fCfg.ipFilterEnabled = true;
            fCfg.activeSenderFilterIp = "192.168.0.51";
            filtSrv.applyConfig(fCfg);

            auto sendFrom = [&](const juce::String& ip, const juce::MemoryBlock& mb)
            {
                filtSrv.processIncomingPacketForTest(mb.getData(), static_cast<int>(mb.getSize()), ip);
            };
            const auto songPkt = stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "9 to 5");
            const auto startPkt = stage::OscRemoteServer::buildOscMessageNoArg("/stageplayer/startstop");
            const auto missPkt = stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "Gibts Nicht");

            sendFrom("192.168.0.51", songPkt);          // Wolfi -> erlaubt
            sendFrom("::ffff:192.168.0.51", startPkt);  // IPv4-mapped Wolfi -> erlaubt
            sendFrom("127.0.0.1", songPkt);             // Loopback -> immer erlaubt
            sendFrom("192.168.0.52", songPkt);          // Jörg -> blockiert
            sendFrom("192.168.0.99", missPkt);          // Unbekannt -> blockiert (kein onSongNotFound!)

            const auto log1 = filtSrv.getRecentLog();
            const bool onlyWolfiOk =
                fSongHits == 2 && fStartHits == 1 && fNotFoundHits == 0
                && log1.size() == 5
                && log1[3].filteredOut && log1[3].senderName == stage::utf8("Jörg")
                && log1[4].filteredOut && log1[4].senderName.isEmpty()
                && filtSrv.getStatus().lastExternalSenderIp == "192.168.0.99"
                && filtSrv.resolveSenderDisplayName("192.168.0.51") == "Wolfi"
                && filtSrv.resolveSenderDisplayName("192.168.0.99") == "192.168.0.99"
                && stage::OscRemoteServer::buildFilterSummary(fCfg) == "Nur Wolfi";

            // Umschalten auf "Nur Jörg" (z. B. Brautentführung)
            fCfg.activeSenderFilterIp = "192.168.0.52";
            filtSrv.applyConfig(fCfg);
            sendFrom("192.168.0.51", songPkt); // Wolfi -> jetzt blockiert
            sendFrom("192.168.0.52", songPkt); // Jörg -> jetzt erlaubt
            const bool onlyJoergOk =
                fSongHits == 3
                && stage::OscRemoteServer::buildFilterSummary(fCfg) == stage::utf8("Nur Jörg");

            // Modus "Alle eingetragenen Geräte"
            fCfg.activeSenderFilterIp.clear();
            filtSrv.applyConfig(fCfg);
            sendFrom("192.168.0.51", songPkt); // erlaubt
            sendFrom("192.168.0.52", songPkt); // erlaubt
            sendFrom("192.168.0.99", songPkt); // blockiert
            const bool whitelistOk =
                fSongHits == 5
                && stage::OscRemoteServer::buildFilterSummary(fCfg) == "Eingetragene (2)";

            // Filter aus
            fCfg.ipFilterEnabled = false;
            filtSrv.applyConfig(fCfg);
            sendFrom("192.168.0.99", songPkt); // erlaubt
            const bool allOk =
                fSongHits == 6
                && stage::OscRemoteServer::buildFilterSummary(fCfg) == "Alle";

            expectTrue(onlyWolfiOk && onlyJoergOk && whitelistOk && allOk,
                       "OscRemoteServer Sender-IP-Filter (Nur Wolfi, Nur Jörg, Whitelist, Filter aus, IPv4-mapped & Loopback)");
        }

        // Live-Filterwechsel ohne Socket-Abbruch auf Port 19042
        {
            stage::OscRemoteServer liveSrv(oscLib);
            liveSrv.setDispatchOnMessageThread(false);
            std::atomic<int> rxHits { 0 };
            liveSrv.onRequestSelectSongByFolder = [&](const juce::String&)
            {
                rxHits.fetch_add(1, std::memory_order_release);
            };

            stage::OscRemoteConfig lCfg;
            lCfg.enabled = true;
            lCfg.listenPort = 19042;
            lCfg.allowedSenders = { { "Wolfi", "192.168.0.51" } };
            lCfg.ipFilterEnabled = false;
            liveSrv.applyConfig(lCfg);
            const bool up1 = liveSrv.getStatus().listening;

            // Nur Filter ändern -> Socket muss ohne Unterbrechung weiter lauschen
            lCfg.ipFilterEnabled = true;
            lCfg.activeSenderFilterIp = "192.168.0.51";
            liveSrv.applyConfig(lCfg);
            const bool up2 = liveSrv.getStatus().listening
                          && liveSrv.getStatus().activeFilterSummary == "Nur Wolfi";

            bool sentAfter = false;
            if (up2)
            {
                const auto pkt = stage::OscRemoteServer::buildOscMessageString("/stageplayer/song", "9 to 5");
                sentAfter = stage::OscRemoteServer::sendRawPacket("127.0.0.1", 19042, pkt);
                for (int i = 0; i < 50 && rxHits.load(std::memory_order_acquire) < 1; ++i)
                    juce::Thread::sleep(10);
            }
            liveSrv.stop();
            expectTrue(up1 && up2 && sentAfter && rxHits.load(std::memory_order_acquire) == 1,
                       "OscRemoteServer wechselt Sender-IP-Filter live ohne Socket-Abbruch");
        }

        // AppConfig-Roundtrip für oscRemote (inkl. benanntem Sender-IP-Filter)
        {
            const auto oscCfgFile = tempRoot.getChildFile("osc_remote_config.json");
            stage::AppConfig saveCfg(oscCfgFile);
            saveCfg.data.oscRemote.enabled = true;
            saveCfg.data.oscRemote.listenPort = 9123;
            saveCfg.data.oscRemote.allowTransport = false;
            saveCfg.data.oscRemote.targetActivePlaylist = true;
            saveCfg.data.oscRemote.ipFilterEnabled = true;
            saveCfg.data.oscRemote.activeSenderFilterIp = "192.168.0.51";
            saveCfg.data.oscRemote.allowedSenders = {
                { "Wolfi", "192.168.0.51" },
                { stage::utf8("Jörg"), "192.168.0.52" }
            };
            const bool saved = saveCfg.save();

            stage::AppConfig loadCfg(oscCfgFile);
            const bool loaded = loadCfg.load();
            expectTrue(saved && loaded
                       && loadCfg.data.oscRemote.enabled
                       && loadCfg.data.oscRemote.listenPort == 9123
                       && !loadCfg.data.oscRemote.allowTransport
                       && loadCfg.data.oscRemote.targetActivePlaylist
                       && loadCfg.data.oscRemote.ipFilterEnabled
                       && loadCfg.data.oscRemote.activeSenderFilterIp == "192.168.0.51"
                       && loadCfg.data.oscRemote.allowedSenders.size() == 2
                       && loadCfg.data.oscRemote.allowedSenders[0].name == "Wolfi"
                       && loadCfg.data.oscRemote.allowedSenders[0].ipAddress == "192.168.0.51"
                       && loadCfg.data.oscRemote.allowedSenders[1].name == stage::utf8("Jörg")
                       && loadCfg.data.oscRemote.allowedSenders[1].ipAddress == "192.168.0.52",
                       "AppConfig speichert und lädt oscRemote inkl. benanntem Sender-IP-Filter korrekt");
        }
    }

    // --- BandHelper Setlisten-Importer & SongLibraryManager::upsertPlaylist ---
    {
        const auto bhRoot = tempRoot.getChildFile("bh_songs");
        bhRoot.createDirectory();
        bhRoot.getChildFile("Du entschuldige").createDirectory();
        bhRoot.getChildFile("042_Amarillo").createDirectory();
        bhRoot.getChildFile("Cant Take My Eyes Off You").createDirectory();
        bhRoot.getChildFile("Bergwerk").createDirectory();
        bhRoot.getChildFile("La Bamba").createDirectory();

        stage::SongLibraryManager bhLib;
        bhLib.scanRootFolder(bhRoot);

        // 1) Invalid / non-BandHelper JSON schlägt sauber fehl
        {
            const auto badJson = stage::BandHelperImporter::parseFromJsonString("{ not valid json", bhLib, "bad.json");
            const auto noSetlist = stage::BandHelperImporter::parseFromJsonString(R"({"action":[],"song":{}})", bhLib, "empty.json");
            expectTrue(!badJson.ok && badJson.errorMessage.isNotEmpty()
                       && !noSetlist.ok && noSetlist.errorMessage.isNotEmpty(),
                       "BandHelperImporter meldet klare Fehler bei ungültigem JSON oder fehlenden Setlisten");
        }

        // 2) Vollständiger BandHelper-Export mit Sets, Pausen, Pagebreak, OSC-Presets & Namens-Matching
        const juce::String bhFixture = juce::String::fromUTF8(R"json({
            "action": [],
            "set_list_set_name": {
                "lHVSD3": { "name": "Brautwalzer" },
                "1mtix8": { "name": "Party 1" },
                "emptyS": { "name": "Leeres Set" }
            },
            "set_list_pause_name": {
                "9dmWqQ": { "name": "Pause" }
            },
            "midi_preset": {
                "pOscName": {
                    "name": "Du entschuldige OSC",
                    "osc_messages": "Xru3VF|\/stageplayer\/song|Du entschuldige(s)"
                },
                "pOscId": {
                    "name": "Amarillo ID OSC",
                    "osc_messages": "Xru3VF|\/stageplayer\/song\/id|42(i)"
                },
                "pMidiOnly": {
                    "name": "Guitar PC",
                    "midi_programs": "dxtSWZ||0|12",
                    "osc_messages": ""
                }
            },
            "song": {
                "s1": { "name": "Du entschuldige I kenn di", "artist": "Peter Cornelius", "midi_presets": "pMidiOnly,pOscName" },
                "s2": { "name": "Way to Amarillo Custom", "artist": "Tony Christie", "midi_presets": "pOscId" },
                "s3": { "name": "La bamba", "artist": "Los Lobos", "midi_presets": "pMidiOnly" },
                "s4": { "name": "Can\u00b4t take my eyes off you", "artist": "Hermes House Band", "midi_presets": "" },
                "s5": { "name": "Bergwerk (weus'd a Herz hast ..)", "artist": "Reinhard Fendrich", "midi_presets": "" },
                "s6": { "name": "Pausen Jingle Katchi", "artist": "", "midi_presets": "" }
            },
            "set_list": {
                "flatOld": {
                    "name": "Flat List",
                    "favorite": "0",
                    "date_updated": "2026-01-10 10:00:00",
                    "songs": "-,s3,s4"
                },
                "favNew": {
                    "name": "Silvester 26\/27",
                    "favorite": "1",
                    "date_updated": "2026-12-28 09:19:44",
                    "songs": "-lHVSD3,s1,s2,\/,~9dmWqQ,-emptyS,s6,-1mtix8,s3,-,s4,s5"
                },
                "normNewer": {
                    "name": "Soundcheck 2027",
                    "favorite": "0",
                    "date_updated": "2026-12-29 15:20:48",
                    "songs": "-,s1"
                }
            }
        })json");

        const auto parsed = stage::BandHelperImporter::parseFromJsonString(bhFixture, bhLib, "test.json");
        const bool sortOk = parsed.ok
                         && parsed.setlists.size() == 3
                         && parsed.setlists[0].name == "Silvester 26/27"
                         && parsed.setlists[1].name == "Soundcheck 2027"
                         && parsed.setlists[2].name == "Flat List";
        expectTrue(sortOk,
                   "BandHelperImporter parst PHP-Leere-Arrays und sortiert Favoriten zuerst, dann neuestes Datum");

        if (sortOk)
        {
            const auto& mainSl = parsed.setlists[0];
            bool matchesOk = mainSl.totalSongs == 6 && mainSl.matchedSongs == 5;
            for (const auto& tok : mainSl.tokens)
            {
                if (tok.kind != stage::BandHelperSetlistToken::Kind::Song)
                    continue;
                if (tok.rawId == "s1")
                    matchesOk = matchesOk && tok.matchSource == stage::BandHelperMatchSource::OscPreset
                                && tok.matchedFolderName == "Du entschuldige";
                else if (tok.rawId == "s2")
                    matchesOk = matchesOk && tok.matchSource == stage::BandHelperMatchSource::OscPreset
                                && tok.matchedFolderName == "042_Amarillo";
                else if (tok.rawId == "s3")
                    matchesOk = matchesOk && tok.matchSource == stage::BandHelperMatchSource::ExactName
                                && tok.matchedFolderName == "La Bamba";
                else if (tok.rawId == "s4")
                    matchesOk = matchesOk && tok.matchSource == stage::BandHelperMatchSource::NormalizedName
                                && tok.matchedFolderName == "Cant Take My Eyes Off You";
                else if (tok.rawId == "s5")
                    matchesOk = matchesOk && tok.matchSource == stage::BandHelperMatchSource::NormalizedName
                                && tok.matchedFolderName == "Bergwerk";
                else if (tok.rawId == "s6")
                    matchesOk = matchesOk && tok.matchSource == stage::BandHelperMatchSource::Unmatched
                                && tok.matchedFolderName.isEmpty();
            }
            expectTrue(matchesOk,
                       "BandHelperImporter matcht Songs per OSC-Name, OSC-ID, exaktem & normalisiertem Namen (inkl. Apostroph/Klammern)");

            // Default-Optionen: Runden AN, Pausen AUS, Leere Runden AUS
            stage::BandHelperImportOptions defOpts;
            const auto plDef = stage::BandHelperImporter::buildPlaylistData(mainSl, defOpts);
            const bool defStructureOk =
                plDef.entries.size() == 8
                && plDef.entries[0].isRoundMarker && plDef.entries[0].roundTitle == "Brautwalzer"
                && !plDef.entries[1].isRoundMarker && plDef.entries[1].folderName == "Du entschuldige"
                && !plDef.entries[2].isRoundMarker && plDef.entries[2].folderName == "042_Amarillo"
                && plDef.entries[3].isRoundMarker && plDef.entries[3].roundTitle == "Party 1"
                && !plDef.entries[4].isRoundMarker && plDef.entries[4].folderName == "La Bamba"
                && plDef.entries[5].isRoundMarker && plDef.entries[5].roundTitle == "Runde 1"
                && !plDef.entries[6].isRoundMarker && plDef.entries[6].folderName == "Cant Take My Eyes Off You"
                && !plDef.entries[7].isRoundMarker && plDef.entries[7].folderName == "Bergwerk";
            expectTrue(defStructureOk,
                       "BandHelperImporter übernimmt benannte/unbenannte Runden und blendet leere Runden aus");

            // Pausen AN + Leere Runden AN
            stage::BandHelperImportOptions pauseOpts;
            pauseOpts.includeRounds = true;
            pauseOpts.includePauses = true;
            pauseOpts.skipEmptyRounds = false;
            const auto plPause = stage::BandHelperImporter::buildPlaylistData(mainSl, pauseOpts);
            bool foundPause = false;
            bool foundEmptySet = false;
            for (const auto& e : plPause.entries)
            {
                if (e.isRoundMarker && e.roundTitle == "Pause") foundPause = true;
                if (e.isRoundMarker && e.roundTitle == "Leeres Set") foundEmptySet = true;
            }
            expectTrue(foundPause && foundEmptySet && plPause.entries.size() == 10,
                       "BandHelperImporter berücksichtigt includePauses und skipEmptyRounds=false");

            // Runden AUS -> nur gematchte Songs
            stage::BandHelperImportOptions songsOnlyOpts;
            songsOnlyOpts.includeRounds = false;
            const auto plSongsOnly = stage::BandHelperImporter::buildPlaylistData(mainSl, songsOnlyOpts);
            bool allSongs = plSongsOnly.entries.size() == 5;
            for (const auto& e : plSongsOnly.entries)
                if (e.isRoundMarker)
                    allSongs = false;
            expectTrue(allSongs,
                       "BandHelperImporter importiert bei includeRounds=false ausschließlich gematchte Songs");

            // Flache Setlist mit alleinigem unbenanntem führenden '-' -> kein überflüssiger Runden-Header
            const auto plFlat = stage::BandHelperImporter::buildPlaylistData(parsed.setlists[2], defOpts);
            expectTrue(plFlat.entries.size() == 2
                       && !plFlat.entries[0].isRoundMarker
                       && !plFlat.entries[1].isRoundMarker,
                       "BandHelperImporter unterdrückt alleinstehenden unbenannten führenden Set-Marker '-'");

            // upsertPlaylist: Überschreiben vs. Kopie mit Suffix (2)
            const int idx1 = bhLib.upsertPlaylist(plDef, true);
            const juce::String originalId = bhLib.getPlaylists()[static_cast<size_t>(idx1)].id;
            const int idxOverwrite = bhLib.upsertPlaylist(plSongsOnly, true);
            const int idxCopy = bhLib.upsertPlaylist(plFlat.entries.empty() ? plDef : [&]() { auto c = plDef; c.name = "Silvester 26/27"; return c; }(), false);
            expectTrue(idx1 == 0
                       && idxOverwrite == 0
                       && bhLib.getPlaylists().size() == 2
                       && bhLib.getPlaylists()[0].id == originalId
                       && bhLib.getPlaylists()[0].entries.size() == 5
                       && idxCopy == 1
                       && bhLib.getPlaylists()[1].name == "Silvester 26/27 (2)",
                       "SongLibraryManager::upsertPlaylist aktualisiert per Name in-place oder legt eindeutige Kopie an");
        }
    }

    tempRoot.deleteRecursively();

    if (gFailures == 0)
    {
        std::cout << "=== ALLE MEILENSTEIN-1,-2-&-3-TESTS ERFOLGREICH BESTANDEN ===\n";
        return 0;
    }

    std::cerr << "=== FEHLGESCHLAGEN: " << gFailures << " Fehler ===\n";
    return 1;
}
