#pragma once

#include "Library/SongLibraryManager.h"
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace stage
{

struct OscAllowedSender
{
    juce::String name;
    juce::String ipAddress;
};

struct OscRemoteConfig
{
    bool enabled { false };
    int listenPort { 9000 };
    bool allowTransport { true };
    bool targetActivePlaylist { false };
    bool ipFilterEnabled { false };
    juce::String activeSenderFilterIp; // leer = alle eingetragenen Geräte in allowedSenders; sonst genau diese IP
    std::vector<OscAllowedSender> allowedSenders;
};

struct OscRemoteStatus
{
    bool enabled { false };
    bool listening { false };
    int listenPort { 9000 };
    bool allowTransport { true };
    bool targetActivePlaylist { false };
    bool ipFilterEnabled { false };
    juce::String activeFilterSummary { "Alle" };
    juce::String lastExternalSenderIp;
    bool dryRun { false };
    uint64_t rxCount { 0 };
    uint64_t matchedCount { 0 };
    juce::String lastError;
    juce::String lastMessage;
};

struct OscLogEntry
{
    int64_t timestampMs { 0 };
    juce::String senderIp;
    juce::String senderName;
    juce::String address;
    juce::String argText;
    juce::String resolvedActionText;
    bool matchedAction { false };
    bool dryRunBlocked { false };
    bool filteredOut { false };
};

/**
 * Eingehender UDP-OSC-1.0-Empfänger (Zero-Dependency) für BandHelper u. a.
 * Unterstützt Unicast und Subnetz-Broadcast parallel zu MIDI.
 */
class OscRemoteServer : private juce::Thread
{
public:
    static constexpr double kHavarieDebounceMs = 250.0;
    static constexpr size_t kMaxLogEntries     = 64;

    explicit OscRemoteServer(SongLibraryManager& libraryRef);
    ~OscRemoteServer() override;

    void applyConfig(const OscRemoteConfig& newConfig);
    OscRemoteConfig getConfig() const;
    OscRemoteStatus getStatus() const;
    void stop();

    void setDryRunMonitorMode(bool enabled) noexcept;
    bool isDryRunMonitorMode() const noexcept { return dryRunMonitorAtom.load(std::memory_order_acquire); }
    std::vector<OscLogEntry> getRecentLog() const;
    void clearLog();
    float consumeActivityPulse() noexcept { return activityPulseAtom.exchange(0.0f, std::memory_order_relaxed); }

    juce::String resolveSenderDisplayName(const juce::String& senderIp) const;
    static juce::String normalizeIpAddress(const juce::String& rawIp);
    static juce::String buildFilterSummary(const OscRemoteConfig& cfg);

    void setDispatchOnMessageThread(bool useMessageThread) noexcept { dispatchOnMessageThread.store(useMessageThread, std::memory_order_release); }
    void setNetworkThreadEnabledForTest(bool enabled) noexcept { networkThreadEnabled = enabled; }
    void setTestClockMs(double clockMs) noexcept { testClockOverrideMs.store(clockMs, std::memory_order_release); }
    void processIncomingPacketForTest(const void* data, int size, const juce::String& senderIp = "127.0.0.1");

    // OSC-1.0-Encoder & UDP-Sender (für Unit-Tests & Dialog-Selbsttest)
    static juce::MemoryBlock buildOscMessageNoArg(const juce::String& address);
    static juce::MemoryBlock buildOscMessageInt(const juce::String& address, int32_t value);
    static juce::MemoryBlock buildOscMessageFloat(const juce::String& address, float value);
    static juce::MemoryBlock buildOscMessageString(const juce::String& address, const juce::String& value);
    static bool sendRawPacket(const juce::String& targetHost, int port, const juce::MemoryBlock& packet);

    // Callbacks (Message-Thread im Normalbetrieb, synchron wenn dispatchOnMessageThread == false)
    std::function<void(const juce::String& folderName)> onRequestSelectSongByFolder;
    std::function<void(int oneBasedNumber, bool targetPlaylist)> onRequestSelectSongByNumber;
    std::function<void(const juce::String& senderIp)> onRequestStartStopToggle;
    std::function<void(const juce::String& senderIp)> onRequestHavarieMuteToggle;
    std::function<void(const juce::String& query, const juce::String& senderIp)> onSongNotFound;
    std::function<void(const OscLogEntry& entry)> onOscLogEvent;

private:
    struct ParsedOscMessage
    {
        juce::String senderIp;
        juce::String address;
        char argType { '\0' };
        int32_t intVal { 0 };
        float floatVal { 0.0f };
        juce::String strVal;
    };

    void run() override;
    void parseAndDispatchPacket(const void* data, int size, const juce::String& senderIp, int depth);
    void dispatchParsedMessage(ParsedOscMessage msg);
    void handleParsedMessage(const ParsedOscMessage& msg);
    void handleSongIdSelection(const ParsedOscMessage& msg,
                               const juce::String& senderName,
                               int songId,
                               bool targetPlaylist,
                               bool dryRun);
    void appendLogEntry(const ParsedOscMessage& msg,
                        const juce::String& senderName,
                        const juce::String& resolvedActionText,
                        bool matchedAction,
                        bool dryRunBlocked,
                        bool filteredOut = false);
    double getNowMs() const noexcept;

    SongLibraryManager& library;
    std::shared_ptr<std::atomic<bool>> aliveToken;

    mutable std::mutex stateMutex;
    std::mutex socketMutex;
    OscRemoteConfig config;
    OscRemoteStatus status;
    std::unique_ptr<juce::DatagramSocket> socket;

    std::atomic<bool> running { false };
    std::atomic<bool> dispatchOnMessageThread { true };
    bool networkThreadEnabled { true };
    std::atomic<bool> dryRunMonitorAtom { false };
    std::atomic<float> activityPulseAtom { 0.0f };
    std::atomic<double> havarieDebounceUntilMsAtom { 0.0 };
    std::atomic<double> testClockOverrideMs { -1.0 };

    mutable std::mutex logMutex;
    std::vector<OscLogEntry> logEntries;
};

} // namespace stage
