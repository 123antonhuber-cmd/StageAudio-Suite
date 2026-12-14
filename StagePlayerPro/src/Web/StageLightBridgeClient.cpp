#include "StageLightBridgeClient.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>

namespace stage
{

namespace
{

constexpr size_t kMaxTxQueueSize = 128;
constexpr size_t kMaxWsPayloadBytes = 1024u * 1024u;

bool sendAllBytes(juce::StreamingSocket& sock, const uint8_t* data, size_t len)
{
    size_t sent = 0;
    while (sent < len)
    {
        const int chunkSize = static_cast<int>(std::min<size_t>(len - sent, 32768u));
        const int n = sock.write(data + sent, chunkSize);
        if (n <= 0)
            return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

uint32_t nextMaskSeed()
{
    static std::atomic<uint32_t> counter { 0x5A17C391u };
    const uint32_t ticks = static_cast<uint32_t>(juce::Time::getHighResolutionTicks());
    return counter.fetch_add(0x9E3779B9u, std::memory_order_relaxed) ^ ticks;
}

} // namespace

StageLightBridgeClient::~StageLightBridgeClient()
{
    stop();
}

void StageLightBridgeClient::start(const juce::String& host, int port)
{
    stop();

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        hostCfg = host.trim().isEmpty() ? juce::String("127.0.0.1") : host.trim();
        portCfg = juce::jlimit(1024, 65535, port);
        remoteVersionStr.clear();
        lastErrorStr.clear();
        txQueue.clear();
    }

    stopRequestedAtom.store(false, std::memory_order_release);
    connectedAtom.store(false, std::memory_order_release);
    enabledAtom.store(true, std::memory_order_release);
    workerThread = std::thread(&StageLightBridgeClient::workerLoop, this);
}

void StageLightBridgeClient::stop()
{
    enabledAtom.store(false, std::memory_order_release);
    stopRequestedAtom.store(true, std::memory_order_release);
    if (workerThread.joinable())
        workerThread.join();
    connectedAtom.store(false, std::memory_order_release);
}

StageLightBridgeStatus StageLightBridgeClient::getStatus() const
{
    StageLightBridgeStatus s;
    s.enabled = enabledAtom.load(std::memory_order_acquire);
    s.connected = connectedAtom.load(std::memory_order_acquire);
    s.txCount = txCountAtom.load(std::memory_order_acquire);
    s.rxCount = rxCountAtom.load(std::memory_order_acquire);
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        s.host = hostCfg;
        s.port = portCfg;
        s.remoteVersion = remoteVersionStr;
        s.sceneCount = static_cast<int>(sceneLibrary.size());
        s.latencyLeadMs = latencyLeadMsAtom.load(std::memory_order_acquire);
        s.beatSyncActive = (pendingBeatMap != nullptr && pendingBeatMap->isValid());
        s.beatMapBpm = s.beatSyncActive ? pendingBeatMap->averageBpm : 0.0;
        s.beatMapCount = s.beatSyncActive ? static_cast<int>(pendingBeatMap->beats.size()) : 0;
        s.lightCueCount = (pendingLightCueTrack != nullptr) ? static_cast<int>(pendingLightCueTrack->cues.size()) : 0;
        s.lastError = lastErrorStr;
    }
    return s;
}

void StageLightBridgeClient::attachEngine(const StageEngine* enginePtr)
{
    engineAtom.store(enginePtr, std::memory_order_release);
}

void StageLightBridgeClient::setLatencyLeadMs(int leadMs)
{
    latencyLeadMsAtom.store(juce::jlimit(0, 60, leadMs), std::memory_order_release);
}

void StageLightBridgeClient::setActiveBeatMap(std::shared_ptr<const BeatMap> map)
{
    std::lock_guard<std::mutex> lock(stateMutex);
    pendingBeatMap = std::move(map);
    ++beatMapVersionCounter;
}

std::shared_ptr<const BeatMap> StageLightBridgeClient::getActiveBeatMap() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return pendingBeatMap;
}

void StageLightBridgeClient::setActiveLightCueTrack(std::shared_ptr<const LightCueTrack> track)
{
    std::lock_guard<std::mutex> lock(stateMutex);
    pendingLightCueTrack = std::move(track);
    ++lightCueVersionCounter;
}

std::shared_ptr<const LightCueTrack> StageLightBridgeClient::getActiveLightCueTrack() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return pendingLightCueTrack;
}

void StageLightBridgeClient::setLightCuePlaybackSuppressed(bool suppressed)
{
    lightCueSuppressedAtom.store(suppressed, std::memory_order_release);
}

std::vector<StageLightSceneInfo> StageLightBridgeClient::getSceneLibrary() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return sceneLibrary;
}

void StageLightBridgeClient::setSceneCacheFile(const juce::File& file)
{
    std::lock_guard<std::mutex> lock(stateMutex);
    sceneCacheFile = file;
    if (sceneLibrary.empty())
        loadSceneCacheLocked();
}

void StageLightBridgeClient::loadSceneCacheLocked()
{
    if (!sceneCacheFile.existsAsFile())
        return;
    const juce::String txt = sceneCacheFile.loadFileAsString();
    if (txt.isEmpty())
        return;
    juce::var parsed;
    if (!juce::JSON::parse(txt, parsed).wasOk())
        return;
    const auto* root = parsed.getDynamicObject();
    if (root == nullptr)
        return;
    const auto* arr = root->getProperty("scenes").getArray();
    if (arr == nullptr || arr->isEmpty())
        return;

    std::vector<StageLightSceneInfo> loaded;
    loaded.reserve(static_cast<size_t>(arr->size()));
    for (const auto& item : *arr)
    {
        if (const auto* scObj = item.getDynamicObject())
        {
            StageLightSceneInfo info;
            info.id = scObj->getProperty("id").toString();
            info.name = scObj->getProperty("name").toString();
            info.category = scObj->getProperty("category").toString();
            if (info.id.isNotEmpty())
                loaded.push_back(std::move(info));
        }
    }
    if (!loaded.empty())
    {
        sceneLibrary = std::move(loaded);
        usingCachedScenesAtom.store(true, std::memory_order_release);
    }
}

void StageLightBridgeClient::saveSceneCacheLocked() const
{
    if (sceneCacheFile == juce::File() || sceneLibrary.empty())
        return;
    sceneCacheFile.getParentDirectory().createDirectory();

    juce::Array<juce::var> arr;
    for (const auto& sc : sceneLibrary)
    {
        juce::DynamicObject::Ptr item = new juce::DynamicObject();
        item->setProperty("id", sc.id);
        item->setProperty("name", sc.name);
        item->setProperty("category", sc.category);
        arr.add(juce::var(item.get()));
    }
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 1);
    root->setProperty("scenes", juce::var(arr));

    const juce::String serialized = juce::JSON::toString(juce::var(root.get()), false);
    const juce::File tmp = sceneCacheFile.getSiblingFile(sceneCacheFile.getFileName() + ".tmp");
    if (tmp.replaceWithText(serialized, false, false, "\n"))
        tmp.moveFileTo(sceneCacheFile);
}

void StageLightBridgeClient::enqueueJson(const juce::var& rootVar)
{
    if (!enabledAtom.load(std::memory_order_acquire))
        return;

    const std::string jsonStr = juce::JSON::toString(rootVar, true).toStdString();
    std::lock_guard<std::mutex> lock(stateMutex);
    if (txQueue.size() >= kMaxTxQueueSize)
        txQueue.pop_front();
    txQueue.push_back(std::move(jsonStr));
}

void StageLightBridgeClient::sendTransportState(bool playing,
                                                  const juce::String& songId,
                                                  const juce::String& songName,
                                                  int64_t positionMs,
                                                  double bpm)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("type", "transport_state");
    obj->setProperty("state", playing ? "playing" : "stopped");
    obj->setProperty("songId", songId);
    obj->setProperty("songName", songName);
    obj->setProperty("positionMs", static_cast<double>(std::max<int64_t>(0, positionMs)));
    if (bpm >= 30.0 && bpm <= 300.0)
        obj->setProperty("bpm", bpm);
    enqueueJson(juce::var(obj.get()));
}

void StageLightBridgeClient::sendBeatSync(double bpm, int beatInBar, int barIndex, int leadMs)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("type", "beat_sync");
    obj->setProperty("bpm", bpm);
    obj->setProperty("beatInBar", juce::jlimit(1, 16, beatInBar));
    obj->setProperty("barIndex", std::max(0, barIndex));
    obj->setProperty("leadMs", std::max(0, leadMs));
    enqueueJson(juce::var(obj.get()));
}

void StageLightBridgeClient::sendTriggerScene(const juce::String& sceneId, int fadeMs)
{
    if (sceneId.trim().isEmpty())
        return;
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("type", "trigger_scene");
    obj->setProperty("sceneId", sceneId.trim());
    if (fadeMs >= 0)
        obj->setProperty("fadeMs", fadeMs);
    enqueueJson(juce::var(obj.get()));
}

void StageLightBridgeClient::requestSceneLibrary()
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("type", "request_library");
    enqueueJson(juce::var(obj.get()));
}

std::vector<uint8_t> StageLightBridgeClient::encodeClientFrame(uint8_t opcode,
                                                               const std::string& payload,
                                                               uint32_t maskKey)
{
    std::vector<uint8_t> frame;
    frame.reserve(payload.size() + 14);
    frame.push_back(static_cast<uint8_t>(0x80u | (opcode & 0x0Fu)));

    const size_t len = payload.size();
    if (len <= 125u)
    {
        frame.push_back(static_cast<uint8_t>(0x80u | static_cast<uint8_t>(len)));
    }
    else if (len <= 65535u)
    {
        frame.push_back(static_cast<uint8_t>(0x80u | 126u));
        frame.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
        frame.push_back(static_cast<uint8_t>(len & 0xFFu));
    }
    else
    {
        frame.push_back(static_cast<uint8_t>(0x80u | 127u));
        const uint64_t len64 = static_cast<uint64_t>(len);
        for (int shift = 56; shift >= 0; shift -= 8)
            frame.push_back(static_cast<uint8_t>((len64 >> shift) & 0xFFu));
    }

    const std::array<uint8_t, 4> maskBytes {{
        static_cast<uint8_t>((maskKey >> 24) & 0xFFu),
        static_cast<uint8_t>((maskKey >> 16) & 0xFFu),
        static_cast<uint8_t>((maskKey >> 8) & 0xFFu),
        static_cast<uint8_t>(maskKey & 0xFFu)
    }};
    frame.insert(frame.end(), maskBytes.begin(), maskBytes.end());

    for (size_t i = 0; i < len; ++i)
    {
        const uint8_t b = static_cast<uint8_t>(payload[i]) ^ maskBytes[i % 4u];
        frame.push_back(b);
    }

    return frame;
}

bool StageLightBridgeClient::parseServerJsonMessage(const juce::String& jsonText,
                                                    std::vector<StageLightSceneInfo>& outScenes,
                                                    juce::String& outVersion,
                                                    bool& outHasLibrary,
                                                    bool& outHasHello)
{
    outHasLibrary = false;
    outHasHello = false;

    const auto parsed = juce::JSON::parse(jsonText);
    const auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return false;

    const juce::String type = obj->getProperty("type").toString();
    if (type == "hello")
    {
        outVersion = obj->getProperty("version").toString();
        outHasHello = true;
        return true;
    }

    if (type == "scene_library")
    {
        std::vector<StageLightSceneInfo> list;
        if (const auto* arr = obj->getProperty("scenes").getArray())
        {
            list.reserve(static_cast<size_t>(arr->size()));
            for (const auto& item : *arr)
            {
                if (const auto* scObj = item.getDynamicObject())
                {
                    StageLightSceneInfo info;
                    info.id = scObj->getProperty("id").toString();
                    info.name = scObj->getProperty("name").toString();
                    info.category = scObj->getProperty("category").toString();
                    if (info.id.isNotEmpty())
                        list.push_back(std::move(info));
                }
            }
        }
        outScenes = std::move(list);
        outHasLibrary = true;
        return true;
    }

    return type == "pong" || type == "error";
}

juce::String StageLightBridgeClient::buildMaskKeyHeader()
{
    std::array<uint8_t, 16> nonce {};
    uint32_t s = nextMaskSeed();
    for (size_t i = 0; i < nonce.size(); ++i)
    {
        s ^= (s << 13);
        s ^= (s >> 17);
        s ^= (s << 5);
        nonce[i] = static_cast<uint8_t>(s & 0xFFu);
    }
    return juce::Base64::toBase64(nonce.data(), nonce.size());
}

bool StageLightBridgeClient::readExact(juce::StreamingSocket& sock, uint8_t* dst, size_t len, int timeoutMs)
{
    size_t got = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (got < len)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline)
            return false;
        const int remMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        const int ready = sock.waitUntilReady(true, std::max(1, remMs));
        if (ready <= 0)
            return false;

        const int toRead = static_cast<int>(std::min<size_t>(len - got, 32768u));
        const int n = sock.read(dst + got, toRead, false);
        if (n <= 0)
            return false;
        got += static_cast<size_t>(n);
    }
    return true;
}

bool StageLightBridgeClient::readHttpResponseHeaders(juce::StreamingSocket& sock, juce::String& outHeaders, int timeoutMs)
{
    std::string raw;
    raw.reserve(1024);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    while (raw.size() < 16384u)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline)
            return false;
        const int remMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        if (sock.waitUntilReady(true, std::max(1, remMs)) <= 0)
            return false;

        char ch = 0;
        const int n = sock.read(&ch, 1, false);
        if (n <= 0)
            return false;
        raw.push_back(ch);
        if (raw.size() >= 4u && raw.compare(raw.size() - 4u, 4u, "\r\n\r\n") == 0)
        {
            outHeaders = juce::String::fromUTF8(raw.c_str(), static_cast<int>(raw.size()));
            return true;
        }
    }
    return false;
}

bool StageLightBridgeClient::readServerWsFrame(juce::StreamingSocket& sock,
                                               uint8_t& outOpcode,
                                               std::string& outPayload,
                                               int timeoutMs)
{
    uint8_t hdr[2] {};
    if (!readExact(sock, hdr, 2, timeoutMs))
        return false;

    outOpcode = static_cast<uint8_t>(hdr[0] & 0x0Fu);
    const bool masked = (hdr[1] & 0x80u) != 0u;
    uint64_t payloadLen = static_cast<uint64_t>(hdr[1] & 0x7Fu);

    if (payloadLen == 126u)
    {
        uint8_t ext[2] {};
        if (!readExact(sock, ext, 2, timeoutMs))
            return false;
        payloadLen = (static_cast<uint64_t>(ext[0]) << 8) | static_cast<uint64_t>(ext[1]);
    }
    else if (payloadLen == 127u)
    {
        uint8_t ext[8] {};
        if (!readExact(sock, ext, 8, timeoutMs))
            return false;
        payloadLen = 0;
        for (int i = 0; i < 8; ++i)
            payloadLen = (payloadLen << 8) | static_cast<uint64_t>(ext[i]);
    }

    if (payloadLen > kMaxWsPayloadBytes)
        return false;

    uint8_t maskKey[4] {};
    if (masked && !readExact(sock, maskKey, 4, timeoutMs))
        return false;

    outPayload.resize(static_cast<size_t>(payloadLen));
    if (payloadLen > 0)
    {
        if (!readExact(sock, reinterpret_cast<uint8_t*>(outPayload.data()), static_cast<size_t>(payloadLen), timeoutMs))
            return false;
        if (masked)
        {
            for (size_t i = 0; i < outPayload.size(); ++i)
                outPayload[i] = static_cast<char>(static_cast<uint8_t>(outPayload[i]) ^ maskKey[i % 4u]);
        }
    }
    return true;
}

void StageLightBridgeClient::workerLoop()
{
    while (!stopRequestedAtom.load(std::memory_order_acquire))
    {
        juce::String host;
        int port = 8090;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            host = hostCfg;
            port = portCfg;
        }

        juce::StreamingSocket sock;
        if (!sock.connect(host, port, 800))
        {
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                lastErrorStr = "Keine Verbindung zu ws://" + host + ":" + juce::String(port) + "/ws/stageplayer";
            }
            for (int ms = 0; ms < 1500 && !stopRequestedAtom.load(std::memory_order_acquire); ms += 50)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }

        const juce::String wsKey = buildMaskKeyHeader();
        const juce::String req =
            "GET /ws/stageplayer HTTP/1.1\r\n"
            "Host: " + host + ":" + juce::String(port) + "\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Key: " + wsKey + "\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n";

        const std::string reqUtf8 = req.toStdString();
        juce::String respHeaders;
        if (!sendAllBytes(sock, reinterpret_cast<const uint8_t*>(reqUtf8.data()), reqUtf8.size()) ||
            !readHttpResponseHeaders(sock, respHeaders, 1500) ||
            !respHeaders.contains("101"))
        {
            sock.close();
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                lastErrorStr = "WebSocket-Handshake auf /ws/stageplayer fehlgeschlagen";
            }
            for (int ms = 0; ms < 1500 && !stopRequestedAtom.load(std::memory_order_acquire); ms += 50)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(stateMutex);
            lastErrorStr.clear();
        }
        connectedAtom.store(true, std::memory_order_release);

        auto lastActivity = std::chrono::steady_clock::now();
        bool connAlive = true;
        BeatSyncTracker beatSyncTracker;
        LightCueScheduler lightCueScheduler;
        uint64_t seenBeatMapVersion = 0;
        uint64_t seenLightCueVersion = 0;

        while (connAlive && !stopRequestedAtom.load(std::memory_order_acquire))
        {
            // BeatMap / LightCueTrack aktualisieren falls Song oder JSON gewechselt wurde
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                if (beatMapVersionCounter != seenBeatMapVersion)
                {
                    seenBeatMapVersion = beatMapVersionCounter;
                    beatSyncTracker.setBeatMap(pendingBeatMap);
                }
                if (lightCueVersionCounter != seenLightCueVersion)
                {
                    seenLightCueVersion = lightCueVersionCounter;
                    lightCueScheduler.setLightCueTrack(pendingLightCueTrack);
                }
            }

            // Echzeit-sichere Beat- & Light-Cue-Ausgabe per Polling außerhalb des Audio-Callbacks
            const StageEngine* eng = engineAtom.load(std::memory_order_acquire);
            const bool enginePlaying = (eng != nullptr && eng->isPlaying());
            if (eng != nullptr)
            {
                const double posSec = eng->getCurrentPositionSeconds();
                const double speed = eng->getPlaybackSpeed();
                const int leadMs = latencyLeadMsAtom.load(std::memory_order_acquire);

                const auto pulse = beatSyncTracker.poll(enginePlaying, posSec, speed, leadMs);
                if (pulse.has_value())
                {
                    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
                    obj->setProperty("type", "beat_sync");
                    obj->setProperty("bpm", std::round(pulse->bpm * 100.0) / 100.0);
                    obj->setProperty("beatInBar", pulse->beatInBar);
                    obj->setProperty("barIndex", pulse->barIndex);
                    obj->setProperty("leadMs", pulse->leadMs);
                    const std::string jsonStr = juce::JSON::toString(juce::var(obj.get()), true).toStdString();
                    std::lock_guard<std::mutex> lock(stateMutex);
                    if (txQueue.size() >= kMaxTxQueueSize)
                        txQueue.pop_front();
                    txQueue.push_back(jsonStr);
                }

                const auto cuePulse = lightCueScheduler.poll(enginePlaying, posSec, speed, leadMs);
                if (cuePulse.has_value() && !lightCueSuppressedAtom.load(std::memory_order_acquire))
                {
                    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
                    obj->setProperty("type", "trigger_scene");
                    obj->setProperty("sceneId", cuePulse->sceneId);
                    if (cuePulse->fadeMs >= 0)
                        obj->setProperty("fadeMs", cuePulse->fadeMs);
                    const std::string jsonStr = juce::JSON::toString(juce::var(obj.get()), true).toStdString();
                    std::lock_guard<std::mutex> lock(stateMutex);
                    if (txQueue.size() >= kMaxTxQueueSize)
                        txQueue.pop_front();
                    txQueue.push_back(jsonStr);
                }
            }

            // Outgoing queue drainen
            std::deque<std::string> pending;
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                if (!txQueue.empty())
                    pending.swap(txQueue);
            }

            for (const auto& payload : pending)
            {
                const auto frame = encodeClientFrame(0x1u, payload, nextMaskSeed());
                if (!sendAllBytes(sock, frame.data(), frame.size()))
                {
                    connAlive = false;
                    break;
                }
                txCountAtom.fetch_add(1, std::memory_order_relaxed);
                lastActivity = std::chrono::steady_clock::now();
            }
            if (!connAlive)
                break;

            const int waitMs = enginePlaying ? 5 : 40;
            const int ready = sock.waitUntilReady(true, waitMs);
            if (ready < 0)
            {
                connAlive = false;
                break;
            }
            if (ready > 0)
            {
                uint8_t opcode = 0;
                std::string payload;
                if (!readServerWsFrame(sock, opcode, payload, 1000))
                {
                    connAlive = false;
                    break;
                }
                lastActivity = std::chrono::steady_clock::now();

                if (opcode == 0x8u)
                {
                    connAlive = false;
                    break;
                }
                if (opcode == 0x9u)
                {
                    const auto pong = encodeClientFrame(0xAu, payload.substr(0, 125u), nextMaskSeed());
                    if (!sendAllBytes(sock, pong.data(), pong.size()))
                    {
                        connAlive = false;
                        break;
                    }
                }
                else if (opcode == 0x1u)
                {
                    rxCountAtom.fetch_add(1, std::memory_order_relaxed);
                    const juce::String text = juce::String::fromUTF8(payload.c_str(), static_cast<int>(payload.size()));
                    std::vector<StageLightSceneInfo> parsedScenes;
                    juce::String parsedVer;
                    bool hasLib = false;
                    bool hasHello = false;
                    if (parseServerJsonMessage(text, parsedScenes, parsedVer, hasLib, hasHello))
                    {
                        std::lock_guard<std::mutex> lock(stateMutex);
                        if (hasHello && parsedVer.isNotEmpty())
                            remoteVersionStr = parsedVer;
                        if (hasLib)
                        {
                            sceneLibrary = std::move(parsedScenes);
                            usingCachedScenesAtom.store(false, std::memory_order_release);
                            saveSceneCacheLocked();
                        }
                    }
                }
            }

            const auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration_cast<std::chrono::seconds>(now - lastActivity).count() >= 10)
            {
                const auto pingFrame = encodeClientFrame(0x1u, "{\"type\":\"ping\"}", nextMaskSeed());
                if (!sendAllBytes(sock, pingFrame.data(), pingFrame.size()))
                {
                    connAlive = false;
                    break;
                }
                txCountAtom.fetch_add(1, std::memory_order_relaxed);
                lastActivity = now;
            }
        }

        if (connectedAtom.load(std::memory_order_acquire))
        {
            const auto closeFrame = encodeClientFrame(0x8u, "", nextMaskSeed());
            sendAllBytes(sock, closeFrame.data(), closeFrame.size());
        }
        sock.close();
        connectedAtom.store(false, std::memory_order_release);

        for (int ms = 0; ms < 1500 && !stopRequestedAtom.load(std::memory_order_acquire); ms += 50)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

} // namespace stage
