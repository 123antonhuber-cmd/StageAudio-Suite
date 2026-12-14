#include "Dmx/PatchModel.h"
#include "Util/PlatformWin32.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace stagelight::dmx
{

namespace
{

uint16_t parseHexOrDecUint16(const util::Json& v, uint16_t fallback)
{
    if (v.isNumber())
        return static_cast<uint16_t>(std::clamp(v.asInt(fallback), 0, 65535));
    if (v.isString())
    {
        const std::string& s = v.asString();
        if (s.empty())
            return fallback;
        char* endPtr = nullptr;
        const unsigned long parsed = std::strtoul(s.c_str(), &endPtr, 0);
        if (endPtr != s.c_str() && *endPtr == '\0' && parsed <= 65535)
            return static_cast<uint16_t>(parsed);
    }
    return fallback;
}

double clamp01(double v) noexcept
{
    return std::clamp(v, 0.0, 1.0);
}

uint8_t linearByte(double v01) noexcept
{
    const long rounded = std::lround(clamp01(v01) * 255.0);
    return static_cast<uint8_t>(std::clamp<long>(rounded, 0, 255));
}

std::string formatHexUint16(uint16_t v)
{
    std::ostringstream oss;
    oss << "0x" << std::uppercase << std::hex << std::setw(4) << std::setfill('0') << static_cast<unsigned int>(v);
    return oss.str();
}

bool writeJsonAtomic(const std::filesystem::path& path, const util::Json& doc, const char* label, std::string* errOut)
{
    if (path.empty())
    {
        if (errOut)
            *errOut = std::string("Kein Pfad fuer ") + label + " angegeben";
        return false;
    }

    const std::string serialized = doc.dump(2) + "\n";
    std::filesystem::path tmpPath = path;
    tmpPath += ".tmp";

    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs)
        {
            if (errOut)
                *errOut = "Temporaere Datei konnte nicht erstellt werden: " + tmpPath.string();
            return false;
        }
        ofs.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
        ofs.flush();
        if (!ofs.good())
        {
            if (errOut)
                *errOut = "Fehler beim Schreiben von: " + tmpPath.string();
            return false;
        }
    }

    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        if (errOut)
            *errOut = std::string("Atomares Ersetzen von ") + label + " fehlgeschlagen (Win32 " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

} // namespace

bool AppConfig::loadFromFile(const std::filesystem::path& path, AppConfig& out, std::string* errOut)
{
    util::Json root;
    if (!util::Json::parseFile(path.string(), root, errOut))
        return false;
    return loadFromJson(root, out, errOut);
}

bool AppConfig::loadFromJson(const util::Json& root, AppConfig& out, std::string* errOut)
{
    if (!root.isObject())
    {
        if (errOut)
            *errOut = "app_config.json ist kein JSON-Objekt";
        return false;
    }

    const auto& server = root.at("server");
    if (server.isObject())
    {
        out.bindAddress = server.getString("bindAddress", out.bindAddress);
        out.port = std::clamp(server.getInt("port", out.port), 1, 65535);
        out.webRoot = server.getString("webRoot", out.webRoot);
    }

    const auto& dmx = root.at("dmx");
    if (dmx.isObject())
    {
        out.targetFps = std::clamp(dmx.getInt("targetFps", out.targetFps), 10, 60);
        out.gamma = std::clamp(dmx.getNumber("gamma", out.gamma), 0.5, 4.0);
        const auto& fx5 = dmx.at("fx5");
        if (fx5.isObject())
        {
            out.fx5VendorId = parseHexOrDecUint16(fx5.at("vendorId"), out.fx5VendorId);
            out.fx5ProductId = parseHexOrDecUint16(fx5.at("productId"), out.fx5ProductId);
            out.fx5Mode = static_cast<uint8_t>(std::clamp(fx5.getInt("mode", out.fx5Mode), 0, 7));
            out.reconnectIntervalMs = std::clamp(fx5.getInt("reconnectIntervalMs", out.reconnectIntervalMs), 200, 30000);
        }
    }

    const auto& autoStart = root.at("autoStartLook");
    if (autoStart.isObject())
    {
        out.autoStart.enabled = autoStart.getBool("enabled", out.autoStart.enabled);
        out.autoStart.frontCw = clamp01(autoStart.getNumber("frontCw", out.autoStart.frontCw));
        out.autoStart.frontWw = clamp01(autoStart.getNumber("frontWw", out.autoStart.frontWw));
        out.autoStart.frontAmber = clamp01(autoStart.getNumber("frontAmber", out.autoStart.frontAmber));
        out.autoStart.frontDimmer = clamp01(autoStart.getNumber("frontDimmer", out.autoStart.frontDimmer));
        out.autoStart.backlightR = clamp01(autoStart.getNumber("backlightR", out.autoStart.backlightR));
        out.autoStart.backlightG = clamp01(autoStart.getNumber("backlightG", out.autoStart.backlightG));
        out.autoStart.backlightB = clamp01(autoStart.getNumber("backlightB", out.autoStart.backlightB));
        out.autoStart.backlightDimmer = clamp01(autoStart.getNumber("backlightDimmer", out.autoStart.backlightDimmer));
        out.autoStart.backlightSceneId = autoStart.getString("backlightSceneId", out.autoStart.backlightSceneId);
        out.autoStart.fadeInMs = std::clamp(autoStart.getInt("fadeInMs", out.autoStart.fadeInMs), 100, 10000);
    }

    const auto& trigObj = root.at("liveTriggers");
    if (trigObj.isObject())
    {
        const auto& ann = trigObj.at("announce");
        if (ann.isObject())
        {
            out.liveTriggers.announceFrontCw = clamp01(ann.getNumber("frontCw", out.liveTriggers.announceFrontCw));
            out.liveTriggers.announceFrontWw = clamp01(ann.getNumber("frontWw", out.liveTriggers.announceFrontWw));
            out.liveTriggers.announceFrontAmber = clamp01(ann.getNumber("frontAmber", out.liveTriggers.announceFrontAmber));
            out.liveTriggers.announceFrontMinDimmer = clamp01(ann.getNumber("frontMinDimmer", out.liveTriggers.announceFrontMinDimmer));
            out.liveTriggers.announceBackR = clamp01(ann.getNumber("backR", out.liveTriggers.announceBackR));
            out.liveTriggers.announceBackG = clamp01(ann.getNumber("backG", out.liveTriggers.announceBackG));
            out.liveTriggers.announceBackB = clamp01(ann.getNumber("backB", out.liveTriggers.announceBackB));
            out.liveTriggers.announceBackDimmer = clamp01(ann.getNumber("backDimmer", out.liveTriggers.announceBackDimmer));
            out.liveTriggers.announceRampMs = std::clamp(ann.getInt("rampMs", out.liveTriggers.announceRampMs), 50, 10000);
        }
        const auto& bln = trigObj.at("blinder");
        if (bln.isObject())
        {
            out.liveTriggers.blinderR = clamp01(bln.getNumber("r", out.liveTriggers.blinderR));
            out.liveTriggers.blinderG = clamp01(bln.getNumber("g", out.liveTriggers.blinderG));
            out.liveTriggers.blinderB = clamp01(bln.getNumber("b", out.liveTriggers.blinderB));
            out.liveTriggers.blinderDimmer = clamp01(bln.getNumber("dimmer", out.liveTriggers.blinderDimmer));
            out.liveTriggers.blinderReleaseMs = std::clamp(bln.getInt("releaseMs", out.liveTriggers.blinderReleaseMs), 20, 5000);
        }
        out.liveTriggers.softBlackoutRampMs = std::clamp(
            trigObj.getInt("softBlackoutRampMs", out.liveTriggers.softBlackoutRampMs), 100, 10000);
    }

    const auto& midiObj = root.at("midi");
    if (midiObj.isObject())
    {
        out.midi.enabled = midiObj.getBool("enabled", out.midi.enabled);
        out.midi.deviceName = midiObj.getString("deviceName", out.midi.deviceName);
        out.midi.channel = std::clamp(midiObj.getInt("channel", out.midi.channel), 0, 16);
        out.midi.programChangeEnabled = midiObj.getBool("programChangeEnabled", out.midi.programChangeEnabled);
        out.midi.tapCc = std::clamp(midiObj.getInt("tapCc", out.midi.tapCc), -1, 127);
        out.midi.beatOneCc = std::clamp(midiObj.getInt("beatOneCc", out.midi.beatOneCc), -1, 127);
        out.midi.tapNote = std::clamp(midiObj.getInt("tapNote", out.midi.tapNote), -1, 127);
    }

    const auto& spObj = root.at("stagePlayer");
    if (spObj.isObject())
    {
        std::string wsPath = spObj.getString("wsPath", out.stagePlayer.wsPath);
        if (!wsPath.empty())
        {
            if (wsPath.front() != '/')
                wsPath = "/" + wsPath;
            out.stagePlayer.wsPath = wsPath;
        }
        out.stagePlayer.latencyLeadMs = std::clamp(spObj.getInt("latencyLeadMs", out.stagePlayer.latencyLeadMs), 0, 250);
        out.stagePlayer.autoPauseLightOnStop = spObj.getBool("autoPauseLightOnStop", out.stagePlayer.autoPauseLightOnStop);
        const std::string pauseId = spObj.getString("pauseSceneId", out.stagePlayer.pauseSceneId);
        if (!pauseId.empty())
            out.stagePlayer.pauseSceneId = pauseId;
        out.stagePlayer.pauseFadeMs = std::clamp(spObj.getInt("pauseFadeMs", out.stagePlayer.pauseFadeMs), 0, 10000);
    }

    return true;
}

util::Json AppConfig::toJson() const
{
    util::Json root = util::Json::object();

    util::Json srv = util::Json::object();
    srv["bindAddress"] = bindAddress;
    srv["port"] = port;
    srv["webRoot"] = webRoot;
    root["server"] = std::move(srv);

    util::Json dmxObj = util::Json::object();
    dmxObj["targetFps"] = targetFps;
    dmxObj["gamma"] = gamma;
    util::Json fx5 = util::Json::object();
    fx5["vendorId"] = formatHexUint16(fx5VendorId);
    fx5["productId"] = formatHexUint16(fx5ProductId);
    fx5["mode"] = static_cast<int>(fx5Mode);
    fx5["reconnectIntervalMs"] = reconnectIntervalMs;
    dmxObj["fx5"] = std::move(fx5);
    root["dmx"] = std::move(dmxObj);

    util::Json spObj = util::Json::object();
    spObj["wsPath"] = stagePlayer.wsPath;
    spObj["latencyLeadMs"] = stagePlayer.latencyLeadMs;
    spObj["autoPauseLightOnStop"] = stagePlayer.autoPauseLightOnStop;
    spObj["pauseSceneId"] = stagePlayer.pauseSceneId;
    spObj["pauseFadeMs"] = stagePlayer.pauseFadeMs;
    root["stagePlayer"] = std::move(spObj);

    util::Json autoObj = util::Json::object();
    autoObj["enabled"] = autoStart.enabled;
    autoObj["frontCw"] = autoStart.frontCw;
    autoObj["frontWw"] = autoStart.frontWw;
    autoObj["frontAmber"] = autoStart.frontAmber;
    autoObj["frontDimmer"] = autoStart.frontDimmer;
    autoObj["backlightR"] = autoStart.backlightR;
    autoObj["backlightG"] = autoStart.backlightG;
    autoObj["backlightB"] = autoStart.backlightB;
    autoObj["backlightDimmer"] = autoStart.backlightDimmer;
    autoObj["backlightSceneId"] = autoStart.backlightSceneId;
    autoObj["fadeInMs"] = autoStart.fadeInMs;
    root["autoStartLook"] = std::move(autoObj);

    util::Json midiObj = util::Json::object();
    midiObj["enabled"] = midi.enabled;
    midiObj["deviceName"] = midi.deviceName;
    midiObj["channel"] = midi.channel;
    midiObj["programChangeEnabled"] = midi.programChangeEnabled;
    midiObj["tapCc"] = midi.tapCc;
    midiObj["beatOneCc"] = midi.beatOneCc;
    midiObj["tapNote"] = midi.tapNote;
    root["midi"] = std::move(midiObj);

    util::Json trigObj = util::Json::object();
    util::Json annObj = util::Json::object();
    annObj["frontCw"] = liveTriggers.announceFrontCw;
    annObj["frontWw"] = liveTriggers.announceFrontWw;
    annObj["frontAmber"] = liveTriggers.announceFrontAmber;
    annObj["frontMinDimmer"] = liveTriggers.announceFrontMinDimmer;
    annObj["backR"] = liveTriggers.announceBackR;
    annObj["backG"] = liveTriggers.announceBackG;
    annObj["backB"] = liveTriggers.announceBackB;
    annObj["backDimmer"] = liveTriggers.announceBackDimmer;
    annObj["rampMs"] = liveTriggers.announceRampMs;
    trigObj["announce"] = std::move(annObj);

    util::Json blnObj = util::Json::object();
    blnObj["r"] = liveTriggers.blinderR;
    blnObj["g"] = liveTriggers.blinderG;
    blnObj["b"] = liveTriggers.blinderB;
    blnObj["dimmer"] = liveTriggers.blinderDimmer;
    blnObj["releaseMs"] = liveTriggers.blinderReleaseMs;
    trigObj["blinder"] = std::move(blnObj);
    trigObj["softBlackoutRampMs"] = liveTriggers.softBlackoutRampMs;
    root["liveTriggers"] = std::move(trigObj);

    return root;
}

bool AppConfig::saveToFile(const std::filesystem::path& path, std::string* errOut) const
{
    return writeJsonAtomic(path, toJson(), "app_config.json", errOut);
}

bool PatchModel::loadFromFile(const std::filesystem::path& path, std::string* errOut)
{
    util::Json root;
    if (!util::Json::parseFile(path.string(), root, errOut))
        return false;
    return loadFromJson(root, errOut);
}

bool PatchModel::loadFromJson(const util::Json& root, std::string* errOut)
{
    if (!root.isObject())
    {
        if (errOut)
            *errOut = "patch.json ist kein JSON-Objekt";
        return false;
    }

    rawRoot_ = root;
    confirmed_ = root.getBool("confirmed", false);
    fixtures_.clear();
    overlaps_.clear();
    calibrations_.clear();

    const auto& profilesObj = root.at("profiles");
    if (!profilesObj.isObject())
    {
        if (errOut)
            *errOut = "patch.json: 'profiles' fehlt oder ist kein Objekt";
        return false;
    }

    for (const auto& [profName, _] : profilesObj.asObject())
        calibrations_.insert_or_assign(profName, FixtureCalibration{});

    const auto& calObj = root.at("calibration");
    if (calObj.isObject())
    {
        for (const auto& [profName, calVal] : calObj.asObject())
        {
            if (!calVal.isObject())
                continue;
            FixtureCalibration cal;
            cal.r = clamp01(calVal.getNumber("r", 1.0));
            cal.g = clamp01(calVal.getNumber("g", 1.0));
            cal.b = clamp01(calVal.getNumber("b", 1.0));
            cal.cw = clamp01(calVal.getNumber("cw", 1.0));
            cal.ww = clamp01(calVal.getNumber("ww", 1.0));
            cal.amber = clamp01(calVal.getNumber("amber", 1.0));
            cal.masterMax = clamp01(calVal.getNumber("masterMax", 1.0));
            calibrations_.insert_or_assign(profName, cal);
        }
    }

    const auto& fixturesArr = root.at("fixtures");
    if (!fixturesArr.isArray())
    {
        if (errOut)
            *errOut = "patch.json: 'fixtures' fehlt oder ist kein Array";
        return false;
    }

    std::array<std::string, kDmxUniverseSize> channelOwner {};

    for (const auto& item : fixturesArr.asArray())
    {
        if (!item.isObject())
            continue;

        FixtureConfig fc;
        fc.id = item.getString("id");
        fc.name = item.getString("name", fc.id);
        const std::string layerStr = item.getString("layer", "backlight");
        fc.layer = (layerStr == "front") ? FixtureLayer::Front : FixtureLayer::Backlight;
        fc.profile = item.getString("profile");
        fc.mode = item.getString("mode");
        fc.startAddress = item.getInt("startAddress", 1);

        if (fc.id.empty() || fc.profile.empty() || fc.mode.empty())
        {
            if (errOut)
                *errOut = "Fixture mit leerer id/profile/mode in patch.json";
            return false;
        }

        const auto& prof = profilesObj.at(fc.profile);
        if (!prof.isObject())
        {
            if (errOut)
                *errOut = "Unbekanntes Profil '" + fc.profile + "' fuer Fixture '" + fc.id + "'";
            return false;
        }

        const auto& modesObj = prof.at("modes");
        const auto& modeArr = modesObj.at(fc.mode);
        if (!modeArr.isArray() || modeArr.asArray().empty())
        {
            if (errOut)
                *errOut = "Unbekannter Modus '" + fc.mode + "' im Profil '" + fc.profile + "'";
            return false;
        }

        for (const auto& ch : modeArr.asArray())
            fc.channels.push_back(ch.asString());

        if (fc.startAddress < 1 || fc.endAddress() > static_cast<int>(kDmxUniverseSize))
        {
            if (errOut)
                *errOut = "DMX-Adresse ausserhalb 1..512 fuer Fixture '" + fc.id + "'";
            return false;
        }

        if (const auto it = calibrations_.find(fc.profile); it != calibrations_.end())
            fc.calibration = it->second;

        for (size_t chIdx = 0; chIdx < fc.channels.size(); ++chIdx)
        {
            const int dmxCh = fc.startAddress + static_cast<int>(chIdx);
            std::string& owner = channelOwner[static_cast<size_t>(dmxCh - 1)];
            if (!owner.empty())
            {
                overlaps_.push_back(
                    "DMX-Kanal " + std::to_string(dmxCh) + " doppelt belegt: '" + owner + "' und '" + fc.id + "'");
            }
            else
            {
                owner = fc.id;
            }
        }

        fixtures_.push_back(std::move(fc));
    }

    return true;
}

int PatchModel::findFixtureIndex(const std::string& id) const noexcept
{
    for (size_t i = 0; i < fixtures_.size(); ++i)
    {
        if (fixtures_[i].id == id)
            return static_cast<int>(i);
    }
    return -1;
}

bool PatchModel::setProfileCalibration(const std::string& profile, const FixtureCalibration& cal)
{
    if (calibrations_.find(profile) == calibrations_.end())
        return false;

    FixtureCalibration clean;
    clean.r = clamp01(cal.r);
    clean.g = clamp01(cal.g);
    clean.b = clamp01(cal.b);
    clean.cw = clamp01(cal.cw);
    clean.ww = clamp01(cal.ww);
    clean.amber = clamp01(cal.amber);
    clean.masterMax = clamp01(cal.masterMax);

    calibrations_[profile] = clean;
    for (auto& fc : fixtures_)
    {
        if (fc.profile == profile)
            fc.calibration = clean;
    }
    return true;
}

void PatchModel::resetCalibrations()
{
    for (auto& [_, cal] : calibrations_)
        cal = FixtureCalibration{};
    for (auto& fc : fixtures_)
        fc.calibration = FixtureCalibration{};
}

util::Json PatchModel::toFileJson() const
{
    util::Json doc = rawRoot_.isObject() ? rawRoot_ : util::Json::object();
    util::Json calObj = util::Json::object();

    for (const auto& [profName, cal] : calibrations_)
    {
        util::Json entry = util::Json::object();
        if (profName.find("par") != std::string::npos)
        {
            entry["r"] = cal.r;
            entry["g"] = cal.g;
            entry["b"] = cal.b;
        }
        else
        {
            entry["cw"] = cal.cw;
            entry["ww"] = cal.ww;
            entry["amber"] = cal.amber;
        }
        entry["masterMax"] = cal.masterMax;
        calObj[profName] = std::move(entry);
    }
    doc["calibration"] = std::move(calObj);
    return doc;
}

bool PatchModel::saveCalibrationToFile(const std::filesystem::path& path, std::string* errOut) const
{
    return writeJsonAtomic(path, toFileJson(), "patch.json", errOut);
}

void PatchModel::renderUniverse(
    const std::vector<FixtureState>& states,
    const GammaLut& gammaLut,
    bool gammaEnabled,
    bool blackoutGlobal,
    bool blackoutBacklight,
    double masterBacklight,
    double masterFront,
    const std::array<int16_t, kDmxUniverseSize>& rawOverrides,
    std::array<uint8_t, kDmxUniverseSize>& outUniverse) const noexcept
{
    outUniverse.fill(0);

    if (!blackoutGlobal)
    {
        const double blMaster = blackoutBacklight ? 0.0 : clamp01(masterBacklight);
        const double frMaster = clamp01(masterFront);

        const size_t count = std::min(fixtures_.size(), states.size());
        for (size_t i = 0; i < count; ++i)
        {
            const FixtureConfig& fc = fixtures_[i];
            if (blackoutBacklight && fc.layer == FixtureLayer::Backlight)
                continue;

            const FixtureState& st = states[i];
            const double layerMaster = (fc.layer == FixtureLayer::Front) ? frMaster : blMaster;
            const bool hasDimmerChannel =
                std::find(fc.channels.begin(), fc.channels.end(), "dimmer") != fc.channels.end();
            const double colorScale = hasDimmerChannel ? 1.0 : layerMaster;
            const double dimmerScale = hasDimmerChannel ? layerMaster : 1.0;

            for (size_t chOffset = 0; chOffset < fc.channels.size(); ++chOffset)
            {
                const int dmxIndex = (fc.startAddress - 1) + static_cast<int>(chOffset);
                if (dmxIndex < 0 || dmxIndex >= static_cast<int>(kDmxUniverseSize))
                    continue;

                const std::string& role = fc.channels[chOffset];
                uint8_t outByte = 0;

                if (role == "r")
                    outByte = gammaLut.applyNormalized(st.r * fc.calibration.r * colorScale, gammaEnabled);
                else if (role == "g")
                    outByte = gammaLut.applyNormalized(st.g * fc.calibration.g * colorScale, gammaEnabled);
                else if (role == "b")
                    outByte = gammaLut.applyNormalized(st.b * fc.calibration.b * colorScale, gammaEnabled);
                else if (role == "cw")
                    outByte = gammaLut.applyNormalized(st.cw * fc.calibration.cw * colorScale, gammaEnabled);
                else if (role == "ww")
                    outByte = gammaLut.applyNormalized(st.ww * fc.calibration.ww * colorScale, gammaEnabled);
                else if (role == "amber")
                    outByte = gammaLut.applyNormalized(st.amber * fc.calibration.amber * colorScale, gammaEnabled);
                else if (role == "dimmer")
                    outByte = gammaLut.applyNormalized(st.dimmer * dimmerScale * fc.calibration.masterMax, gammaEnabled);
                else if (role == "strobe")
                    outByte = linearByte(st.strobe);
                else if (role == "macro")
                    outByte = linearByte(st.macro);
                else if (role == "speed")
                    outByte = linearByte(st.speed);
                else if (role == "auto")
                    outByte = linearByte(st.autoMode);

                outUniverse[static_cast<size_t>(dmxIndex)] = outByte;
            }
        }

        for (size_t ch = 0; ch < kDmxUniverseSize; ++ch)
        {
            if (rawOverrides[ch] >= 0 && rawOverrides[ch] <= 255)
                outUniverse[ch] = static_cast<uint8_t>(rawOverrides[ch]);
        }
    }
}

} // namespace stagelight::dmx
