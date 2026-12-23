#include "Core/WaveDeckConfig.h"

namespace wavedeck
{

juce::File WaveDeckConfig::getConfigFile(int instanceNumber)
{
    const int inst = juce::jmax(1, instanceNumber);
    const juce::String fileName = (inst <= 1) ? "settings.json" : ("settings_" + juce::String(inst) + ".json");
#if JUCE_LINUX
    const auto xdg = juce::SystemStats::getEnvironmentVariable("XDG_CONFIG_HOME", {});
    const juce::File base = xdg.isNotEmpty()
        ? juce::File(xdg)
        : juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".config");
    return base.getChildFile("WaveDeck").getChildFile(fileName);
#else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("WaveDeck").getChildFile(fileName);
#endif
}

void WaveDeckConfig::sanitize()
{
    instanceNumber = juce::jmax(1, instanceNumber);
    if (themeKey.trim().isEmpty())
        themeKey = (instanceNumber == 2) ? "Emerald" : "Cyan";
    volume = juce::jlimit(0.0, 1.0, volume);
    moderationDuckDb = juce::jlimit(-36.0, 0.0, moderationDuckDb);
    fadeOutSeconds = juce::jlimit(0.5, 20.0, fadeOutSeconds);
    crossfadeSeconds = juce::jlimit(0.5, 15.0, crossfadeSeconds);
    if (stageLightHost.trim().isEmpty())
        stageLightHost = "127.0.0.1";
    if (stageLightPort < 1 || stageLightPort > 65535)
        stageLightPort = 8090;
    if (stageLightSetStartSceneId.trim().isEmpty())
        stageLightSetStartSceneId = "dmxc3_21_song_setstart";
    if (stageLightPauseSceneId.trim().isEmpty())
        stageLightPauseSceneId = "dmxc3_20_song_setpause";
    stageLightTransitionSeconds = juce::jlimit(0.5, 20.0, stageLightTransitionSeconds);
}

juce::var WaveDeckConfig::toVar() const
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("ThemeKey", themeKey);
    obj->setProperty("Volume", volume);
    obj->setProperty("ModerationDuckDb", moderationDuckDb);
    obj->setProperty("FadeOutSeconds", fadeOutSeconds);
    obj->setProperty("CrossfadeEnabled", crossfadeEnabled);
    obj->setProperty("CrossfadeSeconds", crossfadeSeconds);
    obj->setProperty("TrackEndAction", static_cast<int>(trackEndAction));
    obj->setProperty("RemoteLanEnabled", remoteLanEnabled);
    obj->setProperty("StageLightEnabled", stageLightEnabled);
    obj->setProperty("StageLightHost", stageLightHost);
    obj->setProperty("StageLightPort", stageLightPort);
    obj->setProperty("StageLightSetStartSceneId", stageLightSetStartSceneId);
    obj->setProperty("StageLightPauseSceneId", stageLightPauseSceneId);
    obj->setProperty("StageLightTransitionSeconds", stageLightTransitionSeconds);
    return juce::var(obj);
}

WaveDeckConfig WaveDeckConfig::fromVar(const juce::var& v, int instanceNumber)
{
    WaveDeckConfig cfg;
    cfg.instanceNumber = juce::jmax(1, instanceNumber);
    if (auto* obj = v.getDynamicObject())
    {
        if (obj->hasProperty("ThemeKey")) cfg.themeKey = obj->getProperty("ThemeKey").toString();
        if (obj->hasProperty("Volume")) cfg.volume = static_cast<double>(obj->getProperty("Volume"));
        if (obj->hasProperty("ModerationDuckDb")) cfg.moderationDuckDb = static_cast<double>(obj->getProperty("ModerationDuckDb"));
        if (obj->hasProperty("FadeOutSeconds")) cfg.fadeOutSeconds = static_cast<double>(obj->getProperty("FadeOutSeconds"));
        if (obj->hasProperty("CrossfadeEnabled")) cfg.crossfadeEnabled = static_cast<bool>(obj->getProperty("CrossfadeEnabled"));
        if (obj->hasProperty("CrossfadeSeconds")) cfg.crossfadeSeconds = static_cast<double>(obj->getProperty("CrossfadeSeconds"));
        if (obj->hasProperty("TrackEndAction"))
        {
            const int actionVal = juce::jlimit(0, 2, static_cast<int>(obj->getProperty("TrackEndAction")));
            cfg.trackEndAction = static_cast<TrackEndAction>(actionVal);
        }
        if (obj->hasProperty("RemoteLanEnabled")) cfg.remoteLanEnabled = static_cast<bool>(obj->getProperty("RemoteLanEnabled"));
        if (obj->hasProperty("StageLightEnabled")) cfg.stageLightEnabled = static_cast<bool>(obj->getProperty("StageLightEnabled"));
        if (obj->hasProperty("StageLightHost")) cfg.stageLightHost = obj->getProperty("StageLightHost").toString();
        if (obj->hasProperty("StageLightPort")) cfg.stageLightPort = static_cast<int>(obj->getProperty("StageLightPort"));
        if (obj->hasProperty("StageLightSetStartSceneId")) cfg.stageLightSetStartSceneId = obj->getProperty("StageLightSetStartSceneId").toString();
        if (obj->hasProperty("StageLightPauseSceneId")) cfg.stageLightPauseSceneId = obj->getProperty("StageLightPauseSceneId").toString();
        if (obj->hasProperty("StageLightTransitionSeconds")) cfg.stageLightTransitionSeconds = static_cast<double>(obj->getProperty("StageLightTransitionSeconds"));
    }
    cfg.sanitize();
    return cfg;
}

WaveDeckConfig WaveDeckConfig::load(int instanceNumber)
{
    const auto file = getConfigFile(instanceNumber);
    if (file.existsAsFile())
    {
        const auto parsed = juce::JSON::parse(file.loadFileAsString());
        if (parsed.isObject())
            return fromVar(parsed, instanceNumber);
    }
    WaveDeckConfig cfg;
    cfg.instanceNumber = juce::jmax(1, instanceNumber);
    cfg.sanitize();
    return cfg;
}

bool WaveDeckConfig::save() const
{
    const auto file = getConfigFile(instanceNumber);
    if (!file.getParentDirectory().createDirectory())
        return false;
    return file.replaceWithText(juce::JSON::toString(toVar(), false));
}

} // namespace wavedeck
