#include "FileHasher.h"
#include "SyncTypes.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <tlhelp32.h>

#include <array>
#include <cmath>
#include <vector>

namespace stagesync
{

namespace
{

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

} // namespace

juce::String FileHasher::computeSha256Hex(const juce::File& file, std::atomic<bool>* cancelFlag)
{
    if (!file.existsAsFile())
        return {};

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

    if (::CreateHardLinkW(newLinkFile.getFullPathName().toWideCharPointer(),
                          existingTargetFile.getFullPathName().toWideCharPointer(),
                          nullptr))
    {
        outWasHardlinked = true;
        return true;
    }

    // Graceful fallback (e.g. exFAT / cross-volume)
    return copyFileAtomicPreservingTime(existingTargetFile, newLinkFile, outError);
}

juce::StringArray FileHasher::detectRunningCloudClients()
{
    juce::StringArray found;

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
    return found;
}

} // namespace stagesync
