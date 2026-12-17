#include "Util/PlatformWin32.h"
#include "Dmx/DmxEngine.h"
#include "Dmx/Fx5HidDriver.h"
#include "Dmx/GammaLut.h"
#include "Dmx/PatchModel.h"
#include "Engine/BeatClock.h"
#include "Engine/DmxControl3Importer.h"
#include "Engine/LayerController.h"
#include "Engine/SceneEngine.h"
#include "Midi/MidiInputManager.h"
#include "Util/BackupManager.h"
#include "Util/Json.h"
#include "Web/HttpWsServer.h"
#include "Web/QrCodeGenerator.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace
{

bool expect(bool condition, const std::string& label, int& failures)
{
    if (condition)
    {
        std::cout << "[PASS] " << label << std::endl;
        return true;
    }
    std::cout << "[FAIL] " << label << std::endl;
    ++failures;
    return false;
}

fs::path findRepoRoot()
{
    fs::path dir = fs::current_path();
    for (int i = 0; i < 4; ++i)
    {
        if (fs::exists(dir / "config" / "patch.json"))
            return dir;
        if (!dir.has_parent_path())
            break;
        dir = dir.parent_path();
    }
    return fs::current_path();
}

} // namespace

int main()
{
    int failures = 0;

    // 1. Util::Json round-trip & escapes
    {
        stagelight::util::Json parsed;
        std::string err;
        const std::string raw = R"({"name":"Stage\"Light","num":42.5,"ok":true,"arr":[1,2,3],"nil":null})";
        expect(stagelight::util::Json::parse(raw, parsed, &err), "JSON parse basic object", failures);
        expect(parsed.getString("name") == "Stage\"Light", "JSON unescape quote", failures);
        expect(parsed.getNumber("num") == 42.5, "JSON parse double", failures);
        expect(parsed.getBool("ok") == true, "JSON parse bool", failures);
        expect(parsed.at("arr").asArray().size() == 3, "JSON parse array", failures);
        expect(parsed.at("nil").isNull(), "JSON parse null", failures);

        stagelight::util::Json reparsed;
        expect(stagelight::util::Json::parse(parsed.dump(), reparsed, &err), "JSON dump & reparse", failures);
        expect(reparsed.getString("name") == "Stage\"Light", "JSON round-trip string", failures);
    }

    // 2. Gamma 2.2 LUT
    {
        stagelight::dmx::GammaLut lut(2.2);
        expect(lut.applyByte(0, true) == 0, "Gamma LUT: 0 -> 0", failures);
        expect(lut.applyByte(255, true) == 255, "Gamma LUT: 255 -> 255", failures);
        const uint8_t mid = lut.applyByte(128, true);
        expect(mid >= 53 && mid <= 58, "Gamma LUT: 128 -> ~56", failures);
        expect(lut.applyNormalized(0.5, false) == 128, "Gamma LUT linear bypass: 0.5 -> 128", failures);

        bool monotonic = true;
        for (int i = 1; i <= 255; ++i)
        {
            if (lut.applyByte(static_cast<uint8_t>(i), true) < lut.applyByte(static_cast<uint8_t>(i - 1), true))
            {
                monotonic = false;
                break;
            }
        }
        expect(monotonic, "Gamma LUT monotonic non-decreasing", failures);
    }

    // 3. Load actual config/app_config.json & config/patch.json (8x 5ch 1..40, 2x 4ch 49..56)
    const fs::path root = findRepoRoot();
    stagelight::dmx::AppConfig appCfg;
    stagelight::dmx::PatchModel patch;
    {
        std::string err;
        expect(stagelight::dmx::AppConfig::loadFromFile(root / "config" / "app_config.json", appCfg, &err),
               "Load config/app_config.json", failures);
        expect(appCfg.port == 8090, "AppConfig port == 8090", failures);
        expect(appCfg.targetFps == 40, "AppConfig targetFps == 40", failures);

        expect(patch.loadFromFile(root / "config" / "patch.json", &err), "Load config/patch.json", failures);
        expect(patch.isConfirmed(), "PatchModel confirmed == true", failures);
        expect(!patch.hasOverlaps(), "PatchModel has zero DMX channel overlaps", failures);
        expect(patch.fixtures().size() == 10, "PatchModel has 10 fixtures (8 PAR + 2 Front)", failures);

        const int par1 = patch.findFixtureIndex("par_1");
        const int par8 = patch.findFixtureIndex("par_8");
        const int fr1 = patch.findFixtureIndex("front_1");
        const int fr2 = patch.findFixtureIndex("front_2");
        expect(par1 >= 0 && patch.fixtures()[static_cast<size_t>(par1)].startAddress == 1 &&
                   patch.fixtures()[static_cast<size_t>(par1)].endAddress() == 5,
               "PAR 1 covers DMX 1..5", failures);
        expect(par8 >= 0 && patch.fixtures()[static_cast<size_t>(par8)].startAddress == 36 &&
                   patch.fixtures()[static_cast<size_t>(par8)].endAddress() == 40,
               "PAR 8 covers DMX 36..40", failures);
        expect(fr1 >= 0 && patch.fixtures()[static_cast<size_t>(fr1)].startAddress == 49 &&
                   patch.fixtures()[static_cast<size_t>(fr1)].endAddress() == 52,
               "Front 1 covers DMX 49..52", failures);
        expect(fr2 >= 0 && patch.fixtures()[static_cast<size_t>(fr2)].startAddress == 53 &&
                   patch.fixtures()[static_cast<size_t>(fr2)].endAddress() == 56,
               "Front 2 covers DMX 53..56", failures);

        // Verify DMX channel byte mapping + Gamma 2.2 + Blackout
        std::vector<stagelight::dmx::FixtureState> states(patch.fixtures().size());
        states[static_cast<size_t>(par1)].r = 1.0;
        states[static_cast<size_t>(par1)].g = 0.5;
        states[static_cast<size_t>(par1)].b = 0.0;
        states[static_cast<size_t>(par1)].dimmer = 1.0;
        states[static_cast<size_t>(par1)].strobe = 0.5;

        states[static_cast<size_t>(fr1)].cw = 0.0;
        states[static_cast<size_t>(fr1)].ww = 0.5;
        states[static_cast<size_t>(fr1)].amber = 1.0;
        states[static_cast<size_t>(fr1)].dimmer = 1.0;

        std::array<int16_t, stagelight::dmx::kDmxUniverseSize> rawOverrides;
        rawOverrides.fill(-1);
        std::array<uint8_t, stagelight::dmx::kDmxUniverseSize> uni {};
        stagelight::dmx::GammaLut lut(2.2);

        patch.renderUniverse(states, lut, true, false, false, 1.0, 1.0, rawOverrides, uni);
        expect(uni[0] == 255, "PAR 1 Ch1 (Red 1.0) == 255", failures);
        expect(uni[1] >= 54 && uni[1] <= 57, "PAR 1 Ch2 (Green 0.5, Gamma 2.2) == ~55", failures);
        expect(uni[2] == 0, "PAR 1 Ch3 (Blue 0.0) == 0", failures);
        expect(uni[3] == 255, "PAR 1 Ch4 (Dimmer 1.0) == 255", failures);
        expect(uni[4] == 128, "PAR 1 Ch5 (Strobe 0.5 linear) == 128", failures);

        expect(uni[48] == 0, "Front 1 Ch49 (CW 0.0) == 0", failures);
        expect(uni[49] >= 54 && uni[49] <= 57, "Front 1 Ch50 (WW 0.5, Gamma 2.2) == ~55", failures);
        expect(uni[50] == 255, "Front 1 Ch51 (Amber 1.0) == 255", failures);
        expect(uni[51] == 255, "Front 1 Ch52 (Dimmer 1.0) == 255", failures);

        // Layer masters must scale the hardware DMX dimmer channel while preserving full color mix
        states[static_cast<size_t>(fr1)].cw = 0.25;
        states[static_cast<size_t>(fr1)].ww = 1.0;
        states[static_cast<size_t>(fr1)].amber = 0.35;
        states[static_cast<size_t>(fr1)].dimmer = 1.0;
        patch.renderUniverse(states, lut, true, false, false, 0.5, 0.5, rawOverrides, uni);
        expect(uni[0] == 255, "PAR 1 Ch1 (Red 1.0) stays 255 at masterBacklight=0.5", failures);
        expect(uni[3] >= 54 && uni[3] <= 57, "PAR 1 Ch4 (Dimmer) scales to ~55 at masterBacklight=0.5", failures);
        expect(uni[49] == 255, "Front 1 Ch50 (WW 1.0) stays 255 at masterFront=0.5", failures);
        expect(uni[51] >= 54 && uni[51] <= 57, "Front 1 Ch52 (Dimmer) scales to ~55 at masterFront=0.5", failures);

        // Backlight blackout zeroes ONLY backlight while keeping front intact
        patch.renderUniverse(states, lut, true, false, true, 1.0, 1.0, rawOverrides, uni);
        expect(uni[0] == 0 && uni[3] == 0, "Backlight blackout zeroes PAR 1 channels", failures);
        expect(uni[49] == 255 && uni[51] == 255, "Backlight blackout leaves Front 1 completely intact", failures);

        // Global Blackout clears everything to 0
        patch.renderUniverse(states, lut, true, true, false, 1.0, 1.0, rawOverrides, uni);
        expect(uni[0] == 0 && uni[3] == 0 && uni[50] == 0 && uni[51] == 0, "Blackout zeroes all DMX channels", failures);
    }

    // 4. FX5 HID packet builders
    {
        const auto modePkt = stagelight::dmx::Fx5HidDriver::buildModePacket(2);
        expect(modePkt[0] == 0x00 && modePkt[1] == 16 && modePkt[2] == 2 && modePkt[33] == 0,
               "FX5 Mode 2 packet format [0x00, 16, 2, 0...]", failures);

        std::array<uint8_t, stagelight::dmx::kDmxUniverseSize> testUni {};
        testUni[0] = 0xAA;
        testUni[31] = 0x55;
        testUni[32] = 0x77;
        testUni[48] = 0x99;

        const auto blk0 = stagelight::dmx::Fx5HidDriver::buildDmxBlockPacket(0, testUni);
        const auto blk1 = stagelight::dmx::Fx5HidDriver::buildDmxBlockPacket(1, testUni);
        expect(blk0[0] == 0x00 && blk0[1] == 0 && blk0[2] == 0xAA && blk0[33] == 0x55,
               "FX5 DMX Block 0 maps Ch 1..32", failures);
        expect(blk1[0] == 0x00 && blk1[1] == 1 && blk1[2] == 0x77 && blk1[18] == 0x99,
               "FX5 DMX Block 1 maps Ch 33..64", failures);
    }

    // 5. RFC 6455 Sec-WebSocket-Accept vector
    {
        const std::string accept = stagelight::web::HttpWsServer::computeWebSocketAccept("dGhlIHNhbXBsZSBub25jZQ==");
        expect(accept == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", "RFC 6455 Sec-WebSocket-Accept SHA-1/Base64 vector", failures);
    }

    // 6. Winsock2 + DmxEngine 40 Hz render loop sanity
    {
#ifdef _WIN32
        WSADATA wsa {};
        const int wsaRc = WSAStartup(MAKEWORD(2, 2), &wsa);
        expect(wsaRc == 0, "Winsock2 WSAStartup(2.2) succeeds", failures);
#endif

        auto directCfg = appCfg;
        directCfg.autoStart.enabled = false;
        stagelight::dmx::DmxEngine engine;
        engine.initialize(directCfg, patch);

        stagelight::util::Json cmd = stagelight::util::Json::object();
        cmd["target"] = "par_1";
        cmd["r"] = 1.0;
        cmd["dimmer"] = 1.0;
        expect(engine.applyFixtureCommand(cmd), "DmxEngine applyFixtureCommand par_1", failures);

        engine.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
        const uint64_t frames = engine.frameCount();
        const auto uni = engine.currentUniverse();
        engine.stop();

        expect(frames >= 2, "DmxEngine render loop runs >= 2 frames in 90ms", failures);
        expect(uni[0] == 255 && uni[3] == 255, "DmxEngine outputs par_1 red=255, dimmer=255", failures);

#ifdef _WIN32
        if (wsaRc == 0)
            WSACleanup();
#endif
    }

    // 7. Phase 2: LayerController (Auto-Start, 2-Layer Isolation, Announce, Blinder, Soft/Hard Blackout)
    {
        stagelight::engine::LayerController lc;
        std::vector<stagelight::dmx::FixtureState> baseStates;
        lc.initialize(appCfg.autoStart, patch.fixtures(), baseStates);

        expect(lc.autoStartGain() == 0.0, "Auto-Start begins at gain 0.0", failures);
        lc.tick(0.75);
        expect(lc.autoStartGain() > 0.45 && lc.autoStartGain() < 0.55, "Auto-Start reaches ~50% at half fadeInMs", failures);
        lc.tick(0.80);
        expect(lc.autoStartGain() == 1.0, "Auto-Start reaches 1.0 after fadeInMs", failures);

        std::vector<stagelight::dmx::FixtureState> effStates;
        double effBl = 0.0, effFr = 0.0;
        bool hardBo = false, blBo = false;

        // Announce boost raises Front dimmer while preserving max CW/WW/A mix and softens Backlight
        lc.setAnnounce(true);
        lc.tick(0.85);
        lc.evaluate(baseStates, patch.fixtures(), 1.0, 1.0, effStates, effBl, effFr, hardBo, blBo);
        const size_t frIdx = static_cast<size_t>(patch.findFixtureIndex("front_1"));
        const size_t parIdx = static_cast<size_t>(patch.findFixtureIndex("par_1"));
        expect(effStates[frIdx].ww == 1.0 && effStates[frIdx].dimmer >= 0.84,
               "Announce boosts Front dimmer while keeping WW=1.0", failures);
        lc.setAnnounce(false);
        lc.tick(0.85);
        lc.evaluate(baseStates, patch.fixtures(), 1.0, 1.0, effStates, effBl, effFr, hardBo, blBo);
        expect(effStates[frIdx].dimmer < 0.40, "Announce release restores prior Front dimmer", failures);

        // Momentary Blinder punches Backlight without touching Frontlight, then decays smoothly
        const double frontBeforeBlinder = effStates[frIdx].ww + effStates[frIdx].dimmer;
        lc.setBlinder(true);
        lc.evaluate(baseStates, patch.fixtures(), 1.0, 1.0, effStates, effBl, effFr, hardBo, blBo);
        expect(effStates[parIdx].dimmer == 1.0 && effStates[parIdx].r == 1.0 && effStates[parIdx].g > 0.85,
               "Blinder punches Backlight immediately to warm-white full", failures);
        expect((effStates[frIdx].ww + effStates[frIdx].dimmer) == frontBeforeBlinder,
               "Blinder leaves Frontlight completely untouched", failures);
        lc.setBlinder(false);
        lc.tick(0.09);
        expect(lc.blinderBlend() > 0.40 && lc.blinderBlend() < 0.60, "Blinder decays smoothly over 180ms", failures);
        lc.tick(0.12);
        expect(lc.blinderBlend() == 0.0, "Blinder finishes decay to 0.0", failures);

        // Backlight Blackout cuts only Ebene B
        lc.setBacklightBlackout(true);
        lc.evaluate(baseStates, patch.fixtures(), 1.0, 1.0, effStates, effBl, effFr, hardBo, blBo);
        expect(blBo && effBl == 0.0 && effFr == 1.0, "Backlight Blackout cuts Ebene B only", failures);
        lc.setBacklightBlackout(false);

        // Soft Blackout ramps smoothly over configured time
        lc.setSoftBlackoutRampMs(1000);
        lc.setSoftBlackout(true);
        lc.tick(0.5);
        expect(lc.softBlackoutGain() > 0.45 && lc.softBlackoutGain() < 0.55, "Soft Blackout at ~50% mid-ramp", failures);
        lc.tick(0.55);
        expect(lc.softBlackoutGain() == 0.0, "Soft Blackout completes to 0.0", failures);
        lc.setSoftBlackout(false);
        lc.tick(1.05);
        expect(lc.softBlackoutGain() == 1.0, "Soft Blackout restores to 1.0", failures);

        // Hard Blackout cuts immediately
        lc.setHardBlackout(true);
        lc.evaluate(baseStates, patch.fixtures(), 1.0, 1.0, effStates, effBl, effFr, hardBo, blBo);
        expect(hardBo, "Hard Blackout flag activates immediately", failures);
    }

    // 8. Phase 2: Global Calibration & Atomic Save Round-Trip + QR-Code SVG
    {
        const fs::path tmpPatchPath = fs::temp_directory_path() / "stagelight_test_patch.json";
        std::error_code ec;
        fs::copy_file(root / "config" / "patch.json", tmpPatchPath, fs::copy_options::overwrite_existing, ec);
        expect(!ec, "Copy patch.json to temp for atomic save test", failures);

        stagelight::dmx::PatchModel tmpPatch;
        expect(tmpPatch.loadFromFile(tmpPatchPath), "Load temp patch.json", failures);

        stagelight::dmx::FixtureCalibration newCal;
        newCal.cw = 0.80;
        newCal.ww = 0.90;
        newCal.amber = 0.70;
        newCal.masterMax = 0.85;
        expect(tmpPatch.setProfileCalibration("stairville_octagon_cw_ww_36x1w", newCal),
               "Update octagon profile calibration", failures);
        expect(tmpPatch.saveCalibrationToFile(tmpPatchPath), "Atomic save calibration to temp patch.json", failures);

        stagelight::dmx::PatchModel reloaded;
        expect(reloaded.loadFromFile(tmpPatchPath), "Reload saved temp patch.json", failures);
        const auto it = reloaded.calibrations().find("stairville_octagon_cw_ww_36x1w");
        expect(it != reloaded.calibrations().end() && it->second.cw == 0.80 && it->second.masterMax == 0.85,
               "Reloaded calibration matches saved values", failures);
        fs::remove(tmpPatchPath, ec);

        const auto qr = stagelight::web::QrCode::encodeText("http://192.168.178.31:8090");
        const std::string svg = qr.toSvg(4);
        expect(qr.isValid() && svg.find("<svg") != std::string::npos && svg.find("<path") != std::string::npos,
               "QR-Code SVG generated for LAN URL", failures);
    }

    // 9. Phase 3: SceneEngine (All 6 patterns, Live-Tuner math, Crossfade, Front-Lock, Hot-Reload & DMXC3 Import)
    {
        stagelight::engine::SceneEngine se;
        std::string err;
        expect(se.loadFromFile(root / "config" / "scenes.json", &err), "Load config/scenes.json", failures);
        expect(se.scenes().size() >= 8, "scenes.json contains >= 8 starter scenes", failures);

        // Verify all 6 patterns produce valid normalized states and spatial/temporal variation
        const std::vector<std::string> patterns = { "static", "wave", "bounce", "chase", "breathe", "sparkle" };
        for (const auto& pat : patterns)
        {
            stagelight::engine::BacklightSceneSpec spec;
            spec.palette = { { 1.0, 0.2, 0.1 }, { 0.1, 0.4, 1.0 } };
            spec.pattern = pat;
            spec.tempoDivider = "1x";
            spec.intensity = 0.9;
            spec.depth = 0.85;

            const auto p0 = stagelight::engine::SceneEngine::synthesizePar(spec, 0.15, 0, 8);
            const auto p4 = stagelight::engine::SceneEngine::synthesizePar(spec, 0.15, 4, 8);
            const auto p0Later = stagelight::engine::SceneEngine::synthesizePar(spec, 0.65, 0, 8);
            const bool validRange = (p0.r >= 0.0 && p0.r <= 1.0 && p0.dimmer >= 0.0 && p0.dimmer <= 1.0);
            const bool varies = (pat == "static") ? true
                : ((p0.dimmer != p4.dimmer) || (p0.dimmer != p0Later.dimmer) || (p0.r != p0Later.r));
            expect(validRange && varies, "Pattern '" + pat + "' synthesizes valid dynamic output", failures);
        }

        // Verify Live-Tuner saturation & warmth math
        const auto tunedWarm = stagelight::engine::SceneEngine::applyColorTuning({ 0.5, 0.5, 0.8 }, 1.0, 0.8);
        const auto tunedMono = stagelight::engine::SceneEngine::applyColorTuning({ 1.0, 0.0, 0.0 }, 0.0, 0.0);
        expect(tunedWarm.r > 0.5 && tunedWarm.b < 0.8, "Warmth > 0 shifts white-point warmer", failures);
        expect(std::abs(tunedMono.r - tunedMono.g) < 1e-6 && std::abs(tunedMono.g - tunedMono.b) < 1e-6,
               "Saturation 0.0 desaturates to neutral grey", failures);

        // Verify S-curve crossfade midpoint & Front-Lock isolation
        std::vector<stagelight::dmx::FixtureState> states(patch.fixtures().size());
        const size_t frIdx = static_cast<size_t>(patch.findFixtureIndex("front_1"));
        const size_t parIdx = static_cast<size_t>(patch.findFixtureIndex("par_1"));
        states[frIdx].cw = 0.99;
        states[frIdx].ww = 0.11;
        states[frIdx].dimmer = 0.77;

        se.setFrontLock(true);
        expect(se.activateScene("auto_start_warm", 0, &states), "Activate auto_start_warm instant", failures);
        se.applyToStates(patch.fixtures(), states);
        expect(std::abs(states[frIdx].cw - 0.99) < 1e-6 && std::abs(states[frIdx].dimmer - 0.77) < 1e-6,
               "Front-Lock protects Ebene A when activating scene", failures);

        expect(se.activateScene("blue_02_verse", 1000, &states), "Start 1000ms crossfade to blue_02_verse", failures);
        se.tick(0.5, 120.0);
        expect(se.crossfadeProgress() > 0.45 && se.crossfadeProgress() < 0.55, "Crossfade at ~50% after 500ms", failures);
        se.applyToStates(patch.fixtures(), states);
        expect(states[parIdx].b > 0.15 && states[parIdx].r < 0.95, "Crossfade blends Backlight colors smoothly", failures);
        se.tick(0.6, 120.0);
        expect(se.crossfadeProgress() == 1.0, "Crossfade completes to 1.0", failures);

        // Verify Front manual override keeps Backlight scene running
        se.setFrontLock(false);
        se.setFrontManualOverride(true);
        states[frIdx].ww = 0.88;
        se.applyToStates(patch.fixtures(), states);
        expect(se.isBacklightSceneActive() && std::abs(states[frIdx].ww - 0.88) < 1e-6,
               "Manual Front override keeps active Backlight scene running", failures);

        // Verify Hot-Reload + Atomic Save on temporary scenes.json
        const fs::path tmpScenesPath = fs::temp_directory_path() / "stagelight_test_scenes.json";
        std::error_code ec;
        fs::copy_file(root / "config" / "scenes.json", tmpScenesPath, fs::copy_options::overwrite_existing, ec);
        stagelight::engine::SceneEngine seTmp;
        expect(seTmp.loadFromFile(tmpScenesPath), "Load temp scenes.json", failures);
        expect(!seTmp.checkHotReload(), "Hot-Reload returns false when file unchanged", failures);

        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        expect(seTmp.duplicateScene("blue_02_verse", "test_copy", "Test Copy"), "Duplicate scene in memory", failures);
        expect(seTmp.saveToFile(tmpScenesPath), "Atomic save temp scenes.json", failures);

        stagelight::engine::SceneEngine seReload;
        expect(seReload.loadFromFile(tmpScenesPath) && seReload.findScene("test_copy") != nullptr,
               "Reloaded scenes.json contains duplicated scene", failures);
        fs::remove(tmpScenesPath, ec);

        // Verify DMXControl-3 XML Importer (legacy <Cue> + real <ManagedTreeData> Presets/SceneLists)
        const std::string dmxcXml =
            R"(<CueList><Cue Name="DMXC Warm" FadeTime="1.2" Color="255;120;30" /><Cue Name="DMXC Duo" r="0" g="180" b="255" /></CueList>)";
        std::vector<stagelight::engine::SceneDef> imported;
        expect(stagelight::engine::DmxControl3Importer::importFromXml(dmxcXml, imported),
               "DMXControl-3 XML importer extracts scenes", failures);
        expect(imported.size() == 2 && imported[0].id == "dmxc3_dmxc_warm" && imported[0].fadeInMs == 1200,
               "DMXControl-3 importer maps Name, FadeTime and RGB", failures);

        // Verify slower tempo dividers & bar-based wave cycle (1 full cycle over 4 beats at 1x)
        expect(stagelight::engine::SceneEngine::tempoDividerMultiplier("1/32") == 0.03125,
               "Tempo divider 1/32 == 0.03125", failures);
        expect(stagelight::engine::SceneEngine::tempoDividerMultiplier("1/16") == 0.0625,
               "Tempo divider 1/16 == 0.0625", failures);
        expect(stagelight::engine::SceneEngine::tempoDividerMultiplier("1/8") == 0.125,
               "Tempo divider 1/8 == 0.125", failures);

        stagelight::engine::BacklightSceneSpec barWaveSpec;
        barWaveSpec.palette = { { 0.0, 0.4, 1.0 } };
        barWaveSpec.pattern = "breathe";
        barWaveSpec.tempoDivider = "1x";
        barWaveSpec.intensity = 1.0;
        barWaveSpec.depth = 1.0;
        const auto b0 = stagelight::engine::SceneEngine::synthesizePar(barWaveSpec, 0.0, 0, 8);
        const auto b2 = stagelight::engine::SceneEngine::synthesizePar(barWaveSpec, 2.0, 0, 8);
        const auto b4 = stagelight::engine::SceneEngine::synthesizePar(barWaveSpec, 4.0, 0, 8);
        expect(b0.dimmer < 0.02 && b2.dimmer > 0.98 && b4.dimmer < 0.02,
               "Bar-based breathe completes 1 full cycle over 4 beats at 1x", failures);

        // Verify ManagedTreeData ARGB decoding & Preset GUID resolution
        const std::string presetsManaged =
            R"(<ManagedTreeData Version="1"><TreeItem Name="Presets"><TreeItem Name="Preset"><Attribute Name="Name" Type="Primitive" ValueType="String" Value="Tri Pink" /><Attribute Name="ID" Type="Primitive" ValueType="String" Value="p-111" /><TreeItem Name="SerializedColor"><Attribute Name="Value" Type="Primitive" ValueType="Int32" Value="-65281" /></TreeItem><TreeItem Name="SerializedColor"><Attribute Name="Value" Type="Primitive" ValueType="Int32" Value="-65536" /></TreeItem></TreeItem></TreeItem></ManagedTreeData>)";
        const std::string listsManaged =
            R"(<ManagedTreeData Version="1"><TreeItem Name="SceneLists"><TreeItem Name="SceneList"><Attribute Name="Name" Type="Primitive" ValueType="String" Value="02:Song Blau Pink" /><Attribute Name="ID" Type="Primitive" ValueType="String" Value="sl-222" /><TreeItem Name="Scene"><Attribute Name="SceneType" Type="Primitive" ValueType="String" Value="PresetType" /><TreeItem Name="Preset"><Attribute Name="ID" Type="Primitive" ValueType="String" Value="p-111" /></TreeItem></TreeItem></TreeItem></TreeItem></ManagedTreeData>)";
        std::vector<stagelight::engine::SceneDef> managedScenes;
        expect(stagelight::engine::DmxControl3Importer::importManagedTreeProject(presetsManaged, listsManaged, managedScenes),
               "ManagedTreeData importer resolves Preset GUID + ARGB SerializedColor", failures);
        expect(managedScenes.size() == 1 && managedScenes[0].category == "dmxc3_song" &&
                   managedScenes[0].backlight.palette.size() == 2 &&
                   managedScenes[0].backlight.palette[0].r > 0.99 &&
                   managedScenes[0].backlight.palette[0].g < 0.01 &&
                   managedScenes[0].backlight.palette[0].b > 0.99,
               "ManagedTreeData decodes ARGB -65281 (magenta) and categorizes numbered song", failures);
    }

    // 10. Phase 4: BeatClock (Tap-Tempo, Beat-1 Reset, Freewheel) & MIDI Message Parser
    {
        stagelight::engine::BeatClock clk;
        clk.setBpm(120.0);
        expect(clk.bpm() == 120.0 && clk.beatInBar() == 1 && clk.isFreewheel(),
               "BeatClock initializes at 120 BPM, Beat 1, freewheel", failures);

        // At 120 BPM = 2 beats/sec -> 0.55s advances into Beat 2
        clk.tick(0.55);
        expect(clk.beatInBar() == 2, "BeatClock advances to Beat 2 after 0.55s at 120 BPM", failures);

        // Beat-1 Reset snaps phase cleanly to bar boundary and beatInBar = 1
        clk.resetToBeatOne();
        expect(clk.beatInBar() == 1 && std::fmod(clk.beatPhase(), 4.0) < 1e-6,
               "BeatClock resetToBeatOne snaps phase to bar boundary", failures);

        // Tap-Tempo rolling average: 4 taps spaced 0.40s apart => 150 BPM
        clk.tap(10.0);
        clk.tap(10.40);
        clk.tap(10.80);
        clk.tap(11.20);
        expect(std::abs(clk.bpm() - 150.0) < 0.5 && clk.source() == "tap" && clk.tapCount() == 4,
               "BeatClock Tap-Tempo averages 0.40s intervals to 150 BPM", failures);

        // Tap timeout (> 2.5s) starts a fresh tap sequence
        clk.tap(15.0);
        expect(clk.tapCount() == 1 && std::abs(clk.bpm() - 150.0) < 0.5,
               "BeatClock Tap timeout resets tapCount without corrupting BPM", failures);

        // External beat locks freewheel=false, then auto-recovers freewheel=true after >2.5s pause
        clk.onExternalBeat(132.0, 3, "stageplayer");
        expect(!clk.isFreewheel() && clk.bpm() == 132.0 && clk.beatInBar() == 3,
               "BeatClock onExternalBeat locks sync and sets beat 3", failures);
        clk.tick(2.6);
        expect(clk.isFreewheel() && clk.bpm() == 132.0,
               "BeatClock enters freewheel mode after 2.6s sync pause preserving BPM", failures);

        // MIDI short message parsing & channel filter
        const uint32_t pcMsg = 0x000004C2U; // Channel 3 (0xC2), Program #4
        const uint32_t ccMsg = 0x007F40B0U; // Channel 1 (0xB0), CC 64, val 127
        const uint32_t noteZero = 0x00003C91U; // Channel 2 (0x91), Note 60, vel 0 -> NoteOff
        const auto parsedPc = stagelight::midi::MidiInputManager::parseShortMessage(pcMsg);
        const auto parsedCc = stagelight::midi::MidiInputManager::parseShortMessage(ccMsg);
        const auto parsedNz = stagelight::midi::MidiInputManager::parseShortMessage(noteZero);

        expect(parsedPc.kind == stagelight::midi::MidiMessage::Kind::ProgramChange &&
                   parsedPc.channel == 3 && parsedPc.data1 == 4,
               "MIDI parser decodes Program Change Ch 3 #4", failures);
        expect(parsedCc.kind == stagelight::midi::MidiMessage::Kind::ControlChange &&
                   parsedCc.channel == 1 && parsedCc.data1 == 64 && parsedCc.data2 == 127,
               "MIDI parser decodes Control Change Ch 1 CC 64=127", failures);
        expect(parsedNz.kind == stagelight::midi::MidiMessage::Kind::NoteOff &&
                   parsedNz.channel == 2 && parsedNz.data1 == 60,
               "MIDI parser treats NoteOn vel=0 as NoteOff", failures);
        expect(stagelight::midi::MidiInputManager::matchesChannel(3, 0) &&
                   stagelight::midi::MidiInputManager::matchesChannel(3, 3) &&
                   !stagelight::midi::MidiInputManager::matchesChannel(3, 1),
               "MIDI channel filter supports Omni (0) and exact channel", failures);
    }

    // 11. Phase 5: StagePlayer WebSocket Bridge Contract (hello, scene_library, transport_state, beat_sync, trigger_scene)
    {
        stagelight::dmx::AppConfig spCfg;
        stagelight::dmx::AppConfig::loadFromFile(root / "config" / "app_config.json", spCfg);
        stagelight::dmx::PatchModel spPatch;
        spPatch.loadFromFile(root / "config" / "patch.json");

        stagelight::dmx::DmxEngine eng;
        eng.initialize(spCfg, spPatch, root / "config" / "patch.json", root / "config" / "scenes.json");

        const auto hello = eng.getStagePlayerHelloJson();
        expect(hello.getString("type") == "hello" && hello.getString("app") == "StageLight",
               "StagePlayer bridge builds hello packet", failures);

        const uint64_t revBefore = eng.sceneLibraryRevision();
        const auto lib = eng.getSceneLibrarySummaryJson();
        expect(lib.getString("type") == "scene_library" && lib.at("scenes").isArray() &&
                   lib.at("scenes").asArray().size() >= 8 &&
                   static_cast<int64_t>(std::llround(lib.getNumber("version", 0.0))) == static_cast<int64_t>(revBefore),
               "StagePlayer bridge builds scene_library summary with version", failures);

        // Connection status reflected cleanly in snapshot without killing lights on disconnect
        eng.setStagePlayerClientCount(1);
        expect(eng.getSnapshotJson().at("sync").getBool("connected", false),
               "StagePlayer client count 1 marks sync.connected=true", failures);

        // trigger_scene
        stagelight::util::Json trigMsg = stagelight::util::Json::object();
        trigMsg["type"] = "trigger_scene";
        trigMsg["sceneId"] = "blue_02_verse";
        trigMsg["fadeMs"] = 0;
        expect(eng.applyStagePlayerMessage(trigMsg) && eng.sceneEngine().activeSceneId() == "blue_02_verse",
               "StagePlayer trigger_scene activates blue_02_verse", failures);

        // beat_sync
        stagelight::util::Json beatMsg = stagelight::util::Json::object();
        beatMsg["type"] = "beat_sync";
        beatMsg["bpm"] = 134.0;
        beatMsg["beatInBar"] = 1;
        beatMsg["barIndex"] = 4;
        beatMsg["leadMs"] = 15;
        expect(eng.applyStagePlayerMessage(beatMsg), "StagePlayer beat_sync accepted", failures);
        const auto syncSnap = eng.getSnapshotJson().at("sync");
        expect(std::abs(syncSnap.getNumber("bpm", 0.0) - 134.0) < 0.01 &&
                   syncSnap.getInt("beatInBar", 0) == 1 &&
                   syncSnap.getString("source") == "stageplayer" &&
                   !syncSnap.getBool("freewheel", true),
               "StagePlayer beat_sync locks BPM=134 beat=1 source=stageplayer", failures);

        // transport_state playing -> stopped automatically triggers pause_warm
        stagelight::util::Json playMsg = stagelight::util::Json::object();
        playMsg["type"] = "transport_state";
        playMsg["state"] = "playing";
        playMsg["songId"] = "demo_song";
        playMsg["songName"] = "Demo Song";
        playMsg["positionMs"] = 1200;
        expect(eng.applyStagePlayerMessage(playMsg) && eng.sceneEngine().activeSceneId() == "blue_02_verse",
               "StagePlayer playing keeps active song scene", failures);

        stagelight::util::Json stopMsg = stagelight::util::Json::object();
        stopMsg["type"] = "transport_state";
        stopMsg["state"] = "stopped";
        stopMsg["songId"] = "demo_song";
        stopMsg["songName"] = "Demo Song";
        stopMsg["positionMs"] = 0;
        expect(eng.applyStagePlayerMessage(stopMsg) && eng.sceneEngine().activeSceneId() == "pause_warm",
               "StagePlayer stop auto-switches to pause_warm", failures);

        // Disabling autoPauseLightOnStop suppresses auto switch on next stop
        stagelight::util::Json setMsg = stagelight::util::Json::object();
        setMsg["autoPauseLightOnStop"] = false;
        expect(eng.applySettingsCommand(setMsg), "autoPauseLightOnStop setting updates", failures);
        expect(eng.applyStagePlayerMessage(trigMsg), "Reactivate blue_02_verse", failures);
        expect(eng.applyStagePlayerMessage(playMsg) && eng.applyStagePlayerMessage(stopMsg) &&
                   eng.sceneEngine().activeSceneId() == "blue_02_verse",
               "Disabled autoPauseLightOnStop preserves song scene on stop", failures);

        // ping -> pong & request_library
        stagelight::util::Json pingMsg = stagelight::util::Json::object();
        pingMsg["type"] = "ping";
        pingMsg["ts"] = 42;
        stagelight::util::Json pongOut;
        expect(eng.applyStagePlayerMessage(pingMsg, &pongOut) &&
                   pongOut.getString("type") == "pong" && pongOut.getInt("ts", 0) == 42,
               "StagePlayer ping replies with pong", failures);

        stagelight::util::Json reqLib = stagelight::util::Json::object();
        reqLib["type"] = "request_library";
        stagelight::util::Json libOut;
        expect(eng.applyStagePlayerMessage(reqLib, &libOut) && libOut.getString("type") == "scene_library",
               "StagePlayer request_library returns scene_library", failures);

        // Disconnect clears sync.connected without blacking out
        eng.setStagePlayerClientCount(0);
        expect(!eng.getSnapshotJson().at("sync").getBool("connected", true) &&
                   !eng.getSnapshotJson().at("triggers").getBool("hardBlackout", true),
               "StagePlayer disconnect marks connected=false without blackout", failures);
    }

    // 12. Grouped Backlight Effects (alternate / pairs / halves / symmetric) & Live-Tuner groupMode
    {
        stagelight::engine::BacklightSceneSpec altSpec;
        altSpec.palette = { { 1.0, 0.0, 0.0 }, { 1.0, 1.0, 1.0 } };
        altSpec.pattern = "chase";
        altSpec.groupMode = "alternate";
        altSpec.tempoDivider = "1x";
        altSpec.intensity = 1.0;
        altSpec.depth = 1.0;

        // Step 0 (beatPhase = 0.5): PAR 0,2,4,6 = Red; PAR 1,3,5,7 = White
        for (size_t i = 0; i < 8; ++i)
        {
            const auto st = stagelight::engine::SceneEngine::synthesizePar(altSpec, 0.5, i, 8);
            const bool isEven = ((i % 2) == 0);
            if (isEven)
            {
                expect(st.r > 0.95 && st.g < 0.05 && st.b < 0.05 && st.dimmer > 0.95,
                       "Alternate Chase step 0: even PAR shows Red", failures);
            }
            else
            {
                expect(st.r > 0.95 && st.g > 0.95 && st.b > 0.95 && st.dimmer > 0.95,
                       "Alternate Chase step 0: odd PAR shows White", failures);
            }
        }
        // Step 1 (beatPhase = 1.5): Colors swap cleanly!
        const auto s0Later = stagelight::engine::SceneEngine::synthesizePar(altSpec, 1.5, 0, 8);
        const auto s1Later = stagelight::engine::SceneEngine::synthesizePar(altSpec, 1.5, 1, 8);
        expect(s0Later.r > 0.95 && s0Later.g > 0.95 && s0Later.b > 0.95 &&
                   s1Later.r > 0.95 && s1Later.g < 0.05 && s1Later.b < 0.05,
               "Alternate Chase step 1 swaps Red/White cleanly", failures);

        // Pairs (1+2, 3+4, 5+6, 7+8)
        stagelight::engine::BacklightSceneSpec pairSpec = altSpec;
        pairSpec.groupMode = "pairs";
        const auto p0 = stagelight::engine::SceneEngine::synthesizePar(pairSpec, 0.5, 0, 8);
        const auto p1 = stagelight::engine::SceneEngine::synthesizePar(pairSpec, 0.5, 1, 8);
        const auto p2 = stagelight::engine::SceneEngine::synthesizePar(pairSpec, 0.5, 2, 8);
        const auto p3 = stagelight::engine::SceneEngine::synthesizePar(pairSpec, 0.5, 3, 8);
        expect(std::abs(p0.dimmer - p1.dimmer) < 1e-6 && std::abs(p2.dimmer - p3.dimmer) < 1e-6 &&
                   std::abs(p0.dimmer - p2.dimmer) > 0.1,
               "Pairs groupMode locks PAR 0==1 and PAR 2==3 while differing between pairs", failures);

        // Halves (0..3 vs 4..7)
        stagelight::engine::BacklightSceneSpec halfSpec = altSpec;
        halfSpec.groupMode = "halves";
        const auto h0 = stagelight::engine::SceneEngine::synthesizePar(halfSpec, 0.5, 0, 8);
        const auto h3 = stagelight::engine::SceneEngine::synthesizePar(halfSpec, 0.5, 3, 8);
        const auto h4 = stagelight::engine::SceneEngine::synthesizePar(halfSpec, 0.5, 4, 8);
        const auto h7 = stagelight::engine::SceneEngine::synthesizePar(halfSpec, 0.5, 7, 8);
        expect(h0.g < 0.05 && h3.g < 0.05 && h4.g > 0.95 && h7.g > 0.95,
               "Halves groupMode splits PAR 0..3 vs 4..7", failures);

        // Symmetric >< (0==7, 1==6, 2==5, 3==4)
        stagelight::engine::BacklightSceneSpec symSpec = altSpec;
        symSpec.groupMode = "symmetric";
        for (size_t i = 0; i < 4; ++i)
        {
            const auto left = stagelight::engine::SceneEngine::synthesizePar(symSpec, 0.5, i, 8);
            const auto right = stagelight::engine::SceneEngine::synthesizePar(symSpec, 0.5, 7 - i, 8);
            expect(std::abs(left.r - right.r) < 1e-6 &&
                       std::abs(left.g - right.g) < 1e-6 &&
                       std::abs(left.dimmer - right.dimmer) < 1e-6,
                   "Symmetric groupMode mirrors outer/inner PAR pairs", failures);
        }

        // tuneActiveScene + toJson/fromJson roundtrip for groupMode
        stagelight::engine::SceneEngine groupSe;
        expect(groupSe.loadFromFile(root / "config" / "scenes.json"), "Load updated scenes.json", failures);
        const auto* rotWeiss = groupSe.findScene("dmxc3_chase_rot_weiss");
        expect(rotWeiss != nullptr && rotWeiss->backlight.pattern == "chase" &&
                   rotWeiss->backlight.groupMode == "alternate",
               "dmxc3_chase_rot_weiss configured as chase + alternate", failures);
        expect(groupSe.activateScene("dmxc3_chase_rot_weiss", 0), "Activate dmxc3_chase_rot_weiss", failures);

        stagelight::util::Json tunePatch = stagelight::util::Json::object();
        tunePatch["groupMode"] = "pairs";
        expect(groupSe.tuneActiveScene(tunePatch), "tuneActiveScene accepts groupMode=pairs", failures);
        const auto roundtripJson = groupSe.findScene("dmxc3_chase_rot_weiss")->toJson();
        stagelight::engine::SceneDef roundtripDef;
        expect(stagelight::engine::SceneDef::fromJson(roundtripJson, roundtripDef) &&
                   roundtripDef.backlight.groupMode == "pairs",
               "SceneDef toJson/fromJson roundtrips groupMode", failures);
    }

    // 13. Scene & Folder Management (Create/Rename/Copy/Delete Folder, Move/Rename/Delete Scene, QuickSelect visibility)
    {
        const fs::path tmpFolderScenes = fs::temp_directory_path() / "stagelight_test_folders.json";
        std::error_code ec;
        fs::copy_file(root / "config" / "scenes.json", tmpFolderScenes, fs::copy_options::overwrite_existing, ec);

        stagelight::engine::SceneEngine fe;
        expect(fe.loadFromFile(tmpFolderScenes), "Load temp scenes.json for folder tests", failures);
        expect(fe.folders().size() >= 4, "Default folders populated (base_pause, song, dmxc3_song, dmxc3)", failures);

        std::string customFolderId;
        expect(fe.createFolder("Party Zugabe", true, &customFolderId) && !customFolderId.empty(),
               "createFolder creates custom folder", failures);
        expect(fe.renameFolder(customFolderId, "Party Set 2"), "renameFolder updates name", failures);
        expect(fe.setFolderQuickSelect(customFolderId, false), "setFolderQuickSelect hides folder", failures);

        // Move a copied scene into the custom folder, rename it, then duplicate the folder
        expect(fe.duplicateScene("blue_02_verse", "party_test_scene", "Party Original"),
               "duplicateScene creates party_test_scene", failures);
        expect(fe.moveSceneToFolder("party_test_scene", customFolderId) &&
                   fe.findScene("party_test_scene")->category == customFolderId,
               "moveSceneToFolder updates scene category", failures);
        expect(fe.renameScene("party_test_scene", "Party Renamed") &&
                   fe.findScene("party_test_scene")->name == "Party Renamed",
               "renameScene updates scene name", failures);

        std::string dupFolderId;
        expect(fe.duplicateFolder(customFolderId, "Party Set 3", &dupFolderId) && !dupFolderId.empty(),
               "duplicateFolder clones folder and its scenes", failures);

        size_t scenesInDup = 0;
        for (const auto& s : fe.scenes())
        {
            if (s.category == dupFolderId)
                ++scenesInDup;
        }
        expect(scenesInDup == 1, "duplicateFolder cloned 1 scene into new folder", failures);

        // Persist and reload folders
        expect(fe.saveToFile(tmpFolderScenes), "Save scenes & folders to temp json", failures);
        stagelight::engine::SceneEngine feReload;
        expect(feReload.loadFromFile(tmpFolderScenes), "Reload temp scenes json", failures);
        bool foundHiddenFolder = false;
        for (const auto& f : feReload.folders())
        {
            if (f.id == customFolderId && f.name == "Party Set 2" && !f.showInQuickSelect)
                foundHiddenFolder = true;
        }
        expect(foundHiddenFolder, "Reload preserves custom folder name and showInQuickSelect=false", failures);

        // Delete duplicated folder WITH scenes, delete source folder WITHOUT deleting scenes (falls back cleanly)
        const size_t beforeDeleteDup = feReload.scenes().size();
        expect(feReload.deleteFolder(dupFolderId, true) && feReload.scenes().size() == beforeDeleteDup - 1,
               "deleteFolder(deleteScenes=true) deletes scenes inside folder", failures);
        expect(feReload.deleteFolder(customFolderId, false) &&
                   feReload.findScene("party_test_scene") != nullptr &&
                   feReload.findScene("party_test_scene")->category != customFolderId,
               "deleteFolder(deleteScenes=false) keeps and moves scenes safely", failures);
        expect(feReload.deleteScene("party_test_scene") && feReload.findScene("party_test_scene") == nullptr,
               "deleteScene removes scene cleanly", failures);

        fs::remove(tmpFolderScenes, ec);
    }

    // 14. Backup & Restore (BackupManager, Auto-Backup, Rotation, Path-Traversal, Live DmxEngine Restore)
    {
        const fs::path tmpRoot = fs::temp_directory_path() / "stagelight_backup_tests";
        std::error_code ec;
        fs::remove_all(tmpRoot, ec);
        fs::create_directories(tmpRoot / "config", ec);
        const fs::path tmpBackups = tmpRoot / "backups";
        const fs::path tmpScenes = tmpRoot / "config" / "scenes.json";
        const fs::path tmpPatch = tmpRoot / "config" / "patch.json";
        const fs::path tmpAppCfg = tmpRoot / "config" / "app_config.json";

        fs::copy_file(root / "config" / "scenes.json", tmpScenes, fs::copy_options::overwrite_existing, ec);
        fs::copy_file(root / "config" / "patch.json", tmpPatch, fs::copy_options::overwrite_existing, ec);
        fs::copy_file(root / "config" / "app_config.json", tmpAppCfg, fs::copy_options::overwrite_existing, ec);

        // Path traversal / invalid filename protection
        expect(!stagelight::util::BackupManager::isValidBackupFilename("../evil.json") &&
               !stagelight::util::BackupManager::isValidBackupFilename("a/b.json") &&
               !stagelight::util::BackupManager::isValidBackupFilename("a\\b.json") &&
               !stagelight::util::BackupManager::isValidBackupFilename("notes.txt") &&
               stagelight::util::BackupManager::isValidBackupFilename("stagelight_backup_20261213_120000.json"),
               "BackupManager::isValidBackupFilename rejects traversal & non-json names", failures);

        stagelight::util::BackupPaths bPaths { tmpScenes, tmpPatch, tmpAppCfg, tmpBackups };

        // Full backup creation & listing
        stagelight::util::Json fullDoc;
        stagelight::util::BackupCreateOptions fullOpts;
        fullOpts.scope = "full";
        fullOpts.kind = "manual";
        fullOpts.label = "Soundcheck";
        expect(stagelight::util::BackupManager::buildBackupJsonFromFiles(bPaths, fullOpts, fullDoc),
               "Build full backup JSON from temp config files", failures);

        stagelight::util::BackupInfo fullInfo;
        expect(stagelight::util::BackupManager::saveBackupToDirectory(tmpBackups, fullDoc, "stagelight_backup", &fullInfo) &&
               fullInfo.valid && fullInfo.includesScenes && fullInfo.includesPatch && fullInfo.includesAppConfig &&
               fullInfo.sceneCount > 0 && fullInfo.fixtureCount == 10,
               "Save full backup and verify metadata summary", failures);

        // scenes_only backup contains only scenes
        stagelight::util::Json scenesOnlyDoc;
        stagelight::util::BackupCreateOptions soOpts;
        soOpts.scope = "scenes_only";
        soOpts.kind = "manual";
        soOpts.label = "Nur Szenen";
        expect(stagelight::util::BackupManager::buildBackupJsonFromFiles(bPaths, soOpts, scenesOnlyDoc),
               "Build scenes_only backup JSON", failures);
        const auto& soFiles = scenesOnlyDoc.at("files");
        expect(soFiles.contains("scenes") && !soFiles.contains("patch") && !soFiles.contains("appConfig"),
               "scenes_only backup excludes patch and appConfig", failures);

        stagelight::util::BackupInfo soInfo;
        expect(stagelight::util::BackupManager::saveBackupToDirectory(tmpBackups, scenesOnlyDoc, "stagelight_backup", &soInfo),
               "Save scenes_only backup to temp directory", failures);
        const auto listed = stagelight::util::BackupManager::listBackups(tmpBackups);
        expect(listed.size() == 2 && listed.front().filename >= listed.back().filename,
               "listBackups returns both backups sorted newest-first", failures);

        // Auto-backup on change + skip unchanged + rotation maxAutoBackups=2
        std::string auto1, auto2, auto3, auto4;
        expect(stagelight::util::BackupManager::createAutoBackupIfChanged(bPaths, 2, &auto1) && !auto1.empty(),
               "createAutoBackupIfChanged creates initial auto-backup", failures);
        expect(stagelight::util::BackupManager::createAutoBackupIfChanged(bPaths, 2, &auto2) && auto2.empty(),
               "createAutoBackupIfChanged skips duplicate when files unchanged", failures);

        // Modify app_config twice to test change detection & rotation
        {
            stagelight::util::Json cfgJson;
            stagelight::util::BackupManager::readJsonFile(tmpAppCfg, cfgJson);
            cfgJson["dmx"]["gamma"] = 2.4;
            stagelight::util::BackupManager::writeJsonFileAtomic(tmpAppCfg, cfgJson);
            expect(stagelight::util::BackupManager::createAutoBackupIfChanged(bPaths, 2, &auto3) && !auto3.empty(),
                   "createAutoBackupIfChanged creates new auto-backup after config change #1", failures);

            cfgJson["dmx"]["gamma"] = 2.6;
            stagelight::util::BackupManager::writeJsonFileAtomic(tmpAppCfg, cfgJson);
            expect(stagelight::util::BackupManager::createAutoBackupIfChanged(bPaths, 2, &auto4) && !auto4.empty(),
                   "createAutoBackupIfChanged creates new auto-backup after config change #2", failures);

            // Restore original gamma in temp app_config for engine test
            cfgJson["dmx"]["gamma"] = 2.2;
            stagelight::util::BackupManager::writeJsonFileAtomic(tmpAppCfg, cfgJson);
        }
        int autoCount = 0;
        for (const auto& item : stagelight::util::BackupManager::listBackups(tmpBackups))
        {
            if (item.filename.rfind("stagelight_auto", 0) == 0)
                ++autoCount;
        }
        expect(autoCount == 2, "Auto-backup rotation keeps at most maxAutoBackups (2)", failures);

        // Live DmxEngine backup & restore test
        stagelight::dmx::AppConfig liveCfg;
        stagelight::dmx::PatchModel livePatch;
        expect(stagelight::dmx::AppConfig::loadFromFile(tmpAppCfg, liveCfg) && livePatch.loadFromFile(tmpPatch),
               "Load temp config and patch for DmxEngine backup/restore test", failures);

        stagelight::dmx::DmxEngine bEngine;
        bEngine.initialize(liveCfg, std::move(livePatch), tmpPatch, tmpScenes, tmpAppCfg, tmpBackups);

        const size_t origSceneCount = bEngine.sceneEngine().scenes().size();
        const std::string firstSceneId = origSceneCount > 0 ? bEngine.sceneEngine().scenes().front().id : std::string();
        const std::string firstSceneOrigName = origSceneCount > 0 ? bEngine.sceneEngine().scenes().front().name : std::string();
        const uint64_t revBefore = bEngine.sceneLibraryRevision();

        // Create clean baseline backup via engine
        stagelight::util::BackupInfo engineBackupInfo;
        expect(bEngine.createLocalBackup("full", "Engine Baseline", &engineBackupInfo),
               "DmxEngine::createLocalBackup creates baseline backup", failures);

        // Mutate live scene name & calibration, and save to disk
        if (!firstSceneId.empty())
        {
            stagelight::util::Json renCmd = stagelight::util::Json::object();
            renCmd["action"] = "rename";
            renCmd["sceneId"] = firstSceneId;
            renCmd["newName"] = "Mutated Live Name";
            renCmd["save"] = true;
            expect(bEngine.applySceneCommand(renCmd), "Mutate live scene name before restore", failures);
        }
        {
            stagelight::util::Json calCmd = stagelight::util::Json::object();
            calCmd["profile"] = "stairville_tri_flat_par_18x3w";
            calCmd["r"] = 0.42;
            calCmd["save"] = true;
            expect(bEngine.applyCalibrationCommand(calCmd), "Mutate live calibration before restore", failures);
        }

        // Restore full baseline backup via DmxEngine
        stagelight::util::Json restoreCmd = stagelight::util::Json::object();
        restoreCmd["filename"] = engineBackupInfo.filename;
        restoreCmd["restoreScenes"] = true;
        restoreCmd["restorePatch"] = true;
        restoreCmd["restoreAppConfig"] = true;
        stagelight::util::BackupRestoreResult restoreRes;
        expect(bEngine.applyBackupRestore(restoreCmd, &restoreRes) &&
               restoreRes.restoredScenes && restoreRes.restoredPatch && restoreRes.restoredAppConfig &&
               !restoreRes.safetyBackupFilename.empty(),
               "DmxEngine::applyBackupRestore succeeds and creates pre-restore safety backup", failures);

        const auto* restoredFirst = bEngine.sceneEngine().findScene(firstSceneId);
        const double restoredRedCal = bEngine.getSnapshotJson().at("calibration").at("stairville_tri_flat_par_18x3w").getNumber("r", 0.0);
        expect(restoredFirst != nullptr && restoredFirst->name == firstSceneOrigName &&
               bEngine.sceneLibraryRevision() > revBefore &&
               std::abs(restoredRedCal - 1.0) < 0.01,
               "Live restore reverts scene name, calibration, and bumps sceneLibraryRevision", failures);

        // Selective restore: restoreScenes=true, restorePatch=false keeps mutated calibration
        {
            stagelight::util::Json calCmd = stagelight::util::Json::object();
            calCmd["profile"] = "stairville_tri_flat_par_18x3w";
            calCmd["r"] = 0.55;
            calCmd["save"] = true;
            bEngine.applyCalibrationCommand(calCmd);

            stagelight::util::Json selRestore = stagelight::util::Json::object();
            selRestore["filename"] = engineBackupInfo.filename;
            selRestore["restoreScenes"] = true;
            selRestore["restorePatch"] = false;
            selRestore["restoreAppConfig"] = false;
            stagelight::util::BackupRestoreResult selRes;
            expect(bEngine.applyBackupRestore(selRestore, &selRes) &&
                   selRes.restoredScenes && !selRes.restoredPatch && !selRes.restoredAppConfig,
                   "Selective restore applies only scenes when patch/config unchecked", failures);
            const double keptRedCal = bEngine.getSnapshotJson().at("calibration").at("stairville_tri_flat_par_18x3w").getNumber("r", 0.0);
            expect(std::abs(keptRedCal - 0.55) < 0.01,
                   "Selective restore preserves current patch calibration", failures);
        }

        // Raw scenes.json upload restore
        {
            stagelight::util::Json rawScenesDoc;
            stagelight::util::BackupManager::readJsonFile(tmpScenes, rawScenesDoc);
            if (rawScenesDoc.contains("scenes") && rawScenesDoc.at("scenes").isArray() && !rawScenesDoc.at("scenes").asArray().empty())
            {
                rawScenesDoc.asObjectMut()["scenes"].asArrayMut()[0].asObjectMut()["name"] = "RawScenesImport";
            }
            stagelight::util::Json rawRestoreCmd = stagelight::util::Json::object();
            rawRestoreCmd["backup"] = rawScenesDoc;
            rawRestoreCmd["restoreScenes"] = true;
            rawRestoreCmd["restorePatch"] = true;
            rawRestoreCmd["restoreAppConfig"] = true;
            stagelight::util::BackupRestoreResult rawRes;
            expect(bEngine.applyBackupRestore(rawRestoreCmd, &rawRes) &&
                   rawRes.restoredScenes && !rawRes.restoredPatch &&
                   bEngine.sceneEngine().findScene(firstSceneId) != nullptr &&
                   bEngine.sceneEngine().findScene(firstSceneId)->name == "RawScenesImport",
                   "Raw scenes.json document accepted as scenes-only restore source", failures);
        }

        // Corrupt backup rejected without altering live files
        {
            stagelight::util::Json corrupt = stagelight::util::Json::object();
            corrupt["format"] = "stagelight_backup";
            corrupt["formatVersion"] = 1;
            stagelight::util::Json badFiles = stagelight::util::Json::object();
            badFiles["scenes"] = stagelight::util::Json::object(); // missing scenes array
            corrupt["files"] = badFiles;

            stagelight::util::Json badCmd = stagelight::util::Json::object();
            badCmd["backup"] = corrupt;
            std::string badErr;
            expect(!bEngine.applyBackupRestore(badCmd, nullptr, &badErr) && !badErr.empty() &&
                   bEngine.sceneEngine().findScene(firstSceneId) != nullptr &&
                   bEngine.sceneEngine().findScene(firstSceneId)->name == "RawScenesImport",
                   "Corrupt backup payload rejected while keeping live state intact", failures);
        }

        // Delete local backup
        expect(bEngine.deleteLocalBackup(soInfo.filename) &&
               !fs::exists(tmpBackups / soInfo.filename),
               "DmxEngine::deleteLocalBackup removes backup file cleanly", failures);

        // Live-Trigger config roundtrip & MIDI save persistence
        {
            stagelight::util::Json trigSave = stagelight::util::Json::object();
            stagelight::util::Json trigCfg = stagelight::util::Json::object();
            trigCfg["announceFrontCw"] = 0.40;
            trigCfg["announceRampMs"] = 600;
            trigCfg["blinderReleaseMs"] = 240;
            trigCfg["softBlackoutRampMs"] = 2200;
            trigSave["config"] = trigCfg;
            trigSave["save"] = true;
            expect(bEngine.applyTriggerCommand(trigSave), "DmxEngine::applyTriggerCommand saves custom trigger config", failures);

            stagelight::util::Json midiSave = stagelight::util::Json::object();
            midiSave["action"] = "config";
            midiSave["channel"] = 7;
            midiSave["tapCc"] = 66;
            expect(bEngine.applyMidiCommand(midiSave), "DmxEngine::applyMidiCommand updates MIDI channel/CC", failures);

            stagelight::util::Json midiPersist = stagelight::util::Json::object();
            midiPersist["action"] = "save";
            expect(bEngine.applyMidiCommand(midiPersist), "DmxEngine::applyMidiCommand saves MIDI config to app_config.json", failures);

            stagelight::dmx::AppConfig reloadedCfg;
            expect(stagelight::dmx::AppConfig::loadFromFile(tmpAppCfg, reloadedCfg) &&
                   std::abs(reloadedCfg.liveTriggers.announceFrontCw - 0.40) < 0.01 &&
                   reloadedCfg.liveTriggers.announceRampMs == 600 &&
                   reloadedCfg.liveTriggers.blinderReleaseMs == 240 &&
                   reloadedCfg.liveTriggers.softBlackoutRampMs == 2200 &&
                   reloadedCfg.midi.channel == 7 &&
                   reloadedCfg.midi.tapCc == 66,
                   "AppConfig roundtrip preserves liveTriggers and MIDI settings", failures);
        }

        fs::remove_all(tmpRoot, ec);
    }

    if (failures == 0)
    {
        std::cout << "All StageLight Phase 5 tests passed.\n";
        return 0;
    }
    std::cout << failures << " test(s) failed.\n";
    return 1;
}
