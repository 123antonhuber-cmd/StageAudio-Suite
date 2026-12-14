#pragma once

#include "BeatMap.h"
#include "LightCueTrack.h"
#include "TrackTypes.h"
#include "WingCueTrack.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <array>
#include <cstdint>
#include <vector>

namespace stage
{

/**
 * Vorab geparstes MIDI-Event mit exaktem Zeitstempel in Sekunden ab Song-Start (0.0).
 * Frei von dynamischer Allokation, damit der Audio-Thread Events direkt kopieren kann.
 */
struct TimedMidiEvent
{
    double timeSeconds { 0.0 };
    uint8_t bytes[3] { 0, 0, 0 };
    uint8_t size { 0 };
};

struct AudioTrackData
{
    bool loaded { false };
    bool isStereo { true };
    bool preferShortGrain { false }; // true für perkussive Klick-Spuren beim Time-Stretching
    juce::String trackName;
    juce::String fileName;
    double originalSampleRate { 0.0 };
    double bufferSampleRate { 48000.0 };
    double durationSeconds { 0.0 };
    int originalChannels { 0 };

    // 1 Kanal für Mono-Spuren, 2 Kanäle für Stereo-Spuren
    juce::AudioBuffer<float> buffer;

    // Vorberechnete Übersichts-Hüllkurve pro Spur (für flüssiges Herauszoomen)
    std::vector<float> overviewPeaksL;
    std::vector<float> overviewPeaksR;
};

struct MidiTrackData
{
    bool loaded { false };
    juce::String trackName;
    juce::String fileName;
    double durationSeconds { 0.0 };

    // Aufsteigend nach timeSeconds sortiert
    std::vector<TimedMidiEvent> events;
};

/**
 * Unveränderliches (immutable) Datenpaket eines geladenen Songs.
 * Wird vollständig außerhalb des Audio-Threads erstellt und anschließend
 * per atomarem Pointer-Tausch an die Audio-Engine übergeben.
 */
struct SongData
{
    juce::String title;
    juce::String folderName;
    juce::File folder;
    int programNumber { 1 };
    double totalDurationSeconds { 0.0 };

    size_t numAudioTracks { kDefaultAudioTracks };
    size_t numMidiTracks  { kDefaultMidiTracks };

    std::array<AudioTrackData, kMaxAudioTrackSlots> audioTracks;
    std::array<MidiTrackData, kMaxMidiTrackSlots> midiTracks;

    // Vorberechnete Wellenform-Hüllkurve (0.0 .. 1.0) für UI & Web-App
    std::vector<float> waveformPeaks;

    // Optional geladene Clickspur-Beat-Karte (<Song-Ordner>/beats.json)
    BeatMap beatMap;

    // Optional geladene Licht-Cue-Timeline (<Song-Ordner>/lights.json)
    LightCueTrack lightCues;

    // Optional geladene Behringer-WING-Automation (<Song-Ordner>/wing.json)
    WingCueTrack wingCues;

    bool hasAnyContent() const noexcept
    {
        for (size_t i = 0; i < numAudioTracks; ++i)
            if (audioTracks[i].loaded)
                return true;
        for (size_t m = 0; m < numMidiTracks; ++m)
            if (midiTracks[m].loaded)
                return true;
        return false;
    }

    size_t estimateMemoryBytes() const noexcept
    {
        size_t totalBytes = 4096;
        for (size_t i = 0; i < numAudioTracks && i < audioTracks.size(); ++i)
        {
            const auto& tr = audioTracks[i];
            if (!tr.loaded)
                continue;
            totalBytes += static_cast<size_t>(tr.buffer.getNumChannels())
                        * static_cast<size_t>(tr.buffer.getNumSamples())
                        * sizeof(float);
            totalBytes += (tr.overviewPeaksL.size() + tr.overviewPeaksR.size()) * sizeof(float);
        }
        for (size_t m = 0; m < numMidiTracks && m < midiTracks.size(); ++m)
        {
            if (midiTracks[m].loaded)
                totalBytes += midiTracks[m].events.size() * sizeof(TimedMidiEvent);
        }
        totalBytes += waveformPeaks.size() * sizeof(float);
        return totalBytes;
    }
};

} // namespace stage
