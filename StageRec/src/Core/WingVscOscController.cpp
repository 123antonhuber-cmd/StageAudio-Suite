#include "WingVscOscController.h"
#include <juce_events/juce_events.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace stagerec
{

namespace
{

void appendPaddedOscString(juce::MemoryBlock& dst, const juce::String& text)
{
    const auto utf8Str = text.toUTF8();
    const char* raw = utf8Str.getAddress();
    const size_t len = (raw != nullptr) ? std::strlen(raw) : 0;
    const size_t total = ((len + 1u + 3u) / 4u) * 4u;

    const size_t oldSize = dst.getSize();
    dst.setSize(oldSize + total, true);
    if (len > 0)
        std::memcpy(static_cast<char*>(dst.getData()) + oldSize, raw, len);
}

int readPaddedOscString(const char* base, int totalSize, int& cursor, juce::String& outStr)
{
    if (cursor >= totalSize)
        return -1;
    int end = cursor;
    while (end < totalSize && base[end] != '\0')
        ++end;
    if (end >= totalSize)
        return -1;
    outStr = juce::String::fromUTF8(base + cursor, end - cursor);
    const int strBytes = (end - cursor) + 1;
    const int padded = ((strBytes + 3) / 4) * 4;
    cursor += padded;
    return 0;
}

} // namespace

VscSafetyRevertReason WingSafetyWatchdogState::evaluateAutoRevert(bool stagePlayerPlaying,
                                                                  bool stagePlayerLiveLock,
                                                                  bool vscPlaying,
                                                                  int64_t nowMs,
                                                                  int timeoutMinutes)
{
    if (!altModeActive)
        return VscSafetyRevertReason::None;

    if (vscPlaying)
        lastVscAudioActiveMs = nowMs;

    if (stagePlayerPlaying)
        return VscSafetyRevertReason::StagePlayerStarted;

    if (stagePlayerLiveLock)
        return VscSafetyRevertReason::LiveLockActivated;

    if (timeoutMinutes > 0 && !vscPlaying)
    {
        const int64_t refMs = (lastVscAudioActiveMs > 0) ? lastVscAudioActiveMs : altActivatedAtMs;
        if (refMs > 0)
        {
            const int64_t limitMs = static_cast<int64_t>(timeoutMinutes) * 60LL * 1000LL;
            if ((nowMs - refMs) >= limitMs)
                return VscSafetyRevertReason::IdleTimeout;
        }
    }
    return VscSafetyRevertReason::None;
}

juce::MemoryBlock WingVscOscController::buildOscQuery(const juce::String& address)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    return mb;
}

juce::MemoryBlock WingVscOscController::buildOscInt(const juce::String& address, int32_t value)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    appendPaddedOscString(mb, ",i");
    const uint32_t be = juce::ByteOrder::swapIfLittleEndian(static_cast<uint32_t>(value));
    mb.append(&be, 4);
    return mb;
}

bool WingVscOscController::parseOscPacket(const void* data,
                                          int size,
                                          juce::String& outAddress,
                                          int32_t& outInt,
                                          char& outArgType)
{
    outAddress.clear();
    outInt = 0;
    outArgType = '\0';

    if (data == nullptr || size < 4)
        return false;

    const char* bytes = static_cast<const char*>(data);
    int cursor = 0;
    if (readPaddedOscString(bytes, size, cursor, outAddress) != 0 || !outAddress.startsWithChar('/'))
        return false;

    if (cursor >= size)
        return true;

    juce::String typeTags;
    if (readPaddedOscString(bytes, size, cursor, typeTags) != 0 || !typeTags.startsWithChar(','))
        return true;

    for (int idx = 1; idx < typeTags.length(); ++idx)
    {
        const char tag = static_cast<char>(typeTags[idx]);
        if (tag == 's')
        {
            juce::String dummy;
            if (readPaddedOscString(bytes, size, cursor, dummy) != 0)
                break;
            if (outArgType == '\0')
                outArgType = 's';
        }
        else if (tag == 'f')
        {
            if (cursor + 4 > size)
                break;
            uint32_t rawBe = 0;
            std::memcpy(&rawBe, bytes + cursor, 4);
            cursor += 4;
            const uint32_t hostBits = juce::ByteOrder::swapIfLittleEndian(rawBe);
            float fVal = 0.0f;
            std::memcpy(&fVal, &hostBits, sizeof(float));
            outInt = static_cast<int32_t>(std::lround(fVal));
            outArgType = 'f';
        }
        else if (tag == 'i')
        {
            if (cursor + 4 > size)
                break;
            uint32_t rawBe = 0;
            std::memcpy(&rawBe, bytes + cursor, 4);
            cursor += 4;
            outInt = static_cast<int32_t>(juce::ByteOrder::swapIfLittleEndian(rawBe));
            outArgType = 'i';
        }
        else
        {
            break;
        }
    }
    return true;
}

void WingVscOscController::configure(bool enabled, const juce::String& hostIp, int portNum)
{
    std::lock_guard<std::mutex> lock(mutex);
    oscEnabled = enabled;
    host = hostIp.trim().isNotEmpty() ? hostIp.trim() : juce::String("192.168.1.50");
    port = juce::jlimit(1024, 65535, portNum);
}

bool WingVscOscController::isEnabled() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return oscEnabled;
}

juce::String WingVscOscController::getHost() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return host;
}

int WingVscOscController::getPort() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return port;
}

std::vector<int> WingVscOscController::sanitizeChannels(const std::vector<int>& wingChannels)
{
    std::vector<int> unique;
    unique.reserve(wingChannels.size());
    for (int ch : wingChannels)
    {
        if (ch >= 1 && ch <= 40 && std::find(unique.begin(), unique.end(), ch) == unique.end())
            unique.push_back(ch);
    }
    return unique;
}

bool WingVscOscController::setChannelsAltMode(const std::vector<int>& wingChannels, bool altActive)
{
    bool enabledCopy = false;
    juce::String hostCopy;
    int portCopy = 2223;
    {
        std::lock_guard<std::mutex> lock(mutex);
        enabledCopy = oscEnabled;
        hostCopy = host;
        portCopy = port;
    }

    if (!enabledCopy)
        return false;

    const auto channels = sanitizeChannels(wingChannels);
    if (channels.empty())
        return false;

    juce::DatagramSocket sock(false);
    if (!sock.bindToPort(0))
        return false;

    const int32_t targetVal = altActive ? 1 : 0;
    int sentCount = 0;
    for (int ch : channels)
    {
        const auto pkt = buildOscInt("/ch/" + juce::String(ch) + "/in/set/altsrc", targetVal);
        if (sock.write(hostCopy, portCopy, pkt.getData(), static_cast<int>(pkt.getSize())) > 0)
            ++sentCount;
    }
    return sentCount == static_cast<int>(channels.size());
}

WingAltPollResult WingVscOscController::pollChannelsAltMode(const std::vector<int>& wingChannels, int timeoutMs)
{
    WingAltPollResult result;
    juce::String hostCopy;
    int portCopy = 2223;
    {
        std::lock_guard<std::mutex> lock(mutex);
        result.oscEnabled = oscEnabled;
        hostCopy = host;
        portCopy = port;
    }

    if (!result.oscEnabled)
    {
        result.statusMessage = "WING OSC ist im Profil deaktiviert.";
        return result;
    }

    const auto channels = sanitizeChannels(wingChannels);
    result.totalChecked = static_cast<int>(channels.size());
    if (channels.empty())
    {
        result.statusMessage = "Keine WING-Kanaele im Profil zugeordnet.";
        return result;
    }

    juce::DatagramSocket sock(false);
    if (!sock.bindToPort(0))
    {
        result.statusMessage = "UDP-Socket konnte nicht geoeffnet werden.";
        return result;
    }

    for (int ch : channels)
    {
        const auto addr = "/ch/" + juce::String(ch) + "/in/set/altsrc";
        const auto qry = buildOscQuery(addr);
        sock.write(hostCopy, portCopy, qry.getData(), static_cast<int>(qry.getSize()));
    }

    const int64_t deadlineMs = juce::Time::currentTimeMillis() + std::max(20, timeoutMs);
    char rxBuf[1024] {};
    std::vector<int> answered;
    while (juce::Time::currentTimeMillis() < deadlineMs && static_cast<int>(answered.size()) < result.totalChecked)
    {
        const int remain = static_cast<int>(std::max<int64_t>(1, deadlineMs - juce::Time::currentTimeMillis()));
        if (sock.waitUntilReady(true, std::min(remain, 25)) <= 0)
            continue;

        const int bytesRead = sock.read(rxBuf, sizeof(rxBuf), false);
        if (bytesRead <= 0)
            continue;

        juce::String rxAddr;
        int32_t rxInt = 0;
        char rxType = '\0';
        if (!parseOscPacket(rxBuf, bytesRead, rxAddr, rxInt, rxType))
            continue;

        if (rxAddr.startsWith("/ch/") && rxAddr.endsWith("/in/set/altsrc"))
        {
            const int chNum = rxAddr.fromFirstOccurrenceOf("/ch/", false, false)
                                    .upToFirstOccurrenceOf("/", false, false)
                                    .getIntValue();
            if (chNum >= 1 && chNum <= 40 && std::find(answered.begin(), answered.end(), chNum) == answered.end())
            {
                answered.push_back(chNum);
                ++result.reachable;
                if (rxInt != 0)
                    ++result.altActiveCount;
            }
        }
    }

    if (result.reachable == 0)
        result.statusMessage = "Keine Antwort vom WING (" + hostCopy + ":" + juce::String(portCopy) + ")";
    else if (result.altActiveCount > 0)
        result.statusMessage = "WING auf ALT (VSC): " + juce::String(result.altActiveCount) + "/" + juce::String(result.reachable) + " Kanaele";
    else
        result.statusMessage = "WING auf MAIN (LIVE): " + juce::String(result.reachable) + "/" + juce::String(result.totalChecked) + " OK";

    return result;
}

} // namespace stagerec
