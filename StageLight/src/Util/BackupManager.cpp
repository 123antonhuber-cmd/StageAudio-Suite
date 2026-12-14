#include "Util/BackupManager.h"
#include "Util/PlatformWin32.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace stagelight::util
{

namespace
{

constexpr const char* kBackupFormat = "stagelight_backup";
constexpr int kBackupFormatVersion = 1;

#ifndef STAGELIGHT_VERSION
#define STAGELIGHT_VERSION "0.6.0"
#endif

std::tm currentLocalTm()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmVal {};
#ifdef _WIN32
    localtime_s(&tmVal, &t);
#else
    localtime_r(&t, &tmVal);
#endif
    return tmVal;
}

std::string formatIsoTimestampNow()
{
    const std::tm tmVal = currentLocalTm();
    char buf[32] {};
    std::snprintf(
        buf,
        sizeof(buf),
        "%04d-%02d-%02dT%02d:%02d:%02d",
        tmVal.tm_year + 1900,
        tmVal.tm_mon + 1,
        tmVal.tm_mday,
        tmVal.tm_hour,
        tmVal.tm_min,
        tmVal.tm_sec);
    return std::string(buf);
}

std::string formatFileTimestampNow()
{
    const std::tm tmVal = currentLocalTm();
    char buf[32] {};
    std::snprintf(
        buf,
        sizeof(buf),
        "%04d%02d%02d_%02d%02d%02d",
        tmVal.tm_year + 1900,
        tmVal.tm_mon + 1,
        tmVal.tm_mday,
        tmVal.tm_hour,
        tmVal.tm_min,
        tmVal.tm_sec);
    return std::string(buf);
}

std::string computeFnv1a64Hex(const std::string& data)
{
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : data)
    {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    char buf[17] {};
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(hash));
    return std::string(buf);
}

std::string normalizeScope(const std::string& scope)
{
    return (scope == "scenes_only") ? std::string("scenes_only") : std::string("full");
}

std::string normalizeKind(const std::string& kind)
{
    if (kind == "auto" || kind == "pre_restore" || kind == "manual")
        return kind;
    return "manual";
}

void computeSummaryCounts(
    const Json* scenesDoc,
    const Json* patchDoc,
    int& sceneCount,
    int& folderCount,
    int& fixtureCount)
{
    sceneCount = 0;
    folderCount = 0;
    fixtureCount = 0;

    if (scenesDoc && scenesDoc->isObject())
    {
        const auto& sArr = scenesDoc->at("scenes");
        if (sArr.isArray())
            sceneCount = static_cast<int>(sArr.asArray().size());
        const auto& fArr = scenesDoc->at("folders");
        if (fArr.isArray())
            folderCount = static_cast<int>(fArr.asArray().size());
    }
    if (patchDoc && patchDoc->isObject())
    {
        const auto& fxArr = patchDoc->at("fixtures");
        if (fxArr.isArray())
            fixtureCount = static_cast<int>(fxArr.asArray().size());
    }
}

BackupInfo extractBackupInfo(const fs::path& filePath, const Json& doc)
{
    BackupInfo info;
    info.filename = filePath.filename().string();

    std::error_code ec;
    const uintmax_t fsize = fs::file_size(filePath, ec);
    if (!ec)
        info.sizeBytes = static_cast<uint64_t>(fsize);

    Json normalized;
    if (!BackupManager::normalizeBackupDocument(doc, normalized, nullptr))
    {
        info.valid = false;
        return info;
    }

    info.valid = true;
    info.kind = normalizeKind(normalized.getString("kind", "manual"));
    info.createdAt = normalized.getString("createdAt");
    info.label = normalized.getString("label");
    info.scope = normalizeScope(normalized.getString("scope", "full"));
    info.contentHash = normalized.getString("contentHash");

    const auto& files = normalized.at("files");
    const auto& summary = normalized.at("summary");
    info.includesScenes = files.contains("scenes") && files.at("scenes").isObject();
    info.includesPatch = files.contains("patch") && files.at("patch").isObject();
    info.includesAppConfig = files.contains("appConfig") && files.at("appConfig").isObject();

    int sc = 0;
    int fc = 0;
    int fxc = 0;
    computeSummaryCounts(
        info.includesScenes ? &files.at("scenes") : nullptr,
        info.includesPatch ? &files.at("patch") : nullptr,
        sc,
        fc,
        fxc);
    info.sceneCount = summary.isObject() ? summary.getInt("sceneCount", sc) : sc;
    info.folderCount = summary.isObject() ? summary.getInt("folderCount", fc) : fc;
    info.fixtureCount = summary.isObject() ? summary.getInt("fixtureCount", fxc) : fxc;
    return info;
}

} // namespace

bool BackupManager::isValidBackupFilename(const std::string& name)
{
    if (name.size() < 6 || name.size() > 180)
        return false;
    if (name.find("..") != std::string::npos)
        return false;
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
        return false;

    const std::string ext = ".json";
    if (name.size() <= ext.size() || name.compare(name.size() - ext.size(), ext.size(), ext) != 0)
        return false;

    for (unsigned char c : name)
    {
        const bool ok = std::isalnum(c) || c == '.' || c == '_' || c == '-';
        if (!ok)
            return false;
    }
    return true;
}

bool BackupManager::readJsonFile(const fs::path& path, Json& out, std::string* errOut)
{
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs)
    {
        if (errOut)
            *errOut = "Datei konnte nicht geoeffnet werden: " + path.string();
        return false;
    }

    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (ifs.bad())
    {
        if (errOut)
            *errOut = "Lesefehler bei Datei: " + path.string();
        return false;
    }

    return Json::parse(oss.str(), out, errOut);
}

bool BackupManager::writeJsonFileAtomic(const fs::path& path, const Json& doc, std::string* errOut)
{
    if (path.empty())
    {
        if (errOut)
            *errOut = "Kein Zielpfad angegeben";
        return false;
    }

    std::error_code ec;
    const fs::path parent = path.parent_path();
    if (!parent.empty())
    {
        fs::create_directories(parent, ec);
        if (ec)
        {
            if (errOut)
                *errOut = "Verzeichnis konnte nicht erstellt werden: " + parent.string() + " (" + ec.message() + ")";
            return false;
        }
    }

    const std::string serialized = doc.dump(2) + "\n";
    fs::path tmpPath = path;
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
                *errOut = "Schreibfehler bei temporaerer Datei: " + tmpPath.string();
            return false;
        }
    }

    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        if (errOut)
            *errOut = "Atomares Ersetzen fehlgeschlagen (Win32 " + std::to_string(GetLastError()) + ")";
        fs::remove(tmpPath, ec);
        return false;
    }
    return true;
}

std::string BackupManager::prefixForKind(const std::string& kind)
{
    if (kind == "auto")
        return "stagelight_auto";
    if (kind == "pre_restore")
        return "stagelight_pre_restore";
    return "stagelight_backup";
}

std::string BackupManager::makeExportFilename(const std::string& scope)
{
    const std::string normScope = normalizeScope(scope);
    const std::string tag = (normScope == "scenes_only") ? "Scenes" : "Backup";
    return "StageLight-" + tag + "-" + formatFileTimestampNow() + ".json";
}

bool BackupManager::buildBackupJson(
    const Json* scenesDoc,
    const Json* patchDoc,
    const Json* appConfigDoc,
    const BackupCreateOptions& opts,
    Json& outDoc,
    std::string* errOut)
{
    const std::string scope = normalizeScope(opts.scope);
    const std::string kind = normalizeKind(opts.kind);

    Json files = Json::object();
    const Json* usedScenes = nullptr;
    const Json* usedPatch = nullptr;
    const Json* usedConfig = nullptr;

    if (scenesDoc && scenesDoc->isObject())
    {
        files["scenes"] = *scenesDoc;
        usedScenes = &files.at("scenes");
    }
    if (scope == "full")
    {
        if (patchDoc && patchDoc->isObject())
        {
            files["patch"] = *patchDoc;
            usedPatch = &files.at("patch");
        }
        if (appConfigDoc && appConfigDoc->isObject())
        {
            files["appConfig"] = *appConfigDoc;
            usedConfig = &files.at("appConfig");
        }
    }

    if (!usedScenes && !usedPatch && !usedConfig)
    {
        if (errOut)
            *errOut = "Keine gueltigen Konfigurationsdaten fuer das Backup vorhanden";
        return false;
    }

    int sceneCount = 0;
    int folderCount = 0;
    int fixtureCount = 0;
    computeSummaryCounts(usedScenes, usedPatch, sceneCount, folderCount, fixtureCount);

    const std::string contentHash = computeFnv1a64Hex(files.dump());

    Json summary = Json::object();
    summary["sceneCount"] = sceneCount;
    summary["folderCount"] = folderCount;
    summary["fixtureCount"] = fixtureCount;
    summary["includesScenes"] = (usedScenes != nullptr);
    summary["includesPatch"] = (usedPatch != nullptr);
    summary["includesAppConfig"] = (usedConfig != nullptr);

    Json root = Json::object();
    root["format"] = kBackupFormat;
    root["formatVersion"] = kBackupFormatVersion;
    root["appVersion"] = STAGELIGHT_VERSION;
    root["createdAt"] = formatIsoTimestampNow();
    root["kind"] = kind;
    root["label"] = opts.label;
    root["scope"] = scope;
    root["contentHash"] = contentHash;
    root["summary"] = std::move(summary);
    root["files"] = std::move(files);

    outDoc = std::move(root);
    return true;
}

bool BackupManager::buildBackupJsonFromFiles(
    const BackupPaths& paths,
    const BackupCreateOptions& opts,
    Json& outDoc,
    std::string* errOut)
{
    const std::string scope = normalizeScope(opts.scope);

    Json scenesDoc;
    bool hasScenes = false;
    if (!paths.scenesPath.empty() && fs::exists(paths.scenesPath))
    {
        if (!readJsonFile(paths.scenesPath, scenesDoc, errOut))
            return false;
        hasScenes = true;
    }

    Json patchDoc;
    bool hasPatch = false;
    if (scope == "full" && !paths.patchPath.empty() && fs::exists(paths.patchPath))
    {
        if (!readJsonFile(paths.patchPath, patchDoc, errOut))
            return false;
        hasPatch = true;
    }

    Json appConfigDoc;
    bool hasAppConfig = false;
    if (scope == "full" && !paths.appConfigPath.empty() && fs::exists(paths.appConfigPath))
    {
        if (!readJsonFile(paths.appConfigPath, appConfigDoc, errOut))
            return false;
        hasAppConfig = true;
    }

    return buildBackupJson(
        hasScenes ? &scenesDoc : nullptr,
        hasPatch ? &patchDoc : nullptr,
        hasAppConfig ? &appConfigDoc : nullptr,
        opts,
        outDoc,
        errOut);
}

bool BackupManager::saveBackupToDirectory(
    const fs::path& backupsDir,
    const Json& backupDoc,
    const std::string& filenamePrefix,
    BackupInfo* infoOut,
    std::string* errOut)
{
    if (backupsDir.empty())
    {
        if (errOut)
            *errOut = "Kein Backup-Verzeichnis konfiguriert";
        return false;
    }

    std::error_code ec;
    fs::create_directories(backupsDir, ec);
    if (ec)
    {
        if (errOut)
            *errOut = "Backup-Verzeichnis konnte nicht erstellt werden: " + ec.message();
        return false;
    }

    const std::string prefix = filenamePrefix.empty() ? std::string("stagelight_backup") : filenamePrefix;
    const std::string stamp = formatFileTimestampNow();

    fs::path targetPath;
    for (int suffix = 1; suffix < 1000; ++suffix)
    {
        const std::string candidate = (suffix == 1)
            ? (prefix + "_" + stamp + ".json")
            : (prefix + "_" + stamp + "_" + std::to_string(suffix) + ".json");
        const fs::path p = backupsDir / candidate;
        if (!fs::exists(p, ec))
        {
            targetPath = p;
            break;
        }
    }

    if (targetPath.empty())
    {
        if (errOut)
            *errOut = "Konnte keinen eindeutigen Backup-Dateinamen erzeugen";
        return false;
    }

    if (!writeJsonFileAtomic(targetPath, backupDoc, errOut))
        return false;

    if (infoOut)
        *infoOut = extractBackupInfo(targetPath, backupDoc);
    return true;
}

std::vector<BackupInfo> BackupManager::listBackups(const fs::path& backupsDir)
{
    std::vector<BackupInfo> out;
    if (backupsDir.empty())
        return out;

    std::error_code ec;
    if (!fs::exists(backupsDir, ec) || !fs::is_directory(backupsDir, ec))
        return out;

    for (const auto& entry : fs::directory_iterator(backupsDir, ec))
    {
        if (ec)
            break;
        if (!entry.is_regular_file(ec))
            continue;
        const std::string fname = entry.path().filename().string();
        if (!isValidBackupFilename(fname))
            continue;

        Json doc;
        if (!readJsonFile(entry.path(), doc, nullptr))
            continue;

        BackupInfo info = extractBackupInfo(entry.path(), doc);
        if (info.valid)
            out.push_back(std::move(info));
    }

    std::sort(out.begin(), out.end(), [](const BackupInfo& a, const BackupInfo& b) {
        if (a.createdAt != b.createdAt)
            return a.createdAt > b.createdAt;
        return a.filename > b.filename;
    });
    return out;
}

bool BackupManager::loadBackupFromDirectory(
    const fs::path& backupsDir,
    const std::string& filename,
    Json& outDoc,
    std::string* errOut)
{
    if (backupsDir.empty())
    {
        if (errOut)
            *errOut = "Kein Backup-Verzeichnis konfiguriert";
        return false;
    }
    if (!isValidBackupFilename(filename))
    {
        if (errOut)
            *errOut = "Ungueltiger Backup-Dateiname";
        return false;
    }

    const fs::path p = backupsDir / filename;
    std::error_code ec;
    if (!fs::exists(p, ec))
    {
        if (errOut)
            *errOut = "Backup-Datei nicht gefunden: " + filename;
        return false;
    }

    return readJsonFile(p, outDoc, errOut);
}

bool BackupManager::deleteBackupFromDirectory(
    const fs::path& backupsDir,
    const std::string& filename,
    std::string* errOut)
{
    if (backupsDir.empty())
    {
        if (errOut)
            *errOut = "Kein Backup-Verzeichnis konfiguriert";
        return false;
    }
    if (!isValidBackupFilename(filename))
    {
        if (errOut)
            *errOut = "Ungueltiger Backup-Dateiname";
        return false;
    }

    const fs::path p = backupsDir / filename;
    std::error_code ec;
    if (!fs::exists(p, ec))
    {
        if (errOut)
            *errOut = "Backup-Datei nicht gefunden: " + filename;
        return false;
    }

    if (!fs::remove(p, ec) || ec)
    {
        if (errOut)
            *errOut = "Backup-Datei konnte nicht geloescht werden: " + ec.message();
        return false;
    }
    return true;
}

void BackupManager::pruneByPrefix(const fs::path& backupsDir, const std::string& prefix, size_t maxKeep)
{
    if (backupsDir.empty() || prefix.empty())
        return;

    const auto all = listBackups(backupsDir);
    std::vector<BackupInfo> matching;
    for (const auto& item : all)
    {
        if (item.filename.rfind(prefix, 0) == 0)
            matching.push_back(item);
    }

    if (matching.size() <= maxKeep)
        return;

    std::error_code ec;
    for (size_t i = maxKeep; i < matching.size(); ++i)
        fs::remove(backupsDir / matching[i].filename, ec);
}

bool BackupManager::createAutoBackupIfChanged(
    const BackupPaths& paths,
    size_t maxAutoBackups,
    std::string* createdFilenameOut,
    std::string* errOut)
{
    if (createdFilenameOut)
        createdFilenameOut->clear();

    if (paths.backupsDir.empty())
    {
        if (errOut)
            *errOut = "Kein Backup-Verzeichnis konfiguriert";
        return false;
    }

    BackupCreateOptions opts;
    opts.scope = "full";
    opts.kind = "auto";
    opts.label = "Auto-Backup";

    Json newDoc;
    if (!buildBackupJsonFromFiles(paths, opts, newDoc, errOut))
        return false;

    const std::string newHash = newDoc.getString("contentHash");
    const std::string autoPrefix = prefixForKind("auto");
    const auto existing = listBackups(paths.backupsDir);
    for (const auto& item : existing)
    {
        if (item.filename.rfind(autoPrefix, 0) == 0)
        {
            if (!newHash.empty() && item.contentHash == newHash)
                return true; // Unchanged compared to latest auto-backup
            break;
        }
    }

    BackupInfo info;
    if (!saveBackupToDirectory(paths.backupsDir, newDoc, autoPrefix, &info, errOut))
        return false;

    if (maxAutoBackups > 0)
        pruneByPrefix(paths.backupsDir, autoPrefix, maxAutoBackups);

    if (createdFilenameOut)
        *createdFilenameOut = info.filename;
    return true;
}

bool BackupManager::normalizeBackupDocument(
    const Json& inputDoc,
    Json& normalizedOut,
    std::string* errOut)
{
    if (!inputDoc.isObject())
    {
        if (errOut)
            *errOut = "Backup-Daten sind kein JSON-Objekt";
        return false;
    }

    const std::string fmt = inputDoc.getString("format");
    if (fmt == kBackupFormat)
    {
        const int ver = inputDoc.getInt("formatVersion", 0);
        if (ver != kBackupFormatVersion)
        {
            if (errOut)
                *errOut = "Nicht unterstuetzte Backup-Formatversion: " + std::to_string(ver);
            return false;
        }
        const auto& files = inputDoc.at("files");
        if (!files.isObject())
        {
            if (errOut)
                *errOut = "Backup-Datei enthaelt kein 'files'-Objekt";
            return false;
        }
        const bool hasAny =
            (files.contains("scenes") && files.at("scenes").isObject()) ||
            (files.contains("patch") && files.at("patch").isObject()) ||
            (files.contains("appConfig") && files.at("appConfig").isObject());
        if (!hasAny)
        {
            if (errOut)
                *errOut = "Backup-Datei enthaelt keine wiederherstellbaren Konfigurationsdaten";
            return false;
        }
        normalizedOut = inputDoc;
        return true;
    }

    // Fallback: raw scenes.json / scenes.bak.json file
    if (inputDoc.contains("scenes") && inputDoc.at("scenes").isArray())
    {
        BackupCreateOptions opts;
        opts.scope = "scenes_only";
        opts.kind = "manual";
        opts.label = "Importierte scenes.json";
        return buildBackupJson(&inputDoc, nullptr, nullptr, opts, normalizedOut, errOut);
    }

    if (errOut)
        *errOut = "Unbekanntes Backup-Format (erwartet StageLight-Backup oder scenes.json)";
    return false;
}

bool BackupManager::validateRestorePayload(
    const Json& backupDoc,
    const BackupRestoreOptions& opts,
    engine::SceneEngine* validatedScenesOut,
    dmx::PatchModel* validatedPatchOut,
    dmx::AppConfig* validatedConfigOut,
    Json* scenesFileDocOut,
    Json* patchFileDocOut,
    Json* appConfigFileDocOut,
    std::string* errOut)
{
    Json normalized;
    if (!normalizeBackupDocument(backupDoc, normalized, errOut))
        return false;

    const auto& files = normalized.at("files");
    const bool hasScenes = files.contains("scenes") && files.at("scenes").isObject();
    const bool hasPatch = files.contains("patch") && files.at("patch").isObject();
    const bool hasAppConfig = files.contains("appConfig") && files.at("appConfig").isObject();

    const bool wantScenes = opts.restoreScenes && hasScenes;
    const bool wantPatch = opts.restorePatch && hasPatch;
    const bool wantAppConfig = opts.restoreAppConfig && hasAppConfig;

    if (!wantScenes && !wantPatch && !wantAppConfig)
    {
        if (errOut)
            *errOut = "Keine ausgewaehlten Bestandteile im Backup vorhanden";
        return false;
    }

    if (wantScenes)
    {
        engine::SceneEngine probeScenes;
        std::string sErr;
        if (!probeScenes.loadFromJson(files.at("scenes"), &sErr))
        {
            if (errOut)
                *errOut = "Ungueltige Szenen-Daten im Backup: " + sErr;
            return false;
        }
        if (validatedScenesOut)
            *validatedScenesOut = std::move(probeScenes);
        if (scenesFileDocOut)
            *scenesFileDocOut = files.at("scenes");
    }

    if (wantPatch)
    {
        dmx::PatchModel probePatch;
        std::string pErr;
        if (!probePatch.loadFromJson(files.at("patch"), &pErr))
        {
            if (errOut)
                *errOut = "Ungueltige Patch-Daten im Backup: " + pErr;
            return false;
        }
        if (validatedPatchOut)
            *validatedPatchOut = std::move(probePatch);
        if (patchFileDocOut)
            *patchFileDocOut = files.at("patch");
    }

    if (wantAppConfig)
    {
        dmx::AppConfig probeCfg;
        std::string cErr;
        if (!dmx::AppConfig::loadFromJson(files.at("appConfig"), probeCfg, &cErr))
        {
            if (errOut)
                *errOut = "Ungueltige App-Konfiguration im Backup: " + cErr;
            return false;
        }
        if (validatedConfigOut)
            *validatedConfigOut = std::move(probeCfg);
        if (appConfigFileDocOut)
            *appConfigFileDocOut = files.at("appConfig");
    }

    return true;
}

bool BackupManager::restoreBackupToDisk(
    const BackupPaths& paths,
    const Json& backupDoc,
    const BackupRestoreOptions& opts,
    BackupRestoreResult* resultOut,
    std::string* errOut)
{
    engine::SceneEngine validatedScenes;
    dmx::PatchModel validatedPatch;
    dmx::AppConfig validatedConfig;
    Json scenesDoc;
    Json patchDoc;
    Json appConfigDoc;

    if (!validateRestorePayload(
            backupDoc,
            opts,
            &validatedScenes,
            &validatedPatch,
            &validatedConfig,
            &scenesDoc,
            &patchDoc,
            &appConfigDoc,
            errOut))
    {
        return false;
    }

    const bool doScenes = scenesDoc.isObject() && !paths.scenesPath.empty();
    const bool doPatch = patchDoc.isObject() && !paths.patchPath.empty();
    const bool doAppConfig = appConfigDoc.isObject() && !paths.appConfigPath.empty();

    if (!doScenes && !doPatch && !doAppConfig)
    {
        if (errOut)
            *errOut = "Keine gueltigen Zielpfade fuer Wiederherstellung konfiguriert";
        return false;
    }

    BackupRestoreResult res;
    if (opts.createSafetyBackup && !paths.backupsDir.empty())
    {
        BackupCreateOptions safetyOpts;
        safetyOpts.scope = "full";
        safetyOpts.kind = "pre_restore";
        safetyOpts.label = "Vor Wiederherstellung";

        Json safetyDoc;
        if (buildBackupJsonFromFiles(paths, safetyOpts, safetyDoc, nullptr))
        {
            BackupInfo safetyInfo;
            const std::string prePrefix = prefixForKind("pre_restore");
            if (saveBackupToDirectory(paths.backupsDir, safetyDoc, prePrefix, &safetyInfo, nullptr))
            {
                res.safetyBackupFilename = safetyInfo.filename;
                pruneByPrefix(paths.backupsDir, prePrefix, 20);
            }
        }
    }

    if (doScenes)
    {
        if (!writeJsonFileAtomic(paths.scenesPath, scenesDoc, errOut))
            return false;
        res.restoredScenes = true;
        res.sceneCount = static_cast<int>(validatedScenes.scenes().size());
        res.folderCount = static_cast<int>(validatedScenes.folders().size());
    }
    if (doPatch)
    {
        if (!writeJsonFileAtomic(paths.patchPath, patchDoc, errOut))
            return false;
        res.restoredPatch = true;
        res.fixtureCount = static_cast<int>(validatedPatch.fixtures().size());
    }
    if (doAppConfig)
    {
        if (!writeJsonFileAtomic(paths.appConfigPath, appConfigDoc, errOut))
            return false;
        res.restoredAppConfig = true;
    }

    if (resultOut)
        *resultOut = res;
    return true;
}

Json BackupManager::backupInfoToJson(const BackupInfo& info)
{
    Json obj = Json::object();
    obj["filename"] = info.filename;
    obj["kind"] = info.kind;
    obj["createdAt"] = info.createdAt;
    obj["label"] = info.label;
    obj["scope"] = info.scope;
    obj["contentHash"] = info.contentHash;
    obj["sizeBytes"] = static_cast<int64_t>(info.sizeBytes);
    obj["sceneCount"] = info.sceneCount;
    obj["folderCount"] = info.folderCount;
    obj["fixtureCount"] = info.fixtureCount;
    obj["includesScenes"] = info.includesScenes;
    obj["includesPatch"] = info.includesPatch;
    obj["includesAppConfig"] = info.includesAppConfig;
    obj["valid"] = info.valid;
    return obj;
}

} // namespace stagelight::util
