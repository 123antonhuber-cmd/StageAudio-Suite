#pragma once

#include <juce_core/juce_core.h>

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
    double moderationDuckDb = -14.0;
    double fadeOutSeconds = 3.0;
    bool crossfadeEnabled = true;
    double crossfadeSeconds = 4.0;
    TrackEndAction trackEndAction = TrackEndAction::AutoPlayNext;
    bool remoteLanEnabled = true;

    bool stageLightEnabled = true;
    juce::String stageLightHost = "127.0.0.1";
    int stageLightPort = 8090;
    juce::String stageLightSetStartSceneId = "dmxc3_21_song_setstart";
    juce::String stageLightPauseSceneId = "dmxc3_20_song_setpause";
    double stageLightTransitionSeconds = 4.0;

    static juce::File getConfigFile(int instanceNumber = 1);
    void sanitize();
    juce::var toVar() const;
    static WaveDeckConfig fromVar(const juce::var& v, int instanceNumber = 1);
    static WaveDeckConfig load(int instanceNumber = 1);
    bool save() const;
};

} // namespace wavedeck
