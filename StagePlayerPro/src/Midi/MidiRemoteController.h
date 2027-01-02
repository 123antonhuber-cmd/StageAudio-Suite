#pragma once

#include "Engine/StageEngine.h"
#include "Library/SongLibraryManager.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace stage
{

enum class MidiLearnTarget : int
{
    None               = 0,
    StartStopToggle    = 3,
    StartStopToggle2   = 8,
    HavarieMuteToggle  = 4,
    NextSong           = 5,
    PrevSong           = 6,
    CurrentSongTrigger = 7
};

class MidiRemoteController : public juce::MidiInputCallback,
                             private juce::AsyncUpdater
{
public:
    static constexpr double kStartDoubleTriggerWindowMs = 5000.0;
    static constexpr double kStopDoubleTriggerWindowMs  = 5000.0;
    static constexpr double kTriggerDebounceMs          = 250.0;

    struct InputPortOption
    {
        juce::String identifier;
        juce::String displayName;
    };

    MidiRemoteController(StageEngine& engineRef, SongLibraryManager& libraryRef);
    ~MidiRemoteController() override;

    std::vector<InputPortOption> getAvailableInputPorts() const;
    void applyConfig(const MidiRemoteConfig& newConfig);
    MidiRemoteConfig getConfig() const;

    // --- Doppel-Trigger-Stopp-Status (5-Sekunden-Fenster) ---
    enum class StopArmSource : int
    {
        Midi = 0,
        StopButton = 1,
        Keyboard = 2,
        Osc = 3
    };

    double getStartArmedRemainingSeconds() const noexcept;
    bool isStartArmed() const noexcept { return getStartArmedRemainingSeconds() > 0.0; }
    void resetStartArmState() noexcept;
    void triggerDoubleStartOnly(const juce::String& sourceLabel);

    double getStopArmedRemainingSeconds() const noexcept;
    bool isStopArmed() const noexcept { return getStopArmedRemainingSeconds() > 0.0; }
    StopArmSource getStopArmSource() const noexcept { return stopArmSourceAtom.load(std::memory_order_acquire); }
    void resetStopArmState() noexcept;
    void triggerDoubleStopToggle(StopArmSource source, const juce::String& sourceLabel);
    void triggerDoubleStopOnly(StopArmSource source, const juce::String& sourceLabel);

    // Deterministische Zeitquelle für Unit-Tests (< 0.0 = echte Systemuhr)
    void setTestClockMs(double clockMs) noexcept { testClockOverrideMs.store(clockMs, std::memory_order_release); }

    void setHavarieTrackIndex(int index) noexcept { havarieTrackIndexAtom.store(index, std::memory_order_relaxed); }

    // --- MIDI Learn ---
    void armMidiLearn(MidiLearnTarget target);
    void cancelMidiLearn() noexcept;
    MidiLearnTarget getArmedLearnTarget() const noexcept { return armedTargetAtom.load(std::memory_order_acquire); }

    // --- Verarbeitung (aus Hardware-MIDI-In oder direkt aus Unit-Tests aufrufbar) ---
    void processIncomingMidi(const juce::MidiMessage& message,
                             bool allowTransport = true,
                             bool allowSongSelect = true);

    // Synchrone Verarbeitung ausstehender Async-Events (für deterministische Unit-Tests)
    void flushPendingAsyncRequests();

    // --- Telemetrie für UI & Web-App ---
    float consumeMidiInActivityPulse() noexcept { return activityPulseAtom.exchange(0.0f, std::memory_order_relaxed); }
    juce::String getLastReceivedDescription() const;

    // --- Bühnentest: MIDI-In Live-Monitor & Dry-Run-Modus ---
    struct MidiInLogEntry
    {
        int64_t timestampMs { 0 };
        juce::String portName;
        juce::String rawMessageText;
        juce::String resolvedActionText;
        bool matchedAction { false };
        bool dryRunBlocked { false };
    };

    void setDryRunMonitorMode(bool enabled) noexcept;
    bool isDryRunMonitorMode() const noexcept { return dryRunMonitorAtom.load(std::memory_order_acquire); }
    std::vector<MidiInLogEntry> getRecentInputLog() const;
    void clearInputLog();
    int getOpenInputCount() const;
    juce::StringArray getOpenInputNames() const;
    void rescanAndReopenInputs();

    struct InputWatchdogReport
    {
        bool anyConfiguredPortMissing { false };
        juce::StringArray missingPortLabels;
        juce::StringArray disconnectedPortNames;
        juce::StringArray reconnectedPortNames;
    };

    InputWatchdogReport checkAndReconnectInputs();
    InputWatchdogReport checkAndReconnectInputsWithAvailable(const juce::Array<juce::MidiDeviceInfo>& availableDevices,
                                                             bool allowHardwareOpen = true);

    // --- Callbacks auf dem Message-Thread ---
    std::function<void(int oneBasedNumber, bool targetPlaylist)> onRequestSelectSongByNumber;
    std::function<void(const juce::String& folderName)> onRequestSelectSongByFolder;
    std::function<void(int deltaStep)> onRequestStepSong;
    std::function<void(MidiLearnTarget target, const MidiTriggerBinding& learned)> onMidiLearned;
    std::function<void()> onHavarieMuteToggled;
    std::function<void(const juce::String& portName,
                       const juce::String& rawMessageText,
                       const juce::String& actionText,
                       bool dryRunBlocked)> onMatchedMidiAction;

    void handleIncomingMidiMessage(juce::MidiInput* source, const juce::MidiMessage& message) override;

private:
    void handleAsyncUpdate() override;
    void reopenInputDevicesLocked();
    double getNowMs() const noexcept;
    void processIncomingMidiInternal(const juce::MidiMessage& message,
                                     bool allowTransport,
                                     bool allowSongSelect,
                                     const juce::String& sourcePortName);
    void appendInputLogEntry(const juce::String& portName,
                             const juce::String& rawMessageText,
                             const juce::String& resolvedActionText,
                             bool matchedAction,
                             bool dryRunBlocked);

    StageEngine& engine;
    SongLibraryManager& library;

    struct OpenedMidiInput
    {
        juce::String identifier;
        juce::String displayName;
        std::unique_ptr<juce::MidiInput> device;
        bool allowTransport { true };
        bool allowSongSelect { true };
    };

    mutable juce::CriticalSection configLock;
    MidiRemoteConfig config;
    std::vector<OpenedMidiInput> openInputs;
    std::map<juce::String, juce::String> knownInputPortNames;

    std::atomic<int> havarieTrackIndexAtom { static_cast<int>(BuiltInAudioTrack::Havarie) };
    std::atomic<MidiLearnTarget> armedTargetAtom { MidiLearnTarget::None };

    // 5-Sekunden-Doppeltrigger-Start/Stopp & 250-ms-Prellschutz (lock-frei)
    std::atomic<double> startArmedUntilMsAtom { 0.0 };
    std::atomic<double> startDebounceUntilMsAtom { 0.0 };
    std::atomic<double> stopArmedUntilMsAtom { 0.0 };
    std::atomic<uint64_t> stopArmedStartGenAtom { 0 };
    std::atomic<StopArmSource> stopArmSourceAtom { StopArmSource::Midi };
    std::atomic<double> triggerDebounceUntilMsAtom { 0.0 };
    std::atomic<double> testClockOverrideMs { -1.0 };

    // Bank-Status pro MIDI-Kanal (0..15)
    std::array<std::atomic<int>, 16> channelBankValue {};
    std::array<std::atomic<int>, 16> channelPcBankMsb {};
    std::array<std::atomic<int>, 16> channelPcBankLsb {};

    std::atomic<double> havarieDebounceUntilMsAtom { 0.0 };

    // Lock-freie Telemetrie
    std::atomic<float> activityPulseAtom { 0.0f };
    std::atomic<uint32_t> lastReceivedPackedAtom { 0 };
    std::atomic<bool> dryRunMonitorAtom { false };

    mutable juce::CriticalSection inputLogLock;
    std::vector<MidiInLogEntry> inputLogEntries;
    static constexpr size_t kMaxInputLogEntries = 64;

    // Async-Übergabe an den UI/Message-Thread für Songwechsel & Learn-Abschluss
    juce::CriticalSection pendingActionLock;
    int pendingSongNumber { -1 };
    bool pendingSongTargetPlaylist { false };
    juce::String pendingSongFolder;
    int pendingStepDelta { 0 };
    bool hasLearnedResult { false };
    MidiLearnTarget learnedTarget { MidiLearnTarget::None };
    MidiTriggerBinding learnedBinding;
};

} // namespace stage
