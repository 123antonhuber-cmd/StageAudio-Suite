#include "Dmx/Fx5HidDriver.h"

#include <algorithm>
#include <cstring>
#ifndef _WIN32
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <linux/hidraw.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace stagelight::dmx
{

namespace
{

#ifdef _WIN32
std::string wideToUtf8(const std::wstring& wide)
{
    if (wide.empty())
        return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string formatWin32Error(DWORD err)
{
    if (err == 0)
        return {};
    LPSTR msgBuf = nullptr;
    const DWORD size = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        err,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&msgBuf),
        0,
        nullptr);
    std::string result = "Win32 Fehler " + std::to_string(err);
    if (size > 0 && msgBuf != nullptr)
    {
        std::string text(msgBuf, size);
        while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' '))
            text.pop_back();
        if (!text.empty())
            result += ": " + text;
    }
    if (msgBuf != nullptr)
        LocalFree(msgBuf);
    return result;
}
#else
std::string narrowPathFromWide(const std::wstring& wide)
{
    std::string out;
    out.reserve(wide.size());
    for (wchar_t ch : wide)
        out.push_back(static_cast<char>(ch & 0x7F));
    return out;
}
#endif

} // namespace

Fx5HidDriver::~Fx5HidDriver()
{
    disconnect();
}

void Fx5HidDriver::configure(uint16_t vendorId, uint16_t productId, uint8_t mode, int reconnectIntervalMs)
{
    std::lock_guard<std::mutex> lock(mutex_);
    vendorId_ = vendorId;
    productId_ = productId;
    mode_ = mode;
    reconnectIntervalMs_ = std::clamp(reconnectIntervalMs, 200, 30000);
}

std::vector<HidDeviceInfo> Fx5HidDriver::scanDevices(uint16_t vendorId, uint16_t productId)
{
    std::vector<HidDeviceInfo> found;

#ifdef _WIN32
    GUID hidGuid {};
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE)
        return found;

    SP_DEVICE_INTERFACE_DATA ifaceData {};
    ifaceData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

    for (DWORD index = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, index, &ifaceData); ++index)
    {
        DWORD requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, nullptr, 0, &requiredSize, nullptr);
        if (requiredSize == 0)
            continue;

        std::vector<uint8_t> detailBuf(requiredSize, 0);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detailBuf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, detail, requiredSize, nullptr, nullptr))
            continue;

        // Query-only open (desiredAccess = 0) never interferes with an open handle.
        HANDLE handle = CreateFileW(
            detail->DevicePath,
            0,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);

        if (handle == INVALID_HANDLE_VALUE)
            continue;

        HIDD_ATTRIBUTES attrs {};
        attrs.Size = sizeof(HIDD_ATTRIBUTES);
        if (HidD_GetAttributes(handle, &attrs))
        {
            if (attrs.VendorID == vendorId && attrs.ProductID == productId)
            {
                HidDeviceInfo info;
                info.path = detail->DevicePath;
                info.vendorId = attrs.VendorID;
                info.productId = attrs.ProductID;
                info.versionNumber = attrs.VersionNumber;
                found.push_back(std::move(info));
            }
        }
        CloseHandle(handle);
    }

    SetupDiDestroyDeviceInfoList(devInfo);
#else
    DIR* dir = ::opendir("/sys/class/hidraw");
    if (dir == nullptr)
        return found;

    struct dirent* ent = nullptr;
    while ((ent = ::readdir(dir)) != nullptr)
    {
        if (std::strncmp(ent->d_name, "hidraw", 6) != 0)
            continue;

        const std::string ueventPath = std::string("/sys/class/hidraw/") + ent->d_name + "/device/uevent";
        std::ifstream ueventFile(ueventPath);
        if (!ueventFile.is_open())
            continue;

        std::string line;
        while (std::getline(ueventFile, line))
        {
            if (line.rfind("HID_ID=", 0) == 0)
            {
                unsigned int bus = 0;
                unsigned int vid = 0;
                unsigned int pid = 0;
                if (std::sscanf(line.c_str() + 7, "%x:%x:%x", &bus, &vid, &pid) == 3)
                {
                    if (vid == vendorId && pid == productId)
                    {
                        const std::string devPath = std::string("/dev/") + ent->d_name;
                        HidDeviceInfo info;
                        info.path = std::wstring(devPath.begin(), devPath.end());
                        info.vendorId = static_cast<uint16_t>(vid);
                        info.productId = static_cast<uint16_t>(pid);
                        info.versionNumber = 0;
                        found.push_back(std::move(info));
                    }
                }
                break;
            }
        }
    }
    ::closedir(dir);
#endif
    return found;
}

std::array<uint8_t, Fx5HidDriver::kReportSize> Fx5HidDriver::buildModePacket(uint8_t mode) noexcept
{
    std::array<uint8_t, kReportSize> packet {};
    packet[0] = 0x00;          // Windows HID Report ID
    packet[1] = kCommandSetMode;
    packet[2] = mode;
    return packet;
}

std::array<uint8_t, Fx5HidDriver::kReportSize> Fx5HidDriver::buildDmxBlockPacket(
    uint8_t blockIndex,
    const std::array<uint8_t, kDmxUniverseSize>& universe) noexcept
{
    std::array<uint8_t, kReportSize> packet {};
    const uint8_t safeBlock = static_cast<uint8_t>(std::min<size_t>(blockIndex, kBlockCount - 1));
    packet[0] = 0x00;      // Windows HID Report ID
    packet[1] = safeBlock; // 0..15 -> 32 channels each (512 total)
    const size_t offset = static_cast<size_t>(safeBlock) * kBlockChannels;
    std::memcpy(packet.data() + 2, universe.data() + offset, kBlockChannels);
    return packet;
}

bool Fx5HidDriver::connect()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return connectLocked();
}

bool Fx5HidDriver::connectLocked()
{
#ifdef _WIN32
    if (connected_ && handle_ != INVALID_HANDLE_VALUE)
        return true;
#else
    if (connected_ && fd_ >= 0)
        return true;
#endif

    lastConnectAttempt_ = std::chrono::steady_clock::now();
    const bool wasReconnect = hasAttemptedInitialConnect_;
    hasAttemptedInitialConnect_ = true;

    const auto devices = scanDevices(vendorId_, productId_);
    if (devices.empty())
    {
        lastError_ = "Kein FX5 USB-HID Geraet gefunden";
        return false;
    }

    for (const auto& dev : devices)
    {
#ifdef _WIN32
        HANDLE h = CreateFileW(
            dev.path.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);

        if (h == INVALID_HANDLE_VALUE)
        {
            lastError_ = formatWin32Error(GetLastError());
            continue;
        }

        uint16_t reportLen = static_cast<uint16_t>(kReportSize);
        PHIDP_PREPARSED_DATA preparsed = nullptr;
        if (HidD_GetPreparsedData(h, &preparsed))
        {
            HIDP_CAPS caps {};
            if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS && caps.OutputReportByteLength >= kReportSize)
                reportLen = caps.OutputReportByteLength;
            HidD_FreePreparsedData(preparsed);
        }

        handle_ = h;
        outputReportLength_ = reportLen;
        devicePathUtf8_ = wideToUtf8(dev.path);
        connected_ = true;
#else
        const std::string pathUtf8 = narrowPathFromWide(dev.path);
        const int fd = ::open(pathUtf8.c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0)
        {
            if (errno == EACCES || errno == EPERM)
                lastError_ = "Kein Schreibzugriff auf " + pathUtf8 + " (udev-Regel 99-fx5-dmx.rules installieren)";
            else
                lastError_ = "Fehler beim Oeffnen von " + pathUtf8 + ": " + std::strerror(errno);
            continue;
        }

        fd_ = fd;
        outputReportLength_ = static_cast<uint16_t>(kReportSize);
        devicePathUtf8_ = pathUtf8;
        connected_ = true;
#endif

        // Send FX5 Mode handshake (Mode 2 = PC Out -> DMX Out).
        if (!writeReportLocked(buildModePacket(mode_)))
        {
            disconnectLocked();
            continue;
        }

        forceFullPush_ = true;
        lastError_.clear();
        if (wasReconnect)
            ++reconnectCount_;
        return true;
    }

    return false;
}

void Fx5HidDriver::disconnect()
{
    std::lock_guard<std::mutex> lock(mutex_);
    disconnectLocked();
}

void Fx5HidDriver::disconnectLocked()
{
#ifdef _WIN32
    if (handle_ != INVALID_HANDLE_VALUE)
    {
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
    }
#else
    if (fd_ >= 0)
    {
        ::close(fd_);
        fd_ = -1;
    }
#endif
    connected_ = false;
    forceFullPush_ = true;
}

bool Fx5HidDriver::writeReportLocked(const std::array<uint8_t, kReportSize>& packet)
{
#ifdef _WIN32
    if (handle_ == INVALID_HANDLE_VALUE)
        return false;

    std::vector<uint8_t> txBuf(std::max<size_t>(outputReportLength_, kReportSize), 0);
    std::memcpy(txBuf.data(), packet.data(), kReportSize);

    DWORD written = 0;
    const BOOL ok = WriteFile(
        handle_,
        txBuf.data(),
        static_cast<DWORD>(txBuf.size()),
        &written,
        nullptr);

    if (!ok || written == 0)
    {
        lastError_ = formatWin32Error(GetLastError());
        return false;
    }
#else
    if (fd_ < 0)
        return false;

    std::vector<uint8_t> txBuf(std::max<size_t>(outputReportLength_, kReportSize), 0);
    std::memcpy(txBuf.data(), packet.data(), kReportSize);

    const ssize_t written = ::write(fd_, txBuf.data(), txBuf.size());
    if (written <= 0)
    {
        lastError_ = std::string("HID Write fehlgeschlagen: ") + std::strerror(errno);
        return false;
    }
#endif

    ++txPacketCount_;
    return true;
}

bool Fx5HidDriver::sendUniverse(const std::array<uint8_t, kDmxUniverseSize>& universe)
{
    std::lock_guard<std::mutex> lock(mutex_);

#ifdef _WIN32
    const bool handleInvalid = (handle_ == INVALID_HANDLE_VALUE);
#else
    const bool handleInvalid = (fd_ < 0);
#endif
    if (!connected_ || handleInvalid)
    {
        const auto now = std::chrono::steady_clock::now();
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastConnectAttempt_).count();
        if (hasAttemptedInitialConnect_ && elapsedMs < reconnectIntervalMs_)
            return false;

        if (!connectLocked())
            return false;
    }

    for (size_t block = 0; block < kBlockCount; ++block)
    {
        const size_t offset = block * kBlockChannels;
        const bool dirty = forceFullPush_ ||
            (std::memcmp(universe.data() + offset, lastSentUniverse_.data() + offset, kBlockChannels) != 0);

        if (!dirty)
            continue;

        const auto packet = buildDmxBlockPacket(static_cast<uint8_t>(block), universe);
        if (!writeReportLocked(packet))
        {
            // USB disconnect or write failure: close handle cleanly and let auto-reconnect recover.
            disconnectLocked();
            return false;
        }
        std::memcpy(lastSentUniverse_.data() + offset, universe.data() + offset, kBlockChannels);
    }

    forceFullPush_ = false;
    return true;
}

bool Fx5HidDriver::isConnected() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

std::string Fx5HidDriver::devicePathUtf8() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return devicePathUtf8_;
}

uint64_t Fx5HidDriver::txPacketCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return txPacketCount_;
}

uint64_t Fx5HidDriver::reconnectCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return reconnectCount_;
}

std::string Fx5HidDriver::lastError() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

} // namespace stagelight::dmx
