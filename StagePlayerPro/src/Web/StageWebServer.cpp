#include "StageWebServer.h"
#include "WebAppHtml.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#if ! JUCE_WINDOWS
 #include <csignal>
#endif

namespace stage
{

namespace
{

constexpr uint32_t rol32(uint32_t val, unsigned int bits) noexcept
{
    return (val << bits) | (val >> (32U - bits));
}

std::array<uint8_t, 20> computeSha1Digest(const uint8_t* input, size_t byteLen)
{
    uint32_t h0 = 0x67452301U;
    uint32_t h1 = 0xEFCDAB89U;
    uint32_t h2 = 0x98BADCFEU;
    uint32_t h3 = 0x10325476U;
    uint32_t h4 = 0xC3D2E1F0U;

    const uint64_t bitLen = static_cast<uint64_t>(byteLen) * 8ULL;
    const size_t padLen = ((byteLen + 9 + 63) / 64) * 64;
    std::vector<uint8_t> padded(padLen, 0);
    if (byteLen > 0)
        std::memcpy(padded.data(), input, byteLen);
    padded[byteLen] = 0x80U;

    for (int i = 0; i < 8; ++i)
        padded[padLen - 1 - static_cast<size_t>(i)] = static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFULL);

    uint32_t w[80] {};
    for (size_t chunk = 0; chunk < padLen; chunk += 64)
    {
        for (int i = 0; i < 16; ++i)
        {
            const size_t o = chunk + static_cast<size_t>(i * 4);
            w[i] = (static_cast<uint32_t>(padded[o]) << 24)
                 | (static_cast<uint32_t>(padded[o + 1]) << 16)
                 | (static_cast<uint32_t>(padded[o + 2]) << 8)
                 | (static_cast<uint32_t>(padded[o + 3]));
        }
        for (int i = 16; i < 80; ++i)
            w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

        uint32_t a = h0;
        uint32_t b = h1;
        uint32_t c = h2;
        uint32_t d = h3;
        uint32_t e = h4;

        for (int i = 0; i < 80; ++i)
        {
            uint32_t f = 0;
            uint32_t k = 0;
            if (i < 20)
            {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999U;
            }
            else if (i < 40)
            {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1U;
            }
            else if (i < 60)
            {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCU;
            }
            else
            {
                f = b ^ c ^ d;
                k = 0xCA62C1D6U;
            }

            const uint32_t temp = rol32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol32(b, 30);
            b = a;
            a = temp;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    std::array<uint8_t, 20> out {};
    const uint32_t words[5] = { h0, h1, h2, h3, h4 };
    for (int i = 0; i < 5; ++i)
    {
        out[static_cast<size_t>(i * 4 + 0)] = static_cast<uint8_t>((words[i] >> 24) & 0xFFU);
        out[static_cast<size_t>(i * 4 + 1)] = static_cast<uint8_t>((words[i] >> 16) & 0xFFU);
        out[static_cast<size_t>(i * 4 + 2)] = static_cast<uint8_t>((words[i] >> 8) & 0xFFU);
        out[static_cast<size_t>(i * 4 + 3)] = static_cast<uint8_t>(words[i] & 0xFFU);
    }
    return out;
}

std::string trimAscii(std::string s)
{
    auto isSpace = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && isSpace(static_cast<unsigned char>(s.front())))
        s.erase(s.begin());
    while (!s.empty() && isSpace(static_cast<unsigned char>(s.back())))
        s.pop_back();
    return s;
}

std::string toLowerAscii(std::string s)
{
    for (char& ch : s)
    {
        if (ch >= 'A' && ch <= 'Z')
            ch = static_cast<char>(ch - 'A' + 'a');
    }
    return s;
}

bool isPrivateLanIpv4(const juce::String& ip)
{
    if (ip.startsWith("192.168.") || ip.startsWith("10."))
        return true;
    if (ip.startsWith("172."))
    {
        const auto parts = juce::StringArray::fromTokens(ip, ".", "");
        if (parts.size() == 4)
        {
            const int second = parts[1].getIntValue();
            return second >= 16 && second <= 31;
        }
    }
    return false;
}

} // namespace

StageWebServer::StageWebServer() = default;

StageWebServer::~StageWebServer()
{
    stop();
}

juce::String StageWebServer::computeWebSocketAcceptKey(const juce::String& clientKey)
{
    const std::string combined = clientKey.trim().toStdString() + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    const auto digest = computeSha1Digest(reinterpret_cast<const uint8_t*>(combined.data()), combined.size());
    return juce::Base64::toBase64(digest.data(), digest.size());
}

juce::String StageWebServer::describeWebClient(const juce::String& peerIp, const juce::String& userAgent)
{
    juce::String cleanIp = peerIp.trim();
    if (cleanIp.startsWithIgnoreCase("::ffff:"))
        cleanIp = cleanIp.substring(7);

    const juce::String ua = userAgent.toLowerCase();
    juce::String device = "Browser";
    if (ua.contains("ipad"))
        device = "iPad";
    else if (ua.contains("iphone"))
        device = "iPhone";
    else if (ua.contains("android"))
        device = "Android";
    else if (ua.contains("macintosh") || ua.contains("mac os x"))
        device = "macOS";
    else if (ua.contains("windows"))
        device = "Windows";
    else if (ua.contains("linux"))
        device = "Linux";

    if (cleanIp.isNotEmpty())
        return "Web-Remote (" + device + " / " + cleanIp + ")";
    return "Web-Remote (" + device + ")";
}

juce::StringArray StageWebServer::getLocalIpv4Addresses()
{
    juce::StringArray privateLan;
    juce::StringArray otherV4;

    const auto allAddrs = juce::IPAddress::getAllAddresses(false);
    for (const auto& addr : allAddrs)
    {
        if (addr.isIPv6 || addr.isNull() || addr == juce::IPAddress::local())
            continue;

        const juce::String text = addr.toString();
        if (text.startsWith("127."))
            continue;

        if (text.startsWith("169.254."))
            otherV4.addIfNotAlreadyThere(text);
        else if (isPrivateLanIpv4(text))
            privateLan.addIfNotAlreadyThere(text);
        else
            otherV4.addIfNotAlreadyThere(text);
    }

    juce::StringArray result;
    for (const auto& s : privateLan)
        result.addIfNotAlreadyThere(s);
    for (const auto& s : otherV4)
        result.addIfNotAlreadyThere(s);

    if (result.isEmpty())
        result.add("127.0.0.1");
    else
        result.addIfNotAlreadyThere("127.0.0.1");

    return result;
}

bool StageWebServer::start(int port, const juce::String& bindAddress)
{
    stop();

   #if ! JUCE_WINDOWS
    // Verhindert Prozess-Abbruch durch SIGPIPE, falls ein Tablet mitten im Schreiben die WLAN-Verbindung verliert
    std::signal(SIGPIPE, SIG_IGN);
   #endif

    const int safePort = juce::jlimit(1024, 65535, port);
    auto listener = std::make_unique<juce::StreamingSocket>();
    if (!listener->createListener(safePort, bindAddress))
        return false;

    listenSocket = std::move(listener);
    activePort.store(safePort, std::memory_order_release);
    connectedWsClients.store(0, std::memory_order_release);
    running.store(true, std::memory_order_release);

    acceptThread = std::thread([this]() { acceptLoop(); });
    maintenanceThread = std::thread([this]() { maintenanceLoop(); });
    return true;
}

void StageWebServer::stop()
{
    running.store(false, std::memory_order_release);

    if (acceptThread.joinable())
        acceptThread.join();

    if (listenSocket != nullptr)
    {
        listenSocket->close();
        listenSocket.reset();
    }

    if (maintenanceThread.joinable())
        maintenanceThread.join();

    // Alle Client-Threads beenden ihre 15-ms-Poll-Schleife selbstständig und schließen ihren Socket exklusiv
    pruneFinishedSessions(true);
    connectedWsClients.store(0, std::memory_order_release);
}

void StageWebServer::setCallbacks(WebServerCallbacks newCallbacks)
{
    std::lock_guard<std::mutex> lock(callbackMutex);
    callbacks = std::move(newCallbacks);
}

void StageWebServer::publishFullStateJson(const juce::String& stateJsonUtf8)
{
    std::lock_guard<std::mutex> lock(stateMutex);
    cachedFullStateJson = stateJsonUtf8.toRawUTF8();
    ++stateGeneration;
}

void StageWebServer::updateTelemetry(const WebTelemetryPacket& packet)
{
    std::lock_guard<std::mutex> lock(telemetryMutex);
    latestTelemetry = packet;
    telemetryDirty = true;
}

void StageWebServer::sendNoticeToClients(const juce::String& messageText)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("type", "notice");
    obj->setProperty("text", messageText);
    const std::string json = juce::JSON::toString(juce::var(obj), true).toRawUTF8();

    std::lock_guard<std::mutex> lock(sessionsMutex);
    for (auto& s : sessions)
    {
        if (!s->finished.load(std::memory_order_acquire) && s->isWebSocket.load(std::memory_order_acquire))
        {
            std::lock_guard<std::mutex> outLock(s->outMutex);
            if (s->pendingNotices.size() < 16)
                s->pendingNotices.push_back(json);
        }
    }
}

void StageWebServer::acceptLoop()
{
    while (running.load(std::memory_order_acquire))
    {
        if (listenSocket == nullptr)
            break;

        // listenSocket wird exklusiv von acceptLoop genutzt bis acceptThread gejoint wurde
        const int ready = listenSocket->waitUntilReady(true, 100);
        if (!running.load(std::memory_order_acquire))
            break;

        if (ready <= 0)
            continue;

        auto* rawClient = listenSocket->waitForNextConnection();
        if (rawClient == nullptr)
            continue;

        if (!running.load(std::memory_order_acquire))
        {
            rawClient->close();
            delete rawClient;
            break;
        }

        auto session = std::make_shared<ClientSession>();
        session->socket.reset(rawClient);

        {
            std::lock_guard<std::mutex> lock(sessionsMutex);
            sessions.push_back(session);
        }

        session->worker = std::thread([this, session]()
        {
            handleClientSession(session);
        });
    }
}

void StageWebServer::maintenanceLoop()
{
    while (running.load(std::memory_order_acquire))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(40)); // ~25 Hz Takt
        if (!running.load(std::memory_order_acquire))
            break;

        // 1. Beendete Client-Threads sauber einsammeln (ohne jemals fremde Sockets anzufassen)
        pruneFinishedSessions(false);

        // 2. Verbundene WebSocket-Clients zählen
        int wsCount = 0;
        {
            std::lock_guard<std::mutex> lock(sessionsMutex);
            for (const auto& s : sessions)
            {
                if (!s->finished.load(std::memory_order_acquire) && s->isWebSocket.load(std::memory_order_acquire))
                    ++wsCount;
            }
        }
        connectedWsClients.store(wsCount, std::memory_order_release);

        if (wsCount <= 0)
            continue;

        // 3. Neue Telemetrie genau EINMAL pro 40ms-Tick zu JSON serialisieren;
        //    jeder Client-Worker-Thread liest diesen Snapshot selbstständig auf seinem eigenen Thread!
        WebTelemetryPacket telemetryCopy;
        bool hasTelemetry = false;
        {
            std::lock_guard<std::mutex> lock(telemetryMutex);
            if (telemetryDirty)
            {
                telemetryCopy = latestTelemetry;
                telemetryDirty = false;
                hasTelemetry = true;
            }
        }

        if (hasTelemetry)
        {
            std::string json = buildTelemetryJson(telemetryCopy);
            std::lock_guard<std::mutex> lock(telemetryMutex);
            cachedTelemetryJson = std::move(json);
            ++telemetryGeneration;
        }
    }
}

void StageWebServer::pruneFinishedSessions(bool forceJoinAll)
{
    std::vector<std::shared_ptr<ClientSession>> toJoin;
    {
        std::lock_guard<std::mutex> lock(sessionsMutex);
        auto it = sessions.begin();
        while (it != sessions.end())
        {
            if (forceJoinAll || (*it)->finished.load(std::memory_order_acquire))
            {
                toJoin.push_back(*it);
                it = sessions.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    // Niemals s->socket->close() hier aufrufen! Der Worker-Thread schließt seinen Socket
    // selbst exakt einmal vor dem Thread-Ende. Wir warten nur sauber auf worker.join().
    for (auto& s : toJoin)
    {
        if (s->worker.joinable())
            s->worker.join();
    }
}

void StageWebServer::handleClientSession(std::shared_ptr<ClientSession> session)
{
    // RAII-Wächter: stellt sicher, dass der Socket genau EINMAL auf diesem Worker-Thread
    // geschlossen wird und finished danach auf true gesetzt wird.
    struct SessionGuard
    {
        std::shared_ptr<ClientSession> s;
        ~SessionGuard()
        {
            s->isWebSocket.store(false, std::memory_order_release);
            if (s->socket != nullptr)
            {
                s->socket->close();
                s->socket.reset();
            }
            s->finished.store(true, std::memory_order_release);
        }
    } guard { session };

    auto* sock = session->socket.get();
    if (sock == nullptr)
        return;

    // HTTP-Request-Header bis \r\n\r\n lesen (max. 16 KB)
    std::string reqBuf;
    reqBuf.reserve(1024);
    char chunk[512];
    int idleChecks = 0;

    while (running.load(std::memory_order_acquire))
    {
        const int ready = sock->waitUntilReady(true, 100);
        if (ready < 0)
            return;
        if (ready == 0)
        {
            if (++idleChecks > 30) // 3 Sekunden Header-Timeout
                return;
            continue;
        }

        const int bytesRead = sock->read(chunk, static_cast<int>(sizeof(chunk)), false);
        if (bytesRead <= 0)
            return;

        reqBuf.append(chunk, static_cast<size_t>(bytesRead));
        if (reqBuf.find("\r\n\r\n") != std::string::npos || reqBuf.size() > 16384)
            break;
    }

    const size_t headerEnd = reqBuf.find("\r\n\r\n");
    if (headerEnd == std::string::npos)
        return;

    // Request-Line & Header parsen
    const std::string headerBlock = reqBuf.substr(0, headerEnd);
    const size_t firstLineEnd = headerBlock.find("\r\n");
    const std::string requestLine = (firstLineEnd != std::string::npos) ? headerBlock.substr(0, firstLineEnd) : headerBlock;

    std::string method;
    std::string path;
    {
        const size_t sp1 = requestLine.find(' ');
        const size_t sp2 = (sp1 != std::string::npos) ? requestLine.find(' ', sp1 + 1) : std::string::npos;
        if (sp1 != std::string::npos && sp2 != std::string::npos)
        {
            method = requestLine.substr(0, sp1);
            path = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);
        }
    }

    const size_t qPos = path.find('?');
    if (qPos != std::string::npos)
        path = path.substr(0, qPos);

    std::string upgradeHeader;
    std::string wsKeyHeader;
    std::string userAgentHeader;
    if (firstLineEnd != std::string::npos)
    {
        size_t pos = firstLineEnd + 2;
        while (pos < headerBlock.size())
        {
            size_t next = headerBlock.find("\r\n", pos);
            if (next == std::string::npos)
                next = headerBlock.size();
            const std::string line = headerBlock.substr(pos, next - pos);
            const size_t colon = line.find(':');
            if (colon != std::string::npos)
            {
                const std::string key = toLowerAscii(trimAscii(line.substr(0, colon)));
                const std::string val = trimAscii(line.substr(colon + 1));
                if (key == "upgrade")
                    upgradeHeader = toLowerAscii(val);
                else if (key == "sec-websocket-key")
                    wsKeyHeader = val;
                else if (key == "user-agent")
                    userAgentHeader = val;
            }
            pos = next + 2;
        }
    }

    session->clientLabel = describeWebClient(
        sock->getHostName(),
        juce::String::fromUTF8(userAgentHeader.data(), static_cast<int>(userAgentHeader.size())));

    if (method != "GET")
    {
        sendHttpResponse(*sock, "HTTP/1.1 405 Method Not Allowed", "text/plain; charset=utf-8", "Method Not Allowed");
        return;
    }

    // Route 1: WebSocket-Upgrade (/ws)
    if (path == "/ws" && upgradeHeader.find("websocket") != std::string::npos && !wsKeyHeader.empty())
    {
        const juce::String acceptKey = computeWebSocketAcceptKey(juce::String(wsKeyHeader));
        const std::string handshake =
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + acceptKey.toStdString() + "\r\n"
            "\r\n";

        if (!sendAll(*sock, handshake.data(), handshake.size()))
            return;

        // Sofort aktuellen Vollzustand senden, damit das Tablet direkt rendert
        std::string initialState;
        uint64_t initialGen = 0;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            initialState = cachedFullStateJson;
            initialGen = stateGeneration;
        }

        if (!sendWebSocketFrame(*sock, 0x1U, initialState.data(), initialState.size()))
            return;

        session->lastSentStateGen = initialGen;
        session->isWebSocket.store(true, std::memory_order_release);
        connectedWsClients.fetch_add(1, std::memory_order_acq_rel);

        handleWebSocketLoop(session);

        session->isWebSocket.store(false, std::memory_order_release);
        const int prev = connectedWsClients.fetch_sub(1, std::memory_order_acq_rel);
        if (prev <= 0)
            connectedWsClients.store(0, std::memory_order_release);
        return;
    }

    // Route 2: JSON-API (/api/state)
    if (path == "/api/state")
    {
        std::string snapshot;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            snapshot = cachedFullStateJson;
        }
        sendHttpResponse(*sock, "HTTP/1.1 200 OK", "application/json; charset=utf-8", snapshot);
        return;
    }

    // Route 3: Haupt-Web-App (/)
    if (path == "/" || path == "/index.html")
    {
        const std::string html(getStageWebAppHtml());
        sendHttpResponse(*sock, "HTTP/1.1 200 OK", "text/html; charset=utf-8", html);
        return;
    }

    // Route 4: Browser-Icons sauber ohne Fehler quittieren
    if (path == "/favicon.ico" || path.find("apple-touch-icon") != std::string::npos)
    {
        sendHttpResponse(*sock, "HTTP/1.1 204 No Content", "text/plain", {});
        return;
    }

    sendHttpResponse(*sock, "HTTP/1.1 404 Not Found", "text/plain; charset=utf-8", "Not Found");
}

bool StageWebServer::readExact(juce::StreamingSocket& sock,
                               void* dst,
                               size_t count,
                               const std::atomic<bool>& keepRunning)
{
    auto* out = static_cast<uint8_t*>(dst);
    size_t got = 0;

    while (got < count)
    {
        if (!keepRunning.load(std::memory_order_acquire))
            return false;

        const int ready = sock.waitUntilReady(true, 100);
        if (ready < 0)
            return false;
        if (ready == 0)
            continue;

        const int n = sock.read(out + got, static_cast<int>(count - got), false);
        if (n <= 0)
            return false;

        got += static_cast<size_t>(n);
    }
    return true;
}

bool StageWebServer::flushPendingOutgoingFrames(const std::shared_ptr<ClientSession>& session)
{
    auto& sock = *session->socket;

    // 1. Vollzustand prüfen & senden, falls aktualisiert
    std::string stateToSend;
    uint64_t newStateGen = 0;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (stateGeneration != session->lastSentStateGen)
        {
            stateToSend = cachedFullStateJson;
            newStateGen = stateGeneration;
        }
    }
    if (!stateToSend.empty())
    {
        if (!sendWebSocketFrame(sock, 0x1U, stateToSend.data(), stateToSend.size()))
            return false;
        session->lastSentStateGen = newStateGen;
    }

    // 2. Toast-Hinweise senden
    std::deque<std::string> notices;
    {
        std::lock_guard<std::mutex> lock(session->outMutex);
        if (!session->pendingNotices.empty())
            notices.swap(session->pendingNotices);
    }
    for (const auto& msg : notices)
    {
        if (!sendWebSocketFrame(sock, 0x1U, msg.data(), msg.size()))
            return false;
    }

    // 3. Aktuelle Live-Telemetrie senden (immer nur den neuesten Snapshot -> kein Rückstau!)
    std::string telToSend;
    uint64_t newTelGen = 0;
    {
        std::lock_guard<std::mutex> lock(telemetryMutex);
        if (telemetryGeneration != session->lastSentTelemetryGen && !cachedTelemetryJson.empty())
        {
            telToSend = cachedTelemetryJson;
            newTelGen = telemetryGeneration;
        }
    }
    if (!telToSend.empty())
    {
        if (!sendWebSocketFrame(sock, 0x1U, telToSend.data(), telToSend.size()))
            return false;
        session->lastSentTelemetryGen = newTelGen;
    }

    return true;
}

void StageWebServer::handleWebSocketLoop(const std::shared_ptr<ClientSession>& session)
{
    auto& sock = *session->socket;
    std::string fragmentedMsg;

    while (running.load(std::memory_order_acquire))
    {
        // Zuerst alle anstehenden Server->Tablet Frames auf DIESEM Thread senden (keine readLock-Kollision!)
        if (!flushPendingOutgoingFrames(session))
            break;

        // Kurz (15 ms) auf eingehende Tablet->Server Bytes warten
        const int ready = sock.waitUntilReady(true, 15);
        if (ready < 0)
            break;
        if (ready == 0)
            continue;

        // Mindestens 2 Header-Bytes lesen
        uint8_t hdr[2] {};
        if (!readExact(sock, hdr, 2, running))
            break;

        const bool fin = (hdr[0] & 0x80U) != 0;
        const uint8_t opcode = hdr[0] & 0x0FU;
        const bool masked = (hdr[1] & 0x80U) != 0;
        uint64_t payloadLen = hdr[1] & 0x7FU;

        if (payloadLen == 126U)
        {
            uint8_t ext[2] {};
            if (!readExact(sock, ext, 2, running))
                break;
            payloadLen = (static_cast<uint64_t>(ext[0]) << 8) | static_cast<uint64_t>(ext[1]);
        }
        else if (payloadLen == 127U)
        {
            uint8_t ext[8] {};
            if (!readExact(sock, ext, 8, running))
                break;
            payloadLen = 0;
            for (int i = 0; i < 8; ++i)
                payloadLen = (payloadLen << 8) | static_cast<uint64_t>(ext[i]);
        }

        if (payloadLen > 65536ULL)
            break;

        uint8_t maskKey[4] {};
        if (masked)
        {
            if (!readExact(sock, maskKey, 4, running))
                break;
        }

        std::string payload(static_cast<size_t>(payloadLen), '\0');
        if (payloadLen > 0)
        {
            if (!readExact(sock, payload.data(), static_cast<size_t>(payloadLen), running))
                break;

            if (masked)
            {
                for (size_t i = 0; i < payload.size(); ++i)
                    payload[i] = static_cast<char>(static_cast<uint8_t>(payload[i]) ^ maskKey[i & 3U]);
            }
        }

        if (opcode == 0x8U) // Close
        {
            sendWebSocketFrame(sock, 0x8U, nullptr, 0);
            break;
        }
        if (opcode == 0x9U) // Ping -> Pong
        {
            if (!sendWebSocketFrame(sock, 0xAU, payload.data(), payload.size()))
                break;
            continue;
        }
        if (opcode == 0xAU) // Pong
        {
            continue;
        }

        if (opcode == 0x1U || opcode == 0x0U)
        {
            if (opcode == 0x1U)
                fragmentedMsg = payload;
            else
                fragmentedMsg += payload;

            if (fin && !fragmentedMsg.empty())
            {
                handleIncomingCommandJson(fragmentedMsg, session->clientLabel);
                fragmentedMsg.clear();
            }
        }
    }
}

void StageWebServer::dispatchAction(std::function<void()> fn)
{
    if (!fn)
        return;

    if (dispatchOnMessageThread)
    {
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
        {
            juce::ignoreUnused(mm);
            juce::MessageManager::callAsync(std::move(fn));
            return;
        }
    }
    fn();
}

void StageWebServer::handleIncomingCommandJson(const std::string& jsonText, const juce::String& clientLabel)
{
    const juce::var parsed = juce::JSON::parse(juce::String::fromUTF8(jsonText.data(), static_cast<int>(jsonText.size())));
    auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return;

    const juce::String cmd = obj->getProperty("cmd").toString();

    WebServerCallbacks cb;
    {
        std::lock_guard<std::mutex> lock(callbackMutex);
        cb = callbacks;
    }

    if (cmd == "start")
    {
        if (cb.onStartFromClient)
            dispatchAction([fn = cb.onStartFromClient, clientLabel]() { fn(clientLabel); });
        else if (cb.onStart)
            dispatchAction(cb.onStart);
    }
    else if (cmd == "stop")
    {
        if (cb.onStopFromClient)
            dispatchAction([fn = cb.onStopFromClient, clientLabel]() { fn(clientLabel); });
        else if (cb.onStop)
            dispatchAction(cb.onStop);
    }
    else if (cmd == "panic" && cb.onPanic)
    {
        dispatchAction(cb.onPanic);
    }
    else if (cmd == "step" && cb.onStepSong)
    {
        const int delta = static_cast<int>(obj->getProperty("delta"));
        dispatchAction([fn = cb.onStepSong, delta]() { fn(delta); });
    }
    else if (cmd == "selectLibrary" && cb.onSelectLibrarySong)
    {
        const juce::String folder = obj->getProperty("folder").toString();
        dispatchAction([fn = cb.onSelectLibrarySong, folder]() { fn(folder); });
    }
    else if (cmd == "selectPlaylist" && cb.onSelectPlaylistSong)
    {
        const juce::String folder = obj->getProperty("folder").toString();
        const juce::String uid = obj->getProperty("uid").toString();
        const int ordinal = static_cast<int>(obj->getProperty("ordinal"));
        dispatchAction([fn = cb.onSelectPlaylistSong, folder, uid, ordinal]() { fn(folder, uid, ordinal); });
    }
    else if (cmd == "selectActivePlaylist" && cb.onSelectActivePlaylist)
    {
        const int idx = static_cast<int>(obj->getProperty("index"));
        dispatchAction([fn = cb.onSelectActivePlaylist, idx]() { fn(idx); });
    }
    else if (cmd == "jumpRound" && cb.onJumpRound)
    {
        const int idx = static_cast<int>(obj->getProperty("roundIndex"));
        dispatchAction([fn = cb.onJumpRound, idx]() { fn(idx); });
    }
    else if (cmd == "setMute" && cb.onSetMute)
    {
        const int track = static_cast<int>(obj->getProperty("track"));
        const bool muted = static_cast<bool>(obj->getProperty("muted"));
        dispatchAction([fn = cb.onSetMute, track, muted]() { fn(track, muted); });
    }
    else if (cmd == "setSolo" && cb.onSetSolo)
    {
        const int track = static_cast<int>(obj->getProperty("track"));
        const bool solo = static_cast<bool>(obj->getProperty("solo"));
        dispatchAction([fn = cb.onSetSolo, track, solo]() { fn(track, solo); });
    }
    else if (cmd == "setGain" && cb.onSetGainDb)
    {
        const int track = static_cast<int>(obj->getProperty("track"));
        const float db = static_cast<float>(static_cast<double>(obj->getProperty("db")));
        dispatchAction([fn = cb.onSetGainDb, track, db]() { fn(track, db); });
    }
    else if (cmd == "setSongTrim" && cb.onSetSongTrimDb)
    {
        const juce::String trackId = obj->getProperty("trackId").toString();
        const float db = static_cast<float>(static_cast<double>(obj->getProperty("db")));
        const bool commit = obj->hasProperty("commit") ? static_cast<bool>(obj->getProperty("commit")) : true;
        dispatchAction([fn = cb.onSetSongTrimDb, trackId, db, commit]() { fn(trackId, db, commit); });
    }
    else if (cmd == "resetSongTrims" && cb.onResetAllSongTrims)
    {
        dispatchAction(cb.onResetAllSongTrims);
    }
    else if (cmd == "toggleMicBoost" && cb.onToggleMicBoost)
    {
        dispatchAction(cb.onToggleMicBoost);
    }
    else if (cmd == "resetMicBoost" && cb.onResetMicBoostState)
    {
        dispatchAction(cb.onResetMicBoostState);
    }
}

bool StageWebServer::sendAll(juce::StreamingSocket& sock, const void* data, size_t numBytes)
{
    const auto* ptr = static_cast<const uint8_t*>(data);
    size_t sent = 0;

    while (sent < numBytes)
    {
        if (sock.waitUntilReady(false, 400) <= 0)
            return false;

        const int written = sock.write(ptr + sent, static_cast<int>(numBytes - sent));
        if (written <= 0)
            return false;

        sent += static_cast<size_t>(written);
    }
    return true;
}

bool StageWebServer::sendHttpResponse(juce::StreamingSocket& sock,
                                      const char* statusLine,
                                      const char* contentType,
                                      const std::string& body)
{
    std::string resp;
    resp.reserve(256 + body.size());
    resp += statusLine;
    resp += "\r\nContent-Type: ";
    resp += contentType;
    resp += "\r\nCache-Control: no-store, no-cache, must-revalidate";
    resp += "\r\nContent-Length: " + std::to_string(body.size());
    resp += "\r\nConnection: close\r\n\r\n";
    resp += body;
    return sendAll(sock, resp.data(), resp.size());
}

bool StageWebServer::sendWebSocketFrame(juce::StreamingSocket& sock,
                                        uint8_t opcode,
                                        const void* payload,
                                        size_t length)
{
    uint8_t header[10] {};
    size_t headerLen = 2;

    header[0] = static_cast<uint8_t>(0x80U | (opcode & 0x0FU));
    if (length <= 125U)
    {
        header[1] = static_cast<uint8_t>(length);
    }
    else if (length <= 65535U)
    {
        header[1] = 126U;
        header[2] = static_cast<uint8_t>((length >> 8) & 0xFFU);
        header[3] = static_cast<uint8_t>(length & 0xFFU);
        headerLen = 4;
    }
    else
    {
        header[1] = 127U;
        const uint64_t len64 = static_cast<uint64_t>(length);
        for (int i = 0; i < 8; ++i)
            header[2 + i] = static_cast<uint8_t>((len64 >> (56 - i * 8)) & 0xFFULL);
        headerLen = 10;
    }

    if (!sendAll(sock, header, headerLen))
        return false;
    if (length > 0 && payload != nullptr)
        return sendAll(sock, payload, length);
    return true;
}

std::string StageWebServer::buildTelemetryJson(const WebTelemetryPacket& pkt)
{
    std::string out;
    out.reserve(320 + pkt.meterLeft.size() * 14 + pkt.midiTrackLeds.size() * 6);

    char head[320];
    std::snprintf(head, sizeof(head),
                  R"({"type":"telemetry","pos":%.3f,"rem":%.3f,"playing":%s,"midiIn":%.2f,"midiOut":%.2f,"stopArm":%.2f,"cpu":%.1f,"xruns":%llu,"lim":%s,"clip":%s,"mL":[)",
                  std::max(0.0, pkt.positionSeconds),
                  std::max(0.0, pkt.remainingSeconds),
                  pkt.playing ? "true" : "false",
                  juce::jlimit(0.0f, 1.0f, pkt.midiInLed),
                  juce::jlimit(0.0f, 1.0f, pkt.midiOutLed),
                  std::max(0.0, pkt.midiStopArmedRemainingSec),
                  juce::jlimit(0.0f, 999.9f, pkt.cpuLoadPercent),
                  static_cast<unsigned long long>(pkt.xrunCount),
                  pkt.limiterActive ? "true" : "false",
                  pkt.clipLatched ? "true" : "false");
    out += head;

    char numBuf[24];
    for (size_t i = 0; i < pkt.meterLeft.size(); ++i)
    {
        if (i > 0)
            out += ',';
        std::snprintf(numBuf, sizeof(numBuf), "%.3f", juce::jlimit(0.0f, 2.0f, pkt.meterLeft[i]));
        out += numBuf;
    }
    out += R"(],"mR":[)";
    for (size_t i = 0; i < pkt.meterRight.size(); ++i)
    {
        if (i > 0)
            out += ',';
        std::snprintf(numBuf, sizeof(numBuf), "%.3f", juce::jlimit(0.0f, 2.0f, pkt.meterRight[i]));
        out += numBuf;
    }
    out += R"(],"midiLeds":[)";
    for (size_t i = 0; i < pkt.midiTrackLeds.size(); ++i)
    {
        if (i > 0)
            out += ',';
        std::snprintf(numBuf, sizeof(numBuf), "%.2f", juce::jlimit(0.0f, 1.0f, pkt.midiTrackLeds[i]));
        out += numBuf;
    }
    out += "]}";
    return out;
}

} // namespace stage
