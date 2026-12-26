#include "Core/PlaylistModel.h"
#include "Core/QrCode.h"
#include "Core/StageLightClient.h"
#include "Core/ThemePalette.h"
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

} // namespace

int main()
{
    testConfigRoundtrip();
    testPlaylistM3uPlsAndCues();
    testThemesAndQrAndUtf8();
    testStageLightMockHttp();
    testRemoteServerWebUiAndPauseEnd();
    std::cout << "WaveDeckLinuxTests finished: " << gPassed << " passed, " << gFailed << " failed.\n";
    return gFailed == 0 ? 0 : 1;
}
