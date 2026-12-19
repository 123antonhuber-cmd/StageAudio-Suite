#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#elif defined(__linux__) || defined(__unix__) || defined(__APPLE__)
  #include <cerrno>
  #include <fcntl.h>
  #include <string>
  #include <sys/mman.h>
  #include <sys/stat.h>
  #include <unistd.h>
#endif

namespace stage
{

inline constexpr const wchar_t* kRecTapDefaultMappingName = L"Local\\StageAudio_RecTap_v1";

#if !defined(_WIN32) && (defined(__linux__) || defined(__unix__) || defined(__APPLE__))
namespace detail
{
inline std::string normalizePosixShmName(const wchar_t* customName)
{
    std::string raw;
    if (customName != nullptr && customName[0] != L'\0')
    {
        for (size_t i = 0; customName[i] != L'\0'; ++i)
        {
            const wchar_t ch = customName[i];
            if (ch >= 32 && ch < 127)
                raw.push_back(static_cast<char>(ch));
        }
    }
    if (raw.empty())
        raw = "StageAudio_RecTap_v1";

    if (raw.rfind("Local\\", 0) == 0 || raw.rfind("Local/", 0) == 0)
        raw.erase(0, 6);
    else if (raw.rfind("Global\\", 0) == 0 || raw.rfind("Global/", 0) == 0)
        raw.erase(0, 7);

    for (char& c : raw)
    {
        if (c == '\\' || c == '/')
            c = '_';
    }
    if (raw.empty())
        raw = "StageAudio_RecTap_v1";
#ifdef __APPLE__
    if (raw.size() > 30)
        raw.resize(30);
#endif
    return "/" + raw;
}
} // namespace detail
#endif

struct RecTapTransportSnapshot
{
    bool playing { false };
    bool liveLockActive { false };
    double positionSeconds { 0.0 };
    uint32_t songChangeCounter { 0 };
    uint32_t sampleRateHz { 48000 };
    uint32_t numActiveInputs { 0 };
    uint64_t activeInputMask { 0 };
    bool producerActive { false };
    int64_t heartbeatEpochMs { 0 };
    char songFolder[256] {};
    char songTitle[256] {};
    char audioDeviceName[128] {};
};

struct alignas(64) RecTapSharedLayout
{
    static constexpr uint32_t kMagic = 0x53524543u; // "SREC"
    static constexpr uint32_t kVersion = 1u;
    static constexpr int kMaxChannels = 48;
    static constexpr int kRingFrames = 16384; // Power-of-Two (~371 ms @ 44.1 kHz)
    static constexpr uint64_t kRingMask = static_cast<uint64_t>(kRingFrames - 1);

    uint32_t magic { 0 };
    uint32_t version { 0 };

    std::atomic<uint32_t> producerActive { 0 };
    std::atomic<uint32_t> sampleRateHz { 48000 };
    std::atomic<uint32_t> numActiveInputs { 0 };
    std::atomic<uint64_t> activeInputMask { 0 };
    std::atomic<int64_t>  heartbeatEpochMs { 0 };

    alignas(64) std::atomic<uint64_t> writeFrame { 0 };

    alignas(64) std::atomic<uint32_t> metaSeq { 0 };
    uint32_t playing { 0 };
    uint32_t liveLockActive { 0 };
    uint32_t songChangeCounter { 0 };
    double   positionSeconds { 0.0 };
    char songFolder[256] {};
    char songTitle[256] {};
    char audioDeviceName[128] {};

    alignas(64) float samples[kRingFrames][kMaxChannels] {};
};

static_assert(std::atomic<uint32_t>::is_always_lock_free, "RecTap requires lock-free uint32_t atomics");
static_assert(std::atomic<uint64_t>::is_always_lock_free, "RecTap requires lock-free uint64_t atomics");
static_assert(std::atomic<int64_t>::is_always_lock_free,  "RecTap requires lock-free int64_t atomics");

class RecTapProducer
{
public:
    RecTapProducer() = default;
    ~RecTapProducer() { close(); }

    RecTapProducer(const RecTapProducer&) = delete;
    RecTapProducer& operator=(const RecTapProducer&) = delete;

    bool open(const wchar_t* customMappingName = kRecTapDefaultMappingName)
    {
        close();
#ifdef _WIN32
        const wchar_t* name = (customMappingName != nullptr && customMappingName[0] != L'\0')
                                  ? customMappingName
                                  : kRecTapDefaultMappingName;
        mappingHandle = ::CreateFileMappingW(INVALID_HANDLE_VALUE,
                                             nullptr,
                                             PAGE_READWRITE,
                                             0,
                                             static_cast<DWORD>(sizeof(RecTapSharedLayout)),
                                             name);
        if (mappingHandle == nullptr)
            return false;

        const bool alreadyExisted = (::GetLastError() == ERROR_ALREADY_EXISTS);
        void* view = ::MapViewOfFile(mappingHandle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RecTapSharedLayout));
        if (view == nullptr)
        {
            ::CloseHandle(mappingHandle);
            mappingHandle = nullptr;
            return false;
        }

        layout = static_cast<RecTapSharedLayout*>(view);
        if (!alreadyExisted
            || layout->magic != RecTapSharedLayout::kMagic
            || layout->version != RecTapSharedLayout::kVersion)
        {
            std::memset(layout, 0, sizeof(RecTapSharedLayout));
            layout->magic = RecTapSharedLayout::kMagic;
            layout->version = RecTapSharedLayout::kVersion;
            layout->sampleRateHz.store(48000, std::memory_order_relaxed);
        }

        layout->producerActive.store(1u, std::memory_order_release);
        return true;
#elif defined(__linux__) || defined(__unix__) || defined(__APPLE__)
        const std::string name = detail::normalizePosixShmName(customMappingName);
        const int fd = ::shm_open(name.c_str(), O_CREAT | O_RDWR, 0666);
        if (fd < 0)
            return false;

        struct stat st {};
        bool alreadyExisted = false;
        if (::fstat(fd, &st) == 0 && st.st_size == static_cast<off_t>(sizeof(RecTapSharedLayout)))
        {
            alreadyExisted = true;
        }
        else
        {
            if (::ftruncate(fd, static_cast<off_t>(sizeof(RecTapSharedLayout))) != 0)
            {
                ::close(fd);
                return false;
            }
        }

        void* view = ::mmap(nullptr, sizeof(RecTapSharedLayout), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (view == MAP_FAILED)
        {
            ::close(fd);
            return false;
        }

        shmFd = fd;
        shmName = name;
        layout = static_cast<RecTapSharedLayout*>(view);
        if (!alreadyExisted
            || layout->magic != RecTapSharedLayout::kMagic
            || layout->version != RecTapSharedLayout::kVersion)
        {
            std::memset(layout, 0, sizeof(RecTapSharedLayout));
            layout->magic = RecTapSharedLayout::kMagic;
            layout->version = RecTapSharedLayout::kVersion;
            layout->sampleRateHz.store(48000, std::memory_order_relaxed);
        }

        layout->producerActive.store(1u, std::memory_order_release);
        return true;
#else
        (void) customMappingName;
        return false;
#endif
    }

    void close()
    {
#ifdef _WIN32
        if (layout != nullptr)
        {
            layout->producerActive.store(0u, std::memory_order_release);
            ::UnmapViewOfFile(layout);
            layout = nullptr;
        }
        if (mappingHandle != nullptr)
        {
            ::CloseHandle(mappingHandle);
            mappingHandle = nullptr;
        }
#elif defined(__linux__) || defined(__unix__) || defined(__APPLE__)
        if (layout != nullptr)
        {
            layout->producerActive.store(0u, std::memory_order_release);
            ::munmap(layout, sizeof(RecTapSharedLayout));
            layout = nullptr;
        }
        if (shmFd >= 0)
        {
            ::close(shmFd);
            shmFd = -1;
        }
        if (!shmName.empty())
        {
            ::shm_unlink(shmName.c_str());
            shmName.clear();
        }
#endif
    }

    bool isOpen() const noexcept { return layout != nullptr; }

    void setStreamActive(bool active) noexcept
    {
        if (layout != nullptr)
            layout->producerActive.store(active ? 1u : 0u, std::memory_order_release);
    }

    void setStreamFormat(double sampleRate,
                         uint64_t inputMask,
                         int numActiveIn,
                         const char* deviceNameUtf8) noexcept
    {
        if (layout == nullptr)
            return;

        const uint32_t sr = (sampleRate > 0.0) ? static_cast<uint32_t>(sampleRate + 0.5) : 48000u;
        layout->sampleRateHz.store(sr, std::memory_order_release);
        layout->activeInputMask.store(inputMask, std::memory_order_release);
        layout->numActiveInputs.store(static_cast<uint32_t>(std::max(0, numActiveIn)), std::memory_order_release);

        const uint32_t seq = layout->metaSeq.load(std::memory_order_relaxed);
        layout->metaSeq.store(seq + 1u, std::memory_order_release);
        copyBounded(layout->audioDeviceName, sizeof(layout->audioDeviceName), deviceNameUtf8);
        layout->metaSeq.store(seq + 2u, std::memory_order_release);
    }

    void pushAudioBlock(const float* const* inputChannelData,
                        int numInputChannels,
                        const int* physicalToActiveMap,
                        int numSamples) noexcept
    {
        if (layout == nullptr || inputChannelData == nullptr || physicalToActiveMap == nullptr
            || numInputChannels <= 0 || numSamples <= 0)
            return;

        const uint64_t w = layout->writeFrame.load(std::memory_order_relaxed);
        for (int f = 0; f < numSamples; ++f)
        {
            float* dst = layout->samples[(w + static_cast<uint64_t>(f)) & RecTapSharedLayout::kRingMask];
            for (int ch = 0; ch < RecTapSharedLayout::kMaxChannels; ++ch)
            {
                const int activeIdx = physicalToActiveMap[ch];
                dst[ch] = (activeIdx >= 0 && activeIdx < numInputChannels && inputChannelData[activeIdx] != nullptr)
                              ? inputChannelData[activeIdx][f]
                              : 0.0f;
            }
        }
        layout->writeFrame.store(w + static_cast<uint64_t>(numSamples), std::memory_order_release);
    }

    void updateTransportMetadata(bool isPlaying,
                                 bool isLiveLock,
                                 double positionSeconds,
                                 const char* songFolderUtf8,
                                 const char* songTitleUtf8,
                                 int64_t nowEpochMs) noexcept
    {
        if (layout == nullptr)
            return;

        const bool songChanged = (songFolderUtf8 != nullptr
                                  && std::strncmp(lastFolder, songFolderUtf8, sizeof(lastFolder) - 1) != 0);
        if (songChanged)
            copyBounded(lastFolder, sizeof(lastFolder), songFolderUtf8);

        const uint32_t seq = layout->metaSeq.load(std::memory_order_relaxed);
        layout->metaSeq.store(seq + 1u, std::memory_order_release);
        layout->playing = isPlaying ? 1u : 0u;
        layout->liveLockActive = isLiveLock ? 1u : 0u;
        layout->positionSeconds = positionSeconds;
        if (songChanged)
            ++layout->songChangeCounter;
        copyBounded(layout->songFolder, sizeof(layout->songFolder), songFolderUtf8);
        copyBounded(layout->songTitle,  sizeof(layout->songTitle),  songTitleUtf8);
        layout->metaSeq.store(seq + 2u, std::memory_order_release);

        layout->heartbeatEpochMs.store(nowEpochMs, std::memory_order_release);
    }

private:
    static void copyBounded(char* dst, size_t dstSize, const char* src) noexcept
    {
        if (dst == nullptr || dstSize == 0)
            return;
        if (src == nullptr)
        {
            dst[0] = '\0';
            return;
        }
        size_t i = 0;
        for (; i + 1 < dstSize && src[i] != '\0'; ++i)
            dst[i] = src[i];
        dst[i] = '\0';
    }

#ifdef _WIN32
    HANDLE mappingHandle { nullptr };
#elif defined(__linux__) || defined(__unix__) || defined(__APPLE__)
    int shmFd { -1 };
    std::string shmName;
#endif
    RecTapSharedLayout* layout { nullptr };
    char lastFolder[256] {};
};

class RecTapConsumer
{
public:
    RecTapConsumer() = default;
    ~RecTapConsumer() { disconnect(); }

    RecTapConsumer(const RecTapConsumer&) = delete;
    RecTapConsumer& operator=(const RecTapConsumer&) = delete;

    bool connect(const wchar_t* customMappingName = kRecTapDefaultMappingName)
    {
        disconnect();
#ifdef _WIN32
        const wchar_t* name = (customMappingName != nullptr && customMappingName[0] != L'\0')
                                  ? customMappingName
                                  : kRecTapDefaultMappingName;
        mappingHandle = ::OpenFileMappingW(FILE_MAP_READ, FALSE, name);
        if (mappingHandle == nullptr)
            return false;

        void* view = ::MapViewOfFile(mappingHandle, FILE_MAP_READ, 0, 0, sizeof(RecTapSharedLayout));
        if (view == nullptr)
        {
            ::CloseHandle(mappingHandle);
            mappingHandle = nullptr;
            return false;
        }

        const auto* candidate = static_cast<const RecTapSharedLayout*>(view);
        if (candidate->magic != RecTapSharedLayout::kMagic
            || candidate->version != RecTapSharedLayout::kVersion)
        {
            ::UnmapViewOfFile(view);
            ::CloseHandle(mappingHandle);
            mappingHandle = nullptr;
            return false;
        }

        layout = candidate;
        readFrameCursor = layout->writeFrame.load(std::memory_order_acquire);
        return true;
#elif defined(__linux__) || defined(__unix__) || defined(__APPLE__)
        const std::string name = detail::normalizePosixShmName(customMappingName);
        const int fd = ::shm_open(name.c_str(), O_RDONLY, 0);
        if (fd < 0)
            return false;

        struct stat st {};
        if (::fstat(fd, &st) != 0 || st.st_size < static_cast<off_t>(sizeof(RecTapSharedLayout)))
        {
            ::close(fd);
            return false;
        }

        void* view = ::mmap(nullptr, sizeof(RecTapSharedLayout), PROT_READ, MAP_SHARED, fd, 0);
        if (view == MAP_FAILED)
        {
            ::close(fd);
            return false;
        }

        const auto* candidate = static_cast<const RecTapSharedLayout*>(view);
        if (candidate->magic != RecTapSharedLayout::kMagic
            || candidate->version != RecTapSharedLayout::kVersion)
        {
            ::munmap(view, sizeof(RecTapSharedLayout));
            ::close(fd);
            return false;
        }

        shmFd = fd;
        layout = candidate;
        readFrameCursor = layout->writeFrame.load(std::memory_order_acquire);
        return true;
#else
        (void) customMappingName;
        return false;
#endif
    }

    void disconnect()
    {
#ifdef _WIN32
        if (layout != nullptr)
        {
            ::UnmapViewOfFile(layout);
            layout = nullptr;
        }
        if (mappingHandle != nullptr)
        {
            ::CloseHandle(mappingHandle);
            mappingHandle = nullptr;
        }
#elif defined(__linux__) || defined(__unix__) || defined(__APPLE__)
        if (layout != nullptr)
        {
            ::munmap(const_cast<RecTapSharedLayout*>(layout), sizeof(RecTapSharedLayout));
            layout = nullptr;
        }
        if (shmFd >= 0)
        {
            ::close(shmFd);
            shmFd = -1;
        }
#endif
        readFrameCursor = 0;
    }

    bool isConnected() const noexcept { return layout != nullptr; }

    void resetCursorToTail() noexcept
    {
        if (layout != nullptr)
            readFrameCursor = layout->writeFrame.load(std::memory_order_acquire);
    }

    bool isConnectedAndAlive(int64_t nowEpochMs, int64_t timeoutMs = 2000) const noexcept
    {
        if (layout == nullptr)
            return false;
        if (layout->producerActive.load(std::memory_order_acquire) == 0u)
            return false;
        const int64_t hb = layout->heartbeatEpochMs.load(std::memory_order_acquire);
        if (hb <= 0)
            return true;
        return (nowEpochMs - hb) <= timeoutMs;
    }

    int readFrames(float* interleavedOut48Ch, int maxFrames, uint64_t& droppedFramesOut) noexcept
    {
        if (layout == nullptr || interleavedOut48Ch == nullptr || maxFrames <= 0)
            return 0;

        const uint64_t w = layout->writeFrame.load(std::memory_order_acquire);
        if (w <= readFrameCursor)
            return 0;

        uint64_t avail = w - readFrameCursor;
        constexpr uint64_t kSafeLag = static_cast<uint64_t>(RecTapSharedLayout::kRingFrames - 256);
        if (avail > kSafeLag)
        {
            const uint64_t skip = avail - static_cast<uint64_t>(RecTapSharedLayout::kRingFrames / 2);
            readFrameCursor += skip;
            droppedFramesOut += skip;
            avail = w - readFrameCursor;
        }

        const uint64_t startCursor = readFrameCursor;
        const int toRead = static_cast<int>(std::min<uint64_t>(avail, static_cast<uint64_t>(maxFrames)));
        for (int f = 0; f < toRead; ++f)
        {
            const float* src = layout->samples[(startCursor + static_cast<uint64_t>(f)) & RecTapSharedLayout::kRingMask];
            std::memcpy(interleavedOut48Ch + static_cast<size_t>(f) * RecTapSharedLayout::kMaxChannels,
                        src,
                        static_cast<size_t>(RecTapSharedLayout::kMaxChannels) * sizeof(float));
        }

        const uint64_t wAfter = layout->writeFrame.load(std::memory_order_acquire);
        if (wAfter >= startCursor + static_cast<uint64_t>(RecTapSharedLayout::kRingFrames))
        {
            const uint64_t lost = wAfter - startCursor;
            readFrameCursor = wAfter;
            droppedFramesOut += lost;
            return 0;
        }

        readFrameCursor = startCursor + static_cast<uint64_t>(toRead);
        return toRead;
    }

    bool readTransportMetadata(RecTapTransportSnapshot& out) const noexcept
    {
        if (layout == nullptr)
            return false;

        out.sampleRateHz     = layout->sampleRateHz.load(std::memory_order_acquire);
        out.numActiveInputs  = layout->numActiveInputs.load(std::memory_order_acquire);
        out.activeInputMask  = layout->activeInputMask.load(std::memory_order_acquire);
        out.producerActive   = (layout->producerActive.load(std::memory_order_acquire) != 0u);
        out.heartbeatEpochMs = layout->heartbeatEpochMs.load(std::memory_order_acquire);

        for (int attempt = 0; attempt < 8; ++attempt)
        {
            const uint32_t s1 = layout->metaSeq.load(std::memory_order_acquire);
            if ((s1 & 1u) != 0u)
                continue;

            out.playing           = (layout->playing != 0u);
            out.liveLockActive    = (layout->liveLockActive != 0u);
            out.positionSeconds   = layout->positionSeconds;
            out.songChangeCounter = layout->songChangeCounter;
            std::memcpy(out.songFolder,      layout->songFolder,      sizeof(out.songFolder));
            std::memcpy(out.songTitle,       layout->songTitle,       sizeof(out.songTitle));
            std::memcpy(out.audioDeviceName, layout->audioDeviceName, sizeof(out.audioDeviceName));
            out.songFolder[sizeof(out.songFolder) - 1] = '\0';
            out.songTitle[sizeof(out.songTitle) - 1] = '\0';
            out.audioDeviceName[sizeof(out.audioDeviceName) - 1] = '\0';

            const uint32_t s2 = layout->metaSeq.load(std::memory_order_acquire);
            if (s1 == s2)
                return true;
        }
        return false;
    }

private:
#ifdef _WIN32
    HANDLE mappingHandle { nullptr };
#elif defined(__linux__) || defined(__unix__) || defined(__APPLE__)
    int shmFd { -1 };
#endif
    const RecTapSharedLayout* layout { nullptr };
    uint64_t readFrameCursor { 0 };
};

} // namespace stage
