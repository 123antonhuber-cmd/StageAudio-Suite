#pragma once

#include "Dmx/Fx5HidDriver.h"
#include "Dmx/GammaLut.h"
#include "Dmx/PatchModel.h"
#include "Engine/BeatClock.h"
#include "Engine/LayerController.h"
#include "Engine/SceneEngine.h"
#include "Midi/MidiInputManager.h"
#include "Util/BackupManager.h"
#include "Util/Json.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace stagelight::dmx
{

class DmxEngine
{
public:
    DmxEngine() = default;
    ~DmxEngine();

    DmxEngine(const DmxEngine&) = delete;
    DmxEngine& operator=(const DmxEngine&) = delete;

    void initialize(
        const AppConfig& config,
        PatchModel patch,
        std::filesystem::path patchPath = {},
        std::filesystem::path scenesPath = {},
        std::filesystem::path appConfigPath = {},
        std::filesystem::path backupsDir = {});
    bool start();
    void stop();

    bool isRunning() const noexcept { return running_.load(std::memory_order_acquire); }
    uint64_t frameCount() const noexcept { return frameCount_.load(std::memory_order_acquire); }
    uint64_t stateRevision() const noexcept { return stateRevision_.load(std::memory_order_acquire); }
    uint64_t sceneLibraryRevision() const noexcept { return sceneLibraryRevision_.load(std::memory_order_acquire); }

    std::string stagePlayerWsPath() const;
    void setStagePlayerClientCount(int count);
    util::Json getStagePlayerHelloJson() const;
    util::Json getSceneLibrarySummaryJson() const;
    bool applyStagePlayerMessage(const util::Json& msg, util::Json* replyOut = nullptr, std::string* errOut = nullptr);

    bool applyFixtureCommand(const util::Json& cmd, std::string* errOut = nullptr);
    bool applyRawCommand(const util::Json& cmd, std::string* errOut = nullptr);
    bool applySettingsCommand(const util::Json& cmd, std::string* errOut = nullptr);
    bool applyTriggerCommand(const util::Json& cmd, std::string* errOut = nullptr);
    bool applyCalibrationCommand(const util::Json& cmd, std::string* errOut = nullptr);
    bool applySceneCommand(const util::Json& cmd, std::string* errOut = nullptr);
    bool applyImportDmxc3Command(const util::Json& cmd, int* importedCountOut = nullptr, std::string* errOut = nullptr);
    bool applyClockCommand(const util::Json& cmd, std::string* errOut = nullptr);
    bool applyMidiCommand(const util::Json& cmd, std::string* errOut = nullptr);
    void releaseMomentaryTriggers();

    void setBlackout(bool enabled);
    std::array<uint8_t, kDmxUniverseSize> currentUniverse() const;
    util::Json getSnapshotJson() const;
    util::Json getScenesJson() const;
    util::Json getMidiJson() const;
    const engine::SceneEngine& sceneEngine() const noexcept { return sceneEngine_; }

    std::filesystem::path backupsDir() const;
    bool buildBackupJson(
        const std::string& scope,
        const std::string& label,
        util::Json& outDoc,
        std::string* errOut = nullptr) const;
    bool createLocalBackup(
        const std::string& scope,
        const std::string& label,
        util::BackupInfo* infoOut = nullptr,
        std::string* errOut = nullptr);
    bool createAutoBackupIfChanged(
        std::string* createdFilenameOut = nullptr,
        std::string* errOut = nullptr);
    util::Json listLocalBackupsJson() const;
    bool readLocalBackupRaw(
        const std::string& filename,
        std::string& outRawJson,
        std::string* errOut = nullptr) const;
    bool deleteLocalBackup(
        const std::string& filename,
        std::string* errOut = nullptr);
    bool applyBackupRestore(
        const util::Json& cmd,
        util::BackupRestoreResult* resultOut = nullptr,
        std::string* errOut = nullptr);

private:
    void renderLoop();
    void renderFrameLocked();
    double elapsedSec() const noexcept;
    void processMidiMessagesLocked(const std::vector<midi::MidiMessage>& msgs, double nowSec);
    util::Json buildMidiJsonLocked() const;
    static void applyFieldsToState(const util::Json& fields, FixtureState& st);

    mutable std::mutex mutex_;
    AppConfig config_;
    PatchModel patch_;
    std::filesystem::path patchPath_;
    std::filesystem::path scenesPath_;
    std::filesystem::path appConfigPath_;
    std::filesystem::path backupsDir_;
    GammaLut gammaLut_ { 2.2 };
    Fx5HidDriver fx5_;
    engine::LayerController layerController_;
    engine::SceneEngine sceneEngine_;
    engine::BeatClock beatClock_;
    midi::MidiInputManager midiIn_;
    midi::MidiConfig midiConfig_;

    std::chrono::steady_clock::time_point clockStart_ { std::chrono::steady_clock::now() };
    std::vector<FixtureState> fixtureStates_;
    std::vector<FixtureState> effectiveStates_;
    std::array<int16_t, kDmxUniverseSize> rawOverrides_ {};
    std::array<uint8_t, kDmxUniverseSize> lastUniverse_ {};

    bool gammaEnabled_ { true };
    double masterBacklight_ { 1.0 };
    double masterFront_ { 1.0 };
    double effMasterBacklight_ { 1.0 };
    double effMasterFront_ { 1.0 };
    bool effHardBlackout_ { false };
    bool effBacklightBlackout_ { false };
    double actualFps_ { 0.0 };
    double hotReloadAccumSec_ { 0.0 };

    int stagePlayerClientCount_ { 0 };
    std::string stagePlayerTransportState_ { "stopped" };
    std::string stagePlayerSongId_;
    std::string stagePlayerSongName_;
    int64_t stagePlayerPositionMs_ { 0 };
    bool autoPauseLightOnStop_ { true };
    uint64_t stagePlayerRxCount_ { 0 };

    std::atomic<bool> running_ { false };
    std::atomic<bool> stopRequested_ { false };
    std::atomic<uint64_t> frameCount_ { 0 };
    std::atomic<uint64_t> stateRevision_ { 1 };
    std::atomic<uint64_t> sceneLibraryRevision_ { 1 };
    std::thread renderThread_;
};

} // namespace stagelight::dmx
