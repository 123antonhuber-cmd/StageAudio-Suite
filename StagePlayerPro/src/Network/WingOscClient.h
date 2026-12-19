#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace stage
{

struct DiscoveredWingConsole
{
    juce::String ip;
    juce::String name;
    juce::String model;
    juce::String serial;
};

struct WingFxSlotInfo
{
    int slot { 0 };
    juce::String model;
    bool isDelay { false };
    juce::String recommendedDelayParam;
};

struct WingChannelInfo
{
    int channel { 0 };
    juce::String name;
};

struct WingOscStatus
{
    bool enabled { false };
    juce::String host { "192.168.1.50" };
    int port { 2223 };
    int delayFxSlot { 2 };
    juce::String delayParam { "time" };
    float busBoostDb { 4.0f };
    bool mg1Muted { false };
    bool mg2Muted { false };
    bool boostActive { false };
    bool micBoostAutoEnabled { false };
    float micBoostDb { 3.0f };
    std::array<int, 4> micBoostChannels { 1, 0, 0, 0 };
    bool micBoostActive { false };
    bool micBoostError { false };
    juce::String micBoostLastError;
    double lastDelayMs { 0.0 };
    uint64_t txCount { 0 };
    uint64_t rxCount { 0 };
    juce::String lastMessage;
};

/**
 * Direkter UDP-OSC-Client für Behringer WING / WING Rack (Standard UDP Port 2223).
 * Benötigt keine MIDI-Verbindung und keine externe Drittanbieter-Bibliothek.
 */
class WingOscClient
{
public:
    WingOscClient() = default;
    ~WingOscClient() = default;

    void configure(bool enabled,
                   const juce::String& host,
                   int port,
                   int delayFxSlot,
                   const juce::String& delayParam,
                   float busBoostDb);

    juce::String getDelayOscPath() const;
    WingOscStatus getStatus() const;

    bool sendDelayTimeMs(double delayMs);
    bool toggleMuteGroup(int groupIndex, bool* outNewMuted = nullptr);
    bool toggleBus1415Boost(bool* outBoostActive = nullptr);
    void resetSongAutomationStates() noexcept;
    void executeCueAction(const juce::String& action);

    void configureMicBoost(bool autoEnabled, float boostDb, const std::array<int, 4>& channels);
    bool setMicBoostActive(bool active, bool* outNewActive = nullptr);
    bool toggleMicBoost(bool* outNewActive = nullptr);
    void resetMicBoostStateWithoutMovingFaders() noexcept;
    std::vector<WingChannelInfo> scanChannelNames(int maxChannel = 40);
    juce::String getMicBoostChannelsSummary() const;

    std::vector<WingFxSlotInfo> scanFxSlotDetails();
    std::vector<juce::String> scanFxSlots();
    static juce::String recommendedDelayParamForModel(const juce::String& model);
    static std::vector<DiscoveredWingConsole> discoverWingConsoles(int timeoutMs = 700);

    // OSC 1.0 Encoder / Decoder
    static juce::MemoryBlock buildOscQuery(const juce::String& address);
    static juce::MemoryBlock buildOscInt(const juce::String& address, int32_t value);
    static juce::MemoryBlock buildOscFloat(const juce::String& address, float value);
    static juce::MemoryBlock buildOscString(const juce::String& address, const juce::String& value);
    static bool parseOscPacket(const void* data,
                               int size,
                               juce::String& outAddress,
                               float& outFloat,
                               int32_t& outInt,
                               juce::String& outString,
                               char& outArgType);

private:
    bool ensureSocketOpenLocked();
    void drainPendingRepliesLocked();
    bool queryParameterLocked(const juce::String& address,
                              int timeoutMs,
                              float& outFloat,
                              int32_t& outInt,
                              juce::String& outString,
                              char& outArgType);
    bool sendPacketLocked(const juce::MemoryBlock& packet);

    mutable std::mutex mutex;
    std::unique_ptr<juce::DatagramSocket> socket;
    WingOscStatus status;
    std::map<int, float> appliedMicBoostDeltasDb;
};

} // namespace stage
