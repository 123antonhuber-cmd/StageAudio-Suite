#pragma once

#include "Audio/RecTapSharedMemory.h"
#include "MidiOutputDispatcher.h"
#include "SongData.h"
#include "TrackTypes.h"
#include "WsolaTimeStretcher.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace stage
{

class StageEngine : public juce::AudioIODeviceCallback
{
public:
    StageEngine();
    ~StageEngine() override;

    void configureTrackDefinitions(const std::vector<AudioTrackDefinition>& audioDefs,
                                   const std::vector<MidiTrackDefinition>& midiDefs);
    size_t getActiveAudioTrackCount() const noexcept { return activeAudioCountAtom.load(std::memory_order_relaxed); }
    size_t getActiveMidiTrackCount() const noexcept  { return activeMidiCountAtom.load(std::memory_order_relaxed); }

    // --- Song-Verwaltung (nur vom UI-/Loader-Thread aufrufen) ---
    void setSong(std::shared_ptr<const SongData> newSong, int overrideProgramNumber = -1);
    void setSong(std::unique_ptr<SongData> newSong);
    const SongData* getCurrentSong() const noexcept { return ownedSong.get(); }
    int getCurrentProgramNumber() const noexcept { return displayProgramNumberAtom.load(std::memory_order_relaxed); }
    void reclaimRetiredSongs();

    // --- Pro-Song Abspielrate (ohne Pitch-Shift) & Start-/End-Cues ---
    void setPlaybackSpeed(double speedRatio) noexcept;
    double getPlaybackSpeed() const noexcept { return playbackSpeedAtom.load(std::memory_order_relaxed); }

    void setStartCue(bool enabled, double positionSeconds) noexcept;
    bool isStartCueEnabled() const noexcept { return startCueEnabledAtom.load(std::memory_order_relaxed); }
    double getStartCueSeconds() const noexcept { return startCueSecAtom.load(std::memory_order_relaxed); }

    void setEndCue(bool enabled, double positionSeconds) noexcept;
    bool isEndCueEnabled() const noexcept { return endCueEnabledAtom.load(std::memory_order_relaxed); }
    double getEndCueSeconds() const noexcept { return endCueSecAtom.load(std::memory_order_relaxed); }

    double getEffectiveStartSeconds() const noexcept;
    double getEffectiveEndSeconds() const noexcept;

    // --- Transport-Steuerung (lock-frei) ---
    void startPlayback() noexcept;
    void stopPlayback() noexcept;
    void toggleStartStop() noexcept;
    void startPlayback(const juce::String& sourceLabel);
    void stopPlayback(const juce::String& sourceLabel);
    void toggleStartStop(const juce::String& sourceLabel);
    void setLastTransportCommandSource(bool isStart, const juce::String& sourceLabel);
    juce::String consumeLastTransportCommandSource(bool isStart);
    void seekToSeconds(double seconds) noexcept;

    bool isPlaying() const noexcept { return playingStateAtom.load(std::memory_order_acquire); }
    uint64_t getPlaybackStartGeneration() const noexcept { return pendingStartSeq.load(std::memory_order_acquire); }
    double getCurrentPositionSeconds() const noexcept;
    double getTotalDurationSeconds() const noexcept;
    double getDeviceSampleRate() const noexcept { return sampleRateAtom.load(std::memory_order_relaxed); }
    int getDeviceBufferSize() const noexcept { return bufferSizeAtom.load(std::memory_order_relaxed); }
    int getAvailablePhysicalOutputCount() const noexcept { return numPhysicalOutputsAtom.load(std::memory_order_relaxed); }

    // --- Audio-Routing, Lautstärke (dB), Mute, Solo & Level-Metering ---
    void setAudioTrackOutputChannel(size_t trackIndex, int firstChannelIndex) noexcept;
    int getAudioTrackOutputChannel(size_t trackIndex) const noexcept;

    // Lautstärke in dB (-60.0 dB = Stumm/-inf .. +6.0 dB, Standard 0.0 dB)
    void setAudioTrackGainDb(size_t trackIndex, float gainDb) noexcept;
    float getAudioTrackGainDb(size_t trackIndex) const noexcept;

    // Pro-Song Spur-Trim in dB (additiv zum globalen Fader, -12.0 dB .. +12.0 dB, Standard 0.0 dB)
    void setAudioTrackSongTrimDb(size_t trackIndex, float trimDb) noexcept;
    float getAudioTrackSongTrimDb(size_t trackIndex) const noexcept;
    void resetAllAudioTrackSongTrims() noexcept;
    float getAudioTrackEffectiveGainDb(size_t trackIndex) const noexcept;

    // Bühnentest: 1-kHz-Pilotton pro Audiospur (nur aktiv, wenn Wiedergabe gestoppt ist)
    void startTrackPilotTone(int trackIndex, float levelDb = -18.0f) noexcept;
    void stopTrackPilotTone() noexcept;
    int getActivePilotToneTrackIndex() const noexcept;
    float getPilotToneLevelDb() const noexcept;

    // Redundanz (Paket C): Globaler Standby-Mute & dauerhafter Life-Sign-Ausgang (Hardware-Switcher)
    void setGlobalOutputSuppressed(bool suppressed) noexcept;
    bool isGlobalOutputSuppressed() const noexcept { return globalOutputSuppressedAtom.load(std::memory_order_acquire); }

    void configureLifeSignOutput(bool enabled,
                                 int physicalChannelZeroBased,
                                 float levelDb = -12.0f,
                                 float freqHz = 1000.0f) noexcept;
    bool isLifeSignEnabled() const noexcept { return lifeSignEnabledAtom.load(std::memory_order_acquire); }
    int getLifeSignOutputChannel() const noexcept { return lifeSignChannelAtom.load(std::memory_order_acquire); }
    float getLifeSignLevelDb() const noexcept { return lifeSignLevelDbAtom.load(std::memory_order_acquire); }
    bool isLifeSignCurrentlyEmitting() const noexcept { return lifeSignEmittingAtom.load(std::memory_order_acquire); }

    void setAudioTrackMuted(size_t trackIndex, bool shouldMute) noexcept;
    bool isAudioTrackMuted(size_t trackIndex) const noexcept;

    void setAudioTrackSoloed(size_t trackIndex, bool shouldSolo) noexcept;
    bool isAudioTrackSoloed(size_t trackIndex) const noexcept;

    struct StereoMeterLevels
    {
        float left { 0.0f };
        float right { 0.0f };
    };

    StereoMeterLevels consumeAudioTrackPeakLevels(size_t trackIndex) noexcept;

    MidiOutputDispatcher& getMidiDispatcher() noexcept { return midiDispatcher; }
    const MidiOutputDispatcher& getMidiDispatcher() const noexcept { return midiDispatcher; }

    uint64_t getAutoStopCounter() const noexcept { return autoStopCountAtom.load(std::memory_order_relaxed); }
    bool isAudioDeviceRunning() const noexcept { return deviceRunningAtom.load(std::memory_order_acquire); }
    uint64_t getAudioDeviceDropStopCounter() const noexcept { return audioDeviceDropStopCounterAtom.load(std::memory_order_acquire); }

    // --- Ausgangsschutz (Soft-Limiter) & Echtzeit-Diagnose (Paket B) ---
    struct AudioDiagnosticsSnapshot
    {
        float cpuLoadPercent { 0.0f };
        float peakCpuLoadPercent { 0.0f };
        uint64_t xrunCount { 0 };
        uint64_t clipSampleCount { 0 };
        float lastGainReductionDb { 0.0f };
        float masterPeakLinear { 0.0f };
        bool limiterActiveNow { false };
        bool clipLatched { false };
        bool softLimiterEnabled { true };
        double msSinceLastCallback { 0.0 };
    };

    void setOutputSoftLimiterEnabled(bool enabled) noexcept;
    bool isOutputSoftLimiterEnabled() const noexcept { return outputSoftLimiterEnabledAtom.load(std::memory_order_acquire); }
    AudioDiagnosticsSnapshot consumeAudioDiagnostics() noexcept;
    void resetAudioDiagnosticsCounters() noexcept;
    double getMillisecondsSinceLastAudioCallback() const noexcept;

    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;

    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    void prepareForHeadlessTest(double sampleRate, int bufferSize, int numPhysicalOutputs);

    // --- StageRec Multitrack-ASIO-Bridge (Shared Memory Tap) ---
    static constexpr int kMaxRecTapChannels = RecTapSharedLayout::kMaxChannels;
    bool setRecTapBridgeEnabled(bool enabled, const wchar_t* customMappingName = kRecTapDefaultMappingName);
    bool isRecTapBridgeEnabled() const noexcept { return recTapEnabledAtom.load(std::memory_order_acquire); }
    void updateRecTapMetadata(bool liveLockActive,
                              const juce::String& folderName,
                              const juce::String& songTitle);
    int getActiveInputChannelCount() const noexcept { return numPhysicalInputsAtom.load(std::memory_order_relaxed); }

    static constexpr float kMinGainDb = -60.0f;
    static constexpr float kMaxGainDb = 6.0f;
    static constexpr float kMinSongTrimDb = -12.0f;
    static constexpr float kMaxSongTrimDb = 12.0f;
    static constexpr float kSoftLimitThreshold = 0.91201f; // -0.8 dBFS
    static constexpr float kSoftLimitCeiling   = 0.98855f; // -0.1 dBFS

private:
    static float interpolateHermite4pt(const float* data, int numSamples, double pos) noexcept;
    static void updateAtomicMax(std::atomic<float>& atom, float candidate) noexcept;
    void advanceMidiCursorsToTime(const SongData& song, double timeSeconds) noexcept;
    void resetAllStretchers() noexcept;
    void updateAudioTrackEffectiveGainLinear(size_t trackIndex) noexcept;
    void applyOutputProtectionAndDiagnostics(float* const* outputChannelData,
                                             int numOutputChannels,
                                             int numSamples) noexcept;
    void finishCallbackTiming(int64_t cbStartTicks, int numSamples, double currentSampleRate) noexcept;

    MidiOutputDispatcher midiDispatcher;

    struct RetiredSongEntry
    {
        std::shared_ptr<const SongData> song;
        uint64_t requiredExitCount { 0 };
    };

    std::shared_ptr<const SongData> ownedSong;
    std::vector<RetiredSongEntry> retiredSongs;
    std::atomic<const SongData*> activeSongAtom { nullptr };
    std::atomic<int> displayProgramNumberAtom { 1 };
    std::atomic<bool> deviceRunningAtom { false };
    std::atomic<uint64_t> audioDeviceDropStopCounterAtom { 0 };
    std::atomic<uint64_t> callbackEnterCount { 0 };
    std::atomic<uint64_t> callbackExitCount { 0 };

    std::atomic<size_t> activeAudioCountAtom { kDefaultAudioTracks };
    std::atomic<size_t> activeMidiCountAtom  { kDefaultMidiTracks };

    std::atomic<double> playbackSpeedAtom { 1.0 };
    std::atomic<bool>   startCueEnabledAtom { false };
    std::atomic<double> startCueSecAtom { 0.0 };
    std::atomic<bool>   endCueEnabledAtom { false };
    std::atomic<double> endCueSecAtom { 0.0 };

    std::atomic<uint32_t> pendingStartSeq { 0 };
    std::atomic<uint32_t> pendingStopSeq { 0 };
    std::atomic<uint32_t> pendingSeekSeq { 0 };
    std::atomic<double> pendingSeekSecondsAtom { 0.0 };

    uint32_t handledStartSeq { 0 };
    uint32_t handledStopSeq { 0 };
    uint32_t handledSeekSeq { 0 };

    bool rtIsPlaying { false };
    double rtMusicalSamplePos { 0.0 };
    uint64_t rtPlayGeneration { 1 };
    bool rtWasStretching { false };
    std::array<size_t, kMaxMidiTrackSlots> rtMidiCursors {};
    std::array<float, kMaxAudioTrackSlots> rtCurrentTrackGain {};
    std::array<WsolaTrackStretcher, kMaxAudioTrackSlots> rtStretchers;

    std::atomic<bool> playingStateAtom { false };
    std::atomic<double> musicalPosSamplesAtom { 0.0 };
    std::atomic<double> sampleRateAtom { 48000.0 };
    std::atomic<int> bufferSizeAtom { 256 };
    std::atomic<int> numPhysicalOutputsAtom { 2 };
    std::atomic<uint64_t> autoStopCountAtom { 0 };

    std::array<std::atomic<int>,   kMaxAudioTrackSlots> audioTrackFirstOutCh {};
    std::array<std::atomic<bool>,  kMaxAudioTrackSlots> audioTrackStereoMode {};
    std::array<std::atomic<float>, kMaxAudioTrackSlots> audioTrackGainDbAtom {};
    std::array<std::atomic<float>, kMaxAudioTrackSlots> audioTrackSongTrimDbAtom {};
    std::array<std::atomic<float>, kMaxAudioTrackSlots> audioTrackGainLinearAtom {};
    std::array<std::atomic<bool>,  kMaxAudioTrackSlots> audioTrackMuted {};
    std::array<std::atomic<bool>,  kMaxAudioTrackSlots> audioTrackSoloed {};
    std::array<std::atomic<float>, kMaxAudioTrackSlots> meterPeakL {};
    std::array<std::atomic<float>, kMaxAudioTrackSlots> meterPeakR {};

    void renderPilotToneIfActive(float* const* outputChannelData,
                                 int numOutputChannels,
                                 int numSamples,
                                 double sampleRate) noexcept;
    void applyGlobalOutputSuppression(float* const* outputChannelData,
                                      int numOutputChannels,
                                      int numSamples,
                                      double sampleRate) noexcept;
    void renderLifeSignIfActive(float* const* outputChannelData,
                                int numOutputChannels,
                                int numSamples,
                                double sampleRate) noexcept;

    std::array<std::atomic<int>, kMaxPhysicalOutputs> physicalToActiveOutputMap {};
    std::array<int, kMaxRecTapChannels> rtPhysicalToActiveIn {};
    char rtAudioDeviceNameBuf[128] {};
    std::atomic<int> numPhysicalInputsAtom { 0 };
    std::atomic<bool> recTapEnabledAtom { false };
    RecTapProducer recTapProducer;

    std::atomic<int>   pilotToneTrackIndexAtom { -1 };
    std::atomic<float> pilotToneGainLinearAtom { 0.12589254f };
    std::atomic<float> pilotToneLevelDbAtom { -18.0f };
    double rtPilotPhaseRad { 0.0 };
    float  rtPilotCurrentGain { 0.0f };
    int    rtPilotLastTrack { -1 };

    std::atomic<bool>  globalOutputSuppressedAtom { false };
    float              rtGlobalOutputGain { 1.0f };

    std::atomic<bool>  lifeSignEnabledAtom { false };
    std::atomic<int>   lifeSignChannelAtom { -1 };
    std::atomic<float> lifeSignGainLinearAtom { 0.2511886f };
    std::atomic<float> lifeSignLevelDbAtom { -12.0f };
    std::atomic<float> lifeSignFreqHzAtom { 1000.0f };
    std::atomic<bool>  lifeSignEmittingAtom { false };
    double rtLifeSignPhaseRad { 0.0 };
    float  rtLifeSignCurrentGain { 0.0f };
    int    rtLifeSignLastChannel { -1 };

    // Echtzeit-Diagnose & Soft-Limiter-Zustand
    std::atomic<bool> outputSoftLimiterEnabledAtom { true };
    std::atomic<float> cpuLoadPercentAtom { 0.0f };
    std::atomic<float> peakCpuLoadPercentAtom { 0.0f };
    std::atomic<uint64_t> xrunCountAtom { 0 };
    std::atomic<uint64_t> clipSampleCountAtom { 0 };
    std::atomic<float> maxGainReductionDbAtom { 0.0f };
    std::atomic<float> masterPeakLinearAtom { 0.0f };
    std::atomic<bool> limiterActivePulseAtom { false };
    std::atomic<bool> clipLatchedAtom { false };
    std::atomic<int64_t> lastCallbackTicksAtom { 0 };

    bool rtHeadlessTestMode { false };
    bool rtMmcssAttempted { false };
    int64_t rtPrevCallbackStartTicks { 0 };
    uint32_t rtWarmupCallbacks { 0 };
    float rtSmoothedCpuPct { 0.0f };

    // Nur außerhalb des Audio-Threads genutzt (für Show-Log-Quellangabe)
    mutable std::mutex transportSourceMutex;
    juce::String lastStartSourceLabel;
    juce::String lastStopSourceLabel;
};

} // namespace stage
