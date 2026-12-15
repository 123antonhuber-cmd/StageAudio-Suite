#pragma once

#include "MultitrackRecorderEngine.h"
#include "RecTypes.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace stagerec
{

struct VscTrackInfo
{
    juce::String id;
    juce::String name;
    bool isStereo { false };
    int vscOutputChannel { -1 };
    int wingChannelNumber { 0 };
    bool muted { false };
    bool soloed { false };
    float gainDb { 0.0f };
    float peakL { 0.0f };
    float peakR { 0.0f };
};

class VirtualSoundcheckPlayer : public juce::AudioIODeviceCallback
{
public:
    VirtualSoundcheckPlayer();
    ~VirtualSoundcheckPlayer() override;

    bool loadSession(const juce::File& sessionFolderOrJson, juce::String* outError = nullptr);
    void closeSession();

    bool isSessionLoaded() const;
    juce::File getSessionFolder() const;
    juce::String getSessionName() const;
    double getSessionSampleRate() const noexcept { return sessionSampleRate; }
    double getTotalDurationSeconds() const noexcept { return totalDurationSeconds; }

    std::vector<VscTrackInfo> getTracksSnapshot() const;
    std::vector<SessionMarker> getMarkers() const;

    void play();
    void pause();
    void stop();
    void seekToSeconds(double seconds);

    bool isPlaying() const noexcept { return playingAtom.load(std::memory_order_acquire); }
    double getPositionSeconds() const noexcept;

    void setLoopEnabled(bool enabled) noexcept { loopEnabledAtom.store(enabled, std::memory_order_release); }
    bool isLoopEnabled() const noexcept { return loopEnabledAtom.load(std::memory_order_acquire); }
    void setLoopRangeSeconds(double startSec, double endSec) noexcept;
    double getLoopStartSeconds() const noexcept { return loopStartSecAtom.load(std::memory_order_acquire); }
    double getLoopEndSeconds() const noexcept { return loopEndSecAtom.load(std::memory_order_acquire); }

    void setTrackMuted(size_t trackIndex, bool muted);
    void setTrackSoloed(size_t trackIndex, bool soloed);
    void setTrackGainDb(size_t trackIndex, float gainDb);
    void setTrackOutputChannel(size_t trackIndex, int vscOutChannel0);

    // Falls ein aktualisiertes Profil-Routing nachträglich auf die aktuelle Session angewendet werden soll
    void applyTrackRoutingFromProfile(const RecProfile& profile);

    void prepareForHeadlessTest(double sampleRate, int bufferSize, int numPhysicalOutputs);
    void renderBlockForTest(float* const* outputChannelData, int numOutputChannels, int numSamples);

    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    struct ReaderEntry
    {
        juce::File file;
        std::unique_ptr<juce::AudioFormatReader> reader;
    };

    struct TrackPlaybackSlot
    {
        VscTrackInfo info;
        int readerLeftIdx { -1 };
        int channelLeftInReader { 0 };
        int readerRightIdx { -1 };
        int channelRightInReader { 1 };
        std::atomic<int> vscOutChAtom { -1 };
        std::atomic<bool> mutedAtom { false };
        std::atomic<bool> soloedAtom { false };
        std::atomic<float> gainDbAtom { 0.0f };
        std::atomic<float> gainLinAtom { 1.0f };
        std::atomic<float> meterPeakL { 0.0f };
        std::atomic<float> meterPeakR { 0.0f };
    };

    void renderInternal(float* const* outputChannelData, int numOutputChannels, int numSamples, bool synchronousRead);

    juce::AudioFormatManager formatManager;
    juce::TimeSliceThread diskReaderThread { "StageRec VSC Reader" };

    mutable std::mutex sessionMutex;
    juce::File currentSessionDir;
    juce::String currentSessionName;
    double sessionSampleRate { 48000.0 };
    double totalDurationSeconds { 0.0 };
    int64_t totalLengthSamples { 0 };
    std::vector<ReaderEntry> readers;
    std::vector<std::unique_ptr<TrackPlaybackSlot>> tracks;
    std::vector<SessionMarker> markers;

    // Vorallokierte Lese-/Scratch-Puffer pro Reader für Audio-Callback
    std::vector<juce::AudioBuffer<float>> readerScratchBuffers;
    std::vector<int*> readerChannelIntPtrs;

    std::atomic<bool> playingAtom { false };
    std::atomic<double> deviceSampleRateAtom { 48000.0 };
    std::atomic<int64_t> playheadSampleAtom { 0 };
    std::atomic<bool> loopEnabledAtom { false };
    std::atomic<double> loopStartSecAtom { 0.0 };
    std::atomic<double> loopEndSecAtom { 0.0 };

    std::array<int, kMaxUsbChannels> rtPhysicalToActiveOut {};
};

} // namespace stagerec
