#include "OscRemoteServer.h"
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
    if (cursor < 0 || cursor >= totalSize)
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

bool isAllAsciiDigits(const juce::String& text) noexcept
{
    if (text.isEmpty())
        return false;
    for (int i = 0; i < text.length(); ++i)
    {
        const auto ch = text[i];
        if (ch < '0' || ch > '9')
            return false;
    }
    return true;
}

juce::String normalizeOscAddress(const juce::String& rawAddress)
{
    juce::String addr = rawAddress.trim();
    while (addr.length() > 1 && addr.endsWithChar('/'))
        addr = addr.dropLastCharacters(1);
    return addr;
}

juce::String formatArgText(char argType, int32_t intVal, float floatVal, const juce::String& strVal)
{
    switch (argType)
    {
        case 'i': return "Int " + juce::String(intVal);
        case 'f': return "Float " + juce::String(floatVal, 2);
        case 's': return "\"" + strVal + "\"";
        case 'T': return "True";
        case 'F': return "False";
        default:  return "(ohne Arg)";
    }
}

bool isReleaseValue(char argType, int32_t intVal, float floatVal, const juce::String& strVal) noexcept
{
    if (argType == 'i' && intVal == 0)
        return true;
    if (argType == 'f' && (!std::isfinite(floatVal) || floatVal <= 0.0f))
        return true;
    if (argType == 'F')
        return true;
    if (argType == 's')
    {
        const auto t = strVal.trim();
        if (t == "0" || t.equalsIgnoreCase("false"))
            return true;
    }
    return false;
}

bool isLoopbackIp(const juce::String& normIp) noexcept
{
    return normIp == "127.0.0.1" || normIp == "::1" || normIp.equalsIgnoreCase("localhost");
}

juce::String findSenderNameInConfig(const OscRemoteConfig& cfg, const juce::String& normIp)
{
    if (normIp.isEmpty())
        return {};
    for (const auto& s : cfg.allowedSenders)
    {
        if (OscRemoteServer::normalizeIpAddress(s.ipAddress) == normIp && s.name.trim().isNotEmpty())
            return s.name.trim();
    }
    return {};
}

} // namespace

juce::String OscRemoteServer::normalizeIpAddress(const juce::String& rawIp)
{
    juce::String ip = rawIp.trim();
    if (ip.startsWithIgnoreCase("::ffff:"))
        ip = ip.substring(7).trim();
    return ip;
}

juce::String OscRemoteServer::buildFilterSummary(const OscRemoteConfig& cfg)
{
    if (!cfg.ipFilterEnabled)
        return "Alle";

    const juce::String activeIp = normalizeIpAddress(cfg.activeSenderFilterIp);
    if (activeIp.isNotEmpty())
    {
        const juce::String name = findSenderNameInConfig(cfg, activeIp);
        return "Nur " + (name.isNotEmpty() ? name : activeIp);
    }

    int configuredCount = 0;
    for (const auto& s : cfg.allowedSenders)
        if (normalizeIpAddress(s.ipAddress).isNotEmpty())
            ++configuredCount;

    if (configuredCount == 0)
        return "Keine IP (alles blockiert)";
    return "Eingetragene (" + juce::String(configuredCount) + ")";
}

juce::String OscRemoteServer::resolveSenderDisplayName(const juce::String& senderIp) const
{
    const juce::String normIp = normalizeIpAddress(senderIp);
    std::lock_guard<std::mutex> lk(stateMutex);
    const juce::String name = findSenderNameInConfig(config, normIp);
    return name.isNotEmpty() ? name : (normIp.isNotEmpty() ? normIp : senderIp);
}

OscRemoteServer::OscRemoteServer(SongLibraryManager& libraryRef)
    : juce::Thread("StagePlayer-OscRemote"),
      library(libraryRef),
      aliveToken(std::make_shared<std::atomic<bool>>(true))
{
    status.lastMessage = "OSC-Fernsteuerung deaktiviert";
}

OscRemoteServer::~OscRemoteServer()
{
    aliveToken->store(false, std::memory_order_release);
    stop();
}

juce::MemoryBlock OscRemoteServer::buildOscMessageNoArg(const juce::String& address)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    appendPaddedOscString(mb, ",");
    return mb;
}

juce::MemoryBlock OscRemoteServer::buildOscMessageInt(const juce::String& address, int32_t value)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    appendPaddedOscString(mb, ",i");
    const uint32_t be = swap32IfLittleEndian(static_cast<uint32_t>(value));
    mb.append(&be, 4);
    return mb;
}

juce::MemoryBlock OscRemoteServer::buildOscMessageFloat(const juce::String& address, float value)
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

juce::MemoryBlock OscRemoteServer::buildOscMessageString(const juce::String& address, const juce::String& value)
{
    juce::MemoryBlock mb;
    appendPaddedOscString(mb, address);
    appendPaddedOscString(mb, ",s");
    appendPaddedOscString(mb, value);
    return mb;
}

bool OscRemoteServer::sendRawPacket(const juce::String& targetHost, int port, const juce::MemoryBlock& packet)
{
    if (packet.isEmpty() || port < 1 || port > 65535)
        return false;

    const juce::String host = targetHost.trim().isEmpty() ? juce::String("127.0.0.1") : targetHost.trim();
    juce::DatagramSocket sender(true);
    sender.setEnablePortReuse(true);
    if (!sender.bindToPort(0))
        return false;

    const int written = sender.write(host, port, packet.getData(), static_cast<int>(packet.getSize()));
    return written == static_cast<int>(packet.getSize());
}

void OscRemoteServer::stop()
{
    running.store(false, std::memory_order_release);
    if (isThreadRunning())
    {
        signalThreadShouldExit();
        stopThread(1500);
    }

    std::scoped_lock lk(socketMutex, stateMutex);
    if (socket != nullptr)
    {
        socket->shutdown();
        socket.reset();
    }
    status.listening = false;
}

void OscRemoteServer::applyConfig(const OscRemoteConfig& newConfig)
{
    OscRemoteConfig clean = newConfig;
    clean.listenPort = juce::jlimit(1024, 65535, clean.listenPort);
    clean.activeSenderFilterIp = normalizeIpAddress(clean.activeSenderFilterIp);

    std::vector<OscAllowedSender> sanitizedSenders;
    sanitizedSenders.reserve(clean.allowedSenders.size());
    for (const auto& s : clean.allowedSenders)
    {
        OscAllowedSender entry;
        entry.name = s.name.trim();
        entry.ipAddress = normalizeIpAddress(s.ipAddress);
        if (entry.name.isNotEmpty() || entry.ipAddress.isNotEmpty())
            sanitizedSenders.push_back(std::move(entry));
    }
    clean.allowedSenders = std::move(sanitizedSenders);

    const juce::String filterSummary = buildFilterSummary(clean);

    bool needSocketRestart = true;
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        const bool sameEnabled = (config.enabled == clean.enabled);
        const bool samePort    = (config.listenPort == clean.listenPort);
        const bool isActiveOk  = !clean.enabled || !networkThreadEnabled || status.listening;
        if (sameEnabled && samePort && isActiveOk)
        {
            needSocketRestart = false;
            config = clean;
            status.allowTransport = clean.allowTransport;
            status.targetActivePlaylist = clean.targetActivePlaylist;
            status.ipFilterEnabled = clean.ipFilterEnabled;
            status.activeFilterSummary = filterSummary;
            status.dryRun = dryRunMonitorAtom.load(std::memory_order_acquire);
        }
    }

    if (!needSocketRestart)
        return;

    stop();

    {
        std::lock_guard<std::mutex> lk(stateMutex);
        config = clean;
        status.enabled = clean.enabled;
        status.listening = false;
        status.listenPort = clean.listenPort;
        status.allowTransport = clean.allowTransport;
        status.targetActivePlaylist = clean.targetActivePlaylist;
        status.ipFilterEnabled = clean.ipFilterEnabled;
        status.activeFilterSummary = filterSummary;
        status.dryRun = dryRunMonitorAtom.load(std::memory_order_acquire);
        status.lastError.clear();

        if (!clean.enabled)
        {
            status.lastMessage = "OSC-Fernsteuerung deaktiviert";
            return;
        }
    }

    if (!networkThreadEnabled)
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        status.lastMessage = "OSC aktiv (Testmodus ohne Socket)";
        return;
    }

    auto newSock = std::make_unique<juce::DatagramSocket>(true); // Broadcast-Empfang aktiviert
    newSock->setEnablePortReuse(true);
    if (!newSock->bindToPort(clean.listenPort))
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        status.listening = false;
        status.lastError = "UDP-Port " + juce::String(clean.listenPort)
            + juce::String::fromUTF8(" konnte nicht ge\xc3\xb6""ffnet werden (bereits belegt?)");
        status.lastMessage = status.lastError;
        return;
    }

    {
        std::scoped_lock lk(socketMutex, stateMutex);
        socket = std::move(newSock);
        status.listening = true;
        status.lastError.clear();
        status.lastMessage = "Lauscht auf UDP-Port " + juce::String(clean.listenPort);
    }

    running.store(true, std::memory_order_release);
    startThread();
}

OscRemoteConfig OscRemoteServer::getConfig() const
{
    std::lock_guard<std::mutex> lk(stateMutex);
    return config;
}

OscRemoteStatus OscRemoteServer::getStatus() const
{
    std::lock_guard<std::mutex> lk(stateMutex);
    OscRemoteStatus copy = status;
    copy.dryRun = dryRunMonitorAtom.load(std::memory_order_acquire);
    return copy;
}

void OscRemoteServer::setDryRunMonitorMode(bool enabled) noexcept
{
    dryRunMonitorAtom.store(enabled, std::memory_order_release);
    std::lock_guard<std::mutex> lk(stateMutex);
    status.dryRun = enabled;
}

std::vector<OscLogEntry> OscRemoteServer::getRecentLog() const
{
    std::lock_guard<std::mutex> lk(logMutex);
    return logEntries;
}

void OscRemoteServer::clearLog()
{
    std::lock_guard<std::mutex> lk(logMutex);
    logEntries.clear();
}

double OscRemoteServer::getNowMs() const noexcept
{
    const double overrideMs = testClockOverrideMs.load(std::memory_order_acquire);
    return (overrideMs >= 0.0) ? overrideMs : juce::Time::getMillisecondCounterHiRes();
}

void OscRemoteServer::processIncomingPacketForTest(const void* data, int size, const juce::String& senderIp)
{
    parseAndDispatchPacket(data, size, senderIp, 0);
}

void OscRemoteServer::run()
{
    uint8_t buffer[4096];

    while (!threadShouldExit() && running.load(std::memory_order_acquire))
    {
        if (socket == nullptr)
            break;

        const int ready = socket->waitUntilReady(true, 100);
        if (ready <= 0)
            continue;

        if (threadShouldExit() || !running.load(std::memory_order_acquire))
            break;

        juce::String senderIp;
        int senderPort = 0;
        const int bytesRead = socket->read(buffer, static_cast<int>(sizeof(buffer)), false, senderIp, senderPort);
        if (bytesRead <= 0)
            continue;

        parseAndDispatchPacket(buffer, bytesRead, senderIp.isNotEmpty() ? senderIp : juce::String("UDP"), 0);
    }
}

void OscRemoteServer::parseAndDispatchPacket(const void* data, int size, const juce::String& senderIp, int depth)
{
    if (data == nullptr || size < 4 || depth > 4)
        return;

    const char* bytes = static_cast<const char*>(data);

    // OSC #bundle (rekursiv bis Tiefe 4)
    if (size >= 16 && std::memcmp(bytes, "#bundle\0", 8) == 0)
    {
        int cursor = 16; // "#bundle\0" (8) + Timetag (8)
        while (cursor + 4 <= size)
        {
            uint32_t elemBe = 0;
            std::memcpy(&elemBe, bytes + cursor, 4);
            const uint32_t elemSize = swap32IfLittleEndian(elemBe);
            cursor += 4;
            if (elemSize == 0 || elemSize > static_cast<uint32_t>(size - cursor))
                break;
            parseAndDispatchPacket(bytes + cursor, static_cast<int>(elemSize), senderIp, depth + 1);
            cursor += static_cast<int>(elemSize);
        }
        return;
    }

    int cursor = 0;
    juce::String address;
    if (readPaddedOscString(bytes, size, cursor, address) != 0 || !address.startsWithChar('/'))
        return;

    ParsedOscMessage msg;
    msg.senderIp = senderIp;
    msg.address = address;

    if (cursor < size)
    {
        juce::String typeTags;
        if (readPaddedOscString(bytes, size, cursor, typeTags) == 0 && typeTags.startsWithChar(','))
        {
            for (int idx = 1; idx < typeTags.length(); ++idx)
            {
                const char tag = static_cast<char>(typeTags[idx]);
                if (tag == 's')
                {
                    if (readPaddedOscString(bytes, size, cursor, msg.strVal) != 0)
                        break;
                    if (msg.argType == '\0')
                        msg.argType = 's';
                }
                else if (tag == 'i')
                {
                    if (cursor + 4 > size)
                        break;
                    uint32_t rawBe = 0;
                    std::memcpy(&rawBe, bytes + cursor, 4);
                    cursor += 4;
                    msg.intVal = static_cast<int32_t>(swap32IfLittleEndian(rawBe));
                    msg.floatVal = static_cast<float>(msg.intVal);
                    msg.argType = 'i';
                }
                else if (tag == 'f')
                {
                    if (cursor + 4 > size)
                        break;
                    uint32_t rawBe = 0;
                    std::memcpy(&rawBe, bytes + cursor, 4);
                    cursor += 4;
                    const uint32_t hostBits = swap32IfLittleEndian(rawBe);
                    std::memcpy(&msg.floatVal, &hostBits, sizeof(float));
                    msg.intVal = std::isfinite(msg.floatVal)
                        ? static_cast<int32_t>(std::lround(msg.floatVal))
                        : 0;
                    msg.argType = 'f';
                }
                else if (tag == 'T')
                {
                    if (msg.argType == '\0')
                    {
                        msg.argType = 'T';
                        msg.intVal = 1;
                        msg.floatVal = 1.0f;
                    }
                }
                else if (tag == 'F')
                {
                    if (msg.argType == '\0')
                    {
                        msg.argType = 'F';
                        msg.intVal = 0;
                        msg.floatVal = 0.0f;
                    }
                }
                else
                {
                    break;
                }
            }
        }
    }

    dispatchParsedMessage(std::move(msg));
}

void OscRemoteServer::dispatchParsedMessage(ParsedOscMessage msg)
{
    if (dispatchOnMessageThread.load(std::memory_order_acquire))
    {
        juce::MessageManager::callAsync([alive = aliveToken, this, payload = std::move(msg)]()
        {
            if (!alive->load(std::memory_order_acquire))
                return;
            handleParsedMessage(payload);
        });
    }
    else
    {
        handleParsedMessage(msg);
    }
}

void OscRemoteServer::appendLogEntry(const ParsedOscMessage& msg,
                                     const juce::String& senderName,
                                     const juce::String& resolvedActionText,
                                     bool matchedAction,
                                     bool dryRunBlocked,
                                     bool filteredOut)
{
    OscLogEntry entry;
    entry.timestampMs = juce::Time::currentTimeMillis();
    entry.senderIp = normalizeIpAddress(msg.senderIp);
    entry.senderName = senderName;
    entry.address = msg.address;
    entry.argText = formatArgText(msg.argType, msg.intVal, msg.floatVal, msg.strVal);
    entry.resolvedActionText = resolvedActionText;
    entry.matchedAction = matchedAction;
    entry.dryRunBlocked = dryRunBlocked;
    entry.filteredOut = filteredOut;

    {
        std::lock_guard<std::mutex> lk(logMutex);
        logEntries.push_back(entry);
        if (logEntries.size() > kMaxLogEntries)
        {
            const auto excess = static_cast<std::ptrdiff_t>(logEntries.size() - kMaxLogEntries);
            logEntries.erase(logEntries.begin(), logEntries.begin() + excess);
        }
    }

    {
        std::lock_guard<std::mutex> lk(stateMutex);
        status.lastMessage = msg.address + " -> " + resolvedActionText;
    }

    if (onOscLogEvent)
        onOscLogEvent(entry);
}

void OscRemoteServer::handleSongIdSelection(const ParsedOscMessage& msg,
                                            const juce::String& senderName,
                                            int songId,
                                            bool targetPlaylist,
                                            bool dryRun)
{
    if (songId < 1)
    {
        appendLogEntry(msg, senderName, juce::String::fromUTF8("Ung\xc3\xbcltige Song-ID (< 1)"), false, false);
        return;
    }

    if (targetPlaylist)
    {
        const juce::String desc = "Song-ID " + juce::String(songId) + " [Playlist]";
        if (dryRun)
        {
            appendLogEntry(msg, senderName, desc, true, true);
            return;
        }
        {
            std::lock_guard<std::mutex> lk(stateMutex);
            ++status.matchedCount;
        }
        appendLogEntry(msg, senderName, desc, true, false);
        if (onRequestSelectSongByNumber)
            onRequestSelectSongByNumber(songId, true);
        return;
    }

    const auto* item = library.getByLibraryNumber(songId);
    if (item != nullptr)
    {
        const juce::String desc = "Song-ID " + juce::String(songId) + " (" + item->title + ") [Bibliothek]";
        if (dryRun)
        {
            appendLogEntry(msg, senderName, desc, true, true);
            return;
        }
        {
            std::lock_guard<std::mutex> lk(stateMutex);
            ++status.matchedCount;
        }
        appendLogEntry(msg, senderName, desc, true, false);
        if (onRequestSelectSongByNumber)
            onRequestSelectSongByNumber(songId, false);
    }
    else
    {
        const juce::String idLabel = "ID " + juce::String(songId);
        appendLogEntry(msg, senderName, "Song-ID " + juce::String(songId) + " nicht gefunden", false, false);
        if (!dryRun && onSongNotFound)
            onSongNotFound(idLabel, msg.senderIp);
    }
}

void OscRemoteServer::handleParsedMessage(const ParsedOscMessage& msg)
{
    const juce::String normIp = normalizeIpAddress(msg.senderIp);
    const bool loopback = isLoopbackIp(normIp);

    OscRemoteConfig cfg;
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        cfg = config;
        ++status.rxCount;
        if (!loopback && normIp.isNotEmpty() && normIp != "UDP")
            status.lastExternalSenderIp = normIp;
    }

    activityPulseAtom.store(1.0f, std::memory_order_relaxed);
    const juce::String senderName = findSenderNameInConfig(cfg, normIp);

    // Sender-IP-Filter (lokaler Selbsttest 127.0.0.1 / ::1 bleibt immer erlaubt)
    if (cfg.ipFilterEnabled && !loopback)
    {
        bool allowed = false;
        const juce::String activeIp = normalizeIpAddress(cfg.activeSenderFilterIp);
        if (activeIp.isNotEmpty())
        {
            allowed = (normIp == activeIp);
        }
        else
        {
            for (const auto& s : cfg.allowedSenders)
            {
                const juce::String sIp = normalizeIpAddress(s.ipAddress);
                if (sIp.isNotEmpty() && sIp == normIp)
                {
                    allowed = true;
                    break;
                }
            }
        }

        if (!allowed)
        {
            appendLogEntry(msg, senderName, "Blockiert (Filter: " + buildFilterSummary(cfg) + ")", false, false, true);
            return;
        }
    }

    const bool dryRun = dryRunMonitorAtom.load(std::memory_order_acquire);

    const juce::String normAddr = normalizeOscAddress(msg.address);
    const juce::String addrLower = normAddr.toLowerCase();

    auto selectByFolder = [&](const SongLibraryItem& item)
    {
        const juce::String desc = juce::String::fromUTF8("Song gew\xc3\xa4hlt: ") + item.title;
        if (dryRun)
        {
            appendLogEntry(msg, senderName, desc, true, true);
            return;
        }
        {
            std::lock_guard<std::mutex> lk(stateMutex);
            ++status.matchedCount;
        }
        appendLogEntry(msg, senderName, desc, true, false);
        if (onRequestSelectSongByFolder)
            onRequestSelectSongByFolder(item.folderName);
    };

    // 1. Songauswahl: /stageplayer/song/id
    if (addrLower == "/stageplayer/song/id")
    {
        int songId = -1;
        if (msg.argType == 'i')
            songId = msg.intVal;
        else if (msg.argType == 'f' && std::isfinite(msg.floatVal))
            songId = static_cast<int>(std::lround(msg.floatVal));
        else if (msg.argType == 's' && isAllAsciiDigits(msg.strVal.trim()))
            songId = msg.strVal.trim().getIntValue();

        handleSongIdSelection(msg, senderName, songId, cfg.targetActivePlaylist, dryRun);
        return;
    }

    // 2. Songauswahl: /stageplayer/song/name
    if (addrLower == "/stageplayer/song/name")
    {
        const juce::String q = msg.strVal.trim();
        if (msg.argType != 's' || q.isEmpty())
        {
            appendLogEntry(msg, senderName, "Fehlender Songname (String erwartet)", false, false);
            return;
        }

        if (const auto* item = library.findByNameOrFolder(q))
        {
            selectByFolder(*item);
        }
        else
        {
            appendLogEntry(msg, senderName, "Song nicht gefunden: \"" + q + "\"", false, false);
            if (!dryRun && onSongNotFound)
                onSongNotFound(q, msg.senderIp);
        }
        return;
    }

    // 3. Songauswahl: /stageplayer/song (Name oder ID)
    if (addrLower == "/stageplayer/song")
    {
        if (msg.argType == 'i')
        {
            handleSongIdSelection(msg, senderName, msg.intVal, cfg.targetActivePlaylist, dryRun);
            return;
        }
        if (msg.argType == 'f')
        {
            const int songId = std::isfinite(msg.floatVal) ? static_cast<int>(std::lround(msg.floatVal)) : -1;
            handleSongIdSelection(msg, senderName, songId, cfg.targetActivePlaylist, dryRun);
            return;
        }
        if (msg.argType == 's')
        {
            const juce::String q = msg.strVal.trim();
            if (q.isEmpty())
            {
                appendLogEntry(msg, senderName, "Leerer Songname", false, false);
                return;
            }
            // Zuerst per Name suchen (z. B. Songtitel "1999"), dann Fallback auf Song-ID
            if (const auto* item = library.findByNameOrFolder(q))
            {
                selectByFolder(*item);
                return;
            }
            if (isAllAsciiDigits(q))
            {
                handleSongIdSelection(msg, senderName, q.getIntValue(), cfg.targetActivePlaylist, dryRun);
                return;
            }
            appendLogEntry(msg, senderName, "Song nicht gefunden: \"" + q + "\"", false, false);
            if (!dryRun && onSongNotFound)
                onSongNotFound(q, msg.senderIp);
            return;
        }

        appendLogEntry(msg, senderName, juce::String::fromUTF8("Fehlendes oder ung\xc3\xbcltiges Argument"), false, false);
        return;
    }

    // 4. Songauswahl Kurzform: /stageplayer/song/<id-oder-name>
    if (addrLower.startsWith("/stageplayer/song/"))
    {
        const juce::String rest = normAddr.substring(18).trim();
        if (rest.isEmpty())
        {
            appendLogEntry(msg, senderName, "Leeres Song-Suffix", false, false);
            return;
        }

        if (isAllAsciiDigits(rest))
        {
            // Zuerst per Name suchen (z. B. Songtitel "1999"), sonst als Song-ID behandeln
            if (const auto* byName = library.findByNameOrFolder(rest))
            {
                selectByFolder(*byName);
                return;
            }
            handleSongIdSelection(msg, senderName, rest.getIntValue(), cfg.targetActivePlaylist, dryRun);
            return;
        }

        if (const auto* item = library.findByNameOrFolder(rest))
        {
            selectByFolder(*item);
        }
        else
        {
            appendLogEntry(msg, senderName, "Song nicht gefunden: \"" + rest + "\"", false, false);
            if (!dryRun && onSongNotFound)
                onSongNotFound(rest, msg.senderIp);
        }
        return;
    }

    // 5. Transport: /stageplayer/startstop
    if (addrLower == "/stageplayer/startstop")
    {
        if (!cfg.allowTransport)
        {
            appendLogEntry(msg, senderName, "Transport per OSC deaktiviert", false, false);
            return;
        }
        if (isReleaseValue(msg.argType, msg.intVal, msg.floatVal, msg.strVal))
        {
            appendLogEntry(msg, senderName, "Release (0) ignoriert", false, false);
            return;
        }
        if (dryRun)
        {
            appendLogEntry(msg, senderName, "Start/Stopp-Toggle", true, true);
            return;
        }
        {
            std::lock_guard<std::mutex> lk(stateMutex);
            ++status.matchedCount;
        }
        appendLogEntry(msg, senderName, "Start/Stopp-Toggle", true, false);
        if (onRequestStartStopToggle)
            onRequestStartStopToggle(msg.senderIp);
        return;
    }

    // 6. Transport: /stageplayer/havarie (Alias /stageplayer/havarie/mute)
    if (addrLower == "/stageplayer/havarie" || addrLower == "/stageplayer/havarie/mute")
    {
        if (!cfg.allowTransport)
        {
            appendLogEntry(msg, senderName, "Transport per OSC deaktiviert", false, false);
            return;
        }
        if (isReleaseValue(msg.argType, msg.intVal, msg.floatVal, msg.strVal))
        {
            appendLogEntry(msg, senderName, "Release (0) ignoriert", false, false);
            return;
        }
        if (dryRun)
        {
            appendLogEntry(msg, senderName, "Havarie-Mute-Toggle", true, true);
            return;
        }

        const double nowMs = getNowMs();
        const double debounceUntil = havarieDebounceUntilMsAtom.load(std::memory_order_acquire);
        if (nowMs < debounceUntil)
        {
            appendLogEntry(msg, senderName, "Havarie-Toggle im Prellschutz ignoriert", false, false);
            return;
        }
        havarieDebounceUntilMsAtom.store(nowMs + kHavarieDebounceMs, std::memory_order_release);

        {
            std::lock_guard<std::mutex> lk(stateMutex);
            ++status.matchedCount;
        }
        appendLogEntry(msg, senderName, "Havarie-Mute-Toggle", true, false);
        if (onRequestHavarieMuteToggle)
            onRequestHavarieMuteToggle(msg.senderIp);
        return;
    }

    // 7. Alle anderen Pfade (inkl. /stageplayer/next, /stageplayer/prev) werden ignoriert
    appendLogEntry(msg, senderName, "Unbekannter OSC-Pfad (ignoriert)", false, false);
}

} // namespace stage
