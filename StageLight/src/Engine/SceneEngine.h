#pragma once

#include "Dmx/PatchModel.h"
#include "Util/Json.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace stagelight::engine
{

struct RgbColor
{
    double r { 0.0 };
    double g { 0.0 };
    double b { 0.0 };
};

struct FrontSceneSpec
{
    bool enabled { false };
    double cw { 0.25 };
    double ww { 1.0 };
    double amber { 0.35 };
    double dimmer { 0.50 };
};

struct BacklightSceneSpec
{
    std::vector<RgbColor> palette { RgbColor{ 1.0, 0.47, 0.16 } };
    std::string pattern { "static" };
    std::string groupMode { "single" };
    std::string tempoDivider { "1x" };
    double intensity { 0.80 };
    double spread { 1.0 };
    double depth { 0.75 };
    double saturation { 1.0 };
    double warmth { 0.0 };
    double strobe { 0.0 };
};

struct SceneFolderDef
{
    std::string id;
    std::string name;
    bool showInQuickSelect { true };
};

struct SceneDef
{
    std::string id;
    std::string name;
    std::string category { "song" };
    int fadeInMs { 600 };
    FrontSceneSpec front;
    BacklightSceneSpec backlight;

    util::Json toJson() const;
    static bool fromJson(const util::Json& obj, SceneDef& out, std::string* errOut = nullptr);
};

class SceneEngine
{
public:
    bool loadFromFile(const std::filesystem::path& path, std::string* errOut = nullptr);
    bool loadFromJson(const util::Json& root, std::string* errOut = nullptr);
    bool checkHotReload();
    bool saveToFile(const std::filesystem::path& path, std::string* errOut = nullptr);

    bool activateScene(
        const std::string& sceneId,
        int fadeMsOverride = -1,
        const std::vector<dmx::FixtureState>* currentStates = nullptr);
    void deactivateBacklightScene() noexcept;
    void setFrontLock(bool locked) noexcept { frontLock_ = locked; }
    void setFrontManualOverride(bool active) noexcept { frontManualOverride_ = active; }

    bool updateScene(const SceneDef& updated, bool createIfMissing = false);
    bool tuneActiveScene(const util::Json& patch, std::string* errOut = nullptr);
    bool duplicateScene(const std::string& sourceId, const std::string& newId, const std::string& newName, std::string* errOut = nullptr);
    bool renameScene(const std::string& sceneId, const std::string& newName, std::string* errOut = nullptr);
    bool deleteScene(const std::string& sceneId, std::string* errOut = nullptr);
    bool moveSceneToFolder(const std::string& sceneId, const std::string& folderId, std::string* errOut = nullptr);

    bool createFolder(const std::string& name, bool showInQuickSelect = true, std::string* createdIdOut = nullptr, std::string* errOut = nullptr);
    bool renameFolder(const std::string& folderId, const std::string& newName, std::string* errOut = nullptr);
    bool duplicateFolder(const std::string& sourceFolderId, const std::string& newName, std::string* createdIdOut = nullptr, std::string* errOut = nullptr);
    bool deleteFolder(const std::string& folderId, bool deleteScenes = false, std::string* errOut = nullptr);
    bool setFolderQuickSelect(const std::string& folderId, bool showInQuickSelect, std::string* errOut = nullptr);

    int mergeImportedScenes(const std::vector<SceneDef>& imported);

    // Advances beat phase and crossfade progress. Returns true if animated or crossfading.
    bool tick(double dtSec, double bpm) noexcept;
    void syncBeatPhase(double phase) noexcept { beatPhase_ = phase; }
    bool tickCrossfadeOnly(double dtSec) noexcept;

    void applyToStates(
        const std::vector<dmx::FixtureConfig>& fixtures,
        std::vector<dmx::FixtureState>& ioStates) const noexcept;

    static double tempoDividerMultiplier(const std::string& div) noexcept;
    static RgbColor applyColorTuning(RgbColor c, double saturation, double warmth) noexcept;
    static dmx::FixtureState synthesizePar(
        const BacklightSceneSpec& spec,
        double beatPhase,
        size_t parIdx,
        size_t parCount) noexcept;

    const std::vector<SceneDef>& scenes() const noexcept { return scenes_; }
    const std::vector<SceneFolderDef>& folders() const noexcept { return folders_; }
    const std::string& activeSceneId() const noexcept { return activeSceneId_; }
    bool isBacklightSceneActive() const noexcept { return backlightActive_; }
    bool isFrontLock() const noexcept { return frontLock_; }
    double crossfadeProgress() const noexcept { return crossfadeT_; }
    double beatPhase() const noexcept { return beatPhase_; }
    uint64_t reloadCount() const noexcept { return reloadCount_; }
    const std::string& lastReloadError() const noexcept { return lastReloadError_; }

    const SceneDef* findScene(const std::string& id) const noexcept;
    util::Json toJson() const;
    util::Json toFileJson() const;
    util::Json librarySummaryJson() const;

private:
    SceneDef* findSceneMut(const std::string& id) noexcept;
    SceneFolderDef* findFolderMut(const std::string& id) noexcept;
    const SceneFolderDef* findFolder(const std::string& id) const noexcept;
    void ensureDefaultFolders();
    std::string makeUniqueId(const std::string& baseSlug, bool isFolder) const;
    void applySingleScene(
        const SceneDef& scene,
        double phase,
        const std::vector<dmx::FixtureConfig>& fixtures,
        std::vector<dmx::FixtureState>& ioStates) const noexcept;

    std::filesystem::path scenesPath_;
    std::filesystem::file_time_type lastWriteTime_ {};
    bool hasWriteTime_ { false };
    uint64_t reloadCount_ { 0 };
    std::string lastReloadError_;

    std::vector<SceneFolderDef> folders_;
    std::vector<SceneDef> scenes_;
    std::string activeSceneId_;
    std::string previousSceneId_;
    bool backlightActive_ { false };
    bool frontLock_ { false };
    bool frontManualOverride_ { false };

    double beatPhase_ { 0.0 };
    double crossfadeT_ { 1.0 };
    int crossfadeDurationMs_ { 600 };
    std::vector<dmx::FixtureState> fadeFromManual_;
    bool fadeFromManualValid_ { false };
};

} // namespace stagelight::engine
