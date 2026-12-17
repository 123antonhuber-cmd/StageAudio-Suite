#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace stagesync
{

inline juce::String utf8(const char* s)
{
    return juce::String::fromUTF8(s);
}

enum class TargetKind : int
{
    BackupPc    = 0,
    UsbSsd      = 1,
    CloudFolder = 2
};

enum class AmpelState : int
{
    Unconfigured = 0,
    Offline      = 1,
    GreenOk      = 2,
    AmberWarning = 3,
    RedError     = 4
};

struct SourceGroup
{
    juce::String id;
    juce::String displayName;
    juce::String sourcePath;
    juce::String archiveSlug;
    bool isBuiltIn { true };
    bool forbidOnBackupPc { false };
};

struct TargetConfig
{
    TargetKind kind { TargetKind::BackupPc };
    juce::String displayName;
    juce::String primaryPath;
    juce::String secondaryStageLightPath;
    std::map<juce::String, juce::String> customBackupPcGroupPaths;
    juce::String usbVolumeGuid;
    juce::String usbRelativeFolder;
    std::map<juce::String, bool> enabledGroups;
    int maxVersionsToKeep { 15 };
    int warnAfterDays { 7 };
    juce::String lastSyncIso;
    juce::String lastSyncNote;
    int64_t lastTotalBytes { 0 };
    int lastTotalFiles { 0 };

    bool isGroupEnabled(const juce::String& groupId) const noexcept
    {
        auto it = enabledGroups.find(groupId);
        return (it != enabledGroups.end()) ? it->second : false;
    }
};

enum class DiffAction : int
{
    Added    = 0,
    Modified = 1,
    Deleted  = 2
};

struct DiffEntry
{
    juce::String groupId;
    juce::String groupName;
    juce::String archiveSlug;
    juce::String relativePath;
    juce::File sourceFile;
    juce::File targetFile;
    DiffAction action { DiffAction::Added };
    int64_t sizeBytes { 0 };
    int64_t oldSizeBytes { 0 };
};

struct DiffPlan
{
    TargetKind targetKind { TargetKind::BackupPc };
    juce::String resolvedTargetRoot;
    bool ok { false };
    juce::String errorMessage;
    juce::StringArray warnings;
    std::vector<DiffEntry> entries;
    int addedCount { 0 };
    int modifiedCount { 0 };
    int deletedCount { 0 };
    int unchangedCount { 0 };
    int64_t unchangedBytes { 0 };
    int64_t bytesToCopy { 0 };

    bool hasChanges() const noexcept
    {
        return (addedCount + modifiedCount + deletedCount) > 0;
    }
};

struct SyncProgress
{
    double fraction { 0.0 };
    juce::String phaseText;
    juce::String currentFile;
};

struct SyncResult
{
    bool ok { false };
    bool cancelled { false };
    juce::String errorMessage;
    juce::String runId;
    juce::String finishedIso;
    int copiedFiles { 0 };
    int hardlinkedFiles { 0 };
    int archivedOldFiles { 0 };
    int deletedFiles { 0 };
    int prunedVersions { 0 };
    int64_t copiedBytes { 0 };
    int64_t totalMirroredBytes { 0 };
    int totalMirroredFiles { 0 };
};

struct VerifyResult
{
    bool ok { false };
    bool cancelled { false };
    int checkedFiles { 0 };
    int mismatchedFiles { 0 };
    int missingFiles { 0 };
    juce::StringArray errorDetails;
};

struct VersionRunInfo
{
    juce::String runId;
    juce::String createdAtIso;
    juce::String note;
    bool isFullSnapshot { false };
    juce::File folder;
    int addedCount { 0 };
    int modifiedCount { 0 };
    int deletedCount { 0 };
    int64_t totalBytes { 0 };
};

struct VersionFileEntry
{
    juce::String relativePath;
    juce::String groupSlug;
    juce::File storedFile;
    int64_t sizeBytes { 0 };
    juce::Time modifiedTime;
    juce::String changeKind;
};

struct TargetHealthInfo
{
    AmpelState state { AmpelState::Unconfigured };
    juce::String headline;
    juce::String detail;
    juce::File resolvedPath;
    juce::StringArray activeCloudProcesses;
};

inline juce::String getStagePlayerAppDataPath()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("StagePlayerPro")
        .getFullPathName();
}

inline juce::String getDefaultStageLightConfigPath()
{
    const auto localApp = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getParentDirectory()
        .getChildFile("Local");
    const juce::File installedUser = localApp.getChildFile("Programs/StageAudio/StageLight/config");
    if (installedUser.isDirectory())
        return installedUser.getFullPathName();

    const juce::File installedMachine("C:\\Program Files\\StageAudio\\StageLight\\config");
    if (installedMachine.isDirectory())
        return installedMachine.getFullPathName();

    juce::File dir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    for (int depth = 0; depth <= 4; ++depth)
    {
        const juce::File siblingCfg = dir.getChildFile("StageLight/config");
        if (siblingCfg.isDirectory())
            return siblingCfg.getFullPathName();
        const juce::File parent = dir.getParentDirectory();
        if (parent == dir)
            break;
        dir = parent;
    }

    return installedUser.getFullPathName();
}

inline std::vector<SourceGroup> createDefaultSourceGroups()
{
    std::vector<SourceGroup> groups;

    groups.push_back({
        "songs",
        utf8("Stageplayer Songs (Audio, MIDI, beats/lights/wing.json & Bibliothek)"),
        "C:\\Daten\\Live System\\Stageplayer\\Songs",
        "Stageplayer/Songs",
        true,
        false
    });
    groups.push_back({
        "sp_backups",
        utf8("Stageplayer Backups (Show- & Komplett-Exporte)"),
        "C:\\Daten\\Live System\\Stageplayer\\Backups",
        "Stageplayer/Backups",
        true,
        false
    });
    groups.push_back({
        "stagelight",
        utf8("StageLight Konfiguration & Szenen (scenes.json, patch.json)"),
        getDefaultStageLightConfigPath(),
        "StageLight/config",
        true,
        false
    });
    groups.push_back({
        "archiv_wav",
        utf8("Archiv (Originale WAV-Dateien)"),
        "C:\\Daten\\Live System\\Stageplayer\\Archiv",
        "Stageplayer/Archiv",
        true,
        false
    });
    groups.push_back({
        "song_archiv",
        utf8("Song Archiv (Ausgemusterte Songs)"),
        "C:\\Daten\\Live System\\Stageplayer\\Song Archiv",
        "Stageplayer/Song Archiv",
        true,
        false
    });
    groups.push_back({
        "host_appconfig",
        utf8("Haupt-PC StagePlayerPro App-Config (%APPDATA%)"),
        getStagePlayerAppDataPath(),
        "HauptPC_AppConfig/StagePlayerPro",
        true,
        true
    });

    return groups;
}

inline std::array<TargetConfig, 3> createDefaultTargets()
{
    TargetConfig backupPc;
    backupPc.kind = TargetKind::BackupPc;
    backupPc.displayName = utf8("Backup-PC (LAN / Freigabe)");
    backupPc.maxVersionsToKeep = 20;
    backupPc.warnAfterDays = 7;
    backupPc.enabledGroups = {
        { "songs", true },
        { "sp_backups", true },
        { "stagelight", true },
        { "archiv_wav", false },
        { "song_archiv", false },
        { "host_appconfig", false }
    };

    TargetConfig usbSsd;
    usbSsd.kind = TargetKind::UsbSsd;
    usbSsd.displayName = utf8("Externe USB-SSD (NTFS Snapshots)");
    usbSsd.usbRelativeFolder = "StageSync_Backup";
    usbSsd.maxVersionsToKeep = 15;
    usbSsd.warnAfterDays = 14;
    usbSsd.enabledGroups = {
        { "songs", true },
        { "sp_backups", true },
        { "stagelight", true },
        { "archiv_wav", true },
        { "song_archiv", true },
        { "host_appconfig", true }
    };

    TargetConfig cloud;
    cloud.kind = TargetKind::CloudFolder;
    cloud.displayName = utf8("Cloud-Ordner (Current + History)");
    cloud.maxVersionsToKeep = 20;
    cloud.warnAfterDays = 7;
    cloud.enabledGroups = {
        { "songs", true },
        { "sp_backups", true },
        { "stagelight", true },
        { "archiv_wav", true },
        { "song_archiv", true },
        { "host_appconfig", true }
    };

    return { backupPc, usbSsd, cloud };
}

inline juce::String formatByteSize(int64_t bytes)
{
    if (bytes < 1024LL)
        return juce::String(static_cast<juce::int64>(bytes)) + " B";
    if (bytes < 1024LL * 1024LL)
        return juce::String(static_cast<double>(bytes) / 1024.0, 1) + " KB";
    if (bytes < 1024LL * 1024LL * 1024LL)
        return juce::String(static_cast<double>(bytes) / (1024.0 * 1024.0), 1) + " MB";
    return juce::String(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 2) + " GB";
}

} // namespace stagesync
