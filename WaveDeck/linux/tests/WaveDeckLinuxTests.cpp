#include "Core/PlaylistModel.h"
#include "Core/QrCode.h"
#include "Core/StageLightClient.h"
#include "Core/ThemePalette.h"
#include "Core/UsbDriveService.h"
#include "Core/WaveDeckConfig.h"
#include "Net/RemoteServer.h"

#include <atomic>
#include <iostream>
#include <thread>

namespace
{

int gPassed = 0;
int gFailed = 0;

void check(bool cond, const char* name, const juce::String& detail = {})
{
    if (cond)
    {
        std::cout << "[PASS] " << name << "\n";
        ++gPassed;
    }
    else
    {
        std::cerr << "[FAIL] " << name;
        if (detail.isNotEmpty())
            std::cerr << ": " << detail;
        std::cerr << "\n";
        ++gFailed;
    }
}

void testConfigRoundtrip()
{
    wavedeck::WaveDeckConfig cfg;
    cfg.instanceNumber = 2;
    cfg.themeKey = "NeonLime";
    cfg.gainEnabled = false;
    cfg.gainDb = 3.5;
    cfg.pan = -0.35;
    cfg.eqEnabled = true;
    cfg.eqGainsDb = { { 4.0, 2.0, -1.0, 0.5, 3.0 } };
    cfg.repeatMode = 1;
    cfg.shuffleEnabled = true;
    cfg.showMixerPanel = true;
    cfg.dockShowNextTrack = false;
    cfg.dockHeroColumns = 2;
    cfg.stageLightHost = "192.168.0.10";
    cfg.stageLightPort = 8091;
    cfg.stageLightSetStartSceneId = "dmxc3_21_song_setstart";
    cfg.stageLightPauseSceneId = "dmxc3_20_song_setpause";
    cfg.stageLightTransitionSeconds = 6.5;
    cfg.volume = 0.72;

    const auto loaded = wavedeck::WaveDeckConfig::fromVar(cfg.toVar(), 2);
    check(loaded.themeKey == "NeonLime" &&
          !loaded.gainEnabled &&
          std::abs(loaded.gainDb - 3.5) < 0.001 &&
          std::abs(loaded.pan - (-0.35)) < 0.001 &&
          std::abs(loaded.eqGainsDb[0] - 4.0) < 0.001 &&
          std::abs(loaded.eqGainsDb[4] - 3.0) < 0.001 &&
          loaded.repeatMode == 1 &&
          loaded.shuffleEnabled &&
          loaded.showMixerPanel &&
          !loaded.dockShowNextTrack &&
          loaded.dockHeroColumns == 2 &&
          loaded.stageLightHost == "192.168.0.10" &&
          loaded.stageLightPort == 8091 &&
          std::abs(loaded.stageLightTransitionSeconds - 6.5) < 0.001 &&
          std::abs(loaded.volume - 0.72) < 0.001,
          "WaveDeckConfig full DSP/Dock/StageLight roundtrip");
}

void testPlaylistM3uPlsAndCues()
{
    wavedeck::PlaylistModel pl;
    wavedeck::TrackItem t1;
    t1.filePath = "/tmp/song1.flac";
    t1.artist = "Artist A";
    t1.title = "Song 1";
    t1.durationSeconds = 185.0;
    const auto c1 = t1.addCue(12.5, "Intro");
    t1.addCue(48.0, "Refrain");
    check(t1.cues.size() == 2 && std::abs(t1.getPrimaryCueSeconds() - 12.5) < 0.001 && t1.removeCueById(c1.id) && t1.cues.size() == 1,
          "TrackItem multi-cue add, sort & remove");
    pl.addTrack(t1);

    const auto tmpM3u = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("wavedeck_linux_test.m3u8");
    const bool saved = pl.saveToM3u(tmpM3u);
    wavedeck::PlaylistModel pl2;
    const bool loaded = pl2.loadPlaylist(tmpM3u, true);
    tmpM3u.deleteFile();
    check(saved && loaded && pl2.size() == 1 && pl2.get(0)->title == "Song 1" && pl2.get(0)->artist == "Artist A",
          "PlaylistModel M3U8 save & load roundtrip");

    const auto tmpPls = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("wavedeck_linux_test.pls");
    tmpPls.replaceWithText("[playlist]\nFile1=/tmp/test_a.wav\nTitle1=Test Track A\nLength1=210\nNumberOfEntries=1\n");
    wavedeck::PlaylistModel pl3;
    const bool plsLoaded = pl3.loadPlaylist(tmpPls, true);
    tmpPls.deleteFile();
    check(plsLoaded && pl3.size() == 1 && pl3.get(0)->title == "Test Track A" && std::abs(pl3.get(0)->durationSeconds - 210.0) < 0.01,
          "PlaylistModel PLS loader");
}

void testThemesAndQrAndUtf8()
{
    const auto& themes = wavedeck::getAllThemes();
    check(themes.size() == 12 &&
          juce::String(wavedeck::findThemeByKey("NeonCyan").key) == "NeonCyan" &&
          wavedeck::findThemeByKey("NeonLime").isNeonGlow &&
          !wavedeck::findThemeByKey("Cyan").isNeonGlow,
          "ThemePalette exposes 12 Studio & Neon themes");

    const auto qr = wavedeck::QrCode::encodeText("http://192.168.178.20:18401");
    check(qr.isValid() && qr.getSize() >= 21, "QrCode encodes WaveDeck remote URL");

    const auto ue = wavedeck::u8("\xc3\x9c" "BERBLENDEN");
    check(ue.length() == 11 && ue[0] == 0x00dc, "UTF-8 u8() literal helper avoids mojibake");
}

void testStageLightMockHttp()
{
    juce::StreamingSocket listener;
    if (!listener.createListener(0, "127.0.0.1"))
    {
        check(false, "StageLight mock listener bind");
        return;
    }
    const int port = listener.getBoundPort();
    std::atomic<bool> stopFlag{ false };
    std::atomic<bool> sawActivate{ false };

    std::thread server([&]
    {
        while (!stopFlag.load())
        {
            if (listener.waitUntilReady(true, 100) <= 0)
                continue;
            std::unique_ptr<juce::StreamingSocket> conn(listener.waitForNextConnection());
            if (conn == nullptr) continue;

            std::string raw;
            char buf[4096];
            while (conn->waitUntilReady(true, 300) > 0)
            {
                const int n = conn->read(buf, sizeof(buf), false);
                if (n <= 0) break;
                raw.append(buf, static_cast<size_t>(n));
                const auto hdrEnd = raw.find("\r\n\r\n");
                if (hdrEnd != std::string::npos)
                {
                    if (raw.rfind("GET ", 0) == 0) break;
                    if (raw.find("dmxc3_21_song_setstart") != std::string::npos) break;
                }
            }
            if (raw.empty()) continue;
            const juce::String req = juce::String::fromUTF8(raw.c_str(), static_cast<int>(raw.size()));

            juce::String body = "{\"ok\":true}";
            if (req.startsWith("GET /api/status"))
                body = "{\"type\":\"state_snapshot\",\"engine\":{\"running\":true}}";
            else if (req.startsWith("GET /api/scenes"))
                body = "{\"scenes\":[{\"id\":\"dmxc3_21_song_setstart\",\"name\":\"21 Song Setstart\",\"category\":\"dmxc3_song\"},{\"id\":\"dmxc3_20_song_setpause\",\"name\":\"20 Song Setpause\",\"category\":\"dmxc3_song\"}]}";
            else if (req.startsWith("POST /api/scene") && req.contains("dmxc3_21_song_setstart") && req.contains("4500"))
                sawActivate.store(true);

            const auto bodyUtf8 = body.toRawUTF8();
            const int bodyLen = static_cast<int>(std::strlen(bodyUtf8));
            juce::String resp;
            resp << "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " << bodyLen << "\r\nConnection: close\r\n\r\n" << body;
            conn->write(resp.toRawUTF8(), static_cast<int>(std::strlen(resp.toRawUTF8())));
        }
    });

    wavedeck::StageLightClient client(1500);
    const auto st = client.checkStatus("127.0.0.1", port);
    const auto sc = client.fetchScenes("127.0.0.1", port);
    const auto ac = client.activateScene("127.0.0.1", port, "dmxc3_21_song_setstart", 4500);

    stopFlag.store(true);
    listener.close();
    server.join();

    check(st.ok && sc.connected && sc.scenes.size() == 2 && ac.ok && sawActivate.load(),
          "StageLightClient mock HTTP status, scenes & activate");
}

void testRemoteServerWebUiAndPauseEnd()
{
    const juce::String html(wavedeck::RemoteServer::getWebRemoteHtml());
    check(html.contains("/api/stagelight/pause-end") &&
          html.contains("/api/stagelight/set-end") &&
          html.contains("/api/stagelight/transition?seconds=") &&
          html.contains("d${id}-sl-body"),
          "Linux RemoteServer HTML contains collapsible Pause/Set Ende section");

    wavedeck::RemoteStatusSnapshot snap;
    snap.stageLightConnected = true;
    snap.stageLightTransitionSeconds = 6.0;
    snap.stageLightSetStartScene = "dmxc3_21_song_setstart";
    snap.stageLightPauseScene = "dmxc3_20_song_setpause";
    snap.cues.push_back({ "c1", "Intro", "00:12.0", 12.0, true });
    const auto json = snap.toJsonString();
    check((json.contains("\"stageLightConnected\": true") || json.contains("\"stageLightConnected\":true")) &&
          json.contains("\"cueCount\": 1"),
          "Linux RemoteStatusSnapshot serializes StageLight & Cue fields");
}

void testPlaylistReorderAndInsert()
{
    auto makeTrack = [](const juce::String& name)
    {
        wavedeck::TrackItem t;
        t.title = name;
        t.filePath = "/tmp/" + name + ".wav";
        return t;
    };

    // 1. Single & Multi moveIndicesToIndex + currentIndex tracking
    {
        wavedeck::PlaylistModel pm;
        for (const char* name : { "A", "B", "C", "D", "E" })
            pm.addTrack(makeTrack(name));

        // Nicht zusammenhängend {0(A), 3(D)} vor Index 2(C) -> {B, A, D, C, E}
        auto r1 = pm.moveIndicesToIndex({ 0, 3 }, 2, 2); // current=C(2) -> 3
        check(r1.changed && r1.newStartIndex == 1 && r1.movedCount == 2 && r1.newCurrentIndex == 3
                  && pm.get(0)->title == "B" && pm.get(1)->title == "A"
                  && pm.get(2)->title == "D" && pm.get(3)->title == "C" && pm.get(4)->title == "E",
              "moveIndicesToIndex moves non-contiguous multi-selection and tracks currentIndex");

        // No-op check
        auto rNoOp = pm.moveIndicesToIndex({ 1, 2 }, 3, 3);
        check(!rNoOp.changed && rNoOp.newStartIndex == 1,
              "moveIndicesToIndex detects no-op move");

        // moveIndicesByOffset up & boundary clamp
        auto rUp = pm.moveIndicesByOffset({ 0, 2 }, -1, 3); // B(0) clamped, D(2)->1
        check(rUp.changed && rUp.newCurrentIndex == 3
                  && pm.get(0)->title == "B" && pm.get(1)->title == "D" && pm.get(2)->title == "A",
              "moveIndicesByOffset moves up and clamps at top boundary");

        // moveIndicesByOffset down
        auto rDown = pm.moveIndicesByOffset({ 1, 3 }, +1, 3); // {D(1), C(3)} -> {2, 4}
        check(rDown.changed && rDown.newCurrentIndex == 4
                  && pm.get(2)->title == "D" && pm.get(4)->title == "C",
              "moveIndicesByOffset moves non-contiguous selection down and tracks currentIndex");

        // moveIndicesToTop & moveIndicesToBottom
        auto rTop = pm.moveIndicesToTop({ 4 }, 4); // C -> 0
        check(rTop.changed && rTop.newStartIndex == 0 && rTop.newCurrentIndex == 0 && pm.get(0)->title == "C",
              "moveIndicesToTop moves track to index 0");
        auto rBot = pm.moveIndicesToBottom({ 0 }, 0); // C -> 4
        check(rBot.changed && rBot.newStartIndex == 4 && rBot.newCurrentIndex == 4 && pm.get(4)->title == "C",
              "moveIndicesToBottom moves track to end");

        // moveIndicesAfterReference (Als Nächstes einreihen)
        auto rNext = pm.moveIndicesAfterReference({ 3 }, 0, 0);
        check(rNext.changed && rNext.newStartIndex == 1 && rNext.newCurrentIndex == 0,
              "moveIndicesAfterReference queues selection right after current track");

        // removeIndices
        int cur = 2;
        const int rem = pm.removeIndices({ 0, 2 }, cur);
        check(rem == 2 && cur == -1 && pm.size() == 3,
              "removeIndices removes multiple items and resets removed currentIndex");
        cur = 2;
        const int rem2 = pm.removeIndices({ 0 }, cur);
        check(rem2 == 1 && cur == 1 && pm.size() == 2,
              "removeIndices shifts currentIndex down when earlier track removed");
    }

    // 2. insertFilesAt (Audio-Datei, Ordner, M3U an exakter Drop-Position)
    {
        const auto tmp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("wavedeck_dnd_test_" + juce::String(juce::Random::getSystemRandom().nextInt(999999)));
        tmp.deleteRecursively();
        tmp.createDirectory();
        const auto subDir = tmp.getChildFile("sub");
        subDir.createDirectory();
        const auto f1 = tmp.getChildFile("Alpha.wav"); f1.replaceWithText("x");
        const auto f2 = subDir.getChildFile("Beta.flac"); f2.replaceWithText("x");
        const auto f3 = tmp.getChildFile("Gamma.mp3"); f3.replaceWithText("x");
        const auto m3u = tmp.getChildFile("extra.m3u");
        m3u.replaceWithText("#EXTM3U\n#EXTINF:123,Artist - Gamma\nGamma.mp3\n");

        wavedeck::PlaylistModel pm;
        pm.addTrack(makeTrack("Start"));
        pm.addTrack(makeTrack("End"));
        int cur = 1; // "End"
        juce::Array<juce::File> dropList;
        dropList.add(f1);
        dropList.add(subDir);
        dropList.add(m3u);
        const int inserted = pm.insertFilesAt(1, dropList, cur);
        check(inserted == 3 && cur == 4 && pm.size() == 5
                  && pm.get(0)->title == "Start"
                  && pm.get(1)->title == "Alpha"
                  && pm.get(2)->title == "Beta"
                  && pm.get(3)->title == "Gamma"
                  && pm.get(3)->artist == "Artist"
                  && pm.get(4)->title == "End",
              "insertFilesAt inserts audio files, directory contents, and m3u tracks at exact drop index");
        tmp.deleteRecursively();
    }
}

void testUsbDriveServiceAndAliases()
{
    // 1. /proc/mounts Parsing inkl. Oktal-Escaping & Filterung
    const std::string fakeMounts =
        "/dev/sda1 / ext4 rw 0 0\n"
        "tmpfs /media/tmp tmpfs rw 0 0\n"
        "/dev/sdc1 /media/anton/Prinzengarde\\0402027 vfat rw 0 0\n"
        "/dev/sdd1 /run/media/anton/INTENSO exfat rw 0 0\n"
        "/dev/sdd1 /run/media/anton/INTENSO exfat rw 0 0\n";
    const auto parsed = wavedeck::UsbDriveService::parseProcMountsText(fakeMounts, false);
    check(parsed.size() == 2
              && parsed[0].mountPath == "/media/anton/Prinzengarde 2027"
              && parsed[0].deviceNode == "/dev/sdc1"
              && parsed[1].mountPath == "/run/media/anton/INTENSO",
          "UsbDriveService parses /proc/mounts with octal unescaping, filters tmpfs/root and deduplicates");

    // 2. udev \xHH Unescaping & DisplayName
    check(wavedeck::UsbDriveService::unescapeUdevHex("Garde\\x20Show\\x21") == "Garde Show!",
          "UsbDriveService unescapes udev hex labels");

    wavedeck::UsbDriveInfo d;
    d.mountPath = "/media/anton/INTENSO";
    d.volumeLabel = "INTENSO";
    check(d.getDisplayName() == "INTENSO", "UsbDriveInfo uses volumeLabel when no alias set");
    d.alias = "Funkenmariechen";
    check(d.getDisplayName() == "Funkenmariechen", "UsbDriveInfo prefers alias over volumeLabel");

    // 3. WaveDeckConfig usbAliases round-trip
    wavedeck::WaveDeckConfig cfg;
    cfg.usbAliases["uuid:1234-ABCD"] = "Prinzengarde";
    cfg.usbAliases["uuid:5678-EF01"] = "Elferrat";
    const auto loaded = wavedeck::WaveDeckConfig::fromVar(cfg.toVar(), 1);
    check(loaded.usbAliases.size() == 2
              && loaded.usbAliases.at("uuid:1234-ABCD") == "Prinzengarde"
              && loaded.usbAliases.at("uuid:5678-EF01") == "Elferrat",
          "WaveDeckConfig round-trips usbAliases");

    // 4. Media scan, findAffectedPlaylistIndices & copyStickTracksToCache
    const auto tmp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("wavedeck_usb_test_" + juce::String(juce::Random::getSystemRandom().nextInt(999999)));
    tmp.deleteRecursively();
    const auto stickDir = tmp.getChildFile("stick");
    const auto cacheDir = tmp.getChildFile("cache");
    const auto subDir = stickDir.getChildFile("Einmarsch");
    const auto trashDir = stickDir.getChildFile(".Trash-1000");
    subDir.createDirectory();
    trashDir.createDirectory();
    const auto a1 = stickDir.getChildFile("01_Walzer.mp3"); a1.replaceWithText("mp3data1");
    const auto a2 = subDir.getChildFile("02_Show.wav"); a2.replaceWithText("wavdata2");
    const auto plFile = stickDir.getChildFile("show.m3u"); plFile.replaceWithText("#EXTM3U\n");
    trashDir.getChildFile("deleted.mp3").replaceWithText("trash");

    int audioCnt = 0;
    int plCnt = 0;
    wavedeck::UsbDriveService::scanDriveMediaCounts(stickDir, audioCnt, plCnt, nullptr);
    check(audioCnt == 2 && plCnt == 1,
          "scanDriveMediaCounts counts audio/playlists recursively and ignores .Trash dirs");

    wavedeck::PlaylistModel pm;
    pm.addFile(a1);
    pm.addFile(juce::File("/home/user/other.wav"));
    pm.addFile(a2);
    const auto affected = wavedeck::UsbDriveService::findAffectedPlaylistIndices(pm, stickDir.getFullPathName());
    check(affected.size() == 2 && affected[0] == 0 && affected[1] == 2,
          "findAffectedPlaylistIndices detects playlist tracks residing on USB mount");

    wavedeck::UsbDriveInfo copyInfo;
    copyInfo.id = "uuid:TEST";
    copyInfo.mountPath = stickDir.getFullPathName();
    copyInfo.alias = "Garde Mix";
    const auto copyRes = wavedeck::UsbDriveService::copyStickTracksToCache(copyInfo, cacheDir);
    check(copyRes.ok
              && copyRes.copiedAudioFiles.size() == 2
              && copyRes.originalToCachedPath.count(a1.getFullPathName()) == 1
              && copyRes.originalToCachedPath.count(a2.getFullPathName()) == 1
              && juce::File(copyRes.originalToCachedPath.at(a1.getFullPathName())).existsAsFile()
              && juce::File(copyRes.originalToCachedPath.at(a2.getFullPathName())).existsAsFile(),
          "copyStickTracksToCache copies audio files and maps original paths to cached copies");

    tmp.deleteRecursively();
}

} // namespace

int main()
{
    testConfigRoundtrip();
    testPlaylistM3uPlsAndCues();
    testPlaylistReorderAndInsert();
    testUsbDriveServiceAndAliases();
    testThemesAndQrAndUtf8();
    testStageLightMockHttp();
    testRemoteServerWebUiAndPauseEnd();
    std::cout << "WaveDeckLinuxTests finished: " << gPassed << " passed, " << gFailed << " failed.\n";
    return gFailed == 0 ? 0 : 1;
}
