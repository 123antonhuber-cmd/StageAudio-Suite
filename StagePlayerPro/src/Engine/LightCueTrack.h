#pragma once

#include "BeatMap.h"
#include <juce_core/juce_core.h>
#include <vector>

namespace stage
{

struct LightCue
{
    double timeSec { 0.0 };
    juce::String sceneId;
    juce::String label;
    int fadeMs { -1 }; // -1 = Standard-Fade aus StageLight
    juce::String source { "manual" }; // "manual" | "record" | "dmxc3_midi"
};

/**
 * Song-bezogene Licht-Timeline (<Song-Ordner>/lights.json):
 * Speichert zeitgestempelte Szenen-Wechsel über unveränderliche StageLight sceneIds.
 */
struct LightCueTrack
{
    int version { 1 };
    juce::String sourceInfo;
    std::vector<LightCue> cues;

    bool isEmpty() const noexcept { return cues.empty(); }
    void sortCues() noexcept;
    int findCueIndexAtOrBefore(double timeSec) const noexcept;
    int addOrReplaceCue(const LightCue& cue, double mergeToleranceSec = 0.045);
    bool removeCueAt(size_t index);
    bool moveCue(size_t index, double newTimeSec);

    static double snapTimeToBeat(double timeSec,
                                 const BeatMap& beatMap,
                                 double maxSnapWindowSec = 2.0) noexcept;

    static juce::File getLightsFileForSongFolder(const juce::File& songFolder);
    bool saveToFile(const juce::File& file) const;
    static bool loadFromFile(const juce::File& file, LightCueTrack& outTrack);

    struct LightRepertoireAuditResult
    {
        int totalSongs { 0 };
        int songsWithBeats { 0 };
        int songsWithLights { 0 };
        int totalLightCues { 0 };
        int missingSceneRefCount { 0 };
        juce::StringArray missingSceneDetails;
    };

    static LightRepertoireAuditResult auditLibraryFolders(
        const std::vector<juce::File>& songFolders,
        const juce::StringArray& knownSceneIds);
};

} // namespace stage
