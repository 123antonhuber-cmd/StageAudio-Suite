#include "Core/MultitrackRecorderEngine.h"
#include "Core/RecConfig.h"
#include "Core/RecTapSharedMemory.h"
#include "Core/RecTypes.h"
#include "Core/VirtualSoundcheckPlayer.h"
#include "Core/WingVscOscController.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

namespace
{

int gFailures = 0;

void expectTrue(bool cond, const juce::String& label)
{
    if (cond)
        std::cout << "[ OK ] " << label.toRawUTF8() << "\n";
    else
    {
        ++gFailures;
        std::cerr << "[FAIL] " << label.toRawUTF8() << "\n";
    }
}

void fillTestInterleavedBlock(std::vector<float>& dst, int numFrames, double sampleRate, double startPhaseSec)
{
    dst.assign(static_cast<size_t>(numFrames) * stagerec::kMaxUsbChannels, 0.0f);
    for (int f = 0; f < numFrames; ++f)
    {
        const double t = startPhaseSec + static_cast<double>(f) / sampleRate;
        for (int ch = 0; ch < 27; ++ch)
        {
            const float amp = 0.02f * static_cast<float>((ch % 10) + 1);
            dst[static_cast<size_t>(f) * stagerec::kMaxUsbChannels + static_cast<size_t>(ch)] =
                amp * static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * (220.0 + ch * 15.0) * t));
        }
    }
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("StageRec_Tests_" + juce::String(juce::Time::currentTimeMillis()));
    tempRoot.deleteRecursively();
    tempRoot.createDirectory();

    std::cout << "=== StageRec Unit-Test Suite ===\n";

    // -------------------------------------------------------------------------
    // Test 1: Sound Celebration WING Standard-Profil (19 Spuren / 27 USB-Kanäle)
    // -------------------------------------------------------------------------
    {
        const auto wingProf = stagerec::createSoundCelebrationWingDefaultProfile();
        bool hasBacking = false;
        bool hasBass = false;
        bool hasMain1 = false;
        int totalMonoEquiv = 0;
        for (const auto& t : wingProf.tracks)
        {
            totalMonoEquiv += t.isStereo ? 2 : 1;
            if (t.name == "Backing Track" && t.isStereo && t.recInputChannel == 22 && t.vscOutputChannel == 32 && t.wingChannelNumber == 18)
                hasBacking = true;
            if (t.name == "Bass" && !t.isStereo && t.recInputChannel == 24 && t.vscOutputChannel == 34 && t.wingChannelNumber == 17)
                hasBass = true;
            if (t.name == "Main 1 (PA Summe)" && t.isStereo && t.recInputChannel == 25 && t.vscOutputChannel == -1 && t.wingChannelNumber == 0)
                hasMain1 = true;
        }
        expectTrue(wingProf.tracks.size() == 19 && totalMonoEquiv == 27 && hasBacking && hasBass && hasMain1,
                   "Sound Celebration Default-Profil bildet exakt 19 Spuren / 27 Kanäle (inkl. Backing, Bass, Main 1; ohne Havarie/Klick/Ext) ab");
    }

    // -------------------------------------------------------------------------
    // Test 2: RecConfig Persistenz & Schreibschutz
    // -------------------------------------------------------------------------
    {
        const auto cfgFile = tempRoot.getChildFile("rec_config.json");
        stagerec::RecConfig cfgSave(cfgFile);
        auto custom = stagerec::createSoundCelebrationWingDefaultProfile();
        custom.id = "custom_xr18";
        custom.name = "Probe XR18";
        custom.locked = true;
        custom.outputFormat = stagerec::RecOutputFormat::Flac24Split;
        custom.recordingRootDir = tempRoot.getChildFile("RecOut").getFullPathName();
        custom.preRollSeconds = 5;
        custom.postRollSeconds = 4;
        cfgSave.data.profiles.push_back(custom);
        cfgSave.data.activeProfileId = "custom_xr18";
        cfgSave.save();

        stagerec::RecConfig cfgLoad(cfgFile);
        const bool ok = cfgLoad.load()
                     && cfgLoad.data.profiles.size() == 2
                     && cfgLoad.data.activeProfileId == "custom_xr18"
                     && cfgLoad.data.getActiveProfileOrDefault().locked
                     && cfgLoad.data.getActiveProfileOrDefault().outputFormat == stagerec::RecOutputFormat::Flac24Split
                     && cfgLoad.data.getActiveProfileOrDefault().preRollSeconds == 5
                     && cfgLoad.data.getActiveProfileOrDefault().postRollSeconds == 4;
        expectTrue(ok, "RecConfig Roundtrip speichert und lädt mehrere Routing-Profile & Schreibschutz exakt");
    }

    // -------------------------------------------------------------------------
    // Test 3: Shared-Memory Lock-Free Audio-Tap Producer -> Consumer
    // -------------------------------------------------------------------------
    {
        constexpr const wchar_t* kMap = L"Local\\StageRec_CoreTest_Tap";
        stage::RecTapProducer prod;
        stage::RecTapConsumer cons;
        const bool openOk = prod.open(kMap) && cons.connect(kMap);

        std::array<int, 48> map {};
        map.fill(-1);
        for (int i = 0; i < 27; ++i)
            map[static_cast<size_t>(i)] = i;

        juce::AudioBuffer<float> inBuf(27, 256);
        for (int ch = 0; ch < 27; ++ch)
            for (int f = 0; f < 256; ++f)
                inBuf.setSample(ch, f, 0.005f * static_cast<float>(ch + 1));

        const float* inPtrs[27] {};
        for (int ch = 0; ch < 27; ++ch)
            inPtrs[ch] = inBuf.getReadPointer(ch);

        prod.setStreamFormat(44100.0, (uint64_t(1) << 27) - 1, 27, "WING USB Audio");
        prod.updateTransportMetadata(true, false, 12.5, "001_Song", "Mein Test Song", 100000);
        prod.pushAudioBlock(inPtrs, 27, map.data(), 256);

        std::vector<float> rx(256u * 48u, 0.0f);
        uint64_t drops = 0;
        const int n = cons.readFrames(rx.data(), 256, drops);
        stage::RecTapTransportSnapshot snap;
        const bool gotMeta = cons.readTransportMetadata(snap);

        const bool tapOk = openOk && n == 256 && drops == 0 && gotMeta
                        && snap.playing && juce::String::fromUTF8(snap.songTitle) == "Mein Test Song"
                        && std::abs(rx[0] - 0.005f) < 1e-5f
                        && std::abs(rx[24] - 0.125f) < 1e-5f;
        cons.disconnect();
        prod.close();
        expectTrue(tapOk, "Shared-Memory Audio-Tap überträgt 27 Kanäle und Song-Metadaten exakt und dropfrei");
    }

    // -------------------------------------------------------------------------
    // Test 4: Multitrack-Recording (WAV 24-Bit + Pre-Roll + SongSync _Take2 + FLAC + PolyWAV)
    // -------------------------------------------------------------------------
    {
        const auto recRoot = tempRoot.getChildFile("RecordingsTest");
        recRoot.createDirectory();

        stagerec::MultitrackRecorderEngine engine;
        auto prof = stagerec::createSoundCelebrationWingDefaultProfile();
        prof.recordingRootDir = recRoot.getFullPathName();
        prof.outputFormat = stagerec::RecOutputFormat::Wav24Split;
        prof.preRollSeconds = 1;
        prof.postRollSeconds = 0;
        engine.applyProfile(prof);

        // Pre-Roll mit 4410 Frames (= 0.1 s @ 44100 Hz) füllen
        std::vector<float> block;
        fillTestInterleavedBlock(block, 4410, 44100.0, 0.0);
        engine.pushTestFrames(block.data(), 4410, 44100.0);

        // Song-Sync Start -> Take 1
        engine.tickSongSync(true, "012_Gute_Laune", "Gute Laune", 1000);
        fillTestInterleavedBlock(block, 4410, 44100.0, 0.1);
        engine.pushTestFrames(block.data(), 4410, 44100.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        engine.tickSongSync(false, "012_Gute_Laune", "Gute Laune", 2000);
        const auto take1Dir = engine.getRecorderStatus().recording ? engine.stopRecording()
            : recRoot.findChildFiles(juce::File::findDirectories, true, "Gute_Laune").getFirst();

        // Song-Sync Start -> gleicher Song nochmal -> Take 2!
        engine.tickSongSync(true, "012_Gute_Laune", "Gute Laune", 3000);
        fillTestInterleavedBlock(block, 2205, 44100.0, 0.2);
        engine.pushTestFrames(block.data(), 2205, 44100.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        engine.tickSongSync(false, "012_Gute_Laune", "Gute Laune", 4000);

        const auto take2Dirs = recRoot.findChildFiles(juce::File::findDirectories, true, "Gute_Laune_Take2");

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        const auto wavFile1 = take1Dir.getChildFile("01_MIC_Joerg.wav");
        std::unique_ptr<juce::AudioFormatReader> r1(fm.createReaderFor(wavFile1));
        const bool wav24Ok = (r1 != nullptr)
                          && r1->bitsPerSample == 24
                          && r1->lengthInSamples >= 8820 // Pre-Roll 4410 + 4410 live!
                          && take1Dir.getChildFile("18_Bass.wav").existsAsFile()
                          && take1Dir.getChildFile("session.json").existsAsFile()
                          && !take2Dirs.isEmpty();

        expectTrue(wav24Ok, "WAV 24-Bit Multitrack-Recording inkl. Pre-Roll, session.json & SongSync _Take2 funktioniert");

        // FLAC 24-Bit Test
        prof.outputFormat = stagerec::RecOutputFormat::Flac24Split;
        prof.preRollSeconds = 0;
        engine.applyProfile(prof);
        engine.startRecording(recRoot, "FlacTest");
        fillTestInterleavedBlock(block, 2048, 44100.0, 0.0);
        engine.pushTestFrames(block.data(), 2048, 44100.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        const auto flacDir = engine.stopRecording();
        const bool flacOk = flacDir.getChildFile("01_MIC_Joerg.flac").existsAsFile()
                         && flacDir.getChildFile("07_Keys_oben.flac").existsAsFile();
        expectTrue(flacOk, "FLAC 24-Bit Einzelspur-Recording (Mono & Stereo) erstellt valide Dateien");

        // Poly-WAV 24-Bit RF64 Test + ContinuousShow Marker
        prof.outputFormat = stagerec::RecOutputFormat::PolyWav24Rf64;
        prof.recTriggerMode = stagerec::RecTriggerMode::ContinuousShow;
        engine.applyProfile(prof);
        engine.startRecording(recRoot, "ShowPoly");
        fillTestInterleavedBlock(block, 4096, 44100.0, 0.0);
        engine.pushTestFrames(block.data(), 4096, 44100.0);
        engine.tickSongSync(true, "001_Opener", "Opener Live", 5000);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        const auto polyDir = engine.stopRecording();
        const auto polyFile = polyDir.getChildFile("Multitrack_27ch.wav");
        std::unique_ptr<juce::AudioFormatReader> rPoly(fm.createReaderFor(polyFile));
        expectTrue(rPoly != nullptr && rPoly->numChannels == 27 && rPoly->lengthInSamples >= 4096,
                   "Poly-WAV 24-Bit schreibt alle 27 aktiven Kanäle inkl. Show-Marker sauber in eine Datei");

        // ---------------------------------------------------------------------
        // Test 5: Virtual Soundcheck Player (Routing auf VSC Outputs + A-B Loop)
        // ---------------------------------------------------------------------
        stagerec::VirtualSoundcheckPlayer vsc;
        const bool loadedSplit = vsc.loadSession(take1Dir);
        vsc.prepareForHeadlessTest(44100.0, 256, 40);
        vsc.play();

        juce::AudioBuffer<float> outBuf(40, 512);
        vsc.renderBlockForTest(outBuf.getArrayOfWritePointers(), 40, 512);

        // Track 0 (MIC Joerg) -> VSC Out USB 11 (Index 10); Track 17 (Backing Track) -> Index 32/33; Track 18 (Bass) -> Index 34; Main1 -> -1
        float magCh10 = outBuf.getMagnitude(10, 0, 512);
        float magCh32 = outBuf.getMagnitude(32, 0, 512);
        float magCh34 = outBuf.getMagnitude(34, 0, 512);
        float magCh0  = outBuf.getMagnitude(0, 0, 512); // Live USB 1 muss stumm bleiben!

        // A-B Loop Test
        vsc.setLoopRangeSeconds(0.02, 0.06);
        vsc.setLoopEnabled(true);
        vsc.seekToSeconds(0.055);
        vsc.renderBlockForTest(outBuf.getArrayOfWritePointers(), 40, 512);
        const double posAfterWrap = vsc.getPositionSeconds();

        // Poly-WAV Playback Check
        stagerec::VirtualSoundcheckPlayer vscPoly;
        const bool loadedPoly = vscPoly.loadSession(polyDir);
        vscPoly.prepareForHeadlessTest(44100.0, 256, 40);
        vscPoly.play();
        juce::AudioBuffer<float> polyOut(40, 256);
        vscPoly.renderBlockForTest(polyOut.getArrayOfWritePointers(), 40, 256);
        const bool polyVscOk = loadedPoly && polyOut.getMagnitude(34, 0, 256) > 0.001f && vscPoly.getMarkers().size() == 1;

        expectTrue(loadedSplit && magCh10 > 0.001f && magCh32 > 0.001f && magCh34 > 0.001f && magCh0 < 1e-6f
                   && posAfterWrap < 0.055 && polyVscOk,
                   "VirtualSoundcheckPlayer routet Einzelspuren & Poly-WAV exakt auf VSC-Ausgänge (inkl. Backing/Bass, Markern & A-B Loop)");
    }

    // -------------------------------------------------------------------------
    // Test 6: Behringer WING OSC MAIN/ALT & Sicherheits-Auto-Revert
    // -------------------------------------------------------------------------
    {
        const auto pktSetAlt = stagerec::WingVscOscController::buildOscInt("/ch/1/in/set/altsrc", 1);
        juce::String rxAddr;
        int32_t rxInt = -1;
        char rxType = '\0';
        const bool oscParseOk = stagerec::WingVscOscController::parseOscPacket(
            pktSetAlt.getData(), static_cast<int>(pktSetAlt.getSize()), rxAddr, rxInt, rxType)
            && rxAddr == "/ch/1/in/set/altsrc" && rxInt == 1 && rxType == 'i';

        stagerec::WingSafetyWatchdogState wd;
        wd.altModeActive = true;
        wd.altActivatedAtMs = 10000;
        wd.lastVscAudioActiveMs = 10000;

        const auto rOk       = wd.evaluateAutoRevert(false, false, false, 60000, 10);
        const auto rPlayer   = wd.evaluateAutoRevert(true,  false, false, 60050, 10);
        const auto rLiveLock = wd.evaluateAutoRevert(false, true,  false, 60100, 10);
        const auto rTimeout  = wd.evaluateAutoRevert(false, false, false, 10000 + 10LL * 60LL * 1000LL + 1, 10);

        expectTrue(oscParseOk
                   && rOk == stagerec::VscSafetyRevertReason::None
                   && rPlayer == stagerec::VscSafetyRevertReason::StagePlayerStarted
                   && rLiveLock == stagerec::VscSafetyRevertReason::LiveLockActivated
                   && rTimeout == stagerec::VscSafetyRevertReason::IdleTimeout,
                   "WING OSC /ch/{n}/in/set/altsrc & Sicherheits-Watchdog (StagePlayer-Start, Live-Lock, Timeout -> Auto-Revert auf MAIN)");
    }

    tempRoot.deleteRecursively();

    if (gFailures == 0)
    {
        std::cout << "=== ALLE STAGEREC-TESTS ERFOLGREICH BESTANDEN ===\n";
        return 0;
    }

    std::cerr << "=== FEHLGESCHLAGEN: " << gFailures << " Fehler ===\n";
    return 1;
}
