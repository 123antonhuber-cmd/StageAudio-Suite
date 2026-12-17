#include "SyncConfig.h"
#include <algorithm>

namespace stagesync
{

namespace
{

juce::File getDefaultConfigFile()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("StageSync")
        .getChildFile("config.json");
}

juce::String targetKindToKey(TargetKind k)
{
    switch (k)
    {
        case TargetKind::BackupPc:    return "backup_pc";
        case TargetKind::UsbSsd:      return "usb_ssd";
        case TargetKind::CloudFolder: return "cloud_folder";
    }
    return "backup_pc";
}

TargetKind keyToTargetKind(const juce::String& s, TargetKind fallback)
{
    if (s == "backup_pc")    return TargetKind::BackupPc;
    if (s == "usb_ssd")      return TargetKind::UsbSsd;
    if (s == "cloud_folder") return TargetKind::CloudFolder;
    return fallback;
}

} // namespace

SyncConfig::SyncConfig()
    : configFile(getDefaultConfigFile())
{
}

SyncConfig::SyncConfig(const juce::File& customConfigFile)
    : configFile(customConfigFile)
{
}

TargetConfig& SyncConfig::getTarget(TargetKind kind) noexcept
{
    const auto idx = static_cast<size_t>(kind);
    return targets[idx < targets.size() ? idx : 0];
}

const TargetConfig& SyncConfig::getTarget(TargetKind kind) const noexcept
{
    const auto idx = static_cast<size_t>(kind);
    return targets[idx < targets.size() ? idx : 0];
}

bool SyncConfig::writeTextAtomicallyWithBackup(const juce::File& targetFile, const juce::String& content)
{
    const auto parent = targetFile.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory())
        return false;

    const juce::File bakFile = targetFile.getSiblingFile(targetFile.getFileNameWithoutExtension() + ".bak.json");
    if (targetFile.existsAsFile())
        targetFile.copyFileTo(bakFile);

    const juce::File tmpFile = targetFile.getSiblingFile(targetFile.getFileName() + ".tmp");
    if (!tmpFile.replaceWithText(content))
        return false;

    if (!tmpFile.moveFileTo(targetFile))
    {
        tmpFile.deleteFile();
        return targetFile.replaceWithText(content);
    }
    return true;
}

juce::String SyncConfig::readTextWithBackupFallback(const juce::File& targetFile)
{
    if (targetFile.existsAsFile())
    {
        const auto txt = targetFile.loadFileAsString();
        if (txt.trim().isNotEmpty() && !juce::JSON::parse(txt).isVoid())
            return txt;
    }

    const juce::File bakFile = targetFile.getSiblingFile(targetFile.getFileNameWithoutExtension() + ".bak.json");
    if (bakFile.existsAsFile())
        return bakFile.loadFileAsString();

    return {};
}

void SyncConfig::ensureBuiltInDefaultsPresent()
{
    const auto defaults = createDefaultSourceGroups();
    for (const auto& def : defaults)
    {
        auto it = std::find_if(sourceGroups.begin(), sourceGroups.end(),
                               [&](const SourceGroup& g) { return g.id == def.id; });
        if (it == sourceGroups.end())
        {
            sourceGroups.push_back(def);
        }
        else
        {
            it->isBuiltIn = true;
            it->forbidOnBackupPc = def.forbidOnBackupPc;
            if (it->archiveSlug.isEmpty())
                it->archiveSlug = def.archiveSlug;
        }
    }

    const auto defaultTargets = createDefaultTargets();
    for (size_t i = 0; i < targets.size(); ++i)
    {
        targets[i].kind = defaultTargets[i].kind;
        if (targets[i].displayName.isEmpty())
            targets[i].displayName = defaultTargets[i].displayName;
        for (const auto& [gid, defEnabled] : defaultTargets[i].enabledGroups)
        {
            if (targets[i].enabledGroups.find(gid) == targets[i].enabledGroups.end())
                targets[i].enabledGroups[gid] = defEnabled;
        }
        if (targets[i].kind == TargetKind::BackupPc)
            targets[i].enabledGroups["host_appconfig"] = false;
    }
}

bool SyncConfig::load()
{
    sourceGroups = createDefaultSourceGroups();
    targets = createDefaultTargets();

    const juce::String jsonText = readTextWithBackupFallback(configFile);
    if (jsonText.isEmpty())
        return false;

    const auto parsed = juce::JSON::parse(jsonText);
    const auto* root = parsed.getDynamicObject();
    if (root == nullptr)
        return false;

    if (const auto* grpArr = root->getProperty("sourceGroups").getArray())
    {
        std::vector<SourceGroup> loadedGroups;
        for (const auto& item : *grpArr)
        {
            if (const auto* gObj = item.getDynamicObject())
            {
                SourceGroup g;
                g.id = gObj->getProperty("id").toString().trim();
                g.displayName = gObj->getProperty("displayName").toString();
                g.sourcePath = gObj->getProperty("sourcePath").toString();
                g.archiveSlug = gObj->getProperty("archiveSlug").toString();
                g.isBuiltIn = static_cast<bool>(gObj->getProperty("isBuiltIn"));
                g.forbidOnBackupPc = static_cast<bool>(gObj->getProperty("forbidOnBackupPc"));
                if (g.id.isNotEmpty())
                    loadedGroups.push_back(std::move(g));
            }
        }
        if (!loadedGroups.empty())
            sourceGroups = std::move(loadedGroups);
    }

    if (const auto* tgtArr = root->getProperty("targets").getArray())
    {
        for (const auto& item : *tgtArr)
        {
            if (const auto* tObj = item.getDynamicObject())
            {
                const TargetKind k = keyToTargetKind(tObj->getProperty("kind").toString(), TargetKind::BackupPc);
                auto& dst = getTarget(k);

                if (tObj->hasProperty("displayName"))
                    dst.displayName = tObj->getProperty("displayName").toString();
                dst.primaryPath = tObj->getProperty("primaryPath").toString();
                dst.secondaryStageLightPath = tObj->getProperty("secondaryStageLightPath").toString();
                dst.usbVolumeGuid = tObj->getProperty("usbVolumeGuid").toString();
                if (tObj->hasProperty("usbRelativeFolder"))
                    dst.usbRelativeFolder = tObj->getProperty("usbRelativeFolder").toString();
                if (tObj->hasProperty("maxVersionsToKeep"))
                    dst.maxVersionsToKeep = juce::jlimit(1, 200, static_cast<int>(tObj->getProperty("maxVersionsToKeep")));
                if (tObj->hasProperty("warnAfterDays"))
                    dst.warnAfterDays = juce::jlimit(0, 365, static_cast<int>(tObj->getProperty("warnAfterDays")));
                dst.lastSyncIso = tObj->getProperty("lastSyncIso").toString();
                dst.lastSyncNote = tObj->getProperty("lastSyncNote").toString();
                dst.lastTotalBytes = static_cast<int64_t>(static_cast<juce::int64>(tObj->getProperty("lastTotalBytes")));
                dst.lastTotalFiles = static_cast<int>(tObj->getProperty("lastTotalFiles"));

                if (const auto* customObj = tObj->getProperty("customBackupPcGroupPaths").getDynamicObject())
                {
                    dst.customBackupPcGroupPaths.clear();
                    for (const auto& prop : customObj->getProperties())
                        dst.customBackupPcGroupPaths[prop.name.toString()] = prop.value.toString();
                }

                if (const auto* enObj = tObj->getProperty("enabledGroups").getDynamicObject())
                {
                    for (const auto& prop : enObj->getProperties())
                        dst.enabledGroups[prop.name.toString()] = static_cast<bool>(prop.value);
                }
            }
        }
    }

    ensureBuiltInDefaultsPresent();
    return true;
}

bool SyncConfig::save() const
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 1);

    juce::Array<juce::var> grpArr;
    for (const auto& g : sourceGroups)
    {
        juce::DynamicObject::Ptr gObj = new juce::DynamicObject();
        gObj->setProperty("id", g.id);
        gObj->setProperty("displayName", g.displayName);
        gObj->setProperty("sourcePath", g.sourcePath);
        gObj->setProperty("archiveSlug", g.archiveSlug);
        gObj->setProperty("isBuiltIn", g.isBuiltIn);
        gObj->setProperty("forbidOnBackupPc", g.forbidOnBackupPc);
        grpArr.add(juce::var(gObj.get()));
    }
    root->setProperty("sourceGroups", grpArr);

    juce::Array<juce::var> tgtArr;
    for (const auto& t : targets)
    {
        juce::DynamicObject::Ptr tObj = new juce::DynamicObject();
        tObj->setProperty("kind", targetKindToKey(t.kind));
        tObj->setProperty("displayName", t.displayName);
        tObj->setProperty("primaryPath", t.primaryPath);
        tObj->setProperty("secondaryStageLightPath", t.secondaryStageLightPath);
        tObj->setProperty("usbVolumeGuid", t.usbVolumeGuid);
        tObj->setProperty("usbRelativeFolder", t.usbRelativeFolder);
        tObj->setProperty("maxVersionsToKeep", t.maxVersionsToKeep);
        tObj->setProperty("warnAfterDays", t.warnAfterDays);
        tObj->setProperty("lastSyncIso", t.lastSyncIso);
        tObj->setProperty("lastSyncNote", t.lastSyncNote);
        tObj->setProperty("lastTotalBytes", static_cast<juce::int64>(t.lastTotalBytes));
        tObj->setProperty("lastTotalFiles", t.lastTotalFiles);

        juce::DynamicObject::Ptr customObj = new juce::DynamicObject();
        for (const auto& [k, v] : t.customBackupPcGroupPaths)
            customObj->setProperty(k, v);
        tObj->setProperty("customBackupPcGroupPaths", juce::var(customObj.get()));

        juce::DynamicObject::Ptr enObj = new juce::DynamicObject();
        for (const auto& [k, v] : t.enabledGroups)
            enObj->setProperty(k, v);
        tObj->setProperty("enabledGroups", juce::var(enObj.get()));

        tgtArr.add(juce::var(tObj.get()));
    }
    root->setProperty("targets", tgtArr);

    const juce::String jsonText = juce::JSON::toString(juce::var(root.get()), false);
    return writeTextAtomicallyWithBackup(configFile, jsonText);
}

} // namespace stagesync
