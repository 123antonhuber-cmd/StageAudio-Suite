#include "AppConfig.h"
#include "Engine/StageEngine.h"

namespace stage
{

namespace
{

juce::var serializeTrigger(const MidiTriggerBinding& b)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("type",       static_cast<int>(b.type));
    obj->setProperty("channel",    b.channel);
    obj->setProperty("number",     b.number);
    obj->setProperty("exactValue", b.exactValue);
    obj->setProperty("bankValue",  b.bankValue);
    return juce::var(obj.get());
}

MidiTriggerBinding parseTrigger(const juce::var& v)
{
    MidiTriggerBinding b;
    if (const auto* obj = v.getDynamicObject())
    {
        b.type       = static_cast<MidiTriggerType>(static_cast<int>(obj->getProperty("type")));
        b.channel    = static_cast<int>(obj->getProperty("channel"));
        b.number     = static_cast<int>(obj->getProperty("number"));
        b.exactValue = obj->hasProperty("exactValue") ? static_cast<int>(obj->getProperty("exactValue")) : -1;
        b.bankValue  = obj->hasProperty("bankValue")  ? static_cast<int>(obj->getProperty("bankValue"))  : -1;
    }
    return b;
}

juce::File getBackupSiblingFile(const juce::File& targetFile)
{
    return targetFile.getSiblingFile(targetFile.getFileNameWithoutExtension() + ".bak.json");
}

juce::var serializeHardwareProfile(const HardwareProfile& p)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("id", p.id);
    obj->setProperty("name", p.name);
    obj->setProperty("locked", p.locked);
    obj->setProperty("audioDeviceType", p.audioDeviceType);
    obj->setProperty("audioDeviceName", p.audioDeviceName);
    obj->setProperty("audioDeviceStateXml", p.audioDeviceStateXml);

    juce::Array<juce::var> outArr;
    juce::Array<juce::var> gainArr;
    juce::Array<juce::var> muteArr;
    for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
    {
        outArr.add(p.audioOutputChannels[i]);
        gainArr.add(p.audioGainDb[i]);
        muteArr.add(p.audioMuted[i]);
    }
    obj->setProperty("audioOutputChannels", outArr);
    obj->setProperty("audioGainDb", gainArr);
    obj->setProperty("audioMuted", muteArr);

    juce::Array<juce::var> portArr;
    juce::Array<juce::var> chArr;
    for (size_t m = 0; m < kMaxMidiTrackSlots; ++m)
    {
        portArr.add(p.midiOutputPortIds[m]);
        chArr.add(p.midiChannelOverrides[m]);
    }
    obj->setProperty("midiOutputPortIds", portArr);
    obj->setProperty("midiChannelOverrides", chArr);

    obj->setProperty("midiRemoteInputPortId", p.midiRemoteInputPortId);
    obj->setProperty("midiRemoteSongSelectInputPortId", p.midiRemoteSongSelectInputPortId);
    obj->setProperty("lifeSignEnabled", p.lifeSignEnabled);
    obj->setProperty("lifeSignOutputChannel", p.lifeSignOutputChannel);
    obj->setProperty("lifeSignLevelDb", static_cast<double>(p.lifeSignLevelDb));
    obj->setProperty("wingOscEnabled", p.wingOscEnabled);
    obj->setProperty("wingHost", p.wingHost);
    obj->setProperty("wingPort", p.wingPort);
    obj->setProperty("wingDelayFxSlot", p.wingDelayFxSlot);
    obj->setProperty("wingDelayParam", p.wingDelayParam);
    obj->setProperty("wingBusBoostDb", static_cast<double>(p.wingBusBoostDb));
    obj->setProperty("wingMicBoostAutoEnabled", p.wingMicBoostAutoEnabled);
    obj->setProperty("wingMicBoostDb", static_cast<double>(p.wingMicBoostDb));
    juce::Array<juce::var> micChArr;
    for (int ch : p.wingMicBoostChannels)
        micChArr.add(ch);
    obj->setProperty("wingMicBoostChannels", micChArr);

    return juce::var(obj.get());
}

HardwareProfile parseHardwareProfile(const juce::DynamicObject& obj)
{
    HardwareProfile p;
    p.id   = obj.getProperty("id").toString().trim();
    if (p.id.isEmpty())
        p.id = juce::Uuid().toString();
    p.name = obj.getProperty("name").toString().trim();
    p.locked = static_cast<bool>(obj.getProperty("locked"));
    p.audioDeviceType     = obj.getProperty("audioDeviceType").toString().trim();
    p.audioDeviceName     = obj.getProperty("audioDeviceName").toString().trim();
    p.audioDeviceStateXml = obj.getProperty("audioDeviceStateXml").toString();

    if (p.audioDeviceName.isEmpty() && p.audioDeviceStateXml.isNotEmpty())
        AppConfigData::extractAudioDeviceIdentity(p.audioDeviceStateXml, p.audioDeviceType, p.audioDeviceName);

    if (const auto* outArr = obj.getProperty("audioOutputChannels").getArray())
        for (size_t i = 0; i < kMaxAudioTrackSlots && i < static_cast<size_t>(outArr->size()); ++i)
            p.audioOutputChannels[i] = static_cast<int>((*outArr)[static_cast<int>(i)]);

    if (const auto* gainArr = obj.getProperty("audioGainDb").getArray())
        for (size_t i = 0; i < kMaxAudioTrackSlots && i < static_cast<size_t>(gainArr->size()); ++i)
            p.audioGainDb[i] = static_cast<float>((*gainArr)[static_cast<int>(i)]);

    if (const auto* muteArr = obj.getProperty("audioMuted").getArray())
        for (size_t i = 0; i < kMaxAudioTrackSlots && i < static_cast<size_t>(muteArr->size()); ++i)
            p.audioMuted[i] = static_cast<bool>((*muteArr)[static_cast<int>(i)]);

    if (const auto* portArr = obj.getProperty("midiOutputPortIds").getArray())
        for (size_t m = 0; m < kMaxMidiTrackSlots && m < static_cast<size_t>(portArr->size()); ++m)
            p.midiOutputPortIds[m] = (*portArr)[static_cast<int>(m)].toString();

    if (const auto* chArr = obj.getProperty("midiChannelOverrides").getArray())
        for (size_t m = 0; m < kMaxMidiTrackSlots && m < static_cast<size_t>(chArr->size()); ++m)
            p.midiChannelOverrides[m] = juce::jlimit(0, 16, static_cast<int>((*chArr)[static_cast<int>(m)]));

    if (obj.hasProperty("midiRemoteInputPortId"))
        p.midiRemoteInputPortId = obj.getProperty("midiRemoteInputPortId").toString();
    if (obj.hasProperty("midiRemoteSongSelectInputPortId"))
        p.midiRemoteSongSelectInputPortId = obj.getProperty("midiRemoteSongSelectInputPortId").toString();

    if (obj.hasProperty("lifeSignEnabled"))
        p.lifeSignEnabled = static_cast<bool>(obj.getProperty("lifeSignEnabled"));
    if (obj.hasProperty("lifeSignOutputChannel"))
        p.lifeSignOutputChannel = juce::jlimit(-1, kMaxPhysicalOutputs - 1, static_cast<int>(obj.getProperty("lifeSignOutputChannel")));
    if (obj.hasProperty("lifeSignLevelDb"))
        p.lifeSignLevelDb = juce::jlimit(-36.0f, -3.0f, static_cast<float>(static_cast<double>(obj.getProperty("lifeSignLevelDb"))));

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
    if (obj.hasProperty("wingDelayFxSlot"))
        p.wingDelayFxSlot = juce::jlimit(1, 16, static_cast<int>(obj.getProperty("wingDelayFxSlot")));
    if (obj.hasProperty("wingDelayParam"))
    {
        const auto dp = obj.getProperty("wingDelayParam").toString().trim();
        if (dp.isNotEmpty())
            p.wingDelayParam = dp;
    }
    if (obj.hasProperty("wingBusBoostDb"))
        p.wingBusBoostDb = juce::jlimit(0.5f, 12.0f, static_cast<float>(static_cast<double>(obj.getProperty("wingBusBoostDb"))));
    if (obj.hasProperty("wingMicBoostAutoEnabled"))
        p.wingMicBoostAutoEnabled = static_cast<bool>(obj.getProperty("wingMicBoostAutoEnabled"));
    if (obj.hasProperty("wingMicBoostDb"))
        p.wingMicBoostDb = juce::jlimit(0.5f, 10.0f, static_cast<float>(static_cast<double>(obj.getProperty("wingMicBoostDb"))));
    if (const auto* micArr = obj.getProperty("wingMicBoostChannels").getArray())
    {
        for (size_t i = 0; i < kMaxMicBoostChannels && i < static_cast<size_t>(micArr->size()); ++i)
            p.wingMicBoostChannels[i] = juce::jlimit(0, 40, static_cast<int>((*micArr)[static_cast<int>(i)]));
    }

    return p;
}

} // namespace

void AppConfigData::extractAudioDeviceIdentity(const juce::String& stateXml,
                                               juce::String& outType,
                                               juce::String& outName)
{
    outType.clear();
    outName.clear();
    if (stateXml.isEmpty())
        return;

    if (auto xml = juce::XmlDocument::parse(stateXml))
    {
        outType = xml->getStringAttribute("deviceType").trim();
        outName = xml->getStringAttribute("audioOutputDeviceName").trim();
        if (outName.isEmpty())
            outName = xml->getStringAttribute("audioInputDeviceName").trim();
    }
}

HardwareProfile AppConfigData::captureCurrentHardwareProfile(const juce::String& name,
                                                             const juce::String& existingId,
                                                             bool locked) const
{
    HardwareProfile p;
    p.id = existingId.trim().isNotEmpty() ? existingId.trim() : juce::Uuid().toString();
    p.name = name.trim();
    p.locked = locked;
    p.audioDeviceStateXml = audioDeviceStateXml;
    extractAudioDeviceIdentity(audioDeviceStateXml, p.audioDeviceType, p.audioDeviceName);

    p.audioOutputChannels  = audioOutputChannels;
    p.audioGainDb          = audioGainDb;
    p.audioMuted           = audioMuted;
    p.midiOutputPortIds    = midiOutputPortIds;
    p.midiChannelOverrides = midiChannelOverrides;
    p.midiRemoteInputPortId           = midiRemote.midiInputPortId;
    p.midiRemoteSongSelectInputPortId = midiRemote.songSelectInputPortId;
    p.lifeSignEnabled      = lifeSignEnabled;
    p.lifeSignOutputChannel = lifeSignOutputChannel;
    p.lifeSignLevelDb      = lifeSignLevelDb;
    p.wingOscEnabled       = wingOscEnabled;
    p.wingHost             = wingHost;
    p.wingPort             = wingPort;
    p.wingDelayFxSlot      = wingDelayFxSlot;
    p.wingDelayParam       = wingDelayParam;
    p.wingBusBoostDb       = wingBusBoostDb;
    p.wingMicBoostAutoEnabled = wingMicBoostAutoEnabled;
    p.wingMicBoostDb       = wingMicBoostDb;
    p.wingMicBoostChannels = wingMicBoostChannels;
    return p;
}

void AppConfigData::applyHardwareProfileToData(const HardwareProfile& profile)
{
    activeHardwareProfileId = profile.id;
    audioDeviceStateXml = profile.audioDeviceStateXml;
    audioRoutingInitialized = true;

    audioOutputChannels  = profile.audioOutputChannels;
    audioGainDb          = profile.audioGainDb;
    audioMuted           = profile.audioMuted;
    midiOutputPortIds    = profile.midiOutputPortIds;
    midiChannelOverrides = profile.midiChannelOverrides;
    midiRemote.midiInputPortId           = profile.midiRemoteInputPortId;
    midiRemote.songSelectInputPortId = profile.midiRemoteSongSelectInputPortId;
    lifeSignEnabled       = profile.lifeSignEnabled;
    lifeSignOutputChannel = profile.lifeSignOutputChannel;
    lifeSignLevelDb       = profile.lifeSignLevelDb;
    wingOscEnabled        = profile.wingOscEnabled;
    wingHost              = profile.wingHost;
    wingPort              = profile.wingPort;
    wingDelayFxSlot       = profile.wingDelayFxSlot;
    wingDelayParam        = profile.wingDelayParam;
    wingBusBoostDb        = profile.wingBusBoostDb;
    wingMicBoostAutoEnabled = profile.wingMicBoostAutoEnabled;
    wingMicBoostDb        = profile.wingMicBoostDb;
    wingMicBoostChannels  = profile.wingMicBoostChannels;
}

const HardwareProfile* AppConfigData::findHardwareProfileById(const juce::String& id) const
{
    if (id.isEmpty())
        return nullptr;
    for (const auto& p : hardwareProfiles)
        if (p.id == id)
            return &p;
    return nullptr;
}

HardwareProfile* AppConfigData::findHardwareProfileById(const juce::String& id)
{
    if (id.isEmpty())
        return nullptr;
    for (auto& p : hardwareProfiles)
        if (p.id == id)
            return &p;
    return nullptr;
}

const HardwareProfile* AppConfigData::findMatchingHardwareProfileForDevice(const juce::String& deviceType,
                                                                           const juce::String& deviceName) const
{
    const auto targetName = deviceName.trim();
    const auto targetType = deviceType.trim();
    if (targetName.isEmpty())
        return nullptr;

    if (targetType.isNotEmpty())
    {
        for (const auto& p : hardwareProfiles)
        {
            if (p.audioDeviceName.equalsIgnoreCase(targetName)
                && p.audioDeviceType.equalsIgnoreCase(targetType))
            {
                return &p;
            }
        }
    }

    for (const auto& p : hardwareProfiles)
    {
        if (p.audioDeviceName.equalsIgnoreCase(targetName))
            return &p;
    }
    return nullptr;
}

bool AppConfigData::isCurrentHardwareMatchingProfile(const HardwareProfile& profile) const
{
    if (profile.audioDeviceName.isNotEmpty())
    {
        juce::String curType, curName;
        extractAudioDeviceIdentity(audioDeviceStateXml, curType, curName);
        if (!curName.equalsIgnoreCase(profile.audioDeviceName))
            return false;
    }

    for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
    {
        if (audioOutputChannels[i] != profile.audioOutputChannels[i])
            return false;
        if (std::abs(audioGainDb[i] - profile.audioGainDb[i]) > 0.05f)
            return false;
        if (audioMuted[i] != profile.audioMuted[i])
            return false;
    }

    for (size_t m = 0; m < kMaxMidiTrackSlots; ++m)
    {
        if (midiOutputPortIds[m] != profile.midiOutputPortIds[m])
            return false;
        if (midiChannelOverrides[m] != profile.midiChannelOverrides[m])
            return false;
    }

    if (midiRemote.midiInputPortId != profile.midiRemoteInputPortId
        || midiRemote.songSelectInputPortId != profile.midiRemoteSongSelectInputPortId)
        return false;

    if (lifeSignEnabled != profile.lifeSignEnabled
        || lifeSignOutputChannel != profile.lifeSignOutputChannel
        || std::abs(lifeSignLevelDb - profile.lifeSignLevelDb) > 0.05f)
        return false;

    if (wingOscEnabled != profile.wingOscEnabled
        || wingHost != profile.wingHost
        || wingPort != profile.wingPort
        || wingDelayFxSlot != profile.wingDelayFxSlot
        || wingDelayParam != profile.wingDelayParam
        || std::abs(wingBusBoostDb - profile.wingBusBoostDb) > 0.05f
        || wingMicBoostAutoEnabled != profile.wingMicBoostAutoEnabled
        || std::abs(wingMicBoostDb - profile.wingMicBoostDb) > 0.05f
        || wingMicBoostChannels != profile.wingMicBoostChannels)
        return false;

    return true;
}

AppConfig::AppConfig()
{
    configFile = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                     .getChildFile("StagePlayerPro")
                     .getChildFile("config.json");
}

AppConfig::AppConfig(const juce::File& customConfigFile)
    : configFile(customConfigFile)
{
}

juce::File AppConfig::getPortableLibraryFile(const juce::File& songsRootFolder)
{
    return songsRootFolder.getChildFile(kPortableLibraryFileName);
}

bool AppConfig::writeTextAtomicallyWithBackup(const juce::File& targetFile, const juce::String& content)
{
    auto parentDir = targetFile.getParentDirectory();
    if (!parentDir.isDirectory() && !parentDir.createDirectory())
        return false;

    const auto tmpFile = targetFile.getSiblingFile(targetFile.getFileName() + ".tmp");
    if (!tmpFile.replaceWithText(content))
        return false;

    if (targetFile.existsAsFile())
        targetFile.copyFileTo(getBackupSiblingFile(targetFile));

    if (!tmpFile.moveFileTo(targetFile))
    {
        tmpFile.deleteFile();
        return targetFile.replaceWithText(content);
    }

    return true;
}

juce::String AppConfig::readTextWithBackupFallback(const juce::File& targetFile)
{
    if (targetFile.existsAsFile())
    {
        const auto txt = targetFile.loadFileAsString();
        if (txt.isNotEmpty() && juce::JSON::parse(txt).isObject())
            return txt;
    }

    const auto bakFile = getBackupSiblingFile(targetFile);
    if (bakFile.existsAsFile())
    {
        const auto bakTxt = bakFile.loadFileAsString();
        if (bakTxt.isNotEmpty() && juce::JSON::parse(bakTxt).isObject())
            return bakTxt;
    }

    return {};
}

void AppConfig::writeShowDataProperties(juce::DynamicObject& root) const
{
    juce::Array<juce::var> aDefsArr;
    for (const auto& def : data.audioTrackDefs)
    {
        juce::DynamicObject::Ptr d = new juce::DynamicObject();
        d->setProperty("id", def.id);
        d->setProperty("displayName", def.displayName);
        d->setProperty("description", def.description);
        d->setProperty("isStereo", def.isStereo);
        d->setProperty("defaultFirstOutputCh", def.defaultFirstOutputCh);
        d->setProperty("isBuiltIn", def.isBuiltIn);
        juce::Array<juce::var> stems;
        for (const auto& s : def.matchStems) stems.add(s);
        d->setProperty("matchStems", stems);
        aDefsArr.add(juce::var(d.get()));
    }
    root.setProperty("audioTrackDefs", aDefsArr);

    juce::Array<juce::var> mDefsArr;
    for (const auto& def : data.midiTrackDefs)
    {
        juce::DynamicObject::Ptr d = new juce::DynamicObject();
        d->setProperty("id", def.id);
        d->setProperty("displayName", def.displayName);
        d->setProperty("description", def.description);
        d->setProperty("isBuiltIn", def.isBuiltIn);
        juce::Array<juce::var> stems;
        for (const auto& s : def.matchStems) stems.add(s);
        d->setProperty("matchStems", stems);
        mDefsArr.add(juce::var(d.get()));
    }
    root.setProperty("midiTrackDefs", mDefsArr);

    root.setProperty("activePlaylistIndex", data.activePlaylistIndex);
    root.setProperty("playlistViewActive",  data.playlistViewActive);

    juce::Array<juce::var> plArr;
    for (const auto& pl : data.playlists)
    {
        juce::DynamicObject::Ptr plObj = new juce::DynamicObject();
        plObj->setProperty("id", pl.id);
        plObj->setProperty("name", pl.name);
        juce::Array<juce::var> entArr;
        for (const auto& e : pl.entries)
        {
            juce::DynamicObject::Ptr eObj = new juce::DynamicObject();
            eObj->setProperty("uid",           e.uid);
            eObj->setProperty("isRoundMarker", e.isRoundMarker);
            eObj->setProperty("folderName",    e.folderName);
            eObj->setProperty("roundTitle",    e.roundTitle);
            entArr.add(juce::var(eObj.get()));
        }
        plObj->setProperty("entries", entArr);
        plArr.add(juce::var(plObj.get()));
    }
    root.setProperty("playlists", plArr);

    juce::DynamicObject::Ptr ssRoot = new juce::DynamicObject();
    for (const auto& [folderName, s] : data.songSettings)
    {
        juce::DynamicObject::Ptr sObj = new juce::DynamicObject();
        sObj->setProperty("fixedSongId",        s.fixedSongId);
        sObj->setProperty("playbackSpeed",      s.playbackSpeed);
        sObj->setProperty("hasStartCue",        s.hasStartCue);
        sObj->setProperty("startCueSeconds",    s.startCueSeconds);
        sObj->setProperty("hasEndCue",          s.hasEndCue);
        sObj->setProperty("endCueSeconds",      s.endCueSeconds);
        sObj->setProperty("lockDuringPlayback", s.getEffectiveSwitchMode() == PlaybackSwitchMode::BlockDuringPlayback);
        sObj->setProperty("playbackSwitchMode", static_cast<int>(s.getEffectiveSwitchMode()));
        if (s.customMidiTrigger.isValid())
            sObj->setProperty("customMidiTrigger", serializeTrigger(s.customMidiTrigger));

        if (!s.trackGainTrimDb.empty())
        {
            juce::DynamicObject::Ptr trimObj = new juce::DynamicObject();
            for (const auto& [trackId, trimDb] : s.trackGainTrimDb)
            {
                if (trackId.isNotEmpty() && std::abs(trimDb) >= 0.05f)
                    trimObj->setProperty(trackId, static_cast<double>(trimDb));
            }
            if (!trimObj->getProperties().isEmpty())
                sObj->setProperty("trackGainTrimDb", juce::var(trimObj.get()));
        }

        if (s.registeredInShowDb)
            sObj->setProperty("registeredInShowDb", true);

        if (!s.expectedAudioTrackIds.empty())
        {
            juce::Array<juce::var> arr;
            for (const auto& id : s.expectedAudioTrackIds)
            {
                if (id.isNotEmpty())
                    arr.add(id);
            }
            if (!arr.isEmpty())
                sObj->setProperty("expectedAudioTrackIds", juce::var(arr));
        }

        if (!s.expectedMidiTrackIds.empty())
        {
            juce::Array<juce::var> arr;
            for (const auto& id : s.expectedMidiTrackIds)
            {
                if (id.isNotEmpty())
                    arr.add(id);
            }
            if (!arr.isEmpty())
                sObj->setProperty("expectedMidiTrackIds", juce::var(arr));
        }

        ssRoot->setProperty(folderName, juce::var(sObj.get()));
    }
    root.setProperty("songSettings", juce::var(ssRoot.get()));
    root.setProperty("defaultPlaybackSwitchMode", static_cast<int>(data.defaultPlaybackSwitchMode));

    // Rechnerunabhängige MIDI-Steuerungslogik (ohne lokalen Hardware-Port midiInputPortId)
    juce::DynamicObject::Ptr mrShow = new juce::DynamicObject();
    mrShow->setProperty("toggleTrigger",      serializeTrigger(data.midiRemote.toggleTrigger));
    mrShow->setProperty("toggleTrigger2",     serializeTrigger(data.midiRemote.toggleTrigger2));
    mrShow->setProperty("havarieMuteTrigger", serializeTrigger(data.midiRemote.havarieMuteTrigger));
    mrShow->setProperty("nextSongTrigger",    serializeTrigger(data.midiRemote.nextSongTrigger));
    mrShow->setProperty("prevSongTrigger",    serializeTrigger(data.midiRemote.prevSongTrigger));
    mrShow->setProperty("songSelectMode",     static_cast<int>(data.midiRemote.songSelectMode));
    mrShow->setProperty("songSelectChannel",  data.midiRemote.songSelectChannel);
    mrShow->setProperty("bankSelectCcNumber", data.midiRemote.bankSelectCcNumber);
    mrShow->setProperty("songSelectCcNumber", data.midiRemote.songSelectCcNumber);
    mrShow->setProperty("songSelectTargetsActivePlaylist", data.midiRemote.songSelectTargetsActivePlaylist);
    mrShow->setProperty("startStopCcOnly", data.midiRemote.startStopCcOnly);
    root.setProperty("midiRemoteShow", juce::var(mrShow.get()));
}

void AppConfig::readShowDataProperties(const juce::DynamicObject& obj)
{
    data.audioTrackDefs = createDefaultAudioTrackDefinitions();
    if (const auto* aDefs = obj.getProperty("audioTrackDefs").getArray())
    {
        for (const auto& item : *aDefs)
        {
            if (const auto* dObj = item.getDynamicObject())
            {
                const bool builtIn = static_cast<bool>(dObj->getProperty("isBuiltIn"));
                const juce::String idStr = dObj->getProperty("id").toString();
                if (builtIn)
                {
                    // Auch bei den Standard-Audiospuren die gewählte Mono/Stereo-Einstellung, Bezeichnung & Schlüsselwörter übernehmen!
                    for (auto& def : data.audioTrackDefs)
                    {
                        if (def.id == idStr)
                        {
                            if (dObj->hasProperty("isStereo"))
                                def.isStereo = static_cast<bool>(dObj->getProperty("isStereo"));
                            if (dObj->hasProperty("displayName"))
                            {
                                const juce::String nameStr = dObj->getProperty("displayName").toString().trim();
                                if (nameStr.isNotEmpty())
                                    def.displayName = nameStr;
                            }
                            if (dObj->hasProperty("description"))
                            {
                                const juce::String descStr = dObj->getProperty("description").toString().trim();
                                if (descStr.isNotEmpty())
                                    def.description = descStr;
                            }
                            if (const auto* stems = dObj->getProperty("matchStems").getArray())
                            {
                                juce::StringArray loadedStems;
                                for (const auto& s : *stems)
                                {
                                    const juce::String st = s.toString().trim();
                                    if (st.isNotEmpty())
                                        loadedStems.add(st);
                                }
                                if (!loadedStems.isEmpty())
                                    def.matchStems = std::move(loadedStems);
                            }
                            break;
                        }
                    }
                }
                else
                {
                    AudioTrackDefinition def;
                    def.id = idStr;
                    def.displayName = dObj->getProperty("displayName").toString();
                    def.description = dObj->getProperty("description").toString();
                    def.isStereo = static_cast<bool>(dObj->getProperty("isStereo"));
                    def.defaultFirstOutputCh = static_cast<int>(dObj->getProperty("defaultFirstOutputCh"));
                    def.isBuiltIn = false;
                    if (const auto* stems = dObj->getProperty("matchStems").getArray())
                        for (const auto& s : *stems)
                            def.matchStems.add(s.toString());

                    if (def.displayName.isNotEmpty() && data.audioTrackDefs.size() < kMaxAudioTrackSlots)
                        data.audioTrackDefs.push_back(std::move(def));
                }
            }
        }
    }

    data.midiTrackDefs = createDefaultMidiTrackDefinitions();
    if (const auto* mDefs = obj.getProperty("midiTrackDefs").getArray())
    {
        for (const auto& item : *mDefs)
        {
            if (const auto* dObj = item.getDynamicObject())
            {
                const bool builtIn = static_cast<bool>(dObj->getProperty("isBuiltIn"));
                if (!builtIn)
                {
                    MidiTrackDefinition def;
                    def.id = dObj->getProperty("id").toString();
                    def.displayName = dObj->getProperty("displayName").toString();
                    def.description = dObj->getProperty("description").toString();
                    def.isBuiltIn = false;
                    if (const auto* stems = dObj->getProperty("matchStems").getArray())
                        for (const auto& s : *stems)
                            def.matchStems.add(s.toString());

                    if (def.displayName.isNotEmpty() && data.midiTrackDefs.size() < kMaxMidiTrackSlots)
                        data.midiTrackDefs.push_back(std::move(def));
                }
            }
        }
    }

    if (obj.hasProperty("activePlaylistIndex"))
        data.activePlaylistIndex = static_cast<int>(obj.getProperty("activePlaylistIndex"));

    if (obj.hasProperty("playlistViewActive"))
        data.playlistViewActive = static_cast<bool>(obj.getProperty("playlistViewActive"));

    if (const auto* plArr = obj.getProperty("playlists").getArray())
    {
        data.playlists.clear();
        for (const auto& item : *plArr)
        {
            if (const auto* plObj = item.getDynamicObject())
            {
                PlaylistData pl;
                pl.id = plObj->getProperty("id").toString();
                pl.name = plObj->getProperty("name").toString();

                if (const auto* entArr = plObj->getProperty("entries").getArray())
                {
                    for (const auto& ev : *entArr)
                    {
                        if (const auto* eObj = ev.getDynamicObject())
                        {
                            PlaylistEntry pe;
                            pe.uid = eObj->getProperty("uid").toString();
                            if (pe.uid.isEmpty())
                                pe.uid = PlaylistEntry::generateUid();
                            pe.isRoundMarker = static_cast<bool>(eObj->getProperty("isRoundMarker"));
                            pe.folderName    = eObj->getProperty("folderName").toString();
                            pe.roundTitle    = eObj->getProperty("roundTitle").toString();
                            pl.entries.push_back(std::move(pe));
                        }
                    }
                }
                else if (const auto* legacySongs = plObj->getProperty("songs").getArray())
                {
                    for (const auto& s : *legacySongs)
                        pl.entries.push_back(PlaylistEntry::makeSong(s.toString()));
                }

                data.playlists.push_back(std::move(pl));
            }
        }
    }

    if (const auto* ssObj = obj.getProperty("songSettings").getDynamicObject())
    {
        data.songSettings.clear();
        for (const auto& prop : ssObj->getProperties())
        {
            if (const auto* sObj = prop.value.getDynamicObject())
            {
                SongEntrySettings s;
                s.fixedSongId = sObj->hasProperty("fixedSongId")
                    ? std::max(0, static_cast<int>(sObj->getProperty("fixedSongId")))
                    : 0;
                s.playbackSpeed = sObj->hasProperty("playbackSpeed")
                    ? juce::jlimit(0.50, 1.50, static_cast<double>(sObj->getProperty("playbackSpeed")))
                    : 1.0;
                s.hasStartCue = static_cast<bool>(sObj->getProperty("hasStartCue"));
                s.startCueSeconds = static_cast<double>(sObj->getProperty("startCueSeconds"));
                s.hasEndCue = static_cast<bool>(sObj->getProperty("hasEndCue"));
                s.endCueSeconds = static_cast<double>(sObj->getProperty("endCueSeconds"));
                const bool legacyLock = static_cast<bool>(sObj->getProperty("lockDuringPlayback"));
                if (sObj->hasProperty("playbackSwitchMode"))
                {
                    const int m = juce::jlimit(0, 2, static_cast<int>(sObj->getProperty("playbackSwitchMode")));
                    s.setSwitchMode(static_cast<PlaybackSwitchMode>(m));
                }
                else
                {
                    s.setSwitchMode(legacyLock ? PlaybackSwitchMode::BlockDuringPlayback : PlaybackSwitchMode::Immediate);
                }
                if (sObj->hasProperty("customMidiTrigger"))
                    s.customMidiTrigger = parseTrigger(sObj->getProperty("customMidiTrigger"));

                if (const auto* trimObj = sObj->getProperty("trackGainTrimDb").getDynamicObject())
                {
                    for (const auto& tp : trimObj->getProperties())
                    {
                        const float val = juce::jlimit(StageEngine::kMinSongTrimDb,
                                                       StageEngine::kMaxSongTrimDb,
                                                       static_cast<float>(static_cast<double>(tp.value)));
                        s.setTrackGainTrimDb(tp.name.toString(), val);
                    }
                }

                s.registeredInShowDb = static_cast<bool>(sObj->getProperty("registeredInShowDb"));

                if (const auto* audioArr = sObj->getProperty("expectedAudioTrackIds").getArray())
                {
                    for (const auto& v : *audioArr)
                    {
                        const auto id = v.toString().trim();
                        if (id.isNotEmpty())
                            s.setAudioTrackExpected(id, true);
                    }
                }

                if (const auto* midiArr = sObj->getProperty("expectedMidiTrackIds").getArray())
                {
                    for (const auto& v : *midiArr)
                    {
                        const auto id = v.toString().trim();
                        if (id.isNotEmpty())
                            s.setMidiTrackExpected(id, true);
                    }
                }

                data.songSettings[prop.name.toString()] = s;
            }
        }
    }

    if (obj.hasProperty("defaultPlaybackSwitchMode"))
    {
        const int dm = juce::jlimit(0, 2, static_cast<int>(obj.getProperty("defaultPlaybackSwitchMode")));
        data.defaultPlaybackSwitchMode = static_cast<PlaybackSwitchMode>(dm);
    }

    if (const auto* mrObj = obj.getProperty("midiRemoteShow").getDynamicObject())
    {
        data.midiRemote.toggleTrigger = parseTrigger(mrObj->getProperty("toggleTrigger"));
        // Migration älterer Konfigurationen: falls zuvor nur der separate Safe-Mode-Start-Trigger belegt war
        if (!data.midiRemote.toggleTrigger.isValid() && mrObj->hasProperty("startTrigger"))
            data.midiRemote.toggleTrigger = parseTrigger(mrObj->getProperty("startTrigger"));

        data.midiRemote.toggleTrigger2     = parseTrigger(mrObj->getProperty("toggleTrigger2"));
        data.midiRemote.havarieMuteTrigger = parseTrigger(mrObj->getProperty("havarieMuteTrigger"));
        data.midiRemote.nextSongTrigger    = parseTrigger(mrObj->getProperty("nextSongTrigger"));
        data.midiRemote.prevSongTrigger    = parseTrigger(mrObj->getProperty("prevSongTrigger"));
        data.midiRemote.songSelectMode     = static_cast<GlobalSongSelectMode>(static_cast<int>(mrObj->getProperty("songSelectMode")));
        data.midiRemote.songSelectChannel  = static_cast<int>(mrObj->getProperty("songSelectChannel"));
        if (mrObj->hasProperty("bankSelectCcNumber"))
            data.midiRemote.bankSelectCcNumber = juce::jlimit(0, 127, static_cast<int>(mrObj->getProperty("bankSelectCcNumber")));
        if (mrObj->hasProperty("songSelectCcNumber"))
            data.midiRemote.songSelectCcNumber = juce::jlimit(0, 127, static_cast<int>(mrObj->getProperty("songSelectCcNumber")));
        data.midiRemote.songSelectTargetsActivePlaylist = static_cast<bool>(mrObj->getProperty("songSelectTargetsActivePlaylist"));
        data.midiRemote.startStopCcOnly = mrObj->hasProperty("startStopCcOnly")
            && static_cast<bool>(mrObj->getProperty("startStopCcOnly"));
    }
}

void AppConfig::writeHardwareProperties(juce::DynamicObject& root) const
{
    root.setProperty("audioDeviceStateXml",     data.audioDeviceStateXml);
    root.setProperty("audioRoutingInitialized", data.audioRoutingInitialized);

    juce::Array<juce::var> outArr;
    juce::Array<juce::var> gainArr;
    juce::Array<juce::var> muteArr;
    for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
    {
        outArr.add(data.audioOutputChannels[i]);
        gainArr.add(data.audioGainDb[i]);
        muteArr.add(data.audioMuted[i]);
    }
    root.setProperty("audioOutputChannels", outArr);
    root.setProperty("audioGainDb", gainArr);
    root.setProperty("audioMuted", muteArr);

    juce::Array<juce::var> portArr;
    juce::Array<juce::var> chArr;
    for (size_t i = 0; i < kMaxMidiTrackSlots; ++i)
    {
        portArr.add(data.midiOutputPortIds[i]);
        chArr.add(data.midiChannelOverrides[i]);
    }
    root.setProperty("midiOutputPortIds", portArr);
    root.setProperty("midiChannelOverrides", chArr);

    root.setProperty("lastSongFolder",  data.lastSongFolder);
    root.setProperty("songsRootFolder", data.songsRootFolder);

    juce::DynamicObject::Ptr mrObj = new juce::DynamicObject();
    mrObj->setProperty("midiInputPortId",       data.midiRemote.midiInputPortId);
    mrObj->setProperty("songSelectInputPortId", data.midiRemote.songSelectInputPortId);
    mrObj->setProperty("toggleTrigger",      serializeTrigger(data.midiRemote.toggleTrigger));
    mrObj->setProperty("toggleTrigger2",     serializeTrigger(data.midiRemote.toggleTrigger2));
    mrObj->setProperty("havarieMuteTrigger", serializeTrigger(data.midiRemote.havarieMuteTrigger));
    mrObj->setProperty("nextSongTrigger",    serializeTrigger(data.midiRemote.nextSongTrigger));
    mrObj->setProperty("prevSongTrigger",    serializeTrigger(data.midiRemote.prevSongTrigger));
    mrObj->setProperty("songSelectMode",     static_cast<int>(data.midiRemote.songSelectMode));
    mrObj->setProperty("songSelectChannel",  data.midiRemote.songSelectChannel);
    mrObj->setProperty("bankSelectCcNumber", data.midiRemote.bankSelectCcNumber);
    mrObj->setProperty("songSelectCcNumber", data.midiRemote.songSelectCcNumber);
    mrObj->setProperty("songSelectTargetsActivePlaylist", data.midiRemote.songSelectTargetsActivePlaylist);
    mrObj->setProperty("startStopCcOnly", data.midiRemote.startStopCcOnly);
    root.setProperty("midiRemote", juce::var(mrObj.get()));

    root.setProperty("webServerPort",             data.webServerPort);
    root.setProperty("webServerEnabled",          data.webServerEnabled);
    root.setProperty("oscRemoteEnabled",              data.oscRemote.enabled);
    root.setProperty("oscRemotePort",                 data.oscRemote.listenPort);
    root.setProperty("oscRemoteAllowTransport",       data.oscRemote.allowTransport);
    root.setProperty("oscRemoteTargetActivePlaylist", data.oscRemote.targetActivePlaylist);
    root.setProperty("oscRemoteIpFilterEnabled",      data.oscRemote.ipFilterEnabled);
    root.setProperty("oscRemoteActiveSenderIp",       data.oscRemote.activeSenderFilterIp);
    juce::Array<juce::var> oscSendersArr;
    for (const auto& sender : data.oscRemote.allowedSenders)
    {
        juce::DynamicObject::Ptr sObj = new juce::DynamicObject();
        sObj->setProperty("name", sender.name);
        sObj->setProperty("ip",   sender.ipAddress);
        oscSendersArr.add(juce::var(sObj.get()));
    }
    root.setProperty("oscRemoteAllowedSenders",       oscSendersArr);
    root.setProperty("stageLightEnabled",         data.stageLightEnabled);
    root.setProperty("stageLightAutoStart",       data.stageLightAutoStart);
    root.setProperty("stageRecBridgeEnabled",     data.stageRecBridgeEnabled);
    root.setProperty("stageLightHost",            data.stageLightHost);
    root.setProperty("stageLightPort",            data.stageLightPort);
    root.setProperty("stageLightLeadMs",          data.stageLightLeadMs);
    root.setProperty("wingOscEnabled",            data.wingOscEnabled);
    root.setProperty("wingHost",                  data.wingHost);
    root.setProperty("wingPort",                  data.wingPort);
    root.setProperty("wingDelayFxSlot",           data.wingDelayFxSlot);
    root.setProperty("wingDelayParam",            data.wingDelayParam);
    root.setProperty("wingBusBoostDb",            data.wingBusBoostDb);
    root.setProperty("wingMicBoostAutoEnabled",   data.wingMicBoostAutoEnabled);
    root.setProperty("wingMicBoostDb",            static_cast<double>(data.wingMicBoostDb));
    juce::Array<juce::var> micChArr;
    for (int ch : data.wingMicBoostChannels)
        micChArr.add(ch);
    root.setProperty("wingMicBoostChannels",      micChArr);
    root.setProperty("preventSystemSleepEnabled", data.preventSystemSleepEnabled);
    root.setProperty("highPriorityAudioEnabled",  data.highPriorityAudioEnabled);
    root.setProperty("outputSoftLimiterEnabled",  data.outputSoftLimiterEnabled);
    root.setProperty("confirmBeforeExitEnabled",        data.confirmBeforeExitEnabled);
    root.setProperty("liveLockSpacebarTransportEnabled", data.liveLockSpacebarTransportEnabled);

    juce::DynamicObject::Ptr redObj = new juce::DynamicObject();
    redObj->setProperty("role", static_cast<int>(data.redundancy.role));
    redObj->setProperty("backupOutputMode", static_cast<int>(data.redundancy.backupOutputMode));
    redObj->setProperty("muteMidiInStandby", data.redundancy.muteMidiInStandby);
    redObj->setProperty("peerAddress", data.redundancy.peerAddress);
    redObj->setProperty("syncPort", data.redundancy.syncPort);
    redObj->setProperty("failoverTimeoutMs", data.redundancy.failoverTimeoutMs);
    root.setProperty("redundancy", juce::var(redObj.get()));

    root.setProperty("lifeSignEnabled",       data.lifeSignEnabled);
    root.setProperty("lifeSignOutputChannel", data.lifeSignOutputChannel);
    root.setProperty("lifeSignLevelDb",       static_cast<double>(data.lifeSignLevelDb));
    root.setProperty("ramPreloadEnabled",     data.ramPreloadEnabled);
    root.setProperty("ramCacheBudgetMb",      data.ramCacheBudgetMb);

    root.setProperty("transportHeaderHeightPx",   data.transportHeaderHeightPx);
    root.setProperty("timelineHeightRatio",     static_cast<double>(data.timelineHeightRatio));
    root.setProperty("timelineCollapsed",       data.timelineCollapsed);
    root.setProperty("midiMixerCollapsed",      data.midiMixerCollapsed);
    root.setProperty("showMidiUi",              data.showMidiUi);
    root.setProperty("uiScaleFactor",           static_cast<double>(data.uiScaleFactor));
    root.setProperty("uiThemeIndex",            data.uiThemeIndex);

    juce::Array<juce::var> profArr;
    for (const auto& prof : data.hardwareProfiles)
        profArr.add(serializeHardwareProfile(prof));
    root.setProperty("hardwareProfiles", profArr);
    root.setProperty("activeHardwareProfileId", data.activeHardwareProfileId);
    root.setProperty("autoSwitchHardwareProfileOnStartup", data.autoSwitchHardwareProfileOnStartup);
}

void AppConfig::readHardwareProperties(const juce::DynamicObject& obj, int savedVersion)
{
    if (obj.hasProperty("audioDeviceStateXml"))
        data.audioDeviceStateXml = obj.getProperty("audioDeviceStateXml").toString();

    if (obj.hasProperty("audioRoutingInitialized"))
        data.audioRoutingInitialized = static_cast<bool>(obj.getProperty("audioRoutingInitialized"));

    if (const auto* outArr = obj.getProperty("audioOutputChannels").getArray())
    {
        for (size_t i = 0; i < kMaxAudioTrackSlots && i < static_cast<size_t>(outArr->size()); ++i)
            data.audioOutputChannels[i] = static_cast<int>((*outArr)[static_cast<int>(i)]);
    }

    if (const auto* gainArr = obj.getProperty("audioGainDb").getArray())
    {
        for (size_t i = 0; i < kMaxAudioTrackSlots && i < static_cast<size_t>(gainArr->size()); ++i)
            data.audioGainDb[i] = static_cast<float>((*gainArr)[static_cast<int>(i)]);
    }

    if (const auto* muteArr = obj.getProperty("audioMuted").getArray())
    {
        for (size_t i = 0; i < kMaxAudioTrackSlots && i < static_cast<size_t>(muteArr->size()); ++i)
            data.audioMuted[i] = static_cast<bool>((*muteArr)[static_cast<int>(i)]);
    }

    if (savedVersion < 3)
    {
        if (data.audioOutputChannels[0] >= 0)
            data.audioOutputChannels[0] &= ~1;
        for (size_t i = 1; i + 1 < kMaxAudioTrackSlots; ++i)
        {
            data.audioOutputChannels[i] = data.audioOutputChannels[i + 1];
            data.audioGainDb[i]         = data.audioGainDb[i + 1];
            data.audioMuted[i]          = data.audioMuted[i + 1];
        }
        data.audioOutputChannels[kMaxAudioTrackSlots - 1] = -1;
        data.audioGainDb[kMaxAudioTrackSlots - 1]         = 0.0f;
        data.audioMuted[kMaxAudioTrackSlots - 1]          = false;
    }

    if (const auto* portArr = obj.getProperty("midiOutputPortIds").getArray())
    {
        for (size_t i = 0; i < kMaxMidiTrackSlots && i < static_cast<size_t>(portArr->size()); ++i)
            data.midiOutputPortIds[i] = (*portArr)[static_cast<int>(i)].toString();
    }

    if (const auto* chArr = obj.getProperty("midiChannelOverrides").getArray())
    {
        for (size_t i = 0; i < kMaxMidiTrackSlots && i < static_cast<size_t>(chArr->size()); ++i)
            data.midiChannelOverrides[i] = juce::jlimit(0, 16, static_cast<int>((*chArr)[static_cast<int>(i)]));
    }

    if (obj.hasProperty("lastSongFolder"))
        data.lastSongFolder = obj.getProperty("lastSongFolder").toString();

    if (obj.hasProperty("songsRootFolder"))
        data.songsRootFolder = obj.getProperty("songsRootFolder").toString();

    if (obj.hasProperty("midiInputPortId"))
    {
        const auto m1Port = obj.getProperty("midiInputPortId").toString();
        if (m1Port.isNotEmpty())
            data.midiRemote.midiInputPortId = m1Port;
    }

    if (const auto* mrObj = obj.getProperty("midiRemote").getDynamicObject())
    {
        data.midiRemote.midiInputPortId   = mrObj->getProperty("midiInputPortId").toString();
        data.midiRemote.songSelectInputPortId = mrObj->hasProperty("songSelectInputPortId")
            ? mrObj->getProperty("songSelectInputPortId").toString()
            : juce::String("*SAME*");
        data.midiRemote.toggleTrigger = parseTrigger(mrObj->getProperty("toggleTrigger"));
        // Migration älterer Konfigurationen: falls zuvor nur der separate Safe-Mode-Start-Trigger belegt war
        if (!data.midiRemote.toggleTrigger.isValid() && mrObj->hasProperty("startTrigger"))
            data.midiRemote.toggleTrigger = parseTrigger(mrObj->getProperty("startTrigger"));

        data.midiRemote.toggleTrigger2     = parseTrigger(mrObj->getProperty("toggleTrigger2"));
        data.midiRemote.havarieMuteTrigger = parseTrigger(mrObj->getProperty("havarieMuteTrigger"));
        data.midiRemote.nextSongTrigger    = parseTrigger(mrObj->getProperty("nextSongTrigger"));
        data.midiRemote.prevSongTrigger    = parseTrigger(mrObj->getProperty("prevSongTrigger"));

        data.midiRemote.songSelectMode = static_cast<GlobalSongSelectMode>(static_cast<int>(mrObj->getProperty("songSelectMode")));
        data.midiRemote.songSelectChannel = static_cast<int>(mrObj->getProperty("songSelectChannel"));
        if (mrObj->hasProperty("bankSelectCcNumber"))
            data.midiRemote.bankSelectCcNumber = juce::jlimit(0, 127, static_cast<int>(mrObj->getProperty("bankSelectCcNumber")));
        if (mrObj->hasProperty("songSelectCcNumber"))
            data.midiRemote.songSelectCcNumber = juce::jlimit(0, 127, static_cast<int>(mrObj->getProperty("songSelectCcNumber")));
        data.midiRemote.songSelectTargetsActivePlaylist = static_cast<bool>(mrObj->getProperty("songSelectTargetsActivePlaylist"));
        data.midiRemote.startStopCcOnly = mrObj->hasProperty("startStopCcOnly")
            && static_cast<bool>(mrObj->getProperty("startStopCcOnly"));
    }

    if (obj.hasProperty("webServerPort"))
        data.webServerPort = juce::jlimit(1024, 65535, static_cast<int>(obj.getProperty("webServerPort")));
    if (obj.hasProperty("webServerEnabled"))
        data.webServerEnabled = static_cast<bool>(obj.getProperty("webServerEnabled"));
    if (obj.hasProperty("oscRemoteEnabled"))
        data.oscRemote.enabled = static_cast<bool>(obj.getProperty("oscRemoteEnabled"));
    if (obj.hasProperty("oscRemotePort"))
        data.oscRemote.listenPort = juce::jlimit(1024, 65535, static_cast<int>(obj.getProperty("oscRemotePort")));
    if (obj.hasProperty("oscRemoteAllowTransport"))
        data.oscRemote.allowTransport = static_cast<bool>(obj.getProperty("oscRemoteAllowTransport"));
    if (obj.hasProperty("oscRemoteTargetActivePlaylist"))
        data.oscRemote.targetActivePlaylist = static_cast<bool>(obj.getProperty("oscRemoteTargetActivePlaylist"));
    if (obj.hasProperty("oscRemoteIpFilterEnabled"))
        data.oscRemote.ipFilterEnabled = static_cast<bool>(obj.getProperty("oscRemoteIpFilterEnabled"));
    if (obj.hasProperty("oscRemoteActiveSenderIp"))
        data.oscRemote.activeSenderFilterIp = OscRemoteServer::normalizeIpAddress(obj.getProperty("oscRemoteActiveSenderIp").toString());
    if (const auto* oscSendersArr = obj.getProperty("oscRemoteAllowedSenders").getArray())
    {
        data.oscRemote.allowedSenders.clear();
        for (const auto& sv : *oscSendersArr)
        {
            if (const auto* sObj = sv.getDynamicObject())
            {
                OscAllowedSender entry;
                entry.name = sObj->getProperty("name").toString().trim();
                entry.ipAddress = OscRemoteServer::normalizeIpAddress(sObj->getProperty("ip").toString());
                if (entry.name.isNotEmpty() || entry.ipAddress.isNotEmpty())
                    data.oscRemote.allowedSenders.push_back(std::move(entry));
            }
        }
    }
    if (obj.hasProperty("stageLightEnabled"))
        data.stageLightEnabled = static_cast<bool>(obj.getProperty("stageLightEnabled"));
    if (obj.hasProperty("stageLightAutoStart"))
        data.stageLightAutoStart = static_cast<bool>(obj.getProperty("stageLightAutoStart"));
    if (obj.hasProperty("stageRecBridgeEnabled"))
        data.stageRecBridgeEnabled = static_cast<bool>(obj.getProperty("stageRecBridgeEnabled"));
    if (obj.hasProperty("stageLightHost"))
    {
        const auto h = obj.getProperty("stageLightHost").toString().trim();
        data.stageLightHost = h.isNotEmpty() ? h : juce::String("127.0.0.1");
    }
    if (obj.hasProperty("stageLightPort"))
        data.stageLightPort = juce::jlimit(1024, 65535, static_cast<int>(obj.getProperty("stageLightPort")));
    if (obj.hasProperty("stageLightLeadMs"))
        data.stageLightLeadMs = juce::jlimit(0, 60, static_cast<int>(obj.getProperty("stageLightLeadMs")));
    if (obj.hasProperty("wingOscEnabled"))
        data.wingOscEnabled = static_cast<bool>(obj.getProperty("wingOscEnabled"));
    if (obj.hasProperty("wingHost"))
    {
        const auto h = obj.getProperty("wingHost").toString().trim();
        if (h.isNotEmpty())
            data.wingHost = h;
    }
    if (obj.hasProperty("wingPort"))
        data.wingPort = juce::jlimit(1024, 65535, static_cast<int>(obj.getProperty("wingPort")));
    if (obj.hasProperty("wingDelayFxSlot"))
        data.wingDelayFxSlot = juce::jlimit(1, 16, static_cast<int>(obj.getProperty("wingDelayFxSlot")));
    if (obj.hasProperty("wingDelayParam"))
    {
        const auto p = obj.getProperty("wingDelayParam").toString().trim();
        if (p.isNotEmpty())
            data.wingDelayParam = p;
    }
    if (obj.hasProperty("wingBusBoostDb"))
        data.wingBusBoostDb = juce::jlimit(0.5f, 12.0f, static_cast<float>(obj.getProperty("wingBusBoostDb")));
    if (obj.hasProperty("wingMicBoostAutoEnabled"))
        data.wingMicBoostAutoEnabled = static_cast<bool>(obj.getProperty("wingMicBoostAutoEnabled"));
    if (obj.hasProperty("wingMicBoostDb"))
        data.wingMicBoostDb = juce::jlimit(0.5f, 10.0f, static_cast<float>(obj.getProperty("wingMicBoostDb")));
    if (const auto* micArr = obj.getProperty("wingMicBoostChannels").getArray())
    {
        for (size_t i = 0; i < kMaxMicBoostChannels && i < static_cast<size_t>(micArr->size()); ++i)
            data.wingMicBoostChannels[i] = juce::jlimit(0, 40, static_cast<int>((*micArr)[static_cast<int>(i)]));
    }
    if (obj.hasProperty("preventSystemSleepEnabled"))
        data.preventSystemSleepEnabled = static_cast<bool>(obj.getProperty("preventSystemSleepEnabled"));
    if (obj.hasProperty("highPriorityAudioEnabled"))
        data.highPriorityAudioEnabled = static_cast<bool>(obj.getProperty("highPriorityAudioEnabled"));
    if (obj.hasProperty("outputSoftLimiterEnabled"))
        data.outputSoftLimiterEnabled = static_cast<bool>(obj.getProperty("outputSoftLimiterEnabled"));
    if (obj.hasProperty("confirmBeforeExitEnabled"))
        data.confirmBeforeExitEnabled = static_cast<bool>(obj.getProperty("confirmBeforeExitEnabled"));
    if (obj.hasProperty("liveLockSpacebarTransportEnabled"))
        data.liveLockSpacebarTransportEnabled = static_cast<bool>(obj.getProperty("liveLockSpacebarTransportEnabled"));

    if (const auto* redObj = obj.getProperty("redundancy").getDynamicObject())
    {
        if (redObj->hasProperty("role"))
            data.redundancy.role = static_cast<RedundancyRole>(juce::jlimit(0, 2, static_cast<int>(redObj->getProperty("role"))));
        if (redObj->hasProperty("backupOutputMode"))
            data.redundancy.backupOutputMode = static_cast<BackupOutputMode>(juce::jlimit(0, 2, static_cast<int>(redObj->getProperty("backupOutputMode"))));
        if (redObj->hasProperty("muteMidiInStandby"))
            data.redundancy.muteMidiInStandby = static_cast<bool>(redObj->getProperty("muteMidiInStandby"));
        if (redObj->hasProperty("peerAddress"))
            data.redundancy.peerAddress = redObj->getProperty("peerAddress").toString();
        if (redObj->hasProperty("syncPort"))
            data.redundancy.syncPort = juce::jlimit(1024, 65535, static_cast<int>(redObj->getProperty("syncPort")));
        if (redObj->hasProperty("failoverTimeoutMs"))
            data.redundancy.failoverTimeoutMs = juce::jlimit(150, 5000, static_cast<int>(redObj->getProperty("failoverTimeoutMs")));
    }
    if (obj.hasProperty("lifeSignEnabled"))
        data.lifeSignEnabled = static_cast<bool>(obj.getProperty("lifeSignEnabled"));
    if (obj.hasProperty("lifeSignOutputChannel"))
        data.lifeSignOutputChannel = juce::jlimit(-1, kMaxPhysicalOutputs - 1, static_cast<int>(obj.getProperty("lifeSignOutputChannel")));
    if (obj.hasProperty("lifeSignLevelDb"))
        data.lifeSignLevelDb = juce::jlimit(-36.0f, -3.0f, static_cast<float>(static_cast<double>(obj.getProperty("lifeSignLevelDb"))));
    if (obj.hasProperty("ramPreloadEnabled"))
        data.ramPreloadEnabled = static_cast<bool>(obj.getProperty("ramPreloadEnabled"));
    if (obj.hasProperty("ramCacheBudgetMb"))
        data.ramCacheBudgetMb = juce::jlimit(0, 65536, static_cast<int>(obj.getProperty("ramCacheBudgetMb")));

    if (obj.hasProperty("transportHeaderHeightPx"))
        data.transportHeaderHeightPx = juce::jlimit(96, 260, static_cast<int>(obj.getProperty("transportHeaderHeightPx")));
    if (obj.hasProperty("timelineHeightRatio"))
        data.timelineHeightRatio = juce::jlimit(0.18f, 0.72f, static_cast<float>(static_cast<double>(obj.getProperty("timelineHeightRatio"))));
    if (obj.hasProperty("timelineCollapsed"))
        data.timelineCollapsed = static_cast<bool>(obj.getProperty("timelineCollapsed"));
    if (obj.hasProperty("midiMixerCollapsed"))
        data.midiMixerCollapsed = static_cast<bool>(obj.getProperty("midiMixerCollapsed"));
    if (obj.hasProperty("showMidiUi"))
        data.showMidiUi = static_cast<bool>(obj.getProperty("showMidiUi"));
    if (obj.hasProperty("uiScaleFactor"))
        data.uiScaleFactor = juce::jlimit(0.75f, 1.25f, static_cast<float>(static_cast<double>(obj.getProperty("uiScaleFactor"))));
    if (obj.hasProperty("uiThemeIndex"))
        data.uiThemeIndex = juce::jlimit(0, 3, static_cast<int>(obj.getProperty("uiThemeIndex")));

    data.hardwareProfiles.clear();
    if (const auto* profArr = obj.getProperty("hardwareProfiles").getArray())
    {
        for (const auto& pv : *profArr)
        {
            if (const auto* pObj = pv.getDynamicObject())
            {
                auto prof = parseHardwareProfile(*pObj);
                if (prof.name.isNotEmpty())
                    data.hardwareProfiles.push_back(std::move(prof));
            }
        }
    }
    if (obj.hasProperty("activeHardwareProfileId"))
        data.activeHardwareProfileId = obj.getProperty("activeHardwareProfileId").toString().trim();
    if (obj.hasProperty("autoSwitchHardwareProfileOnStartup"))
        data.autoSwitchHardwareProfileOnStartup = static_cast<bool>(obj.getProperty("autoSwitchHardwareProfileOnStartup"));
}

bool AppConfig::load()
{
    if (!configFile.existsAsFile()
        && !getBackupSiblingFile(configFile).existsAsFile()
        && configFile.getParentDirectory().getFileName() == "StagePlayerPro")
    {
        const auto legacyStdConfig = configFile.getParentDirectory()
                                               .getSiblingFile("StagePlayer")
                                               .getChildFile("config.json");
        if (legacyStdConfig.existsAsFile())
        {
            const auto proDir = configFile.getParentDirectory();
            if (proDir.isDirectory() || proDir.createDirectory())
                legacyStdConfig.copyFileTo(configFile);
        }
    }

    const auto text = readTextWithBackupFallback(configFile);
    if (text.isEmpty())
        return false;

    const auto parsed = juce::JSON::parse(text);
    const auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return false;

    const int savedVersion = obj->hasProperty("version") ? static_cast<int>(obj->getProperty("version")) : 1;
    readShowDataProperties(*obj);
    readHardwareProperties(*obj, savedVersion);
    return true;
}

bool AppConfig::save() const
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 4);
    root->setProperty("type", "local_full_config");
    writeShowDataProperties(*root);
    writeHardwareProperties(*root);

    const auto jsonText = juce::JSON::toString(juce::var(root.get()));
    return writeTextAtomicallyWithBackup(configFile, jsonText);
}

bool AppConfig::loadPortableLibrary(const juce::File& songsRootFolder)
{
    if (!songsRootFolder.isDirectory())
        return false;

    const auto text = readTextWithBackupFallback(getPortableLibraryFile(songsRootFolder));
    if (text.isEmpty())
        return false;

    const auto parsed = juce::JSON::parse(text);
    const auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return false;

    readShowDataProperties(*obj);
    return true;
}

bool AppConfig::savePortableLibrary(const juce::File& songsRootFolder) const
{
    if (!songsRootFolder.isDirectory())
        return false;

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 4);
    root->setProperty("type", "portable_show_library");
    root->setProperty("savedAt", juce::Time::getCurrentTime().toISO8601(true));
    writeShowDataProperties(*root);

    const auto jsonText = juce::JSON::toString(juce::var(root.get()));
    return writeTextAtomicallyWithBackup(getPortableLibraryFile(songsRootFolder), jsonText);
}

bool AppConfig::exportBackup(const juce::File& targetFile, bool includeHardwareSetup) const
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 4);
    root->setProperty("type", includeHardwareSetup ? "full_backup" : "show_backup");
    root->setProperty("exportedAt", juce::Time::getCurrentTime().toISO8601(true));
    writeShowDataProperties(*root);
    if (includeHardwareSetup)
        writeHardwareProperties(*root);

    const auto jsonText = juce::JSON::toString(juce::var(root.get()));
    return targetFile.replaceWithText(jsonText);
}

bool AppConfig::backupContainsHardwareSetup(const juce::File& sourceFile)
{
    if (!sourceFile.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(sourceFile.loadFileAsString());
    if (const auto* obj = parsed.getDynamicObject())
        return obj->hasProperty("audioOutputChannels") || obj->hasProperty("midiRemote");
    return false;
}

bool AppConfig::importBackup(const juce::File& sourceFile, bool importHardwareSetup)
{
    if (!sourceFile.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(sourceFile.loadFileAsString());
    const auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return false;

    const int savedVersion = obj->hasProperty("version") ? static_cast<int>(obj->getProperty("version")) : 4;
    readShowDataProperties(*obj);
    if (importHardwareSetup)
        readHardwareProperties(*obj, savedVersion);

    return true;
}

} // namespace stage
