#include "FileHasher.h"
#include "SyncTypes.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#else
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <array>
#include <cmath>
#include <vector>

namespace stagesync
{

namespace
{

#ifdef _WIN32
juce::String formatWin32Error(DWORD errCode)
{
    if (errCode == 0)
        return {};

    LPWSTR buf = nullptr;
    const DWORD len = ::FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        errCode,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buf),
        0,
        nullptr);

    juce::String msg;
    if (len > 0 && buf != nullptr)
    {
        msg = juce::String(buf).trim();
        ::LocalFree(buf);
    }
    if (msg.isEmpty())
        msg = "Win32-Fehler " + juce::String(static_cast<int>(errCode));
    return msg;
}

bool setFileModTimeFromSource(const wchar_t* srcPath, const wchar_t* dstPath)
{
    HANDLE hSrc = ::CreateFileW(srcPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hSrc == INVALID_HANDLE_VALUE)
        return false;

    FILETIME ftCreate {}, ftAccess {}, ftWrite {};
    const BOOL gotTimes = ::GetFileTime(hSrc, &ftCreate, &ftAccess, &ftWrite);
    ::CloseHandle(hSrc);
    if (!gotTimes)
        return false;

    HANDLE hDst = ::CreateFileW(dstPath, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hDst == INVALID_HANDLE_VALUE)
        return false;

    const BOOL setOk = ::SetFileTime(hDst, nullptr, nullptr, &ftWrite);
    ::CloseHandle(hDst);
    return setOk != FALSE;
}
#else
class Sha256
{
public:
    Sha256() { reset(); }

    void reset()
    {
        state_[0] = 0x6a09e667u;
        state_[1] = 0xbb67ae85u;
        state_[2] = 0x3c6ef372u;
        state_[3] = 0xa54ff53au;
        state_[4] = 0x510e527fu;
        state_[5] = 0x9b05688cu;
        state_[6] = 0x1f83d9abu;
        state_[7] = 0x5be0cd19u;
        bitLen_ = 0;
        bufLen_ = 0;
    }

    void update(const uint8_t* data, size_t len)
    {
        for (size_t i = 0; i < len; ++i)
        {
            buffer_[bufLen_++] = data[i];
            if (bufLen_ == 64)
            {
                transform(buffer_.data());
                bitLen_ += 512;
                bufLen_ = 0;
            }
        }
    }

    std::array<uint8_t, 32> finalize()
    {
        size_t i = bufLen_;
        if (bufLen_ < 56)
        {
            buffer_[i++] = 0x80;
            while (i < 56)
                buffer_[i++] = 0x00;
        }
        else
        {
            buffer_[i++] = 0x80;
            while (i < 64)
                buffer_[i++] = 0x00;
            transform(buffer_.data());
            std::memset(buffer_.data(), 0, 56);
        }

        bitLen_ += static_cast<uint64_t>(bufLen_) * 8ULL;
        buffer_[63] = static_cast<uint8_t>(bitLen_);
        buffer_[62] = static_cast<uint8_t>(bitLen_ >> 8);
        buffer_[61] = static_cast<uint8_t>(bitLen_ >> 16);
        buffer_[60] = static_cast<uint8_t>(bitLen_ >> 24);
        buffer_[59] = static_cast<uint8_t>(bitLen_ >> 32);
        buffer_[58] = static_cast<uint8_t>(bitLen_ >> 40);
        buffer_[57] = static_cast<uint8_t>(bitLen_ >> 48);
        buffer_[56] = static_cast<uint8_t>(bitLen_ >> 56);
        transform(buffer_.data());

        std::array<uint8_t, 32> digest {};
        for (int j = 0; j < 8; ++j)
        {
            digest[static_cast<size_t>(j * 4 + 0)] = static_cast<uint8_t>((state_[j] >> 24) & 0xffu);
            digest[static_cast<size_t>(j * 4 + 1)] = static_cast<uint8_t>((state_[j] >> 16) & 0xffu);
            digest[static_cast<size_t>(j * 4 + 2)] = static_cast<uint8_t>((state_[j] >> 8) & 0xffu);
            digest[static_cast<size_t>(j * 4 + 3)] = static_cast<uint8_t>(state_[j] & 0xffu);
        }
        return digest;
    }

private:
    static constexpr uint32_t rotr(uint32_t x, uint32_t n) noexcept { return (x >> n) | (x << (32u - n)); }

    void transform(const uint8_t block[64])
    {
        static constexpr uint32_t k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
        };

        uint32_t m[64] {};
        for (int i = 0; i < 16; ++i)
        {
            const int j = i * 4;
            m[i] = (static_cast<uint32_t>(block[j]) << 24)
                 | (static_cast<uint32_t>(block[j + 1]) << 16)
                 | (static_cast<uint32_t>(block[j + 2]) << 8)
                 | static_cast<uint32_t>(block[j + 3]);
        }
        for (int i = 16; i < 64; ++i)
        {
            const uint32_t s0 = rotr(m[i - 15], 7) ^ rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
            const uint32_t s1 = rotr(m[i - 2], 17) ^ rotr(m[i - 2], 19) ^ (m[i - 2] >> 10);
            m[i] = m[i - 16] + s0 + m[i - 7] + s1;
        }

        uint32_t a = state_[0];
        uint32_t b = state_[1];
        uint32_t c = state_[2];
        uint32_t d = state_[3];
        uint32_t e = state_[4];
        uint32_t f = state_[5];
        uint32_t g = state_[6];
        uint32_t h = state_[7];

        for (int i = 0; i < 64; ++i)
        {
            const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t temp1 = h + s1 + ch + k[i] + m[i];
            const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temp2 = s0 + maj;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
        state_[5] += f;
        state_[6] += g;
        state_[7] += h;
    }

    uint32_t state_[8] {};
    uint64_t bitLen_ { 0 };
    std::array<uint8_t, 64> buffer_ {};
    size_t bufLen_ { 0 };
};

bool copyPosixModTime(const char* srcPath, const char* dstPath)
{
    struct stat st {};
    if (::stat(srcPath, &st) != 0)
        return false;

    struct timespec times[2] {};
#if defined(__APPLE__)
    times[0] = st.st_atimespec;
    times[1] = st.st_mtimespec;
#else
    times[0] = st.st_atim;
    times[1] = st.st_mtim;
#endif
    return ::utimensat(AT_FDCWD, dstPath, times, 0) == 0;
}
#endif

} // namespace

juce::String FileHasher::computeSha256Hex(const juce::File& file, std::atomic<bool>* cancelFlag)
{
    if (!file.existsAsFile())
        return {};

#ifdef _WIN32

    HANDLE hFile = ::CreateFileW(file.getFullPathName().toWideCharPointer(),
                                 GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr,
                                 OPEN_EXISTING,
                                 FILE_FLAG_SEQUENTIAL_SCAN,
                                 nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return {};

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    bool ok = false;
    std::array<BYTE, 32> digest {};

    if (::BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0)
    {
        DWORD hashObjectSize = 0;
        DWORD cbData = 0;
        if (::BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH,
                                reinterpret_cast<PUCHAR>(&hashObjectSize), sizeof(DWORD), &cbData, 0) == 0)
        {
            std::vector<BYTE> hashObject(hashObjectSize);
            if (::BCryptCreateHash(hAlg, &hHash, hashObject.data(), hashObjectSize, nullptr, 0, 0) == 0)
            {
                std::vector<BYTE> buffer(256 * 1024);
                DWORD bytesRead = 0;
                bool readError = false;
                bool cancelled = false;

                for (;;)
                {
                    if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
                    {
                        cancelled = true;
                        break;
                    }

                    if (!::ReadFile(hFile, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, nullptr))
                    {
                        readError = true;
                        break;
                    }
                    if (bytesRead == 0)
                        break;

                    if (::BCryptHashData(hHash, buffer.data(), bytesRead, 0) != 0)
                    {
                        readError = true;
                        break;
                    }
                }

                if (!readError && !cancelled)
                {
                    if (::BCryptFinishHash(hHash, digest.data(), static_cast<ULONG>(digest.size()), 0) == 0)
                        ok = true;
                }

                ::BCryptDestroyHash(hHash);
            }
        }
        ::BCryptCloseAlgorithmProvider(hAlg, 0);
    }

    ::CloseHandle(hFile);

    if (!ok)
        return {};
#else
    const juce::String pathStr = file.getFullPathName();
    std::ifstream ifs(pathStr.toRawUTF8(), std::ios::binary);
    if (!ifs.is_open())
        return {};

    Sha256 sha;
    std::vector<uint8_t> buffer(256 * 1024);
    bool cancelled = false;
    bool readError = false;

    while (ifs)
    {
        if (cancelFlag != nullptr && cancelFlag->load(std::memory_order_acquire))
        {
            cancelled = true;
            break;
        }
        ifs.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize got = ifs.gcount();
        if (got > 0)
            sha.update(buffer.data(), static_cast<size_t>(got));
        if (ifs.bad())
        {
            readError = true;
            break;
        }
    }

    if (cancelled || readError)
        return {};

    const auto digest = sha.finalize();
#endif

    static constexpr char kHex[] = "0123456789abcdef";
    juce::String hex;
    hex.preallocateBytes(65);
    char outBuf[65] {};
    for (size_t i = 0; i < digest.size(); ++i)
    {
        outBuf[i * 2]     = kHex[(digest[i] >> 4) & 0x0f];
        outBuf[i * 2 + 1] = kHex[digest[i] & 0x0f];
    }
    return juce::String(outBuf, 64);
}

bool FileHasher::filesMatchQuick(const juce::File& a, const juce::File& b) noexcept
{
    if (!a.existsAsFile() || !b.existsAsFile())
        return false;

    if (a.getSize() != b.getSize())
        return false;

    const auto diffMs = std::abs((a.getLastModificationTime() - b.getLastModificationTime()).inMilliseconds());
    return diffMs <= 2000;
}

bool FileHasher::copyFileAtomicPreservingTime(const juce::File& src,
                                              const juce::File& dst,
                                              juce::String& outError)
{
    if (!src.existsAsFile())
    {
        outError = utf8("Quelldatei existiert nicht: ") + src.getFullPathName();
        return false;
    }

    const auto parent = dst.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory())
    {
        outError = utf8("Zielordner konnte nicht erstellt werden: ") + parent.getFullPathName();
        return false;
    }

    const juce::File tmpFile = dst.getSiblingFile(dst.getFileName() + ".stagesync_tmp");
#ifdef _WIN32
    const auto srcW = src.getFullPathName().toWideCharPointer();
    const auto tmpW = tmpFile.getFullPathName().toWideCharPointer();
    const auto dstW = dst.getFullPathName().toWideCharPointer();

    if (!::CopyFileW(srcW, tmpW, FALSE))
    {
        const DWORD err = ::GetLastError();
        outError = utf8("Kopieren fehlgeschlagen (") + src.getFileName() + "): " + formatWin32Error(err);
        return false;
    }

    // Clear read-only attribute on temp file before adjusting time or moving
    DWORD tmpAttrs = ::GetFileAttributesW(tmpW);
    if (tmpAttrs != INVALID_FILE_ATTRIBUTES && (tmpAttrs & FILE_ATTRIBUTE_READONLY) != 0)
        ::SetFileAttributesW(tmpW, tmpAttrs & ~FILE_ATTRIBUTE_READONLY);

    if (!setFileModTimeFromSource(srcW, tmpW))
        tmpFile.setLastModificationTime(src.getLastModificationTime());

    // Clear read-only attribute on existing target if present
    DWORD dstAttrs = ::GetFileAttributesW(dstW);
    if (dstAttrs != INVALID_FILE_ATTRIBUTES && (dstAttrs & FILE_ATTRIBUTE_READONLY) != 0)
        ::SetFileAttributesW(dstW, dstAttrs & ~FILE_ATTRIBUTE_READONLY);

    if (!::MoveFileExW(tmpW, dstW, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        const DWORD err = ::GetLastError();
        ::DeleteFileW(tmpW);
        outError = utf8("Zieldatei konnte nicht ersetzt werden (") + dst.getFileName() + "): " + formatWin32Error(err);
        return false;
    }

    return true;
#else
    const std::string srcPath = src.getFullPathName().toRawUTF8();
    const std::string tmpPath = tmpFile.getFullPathName().toRawUTF8();
    const std::string dstPath = dst.getFullPathName().toRawUTF8();

    const int inFd = ::open(srcPath.c_str(), O_RDONLY);
    if (inFd < 0)
    {
        outError = utf8("Quelldatei konnte nicht geoeffnet werden (") + src.getFileName() + "): " + juce::String::fromUTF8(std::strerror(errno));
        return false;
    }

    struct stat srcStat {};
    mode_t mode = 0644;
    if (::fstat(inFd, &srcStat) == 0)
        mode = srcStat.st_mode & 0777;

    const int outFd = ::open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (outFd < 0)
    {
        const int err = errno;
        ::close(inFd);
        outError = utf8("Temporaere Zieldatei konnte nicht erstellt werden (") + dst.getFileName() + "): " + juce::String::fromUTF8(std::strerror(err));
        return false;
    }

    std::vector<uint8_t> buf(256 * 1024);
    bool ok = true;
    int savedErr = 0;
    for (;;)
    {
        const ssize_t nRead = ::read(inFd, buf.data(), buf.size());
        if (nRead == 0)
            break;
        if (nRead < 0)
        {
            if (errno == EINTR)
                continue;
            ok = false;
            savedErr = errno;
            break;
        }
        size_t written = 0;
        while (written < static_cast<size_t>(nRead))
        {
            const ssize_t nWrite = ::write(outFd, buf.data() + written, static_cast<size_t>(nRead) - written);
            if (nWrite < 0)
            {
                if (errno == EINTR)
                    continue;
                ok = false;
                savedErr = errno;
                break;
            }
            written += static_cast<size_t>(nWrite);
        }
        if (!ok)
            break;
    }

    if (ok)
        ::fsync(outFd);

    ::close(inFd);
    ::close(outFd);

    if (!ok)
    {
        ::unlink(tmpPath.c_str());
        outError = utf8("Kopieren fehlgeschlagen (") + src.getFileName() + "): " + juce::String::fromUTF8(std::strerror(savedErr));
        return false;
    }

    if (!copyPosixModTime(srcPath.c_str(), tmpPath.c_str()))
        tmpFile.setLastModificationTime(src.getLastModificationTime());

    if (::rename(tmpPath.c_str(), dstPath.c_str()) != 0)
    {
        const int err = errno;
        ::unlink(tmpPath.c_str());
        outError = utf8("Zieldatei konnte nicht ersetzt werden (") + dst.getFileName() + "): " + juce::String::fromUTF8(std::strerror(err));
        return false;
    }

    return true;
#endif
}

bool FileHasher::createHardLinkOrCopy(const juce::File& existingTargetFile,
                                      const juce::File& newLinkFile,
                                      bool& outWasHardlinked,
                                      juce::String& outError)
{
    outWasHardlinked = false;
    if (!existingTargetFile.existsAsFile())
    {
        outError = utf8("Vorversion für Hardlink existiert nicht: ") + existingTargetFile.getFullPathName();
        return false;
    }

    const auto parent = newLinkFile.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory())
    {
        outError = utf8("Zielordner konnte nicht erstellt werden: ") + parent.getFullPathName();
        return false;
    }

    if (newLinkFile.existsAsFile())
        newLinkFile.deleteFile();

#ifdef _WIN32
    if (::CreateHardLinkW(newLinkFile.getFullPathName().toWideCharPointer(),
                          existingTargetFile.getFullPathName().toWideCharPointer(),
                          nullptr))
    {
        outWasHardlinked = true;
        return true;
    }
#else
    if (::link(existingTargetFile.getFullPathName().toRawUTF8(),
               newLinkFile.getFullPathName().toRawUTF8()) == 0)
    {
        outWasHardlinked = true;
        return true;
    }
#endif

    // Graceful fallback (e.g. exFAT / cross-volume)
    return copyFileAtomicPreservingTime(existingTargetFile, newLinkFile, outError);
}

juce::StringArray FileHasher::detectRunningCloudClients()
{
    juce::StringArray found;

#ifdef _WIN32
    HANDLE snap = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return found;

    PROCESSENTRY32W entry {};
    entry.dwSize = sizeof(entry);
    if (::Process32FirstW(snap, &entry))
    {
        do
        {
            const juce::String exeName = juce::String(entry.szExeFile).toLowerCase();
            if (exeName == "onedrive.exe")
                found.addIfNotAlreadyThere("OneDrive");
            else if (exeName == "googledrivefs.exe")
                found.addIfNotAlreadyThere("Google Drive");
            else if (exeName == "dropbox.exe")
                found.addIfNotAlreadyThere("Dropbox");
            else if (exeName == "nextcloud.exe")
                found.addIfNotAlreadyThere("Nextcloud");
        } while (::Process32NextW(snap, &entry));
    }

    ::CloseHandle(snap);
#else
    DIR* dir = ::opendir("/proc");
    if (dir != nullptr)
    {
        struct dirent* ent = nullptr;
        while ((ent = ::readdir(dir)) != nullptr)
        {
            if (ent->d_name[0] < '0' || ent->d_name[0] > '9')
                continue;

            const std::string commPath = std::string("/proc/") + ent->d_name + "/comm";
            std::ifstream commFile(commPath);
            std::string comm;
            if (std::getline(commFile, comm))
            {
                const juce::String procName = juce::String(comm).trim().toLowerCase();
                if (procName.contains("onedrive"))
                    found.addIfNotAlreadyThere("OneDrive");
                else if (procName.contains("dropbox"))
                    found.addIfNotAlreadyThere("Dropbox");
                else if (procName.contains("nextcloud"))
                    found.addIfNotAlreadyThere("Nextcloud");
                else if (procName.contains("insync"))
                    found.addIfNotAlreadyThere("Insync");
                else if (procName == "rclone")
                    found.addIfNotAlreadyThere("rclone");
            }
        }
        ::closedir(dir);
    }
#endif
    return found;
}

} // namespace stagesync
