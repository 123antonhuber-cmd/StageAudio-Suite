#pragma once

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <setupapi.h>
#include <mmsystem.h>

extern "C" {
#include <hidsdi.h>
}

#else

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

using SOCKET = int;
inline constexpr SOCKET INVALID_SOCKET = -1;
inline constexpr int SOCKET_ERROR = -1;
inline constexpr int SD_BOTH = SHUT_RDWR;

inline int closesocket(SOCKET s) noexcept
{
    return ::close(s);
}

#endif

#include <filesystem>
#include <string>

namespace stagelight::util
{

inline bool atomicReplaceFile(
    const std::filesystem::path& tmpPath,
    const std::filesystem::path& dstPath,
    std::string* errOut,
    const char* label = "Datei")
{
#ifdef _WIN32
    if (!MoveFileExW(tmpPath.c_str(), dstPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        if (errOut)
            *errOut = std::string("Atomares Ersetzen von ") + label + " fehlgeschlagen (Win32 " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
#else
    if (::rename(tmpPath.c_str(), dstPath.c_str()) != 0)
    {
        if (errOut)
            *errOut = std::string("Atomares Ersetzen von ") + label + " fehlgeschlagen (" + std::strerror(errno) + ")";
        return false;
    }
    return true;
#endif
}

} // namespace stagelight::util
