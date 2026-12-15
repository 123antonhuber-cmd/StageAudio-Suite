#include "RecConfig.h"
#include <algorithm>

namespace stagerec
{

namespace
{

juce::File getBackupSiblingFile(const juce::File& targetFile)
{
    return targetFile.getSiblingFile(targetFile.getFileNameWithoutExtension() + ".bak.json");
}

juce::var serializeTrack(const RecTrackDef& t)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("id", t.id);
    obj->setProperty("name", t.name);
    obj->setProperty("isStereo", t.isStereo);
    obj->setProperty("recInputChannel", t.recInputChannel);
    obj->setProperty("vscOutputChannel", t.vscOutputChannel);
    obj->setProperty("wingChannelNumber", t.wingChannelNumber);
    obj->setProperty("armed", t.armed);
    obj->setProperty("vscMuted", t.vscMuted);
    obj->setProperty("vscSolo", t.vscSolo);
    obj->setProperty("vscGainDb", static_cast<double>(t.vscGainDb));
    return juce::var(obj.get());
}

RecTrackDef parseTrack(const juce::DynamicObject& obj, int fallbackIndex)
{
    RecTrackDef t;
    t.id = obj.getProperty("id").toString().trim();
    if (t.id.isEmpty())
        t.id = "track_" + juce::String(fallbackIndex + 1);
    t.name = obj.getProperty("name").toString().trim();
    if (t.name.isEmpty())
        t.name = "Spur " + juce::String(fallbackIndex + 1);
    t.isStereo = static_cast<bool>(obj.getProperty("isStereo"));
    t.recInputChannel = juce::jlimit(0, kMaxUsbChannels - 1, static_cast<int>(obj.getProperty("recInputChannel")));
    if (t.isStereo && t.recInputChannel >= kMaxUsbChannels - 1)
        t.recInputChannel = kMaxUsbChannels - 2;
    t.vscOutputChannel = obj.hasProperty("vscOutputChannel")
        ? juce::jlimit(-1, kMaxUsbChannels - 1, static_cast<int>(obj.getProperty("vscOutputChannel")))
        : -1;
    if (t.isStereo && t.vscOutputChannel >= kMaxUsbChannels - 1)
        t.vscOutputChannel = kMaxUsbChannels - 2;
    t.wingChannelNumber = juce::jlimit(0, kMaxWingChannels, static_cast<int>(obj.getProperty("wingChannelNumber")));
    t.armed = obj.hasProperty("armed") ? static_cast<bool>(obj.getProperty("armed")) : true;
    t.vscMuted = static_cast<bool>(obj.getProperty("vscMuted"));
    t.vscSolo  = static_cast<bool>(obj.getProperty("vscSolo"));
    t.vscGainDb = obj.hasProperty("vscGainDb")
        ? juce::jlimit(-60.0f, 12.0f, static_cast<float>(static_cast<double>(obj.getProperty("vscGainDb"))))
        : 0.0f;
    return t;
}

juce::var serializeProfile(const RecProfile& p)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("id", p.id);
    obj->setProperty("name", p.name);
    obj->setProperty("locked", p.locked);
    obj->setProperty("audioSourceMode", static_cast<int>(p.audioSourceMode));
    obj->setProperty("directAudioDeviceStateXml", p.directAudioDeviceStateXml);
    obj->setProperty("outputFormat", static_cast<int>(p.outputFormat));
    obj->setProperty("stereoPairMode", static_cast<int>(p.stereoPairMode));
    obj->setProperty("recordingRootDir", p.recordingRootDir);
    obj->setProperty("recTriggerMode", static_cast<int>(p.recTriggerMode));
    obj->setProperty("preRollSeconds", p.preRollSeconds);
    obj->setProperty("postRollSeconds", p.postRollSeconds);
    obj->setProperty("wingOscEnabled", p.wingOscEnabled);
    obj->setProperty("wingHost", p.wingHost);
    obj->setProperty("wingPort", p.wingPort);
    obj->setProperty("vscSafetyTimeoutMinutes", p.vscSafetyTimeoutMinutes);

    juce::Array<juce::var> tracksArr;
    for (const auto& t : p.tracks)
        tracksArr.add(serializeTrack(t));
    obj->setProperty("tracks", tracksArr);
    return juce::var(obj.get());
}

RecProfile parseProfile(const juce::DynamicObject& obj)
{
    RecProfile p;
    p.id = obj.getProperty("id").toString().trim();
    if (p.id.isEmpty())
        p.id = juce::Uuid().toString();
    p.name = obj.getProperty("name").toString().trim();
    if (p.name.isEmpty())
        p.name = "Unbenanntes Profil";
    p.locked = static_cast<bool>(obj.getProperty("locked"));
    p.audioSourceMode = static_cast<AudioSourceMode>(juce::jlimit(0, 1, static_cast<int>(obj.getProperty("audioSourceMode"))));
    p.directAudioDeviceStateXml = obj.getProperty("directAudioDeviceStateXml").toString();
    p.outputFormat = static_cast<RecOutputFormat>(juce::jlimit(0, 3, static_cast<int>(obj.getProperty("outputFormat"))));
    p.stereoPairMode = static_cast<StereoPairMode>(juce::jlimit(0, 1, static_cast<int>(obj.getProperty("stereoPairMode"))));
    if (obj.hasProperty("recordingRootDir"))
    {
        const auto d = obj.getProperty("recordingRootDir").toString().trim();
        if (d.isNotEmpty())
            p.recordingRootDir = d;
    }
    if (obj.hasProperty("recTriggerMode"))
        p.recTriggerMode = static_cast<RecTriggerMode>(juce::jlimit(0, 2, static_cast<int>(obj.getProperty("recTriggerMode"))));
    if (obj.hasProperty("preRollSeconds"))
        p.preRollSeconds = juce::jlimit(0, 10, static_cast<int>(obj.getProperty("preRollSeconds")));
    if (obj.hasProperty("postRollSeconds"))
        p.postRollSeconds = juce::jlimit(0, 15, static_cast<int>(obj.getProperty("postRollSeconds")));
    if (obj.hasProperty("wingOscEnabled"))
        p.wingOscEnabled = static_cast<bool>(obj.getProperty("wingOscEnabled"));
    if (obj.hasProperty("wingHost"))
    {
        const auto h = obj.getProperty("wingHost").toString().trim();
        if (h.isNotEmpty())
            p.wingHost = h;
    }
    if (obj.hasProperty("wingPort"))
        p.wingPort = juce::jlimit(1024, 65535, static_cast<int>(obj.getProperty("wingPort")));
    if (obj.hasProperty("vscSafetyTimeoutMinutes"))
        p.vscSafetyTimeoutMinutes = juce::jlimit(0, 60, static_cast<int>(obj.getProperty("vscSafetyTimeoutMinutes")));

    if (const auto* arr = obj.getProperty("tracks").getArray())
    {
        int idx = 0;
        for (const auto& item : *arr)
        {
            if (const auto* tObj = item.getDynamicObject())
                p.tracks.push_back(parseTrack(*tObj, idx++));
        }
    }
    return p;
}

} // namespace

const RecProfile* RecConfigData::findProfileById(const juce::String& id) const
{
    for (const auto& p : profiles)
        if (p.id == id)
            return &p;
    return nullptr;
}

RecProfile* RecConfigData::findProfileById(const juce::String& id)
{
    for (auto& p : profiles)
        if (p.id == id)
            return &p;
    return nullptr;
}

const RecProfile& RecConfigData::getActiveProfileOrDefault() const
{
    if (const auto* found = findProfileById(activeProfileId))
        return *found;
    if (!profiles.empty())
        return profiles.front();
    static const RecProfile fallback = createSoundCelebrationWingDefaultProfile();
    return fallback;
}

RecConfig::RecConfig()
{
    configFile = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                     .getChildFile("StageRec")
                     .getChildFile("config.json");
}

RecConfig::RecConfig(const juce::File& customConfigFile)
    : configFile(customConfigFile)
{
}

bool RecConfig::writeTextAtomicallyWithBackup(const juce::File& targetFile, const juce::String& content)
{
    const auto parent = targetFile.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory())
        return false;

    const auto tmpFile = targetFile.getSiblingFile(targetFile.getFileName() + ".tmp");
    if (!tmpFile.replaceWithText(content, false, false, "\n"))
        return false;

    if (targetFile.existsAsFile())
    {
        const auto bakFile = getBackupSiblingFile(targetFile);
        targetFile.copyFileTo(bakFile);
    }

    if (!tmpFile.moveFileTo(targetFile))
    {
        tmpFile.deleteFile();
        return false;
    }
    return true;
}

juce::String RecConfig::readTextWithBackupFallback(const juce::File& targetFile)
{
    if (targetFile.existsAsFile())
    {
        const auto txt = targetFile.loadFileAsString();
        if (txt.isNotEmpty() && !juce::JSON::parse(txt).isVoid())
            return txt;
    }
    const auto bak = getBackupSiblingFile(targetFile);
    if (bak.existsAsFile())
    {
        const auto bakTxt = bak.loadFileAsString();
        if (bakTxt.isNotEmpty() && !juce::JSON::parse(bakTxt).isVoid())
            return bakTxt;
    }
    return {};
}

bool RecConfig::load()
{
    const auto text = readTextWithBackupFallback(configFile);
    if (text.isEmpty())
        return false;

    const auto parsed = juce::JSON::parse(text);
    const auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return false;

    std::vector<RecProfile> loadedProfiles;
    if (const auto* arr = obj->getProperty("profiles").getArray())
    {
        for (const auto& item : *arr)
        {
            if (const auto* pObj = item.getDynamicObject())
                loadedProfiles.push_back(parseProfile(*pObj));
        }
    }

    if (!loadedProfiles.empty())
        data.profiles = std::move(loadedProfiles);

    if (obj->hasProperty("activeProfileId"))
        data.activeProfileId = obj->getProperty("activeProfileId").toString().trim();
    if (data.findProfileById(data.activeProfileId) == nullptr && !data.profiles.empty())
        data.activeProfileId = data.profiles.front().id;

    if (obj->hasProperty("lastVscSessionFolder"))
        data.lastVscSessionFolder = obj->getProperty("lastVscSessionFolder").toString();

    return true;
}

bool RecConfig::save() const
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 1);
    root->setProperty("type", "stagerec_config");
    root->setProperty("activeProfileId", data.activeProfileId);
    root->setProperty("lastVscSessionFolder", data.lastVscSessionFolder);

    juce::Array<juce::var> profArr;
    for (const auto& p : data.profiles)
        profArr.add(serializeProfile(p));
    root->setProperty("profiles", profArr);

    return writeTextAtomicallyWithBackup(configFile, juce::JSON::toString(juce::var(root.get())));
}

} // namespace stagerec
