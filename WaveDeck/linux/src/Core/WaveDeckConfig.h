#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <map>

namespace wavedeck
{

enum class TrackEndAction
{
    AutoPlayNext = 0,
    StopAtEnd = 1,
    LoadNextPaused = 2
};

struct WaveDeckConfig
{
    int instanceNumber = 1;
    juce::String themeKey = "Cyan";
    double volume = 0.85;
    bool muted = false;
    bool gainEnabled = true;
    double gainDb = 0.0;
    double moderationDuckDb = -14.0;
    bool panEnabled = true;
    double pan = 0.0;
    bool eqEnabled = true;
    std::array<double, 5> eqGainsDb{ { 0.0, 0.0, 0.0, 0.0, 0.0 } };

    double fadeOutSeconds = 3.0;
    bool crossfadeEnabled = true;
    double crossfadeSeconds = 4.0;
    TrackEndAction trackEndAction = TrackEndAction::AutoPlayNext;
    int repeatMode = 0; // 0 = Off, 1 = List, 2 = Single
    bool shuffleEnabled = false;
    bool remoteLanEnabled = true;

    bool stageLightEnabled = true;
    juce::String stageLightHost = "127.0.0.1";
    int stageLightPort = 8090;
    juce::String stageLightSetStartSceneId = "dmxc3_21_song_setstart";
    juce::String stageLightPauseSceneId = "dmxc3_20_song_setpause";
    double stageLightTransitionSeconds = 4.0;

    // Browser panes & visibility
    juce::String leftBrowserPath;
    juce::String rightBrowserPath;
    juce::String playlistBrowserPath;
    bool showMixerPanel = false;
    bool showPlaylistBrowser = true;
    bool showLeftBrowser = true;
    bool showRightBrowser = true;
    std::map<juce::String, juce::String> usbAliases; // stickId -> Tanzgruppen-Name

    // Touch-Dock configuration
    bool dockShowRemainingTime = true;
    bool dockShowCurrentTrack = true;
    bool dockShowNextTrack = true;
    bool dockShowPlayPause = true;
    bool dockShowCrossfade = true;
    bool dockShowFadeOut = true;
    bool dockShowModeration = true;
    bool dockShowPauseEnd = true;
    bool dockShowSetEnd = true;
    bool dockShowStageLightConfig = true;
    bool dockShowUtilityBar = false;
    int dockHeroColumns = 0; // 0 = Auto, valid: 0, 1, 2, 3, 4, 6
    bool dockTopmost = true;
    int dockWidth = 760;
    int dockHeight = 250;

    static juce::File getConfigFile(int instanceNumber = 1);
    void sanitize();
    juce::var toVar() const;
    static WaveDeckConfig fromVar(const juce::var& v, int instanceNumber = 1);
    static WaveDeckConfig load(int instanceNumber = 1);
    bool save() const;
};

} // namespace wavedeck
