#pragma once

#include <juce_core/juce_core.h>
#include <cstdint>
#include <mutex>
#include <vector>

namespace stagerec
{

enum class VscSafetyRevertReason
{
    None = 0,
    StagePlayerStarted,
    LiveLockActivated,
    IdleTimeout
};

struct WingAltPollResult
{
    bool oscEnabled { false };
    int totalChecked { 0 };
    int reachable { 0 };
    int altActiveCount { 0 };
    juce::String statusMessage;
};

struct WingSafetyWatchdogState
{
    bool altModeActive { false };
    int64_t altActivatedAtMs { 0 };
    int64_t lastVscAudioActiveMs { 0 };

    VscSafetyRevertReason evaluateAutoRevert(bool stagePlayerPlaying,
                                             bool stagePlayerLiveLock,
                                             bool vscPlaying,
                                             int64_t nowMs,
                                             int timeoutMinutes);
};

class WingVscOscController
{
public:
    WingVscOscController() = default;

    void configure(bool enabled, const juce::String& hostIp, int portNum);

    bool isEnabled() const;
    juce::String getHost() const;
    int getPort() const;

    bool setChannelsAltMode(const std::vector<int>& wingChannels, bool altActive);
    WingAltPollResult pollChannelsAltMode(const std::vector<int>& wingChannels, int timeoutMs = 120);

    static juce::MemoryBlock buildOscQuery(const juce::String& address);
    static juce::MemoryBlock buildOscInt(const juce::String& address, int32_t value);
    static bool parseOscPacket(const void* data,
                               int size,
                               juce::String& outAddress,
                               int32_t& outInt,
                               char& outArgType);

private:
    static std::vector<int> sanitizeChannels(const std::vector<int>& wingChannels);

    mutable std::mutex mutex;
    bool oscEnabled { true };
    juce::String host { "192.168.1.50" };
    int port { 2223 };
};

} // namespace stagerec
