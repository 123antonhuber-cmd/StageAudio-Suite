#include "WingOscClient.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace stage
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

uint32_t swap32IfLittleEndian(uint32_t v) noexcept
{
    return juce::ByteOrder::swapIfLittleEndian(v);
}

} // namespace

juce::MemoryBlock WingOscClient::buildOscQuery(const juce::String& address)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    return mb;
}

juce::MemoryBlock WingOscClient::buildOscInt(const juce::String& address, int32_t value)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    appendPaddedOscString(mb, ",i");
    const uint32_t be = swap32IfLittleEndian(static_cast<uint32_t>(value));
    mb.append(&be, 4);
    return mb;
}

juce::MemoryBlock WingOscClient::buildOscFloat(const juce::String& address, float value)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    appendPaddedOscString(mb, ",f");
    uint32_t rawBits = 0;
    std::memcpy(&rawBits, &value, sizeof(float));
    const uint32_t be = swap32IfLittleEndian(rawBits);
    mb.append(&be, 4);
    return mb;
}

juce::MemoryBlock WingOscClient::buildOscString(const juce::String& address, const juce::String& value)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    appendPaddedOscString(mb, ",s");
    appendPaddedOscString(mb, value);
    return mb;
}

bool WingOscClient::parseOscPacket(const void* data,
                                   int size,
                                   juce::String& outAddress,
                                   float& outFloat,
                                   int32_t& outInt,
                                   juce::String& outString,
                                   char& outArgType)
{
    outAddress.clear();
    outFloat = 0.0f;
    outInt = 0;
    outString.clear();
    outArgType = '\0';

    if (data == nullptr || size < 4)
        return false;

    const char* bytes = static_cast<const char*>(data);
    int cursor = 0;
    if (readPaddedOscString(bytes, size, cursor, outAddress) != 0 || !outAddress.startsWithChar('/'))
        return false;

    if (cursor >= size)
        return true; // Query ohne Type-Tag

    juce::String typeTags;
    if (readPaddedOscString(bytes, size, cursor, typeTags) != 0 || !typeTags.startsWithChar(','))
        return true;

    if (typeTags.length() < 2)
        return true;

    // Behringer WING liefert bei Queries typischerweise Multi-Argumente wie ",sff"
    // [Display-String, Normalized 0..1 Float, Actual Float] oder ",sfi" [Display-String, Norm, Actual Int].
    // Durch das Iterieren über alle Tags landet stets der reale Endwert in outFloat / outInt.
    for (int idx = 1; idx < typeTags.length(); ++idx)
    {
        const char tag = static_cast<char>(typeTags[idx]);
        if (tag == 's')
        {
            if (readPaddedOscString(bytes, size, cursor, outString) != 0)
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
            const uint32_t hostBits = swap32IfLittleEndian(rawBe);
            std::memcpy(&outFloat, &hostBits, sizeof(float));
            outInt = static_cast<int32_t>(std::lround(outFloat));
            outArgType = 'f';
        }
        else if (tag == 'i')
        {
            if (cursor + 4 > size)
                break;
            uint32_t rawBe = 0;
            std::memcpy(&rawBe, bytes + cursor, 4);
            cursor += 4;
            outInt = static_cast<int32_t>(swap32IfLittleEndian(rawBe));
            outFloat = static_cast<float>(outInt);
            outArgType = 'i';
        }
        else
        {
            break;
        }
    }
    return true;
}

void WingOscClient::configure(bool enabled,
                              const juce::String& host,
                              int port,
                              int delayFxSlot,
                              const juce::String& delayParam,
                              float busBoostDb)
{
    std::lock_guard<std::mutex> lk(mutex);
    status.enabled = enabled;
    status.host = host.trim().isEmpty() ? juce::String("192.168.1.50") : host.trim();
    status.port = juce::jlimit(1024, 65535, port);
    status.delayFxSlot = juce::jlimit(1, 16, delayFxSlot);
    status.delayParam = delayParam.trim().isEmpty() ? juce::String("time") : delayParam.trim();
    status.busBoostDb = juce::jlimit(0.5f, 12.0f, busBoostDb);
    if (!enabled)
        status.lastMessage = "WING OSC deaktiviert";
    else
        status.lastMessage = "Bereit: " + status.host + ":" + juce::String(status.port);
}

juce::String WingOscClient::getDelayOscPath() const
{
    std::lock_guard<std::mutex> lk(mutex);
    if (status.delayParam.startsWithChar('/'))
        return status.delayParam;
    return "/fx/" + juce::String(status.delayFxSlot) + "/" + status.delayParam;
}

WingOscStatus WingOscClient::getStatus() const
{
    std::lock_guard<std::mutex> lk(mutex);
    return status;
}

void WingOscClient::resetSongAutomationStates() noexcept
{
    std::lock_guard<std::mutex> lk(mutex);
    status.boostActive = false;
}

bool WingOscClient::ensureSocketOpenLocked()
{
    if (socket != nullptr)
        return true;

    auto s = std::make_unique<juce::DatagramSocket>(false);
    s->setEnablePortReuse(true);
    if (!s->bindToPort(0))
        return false;
    socket = std::move(s);
    return true;
}

void WingOscClient::drainPendingRepliesLocked()
{
    if (socket == nullptr)
        return;
    char tmp[1024];
    while (socket->waitUntilReady(true, 0) == 1)
    {
        if (socket->read(tmp, sizeof(tmp), false) <= 0)
            break;
    }
}

bool WingOscClient::sendPacketLocked(const juce::MemoryBlock& packet)
{
    if (!ensureSocketOpenLocked())
        return false;
    const int written = socket->write(status.host, status.port, packet.getData(), static_cast<int>(packet.getSize()));
    if (written == static_cast<int>(packet.getSize()))
    {
        ++status.txCount;
        return true;
    }
    return false;
}

bool WingOscClient::queryParameterLocked(const juce::String& address,
                                         int timeoutMs,
                                         float& outFloat,
                                         int32_t& outInt,
                                         juce::String& outString,
                                         char& outArgType)
{
    if (!ensureSocketOpenLocked())
        return false;

    drainPendingRepliesLocked();
    if (!sendPacketLocked(buildOscQuery(address)))
        return false;

    const uint32_t deadline = juce::Time::getMillisecondCounter() + static_cast<uint32_t>(std::max(10, timeoutMs));
    char buf[1024];
    for (;;)
    {
        const uint32_t now = juce::Time::getMillisecondCounter();
        if (now >= deadline)
            return false;
        const int waitMs = static_cast<int>(std::min<uint32_t>(25u, deadline - now));
        if (socket->waitUntilReady(true, waitMs) != 1)
            continue;

        juce::String senderIp;
        int senderPort = 0;
        const int readBytes = socket->read(buf, sizeof(buf), false, senderIp, senderPort);
        if (readBytes <= 0)
            continue;

        ++status.rxCount;
        juce::String rxAddr;
        if (parseOscPacket(buf, readBytes, rxAddr, outFloat, outInt, outString, outArgType))
        {
            if (rxAddr == address || rxAddr.endsWith(address))
                return true;
        }
    }
}

bool WingOscClient::sendDelayTimeMs(double delayMs)
{
    std::lock_guard<std::mutex> lk(mutex);
    if (!status.enabled || delayMs <= 0.0)
        return false;

    const float clampedMs = static_cast<float>(juce::jlimit(1.0, 3000.0, delayMs));
    const juce::String path = status.delayParam.startsWithChar('/')
        ? status.delayParam
        : ("/fx/" + juce::String(status.delayFxSlot) + "/" + status.delayParam);

    const bool ok = sendPacketLocked(buildOscFloat(path, clampedMs));
    status.lastDelayMs = clampedMs;
    status.lastMessage = ok
        ? ("Delay-Tempo gesendet: " + juce::String(clampedMs, 1) + " ms -> " + path)
        : ("Fehler beim Senden von Delay an " + path);
    return ok;
}

bool WingOscClient::toggleMuteGroup(int groupIndex, bool* outNewMuted)
{
    const int idx = juce::jlimit(1, 8, groupIndex);
    std::lock_guard<std::mutex> lk(mutex);
    if (!status.enabled)
        return false;

    const juce::String path = "/mgrp/" + juce::String(idx) + "/mute";
    bool curMuted = (idx == 1) ? status.mg1Muted : (idx == 2 ? status.mg2Muted : false);

    float qFloat = 0.0f;
    int32_t qInt = 0;
    juce::String qStr;
    char qType = '\0';
    if (queryParameterLocked(path, 70, qFloat, qInt, qStr, qType))
    {
        curMuted = (qType == 'f') ? (std::abs(qFloat) >= 0.5f) : (qInt != 0);
    }

    const bool nextMuted = !curMuted;
    const bool ok = sendPacketLocked(buildOscInt(path, nextMuted ? 1 : 0));
    if (ok)
    {
        if (idx == 1) status.mg1Muted = nextMuted;
        else if (idx == 2) status.mg2Muted = nextMuted;
        status.lastMessage = "MG" + juce::String(idx) + (nextMuted ? " MUTED (1)" : " AKTIV / UNMUTED (0)");
    }
    if (outNewMuted)
        *outNewMuted = nextMuted;
    return ok;
}

bool WingOscClient::toggleBus1415Boost(bool* outBoostActive)
{
    std::lock_guard<std::mutex> lk(mutex);
    if (!status.enabled)
        return false;

    float fdr14 = 0.0f;
    float fdr15 = 0.0f;
    int32_t dummyI = 0;
    juce::String dummyS;
    char dummyT = '\0';

    const bool got14 = queryParameterLocked("/bus/14/fdr", 85, fdr14, dummyI, dummyS, dummyT);
    const bool got15 = queryParameterLocked("/bus/15/fdr", 85, fdr15, dummyI, dummyS, dummyT);

    if (!got14 && !got15)
    {
        status.lastMessage = juce::String::fromUTF8("Bus 14+15 Boost \xc3\xbc""bersprungen: WING antwortet nicht auf /bus/14/fdr");
        return false;
    }

    const bool nextBoost = !status.boostActive;
    const float deltaDb = nextBoost ? status.busBoostDb : -status.busBoostDb;

    bool allOk = true;
    if (got14)
    {
        const float new14 = juce::jlimit(-144.0f, 10.0f, fdr14 + deltaDb);
        allOk = sendPacketLocked(buildOscFloat("/bus/14/fdr", new14)) && allOk;
    }
    if (got15)
    {
        const float new15 = juce::jlimit(-144.0f, 10.0f, fdr15 + deltaDb);
        allOk = sendPacketLocked(buildOscFloat("/bus/15/fdr", new15)) && allOk;
    }

    if (allOk)
    {
        status.boostActive = nextBoost;
        status.lastMessage = nextBoost
            ? ("Bus 14+15 Boost AN (+" + juce::String(status.busBoostDb, 1) + " dB)")
            : ("Bus 14+15 Boost AUS (-" + juce::String(status.busBoostDb, 1) + " dB)");
    }
    if (outBoostActive)
        *outBoostActive = status.boostActive;
    return allOk;
}

void WingOscClient::executeCueAction(const juce::String& action)
{
    if (action == "mg1_toggle")
        toggleMuteGroup(1);
    else if (action == "mg2_toggle")
        toggleMuteGroup(2);
    else if (action == "bus14_15_boost_toggle")
        toggleBus1415Boost();
}

void WingOscClient::configureMicBoost(bool autoEnabled, float boostDb, const std::array<int, 4>& channels)
{
    std::lock_guard<std::mutex> lk(mutex);
    status.micBoostAutoEnabled = autoEnabled;
    status.micBoostDb = juce::jlimit(0.5f, 10.0f, boostDb);
    for (size_t i = 0; i < status.micBoostChannels.size(); ++i)
        status.micBoostChannels[i] = juce::jlimit(0, 40, channels[i]);
}

juce::String WingOscClient::getMicBoostChannelsSummary() const
{
    std::lock_guard<std::mutex> lk(mutex);
    std::vector<int> uniqueCh;
    for (int ch : status.micBoostChannels)
    {
        if (ch >= 1 && ch <= 40 && std::find(uniqueCh.begin(), uniqueCh.end(), ch) == uniqueCh.end())
            uniqueCh.push_back(ch);
    }
    if (uniqueCh.empty())
        return "Kein Kanal";
    juce::StringArray parts;
    for (int ch : uniqueCh)
        parts.add(juce::String(ch));
    return "CH " + parts.joinIntoString(", ");
}

void WingOscClient::resetMicBoostStateWithoutMovingFaders() noexcept
{
    std::lock_guard<std::mutex> lk(mutex);
    status.micBoostActive = false;
    status.micBoostError = false;
    status.micBoostLastError.clear();
    appliedMicBoostDeltasDb.clear();
    status.lastMessage = juce::String::fromUTF8("Ansage-Boost Status auf Normal zur\xc3\xbc""ckgesetzt (Fader unver\xc3\xa4ndert)");
}

bool WingOscClient::setMicBoostActive(bool active, bool* outNewActive)
{
    std::lock_guard<std::mutex> lk(mutex);
    if (!status.enabled)
    {
        status.lastMessage = "WING OSC deaktiviert";
        if (outNewActive)
            *outNewActive = status.micBoostActive;
        return false;
    }

    std::vector<int> targetChannels;
    if (!active && !appliedMicBoostDeltasDb.empty())
    {
        for (const auto& kv : appliedMicBoostDeltasDb)
        {
            if (kv.first >= 1 && kv.first <= 40)
                targetChannels.push_back(kv.first);
        }
    }
    else
    {
        for (int ch : status.micBoostChannels)
        {
            if (ch >= 1 && ch <= 40 && std::find(targetChannels.begin(), targetChannels.end(), ch) == targetChannels.end())
                targetChannels.push_back(ch);
        }
    }

    if (targetChannels.empty())
    {
        status.micBoostActive = false;
        status.micBoostError = false;
        status.micBoostLastError.clear();
        appliedMicBoostDeltasDb.clear();
        status.lastMessage = juce::String::fromUTF8("Ansage-Boost \xc3\xbc""bersprungen: Kein Mikrofon-Kanal gew\xc3\xa4hlt");
        if (outNewActive)
            *outNewActive = false;
        return false;
    }

    if (status.micBoostActive == active && !status.micBoostError)
    {
        if (outNewActive)
            *outNewActive = status.micBoostActive;
        return true;
    }

    int repliedCount = 0;
    juce::StringArray failedChannels;
    std::map<int, float> nextDeltas = appliedMicBoostDeltasDb;

    for (int ch : targetChannels)
    {
        const juce::String addr = "/ch/" + juce::String(ch) + "/fdr";
        float curDb = 0.0f;
        int32_t dummyI = 0;
        juce::String dummyS;
        char argType = '\0';

        bool got = false;
        for (int attempt = 0; attempt < 2 && !got; ++attempt)
        {
            if (queryParameterLocked(addr, 85, curDb, dummyI, dummyS, argType)
                && (argType == 'f' || argType == 'i'))
            {
                got = true;
            }
        }

        if (!got)
        {
            failedChannels.add("CH " + juce::String(ch));
            continue;
        }

        ++repliedCount;

        float newDb = curDb;
        if (active)
        {
            newDb = juce::jlimit(-144.0f, 10.0f, curDb + status.micBoostDb);
            const float actualDelta = newDb - curDb;
            if (!sendPacketLocked(buildOscFloat(addr, newDb)))
            {
                failedChannels.add("CH " + juce::String(ch));
                continue;
            }
            nextDeltas[ch] = actualDelta;
        }
        else
        {
            float delta = status.micBoostDb;
            const auto it = appliedMicBoostDeltasDb.find(ch);
            if (it != appliedMicBoostDeltasDb.end())
                delta = it->second;
            newDb = juce::jlimit(-144.0f, 10.0f, curDb - delta);
            if (!sendPacketLocked(buildOscFloat(addr, newDb)))
            {
                failedChannels.add("CH " + juce::String(ch));
                continue;
            }
            nextDeltas.erase(ch);
        }
    }

    if (repliedCount == 0)
    {
        status.micBoostError = true;
        status.micBoostLastError = "WING antwortet nicht auf /ch/.../fdr";
        status.lastMessage = juce::String::fromUTF8("Ansage-Boost fehlgeschlagen: ") + status.micBoostLastError;
        if (outNewActive)
            *outNewActive = status.micBoostActive;
        return false;
    }

    status.micBoostActive = active;
    if (active)
        appliedMicBoostDeltasDb = std::move(nextDeltas);
    else
        appliedMicBoostDeltasDb = std::move(nextDeltas);

    if (failedChannels.isEmpty())
    {
        status.micBoostError = false;
        status.micBoostLastError.clear();
        status.lastMessage = active
            ? ("Ansage-Boost AN (+" + juce::String(status.micBoostDb, 1) + " dB)")
            : "Ansage-Boost AUS (Mic Normal)";
    }
    else
    {
        status.micBoostError = true;
        status.micBoostLastError = "Keine Antwort von " + failedChannels.joinIntoString(", ");
        status.lastMessage = "Ansage-Boost Teilfehler: " + status.micBoostLastError;
    }

    if (outNewActive)
        *outNewActive = status.micBoostActive;
    return failedChannels.isEmpty();
}

bool WingOscClient::toggleMicBoost(bool* outNewActive)
{
    bool currentActive = false;
    {
        std::lock_guard<std::mutex> lk(mutex);
        currentActive = status.micBoostActive;
    }
    return setMicBoostActive(!currentActive, outNewActive);
}

std::vector<WingChannelInfo> WingOscClient::scanChannelNames(int maxChannel)
{
    std::vector<WingChannelInfo> result;
    const int limit = juce::jlimit(1, 40, maxChannel);
    std::lock_guard<std::mutex> lk(mutex);
    if (!status.enabled)
        return result;

    for (int ch = 1; ch <= limit; ++ch)
    {
        float f = 0.0f;
        int32_t iVal = 0;
        juce::String strVal;
        char argType = '\0';

        bool got = false;
        if (queryParameterLocked("/ch/" + juce::String(ch) + "/$name", 28, f, iVal, strVal, argType)
            && argType == 's' && strVal.trim().isNotEmpty())
        {
            got = true;
        }
        else if (queryParameterLocked("/ch/" + juce::String(ch) + "/name", 28, f, iVal, strVal, argType)
                 && argType == 's')
        {
            got = true;
        }

        if (got)
        {
            WingChannelInfo info;
            info.channel = ch;
            info.name = strVal.trim();
            result.push_back(std::move(info));
        }
    }
    return result;
}

juce::String WingOscClient::recommendedDelayParamForModel(const juce::String& model)
{
    const juce::String up = model.trim().toUpperCase();
    if (up.isEmpty())
        return "time";
    if (up.contains("ULTRA-TAP") || up.contains("ULTRATAP"))
        return "1";
    if (up.contains("3-TAP") || up.contains("3TAP"))
        return "1";
    if (up.contains("TAP-DL") || up.contains("STEREO-DL") || up.contains("DUAL-DL")
        || up.contains("BBD-DL") || up.contains("TAPE-ECHO") || up.contains("OILCAN")
        || up.contains("MOD-DL") || up.contains("RHYTHM-DL") || up.contains("DELAY")
        || up.contains("DLY") || up.contains("ECHO"))
        return "time";
    return "1";
}

std::vector<WingFxSlotInfo> WingOscClient::scanFxSlotDetails()
{
    std::vector<WingFxSlotInfo> found;
    std::lock_guard<std::mutex> lk(mutex);
    for (int slot = 1; slot <= 16; ++slot)
    {
        const juce::String addr = "/fx/" + juce::String(slot) + "/mdl";
        float f = 0.0f;
        int32_t iVal = 0;
        juce::String mdlStr;
        char t = '\0';
        if (!queryParameterLocked(addr, 45, f, iVal, mdlStr, t))
            continue;

        const juce::String trimmed = mdlStr.trim();
        if (trimmed.isEmpty() || trimmed.equalsIgnoreCase("NONE"))
            continue;

        WingFxSlotInfo info;
        info.slot = slot;
        info.model = trimmed;
        const juce::String up = trimmed.toUpperCase();
        info.isDelay = up.contains("DL")
                    || up.contains("DLY")
                    || up.contains("DELAY")
                    || up.contains("OILCAN")
                    || up.contains("ECHO");

        if (info.isDelay)
        {
            static constexpr const char* kProbeParams[] = { "time", "tm", "1", "3" };
            for (const char* cand : kProbeParams)
            {
                float df = 0.0f;
                int32_t di = 0;
                juce::String ds;
                char dt = '\0';
                if (queryParameterLocked("/fx/" + juce::String(slot) + "/" + cand, 35, df, di, ds, dt))
                {
                    info.recommendedDelayParam = cand;
                    break;
                }
            }
            if (info.recommendedDelayParam.isEmpty())
                info.recommendedDelayParam = recommendedDelayParamForModel(info.model);
        }
        found.push_back(std::move(info));
    }
    return found;
}

std::vector<juce::String> WingOscClient::scanFxSlots()
{
    std::vector<juce::String> found;
    for (const auto& info : scanFxSlotDetails())
        found.push_back("FX " + juce::String(info.slot) + ": " + info.model);
    return found;
}

std::vector<DiscoveredWingConsole> WingOscClient::discoverWingConsoles(int timeoutMs)
{
    std::vector<DiscoveredWingConsole> results;
    juce::DatagramSocket probe(true); // enableBroadcasting = true (SO_BROADCAST unter Windows zwingend erforderlich!)
    probe.setEnablePortReuse(true);
    if (!probe.bindToPort(0))
        return results;

    constexpr char kQuery[] = "WING?";
    juce::StringArray bcastTargets;
    bcastTargets.addIfNotAlreadyThere("255.255.255.255");

    // Bei mehreren Netzwerkadaptern (z. B. LAN 192.168.0.x + WLAN 192.168.178.x)
    // auch gerichteten /24-Broadcast pro Adapter senden, damit Windows jedes Subnetz erreicht.
    for (const auto& ip : juce::IPAddress::getAllAddresses(false))
    {
        if (ip.isIPv6 || ip.isNull())
            continue;
        if (ip.address[0] == 0 || ip.address[0] == 127 || (ip.address[0] == 169 && ip.address[1] == 254))
            continue;
        const juce::String directedBcast = juce::String(ip.address[0]) + "."
                                         + juce::String(ip.address[1]) + "."
                                         + juce::String(ip.address[2]) + ".255";
        bcastTargets.addIfNotAlreadyThere(directedBcast);
    }

    for (const auto& target : bcastTargets)
        probe.write(target, 2222, kQuery, 5);

    const uint32_t deadline = juce::Time::getMillisecondCounter() + static_cast<uint32_t>(std::max(100, timeoutMs));
    char buf[512];
    while (juce::Time::getMillisecondCounter() < deadline)
    {
        if (probe.waitUntilReady(true, 40) != 1)
            continue;
        juce::String senderIp;
        int senderPort = 0;
        const int n = probe.read(buf, sizeof(buf) - 1, false, senderIp, senderPort);
        if (n <= 0)
            continue;
        buf[n] = '\0';
        const juce::String reply = juce::String::fromUTF8(buf, n).trim();
        if (!reply.startsWithIgnoreCase("WING"))
            continue;

        const auto parts = juce::StringArray::fromTokens(reply, ",", "");
        DiscoveredWingConsole info;
        info.ip = (parts.size() > 1 && parts[1].isNotEmpty()) ? parts[1].trim() : senderIp;
        info.name = (parts.size() > 2) ? parts[2].trim() : juce::String("WING");
        info.model = (parts.size() > 3) ? parts[3].trim() : juce::String("WING-Rack");
        info.serial = (parts.size() > 4) ? parts[4].trim() : juce::String();

        const bool duplicate = std::any_of(results.begin(), results.end(), [&](const DiscoveredWingConsole& existing)
        {
            return existing.ip == info.ip;
        });
        if (!duplicate)
            results.push_back(std::move(info));
    }
    return results;
}

} // namespace stage
