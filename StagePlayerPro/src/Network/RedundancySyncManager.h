#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>

namespace stage
{

enum class RedundancyRole : int
{
    Off = 0,
    Master = 1,
    Backup = 2
};

enum class BackupOutputMode : int
{
    DirectStandbyAutoTakeover = 0,
    DirectStandbyManualTakeover = 1,
    HardwareSwitcherParallel = 2
};

struct RedundancyConfig
{
    RedundancyRole role { RedundancyRole::Off };
    BackupOutputMode backupOutputMode { BackupOutputMode::DirectStandbyAutoTakeover };
    bool muteMidiInStandby { true };
    juce::String peerAddress { "255.255.255.255" };
    int syncPort { 45454 };
    int failoverTimeoutMs { 750 };
};

struct MasterSyncPayload
{
    juce::String eventKind { "hb" };
    bool playing { false };
    juce::String folderName;
    int programNumber { 1 };
    double positionSeconds { 0.0 };
    double playbackSpeed { 1.0 };
    bool hasStartCue { false };
    double startCueSeconds { 0.0 };
    bool hasEndCue { false };
    double endCueSeconds { 0.0 };
    bool masterAudioHealthy { true };
    bool takeoverRequested { false };
    bool reclaimMaster { false };
    uint64_t reclaimId { 0 };
    std::map<juce::String, float> trackGainTrimDb;
};

struct BackupSyncPayload
{
    bool valid { false };
    bool takenOver { false };
    bool manualTakeover { false };
    bool handbackToMaster { false };
    juce::String folderName;
    int programNumber { 1 };
    bool playing { false };
    double positionSeconds { 0.0 };
    double playbackSpeed { 1.0 };
    bool hasStartCue { false };
    double startCueSeconds { 0.0 };
    bool hasEndCue { false };
    double endCueSeconds { 0.0 };
    std::map<juce::String, float> trackGainTrimDb;
    int64_t receivedAtMs { 0 };
};

struct RedundancyStatusSnapshot
{
    RedundancyRole role { RedundancyRole::Off };
    BackupOutputMode backupOutputMode { BackupOutputMode::DirectStandbyAutoTakeover };
    bool networkRunning { false };
    bool peerConnected { false };
    juce::String peerIpAddress;
    double lastPeerPacketAgeMs { 0.0 };
    double maxObservedPeerGapMs { 0.0 };
    bool usingDirectUnicast { false };
    juce::String peerLoadedFolder;
    bool peerPlaying { false };
    bool backupHasTakenOver { false };
    bool backupFailoverAlertPending { false };
    bool masterYieldedToBackup { false };
    bool masterAudioHealthy { true };
    uint64_t packetsSent { 0 };
    uint64_t packetsReceived { 0 };
    juce::String lastTakeoverReason;
    juce::String statusSummary { "Aus" };
};

class RedundancySyncManager : private juce::Thread
{
public:
    RedundancySyncManager();
    ~RedundancySyncManager() override;

    void applyConfig(const RedundancyConfig& newConfig);
    RedundancyConfig getConfig() const;
    void stop();

    void sendMasterState(const MasterSyncPayload& payload, bool criticalRepeat = false);
    void sendBackupStatus(const BackupSyncPayload& payload);
    void sendBackupStatus(const juce::String& currentFolderName, bool isPlaying);

    void triggerManualTakeover();
    void triggerManualTakeover(const BackupSyncPayload& payload);
    void returnBackupToStandby();
    void returnBackupToStandby(const BackupSyncPayload& payload);
    void reclaimMasterControl();
    void reclaimMasterControl(const MasterSyncPayload& freshMasterPayload);

    bool shouldSuppressAudioOutput() const noexcept;
    bool shouldSuppressMidiOutput() const noexcept;

    void tickWatchdog(int64_t nowMs = 0);
    RedundancyStatusSnapshot getStatusSnapshot() const;
    BackupSyncPayload getLatestPeerBackupState() const;

    static juce::String serializeMasterPayload(const MasterSyncPayload& payload, uint64_t sessionId, uint64_t seq);
    static juce::String serializeBackupStatus(const BackupSyncPayload& payload, uint64_t sessionId, uint64_t seq);
    static juce::String serializeBackupStatus(uint64_t sessionId,
                                              uint64_t seq,
                                              bool takenOver,
                                              const juce::String& folder,
                                              bool playing);
    void processIncomingPacketForTest(const juce::String& jsonText, const juce::String& senderIp, int64_t nowMs);
    void setDispatchOnMessageThread(bool useMessageThread) noexcept { dispatchOnMessageThread = useMessageThread; }
    void setNetworkThreadEnabledForTest(bool enabled) noexcept { networkThreadEnabled = enabled; }
    static int64_t currentMonotonicMillis() noexcept;

    std::function<void(const MasterSyncPayload& payload)> onMasterStateReceived;
    std::function<void(const BackupSyncPayload& payload)> onBackupStateReceived;
    std::function<void(const BackupSyncPayload& payload)> onBackupHandbackRequested;
    std::function<void(const RedundancyStatusSnapshot& status)> onFailoverStateChanged;

private:
    void run() override;
    void handleIncomingPacket(const juce::String& jsonText, const juce::String& senderIp, int64_t nowMs);
    void sendRawJson(const juce::String& jsonText, bool criticalRepeat);
    void updateSuppressionAtomicsLocked();
    void dispatchCallback(std::function<void()> fn);
    RedundancyStatusSnapshot buildSnapshotLocked(int64_t nowMs) const;

    mutable std::mutex stateMutex;
    mutable std::mutex txMutex;
    RedundancyConfig config;
    std::unique_ptr<juce::DatagramSocket> socket;
    std::atomic<bool> running { false };
    bool dispatchOnMessageThread { true };
    bool networkThreadEnabled { true };

    uint64_t localSessionId { 0 };
    uint64_t txSequence { 0 };
    uint64_t lastPeerMasterSid { 0 };
    uint64_t lastPeerMasterSeq { 0 };
    uint64_t lastPeerBackupSid { 0 };
    uint64_t lastPeerBackupSeq { 0 };
    uint64_t packetsSent { 0 };
    uint64_t packetsReceived { 0 };

    bool peerEverSeen { false };
    int64_t lastPeerPacketMs { 0 };
    int64_t lastBroadcastDiscoveryMs { 0 };
    double maxObservedPeerGapMs { 0.0 };
    juce::String peerIpAddress;
    juce::String peerLoadedFolder;
    bool peerPlaying { false };
    bool peerMasterAudioHealthy { true };

    bool backupHasTakenOver { false };
    bool backupFailoverAlertPending { false };
    bool masterYieldedToBackup { false };
    bool reclaimPending { false };
    int64_t reclaimGraceUntilMs { 0 };
    uint64_t localReclaimId { 0 };
    uint64_t lastHandledReclaimId { 0 };
    bool handbackPending { false };
    int64_t handbackGraceUntilMs { 0 };
    bool manualTakeoverPending { false };
    int64_t manualTakeoverGraceUntilMs { 0 };
    juce::String lastTakeoverReason;

    bool hasCachedMasterPayload { false };
    MasterSyncPayload latestMasterPayload;
    int64_t lastMasterTxMs { 0 };
    BackupSyncPayload latestLocalBackupPayload;
    BackupSyncPayload latestPeerBackupState;

    std::atomic<bool> suppressAudioAtom { false };
    std::atomic<bool> suppressMidiAtom { false };
};

} // namespace stage
