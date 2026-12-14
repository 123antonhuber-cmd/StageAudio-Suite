#pragma once

#include "BeatMap.h"
#include "TrackTypes.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace stage
{

struct ClickAnalysisOptions
{
    int beatsPerBar { 4 };
    double minBpm { 55.0 };
    double maxBpm { 210.0 };
    juce::String channelMode { "auto" }; // "auto" | "left" | "right" | "mono"
};

/**
 * Offline-Analyse von Audio-Clickspuren zur Erzeugung von beats.json:
 * - automatische Stereo-Kanalwahl (Click vs. Sprach-Cues)
 * - Hochpass + Perkusssions-Abkling-Gewichtung (blendet Sprach-Cues aus)
 * - driftfreies IOI-Tempotracking mit Brückenschlag über Click-Pausen
 * - Beat-1-Erkennung über Pegel- UND Tonhöhen-/HF-Akzent
 */
class ClickBeatAnalyzer
{
public:
    static BeatMap analyzeBuffer(const juce::AudioBuffer<float>& buffer,
                                 double sampleRate,
                                 const juce::String& sourceFileName = {},
                                 const ClickAnalysisOptions& opts = {});

    static BeatMap analyzeAudioFile(const juce::File& audioFile,
                                    const ClickAnalysisOptions& opts = {});

    static juce::File findClickFileInSongFolder(const juce::File& songFolder,
                                                const std::vector<AudioTrackDefinition>& audioDefs);

    static bool analyzeAndSaveForSongFolder(const juce::File& songFolder,
                                            const std::vector<AudioTrackDefinition>& audioDefs,
                                            BeatMap& outMap,
                                            juce::String* errOut = nullptr,
                                            const ClickAnalysisOptions& opts = {});
};

} // namespace stage
