#pragma once

#include "RecTapSharedMemory.h"
#include "RecTypes.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace stagerec
{

struct SessionMarker
{
    double timeSeconds { 0.0 };
    juce::String label;
};

struct BridgeLiveStatus
{
    bool connected { false };
    bool producerAlive { false };
    bool stagePlayerPlaying { false };
    bool stagePlayerLiveLock { false };
    double sampleRate { 48000.0 };
    int activeInputCount { 0 };
    juce::String songFolder;
    juce::String songTitle;
    juce::String audioDeviceName;
};

struct RecorderStatusSnapshot
{
    bool recording { false };
    bool postRollActive { false };
    double postRollRemainingSec { 0.0 };
    double recordedSeconds { 0.0 };
    uint64_t recordedFrames { 0 };
    uint64_t writtenBytes { 0 };
    uint64_t droppedFrames { 0 };
    uint64_t freeDiskBytes { 0 };
    double sampleRate { 48000.0 };
    juce::File sessionFolder;
    juce::String sessionTitle;
    size_t markerCount { 0 };
};

class MultitrackRecorderEngine : public juce::AudioIODeviceCallback
{
public:
    MultitrackRecorderEngine();
    ~MultitrackRecorderEngine() override;

    void setBridgeMappingName(const wchar_t* customName);
    void applyProfile(const RecProfile& profile);

    void startInputPump();
    void stopInputPump();

    bool startRecording(const juce::File& rootDir,
                        const juce::String& sessionBaseName,
                        bool songSyncAuto = false,
                        const juce::String& songKey = {});
    juce::File stopRecording();

    void addMarker(const juce::String& label);
    void tickAutomation(int64_t nowMs);
    void tickSongSync(bool stagePlayerPlaying,
                      const juce::String& songFolder,
                      const juce::String& songTitle,
                      int64_t nowMs);

    void pushTestFrames(const float* interleaved48Ch, int numFrames, double sampleRate);

    BridgeLiveStatus getBridgeStatus() const;
    RecorderStatusSnapshot getRecorderStatus() const;

    std::array<float, kMaxUsbChannels> consumePeakLevelsAndClips(std::array<bool, kMaxUsbChannels>& outClips);
    void resetClipLatches();

    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    struct WriterSlot
    {
        RecTrackDef trackDef;
        int channelCount { 1 };
        int polyChannelOffset { -1 };
        juce::String fileLeftName;
        juce::String fileRightName;
        std::unique_ptr<juce::AudioFormatWriter> writerL;
        std::unique_ptr<juce::AudioFormatWriter> writerR;
    };

    void bridgePumpLoop();
    void diskWriterLoop();
    void handleIncomingFrames(const float* interleaved48Ch, int numFrames, double sampleRate);
    void resizePreRollBufferLocked(double sampleRate, int preRollSec);
    void pushFramesToPreRollLocked(const float* interleaved48Ch, int numFrames);
    void writeSessionJsonLocked(bool isFinal) const;
    static juce::File makeUniqueSessionFolder(const juce::File& dateDir, const juce::String& baseName);

    juce::AudioFormatManager formatManager;

    std::wstring bridgeMappingName { stage::kRecTapDefaultMappingName };
    stage::RecTapConsumer tapConsumer;

    std::atomic<bool> pumpRunning { false };
    std::thread bridgeThread;

    std::atomic<bool> writerThreadRunning { false };
    std::thread diskThread;

    mutable std::mutex profileMutex;
    RecProfile activeProfile;
    std::atomic<double> currentSampleRateAtom { 48000.0 };

    mutable std::mutex bridgeStatusMutex;
    BridgeLiveStatus lastBridgeStatus;

    std::mutex preRollMutex;
    std::vector<float> preRollRing; // preRollCapacityFrames * kMaxUsbChannels
    int preRollCapacityFrames { 0 };
    int preRollWriteCursor { 0 };
    int preRollValidFrames { 0 };
    double preRollSampleRate { 0.0 };
    std::vector<float> directScratchInterleaved;

    std::mutex diskQueueMutex;
    std::condition_variable diskCv;
    std::deque<std::vector<float>> diskQueue;
    uint64_t diskQueueFrames { 0 };
    static constexpr uint64_t kMaxDiskQueueFrames = 48000 * 6; // ~6 s FIFO Sicherheitsnetz

    std::mutex sessionMutex;
    std::atomic<bool> recordingAtom { false };
    bool polyMode { false };
    juce::String polyFileName;
    std::unique_ptr<juce::AudioFormatWriter> polyWriter;
    std::vector<WriterSlot> writerSlots;
    std::vector<juce::File> openOutputFiles;
    juce::File currentSessionFolder;
    juce::String currentSessionTitle;
    double sessionSampleRate { 48000.0 };
    RecOutputFormat sessionFormat { RecOutputFormat::Wav24Split };
    std::vector<SessionMarker> activeMarkers;
    bool markersDirty { false };
    int64_t lastPeriodicJsonSaveMs { 0 };

    // Scratch-Puffer exklusiv für diskWriterLoop
    std::vector<std::vector<float>> scratchChannelBufs;
    std::vector<const float*> scratchChannelPtrs;

    std::atomic<uint64_t> recordedFramesAtom { 0 };
    std::atomic<uint64_t> writtenBytesAtom { 0 };
    std::atomic<uint64_t> droppedFramesAtom { 0 };
    mutable std::atomic<uint64_t> cachedFreeDiskBytesAtom { 0 };
    mutable std::atomic<int64_t> lastFreeDiskCheckMsAtom { 0 };

    // Song-Sync / Marker-Automatik Zustand
    bool prevStagePlayerPlaying { false };
    juce::String prevContinuousSongKey;
    bool syncAutoRecordingActive { false };
    juce::String activeSyncSongFolder;
    bool postRollPending { false };
    int64_t postRollDeadlineMs { 0 };

    // Direct-ASIO Eingangs-Mapping (aus audioDeviceAboutToStart)
    std::array<int, kMaxUsbChannels> rtDirectInMap {};

    std::array<std::atomic<float>, kMaxUsbChannels> meterPeakLevels {};
    std::array<std::atomic<bool>, kMaxUsbChannels> clipLatches {};
};

} // namespace stagerec
