#pragma once

#include "Dmx/PatchModel.h"
#include "Engine/SceneEngine.h"
#include "Util/Json.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace stagelight::util
{

struct BackupPaths
{
    std::filesystem::path scenesPath;
    std::filesystem::path patchPath;
    std::filesystem::path appConfigPath;
    std::filesystem::path backupsDir;
};

struct BackupCreateOptions
{
    std::string scope { "full" }; // "full" | "scenes_only"
    std::string label;
    std::string kind { "manual" }; // "manual" | "auto" | "pre_restore"
};

struct BackupRestoreOptions
{
    bool restoreScenes { true };
    bool restorePatch { true };
    bool restoreAppConfig { true };
    bool createSafetyBackup { true };
};

struct BackupInfo
{
    std::string filename;
    std::string kind;
    std::string createdAt;
    std::string label;
    std::string scope;
    std::string contentHash;
    uint64_t sizeBytes { 0 };
    int sceneCount { 0 };
    int folderCount { 0 };
    int fixtureCount { 0 };
    bool includesScenes { false };
    bool includesPatch { false };
    bool includesAppConfig { false };
    bool valid { false };
};

struct BackupRestoreResult
{
    bool restoredScenes { false };
    bool restoredPatch { false };
    bool restoredAppConfig { false };
    bool restartRecommended { false };
    std::string safetyBackupFilename;
    int sceneCount { 0 };
    int folderCount { 0 };
    int fixtureCount { 0 };
};

class BackupManager
{
public:
    static bool isValidBackupFilename(const std::string& name);

    static bool readJsonFile(
        const std::filesystem::path& path,
        Json& out,
        std::string* errOut = nullptr);

    static bool writeJsonFileAtomic(
        const std::filesystem::path& path,
        const Json& doc,
        std::string* errOut = nullptr);

    static bool buildBackupJson(
        const Json* scenesDoc,
        const Json* patchDoc,
        const Json* appConfigDoc,
        const BackupCreateOptions& opts,
        Json& outDoc,
        std::string* errOut = nullptr);

    static bool buildBackupJsonFromFiles(
        const BackupPaths& paths,
        const BackupCreateOptions& opts,
        Json& outDoc,
        std::string* errOut = nullptr);

    static bool saveBackupToDirectory(
        const std::filesystem::path& backupsDir,
        const Json& backupDoc,
        const std::string& filenamePrefix,
        BackupInfo* infoOut = nullptr,
        std::string* errOut = nullptr);

    static std::vector<BackupInfo> listBackups(const std::filesystem::path& backupsDir);

    static bool loadBackupFromDirectory(
        const std::filesystem::path& backupsDir,
        const std::string& filename,
        Json& outDoc,
        std::string* errOut = nullptr);

    static bool deleteBackupFromDirectory(
        const std::filesystem::path& backupsDir,
        const std::string& filename,
        std::string* errOut = nullptr);

    static void pruneByPrefix(
        const std::filesystem::path& backupsDir,
        const std::string& prefix,
        size_t maxKeep);

    static bool createAutoBackupIfChanged(
        const BackupPaths& paths,
        size_t maxAutoBackups = 10,
        std::string* createdFilenameOut = nullptr,
        std::string* errOut = nullptr);

    static bool normalizeBackupDocument(
        const Json& inputDoc,
        Json& normalizedOut,
        std::string* errOut = nullptr);

    static bool validateRestorePayload(
        const Json& backupDoc,
        const BackupRestoreOptions& opts,
        engine::SceneEngine* validatedScenesOut = nullptr,
        dmx::PatchModel* validatedPatchOut = nullptr,
        dmx::AppConfig* validatedConfigOut = nullptr,
        Json* scenesFileDocOut = nullptr,
        Json* patchFileDocOut = nullptr,
        Json* appConfigFileDocOut = nullptr,
        std::string* errOut = nullptr);

    static bool restoreBackupToDisk(
        const BackupPaths& paths,
        const Json& backupDoc,
        const BackupRestoreOptions& opts,
        BackupRestoreResult* resultOut = nullptr,
        std::string* errOut = nullptr);

    static Json backupInfoToJson(const BackupInfo& info);
    static std::string makeExportFilename(const std::string& scope);
    static std::string prefixForKind(const std::string& kind);
};

} // namespace stagelight::util
