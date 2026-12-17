#include "Dmx/DmxEngine.h"
#include "Engine/DmxControl3Importer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>

namespace stagelight::dmx
{

namespace
{

double clamp01(double v) noexcept
{
    return std::clamp(v, 0.0, 1.0);
}

} // namespace

DmxEngine::~DmxEngine()
{
    stop();
}

void DmxEngine::initialize(
    const AppConfig& config,
    PatchModel patch,
    std::filesystem::path patchPath,
    std::filesystem::path scenesPath,
    std::filesystem::path appConfigPath,
    std::filesystem::path backupsDir)
{
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
    patch_ = std::move(patch);
    patchPath_ = std::move(patchPath);
    scenesPath_ = std::move(scenesPath);
    appConfigPath_ = std::move(appConfigPath);
    backupsDir_ = std::move(backupsDir);
    gammaLut_.setGamma(config_.gamma);
    fx5_.configure(config_.fx5VendorId, config_.fx5ProductId, config_.fx5Mode, config_.reconnectIntervalMs);

    layerController_.initialize(config_.autoStart, patch_.fixtures(), fixtureStates_);
    layerController_.setTriggerConfig(config_.liveTriggers);
    if (!scenesPath_.empty())
        sceneEngine_.loadFromFile(scenesPath_);
    sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);

    beatClock_ = engine::BeatClock{};
    beatClock_.setBpm(120.0, "standalone");
    clockStart_ = std::chrono::steady_clock::now();

    stagePlayerClientCount_ = 0;
    stagePlayerTransportState_ = "stopped";
    stagePlayerSongId_.clear();
    stagePlayerSongName_.clear();
    stagePlayerPositionMs_ = 0;
    autoPauseLightOnStop_ = config_.stagePlayer.autoPauseLightOnStop;
    stagePlayerRxCount_ = 0;

    midiConfig_.enabled = config_.midi.enabled;
    midiConfig_.deviceName = config_.midi.deviceName;
    midiConfig_.channel = config_.midi.channel;
    midiConfig_.programChangeEnabled = config_.midi.programChangeEnabled;
    midiConfig_.tapCc = config_.midi.tapCc;
    midiConfig_.beatOneCc = config_.midi.beatOneCc;
    midiConfig_.tapNote = config_.midi.tapNote;

    rawOverrides_.fill(-1);
    lastUniverse_.fill(0);
    gammaEnabled_ = true;
    masterBacklight_ = 1.0;
    masterFront_ = 1.0;
    actualFps_ = 0.0;
    hotReloadAccumSec_ = 0.0;

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
}

bool DmxEngine::start()
{
    if (running_.load(std::memory_order_acquire))
        return true;

    if (midiConfig_.enabled && !midiConfig_.deviceName.empty())
        midiIn_.openByName(midiConfig_.deviceName);

    stopRequested_.store(false, std::memory_order_release);
    running_.store(true, std::memory_order_release);
    renderThread_ = std::thread(&DmxEngine::renderLoop, this);
    return true;
}

void DmxEngine::stop()
{
    if (!running_.load(std::memory_order_acquire))
    {
        midiIn_.close();
        if (renderThread_.joinable())
            renderThread_.join();
        return;
    }

    stopRequested_.store(true, std::memory_order_release);
    if (renderThread_.joinable())
        renderThread_.join();

    midiIn_.close();

    // Push a final all-zero blackout frame if FX5 is connected, then disconnect cleanly.
    std::array<uint8_t, kDmxUniverseSize> zeroUniverse {};
    if (fx5_.isConnected())
    {
        fx5_.sendUniverse(zeroUniverse);
        fx5_.disconnect();
    }

    running_.store(false, std::memory_order_release);
}

void DmxEngine::renderLoop()
{
#ifdef _WIN32
    timeBeginPeriod(1);
#endif

    int fps = 40;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fps = std::clamp(config_.targetFps, 10, 60);
    }

    // Attempt initial FX5 connection immediately on startup.
    fx5_.connect();

    const auto framePeriod = std::chrono::microseconds(1000000 / fps);
    auto nextTick = std::chrono::steady_clock::now();
    auto lastFrameTime = nextTick;

    while (!stopRequested_.load(std::memory_order_acquire))
    {
        const auto now = std::chrono::steady_clock::now();
        const double rawDtSec = std::chrono::duration<double>(now - lastFrameTime).count();
        const double dtSec = std::clamp(rawDtSec, 0.0, 0.25);
        const double nowSec = std::chrono::duration<double>(now - clockStart_).count();
        lastFrameTime = now;

        const auto midiMsgs = midiIn_.drainMessages();

        std::array<uint8_t, kDmxUniverseSize> universeCopy {};
        bool anyChange = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!midiMsgs.empty())
            {
                processMidiMessagesLocked(midiMsgs, nowSec);
                anyChange = true;
            }

            hotReloadAccumSec_ += dtSec;
            if (hotReloadAccumSec_ >= 0.5)
            {
                hotReloadAccumSec_ = 0.0;
                if (sceneEngine_.checkHotReload())
                {
                    sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);
                    anyChange = true;
                }
            }

            if (beatClock_.tick(dtSec))
                anyChange = true;
            sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
            if (sceneEngine_.tickCrossfadeOnly(dtSec))
                anyChange = true;
            if (layerController_.tick(dtSec))
                anyChange = true;

            renderFrameLocked();
            universeCopy = lastUniverse_;
            if (dtSec > 0.0005 && dtSec < 1.0)
            {
                const double instFps = 1.0 / dtSec;
                actualFps_ = (actualFps_ <= 0.0) ? instFps : (actualFps_ * 0.85 + instFps * 0.15);
            }
        }

        if (anyChange)
            stateRevision_.fetch_add(1, std::memory_order_acq_rel);

        fx5_.sendUniverse(universeCopy);
        frameCount_.fetch_add(1, std::memory_order_acq_rel);

        nextTick += framePeriod;
        const auto afterWork = std::chrono::steady_clock::now();
        if (nextTick > afterWork)
            std::this_thread::sleep_until(nextTick);
        else
            nextTick = afterWork;
    }

#ifdef _WIN32
    timeEndPeriod(1);
#endif
}

void DmxEngine::renderFrameLocked()
{
    sceneEngine_.applyToStates(patch_.fixtures(), fixtureStates_);

    layerController_.evaluate(
        fixtureStates_,
        patch_.fixtures(),
        masterBacklight_,
        masterFront_,
        effectiveStates_,
        effMasterBacklight_,
        effMasterFront_,
        effHardBlackout_,
        effBacklightBlackout_);

    patch_.renderUniverse(
        effectiveStates_,
        gammaLut_,
        gammaEnabled_,
        effHardBlackout_,
        effBacklightBlackout_,
        effMasterBacklight_,
        effMasterFront_,
        rawOverrides_,
        lastUniverse_);
}

void DmxEngine::applyFieldsToState(const util::Json& fields, FixtureState& st)
{
    if (fields.contains("r")) st.r = clamp01(fields.getNumber("r", st.r));
    if (fields.contains("g")) st.g = clamp01(fields.getNumber("g", st.g));
    if (fields.contains("b")) st.b = clamp01(fields.getNumber("b", st.b));
    if (fields.contains("cw")) st.cw = clamp01(fields.getNumber("cw", st.cw));
    if (fields.contains("ww")) st.ww = clamp01(fields.getNumber("ww", st.ww));
    if (fields.contains("amber")) st.amber = clamp01(fields.getNumber("amber", st.amber));
    if (fields.contains("dimmer")) st.dimmer = clamp01(fields.getNumber("dimmer", st.dimmer));
    if (fields.contains("strobe")) st.strobe = clamp01(fields.getNumber("strobe", st.strobe));
    if (fields.contains("macro")) st.macro = clamp01(fields.getNumber("macro", st.macro));
    if (fields.contains("speed")) st.speed = clamp01(fields.getNumber("speed", st.speed));
    if (fields.contains("auto")) st.autoMode = clamp01(fields.getNumber("auto", st.autoMode));
}

bool DmxEngine::applyFixtureCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Fixture-Kommando ist kein JSON-Objekt";
        return false;
    }

    const std::string target = cmd.getString("target", cmd.getString("id"));
    if (target.empty())
    {
        if (errOut)
            *errOut = "Feld 'target' oder 'id' fehlt";
        return false;
    }

    const util::Json& fields = cmd.contains("values") && cmd.at("values").isObject() ? cmd.at("values") : cmd;

    std::lock_guard<std::mutex> lock(mutex_);
    bool matched = false;
    bool touchedBacklight = false;
    bool touchedFront = false;

    const auto& fixtures = patch_.fixtures();
    for (size_t i = 0; i < fixtures.size(); ++i)
    {
        const bool matchAllBacklight = (target == "all_backlight" && fixtures[i].layer == FixtureLayer::Backlight);
        const bool matchAllFront = (target == "all_front" && fixtures[i].layer == FixtureLayer::Front);
        const bool matchAll = (target == "all");
        const bool matchId = (fixtures[i].id == target);

        if (matchAllBacklight || matchAllFront || matchAll || matchId)
        {
            applyFieldsToState(fields, fixtureStates_[i]);
            matched = true;
            if (fixtures[i].layer == FixtureLayer::Backlight)
                touchedBacklight = true;
            else
                touchedFront = true;
        }
    }

    if (!matched)
    {
        if (errOut)
            *errOut = "Unbekanntes Fixture-Ziel: " + target;
        return false;
    }

    if (touchedBacklight)
        sceneEngine_.deactivateBacklightScene();
    if (touchedFront)
        sceneEngine_.setFrontManualOverride(true);

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool DmxEngine::applyRawCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Raw-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    if (cmd.getBool("clear", false))
    {
        rawOverrides_.fill(-1);
        renderFrameLocked();
        stateRevision_.fetch_add(1, std::memory_order_acq_rel);
        return true;
    }

    const int channel = cmd.getInt("channel", -1);
    if (channel < 1 || channel > static_cast<int>(kDmxUniverseSize))
    {
        if (errOut)
            *errOut = "DMX-Kanal muss zwischen 1 und 512 liegen";
        return false;
    }

    if (cmd.at("value").isNull() || cmd.getInt("value", -1) < 0)
    {
        rawOverrides_[static_cast<size_t>(channel - 1)] = -1;
    }
    else
    {
        const int val = std::clamp(cmd.getInt("value", 0), 0, 255);
        rawOverrides_[static_cast<size_t>(channel - 1)] = static_cast<int16_t>(val);
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool DmxEngine::applySettingsCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Settings-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    if (cmd.contains("gammaEnabled"))
        gammaEnabled_ = cmd.getBool("gammaEnabled", gammaEnabled_);
    if (cmd.contains("gamma"))
    {
        const double g = std::clamp(cmd.getNumber("gamma", gammaLut_.gamma()), 0.5, 4.0);
        gammaLut_.setGamma(g);
    }
    if (cmd.contains("blackout"))
        layerController_.setHardBlackout(cmd.getBool("blackout", layerController_.triggers().hardBlackout));
    if (cmd.contains("masterBacklight"))
        masterBacklight_ = clamp01(cmd.getNumber("masterBacklight", masterBacklight_));
    if (cmd.contains("masterFront"))
        masterFront_ = clamp01(cmd.getNumber("masterFront", masterFront_));
    if (cmd.contains("bpm"))
        beatClock_.setBpm(cmd.getNumber("bpm", beatClock_.bpm()), "standalone");
    if (cmd.contains("softBlackoutRampMs"))
    {
        const int rMs = std::clamp(cmd.getInt("softBlackoutRampMs", layerController_.triggers().softBlackoutRampMs), 100, 10000);
        config_.liveTriggers.softBlackoutRampMs = rMs;
        layerController_.setSoftBlackoutRampMs(rMs);
    }
    if (cmd.contains("autoPauseLightOnStop"))
        autoPauseLightOnStop_ = cmd.getBool("autoPauseLightOnStop", autoPauseLightOnStop_);

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool DmxEngine::applyTriggerCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Trigger-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    if (cmd.contains("announce"))
        layerController_.setAnnounce(cmd.getBool("announce", false));
    if (cmd.contains("blinder"))
        layerController_.setBlinder(cmd.getBool("blinder", false));
    if (cmd.contains("backlightBlackout"))
        layerController_.setBacklightBlackout(cmd.getBool("backlightBlackout", false));
    if (cmd.contains("softBlackout"))
        layerController_.setSoftBlackout(cmd.getBool("softBlackout", false));
    if (cmd.contains("softBlackoutRampMs"))
    {
        const int rMs = std::clamp(cmd.getInt("softBlackoutRampMs", 1500), 100, 10000);
        config_.liveTriggers.softBlackoutRampMs = rMs;
        layerController_.setSoftBlackoutRampMs(rMs);
    }
    if (cmd.contains("hardBlackout"))
        layerController_.setHardBlackout(cmd.getBool("hardBlackout", false));

    if (cmd.getBool("resetTriggerConfig", false))
    {
        config_.liveTriggers = LiveTriggerConfig{};
        layerController_.setTriggerConfig(config_.liveTriggers);
    }

    if (cmd.contains("config") && cmd.at("config").isObject())
    {
        const auto& cfg = cmd.at("config");
        auto& lt = config_.liveTriggers;
        lt.announceFrontCw = clamp01(cfg.getNumber("announceFrontCw", lt.announceFrontCw));
        lt.announceFrontWw = clamp01(cfg.getNumber("announceFrontWw", lt.announceFrontWw));
        lt.announceFrontAmber = clamp01(cfg.getNumber("announceFrontAmber", lt.announceFrontAmber));
        lt.announceFrontMinDimmer = clamp01(cfg.getNumber("announceFrontMinDimmer", lt.announceFrontMinDimmer));
        lt.announceBackR = clamp01(cfg.getNumber("announceBackR", lt.announceBackR));
        lt.announceBackG = clamp01(cfg.getNumber("announceBackG", lt.announceBackG));
        lt.announceBackB = clamp01(cfg.getNumber("announceBackB", lt.announceBackB));
        lt.announceBackDimmer = clamp01(cfg.getNumber("announceBackDimmer", lt.announceBackDimmer));
        lt.announceRampMs = std::clamp(cfg.getInt("announceRampMs", lt.announceRampMs), 50, 10000);
        lt.blinderR = clamp01(cfg.getNumber("blinderR", lt.blinderR));
        lt.blinderG = clamp01(cfg.getNumber("blinderG", lt.blinderG));
        lt.blinderB = clamp01(cfg.getNumber("blinderB", lt.blinderB));
        lt.blinderDimmer = clamp01(cfg.getNumber("blinderDimmer", lt.blinderDimmer));
        lt.blinderReleaseMs = std::clamp(cfg.getInt("blinderReleaseMs", lt.blinderReleaseMs), 20, 5000);
        lt.softBlackoutRampMs = std::clamp(cfg.getInt("softBlackoutRampMs", lt.softBlackoutRampMs), 100, 10000);
        layerController_.setTriggerConfig(lt);
    }

    if (cmd.getBool("save", false) && !appConfigPath_.empty())
    {
        if (!config_.saveToFile(appConfigPath_, errOut))
            return false;
    }

    if (cmd.getBool("resetAutoStart", false))
    {
        sceneEngine_.deactivateBacklightScene();
        sceneEngine_.setFrontManualOverride(false);
        AutoStartConfig forced = config_.autoStart;
        forced.enabled = true;
        layerController_.triggerAutoStartLook(forced, patch_.fixtures(), fixtureStates_);
        layerController_.setHardBlackout(false);
        layerController_.setSoftBlackout(false);
        layerController_.setBacklightBlackout(false);
        layerController_.setAnnounce(false);
        layerController_.setBlinder(false);
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool DmxEngine::applyCalibrationCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Kalibrierungs-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    if (cmd.getBool("reset", false))
    {
        patch_.resetCalibrations();
    }
    else if (cmd.contains("profile"))
    {
        const std::string profile = cmd.getString("profile");
        const auto& calMap = patch_.calibrations();
        const auto it = calMap.find(profile);
        if (it == calMap.end())
        {
            if (errOut)
                *errOut = "Unbekanntes Profil fuer Kalibrierung: " + profile;
            return false;
        }
        FixtureCalibration cal = it->second;
        if (cmd.contains("r")) cal.r = clamp01(cmd.getNumber("r", cal.r));
        if (cmd.contains("g")) cal.g = clamp01(cmd.getNumber("g", cal.g));
        if (cmd.contains("b")) cal.b = clamp01(cmd.getNumber("b", cal.b));
        if (cmd.contains("cw")) cal.cw = clamp01(cmd.getNumber("cw", cal.cw));
        if (cmd.contains("ww")) cal.ww = clamp01(cmd.getNumber("ww", cal.ww));
        if (cmd.contains("amber")) cal.amber = clamp01(cmd.getNumber("amber", cal.amber));
        if (cmd.contains("masterMax")) cal.masterMax = clamp01(cmd.getNumber("masterMax", cal.masterMax));
        patch_.setProfileCalibration(profile, cal);
    }

    if (cmd.getBool("save", false))
    {
        if (!patch_.saveCalibrationToFile(patchPath_, errOut))
            return false;
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool DmxEngine::applySceneCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Scene-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const std::string action = cmd.getString("action", cmd.contains("sceneId") ? "activate" : "");

    if (action == "activate")
    {
        const std::string sceneId = cmd.getString("sceneId");
        const int fadeMs = cmd.contains("fadeMs") ? cmd.getInt("fadeMs", -1) : -1;
        if (!sceneEngine_.activateScene(sceneId, fadeMs, &fixtureStates_))
        {
            if (errOut)
                *errOut = "Unbekannte sceneId: " + sceneId;
            return false;
        }
    }
    else if (action == "deactivate")
    {
        sceneEngine_.deactivateBacklightScene();
    }
    else if (action == "tune")
    {
        if (!sceneEngine_.tuneActiveScene(cmd, errOut))
            return false;
        sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);
    }
    else if (action == "save")
    {
        if (!sceneEngine_.saveToFile(scenesPath_, errOut))
            return false;
        sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);
    }
    else if (action == "duplicate")
    {
        const std::string srcId = cmd.getString("sourceId");
        const std::string newId = cmd.getString("newId");
        const std::string newName = cmd.getString("newName");
        if (!sceneEngine_.duplicateScene(srcId, newId, newName, errOut))
            return false;
        if (cmd.getBool("activate", true))
            sceneEngine_.activateScene(newId, 0, &fixtureStates_);
        if (cmd.getBool("save", false) && !scenesPath_.empty())
        {
            if (!sceneEngine_.saveToFile(scenesPath_, errOut))
                return false;
        }
        sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);
    }
    else if (action == "reload")
    {
        if (!sceneEngine_.loadFromFile(scenesPath_, errOut))
            return false;
        sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);
    }
    else if (action == "set_front_lock")
    {
        sceneEngine_.setFrontLock(cmd.getBool("frontLock", false));
    }
    else if (action == "rename" || action == "delete" || action == "move_scene" ||
             action == "create_folder" || action == "rename_folder" ||
             action == "duplicate_folder" || action == "delete_folder" ||
             action == "set_folder_quick_select")
    {
        bool ok = false;
        if (action == "rename")
            ok = sceneEngine_.renameScene(cmd.getString("sceneId"), cmd.getString("newName"), errOut);
        else if (action == "delete")
            ok = sceneEngine_.deleteScene(cmd.getString("sceneId"), errOut);
        else if (action == "move_scene")
            ok = sceneEngine_.moveSceneToFolder(cmd.getString("sceneId"), cmd.getString("folderId"), errOut);
        else if (action == "create_folder")
            ok = sceneEngine_.createFolder(cmd.getString("name"), cmd.getBool("showInQuickSelect", true), nullptr, errOut);
        else if (action == "rename_folder")
            ok = sceneEngine_.renameFolder(cmd.getString("folderId"), cmd.getString("newName"), errOut);
        else if (action == "duplicate_folder")
            ok = sceneEngine_.duplicateFolder(cmd.getString("folderId"), cmd.getString("newName"), nullptr, errOut);
        else if (action == "delete_folder")
            ok = sceneEngine_.deleteFolder(cmd.getString("folderId"), cmd.getBool("deleteScenes", false), errOut);
        else if (action == "set_folder_quick_select")
            ok = sceneEngine_.setFolderQuickSelect(cmd.getString("folderId"), cmd.getBool("showInQuickSelect", true), errOut);

        if (!ok)
            return false;

        if (cmd.getBool("save", true) && !scenesPath_.empty())
        {
            if (!sceneEngine_.saveToFile(scenesPath_, errOut))
                return false;
        }
        sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);
    }
    else
    {
        if (errOut)
            *errOut = "Unbekannte Scene-Aktion: " + action;
        return false;
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool DmxEngine::applyImportDmxc3Command(const util::Json& cmd, int* importedCountOut, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Import-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::vector<engine::SceneDef> imported;
    const std::string xml = cmd.getString("xml");
    const std::string filePath = cmd.getString("filePath");

    if (!xml.empty())
    {
        if (!engine::DmxControl3Importer::importFromXml(xml, imported, errOut))
            return false;
    }
    else if (!filePath.empty())
    {
        if (!engine::DmxControl3Importer::importFromFile(std::filesystem::path(filePath), imported, errOut))
            return false;
    }
    else
    {
        if (errOut)
            *errOut = "Bitte 'xml' oder 'filePath' angeben";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const int merged = sceneEngine_.mergeImportedScenes(imported);
    if (importedCountOut)
        *importedCountOut = merged;
    sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);

    if (cmd.getBool("save", true) && !scenesPath_.empty())
    {
        if (!sceneEngine_.saveToFile(scenesPath_, errOut))
            return false;
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

double DmxEngine::elapsedSec() const noexcept
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - clockStart_).count();
}

void DmxEngine::processMidiMessagesLocked(const std::vector<midi::MidiMessage>& msgs, double nowSec)
{
    for (const auto& m : msgs)
    {
        if (m.kind == midi::MidiMessage::Kind::ClockStart)
        {
            beatClock_.resetToBeatOne();
            sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
            continue;
        }
        if (!midi::MidiInputManager::matchesChannel(m.channel, midiConfig_.channel))
            continue;

        if (m.kind == midi::MidiMessage::Kind::ProgramChange && midiConfig_.programChangeEnabled)
        {
            const auto& list = sceneEngine_.scenes();
            if (m.data1 >= 0 && static_cast<size_t>(m.data1) < list.size())
                sceneEngine_.activateScene(list[static_cast<size_t>(m.data1)].id, -1, &fixtureStates_);
        }
        else if (m.kind == midi::MidiMessage::Kind::ControlChange)
        {
            if (midiConfig_.tapCc >= 0 && m.data1 == midiConfig_.tapCc && m.data2 >= 64)
            {
                beatClock_.tap(nowSec);
                sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
            }
            else if (midiConfig_.beatOneCc >= 0 && m.data1 == midiConfig_.beatOneCc && m.data2 >= 64)
            {
                beatClock_.resetToBeatOne();
                sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
            }
        }
        else if (m.kind == midi::MidiMessage::Kind::NoteOn)
        {
            if (midiConfig_.tapNote >= 0 && m.data1 == midiConfig_.tapNote)
            {
                beatClock_.tap(nowSec);
                sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
            }
        }
    }
}

bool DmxEngine::applyClockCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Clock-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const std::string action = cmd.getString("action");

    if (action == "tap")
    {
        beatClock_.tap(elapsedSec());
        sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
    }
    else if (action == "beat1")
    {
        beatClock_.resetToBeatOne();
        sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
    }
    else if (action == "set_bpm")
    {
        beatClock_.setBpm(cmd.getNumber("bpm", beatClock_.bpm()), cmd.getString("source", "standalone"));
    }
    else
    {
        if (errOut)
            *errOut = "Unbekannte Clock-Aktion: " + action;
        return false;
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

bool DmxEngine::applyMidiCommand(const util::Json& cmd, std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "MIDI-Kommando ist kein JSON-Objekt";
        return false;
    }

    const std::string action = cmd.getString("action", "config");
    if (action == "open")
    {
        const std::string devName = cmd.getString("deviceName");
        bool ok = false;
        if (!devName.empty())
            ok = midiIn_.openByName(devName, errOut);
        else
            ok = midiIn_.openByIndex(cmd.getInt("index", 0), errOut);

        if (!ok)
            return false;

        std::lock_guard<std::mutex> lock(mutex_);
        midiConfig_.deviceName = midiIn_.activeDeviceName();
        midiConfig_.enabled = true;
    }
    else if (action == "close")
    {
        midiIn_.close();
        std::lock_guard<std::mutex> lock(mutex_);
        midiConfig_.deviceName.clear();
    }
    else if (action == "config")
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cmd.contains("channel"))
            midiConfig_.channel = std::clamp(cmd.getInt("channel", midiConfig_.channel), 0, 16);
        if (cmd.contains("programChangeEnabled"))
            midiConfig_.programChangeEnabled = cmd.getBool("programChangeEnabled", midiConfig_.programChangeEnabled);
        if (cmd.contains("tapCc"))
            midiConfig_.tapCc = std::clamp(cmd.getInt("tapCc", midiConfig_.tapCc), -1, 127);
        if (cmd.contains("beatOneCc"))
            midiConfig_.beatOneCc = std::clamp(cmd.getInt("beatOneCc", midiConfig_.beatOneCc), -1, 127);
        if (cmd.contains("tapNote"))
            midiConfig_.tapNote = std::clamp(cmd.getInt("tapNote", midiConfig_.tapNote), -1, 127);
    }
    else if (action == "save")
    {
        std::lock_guard<std::mutex> lock(mutex_);
        config_.midi.enabled = midiConfig_.enabled;
        config_.midi.deviceName = midiConfig_.deviceName;
        config_.midi.channel = midiConfig_.channel;
        config_.midi.programChangeEnabled = midiConfig_.programChangeEnabled;
        config_.midi.tapCc = midiConfig_.tapCc;
        config_.midi.beatOneCc = midiConfig_.beatOneCc;
        config_.midi.tapNote = midiConfig_.tapNote;
        if (!appConfigPath_.empty() && !config_.saveToFile(appConfigPath_, errOut))
            return false;
    }
    else
    {
        if (errOut)
            *errOut = "Unbekannte MIDI-Aktion: " + action;
        return false;
    }

    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

util::Json DmxEngine::buildMidiJsonLocked() const
{
    util::Json m = util::Json::object();
    m["connected"] = midiIn_.isOpen();
    m["deviceName"] = midiIn_.activeDeviceName();
    m["channel"] = midiConfig_.channel;
    m["programChangeEnabled"] = midiConfig_.programChangeEnabled;
    m["tapCc"] = midiConfig_.tapCc;
    m["beatOneCc"] = midiConfig_.beatOneCc;
    m["tapNote"] = midiConfig_.tapNote;
    m["lastEvent"] = midiIn_.lastEvent();
    m["lastError"] = midiIn_.lastError();
    m["rxCount"] = static_cast<int64_t>(midiIn_.rxCount());

    util::Json devArr = util::Json::array();
    for (const auto& name : midi::MidiInputManager::listInputDevices())
        devArr.pushBack(name);
    m["devices"] = std::move(devArr);
    return m;
}

util::Json DmxEngine::getMidiJson() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return buildMidiJsonLocked();
}

std::string DmxEngine::stagePlayerWsPath() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return config_.stagePlayer.wsPath.empty() ? std::string("/ws/stageplayer") : config_.stagePlayer.wsPath;
}

void DmxEngine::setStagePlayerClientCount(int count)
{
    std::lock_guard<std::mutex> lock(mutex_);
    stagePlayerClientCount_ = std::max(0, count);
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
}

util::Json DmxEngine::getStagePlayerHelloJson() const
{
    util::Json hello = util::Json::object();
    hello["type"] = "hello";
    hello["app"] = "StageLight";
    hello["version"] = STAGELIGHT_VERSION;
    util::Json caps = util::Json::array();
    caps.pushBack("scenes");
    caps.pushBack("beatSync");
    caps.pushBack("transportAutomation");
    caps.pushBack("liveTriggers");
    hello["capabilities"] = std::move(caps);
    return hello;
}

util::Json DmxEngine::getSceneLibrarySummaryJson() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    util::Json lib = sceneEngine_.librarySummaryJson();
    lib["version"] = static_cast<int64_t>(sceneLibraryRevision_.load(std::memory_order_acquire));
    return lib;
}

bool DmxEngine::applyStagePlayerMessage(const util::Json& msg, util::Json* replyOut, std::string* errOut)
{
    if (!msg.isObject())
    {
        if (errOut)
            *errOut = "StagePlayer-Nachricht ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    ++stagePlayerRxCount_;
    const std::string type = msg.getString("type");

    if (type == "transport_state")
    {
        const std::string newState = msg.getString("state", "stopped");
        const bool wasPlaying = (stagePlayerTransportState_ == "playing");
        stagePlayerTransportState_ = newState;

        if (msg.contains("songId"))
            stagePlayerSongId_ = msg.getString("songId");
        if (msg.contains("songName"))
            stagePlayerSongName_ = msg.getString("songName");
        if (msg.contains("positionMs"))
            stagePlayerPositionMs_ = std::max<int64_t>(0, static_cast<int64_t>(std::llround(msg.getNumber("positionMs", static_cast<double>(stagePlayerPositionMs_)))));

        if (msg.contains("bpm"))
        {
            const double bpm = msg.getNumber("bpm", 0.0);
            if (bpm >= 30.0 && bpm <= 300.0)
                beatClock_.setBpm(bpm, "stageplayer");
        }

        if (newState == "stopped" && autoPauseLightOnStop_ && (wasPlaying || msg.getBool("forcePauseLight", false)))
        {
            if (!sceneEngine_.activateScene(config_.stagePlayer.pauseSceneId, config_.stagePlayer.pauseFadeMs, &fixtureStates_))
                layerController_.setAnnounce(true);
        }
    }
    else if (type == "beat_sync")
    {
        const double bpm = msg.getNumber("bpm", beatClock_.bpm());
        const int beatInBar = msg.getInt("beatInBar", 1);
        beatClock_.onExternalBeat(bpm, beatInBar, "stageplayer");
        sceneEngine_.syncBeatPhase(beatClock_.beatPhase());
    }
    else if (type == "trigger_scene")
    {
        const std::string sceneId = msg.getString("sceneId");
        const int fadeMs = msg.contains("fadeMs") ? msg.getInt("fadeMs", -1) : -1;
        if (!sceneEngine_.activateScene(sceneId, fadeMs, &fixtureStates_))
        {
            if (errOut)
                *errOut = "Unbekannte sceneId: " + sceneId;
            return false;
        }
    }
    else if (type == "request_library")
    {
        if (replyOut)
        {
            *replyOut = sceneEngine_.librarySummaryJson();
            (*replyOut)["version"] = static_cast<int64_t>(sceneLibraryRevision_.load(std::memory_order_acquire));
        }
        return true;
    }
    else if (type == "ping")
    {
        if (replyOut)
        {
            *replyOut = util::Json::object();
            (*replyOut)["type"] = "pong";
            if (msg.contains("ts"))
                (*replyOut)["ts"] = msg.at("ts");
        }
        return true;
    }
    else
    {
        if (errOut)
            *errOut = "Unbekannter StagePlayer-Nachrichtentyp: " + type;
        return false;
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

void DmxEngine::releaseMomentaryTriggers()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (layerController_.triggers().blinder)
    {
        layerController_.releaseMomentary();
        renderFrameLocked();
        stateRevision_.fetch_add(1, std::memory_order_acq_rel);
    }
}

void DmxEngine::setBlackout(bool enabled)
{
    std::lock_guard<std::mutex> lock(mutex_);
    layerController_.setHardBlackout(enabled);
    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);
}

std::array<uint8_t, kDmxUniverseSize> DmxEngine::currentUniverse() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastUniverse_;
}

util::Json DmxEngine::getScenesJson() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return sceneEngine_.toJson();
}

util::Json DmxEngine::getSnapshotJson() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    util::Json root = util::Json::object();
    root["type"] = "state_snapshot";
    root["version"] = STAGELIGHT_VERSION;
    root["revision"] = static_cast<int64_t>(stateRevision_.load(std::memory_order_acquire));

    const auto& trig = layerController_.triggers();

    util::Json engine = util::Json::object();
    engine["running"] = running_.load(std::memory_order_acquire);
    engine["targetFps"] = config_.targetFps;
    engine["actualFps"] = actualFps_;
    engine["frameCount"] = static_cast<int64_t>(frameCount_.load(std::memory_order_acquire));
    engine["gammaEnabled"] = gammaEnabled_;
    engine["gamma"] = gammaLut_.gamma();
    engine["blackout"] = trig.hardBlackout;
    engine["masterBacklight"] = masterBacklight_;
    engine["masterFront"] = masterFront_;
    root["engine"] = std::move(engine);

    util::Json trigObj = util::Json::object();
    trigObj["announce"] = trig.announce;
    trigObj["announceBlend"] = layerController_.announceBlend();
    trigObj["blinder"] = trig.blinder;
    trigObj["blinderBlend"] = layerController_.blinderBlend();
    trigObj["backlightBlackout"] = trig.backlightBlackout;
    trigObj["softBlackout"] = trig.softBlackout;
    trigObj["softBlackoutGain"] = layerController_.softBlackoutGain();
    trigObj["softBlackoutRampMs"] = trig.softBlackoutRampMs;
    trigObj["hardBlackout"] = trig.hardBlackout;
    trigObj["autoStartGain"] = layerController_.autoStartGain();
    {
        const auto& lt = layerController_.triggerConfig();
        util::Json ltObj = util::Json::object();
        ltObj["announceFrontCw"] = lt.announceFrontCw;
        ltObj["announceFrontWw"] = lt.announceFrontWw;
        ltObj["announceFrontAmber"] = lt.announceFrontAmber;
        ltObj["announceFrontMinDimmer"] = lt.announceFrontMinDimmer;
        ltObj["announceBackR"] = lt.announceBackR;
        ltObj["announceBackG"] = lt.announceBackG;
        ltObj["announceBackB"] = lt.announceBackB;
        ltObj["announceBackDimmer"] = lt.announceBackDimmer;
        ltObj["announceRampMs"] = lt.announceRampMs;
        ltObj["blinderR"] = lt.blinderR;
        ltObj["blinderG"] = lt.blinderG;
        ltObj["blinderB"] = lt.blinderB;
        ltObj["blinderDimmer"] = lt.blinderDimmer;
        ltObj["blinderReleaseMs"] = lt.blinderReleaseMs;
        ltObj["softBlackoutRampMs"] = lt.softBlackoutRampMs;
        trigObj["config"] = std::move(ltObj);
    }
    root["triggers"] = std::move(trigObj);

    util::Json syncObj = util::Json::object();
    syncObj["connected"] = (stagePlayerClientCount_ > 0);
    syncObj["stagePlayerClients"] = stagePlayerClientCount_;
    syncObj["transportState"] = stagePlayerTransportState_;
    syncObj["songId"] = stagePlayerSongId_;
    syncObj["songName"] = stagePlayerSongName_;
    syncObj["positionMs"] = stagePlayerPositionMs_;
    syncObj["autoPauseLightOnStop"] = autoPauseLightOnStop_;
    syncObj["pauseSceneId"] = config_.stagePlayer.pauseSceneId;
    syncObj["rxCount"] = static_cast<int64_t>(stagePlayerRxCount_);
    syncObj["source"] = beatClock_.source();
    syncObj["freewheel"] = beatClock_.isFreewheel();
    syncObj["bpm"] = beatClock_.bpm();
    syncObj["beatInBar"] = beatClock_.beatInBar();
    syncObj["barIndex"] = static_cast<int64_t>(beatClock_.barIndex());
    syncObj["beatPhase"] = beatClock_.beatPhase();
    syncObj["beatPulse"] = beatClock_.beatPulse();
    syncObj["tapCount"] = beatClock_.tapCount();
    root["sync"] = std::move(syncObj);

    root["midi"] = buildMidiJsonLocked();

    util::Json fx5 = util::Json::object();
    fx5["connected"] = fx5_.isConnected();
    fx5["mode"] = static_cast<int>(config_.fx5Mode);
    fx5["txPackets"] = static_cast<int64_t>(fx5_.txPacketCount());
    fx5["reconnects"] = static_cast<int64_t>(fx5_.reconnectCount());
    fx5["devicePath"] = fx5_.devicePathUtf8();
    fx5["lastError"] = fx5_.lastError();
    root["fx5"] = std::move(fx5);

    util::Json patchInfo = util::Json::object();
    patchInfo["confirmed"] = patch_.isConfirmed();
    patchInfo["overlapCount"] = static_cast<int>(patch_.overlaps().size());
    root["patch"] = std::move(patchInfo);

    util::Json calRoot = util::Json::object();
    for (const auto& [profName, cal] : patch_.calibrations())
    {
        util::Json cObj = util::Json::object();
        cObj["r"] = cal.r;
        cObj["g"] = cal.g;
        cObj["b"] = cal.b;
        cObj["cw"] = cal.cw;
        cObj["ww"] = cal.ww;
        cObj["amber"] = cal.amber;
        cObj["masterMax"] = cal.masterMax;
        calRoot[profName] = std::move(cObj);
    }
    root["calibration"] = std::move(calRoot);

    root["scenes"] = sceneEngine_.toJson();

    util::Json fixturesArr = util::Json::array();
    const auto& fixtures = patch_.fixtures();
    for (size_t i = 0; i < fixtures.size(); ++i)
    {
        const auto& fc = fixtures[i];
        const auto& baseSt = fixtureStates_[i];
        const auto& effSt = (i < effectiveStates_.size()) ? effectiveStates_[i] : baseSt;

        util::Json fObj = util::Json::object();
        fObj["id"] = fc.id;
        fObj["name"] = fc.name;
        fObj["layer"] = (fc.layer == FixtureLayer::Front) ? "front" : "backlight";
        fObj["profile"] = fc.profile;
        fObj["mode"] = fc.mode;
        fObj["startAddress"] = fc.startAddress;
        fObj["endAddress"] = fc.endAddress();
        {
            util::Json chArr = util::Json::array();
            for (const auto& chName : fc.channels)
                chArr.pushBack(chName);
            fObj["channels"] = std::move(chArr);
        }

        util::Json stateObj = util::Json::object();
        stateObj["r"] = baseSt.r;
        stateObj["g"] = baseSt.g;
        stateObj["b"] = baseSt.b;
        stateObj["cw"] = baseSt.cw;
        stateObj["ww"] = baseSt.ww;
        stateObj["amber"] = baseSt.amber;
        stateObj["dimmer"] = baseSt.dimmer;
        stateObj["strobe"] = baseSt.strobe;
        fObj["state"] = std::move(stateObj);

        const bool cutThis = effHardBlackout_ || (effBacklightBlackout_ && fc.layer == FixtureLayer::Backlight);
        const double layerMaster = cutThis ? 0.0 : ((fc.layer == FixtureLayer::Front) ? effMasterFront_ : effMasterBacklight_);
        const double effectiveDimmer = effSt.dimmer * layerMaster * fc.calibration.masterMax;

        util::Json previewObj = util::Json::object();
        if (fc.layer == FixtureLayer::Backlight)
        {
            previewObj["r"] = static_cast<int>(std::lround(clamp01(effSt.r * fc.calibration.r * effectiveDimmer) * 255.0));
            previewObj["g"] = static_cast<int>(std::lround(clamp01(effSt.g * fc.calibration.g * effectiveDimmer) * 255.0));
            previewObj["b"] = static_cast<int>(std::lround(clamp01(effSt.b * fc.calibration.b * effectiveDimmer) * 255.0));
        }
        else
        {
            const double cw = effSt.cw * fc.calibration.cw;
            const double ww = effSt.ww * fc.calibration.ww;
            const double amb = effSt.amber * fc.calibration.amber;
            const double rLin = clamp01(cw * 0.85 + ww * 1.00 + amb * 1.00) * effectiveDimmer;
            const double gLin = clamp01(cw * 0.93 + ww * 0.78 + amb * 0.56) * effectiveDimmer;
            const double bLin = clamp01(cw * 1.00 + ww * 0.44 + amb * 0.08) * effectiveDimmer;
            previewObj["r"] = static_cast<int>(std::lround(rLin * 255.0));
            previewObj["g"] = static_cast<int>(std::lround(gLin * 255.0));
            previewObj["b"] = static_cast<int>(std::lround(bLin * 255.0));
        }
        fObj["preview"] = std::move(previewObj);

        fixturesArr.pushBack(std::move(fObj));
    }
    root["fixtures"] = std::move(fixturesArr);

    util::Json dmxArr = util::Json::array();
    for (size_t ch = 0; ch < 64; ++ch)
        dmxArr.pushBack(static_cast<int>(lastUniverse_[ch]));
    root["dmxChannels"] = std::move(dmxArr);

    util::Json rawArr = util::Json::array();
    for (size_t ch = 0; ch < 64; ++ch)
    {
        if (rawOverrides_[ch] >= 0)
        {
            util::Json entry = util::Json::object();
            entry["channel"] = static_cast<int>(ch + 1);
            entry["value"] = static_cast<int>(rawOverrides_[ch]);
            rawArr.pushBack(std::move(entry));
        }
    }
    root["rawOverrides"] = std::move(rawArr);

    return root;
}

std::filesystem::path DmxEngine::backupsDir() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return backupsDir_;
}

bool DmxEngine::buildBackupJson(
    const std::string& scope,
    const std::string& label,
    util::Json& outDoc,
    std::string* errOut) const
{
    std::lock_guard<std::mutex> lock(mutex_);

    const util::Json scenesDoc = sceneEngine_.toFileJson();
    const util::Json patchDoc = patch_.toFileJson();

    util::Json appCfgDoc;
    bool hasAppCfg = false;
    if (!appConfigPath_.empty() && std::filesystem::exists(appConfigPath_))
    {
        if (util::BackupManager::readJsonFile(appConfigPath_, appCfgDoc, nullptr))
            hasAppCfg = true;
    }

    util::BackupCreateOptions opts;
    opts.scope = (scope == "scenes_only") ? "scenes_only" : "full";
    opts.kind = "manual";
    opts.label = label;

    return util::BackupManager::buildBackupJson(
        &scenesDoc,
        &patchDoc,
        hasAppCfg ? &appCfgDoc : nullptr,
        opts,
        outDoc,
        errOut);
}

bool DmxEngine::createLocalBackup(
    const std::string& scope,
    const std::string& label,
    util::BackupInfo* infoOut,
    std::string* errOut)
{
    util::Json doc;
    if (!buildBackupJson(scope, label, doc, errOut))
        return false;

    std::filesystem::path dir;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        dir = backupsDir_;
    }
    return util::BackupManager::saveBackupToDirectory(
        dir,
        doc,
        util::BackupManager::prefixForKind("manual"),
        infoOut,
        errOut);
}

bool DmxEngine::createAutoBackupIfChanged(
    std::string* createdFilenameOut,
    std::string* errOut)
{
    util::BackupPaths paths;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        paths.scenesPath = scenesPath_;
        paths.patchPath = patchPath_;
        paths.appConfigPath = appConfigPath_;
        paths.backupsDir = backupsDir_;
    }
    return util::BackupManager::createAutoBackupIfChanged(paths, 10, createdFilenameOut, errOut);
}

util::Json DmxEngine::listLocalBackupsJson() const
{
    std::filesystem::path dir;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        dir = backupsDir_;
    }

    util::Json root = util::Json::object();
    root["ok"] = true;
    root["backupsDir"] = dir.string();
    util::Json arr = util::Json::array();
    for (const auto& info : util::BackupManager::listBackups(dir))
        arr.pushBack(util::BackupManager::backupInfoToJson(info));
    root["backups"] = std::move(arr);
    return root;
}

bool DmxEngine::readLocalBackupRaw(
    const std::string& filename,
    std::string& outRawJson,
    std::string* errOut) const
{
    std::filesystem::path dir;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        dir = backupsDir_;
    }

    if (dir.empty())
    {
        if (errOut)
            *errOut = "Kein Backup-Verzeichnis konfiguriert";
        return false;
    }
    if (!util::BackupManager::isValidBackupFilename(filename))
    {
        if (errOut)
            *errOut = "Ungueltiger Backup-Dateiname";
        return false;
    }

    const std::filesystem::path p = dir / filename;
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs)
    {
        if (errOut)
            *errOut = "Backup-Datei nicht gefunden: " + filename;
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    outRawJson = oss.str();
    return true;
}

bool DmxEngine::deleteLocalBackup(const std::string& filename, std::string* errOut)
{
    std::filesystem::path dir;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        dir = backupsDir_;
    }
    return util::BackupManager::deleteBackupFromDirectory(dir, filename, errOut);
}

bool DmxEngine::applyBackupRestore(
    const util::Json& cmd,
    util::BackupRestoreResult* resultOut,
    std::string* errOut)
{
    if (!cmd.isObject())
    {
        if (errOut)
            *errOut = "Restore-Kommando ist kein JSON-Objekt";
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    util::Json rawDoc;
    const std::string filename = cmd.getString("filename");
    if (!filename.empty())
    {
        if (!util::BackupManager::loadBackupFromDirectory(backupsDir_, filename, rawDoc, errOut))
            return false;
    }
    else if (cmd.contains("backup") && cmd.at("backup").isObject())
    {
        rawDoc = cmd.at("backup");
    }
    else
    {
        if (errOut)
            *errOut = "Bitte 'filename' oder 'backup'-Objekt angeben";
        return false;
    }

    util::BackupRestoreOptions opts;
    opts.restoreScenes = cmd.getBool("restoreScenes", true);
    opts.restorePatch = cmd.getBool("restorePatch", true);
    opts.restoreAppConfig = cmd.getBool("restoreAppConfig", true);
    opts.createSafetyBackup = cmd.getBool("createSafetyBackup", true);

    util::BackupPaths paths;
    paths.scenesPath = scenesPath_;
    paths.patchPath = patchPath_;
    paths.appConfigPath = appConfigPath_;
    paths.backupsDir = backupsDir_;

    util::BackupRestoreResult res;
    if (!util::BackupManager::restoreBackupToDisk(paths, rawDoc, opts, &res, errOut))
        return false;

    if (res.restoredScenes)
    {
        if (!sceneEngine_.loadFromFile(scenesPath_, errOut))
            return false;
        sceneLibraryRevision_.fetch_add(1, std::memory_order_acq_rel);
    }

    if (res.restoredPatch)
    {
        PatchModel newPatch;
        if (!newPatch.loadFromFile(patchPath_, errOut))
            return false;

        bool layoutChanged = (patch_.fixtures().size() != newPatch.fixtures().size());
        if (!layoutChanged)
        {
            for (size_t i = 0; i < patch_.fixtures().size(); ++i)
            {
                if (patch_.fixtures()[i].id != newPatch.fixtures()[i].id ||
                    patch_.fixtures()[i].layer != newPatch.fixtures()[i].layer)
                {
                    layoutChanged = true;
                    break;
                }
            }
        }

        patch_ = std::move(newPatch);
        if (layoutChanged)
        {
            layerController_.initialize(config_.autoStart, patch_.fixtures(), fixtureStates_);
    layerController_.setTriggerConfig(config_.liveTriggers);
            rawOverrides_.fill(-1);
        }
    }

    if (res.restoredAppConfig)
    {
        AppConfig newCfg;
        if (!AppConfig::loadFromFile(appConfigPath_, newCfg, errOut))
            return false;

        res.restartRecommended =
            (newCfg.port != config_.port ||
             newCfg.bindAddress != config_.bindAddress ||
             newCfg.targetFps != config_.targetFps ||
             newCfg.webRoot != config_.webRoot);

        config_.gamma = newCfg.gamma;
        gammaLut_.setGamma(config_.gamma);
        config_.autoStart = newCfg.autoStart;
        config_.stagePlayer = newCfg.stagePlayer;
        autoPauseLightOnStop_ = config_.stagePlayer.autoPauseLightOnStop;
        config_.midi = newCfg.midi;
        config_.liveTriggers = newCfg.liveTriggers;
        layerController_.setTriggerConfig(config_.liveTriggers);
        midiConfig_.enabled = config_.midi.enabled;
        midiConfig_.deviceName = config_.midi.deviceName;
        midiConfig_.channel = config_.midi.channel;
        midiConfig_.programChangeEnabled = config_.midi.programChangeEnabled;
        midiConfig_.tapCc = config_.midi.tapCc;
        midiConfig_.beatOneCc = config_.midi.beatOneCc;
        midiConfig_.tapNote = config_.midi.tapNote;
        config_.fx5VendorId = newCfg.fx5VendorId;
        config_.fx5ProductId = newCfg.fx5ProductId;
        config_.fx5Mode = newCfg.fx5Mode;
        config_.reconnectIntervalMs = newCfg.reconnectIntervalMs;
    }

    renderFrameLocked();
    stateRevision_.fetch_add(1, std::memory_order_acq_rel);

    if (resultOut)
        *resultOut = res;
    return true;
}

} // namespace stagelight::dmx
