#include "Core/FileHasher.h"
#include "Core/SyncConfig.h"
#include "Core/SyncEngine.h"
#include "Core/UsbDriveDetector.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{

void require(bool cond, const char* msg)
{
    if (!cond)
        throw std::runtime_error(msg);
}

bool writeTextFileWithTime(const juce::File& f, const juce::String& text, const juce::Time& t)
{
    if (!f.getParentDirectory().createDirectory())
        return false;
    if (!f.replaceWithText(text))
        return false;
    return f.setLastModificationTime(t);
}

bool writeBinaryFileWithTime(const juce::File& f, size_t sizeBytes, uint8_t seed, const juce::Time& t)
{
    if (!f.getParentDirectory().createDirectory())
        return false;
    std::vector<uint8_t> data(sizeBytes);
    for (size_t i = 0; i < sizeBytes; ++i)
        data[i] = static_cast<uint8_t>((i * 37u + seed) & 0xffu);
    if (!f.replaceWithData(data.data(), data.size()))
        return false;
    return f.setLastModificationTime(t);
}

struct FileIdentity
{
    uint64_t volumeOrDev { 0 };
    uint64_t indexOrInode { 0 };
    uint64_t linkCount { 0 };
};

FileIdentity getFileIdentity(const juce::File& f)
{
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION info {};
    HANDLE h = ::CreateFileW(f.getFullPathName().toWideCharPointer(),
                             GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    require(h != INVALID_HANDLE_VALUE, "CreateFileW failed in getFileIdentity");
    const BOOL ok = ::GetFileInformationByHandle(h, &info);
    ::CloseHandle(h);
    require(ok != FALSE, "GetFileInformationByHandle failed");
    FileIdentity id;
    id.volumeOrDev = static_cast<uint64_t>(info.dwVolumeSerialNumber);
    id.indexOrInode = (static_cast<uint64_t>(info.nFileIndexHigh) << 32) | static_cast<uint64_t>(info.nFileIndexLow);
    id.linkCount = static_cast<uint64_t>(info.nNumberOfLinks);
    return id;
#else
    struct stat st {};
    require(::stat(f.getFullPathName().toRawUTF8(), &st) == 0, "stat failed in getFileIdentity");
    FileIdentity id;
    id.volumeOrDev = static_cast<uint64_t>(st.st_dev);
    id.indexOrInode = static_cast<uint64_t>(st.st_ino);
    id.linkCount = static_cast<uint64_t>(st.st_nlink);
    return id;
#endif
}

std::vector<stagesync::SourceGroup> makeTestGroups(const juce::File& srcRoot)
{
    std::vector<stagesync::SourceGroup> groups;
    groups.push_back({
        "songs",
        "Songs",
        srcRoot.getChildFile("Stageplayer").getChildFile("Songs").getFullPathName(),
        "Stageplayer/Songs",
        true,
        false
    });
    groups.push_back({
        "stagelight",
        "StageLight",
        srcRoot.getChildFile("StageLight").getChildFile("config").getFullPathName(),
        "StageLight/config",
        true,
        false
    });
    groups.push_back({
        "host_appconfig",
        "Host AppConfig",
        srcRoot.getChildFile("AppDataStagePlayerPro").getFullPathName(),
        "HauptPC_AppConfig/StagePlayerPro",
        true,
        true
    });
    return groups;
}

void testBackupPcSyncVersioningAndProtection(const juce::File& sandbox)
{
    const juce::File srcRoot = sandbox.getChildFile("t1_src");
    const juce::File dstStageplayer = sandbox.getChildFile("t1_backup_pc").getChildFile("Stageplayer");
    const juce::File dstStageLight = sandbox.getChildFile("t1_backup_pc").getChildFile("StageLightConfig");
    dstStageplayer.createDirectory();
    dstStageLight.createDirectory();

    const juce::Time t1(1797200000000LL);
    const juce::Time t2(1797200060000LL);

    const auto songsDir = srcRoot.getChildFile("Stageplayer").getChildFile("Songs");
    require(writeBinaryFileWithTime(songsDir.getChildFile("SongA").getChildFile("track.mp3"), 4096, 1, t1), "write mp3");
    require(writeTextFileWithTime(songsDir.getChildFile("SongA").getChildFile("lights.json"), "{\"v\":1}", t1), "write lights v1");
    require(writeTextFileWithTime(songsDir.getChildFile("SongA").getChildFile("old_cue.json"), "{\"old\":true}", t1), "write old_cue");
    require(writeTextFileWithTime(songsDir.getChildFile("stageplayer_library.json"), "{\"lib\":1}", t1), "write lib");
    require(writeTextFileWithTime(srcRoot.getChildFile("StageLight").getChildFile("config").getChildFile("scenes.json"), "{\"scenes\":1}", t1), "write scenes");
    require(writeTextFileWithTime(srcRoot.getChildFile("AppDataStagePlayerPro").getChildFile("config.json"), "{\"role\":\"Master\"}", t1), "write host config");

    const auto groups = makeTestGroups(srcRoot);
    stagesync::TargetConfig target;
    target.kind = stagesync::TargetKind::BackupPc;
    target.primaryPath = dstStageplayer.getFullPathName();
    target.secondaryStageLightPath = dstStageLight.getFullPathName();
    target.maxVersionsToKeep = 10;
    target.enabledGroups = {
        { "songs", true },
        { "stagelight", true },
        { "host_appconfig", true } // Attempt to force-enable; must still be blocked on BackupPc!
    };

    const auto plan1 = stagesync::SyncEngine::computeDiffPlan(groups, target);
    require(plan1.ok, "plan1 ok");
    require(plan1.addedCount == 5, "plan1 must exclude host_appconfig (5 files expected)");

    const auto res1 = stagesync::SyncEngine::executeSync(groups, target, "Initial");
    require(res1.ok, "res1 ok");
    require(res1.copiedFiles == 5, "res1 copied 5 files");
    require(dstStageplayer.getChildFile("Songs").getChildFile("SongA").getChildFile("lights.json").loadFileAsString() == "{\"v\":1}", "initial mirror lights v1");
    require(!dstStageplayer.getChildFile("HauptPC_AppConfig").exists(), "host config must not exist on backup pc");

    // Modify lights.json and delete old_cue.json
    require(writeTextFileWithTime(songsDir.getChildFile("SongA").getChildFile("lights.json"), "{\"v\":2}", t2), "write lights v2");
    require(songsDir.getChildFile("SongA").getChildFile("old_cue.json").deleteFile(), "delete old_cue");

    const auto res2 = stagesync::SyncEngine::executeSync(groups, target, "Probe 1");
    require(res2.ok, "res2 ok");
    require(res2.copiedFiles == 1, "res2 copied 1 modified file");
    require(res2.deletedFiles == 1, "res2 deleted 1 file");
    require(res2.archivedOldFiles == 2, "res2 archived 2 prior versions");

    require(dstStageplayer.getChildFile("Songs").getChildFile("SongA").getChildFile("lights.json").loadFileAsString() == "{\"v\":2}", "live mirror updated to v2");
    require(!dstStageplayer.getChildFile("Songs").getChildFile("SongA").getChildFile("old_cue.json").exists(), "deleted file removed from live mirror");

    const auto histDir = dstStageplayer.getChildFile("_StageSync_History").getChildFile(res2.runId);
    require(histDir.isDirectory(), "history run dir created");
    require(histDir.getChildFile("Stageplayer/Songs/SongA/lights.json").loadFileAsString() == "{\"v\":1}", "history kept lights v1");
    require(histDir.getChildFile("Stageplayer/Songs/SongA/old_cue.json").loadFileAsString() == "{\"old\":true}", "history kept old_cue");

    std::cout << "[PASS] Test 1: Backup-PC Sync, Versioning & Hardware-Config Protection\n";
}

void testUsbSsdHardlinkSnapshotsAndGuid(const juce::File& sandbox)
{
    const juce::File srcRoot = sandbox.getChildFile("t2_src");
    const juce::File usbRoot = sandbox.getChildFile("t2_usb_ssd");
    const juce::Time t1(1797201000000LL);
    const juce::Time t2(1797201060000LL);

    const auto songsDir = srcRoot.getChildFile("Stageplayer").getChildFile("Songs");
    require(writeBinaryFileWithTime(songsDir.getChildFile("SongA").getChildFile("track.mp3"), 1024 * 1024, 7, t1), "write 1MB dummy mp3");
    require(writeTextFileWithTime(songsDir.getChildFile("SongA").getChildFile("lights.json"), "{\"v\":1}", t1), "write lights v1");

    const auto groups = makeTestGroups(srcRoot);
    stagesync::TargetConfig target;
    target.kind = stagesync::TargetKind::UsbSsd;
    target.primaryPath = usbRoot.getFullPathName();
    target.maxVersionsToKeep = 15;
    target.enabledGroups = {
        { "songs", true },
        { "stagelight", false },
        { "host_appconfig", false }
    };

    juce::String initErr;
    require(stagesync::UsbDriveDetector::initializeUsbTargetFolder(usbRoot, target.usbVolumeGuid, target.usbRelativeFolder, initErr), "init usb folder");
    require(target.usbVolumeGuid.isNotEmpty(), "guid created");
    require(stagesync::UsbDriveDetector::resolveUsbTargetFolder(target) == usbRoot, "resolve usb folder");

    const auto snap1 = stagesync::SyncEngine::executeSync(groups, target, "Snap1");
    require(snap1.ok, "snap1 ok");
    require(snap1.copiedFiles == 2, "snap1 copied 2 files");

    // Modify only lights.json, keep 1MB MP3 untouched
    require(writeTextFileWithTime(songsDir.getChildFile("SongA").getChildFile("lights.json"), "{\"v\":2}", t2), "update lights v2");

    const auto snap2 = stagesync::SyncEngine::executeSync(groups, target, "Snap2");
    require(snap2.ok, "snap2 ok");
    require(snap2.copiedFiles == 1, "snap2 copied only 1 modified json");
    require(snap2.hardlinkedFiles == 1, "snap2 hardlinked unchanged 1MB mp3");

    const juce::File mp3Snap1 = usbRoot.getChildFile("Snapshots").getChildFile(snap1.runId).getChildFile("Stageplayer/Songs/SongA/track.mp3");
    const juce::File mp3Snap2 = usbRoot.getChildFile("Snapshots").getChildFile(snap2.runId).getChildFile("Stageplayer/Songs/SongA/track.mp3");
    const auto info1 = getFileIdentity(mp3Snap1);
    const auto info2 = getFileIdentity(mp3Snap2);

    require(info1.linkCount >= 2 && info2.linkCount >= 2, "Hardlink count >= 2");
    require(info1.volumeOrDev == info2.volumeOrDev
            && info1.indexOrInode == info2.indexOrInode,
            "File inode/index must match across hardlinked snapshots");

    std::cout << "[PASS] Test 2: USB-SSD NTFS Hardlink Snapshots & GUID Resolution\n";
}

void testCloudDeltaVaultAndRetentionPruning(const juce::File& sandbox)
{
    const juce::File srcRoot = sandbox.getChildFile("t3_src");
    const juce::File cloudRoot = sandbox.getChildFile("t3_cloud");
    cloudRoot.createDirectory();

    const auto songsDir = srcRoot.getChildFile("Stageplayer").getChildFile("Songs");
    const juce::File lightsFile = songsDir.getChildFile("SongA").getChildFile("lights.json");
    require(writeTextFileWithTime(lightsFile, "{\"rev\":0}", juce::Time(1797202000000LL)), "write rev 0");

    const auto groups = makeTestGroups(srcRoot);
    stagesync::TargetConfig target;
    target.kind = stagesync::TargetKind::CloudFolder;
    target.primaryPath = cloudRoot.getFullPathName();
    target.maxVersionsToKeep = 2;
    target.enabledGroups = {
        { "songs", true },
        { "stagelight", false },
        { "host_appconfig", false }
    };

    const auto r0 = stagesync::SyncEngine::executeSync(groups, target, "Base");
    require(r0.ok, "cloud r0 ok");

    for (int rev = 1; rev <= 4; ++rev)
    {
        const juce::Time t(1797202000000LL + static_cast<juce::int64>(rev) * 60000LL);
        require(writeTextFileWithTime(lightsFile, "{\"rev\":" + juce::String(rev) + "}", t), "write rev");
        const auto r = stagesync::SyncEngine::executeSync(groups, target, "Rev" + juce::String(rev));
        require(r.ok, "cloud incremental rev ok");
    }

    require(cloudRoot.getChildFile("Current/Stageplayer/Songs/SongA/lights.json").loadFileAsString() == "{\"rev\":4}", "Current has latest rev 4");
    const auto versions = stagesync::SyncEngine::listVersions(target);
    require(versions.size() == 2, "History pruned to maxVersionsToKeep = 2");

    std::cout << "[PASS] Test 3: Cloud Current + History Delta Vault & Retention Pruning\n";
}

void testSha256BitRotDetectionAndSafeRestore(const juce::File& sandbox)
{
    const juce::File srcRoot = sandbox.getChildFile("t4_src");
    const juce::File usbRoot = sandbox.getChildFile("t4_usb");
    const juce::File safetyDir = sandbox.getChildFile("t4_safety");
    const juce::Time t1(1797203000000LL);
    const juce::Time t2(1797203060000LL);

    const auto songsDir = srcRoot.getChildFile("Stageplayer").getChildFile("Songs");
    const juce::File liveLights = songsDir.getChildFile("SongA").getChildFile("lights.json");
    const juce::File liveTrack = songsDir.getChildFile("SongA").getChildFile("track.mp3");
    require(writeTextFileWithTime(liveLights, "{\"cue\":\"orig\"}", t1), "write orig lights");
    require(writeBinaryFileWithTime(liveTrack, 8192, 42, t1), "write orig track");

    const auto groups = makeTestGroups(srcRoot);
    stagesync::TargetConfig target;
    target.kind = stagesync::TargetKind::UsbSsd;
    target.primaryPath = usbRoot.getFullPathName();
    target.enabledGroups = {
        { "songs", true },
        { "stagelight", false },
        { "host_appconfig", false }
    };

    juce::String initErr;
    require(stagesync::UsbDriveDetector::initializeUsbTargetFolder(usbRoot, target.usbVolumeGuid, target.usbRelativeFolder, initErr), "t4 init usb folder");

    const auto snap1 = stagesync::SyncEngine::executeSync(groups, target, "CleanSnap");
    require(snap1.ok, "t4 snap1 ok");

    const auto vrClean = stagesync::SyncEngine::verifyTargetSha256(groups, target);
    require(vrClean.ok && vrClean.checkedFiles == 2 && vrClean.mismatchedFiles == 0, "clean sha256 verify ok");

    // Corrupt 1 byte inside mirrored track.mp3 while preserving exact size & timestamp!
    const juce::File mirroredTrack = usbRoot.getChildFile("Snapshots")
        .getChildFile(snap1.runId).getChildFile("Stageplayer/Songs/SongA/track.mp3");
    const juce::Time savedMirroredTime = mirroredTrack.getLastModificationTime();
    juce::MemoryBlock mb;
    require(mirroredTrack.loadFileAsData(mb) && mb.getSize() == 8192, "load mirrored track");
    static_cast<uint8_t*>(mb.getData())[100] ^= 0xffu;
    require(mirroredTrack.replaceWithData(mb.getData(), mb.getSize()), "write corrupted track");
    require(mirroredTrack.setLastModificationTime(savedMirroredTime), "restore exact timestamp after corruption");

    const auto vrBad = stagesync::SyncEngine::verifyTargetSha256(groups, target);
    require(!vrBad.ok && vrBad.mismatchedFiles == 1, "sha256 must detect 1-byte bit-rot despite identical size and timestamp");

    // Modify live lights.json on Haupt-PC, then restore SongA from Snapshot 1
    require(writeTextFileWithTime(liveLights, "{\"cue\":\"broken_edit\"}", t2), "edit live lights");
    const auto versions = stagesync::SyncEngine::listVersions(target);
    require(!versions.empty(), "t4 versions non-empty");

    juce::String restoreMsg;
    require(stagesync::SyncEngine::restoreFileOrFolder(
        groups, versions.front(), "Stageplayer/Songs", "SongA/lights.json", true, safetyDir, restoreMsg),
        "restore SongA folder");

    require(liveLights.loadFileAsString() == "{\"cue\":\"orig\"}", "live lights restored to orig");

    juce::Array<juce::File> safetyBackups;
    safetyDir.findChildFiles(safetyBackups, juce::File::findFiles, true, "lights.json");
    require(!safetyBackups.isEmpty(), "pre-restore safety backup created");
    require(safetyBackups.getFirst().loadFileAsString() == "{\"cue\":\"broken_edit\"}", "safety backup holds pre-restore content");

    std::cout << "[PASS] Test 4: SHA-256 Bit-Rot Detection & Safe 1-Click Restore\n";
}

void testUsbToBackupPcOfflinePullSync(const juce::File& sandbox)
{
    const juce::File mainSrc = sandbox.getChildFile("t5_main");
    const juce::File usbRoot = sandbox.getChildFile("t5_usb");
    const juce::File backupRoot = sandbox.getChildFile("t5_backup");
    const juce::File safetyDir = sandbox.getChildFile("t5_safety");
    const juce::Time t1(1797204000000LL);
    const juce::Time t2(1797204060000LL);

    // Haupt-PC Stand (Quelle fuer USB-Snapshot)
    const auto mainSongs = mainSrc.getChildFile("Stageplayer").getChildFile("Songs");
    require(writeBinaryFileWithTime(mainSongs.getChildFile("SongA").getChildFile("track.mp3"), 4096, 11, t1), "t5 main track");
    require(writeTextFileWithTime(mainSongs.getChildFile("SongA").getChildFile("lights.json"), "{\"v\":2}", t2), "t5 main lights v2");
    require(writeBinaryFileWithTime(mainSongs.getChildFile("SongNew").getChildFile("click.wav"), 2048, 22, t2), "t5 main new song");
    require(writeTextFileWithTime(mainSrc.getChildFile("StageLight/config/scenes.json"), "{\"s\":2}", t2), "t5 main scenes");
    require(writeTextFileWithTime(mainSrc.getChildFile("HauptPC_AppConfig/StagePlayerPro/config.json"), "{\"role\":\"MASTER_HAUPTPC\"}", t2), "t5 main appcfg");

    const auto mainGroups = makeTestGroups(mainSrc);
    stagesync::TargetConfig mainUsbCfg;
    mainUsbCfg.kind = stagesync::TargetKind::UsbSsd;
    mainUsbCfg.primaryPath = usbRoot.getFullPathName();
    mainUsbCfg.enabledGroups = {
        { "songs", true },
        { "stagelight", true },
        { "host_appconfig", true }
    };
    juce::String initErr;
    require(stagesync::UsbDriveDetector::initializeUsbTargetFolder(usbRoot, mainUsbCfg.usbVolumeGuid, mainUsbCfg.usbRelativeFolder, initErr), "t5 init usb");
    const auto pushRes = stagesync::SyncEngine::executeSync(mainGroups, mainUsbCfg, "HauptPC_Stand");
    require(pushRes.ok, "t5 push main -> usb ok");

    // Backup-PC Ausgangsstand (aelter + geloeschter Song + eigene lokale Hardware-Config)
    const auto backupSongs = backupRoot.getChildFile("Stageplayer").getChildFile("Songs");
    require(writeBinaryFileWithTime(backupSongs.getChildFile("SongA").getChildFile("track.mp3"), 4096, 11, t1), "t5 backup track unchanged");
    require(writeTextFileWithTime(backupSongs.getChildFile("SongA").getChildFile("lights.json"), "{\"v\":1}", t1), "t5 backup lights v1");
    require(writeBinaryFileWithTime(backupSongs.getChildFile("SongRemoved").getChildFile("old.mp3"), 1024, 33, t1), "t5 backup removed song");
    const juce::File backupAppCfg = backupRoot.getChildFile("HauptPC_AppConfig/StagePlayerPro/config.json");
    require(writeTextFileWithTime(backupAppCfg, "{\"role\":\"BACKUP_PC_LOCAL_ASIO\"}", t1), "t5 backup local appcfg");

    auto backupGroups = makeTestGroups(backupRoot);
    for (auto& g : backupGroups)
    {
        if (g.id == "host_appconfig")
            g.forbidOnBackupPc = true;
    }

    // Auf Backup-PC ist USB-Medium zwar erreichbar, aber noch ohne GUID eingetragen
    stagesync::TargetConfig backupUsbCfg;
    backupUsbCfg.kind = stagesync::TargetKind::UsbSsd;
    backupUsbCfg.primaryPath = usbRoot.getFullPathName();
    backupUsbCfg.enabledGroups = {
        { "songs", true },
        { "stagelight", true },
        { "host_appconfig", true } // muss trotzdem durch forbidOnBackupPc blockiert werden!
    };

    const auto plan = stagesync::SyncEngine::computeUsbPullDiffPlan(backupGroups, backupUsbCfg);
    require(plan.ok, "t5 pull diff ok");
    require(plan.addedCount == 2 && plan.modifiedCount == 1 && plan.deletedCount == 1 && plan.unchangedCount == 1,
            "t5 pull diff counts match (+2 new, ~1 mod, -1 del, =1 unchanged)");

    const auto pullRes = stagesync::SyncEngine::executeUsbPullToLocalPc(
        backupGroups, backupUsbCfg, {}, "BackupUpdate", safetyDir);
    require(pullRes.ok, "t5 execute pull ok");
    require(pullRes.copiedFiles == 3 && pullRes.deletedFiles == 1 && pullRes.archivedOldFiles == 2,
            "t5 pull copied 3, deleted 1, archived 2");

    require(backupSongs.getChildFile("SongNew/click.wav").existsAsFile(), "t5 new song pulled");
    require(backupRoot.getChildFile("StageLight/config/scenes.json").loadFileAsString() == "{\"s\":2}", "t5 stagelight scenes pulled");
    require(backupSongs.getChildFile("SongA/lights.json").loadFileAsString() == "{\"v\":2}", "t5 lights updated to v2");
    require(!backupSongs.getChildFile("SongRemoved").exists(), "t5 removed song folder deleted and pruned");
    require(backupAppCfg.loadFileAsString() == "{\"role\":\"BACKUP_PC_LOCAL_ASIO\"}",
            "t5 backup-pc local app config must never be overwritten");

    juce::Array<juce::File> safetyLights;
    safetyDir.findChildFiles(safetyLights, juce::File::findFiles, true, "lights.json");
    require(!safetyLights.isEmpty() && safetyLights.getFirst().loadFileAsString() == "{\"v\":1}",
            "t5 safety backup kept old lights.json v1");
    juce::Array<juce::File> safetyRemoved;
    safetyDir.findChildFiles(safetyRemoved, juce::File::findFiles, true, "old.mp3");
    require(!safetyRemoved.isEmpty(), "t5 safety backup kept removed old.mp3");

    const auto planAfter = stagesync::SyncEngine::computeUsbPullDiffPlan(backupGroups, backupUsbCfg);
    require(planAfter.ok && !planAfter.hasChanges(), "t5 second pull diff shows 0 changes");

    std::cout << "[PASS] Test 5: Offline USB -> Backup-PC Pull Sync, Safety Backup & Hardware-Config Protection\n";
}

} // namespace

int main()
{
    const juce::File sandbox = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("StageSyncTests_" + juce::String(juce::Time::getMillisecondCounter()));
    sandbox.deleteRecursively();
    sandbox.createDirectory();

    int exitCode = 0;
    try
    {
        testBackupPcSyncVersioningAndProtection(sandbox);
        testUsbSsdHardlinkSnapshotsAndGuid(sandbox);
        testCloudDeltaVaultAndRetentionPruning(sandbox);
        testSha256BitRotDetectionAndSafeRestore(sandbox);
        testUsbToBackupPcOfflinePullSync(sandbox);

        std::cout << "ALL TESTS PASSED\n";
    }
    catch (const std::exception& ex)
    {
        std::cerr << "TEST FAILED: " << ex.what() << "\n";
        exitCode = 1;
    }

    sandbox.deleteRecursively();
    return exitCode;
}
