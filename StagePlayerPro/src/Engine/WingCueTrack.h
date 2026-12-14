#pragma once

#include "BeatMap.h"
#include "TrackTypes.h"
#include <juce_core/juce_core.h>
#include <memory>
#include <mutex>
#include <vector>

namespace stage
{

struct TimedMidiEvent;

struct WingCue
{
    double timeSec { 0.0 };
    juce::String action; // "mg1_toggle" | "mg2_toggle" | "bus14_15_boost_toggle"
    juce::String label;
    juce::String source { "manual" }; // "manual" | "fx_midi"
};

/**
 * Song-bezogene Behringer WING Automations-Datei (<Song-Ordner>/wing.json):
 * - delayNoteDivision: "1/4" | "1/8" | "1/8d" | "3/8d" | "off"
 * - cues: Zeitstempel für Mutegroup- und +4 dB Bus-Boost-Toggles ohne MIDI
 */
struct WingCueTrack
{
    int version { 1 };
    juce::String delayNoteDivision { "1/4" };
    juce::String sourceInfo;
    std::vector<WingCue> cues;

    bool isEmpty() const noexcept { return cues.empty(); }
    void sortCues() noexcept;
    static juce::String defaultLabelForAction(const juce::String& action);
    int addOrReplaceCue(const WingCue& cue, double mergeToleranceSec = 0.045);
    bool removeCueAt(size_t index);
    bool moveCue(size_t index, double newTimeSec);

    static double calculateDelayMs(double bpm, const juce::String& noteDivision) noexcept;
    static juce::File getWingFileForSongFolder(const juce::File& songFolder);

    bool saveToFile(const juce::File& file) const;
    static bool loadFromFile(const juce::File& file, WingCueTrack& outTrack);

    static juce::File findFxMidiFileInSongFolder(const juce::File& songFolder,
                                                 const std::vector<MidiTrackDefinition>& midiDefs);
    static WingCueTrack importFromMidiEvents(const std::vector<TimedMidiEvent>& events,
                                             int* ignoredOtherOut = nullptr);
    static bool importAndSaveForSongFolder(const juce::File& songFolder,
                                           const std::vector<MidiTrackDefinition>& midiDefs,
                                           WingCueTrack& outTrack,
                                           juce::String* summaryOut = nullptr);
};

class WingCueScheduler
{
public:
    void setWingCueTrack(std::shared_ptr<const WingCueTrack> track);
    std::shared_ptr<const WingCueTrack> getWingCueTrack() const;
    void reset() noexcept;

    std::vector<WingCue> poll(bool isPlaying, double songPosSec);

private:
    mutable std::mutex mutex;
    std::shared_ptr<const WingCueTrack> track;
    int nextCueIndex { 0 };
    bool wasPlaying { false };
    double lastPosSec { 0.0 };
};

/**
 * Überwacht während der Wiedergabe das lokale Tempo aus BeatMap (inkl. Medleys),
 * filtert winzige ±0,x BPM Click-Schwankungen heraus (Hysterese ab >= 2 BPM über 2 Beats)
 * und meldet nur bei echten Tempowechseln, Start, Seek oder Speed-Änderung neue Delay-ms.
 */
class WingDelayTempoTracker
{
public:
    void reset() noexcept;
    static double resolveSongBpmAtPosition(const BeatMap& beatMap, double posSec) noexcept;

    bool update(const BeatMap& beatMap,
                double posSec,
                double playbackSpeed,
                const juce::String& noteDivision,
                bool forceImmediate,
                double& outDelayMs,
                double* outEffectiveBpm = nullptr) noexcept;

private:
    double lastSentEffectiveBpm { 0.0 };
    juce::String lastSentNoteDivision;
    double lastPosSec { -1.0 };
    double lastSpeed { 1.0 };
    int lastBeatIndex { -2 };
    double candidateBpm { 0.0 };
    int candidateStableBeats { 0 };
};

} // namespace stage
