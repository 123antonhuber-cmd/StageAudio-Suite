#pragma once

#include "TrackTypes.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace stage
{

/**
 * Echtzeit-sicherer, hochpräziser Mehrspur-MIDI-Output-Dispatcher (bis zu kMaxMidiTrackSlots).
 */
class MidiOutputDispatcher : private juce::Thread
{
public:
    struct PortOption
    {
        juce::String identifier;
        juce::String displayName;
        bool isVirtual { false };
    };

    struct OutputWatchdogReport
    {
        bool anyConfiguredPortMissing { false };
        juce::StringArray missingPortLabels;
        juce::StringArray disconnectedPortNames;
        juce::StringArray reconnectedPortNames;
    };

    using TestSinkCallback = std::function<void(size_t trackIndex, const juce::MidiMessage& msg, double sentTimeMs)>;

    MidiOutputDispatcher();
    ~MidiOutputDispatcher() override;

    void startDispatcher();
    void stopDispatcher();

    void setMidiTrackDefinitions(const std::vector<MidiTrackDefinition>& defs);

    std::vector<PortOption> getAvailableOutputPorts() const;
    bool setTrackOutputPort(size_t trackIndex, const juce::String& portIdentifier);
    juce::String getTrackOutputPort(size_t trackIndex) const;
    OutputWatchdogReport checkAndReconnectOutputs();
    OutputWatchdogReport checkAndReconnectOutputsWithAvailable(const juce::Array<juce::MidiDeviceInfo>& availableDevices,
                                                               bool allowHardwareOpen = true);

    // 0 = Original-Kanal aus der .mid-Datei, 1..16 = erzwungener MIDI-Kanal
    void setTrackChannelOverride(size_t trackIndex, int channelZeroOr1To16) noexcept;
    int getTrackChannelOverride(size_t trackIndex) const noexcept;

    void triggerManualPanic() noexcept;
    void setOutputSuppressed(bool suppressed) noexcept;
    bool isOutputSuppressed() const noexcept { return outputSuppressedAtom.load(std::memory_order_acquire); }

    // --- Echtzeit-Schnittstelle (100% lock-free & allokationsfrei für Audio-Thread) ---
    void enqueueFromAudioThread(uint8_t trackIndex,
                                const uint8_t* bytes,
                                uint8_t size,
                                double targetHiResMs,
                                uint64_t generation) noexcept;

    void enqueueScheduledAllNotesOffFromAudioThread(double targetHiResMs,
                                                    uint64_t generation) noexcept;

    void requestStopAndAllNotesOffFromAudioThread(uint64_t newGeneration) noexcept;
    void resetCountersForNewStart(uint64_t newGeneration) noexcept;

    // --- Lock-freie Telemetrie ---
    float consumeActivityPulse(size_t trackIndex) noexcept;
    uint32_t getSentEventCount(size_t trackIndex) const noexcept;
    uint32_t getLastPackedMessage(size_t trackIndex) const noexcept;
    static juce::String formatPackedMessage(uint32_t packed);

    void setTestSink(TestSinkCallback callback);

    static constexpr const char* kVirtualPortPrefix = "virtual:";

private:
    struct QueuedItem
    {
        double targetHiResMs { 0.0 };
        uint64_t generation { 0 };
        uint8_t trackIndex { 0 };
        uint8_t size { 0 };
        uint8_t bytes[3] { 0, 0, 0 };
    };

    void run() override;
    void drainFifoIntoPending();
    void dispatchDueEvents(double nowMs, uint64_t currentGen);
    void sendSingleEvent(const QueuedItem& item, double nowMs);
    void performAllNotesOffAndCleanup(double nowMs);
    void sendRawToTrackPort(size_t trackIndex, const juce::MidiMessage& msg, double nowMs);
    void rebuildSharedDevicePoolLocked();

    static uint32_t packMidiBytes(const uint8_t* bytes, uint8_t size) noexcept;

    static constexpr int kFifoCapacity = 8192;
    juce::AbstractFifo abstractFifo { kFifoCapacity };
    std::array<QueuedItem, kFifoCapacity> fifoStorage {};

    std::atomic<uint64_t> activeGeneration { 1 };
    std::atomic<bool> panicRequested { false };
    std::atomic<bool> outputSuppressedAtom { false };

    std::array<std::atomic<int>, kMaxMidiTrackSlots> channelOverrides {};
    std::array<std::atomic<float>, kMaxMidiTrackSlots> activityPulses {};
    std::array<std::atomic<uint32_t>, kMaxMidiTrackSlots> sentEventCounts {};
    std::array<std::atomic<uint32_t>, kMaxMidiTrackSlots> lastPackedMessages {};

    mutable juce::CriticalSection deviceLock;
    std::vector<MidiTrackDefinition> trackDefinitions;
    std::array<juce::String, kMaxMidiTrackSlots> assignedPortIds;
    std::map<juce::String, juce::String> knownPortNames;
    std::map<juce::String, std::shared_ptr<juce::MidiOutput>> openDevicesById;
    TestSinkCallback testSink;

    std::vector<QueuedItem> pendingEvents;
    std::array<std::array<std::array<bool, 128>, 16>, kMaxMidiTrackSlots> activeNotes {};
    std::array<std::array<bool, 16>, kMaxMidiTrackSlots> touchedChannels {};
};

} // namespace stage
