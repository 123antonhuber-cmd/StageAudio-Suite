#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace stage
{

struct BeatMarker
{
    double timeSec { 0.0 };
    int beatInBar { 1 };
    int barIndex { 0 };
    double localBpm { 120.0 };
    double strength { 1.0 };
};

/**
 * Takt- & Beat-Karte eines Songs (<Song-Ordner>/beats.json).
 * Wird außerhalb des Audio-Threads aus der Clickspur erzeugt oder geladen
 * und dient zur driftfreien Synchronisation mit StageLight.
 */
struct BeatMap
{
    int version { 1 };
    juce::String sourceFile;
    juce::String channelMode { "auto" }; // "auto" | "left" | "right" | "mono"
    double averageBpm { 120.0 };
    int beatsPerBar { 4 };
    double confidence { 0.0 };
    std::vector<BeatMarker> beats;

    bool isValid() const noexcept
    {
        return beats.size() >= 2 && averageBpm >= 30.0;
    }

    int findBeatIndexAtOrBefore(double timeSec) const noexcept;
    double getBpmAtTime(double timeSec) const noexcept;
    void shiftBeatOnePhase(int deltaBeats) noexcept;
    void recomputeBarsAndLocalBpm() noexcept;

    static juce::File getBeatsFileForSongFolder(const juce::File& songFolder);
    bool saveToFile(const juce::File& file) const;
    static bool loadFromFile(const juce::File& file, BeatMap& outMap);
};

} // namespace stage
