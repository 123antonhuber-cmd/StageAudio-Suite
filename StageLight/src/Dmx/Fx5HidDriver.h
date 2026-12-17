#pragma once

#include "Util/PlatformWin32.h"
#include "Dmx/PatchModel.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace stagelight::dmx
{

struct HidDeviceInfo
{
    std::wstring path;
    uint16_t vendorId { 0 };
    uint16_t productId { 0 };
    uint16_t versionNumber { 0 };
};

class Fx5HidDriver
{
public:
    static constexpr uint16_t kDefaultVendorId = 0x16C0;
    static constexpr uint16_t kDefaultProductId = 0x088B;
    static constexpr size_t kReportSize = 34;
    static constexpr uint8_t kCommandSetMode = 16;
    static constexpr size_t kBlockCount = 16;
    static constexpr size_t kBlockChannels = 32;

    Fx5HidDriver() = default;
    ~Fx5HidDriver();

    Fx5HidDriver(const Fx5HidDriver&) = delete;
    Fx5HidDriver& operator=(const Fx5HidDriver&) = delete;

    void configure(uint16_t vendorId, uint16_t productId, uint8_t mode, int reconnectIntervalMs);

    static std::vector<HidDeviceInfo> scanDevices(uint16_t vendorId, uint16_t productId);
    static std::array<uint8_t, kReportSize> buildModePacket(uint8_t mode) noexcept;
    static std::array<uint8_t, kReportSize> buildDmxBlockPacket(
        uint8_t blockIndex,
        const std::array<uint8_t, kDmxUniverseSize>& universe) noexcept;

    bool connect();
    void disconnect();

    // Sends dirty 32-channel DMX blocks to FX5, or attempts auto-reconnect on interval.
    // Returns true if universe was transmitted over hardware, false in simulation/offline mode.
    bool sendUniverse(const std::array<uint8_t, kDmxUniverseSize>& universe);

    bool isConnected() const;
    std::string devicePathUtf8() const;
    uint64_t txPacketCount() const;
    uint64_t reconnectCount() const;
    std::string lastError() const;

private:
    bool connectLocked();
    bool writeReportLocked(const std::array<uint8_t, kReportSize>& packet);
    void disconnectLocked();

    mutable std::mutex mutex_;
#ifdef _WIN32
    HANDLE handle_ { INVALID_HANDLE_VALUE };
#else
    int fd_ { -1 };
#endif
    uint16_t vendorId_ { kDefaultVendorId };
    uint16_t productId_ { kDefaultProductId };
    uint8_t mode_ { 2 };
    int reconnectIntervalMs_ { 1000 };
    uint16_t outputReportLength_ { static_cast<uint16_t>(kReportSize) };

    bool connected_ { false };
    bool forceFullPush_ { true };
    bool hasAttemptedInitialConnect_ { false };
    std::chrono::steady_clock::time_point lastConnectAttempt_ {};

    std::array<uint8_t, kDmxUniverseSize> lastSentUniverse_ {};
    std::string devicePathUtf8_;
    std::string lastError_;
    uint64_t txPacketCount_ { 0 };
    uint64_t reconnectCount_ { 0 };
};

} // namespace stagelight::dmx
