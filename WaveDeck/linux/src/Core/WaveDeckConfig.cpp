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
    gainDb = juce::jlimit(-18.0, 12.0, gainDb);
    moderationDuckDb = juce::jlimit(-36.0, 0.0, moderationDuckDb);
    pan = juce::jlimit(-1.0, 1.0, pan);
    for (double& g : eqGainsDb)
        g = juce::jlimit(-12.0, 12.0, g);

    fadeOutSeconds = juce::jlimit(0.5, 20.0, fadeOutSeconds);
    crossfadeSeconds = juce::jlimit(0.5, 15.0, crossfadeSeconds);
    repeatMode = juce::jlimit(0, 2, repeatMode);

    if (stageLightHost.trim().isEmpty())
        stageLightHost = "127.0.0.1";
    if (stageLightPort < 1 || stageLightPort > 65535)
        stageLightPort = 8090;
    if (stageLightSetStartSceneId.trim().isEmpty())
        stageLightSetStartSceneId = "dmxc3_21_song_setstart";
    if (stageLightPauseSceneId.trim().isEmpty())
        stageLightPauseSceneId = "dmxc3_20_song_setpause";
    stageLightTransitionSeconds = juce::jlimit(0.5, 20.0, stageLightTransitionSeconds);

    if (dockHeroColumns != 0 && dockHeroColumns != 1 && dockHeroColumns != 2 &&
        dockHeroColumns != 3 && dockHeroColumns != 4 && dockHeroColumns != 6)
        dockHeroColumns = 0;
    dockWidth = juce::jlimit(300, 2560, dockWidth);
    dockHeight = juce::jlimit(120, 1440, dockHeight);
}

juce::var WaveDeckConfig::toVar() const
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("ThemeKey", themeKey);
    obj->setProperty("Volume", volume);
    obj->setProperty("Muted", muted);
    obj->setProperty("GainEnabled", gainEnabled);
    obj->setProperty("GainDb", gainDb);
    obj->setProperty("ModerationDuckDb", moderationDuckDb);
    obj->setProperty("PanEnabled", panEnabled);
    obj->setProperty("Pan", pan);
    obj->setProperty("EqEnabled", eqEnabled);

    juce::Array<juce::var> eqArr;
    for (double g : eqGainsDb)
        eqArr.add(g);
    obj->setProperty("EqGainsDb", eqArr);

    obj->setProperty("FadeOutSeconds", fadeOutSeconds);
    obj->setProperty("CrossfadeEnabled", crossfadeEnabled);
    obj->setProperty("CrossfadeSeconds", crossfadeSeconds);
    obj->setProperty("TrackEndAction", static_cast<int>(trackEndAction));
    obj->setProperty("RepeatMode", repeatMode);
    obj->setProperty("ShuffleEnabled", shuffleEnabled);
    obj->setProperty("RemoteLanEnabled", remoteLanEnabled);

    obj->setProperty("StageLightEnabled", stageLightEnabled);
    obj->setProperty("StageLightHost", stageLightHost);
    obj->setProperty("StageLightPort", stageLightPort);
    obj->setProperty("StageLightSetStartSceneId", stageLightSetStartSceneId);
    obj->setProperty("StageLightPauseSceneId", stageLightPauseSceneId);
    obj->setProperty("StageLightTransitionSeconds", stageLightTransitionSeconds);

    obj->setProperty("LeftBrowserPath", leftBrowserPath);
    obj->setProperty("RightBrowserPath", rightBrowserPath);
    obj->setProperty("PlaylistBrowserPath", playlistBrowserPath);
    obj->setProperty("ShowMixerPanel", showMixerPanel);
    obj->setProperty("ShowPlaylistBrowser", showPlaylistBrowser);
    obj->setProperty("ShowLeftBrowser", showLeftBrowser);
    obj->setProperty("ShowRightBrowser", showRightBrowser);

    auto* usbObj = new juce::DynamicObject();
    for (const auto& [k, val] : usbAliases)
    {
        if (k.trim().isNotEmpty() && val.trim().isNotEmpty())
            usbObj->setProperty(k.trim(), val.trim());
    }
    obj->setProperty("UsbAliases", juce::var(usbObj));

    obj->setProperty("DockShowRemainingTime", dockShowRemainingTime);
    obj->setProperty("DockShowCurrentTrack", dockShowCurrentTrack);
    obj->setProperty("DockShowNextTrack", dockShowNextTrack);
    obj->setProperty("DockShowPlayPause", dockShowPlayPause);
    obj->setProperty("DockShowCrossfade", dockShowCrossfade);
    obj->setProperty("DockShowFadeOut", dockShowFadeOut);
    obj->setProperty("DockShowModeration", dockShowModeration);
    obj->setProperty("DockShowPauseEnd", dockShowPauseEnd);
    obj->setProperty("DockShowSetEnd", dockShowSetEnd);
    obj->setProperty("DockShowStageLightConfig", dockShowStageLightConfig);
    obj->setProperty("DockShowUtilityBar", dockShowUtilityBar);
    obj->setProperty("DockHeroColumns", dockHeroColumns);
    obj->setProperty("DockTopmost", dockTopmost);
    obj->setProperty("DockWidth", dockWidth);
    obj->setProperty("DockHeight", dockHeight);
    return juce::var(obj);
}

WaveDeckConfig WaveDeckConfig::fromVar(const juce::var& v, int instanceNumber)
{
    WaveDeckConfig cfg;
    cfg.instanceNumber = juce::jmax(1, instanceNumber);
    if (auto* obj = v.getDynamicObject())
    {
        auto b = [obj](const char* key, bool def) { return obj->hasProperty(key) ? static_cast<bool>(obj->getProperty(key)) : def; };
        auto d = [obj](const char* key, double def) { return obj->hasProperty(key) ? static_cast<double>(obj->getProperty(key)) : def; };
        auto i = [obj](const char* key, int def) { return obj->hasProperty(key) ? static_cast<int>(obj->getProperty(key)) : def; };
        auto s = [obj](const char* key, const juce::String& def) { return obj->hasProperty(key) ? obj->getProperty(key).toString() : def; };

        cfg.themeKey = s("ThemeKey", cfg.themeKey);
        cfg.volume = d("Volume", cfg.volume);
        cfg.muted = b("Muted", cfg.muted);
        cfg.gainEnabled = b("GainEnabled", cfg.gainEnabled);
        cfg.gainDb = d("GainDb", cfg.gainDb);
        cfg.moderationDuckDb = d("ModerationDuckDb", cfg.moderationDuckDb);
        cfg.panEnabled = b("PanEnabled", cfg.panEnabled);
        cfg.pan = d("Pan", cfg.pan);
        cfg.eqEnabled = b("EqEnabled", cfg.eqEnabled);

        if (obj->hasProperty("EqGainsDb"))
        {
            if (auto* arr = obj->getProperty("EqGainsDb").getArray())
            {
                for (int idx = 0; idx < 5 && idx < arr->size(); ++idx)
                    cfg.eqGainsDb[static_cast<size_t>(idx)] = static_cast<double>(arr->getReference(idx));
            }
        }

        cfg.fadeOutSeconds = d("FadeOutSeconds", cfg.fadeOutSeconds);
        cfg.crossfadeEnabled = b("CrossfadeEnabled", cfg.crossfadeEnabled);
        cfg.crossfadeSeconds = d("CrossfadeSeconds", cfg.crossfadeSeconds);
        cfg.trackEndAction = static_cast<TrackEndAction>(juce::jlimit(0, 2, i("TrackEndAction", 0)));
        cfg.repeatMode = i("RepeatMode", cfg.repeatMode);
        cfg.shuffleEnabled = b("ShuffleEnabled", cfg.shuffleEnabled);
        cfg.remoteLanEnabled = b("RemoteLanEnabled", cfg.remoteLanEnabled);

        cfg.stageLightEnabled = b("StageLightEnabled", cfg.stageLightEnabled);
        cfg.stageLightHost = s("StageLightHost", cfg.stageLightHost);
        cfg.stageLightPort = i("StageLightPort", cfg.stageLightPort);
        cfg.stageLightSetStartSceneId = s("StageLightSetStartSceneId", cfg.stageLightSetStartSceneId);
        cfg.stageLightPauseSceneId = s("StageLightPauseSceneId", cfg.stageLightPauseSceneId);
        cfg.stageLightTransitionSeconds = d("StageLightTransitionSeconds", cfg.stageLightTransitionSeconds);

        cfg.leftBrowserPath = s("LeftBrowserPath", {});
        cfg.rightBrowserPath = s("RightBrowserPath", {});
        cfg.playlistBrowserPath = s("PlaylistBrowserPath", {});
        cfg.showMixerPanel = b("ShowMixerPanel", cfg.showMixerPanel);
        cfg.showPlaylistBrowser = b("ShowPlaylistBrowser", cfg.showPlaylistBrowser);
        cfg.showLeftBrowser = b("ShowLeftBrowser", cfg.showLeftBrowser);
        cfg.showRightBrowser = b("ShowRightBrowser", cfg.showRightBrowser);

        if (auto* usbObj = obj->getProperty("UsbAliases").getDynamicObject())
        {
            for (const auto& prop : usbObj->getProperties())
            {
                const juce::String k = prop.name.toString().trim();
                const juce::String val = prop.value.toString().trim();
                if (k.isNotEmpty() && val.isNotEmpty())
                    cfg.usbAliases[k] = val;
            }
        }

        cfg.dockShowRemainingTime = b("DockShowRemainingTime", cfg.dockShowRemainingTime);
        cfg.dockShowCurrentTrack = b("DockShowCurrentTrack", cfg.dockShowCurrentTrack);
        cfg.dockShowNextTrack = b("DockShowNextTrack", cfg.dockShowNextTrack);
        cfg.dockShowPlayPause = b("DockShowPlayPause", cfg.dockShowPlayPause);
        cfg.dockShowCrossfade = b("DockShowCrossfade", cfg.dockShowCrossfade);
        cfg.dockShowFadeOut = b("DockShowFadeOut", cfg.dockShowFadeOut);
        cfg.dockShowModeration = b("DockShowModeration", cfg.dockShowModeration);
        cfg.dockShowPauseEnd = b("DockShowPauseEnd", cfg.dockShowPauseEnd);
        cfg.dockShowSetEnd = b("DockShowSetEnd", cfg.dockShowSetEnd);
        cfg.dockShowStageLightConfig = b("DockShowStageLightConfig", cfg.dockShowStageLightConfig);
        cfg.dockShowUtilityBar = b("DockShowUtilityBar", cfg.dockShowUtilityBar);
        cfg.dockHeroColumns = i("DockHeroColumns", cfg.dockHeroColumns);
        cfg.dockTopmost = b("DockTopmost", cfg.dockTopmost);
        cfg.dockWidth = i("DockWidth", cfg.dockWidth);
        cfg.dockHeight = i("DockHeight", cfg.dockHeight);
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
