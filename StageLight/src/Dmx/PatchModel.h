#pragma once

#include "Dmx/GammaLut.h"
#include "Util/Json.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace stagelight::dmx
{

constexpr size_t kDmxUniverseSize = 512;

struct AutoStartConfig
{
    bool enabled { true };
    double frontCw { 0.25 };
    double frontWw { 1.0 };
    double frontAmber { 0.35 };
    double frontDimmer { 0.35 };
    double backlightR { 1.0 };
    double backlightG { 0.47 };
    double backlightB { 0.16 };
    double backlightDimmer { 0.25 };
    std::string backlightSceneId { "auto_start_warm" };
    int fadeInMs { 1500 };
};

struct LiveTriggerConfig
{
    double announceFrontCw { 0.25 };
    double announceFrontWw { 1.0 };
    double announceFrontAmber { 0.35 };
    double announceFrontMinDimmer { 0.85 };
    double announceBackR { 1.0 };
    double announceBackG { 0.55 };
    double announceBackB { 0.20 };
    double announceBackDimmer { 0.25 };
    int announceRampMs { 800 };

    double blinderR { 1.0 };
    double blinderG { 0.88 };
    double blinderB { 0.72 };
    double blinderDimmer { 1.0 };
    int blinderReleaseMs { 180 };

    int softBlackoutRampMs { 1500 };
};

struct MidiSettingsConfig
{
    bool enabled { true };
    std::string deviceName {};
    int channel { 0 };
    bool programChangeEnabled { true };
    int tapCc { 64 };
    int beatOneCc { 65 };
    int tapNote { -1 };
};

struct StagePlayerBridgeConfig
{
    std::string wsPath { "/ws/stageplayer" };
    int latencyLeadMs { 15 };
    bool autoPauseLightOnStop { true };
    std::string pauseSceneId { "pause_warm" };
    int pauseFadeMs { 900 };
};

struct AppConfig
{
    std::string bindAddress { "0.0.0.0" };
    int port { 8090 };
    std::string webRoot { "web" };

    int targetFps { 40 };
    double gamma { 2.2 };

    uint16_t fx5VendorId { 0x16C0 };
    uint16_t fx5ProductId { 0x088B };
    uint8_t fx5Mode { 2 };
    int reconnectIntervalMs { 1000 };

    AutoStartConfig autoStart;
    LiveTriggerConfig liveTriggers;
    MidiSettingsConfig midi;
    StagePlayerBridgeConfig stagePlayer;

    util::Json toJson() const;
    bool saveToFile(const std::filesystem::path& path, std::string* errOut = nullptr) const;
    static bool loadFromFile(const std::filesystem::path& path, AppConfig& out, std::string* errOut = nullptr);
    static bool loadFromJson(const util::Json& root, AppConfig& out, std::string* errOut = nullptr);
};

struct FixtureCalibration
{
    double r { 1.0 };
    double g { 1.0 };
    double b { 1.0 };
    double cw { 1.0 };
    double ww { 1.0 };
    double amber { 1.0 };
    double masterMax { 1.0 };
};

enum class FixtureLayer
{
    Backlight,
    Front
};

struct FixtureConfig
{
    std::string id;
    std::string name;
    FixtureLayer layer { FixtureLayer::Backlight };
    std::string profile;
    std::string mode;
    int startAddress { 1 }; // 1-based DMX address (1..512)
    std::vector<std::string> channels;
    FixtureCalibration calibration;

    int endAddress() const noexcept
    {
        return startAddress + static_cast<int>(channels.size()) - 1;
    }
};

struct FixtureState
{
    double r { 0.0 };
    double g { 0.0 };
    double b { 0.0 };
    double cw { 0.0 };
    double ww { 0.0 };
    double amber { 0.0 };
    double dimmer { 1.0 };
    double strobe { 0.0 };
    double macro { 0.0 };
    double speed { 0.0 };
    double autoMode { 0.0 };
};

class PatchModel
{
public:
    bool loadFromFile(const std::filesystem::path& path, std::string* errOut = nullptr);
    bool loadFromJson(const util::Json& root, std::string* errOut = nullptr);

    bool isConfirmed() const noexcept { return confirmed_; }
    const std::vector<FixtureConfig>& fixtures() const noexcept { return fixtures_; }
    const std::map<std::string, FixtureCalibration>& calibrations() const noexcept { return calibrations_; }
    bool hasOverlaps() const noexcept { return !overlaps_.empty(); }
    const std::vector<std::string>& overlaps() const noexcept { return overlaps_; }

    int findFixtureIndex(const std::string& id) const noexcept;
    bool setProfileCalibration(const std::string& profile, const FixtureCalibration& cal);
    void resetCalibrations();
    util::Json toFileJson() const;
    bool saveCalibrationToFile(const std::filesystem::path& path, std::string* errOut = nullptr) const;

    void renderUniverse(
        const std::vector<FixtureState>& states,
        const GammaLut& gammaLut,
        bool gammaEnabled,
        bool blackoutGlobal,
        bool blackoutBacklight,
        double masterBacklight,
        double masterFront,
        const std::array<int16_t, kDmxUniverseSize>& rawOverrides,
        std::array<uint8_t, kDmxUniverseSize>& outUniverse) const noexcept;

private:
    bool confirmed_ { false };
    util::Json rawRoot_;
    std::map<std::string, FixtureCalibration> calibrations_;
    std::vector<FixtureConfig> fixtures_;
    std::vector<std::string> overlaps_;
};

} // namespace stagelight::dmx
