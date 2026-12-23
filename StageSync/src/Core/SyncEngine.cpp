#include "SyncEngine.h"
#include "FileHasher.h"
#include "UsbDriveDetector.h"

#include <algorithm>
#include <map>

namespace stagesync
{

namespace
{

bool isIgnoredFileName(const juce::String& name)
{
    if (name.equalsIgnoreCase("desktop.ini")
        || name.equalsIgnoreCase("Thumbs.db")
        || name.equalsIgnoreCase(".DS_Store"))
    {
        return true;
    }
    if (name.endsWithIgnoreCase(".stagesync_tmp")
        || name.startsWithIgnoreCase(".stagesync_"))
    {
        return true;
    }
    return false;
}

bool isIgnoredDirectoryName(const juce::String& name)
{
    return name.equalsIgnoreCase("_StageSync_History")
        || name.startsWithIgnoreCase(".in_progress_");
}

juce::String normalizeRelPath(const juce::String& rel)
{
    return rel.replaceCharacter('\\', '/').trimCharactersAtStart("/");
}

void collectFilesRecursive(const juce::File& rootDir,
                           const juce::File& currentDir,
                           const juce::String& prefix,
                           bool flatJsonOnly,
                           std::map<juce::String, juce::File>& outMap,
                           std::atomic<bool>* cancelFlag)
{
    if (!currentDir.isDirectory())
        return;

    for (const auto& entry : juce::RangedDirectoryIterator(currentDir, false, "*", juce::File::findFilesAndDirectories))
    {
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
            return;

        const juce::File f = entry.getFile();
        const juce::String name = f.getFileName();

        if (f.isDirectory())
        {
            if (flatJsonOnly || isIgnoredDirectoryName(name))
                continue;

            const juce::String nextPrefix = prefix.isEmpty() ? name : (prefix + "/" + name);
            collectFilesRecursive(rootDir, f, nextPrefix, false, outMap, cancelFlag);
        }
        else
        {
            if (isIgnoredFileName(name))
                continue;

            if (flatJsonOnly && !f.getFileExtension().equalsIgnoreCase(".json"))
                continue;

            const juce::String rel = prefix.isEmpty() ? name : (prefix + "/" + name);
            outMap[normalizeRelPath(rel)] = f;
        }
    }
}

void collectFilesMap(const juce::File& rootDir,
                     bool flatJsonOnly,
                     std::map<juce::String, juce::File>& outMap,
                     std::atomic<bool>* cancelFlag = nullptr)
{
    outMap.clear();
    if (!rootDir.isDirectory())
        return;

    collectFilesRecursive(rootDir, rootDir, {}, flatJsonOnly, outMap, cancelFlag);
}

void pruneEmptyParentDirectories(const juce::File& stopAtRoot, juce::File dir)
{
    const juce::String rootNorm = stopAtRoot.getFullPathName().replaceCharacter('/', '\\').trimCharactersAtEnd("\\");
    while (dir.isDirectory())
    {
        const juce::String dirNorm = dir.getFullPathName().replaceCharacter('/', '\\').trimCharactersAtEnd("\\");
        if (dirNorm.equalsIgnoreCase(rootNorm))
            break;

        juce::Array<juce::File> children;
        dir.findChildFiles(children, juce::File::findFilesAndDirectories, false);
        if (!children.isEmpty())
            break;

        const juce::File parent = dir.getParentDirectory();
        if (!dir.deleteRecursively())
            break;
        dir = parent;
    }
}

struct ResolvedGroupTarget
{
    const SourceGroup* group { nullptr };
    juce::File sourceDir;
    juce::File liveOrBaselineDir;
    bool flatJsonOnly { false };
};

juce::File resolveBackupPcGroupDir(const TargetConfig& target, const SourceGroup& g, juce::String& outWarning)
{
    const juce::File root(target.primaryPath);
    if (g.id == "songs")       return root.getChildFile("Songs");
    if (g.id == "sp_backups")  return root.getChildFile("Backups");
    if (g.id == "archiv_wav")  return root.getChildFile("Archiv");
    if (g.id == "song_archiv") return root.getChildFile("Song Archiv");

    if (g.id == "stagelight")
    {
        if (target.secondaryStageLightPath.trim().isEmpty())
        {
            outWarning = utf8("StageLight-Zielpfad auf Backup-PC ist noch nicht gesetzt – StageLight wird übersprungen.");
            return {};
        }
        return juce::File(target.secondaryStageLightPath.trim());
    }

    auto it = target.customBackupPcGroupPaths.find(g.id);
    if (it != target.customBackupPcGroupPaths.end() && it->second.trim().isNotEmpty())
        return juce::File(it->second.trim());

    outWarning = utf8("Zielpfad auf Backup-PC fehlt für: ") + g.displayName + utf8(" – wird übersprungen.");
    return {};
}

juce::File findLatestUsbSnapshotDir(const juce::File& usbRoot)
{
    const juce::File snapshotsDir = usbRoot.getChildFile("Snapshots");
    if (!snapshotsDir.isDirectory())
        return {};

    const juce::File stateFile = usbRoot.getChildFile(".stagesync_state.json");
    if (stateFile.existsAsFile())
    {
        const auto parsed = juce::JSON::parse(stateFile.loadFileAsString());
        if (const auto* obj = parsed.getDynamicObject())
        {
            const juce::String latestName = obj->getProperty("latestSnapshotName").toString().trim();
            if (latestName.isNotEmpty())
            {
                const juce::File candidate = snapshotsDir.getChildFile(latestName);
                if (candidate.isDirectory())
                    return candidate;
            }
        }
    }

    juce::Array<juce::File> dirs;
    snapshotsDir.findChildFiles(dirs, juce::File::findDirectories, false);
    std::vector<juce::File> valid;
    for (const auto& d : dirs)
    {
        if (!d.getFileName().startsWithIgnoreCase(".in_progress_"))
            valid.push_back(d);
    }
    if (valid.empty())
        return {};

    std::sort(valid.begin(), valid.end(), [](const juce::File& a, const juce::File& b)
    {
        return a.getFileName() > b.getFileName();
    });
    return valid.front();
}

juce::File resolveTargetRootDirectory(const TargetConfig& target, juce::String& outError)
{
    switch (target.kind)
    {
        case TargetKind::BackupPc:
        {
            if (target.primaryPath.trim().isEmpty())
            {
                outError = utf8("Backup-PC Zielpfad ist nicht konfiguriert.");
                return {};
            }
            const juce::File dir(target.primaryPath.trim());
            if (!dir.isDirectory())
            {
                outError = utf8("Backup-PC Zielordner nicht erreichbar: ") + dir.getFullPathName();
                return {};
            }
            return dir;
        }

        case TargetKind::UsbSsd:
        {
            const juce::File resolved = UsbDriveDetector::resolveUsbTargetFolder(target);
            if (!resolved.isDirectory())
            {
                if (target.primaryPath.trim().isEmpty() && target.usbVolumeGuid.trim().isEmpty())
                    outError = utf8("Externe USB-SSD ist noch nicht konfiguriert.");
                else
                    outError = utf8("Externe USB-SSD ist aktuell nicht angeschlossen oder nicht gefunden.");
                return {};
            }
            return resolved;
        }

        case TargetKind::CloudFolder:
        {
            if (target.primaryPath.trim().isEmpty())
            {
                outError = utf8("Lokaler Cloud-Ordner ist nicht konfiguriert.");
                return {};
            }
            const juce::File dir(target.primaryPath.trim());
            if (!dir.isDirectory())
            {
                outError = utf8("Cloud-Ordner nicht gefunden: ") + dir.getFullPathName();
                return {};
            }
            return dir;
        }
    }
    return {};
}

std::vector<ResolvedGroupTarget> resolveEnabledGroups(const std::vector<SourceGroup>& groups,
                                                      const TargetConfig& target,
                                                      const juce::File& targetRoot,
                                                      const juce::File& usbBaselineSnapshot,
                                                      juce::StringArray& outWarnings)
{
    std::vector<ResolvedGroupTarget> resolved;
    for (const auto& g : groups)
    {
        if (!target.isGroupEnabled(g.id))
            continue;
        if (target.kind == TargetKind::BackupPc && g.forbidOnBackupPc)
            continue;

        const juce::File srcDir(g.sourcePath.trim());
        if (!srcDir.isDirectory())
        {
            outWarnings.add(utf8("Quellordner existiert nicht: ") + g.sourcePath);
            continue;
        }

        juce::File dstDir;
        if (target.kind == TargetKind::BackupPc)
        {
            juce::String warn;
            dstDir = resolveBackupPcGroupDir(target, g, warn);
            if (warn.isNotEmpty())
                outWarnings.add(warn);
            if (dstDir == juce::File())
                continue;
        }
        else if (target.kind == TargetKind::UsbSsd)
        {
            if (usbBaselineSnapshot.isDirectory())
                dstDir = usbBaselineSnapshot.getChildFile(g.archiveSlug);
        }
        else if (target.kind == TargetKind::CloudFolder)
        {
            dstDir = targetRoot.getChildFile("Current").getChildFile(g.archiveSlug);
        }

        ResolvedGroupTarget rgt;
        rgt.group = &g;
        rgt.sourceDir = srcDir;
        rgt.liveOrBaselineDir = dstDir;
        rgt.flatJsonOnly = (g.id == "host_appconfig");
        resolved.push_back(std::move(rgt));
    }
    return resolved;
}

juce::String sanitizeNoteForRunId(const juce::String& rawNote)
{
    juce::String s = rawNote.trim();
    s = s.replace(utf8("ä"), "ae").replace(utf8("ö"), "oe").replace(utf8("ü"), "ue")
         .replace(utf8("Ä"), "Ae").replace(utf8("Ö"), "Oe").replace(utf8("Ü"), "Ue")
         .replace(utf8("ß"), "ss");

    juce::String out;
    for (int i = 0; i < s.length() && out.length() < 32; ++i)
    {
        const juce::juce_wchar ch = s[i];
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')
            out += ch;
        else if (ch == ' ' || ch == '.' || ch == '/' || ch == '\\')
        {
            if (!out.endsWithChar('_') && out.isNotEmpty())
                out += '_';
        }
    }
    return out.trimCharactersAtEnd("_");
}

juce::String makeUniqueRunIdInFolder(const juce::File& parentDir, const juce::String& baseRunId)
{
    if (!parentDir.getChildFile(baseRunId).exists()
        && !parentDir.getChildFile(".in_progress_" + baseRunId).exists())
    {
        return baseRunId;
    }

    for (int suffix = 2; suffix <= 999; ++suffix)
    {
        const juce::String candidate = baseRunId + "_" + juce::String(suffix).paddedLeft('0', 2);
        if (!parentDir.getChildFile(candidate).exists()
            && !parentDir.getChildFile(".in_progress_" + candidate).exists())
        {
            return candidate;
        }
    }
    return baseRunId + "_" + juce::String(juce::Time::getMillisecondCounter());
}

struct ArchivedRecord
{
    juce::String groupSlug;
    juce::String relativePath;
    juce::String changeKind;
    int64_t sizeBytes { 0 };
};

bool writeRunManifest(const juce::File& runDir,
                      const juce::String& runId,
                      const juce::String& createdAtIso,
                      const juce::String& note,
                      bool isFullSnapshot,
                      int addedCount,
                      int modifiedCount,
                      int deletedCount,
                      int64_t totalBytes,
                      const std::vector<ArchivedRecord>& records)
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 1);
    root->setProperty("runId", runId);
    root->setProperty("createdAtIso", createdAtIso);
    root->setProperty("note", note);
    root->setProperty("isFullSnapshot", isFullSnapshot);
    root->setProperty("addedCount", addedCount);
    root->setProperty("modifiedCount", modifiedCount);
    root->setProperty("deletedCount", deletedCount);
    root->setProperty("totalBytes", static_cast<juce::int64>(totalBytes));

    if (!records.empty())
    {
        juce::Array<juce::var> recArr;
        for (const auto& r : records)
        {
            juce::DynamicObject::Ptr rObj = new juce::DynamicObject();
            rObj->setProperty("groupSlug", r.groupSlug);
            rObj->setProperty("relativePath", r.relativePath);
            rObj->setProperty("changeKind", r.changeKind);
            rObj->setProperty("sizeBytes", static_cast<juce::int64>(r.sizeBytes));
            recArr.add(juce::var(rObj.get()));
        }
        root->setProperty("archivedFiles", recArr);
    }

    const juce::String json = juce::JSON::toString(juce::var(root.get()), false);
    return runDir.getChildFile("manifest.json").replaceWithText(json);
}

void writeTargetStateFile(const juce::File& targetRoot,
                          const TargetConfig& target,
                          const juce::String& latestSnapshotName)
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 1);
    root->setProperty("lastSyncIso", target.lastSyncIso);
    root->setProperty("lastSyncNote", target.lastSyncNote);
    root->setProperty("totalFiles", target.lastTotalFiles);
    root->setProperty("totalBytes", static_cast<juce::int64>(target.lastTotalBytes));
    if (latestSnapshotName.isNotEmpty())
        root->setProperty("latestSnapshotName", latestSnapshotName);

    targetRoot.getChildFile(".stagesync_state.json")
        .replaceWithText(juce::JSON::toString(juce::var(root.get()), false));
}

int pruneOldVersionFolders(const juce::File& versionsRoot, int maxToKeep)
{
    if (!versionsRoot.isDirectory() || maxToKeep < 1)
        return 0;

    juce::Array<juce::File> subdirs;
    versionsRoot.findChildFiles(subdirs, juce::File::findDirectories, false);

    std::vector<juce::File> valid;
    for (const auto& d : subdirs)
    {
        if (!d.getFileName().startsWithIgnoreCase(".in_progress_"))
            valid.push_back(d);
    }

    if (static_cast<int>(valid.size()) <= maxToKeep)
        return 0;

    std::sort(valid.begin(), valid.end(), [](const juce::File& a, const juce::File& b)
    {
        return a.getFileName() > b.getFileName();
    });

    int pruned = 0;
    for (size_t i = static_cast<size_t>(maxToKeep); i < valid.size(); ++i)
    {
        if (valid[i].deleteRecursively())
            ++pruned;
    }
    return pruned;
}

void emitProgress(const SyncEngine::ProgressCallback& cb, double frac, const juce::String& phase, const juce::String& file)
{
    if (cb)
        cb({ juce::jlimit(0.0, 1.0, frac), phase, file });
}

void computeFolderTotals(const juce::File& dir, int& outCount, int64_t& outBytes)
{
    outCount = 0;
    outBytes = 0;
    if (!dir.isDirectory())
        return;

    for (const auto& entry : juce::RangedDirectoryIterator(dir, true, "*", juce::File::findFiles))
    {
        const auto f = entry.getFile();
        if (f.getFileName().equalsIgnoreCase("manifest.json"))
            continue;
        ++outCount;
        outBytes += f.getSize();
    }
}

} // namespace

juce::String SyncEngine::makeRunId(const juce::String& note)
{
    const auto now = juce::Time::getCurrentTime();
    juce::String id = now.formatted("%Y-%m-%d_%H-%M-%S");
    const juce::String sanitized = sanitizeNoteForRunId(note);
    if (sanitized.isNotEmpty())
        id += "_" + sanitized;
    return id;
}

DiffPlan SyncEngine::computeDiffPlan(const std::vector<SourceGroup>& groups,
                                     const TargetConfig& target,
                                     std::atomic<bool>* cancelFlag,
                                     ProgressCallback onProgress)
{
    DiffPlan plan;
    plan.targetKind = target.kind;

    juce::String err;
    const juce::File targetRoot = resolveTargetRootDirectory(target, err);
    if (err.isNotEmpty())
    {
        plan.errorMessage = err;
        return plan;
    }

    plan.resolvedTargetRoot = targetRoot.getFullPathName();

    juce::File usbBaseline;
    if (target.kind == TargetKind::UsbSsd)
        usbBaseline = findLatestUsbSnapshotDir(targetRoot);

    const auto resolvedGroups = resolveEnabledGroups(groups, target, targetRoot, usbBaseline, plan.warnings);
    const int totalGroups = std::max(1, static_cast<int>(resolvedGroups.size()));

    for (size_t gi = 0; gi < resolvedGroups.size(); ++gi)
    {
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
        {
            plan.errorMessage = utf8("Vorgang abgebrochen.");
            return plan;
        }

        const auto& rgt = resolvedGroups[gi];
        emitProgress(onProgress,
                     static_cast<double>(gi) / static_cast<double>(totalGroups),
                     utf8("Vergleiche ") + rgt.group->displayName + "...",
                     rgt.sourceDir.getFullPathName());

        std::map<juce::String, juce::File> srcFiles;
        collectFilesMap(rgt.sourceDir, rgt.flatJsonOnly, srcFiles, cancelFlag);

        std::map<juce::String, juce::File> dstFiles;
        if (rgt.liveOrBaselineDir.isDirectory())
            collectFilesMap(rgt.liveOrBaselineDir, rgt.flatJsonOnly, dstFiles, cancelFlag);

        for (const auto& [rel, srcFile] : srcFiles)
        {
            if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
            {
                plan.errorMessage = utf8("Vorgang abgebrochen.");
                return plan;
            }

            const int64_t srcSize = srcFile.getSize();
            auto it = dstFiles.find(rel);
            if (it == dstFiles.end())
            {
                DiffEntry de;
                de.groupId = rgt.group->id;
                de.groupName = rgt.group->displayName;
                de.archiveSlug = rgt.group->archiveSlug;
                de.relativePath = rel;
                de.sourceFile = srcFile;
                de.targetFile = rgt.liveOrBaselineDir.isDirectory() || target.kind != TargetKind::UsbSsd
                    ? rgt.liveOrBaselineDir.getChildFile(rel)
                    : juce::File();
                de.action = DiffAction::Added;
                de.sizeBytes = srcSize;
                plan.entries.push_back(std::move(de));
                ++plan.addedCount;
                plan.bytesToCopy += srcSize;
            }
            else if (!FileHasher::filesMatchQuick(srcFile, it->second))
            {
                DiffEntry de;
                de.groupId = rgt.group->id;
                de.groupName = rgt.group->displayName;
                de.archiveSlug = rgt.group->archiveSlug;
                de.relativePath = rel;
                de.sourceFile = srcFile;
                de.targetFile = it->second;
                de.action = DiffAction::Modified;
                de.sizeBytes = srcSize;
                de.oldSizeBytes = it->second.getSize();
                plan.entries.push_back(std::move(de));
                ++plan.modifiedCount;
                plan.bytesToCopy += srcSize;
            }
            else
            {
                ++plan.unchangedCount;
                plan.unchangedBytes += srcSize;
            }
        }

        for (const auto& [rel, dstFile] : dstFiles)
        {
            if (srcFiles.find(rel) == srcFiles.end())
            {
                DiffEntry de;
                de.groupId = rgt.group->id;
                de.groupName = rgt.group->displayName;
                de.archiveSlug = rgt.group->archiveSlug;
                de.relativePath = rel;
                de.targetFile = dstFile;
                de.action = DiffAction::Deleted;
                de.oldSizeBytes = dstFile.getSize();
                plan.entries.push_back(std::move(de));
                ++plan.deletedCount;
            }
        }
    }

    emitProgress(onProgress, 1.0, utf8("Vergleich abgeschlossen"), {});
    plan.ok = true;
    return plan;
}

SyncResult SyncEngine::executeSync(const std::vector<SourceGroup>& groups,
                                   TargetConfig& ioTarget,
                                   const juce::String& userNote,
                                   std::atomic<bool>* cancelFlag,
                                   ProgressCallback onProgress)
{
    SyncResult result;

    if (ioTarget.kind == TargetKind::UsbSsd)
    {
        const juce::File resolved = UsbDriveDetector::resolveUsbTargetFolder(ioTarget);
        if (resolved.isDirectory())
        {
            ioTarget.primaryPath = resolved.getFullPathName();
            juce::String initErr;
            UsbDriveDetector::initializeUsbTargetFolder(resolved, ioTarget.usbVolumeGuid, ioTarget.usbRelativeFolder, initErr);
        }
    }

    const DiffPlan plan = computeDiffPlan(groups, ioTarget, cancelFlag, onProgress);
    if (!plan.ok)
    {
        result.errorMessage = plan.errorMessage;
        result.cancelled = (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire));
        return result;
    }

    const juce::File targetRoot(plan.resolvedTargetRoot);
    const juce::String nowIso = juce::Time::getCurrentTime().toISO8601(true);
    result.finishedIso = nowIso;

    if (ioTarget.kind == TargetKind::BackupPc || ioTarget.kind == TargetKind::CloudFolder)
    {
        const juce::File historyBase = (ioTarget.kind == TargetKind::BackupPc)
            ? targetRoot.getChildFile("_StageSync_History")
            : targetRoot.getChildFile("History");

        const juce::String baseRunId = makeRunId(userNote);
        const juce::String runId = makeUniqueRunIdInFolder(historyBase, baseRunId);
        result.runId = runId;

        if (plan.hasChanges())
        {
            const juce::File historyRunDir = historyBase.getChildFile(runId);
            std::vector<ArchivedRecord> archivedRecords;
            const size_t totalOps = std::max<size_t>(1, plan.entries.size());

            for (size_t i = 0; i < plan.entries.size(); ++i)
            {
                if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
                {
                    result.cancelled = true;
                    result.errorMessage = utf8("Synchronisation durch Benutzer abgebrochen.");
                    return result;
                }

                const auto& entry = plan.entries[i];
                emitProgress(onProgress,
                             static_cast<double>(i) / static_cast<double>(totalOps),
                             utf8("Synchronisiere..."),
                             entry.relativePath);

                // Archive old version before overwrite or delete
                if ((entry.action == DiffAction::Modified || entry.action == DiffAction::Deleted)
                    && entry.targetFile.existsAsFile())
                {
                    const juce::File archiveDst = historyRunDir.getChildFile(entry.archiveSlug).getChildFile(entry.relativePath);
                    juce::String archErr;
                    if (!FileHasher::copyFileAtomicPreservingTime(entry.targetFile, archiveDst, archErr))
                    {
                        result.errorMessage = utf8("Historie konnte nicht gesichert werden: ") + archErr;
                        return result;
                    }
                    ++result.archivedOldFiles;
                    archivedRecords.push_back({
                        entry.archiveSlug,
                        entry.relativePath,
                        entry.action == DiffAction::Modified ? "modified" : "deleted",
                        entry.oldSizeBytes
                    });
                }

                if (entry.action == DiffAction::Added || entry.action == DiffAction::Modified)
                {
                    juce::String cpErr;
                    if (!FileHasher::copyFileAtomicPreservingTime(entry.sourceFile, entry.targetFile, cpErr))
                    {
                        result.errorMessage = cpErr;
                        return result;
                    }
                    ++result.copiedFiles;
                    result.copiedBytes += entry.sizeBytes;
                }
                else if (entry.action == DiffAction::Deleted)
                {
                    if (entry.targetFile.existsAsFile())
                    {
                        const juce::File parentDir = entry.targetFile.getParentDirectory();
                        if (!entry.targetFile.deleteFile())
                        {
                            result.errorMessage = utf8("Datei konnte nicht gelöscht werden: ") + entry.targetFile.getFullPathName();
                            return result;
                        }
                        ++result.deletedFiles;

                        juce::File groupLiveRoot = targetRoot;
                        if (ioTarget.kind == TargetKind::CloudFolder)
                        {
                            groupLiveRoot = targetRoot.getChildFile("Current").getChildFile(entry.archiveSlug);
                        }
                        else
                        {
                            for (const auto& g : groups)
                            {
                                if (g.id == entry.groupId)
                                {
                                    juce::String dummyWarn;
                                    groupLiveRoot = resolveBackupPcGroupDir(ioTarget, g, dummyWarn);
                                    break;
                                }
                            }
                        }
                        if (groupLiveRoot.isDirectory())
                            pruneEmptyParentDirectories(groupLiveRoot, parentDir);
                    }
                }
            }

            if (result.archivedOldFiles > 0 || plan.addedCount > 0)
            {
                historyRunDir.createDirectory();
                writeRunManifest(historyRunDir, runId, nowIso, userNote.trim(), false,
                                 plan.addedCount, plan.modifiedCount, plan.deletedCount,
                                 result.copiedBytes, archivedRecords);
            }

            result.prunedVersions = pruneOldVersionFolders(historyBase, ioTarget.maxVersionsToKeep);
        }

        // Compute mirrored totals across enabled groups
        int totalFiles = 0;
        int64_t totalBytes = 0;
        juce::StringArray dummyWarnings;
        const auto enabled = resolveEnabledGroups(groups, ioTarget, targetRoot, {}, dummyWarnings);
        for (const auto& rgt : enabled)
        {
            std::map<juce::String, juce::File> srcMap;
            collectFilesMap(rgt.sourceDir, rgt.flatJsonOnly, srcMap, nullptr);
            for (const auto& [rel, f] : srcMap)
            {
                ++totalFiles;
                totalBytes += f.getSize();
            }
        }

        ioTarget.lastSyncIso = nowIso;
        ioTarget.lastSyncNote = userNote.trim();
        ioTarget.lastTotalFiles = totalFiles;
        ioTarget.lastTotalBytes = totalBytes;
        result.totalMirroredFiles = totalFiles;
        result.totalMirroredBytes = totalBytes;

        writeTargetStateFile(targetRoot, ioTarget, {});
        emitProgress(onProgress, 1.0, utf8("Synchronisation abgeschlossen"), {});
        result.ok = true;
        return result;
    }

    // UsbSsd: Full snapshot with NTFS hardlinks
    const juce::File snapshotsDir = targetRoot.getChildFile("Snapshots");
    if (!snapshotsDir.isDirectory() && !snapshotsDir.createDirectory())
    {
        result.errorMessage = utf8("Snapshots-Ordner konnte nicht erstellt werden: ") + snapshotsDir.getFullPathName();
        return result;
    }

    // Clean up stale incomplete runs
    {
        juce::Array<juce::File> dirs;
        snapshotsDir.findChildFiles(dirs, juce::File::findDirectories, false);
        for (const auto& d : dirs)
        {
            if (d.getFileName().startsWithIgnoreCase(".in_progress_"))
                d.deleteRecursively();
        }
    }

    const juce::File prevSnapshotDir = findLatestUsbSnapshotDir(targetRoot);
    if (!plan.hasChanges() && userNote.trim().isEmpty() && prevSnapshotDir.isDirectory())
    {
        ioTarget.lastSyncIso = nowIso;
        ioTarget.lastTotalFiles = plan.unchangedCount;
        ioTarget.lastTotalBytes = plan.unchangedBytes;
        result.runId = prevSnapshotDir.getFileName();
        result.totalMirroredFiles = plan.unchangedCount;
        result.totalMirroredBytes = plan.unchangedBytes;
        writeTargetStateFile(targetRoot, ioTarget, prevSnapshotDir.getFileName());
        emitProgress(onProgress, 1.0, utf8("Bereits aktuell (kein neuer Snapshot nötig)"), {});
        result.ok = true;
        return result;
    }

    const juce::String runId = makeUniqueRunIdInFolder(snapshotsDir, makeRunId(userNote));
    result.runId = runId;

    const juce::File stagingDir = snapshotsDir.getChildFile(".in_progress_" + runId);
    if (!stagingDir.createDirectory())
    {
        result.errorMessage = utf8("Staging-Ordner konnte nicht erstellt werden: ") + stagingDir.getFullPathName();
        return result;
    }

    struct SnapshotItem
    {
        juce::File srcFile;
        juce::File dstFile;
        juce::File prevFile;
        juce::String relDisplay;
    };

    std::vector<SnapshotItem> allItems;
    juce::StringArray dummyWarns;
    const auto resolvedGroups = resolveEnabledGroups(groups, ioTarget, targetRoot, prevSnapshotDir, dummyWarns);
    for (const auto& rgt : resolvedGroups)
    {
        std::map<juce::String, juce::File> srcFiles;
        collectFilesMap(rgt.sourceDir, rgt.flatJsonOnly, srcFiles, cancelFlag);
        for (const auto& [rel, srcFile] : srcFiles)
        {
            SnapshotItem item;
            item.srcFile = srcFile;
            item.dstFile = stagingDir.getChildFile(rgt.group->archiveSlug).getChildFile(rel);
            if (prevSnapshotDir.isDirectory())
                item.prevFile = prevSnapshotDir.getChildFile(rgt.group->archiveSlug).getChildFile(rel);
            item.relDisplay = rgt.group->archiveSlug + "/" + rel;
            allItems.push_back(std::move(item));
        }
    }

    int64_t totalSnapshotBytes = 0;
    const size_t totalCount = std::max<size_t>(1, allItems.size());
    for (size_t i = 0; i < allItems.size(); ++i)
    {
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
        {
            stagingDir.deleteRecursively();
            result.cancelled = true;
            result.errorMessage = utf8("Snapshot abgebrochen (Zwischenordner bereinigt).");
            return result;
        }

        const auto& item = allItems[i];
        const int64_t srcSize = item.srcFile.getSize();
        totalSnapshotBytes += srcSize;

        emitProgress(onProgress,
                     static_cast<double>(i) / static_cast<double>(totalCount),
                     utf8("Erstelle USB-Snapshot..."),
                     item.relDisplay);

        if (item.prevFile.existsAsFile() && FileHasher::filesMatchQuick(item.srcFile, item.prevFile))
        {
            bool wasHardlinked = false;
            juce::String hlErr;
            if (!FileHasher::createHardLinkOrCopy(item.prevFile, item.dstFile, wasHardlinked, hlErr))
            {
                stagingDir.deleteRecursively();
                result.errorMessage = hlErr;
                return result;
            }
            if (wasHardlinked)
                ++result.hardlinkedFiles;
            else
            {
                ++result.copiedFiles;
                result.copiedBytes += srcSize;
            }
        }
        else
        {
            juce::String cpErr;
            if (!FileHasher::copyFileAtomicPreservingTime(item.srcFile, item.dstFile, cpErr))
            {
                stagingDir.deleteRecursively();
                result.errorMessage = cpErr;
                return result;
            }
            ++result.copiedFiles;
            result.copiedBytes += srcSize;
        }
    }

    writeRunManifest(stagingDir, runId, nowIso, userNote.trim(), true,
                     plan.addedCount, plan.modifiedCount, plan.deletedCount,
                     totalSnapshotBytes, {});

    const juce::File finalSnapshotDir = snapshotsDir.getChildFile(runId);
    if (!stagingDir.moveFileTo(finalSnapshotDir))
    {
        stagingDir.deleteRecursively();
        result.errorMessage = utf8("Snapshot konnte nicht finalisiert werden: ") + finalSnapshotDir.getFullPathName();
        return result;
    }

    ioTarget.lastSyncIso = nowIso;
    ioTarget.lastSyncNote = userNote.trim();
    ioTarget.lastTotalFiles = static_cast<int>(allItems.size());
    ioTarget.lastTotalBytes = totalSnapshotBytes;

    result.totalMirroredFiles = static_cast<int>(allItems.size());
    result.totalMirroredBytes = totalSnapshotBytes;

    writeTargetStateFile(targetRoot, ioTarget, runId);
    result.prunedVersions = pruneOldVersionFolders(snapshotsDir, ioTarget.maxVersionsToKeep);

    emitProgress(onProgress, 1.0, utf8("USB-Snapshot abgeschlossen"), {});
    result.ok = true;
    return result;
}

VerifyResult SyncEngine::verifyTargetSha256(const std::vector<SourceGroup>& groups,
                                            const TargetConfig& target,
                                            std::atomic<bool>* cancelFlag,
                                            ProgressCallback onProgress)
{
    VerifyResult vr;
    juce::String err;
    const juce::File targetRoot = resolveTargetRootDirectory(target, err);
    if (err.isNotEmpty())
    {
        vr.errorDetails.add(err);
        return vr;
    }

    juce::File usbBaseline;
    if (target.kind == TargetKind::UsbSsd)
    {
        usbBaseline = findLatestUsbSnapshotDir(targetRoot);
        if (!usbBaseline.isDirectory())
        {
            vr.errorDetails.add(utf8("Kein USB-Snapshot zum Prüfen vorhanden."));
            return vr;
        }
    }

    juce::StringArray dummyWarns;
    const auto resolvedGroups = resolveEnabledGroups(groups, target, targetRoot, usbBaseline, dummyWarns);

    struct FilePair
    {
        juce::String label;
        juce::File src;
        juce::File dst;
    };
    std::vector<FilePair> pairs;

    for (const auto& rgt : resolvedGroups)
    {
        std::map<juce::String, juce::File> srcFiles;
        collectFilesMap(rgt.sourceDir, rgt.flatJsonOnly, srcFiles, cancelFlag);
        for (const auto& [rel, srcFile] : srcFiles)
        {
            pairs.push_back({
                rgt.group->archiveSlug + "/" + rel,
                srcFile,
                rgt.liveOrBaselineDir.getChildFile(rel)
            });
        }
    }

    const size_t total = std::max<size_t>(1, pairs.size());
    for (size_t i = 0; i < pairs.size(); ++i)
    {
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
        {
            vr.cancelled = true;
            vr.errorDetails.add(utf8("Prüfung abgebrochen."));
            return vr;
        }

        const auto& p = pairs[i];
        emitProgress(onProgress,
                     static_cast<double>(i) / static_cast<double>(total),
                     utf8("SHA-256 Prüfung..."),
                     p.label);

        if (!p.dst.existsAsFile())
        {
            ++vr.missingFiles;
            if (vr.errorDetails.size() < 50)
                vr.errorDetails.add(utf8("Fehlt am Ziel: ") + p.label);
            continue;
        }

        if (p.src.getSize() != p.dst.getSize())
        {
            ++vr.mismatchedFiles;
            if (vr.errorDetails.size() < 50)
                vr.errorDetails.add(utf8("Größe abweichend: ") + p.label);
            continue;
        }

        const juce::String hSrc = FileHasher::computeSha256Hex(p.src, cancelFlag);
        const juce::String hDst = FileHasher::computeSha256Hex(p.dst, cancelFlag);
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
        {
            vr.cancelled = true;
            vr.errorDetails.add(utf8("Prüfung abgebrochen."));
            return vr;
        }

        ++vr.checkedFiles;
        if (hSrc.isEmpty() || hSrc != hDst)
        {
            ++vr.mismatchedFiles;
            if (vr.errorDetails.size() < 50)
                vr.errorDetails.add(utf8("SHA-256 Prüfsummen-Fehler: ") + p.label);
        }
    }

    emitProgress(onProgress, 1.0, utf8("SHA-256 Prüfung beendet"), {});
    vr.ok = (vr.missingFiles == 0 && vr.mismatchedFiles == 0);
    return vr;
}

std::vector<VersionRunInfo> SyncEngine::listVersions(const TargetConfig& target)
{
    std::vector<VersionRunInfo> runs;
    juce::String err;
    const juce::File targetRoot = resolveTargetRootDirectory(target, err);
    if (!targetRoot.isDirectory())
        return runs;

    juce::File versionsBase;
    bool defaultFullSnapshot = false;
    switch (target.kind)
    {
        case TargetKind::BackupPc:
            versionsBase = targetRoot.getChildFile("_StageSync_History");
            break;
        case TargetKind::UsbSsd:
            versionsBase = targetRoot.getChildFile("Snapshots");
            defaultFullSnapshot = true;
            break;
        case TargetKind::CloudFolder:
            versionsBase = targetRoot.getChildFile("History");
            break;
    }

    if (!versionsBase.isDirectory())
        return runs;

    juce::Array<juce::File> subdirs;
    versionsBase.findChildFiles(subdirs, juce::File::findDirectories, false);

    for (const auto& dir : subdirs)
    {
        if (dir.getFileName().startsWithIgnoreCase(".in_progress_"))
            continue;

        VersionRunInfo info;
        info.runId = dir.getFileName();
        info.folder = dir;
        info.isFullSnapshot = defaultFullSnapshot;

        const juce::File manifest = dir.getChildFile("manifest.json");
        if (manifest.existsAsFile())
        {
            const auto parsed = juce::JSON::parse(manifest.loadFileAsString());
            if (const auto* obj = parsed.getDynamicObject())
            {
                if (obj->hasProperty("createdAtIso"))
                    info.createdAtIso = obj->getProperty("createdAtIso").toString();
                if (obj->hasProperty("note"))
                    info.note = obj->getProperty("note").toString();
                if (obj->hasProperty("isFullSnapshot"))
                    info.isFullSnapshot = static_cast<bool>(obj->getProperty("isFullSnapshot"));
                info.addedCount = static_cast<int>(obj->getProperty("addedCount"));
                info.modifiedCount = static_cast<int>(obj->getProperty("modifiedCount"));
                info.deletedCount = static_cast<int>(obj->getProperty("deletedCount"));
                info.totalBytes = static_cast<int64_t>(static_cast<juce::int64>(obj->getProperty("totalBytes")));
            }
        }

        if (info.createdAtIso.isEmpty())
            info.createdAtIso = dir.getLastModificationTime().toISO8601(true);

        if (info.totalBytes <= 0)
        {
            int count = 0;
            computeFolderTotals(dir, count, info.totalBytes);
        }

        runs.push_back(std::move(info));
    }

    std::sort(runs.begin(), runs.end(), [](const VersionRunInfo& a, const VersionRunInfo& b)
    {
        return a.runId > b.runId;
    });
    return runs;
}

std::vector<VersionFileEntry> SyncEngine::listFilesInVersion(const VersionRunInfo& run,
                                                             const juce::String& searchFilter)
{
    std::vector<VersionFileEntry> out;
    if (!run.folder.isDirectory())
        return out;

    std::map<juce::String, juce::String> changeKindsByRel;
    const juce::File manifest = run.folder.getChildFile("manifest.json");
    if (manifest.existsAsFile())
    {
        const auto parsed = juce::JSON::parse(manifest.loadFileAsString());
        if (const auto* obj = parsed.getDynamicObject())
        {
            if (const auto* arr = obj->getProperty("archivedFiles").getArray())
            {
                for (const auto& item : *arr)
                {
                    if (const auto* rObj = item.getDynamicObject())
                    {
                        const juce::String fullSlugRel = normalizeRelPath(
                            rObj->getProperty("groupSlug").toString() + "/" + rObj->getProperty("relativePath").toString());
                        changeKindsByRel[fullSlugRel] = rObj->getProperty("changeKind").toString();
                    }
                }
            }
        }
    }

    const juce::String filterLower = searchFilter.trim().toLowerCase();
    const juce::String rootNorm = run.folder.getFullPathName().replaceCharacter('/', '\\').trimCharactersAtEnd("\\");

    static const char* kKnownSlugs[] = {
        "Stageplayer/Songs/",
        "Stageplayer/Backups/",
        "Stageplayer/Archiv/",
        "Stageplayer/Song Archiv/",
        "StageLight/config/",
        "HauptPC_AppConfig/StagePlayerPro/"
    };

    for (const auto& entry : juce::RangedDirectoryIterator(run.folder, true, "*", juce::File::findFiles))
    {
        const juce::File f = entry.getFile();
        if (f.getFileName().equalsIgnoreCase("manifest.json") || isIgnoredFileName(f.getFileName()))
            continue;

        const juce::String fullNorm = f.getFullPathName().replaceCharacter('/', '\\');
        juce::String fullRel = fullNorm.substring(rootNorm.length()).trimCharactersAtStart("\\");
        fullRel = normalizeRelPath(fullRel);

        if (filterLower.isNotEmpty() && !fullRel.toLowerCase().contains(filterLower))
            continue;

        juce::String slug;
        juce::String innerRel = fullRel;

        for (const char* known : kKnownSlugs)
        {
            const juce::String prefix(known);
            if (fullRel.startsWithIgnoreCase(prefix))
            {
                slug = prefix.trimCharactersAtEnd("/");
                innerRel = fullRel.substring(prefix.length());
                break;
            }
        }

        if (slug.isEmpty())
        {
            const int slash1 = fullRel.indexOfChar('/');
            if (slash1 > 0)
            {
                slug = fullRel.substring(0, slash1);
                innerRel = fullRel.substring(slash1 + 1);
            }
        }

        VersionFileEntry ve;
        ve.groupSlug = slug;
        ve.relativePath = innerRel;
        ve.storedFile = f;
        ve.sizeBytes = f.getSize();
        ve.modifiedTime = f.getLastModificationTime();

        auto it = changeKindsByRel.find(fullRel);
        ve.changeKind = (it != changeKindsByRel.end())
            ? it->second
            : (run.isFullSnapshot ? "snapshot" : "archived");

        out.push_back(std::move(ve));
    }

    std::sort(out.begin(), out.end(), [](const VersionFileEntry& a, const VersionFileEntry& b)
    {
        if (a.groupSlug != b.groupSlug)
            return a.groupSlug < b.groupSlug;
        return a.relativePath.compareNatural(b.relativePath) < 0;
    });
    return out;
}

bool SyncEngine::restoreFileOrFolder(const std::vector<SourceGroup>& groups,
                                     const VersionRunInfo& run,
                                     const juce::String& groupSlug,
                                     const juce::String& relativePath,
                                     bool restoreEnclosingSongFolder,
                                     const juce::File& safetyBackupBaseDir,
                                     juce::String& outMessage)
{
    const SourceGroup* matchedGroup = nullptr;
    for (const auto& g : groups)
    {
        if (g.archiveSlug.equalsIgnoreCase(groupSlug))
        {
            matchedGroup = &g;
            break;
        }
    }

    if (matchedGroup == nullptr)
    {
        outMessage = utf8("Keine aktive Quelle für Paket gefunden: ") + groupSlug;
        return false;
    }

    const juce::File groupSourceRoot(matchedGroup->sourcePath);
    const juce::File versionGroupRoot = run.folder.getChildFile(matchedGroup->archiveSlug);
    if (!versionGroupRoot.isDirectory())
    {
        outMessage = utf8("Paketordner in Version nicht gefunden: ") + versionGroupRoot.getFullPathName();
        return false;
    }

    const juce::String relNorm = normalizeRelPath(relativePath);
    std::vector<juce::String> relPathsToRestore;

    if (restoreEnclosingSongFolder)
    {
        const int slashPos = relNorm.indexOfChar('/');
        if (slashPos > 0)
        {
            const juce::String topFolder = relNorm.substring(0, slashPos);
            const juce::File versionSubDir = versionGroupRoot.getChildFile(topFolder);
            std::map<juce::String, juce::File> subFiles;
            collectFilesMap(versionSubDir, false, subFiles, nullptr);
            for (const auto& [subRel, f] : subFiles)
                relPathsToRestore.push_back(topFolder + "/" + subRel);
        }
    }

    if (relPathsToRestore.empty())
        relPathsToRestore.push_back(relNorm);

    const juce::File safetyRunDir = safetyBackupBaseDir.getChildFile(makeRunId("Vor_Restore"));
    int restoredCount = 0;
    int safetyBackedCount = 0;

    for (const auto& rel : relPathsToRestore)
    {
        const juce::File srcVersionFile = versionGroupRoot.getChildFile(rel);
        if (!srcVersionFile.existsAsFile())
        {
            outMessage = utf8("Gesicherte Datei nicht gefunden: ") + srcVersionFile.getFullPathName();
            return false;
        }

        const juce::File targetLiveFile = groupSourceRoot.getChildFile(rel);
        if (targetLiveFile.existsAsFile())
        {
            const juce::File safetyFile = safetyRunDir.getChildFile(matchedGroup->archiveSlug).getChildFile(rel);
            juce::String sbErr;
            if (!FileHasher::copyFileAtomicPreservingTime(targetLiveFile, safetyFile, sbErr))
            {
                outMessage = utf8("Sicherheitskopie vor Wiederherstellung fehlgeschlagen: ") + sbErr;
                return false;
            }
            ++safetyBackedCount;
        }

        juce::String restoreErr;
        if (!FileHasher::copyFileAtomicPreservingTime(srcVersionFile, targetLiveFile, restoreErr))
        {
            outMessage = utf8("Wiederherstellung fehlgeschlagen: ") + restoreErr;
            return false;
        }
        ++restoredCount;
    }

    outMessage = juce::String(restoredCount) + utf8(" Datei(en) wiederhergestellt nach ")
               + groupSourceRoot.getFullPathName() + ".";
    if (safetyBackedCount > 0)
    {
        outMessage += utf8("\nVorherige Live-Dateien gesichert unter:\n")
                    + safetyRunDir.getFullPathName();
    }
    return true;
}

TargetHealthInfo SyncEngine::evaluateTargetHealth(const TargetConfig& target, const DiffPlan* cachedDiff)
{
    TargetHealthInfo info;
    if (target.kind == TargetKind::CloudFolder)
        info.activeCloudProcesses = FileHasher::detectRunningCloudClients();

    juce::String err;
    const juce::File resolved = resolveTargetRootDirectory(target, err);
    info.resolvedPath = resolved;

    if (target.kind == TargetKind::BackupPc && target.primaryPath.trim().isEmpty())
    {
        info.state = AmpelState::Unconfigured;
        info.headline = utf8("Nicht eingerichtet");
        info.detail = utf8("Netzwerk-Freigabe des Backup-PCs wählen (z. B. \\\\BACKUP-PC\\Live System\\Stageplayer).");
        return info;
    }
    if (target.kind == TargetKind::UsbSsd && target.primaryPath.trim().isEmpty() && target.usbVolumeGuid.trim().isEmpty())
    {
        info.state = AmpelState::Unconfigured;
        info.headline = utf8("Nicht eingerichtet");
        info.detail = utf8("Zielordner auf externer USB-SSD auswählen und initialisieren.");
        return info;
    }
    if (target.kind == TargetKind::CloudFolder && target.primaryPath.trim().isEmpty())
    {
        info.state = AmpelState::Unconfigured;
        info.headline = utf8("Nicht eingerichtet");
        info.detail = utf8("Lokalen Cloud-Ordner auswählen (z. B. OneDrive\\StageSync_Backup).");
        return info;
    }

    if (!resolved.isDirectory())
    {
        info.state = AmpelState::Offline;
        info.headline = (target.kind == TargetKind::UsbSsd)
            ? utf8("USB-SSD nicht angesteckt")
            : utf8("Ziel nicht erreichbar");
        info.detail = err;
        return info;
    }

    if (cachedDiff != nullptr)
    {
        if (!cachedDiff->ok)
        {
            info.state = AmpelState::RedError;
            info.headline = utf8("Prüfung fehlgeschlagen");
            info.detail = cachedDiff->errorMessage;
            return info;
        }
        if (cachedDiff->hasChanges())
        {
            info.state = AmpelState::AmberWarning;
            info.headline = utf8("Änderungen ausstehend");
            info.detail = "+" + juce::String(cachedDiff->addedCount) + utf8(" neu, ~")
                        + juce::String(cachedDiff->modifiedCount) + utf8(" geändert, -")
                        + juce::String(cachedDiff->deletedCount) + utf8(" gelöscht (")
                        + formatByteSize(cachedDiff->bytesToCopy) + ")";
            return info;
        }
    }

    if (target.lastSyncIso.trim().isEmpty())
    {
        info.state = AmpelState::AmberWarning;
        info.headline = utf8("Noch nie synchronisiert");
        info.detail = utf8("Bitte Vorschau prüfen oder ersten Sync starten.");
        return info;
    }

    const juce::Time lastSync = juce::Time::fromISO8601(target.lastSyncIso);
    const double ageDays = (juce::Time::getCurrentTime() - lastSync).inDays();
    if (target.warnAfterDays > 0 && ageDays > static_cast<double>(target.warnAfterDays))
    {
        info.state = AmpelState::AmberWarning;
        info.headline = utf8("Backup veraltet (") + juce::String(static_cast<int>(ageDays)) + utf8(" Tage)");
        info.detail = utf8("Letzter Sync: ") + lastSync.formatted("%d.%m.%Y %H:%M");
        return info;
    }

    info.state = AmpelState::GreenOk;
    info.headline = (cachedDiff != nullptr && !cachedDiff->hasChanges())
        ? utf8("100 % synchron")
        : utf8("Aktuell (letzter Stand)");
    info.detail = utf8("Letzter Sync: ") + lastSync.formatted("%d.%m.%Y %H:%M")
                + " • " + juce::String(target.lastTotalFiles) + " Dateien (" + formatByteSize(target.lastTotalBytes) + ")";
    return info;
}

juce::File SyncEngine::getDefaultRestoreSafetyBackupDir()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("StageSync")
        .getChildFile("RestoreSafetyBackup");
}

DiffPlan SyncEngine::computeUsbPullDiffPlan(const std::vector<SourceGroup>& localGroups,
                                            const TargetConfig& usbTarget,
                                            const juce::File& explicitSnapshotDir,
                                            std::atomic<bool>* cancelFlag,
                                            ProgressCallback onProgress)
{
    DiffPlan plan;
    plan.targetKind = TargetKind::UsbSsd;

    juce::File snapshotDir = explicitSnapshotDir;
    if (!snapshotDir.isDirectory())
    {
        const juce::File usbRoot = UsbDriveDetector::discoverOrResolveUsbTargetFolder(usbTarget);
        if (!usbRoot.isDirectory())
        {
            plan.errorMessage = utf8("Kein StageSync-USB-Medium gefunden. Bitte USB-Stick / USB-SSD anschließen oder Zielordner wählen.");
            return plan;
        }
        snapshotDir = findLatestUsbSnapshotDir(usbRoot);
        if (!snapshotDir.isDirectory())
        {
            plan.errorMessage = utf8("Auf dem USB-Medium wurde noch kein Snapshot unter Snapshots\\ gefunden.");
            return plan;
        }
    }

    plan.resolvedTargetRoot = snapshotDir.getFullPathName();
    const int totalGroups = std::max(1, static_cast<int>(localGroups.size()));

    for (size_t gi = 0; gi < localGroups.size(); ++gi)
    {
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
        {
            plan.errorMessage = utf8("Vorgang abgebrochen.");
            return plan;
        }

        const auto& g = localGroups[gi];
        // Hardware-Config protection: never pull main-PC app config onto a Backup-PC
        if (g.forbidOnBackupPc)
            continue;
        if (!usbTarget.isGroupEnabled(g.id))
            continue;

        const juce::File snapGroupDir = snapshotDir.getChildFile(g.archiveSlug);
        if (!snapGroupDir.isDirectory())
        {
            plan.warnings.add(utf8("Nicht im USB-Snapshot enthalten (übersprungen): ") + g.displayName);
            continue;
        }

        const juce::String localPathTrim = g.sourcePath.trim();
        if (localPathTrim.isEmpty())
        {
            plan.warnings.add(utf8("Lokaler Zielpfad ist leer (übersprungen): ") + g.displayName);
            continue;
        }
#ifndef _WIN32
        if (localPathTrim.length() >= 2 && localPathTrim[1] == ':')
        {
            plan.warnings.add(utf8("Windows-Pfad unter Linux übersprungen (bitte unter Quellen & Ordner anpassen): ") + localPathTrim);
            continue;
        }
#endif

        const juce::File localGroupDir(localPathTrim);
        emitProgress(onProgress,
                     static_cast<double>(gi) / static_cast<double>(totalGroups),
                     utf8("Vergleiche USB-Snapshot mit lokalem Ordner: ") + g.displayName + "...",
                     snapGroupDir.getFullPathName());

        std::map<juce::String, juce::File> usbFiles;
        collectFilesMap(snapGroupDir, false, usbFiles, cancelFlag);

        std::map<juce::String, juce::File> localFiles;
        if (localGroupDir.isDirectory())
            collectFilesMap(localGroupDir, false, localFiles, cancelFlag);

        for (const auto& [rel, usbFile] : usbFiles)
        {
            if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
            {
                plan.errorMessage = utf8("Vorgang abgebrochen.");
                return plan;
            }

            const int64_t usbSize = usbFile.getSize();
            auto it = localFiles.find(rel);
            if (it == localFiles.end())
            {
                DiffEntry de;
                de.groupId = g.id;
                de.groupName = g.displayName;
                de.archiveSlug = g.archiveSlug;
                de.relativePath = rel;
                de.sourceFile = usbFile;
                de.targetFile = localGroupDir.getChildFile(rel);
                de.action = DiffAction::Added;
                de.sizeBytes = usbSize;
                plan.entries.push_back(std::move(de));
                ++plan.addedCount;
                plan.bytesToCopy += usbSize;
            }
            else if (!FileHasher::filesMatchQuick(usbFile, it->second))
            {
                DiffEntry de;
                de.groupId = g.id;
                de.groupName = g.displayName;
                de.archiveSlug = g.archiveSlug;
                de.relativePath = rel;
                de.sourceFile = usbFile;
                de.targetFile = it->second;
                de.action = DiffAction::Modified;
                de.sizeBytes = usbSize;
                de.oldSizeBytes = it->second.getSize();
                plan.entries.push_back(std::move(de));
                ++plan.modifiedCount;
                plan.bytesToCopy += usbSize;
            }
            else
            {
                ++plan.unchangedCount;
                plan.unchangedBytes += usbSize;
            }
        }

        for (const auto& [rel, localFile] : localFiles)
        {
            if (usbFiles.find(rel) == usbFiles.end())
            {
                DiffEntry de;
                de.groupId = g.id;
                de.groupName = g.displayName;
                de.archiveSlug = g.archiveSlug;
                de.relativePath = rel;
                de.targetFile = localFile;
                de.action = DiffAction::Deleted;
                de.oldSizeBytes = localFile.getSize();
                plan.entries.push_back(std::move(de));
                ++plan.deletedCount;
            }
        }
    }

    emitProgress(onProgress, 1.0, utf8("USB-Import Vergleich abgeschlossen"), {});
    plan.ok = true;
    return plan;
}

SyncResult SyncEngine::executeUsbPullToLocalPc(const std::vector<SourceGroup>& localGroups,
                                               const TargetConfig& usbTarget,
                                               const juce::File& explicitSnapshotDir,
                                               const juce::String& userNote,
                                               const juce::File& safetyBackupBaseDir,
                                               std::atomic<bool>* cancelFlag,
                                               ProgressCallback onProgress)
{
    SyncResult result;
    const DiffPlan plan = computeUsbPullDiffPlan(localGroups, usbTarget, explicitSnapshotDir, cancelFlag, onProgress);
    if (!plan.ok)
    {
        result.errorMessage = plan.errorMessage;
        result.cancelled = (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire));
        return result;
    }

    const juce::File snapshotDir(plan.resolvedTargetRoot);
    const juce::String nowIso = juce::Time::getCurrentTime().toISO8601(true);
    result.finishedIso = nowIso;

    const juce::String baseNote = userNote.trim().isNotEmpty()
        ? ("Vor_USB_Sync_" + userNote.trim())
        : ("Vor_USB_Sync_" + snapshotDir.getFileName());
    const juce::String runId = makeUniqueRunIdInFolder(safetyBackupBaseDir, makeRunId(baseNote));
    result.runId = runId;

    if (plan.hasChanges())
    {
        const juce::File safetyRunDir = safetyBackupBaseDir.getChildFile(runId);
        std::vector<ArchivedRecord> archivedRecords;
        const size_t totalOps = std::max<size_t>(1, plan.entries.size());

        for (size_t i = 0; i < plan.entries.size(); ++i)
        {
            if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
            {
                result.cancelled = true;
                result.errorMessage = utf8("USB-Import durch Benutzer abgebrochen.");
                return result;
            }

            const auto& entry = plan.entries[i];
            emitProgress(onProgress,
                         static_cast<double>(i) / static_cast<double>(totalOps),
                         utf8("Synchronisiere vom USB-Medium auf diesen PC..."),
                         entry.relativePath);

            if ((entry.action == DiffAction::Modified || entry.action == DiffAction::Deleted)
                && entry.targetFile.existsAsFile())
            {
                const juce::File safetyDst = safetyRunDir.getChildFile(entry.archiveSlug).getChildFile(entry.relativePath);
                juce::String archErr;
                if (!FileHasher::copyFileAtomicPreservingTime(entry.targetFile, safetyDst, archErr))
                {
                    result.errorMessage = utf8("Sicherheitskopie vor USB-Import fehlgeschlagen: ") + archErr;
                    return result;
                }
                ++result.archivedOldFiles;
                archivedRecords.push_back({
                    entry.archiveSlug,
                    entry.relativePath,
                    entry.action == DiffAction::Modified ? "modified" : "deleted",
                    entry.oldSizeBytes
                });
            }

            if (entry.action == DiffAction::Added || entry.action == DiffAction::Modified)
            {
                juce::String cpErr;
                if (!FileHasher::copyFileAtomicPreservingTime(entry.sourceFile, entry.targetFile, cpErr))
                {
                    result.errorMessage = cpErr;
                    return result;
                }
                ++result.copiedFiles;
                result.copiedBytes += entry.sizeBytes;
            }
            else if (entry.action == DiffAction::Deleted)
            {
                if (entry.targetFile.existsAsFile())
                {
                    const juce::File parentDir = entry.targetFile.getParentDirectory();
                    if (!entry.targetFile.deleteFile())
                    {
                        result.errorMessage = utf8("Lokale Datei konnte nicht gelöscht werden: ") + entry.targetFile.getFullPathName();
                        return result;
                    }
                    ++result.deletedFiles;

                    for (const auto& g : localGroups)
                    {
                        if (g.id == entry.groupId)
                        {
                            const juce::File localGroupRoot(g.sourcePath.trim());
                            if (localGroupRoot.isDirectory())
                                pruneEmptyParentDirectories(localGroupRoot, parentDir);
                            break;
                        }
                    }
                }
            }
        }

        if (result.archivedOldFiles > 0)
        {
            safetyRunDir.createDirectory();
            writeRunManifest(safetyRunDir, runId, nowIso, baseNote, false,
                             plan.addedCount, plan.modifiedCount, plan.deletedCount,
                             result.copiedBytes, archivedRecords);
        }

        result.prunedVersions = pruneOldVersionFolders(safetyBackupBaseDir, std::max(10, usbTarget.maxVersionsToKeep));
    }

    result.totalMirroredFiles = plan.unchangedCount + result.copiedFiles;
    result.totalMirroredBytes = plan.unchangedBytes + result.copiedBytes;

    emitProgress(onProgress, 1.0, utf8("USB-Import auf diesen PC abgeschlossen"), {});
    result.ok = true;
    return result;
}

} // namespace stagesync
