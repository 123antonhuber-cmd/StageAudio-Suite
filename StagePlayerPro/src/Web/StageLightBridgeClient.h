#pragma once

#include "Engine/BeatMap.h"
#include "Engine/BeatSyncTracker.h"
#include "Engine/LightCueScheduler.h"
#include "Engine/LightCueTrack.h"
#include "Engine/StageEngine.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace stage
{

struct StageLightSceneInfo
{
    juce::String id;
    juce::String name;
    juce::String category;
};

struct StageLightBridgeStatus
{
    bool enabled { false };
    bool connected { false };
    juce::String host { "127.0.0.1" };
    int port { 8090 };
    juce::String remoteVersion;
    int sceneCount { 0 };
    int latencyLeadMs { 15 };
    bool beatSyncActive { false };
    double beatMapBpm { 0.0 };
    int beatMapCount { 0 };
    int lightCueCount { 0 };
    uint64_t txCount { 0 };
    uint64_t rxCount { 0 };
    juce::String lastError;
};

/**
 * Bidirektionaler WebSocket-Client (RFC 6455) für StageLight (ws://<host>:<port>/ws/stageplayer).
 * Arbeitet vollständig in einem eigenen Hintergrund-Thread (kein Zugriff auf Audio-Callbacks)
 * und verbindet sich bei Unterbrechungen automatisch wieder.
 */
class StageLightBridgeClient
{
public:
    StageLightBridgeClient() = default;
    ~StageLightBridgeClient();

    StageLightBridgeClient(const StageLightBridgeClient&) = delete;
    StageLightBridgeClient& operator=(const StageLightBridgeClient&) = delete;

    void start(const juce::String& host, int port);
    void stop();

    bool isEnabled() const noexcept { return enabledAtom.load(std::memory_order_acquire); }
    bool isConnected() const noexcept { return connectedAtom.load(std::memory_order_acquire); }

    void setSceneCacheFile(const juce::File& file);
    bool isUsingCachedScenes() const noexcept { return usingCachedScenesAtom.load(std::memory_order_acquire); }

    StageLightBridgeStatus getStatus() const;
    std::vector<StageLightSceneInfo> getSceneLibrary() const;

    void sendTransportState(bool playing,
                            const juce::String& songId,
                            const juce::String& songName,
                            int64_t positionMs,
                            double bpm = 0.0);
    void sendBeatSync(double bpm, int beatInBar, int barIndex, int leadMs = 15);
    void sendTriggerScene(const juce::String& sceneId, int fadeMs = -1);
    void requestSceneLibrary();

    // Synchronisierte Beat-Ausgabe aus BeatMap & Lock-free Engine-Zustand (Phase 6)
    void attachEngine(const StageEngine* enginePtr);
    void setLatencyLeadMs(int leadMs);
    int getLatencyLeadMs() const noexcept { return latencyLeadMsAtom.load(std::memory_order_acquire); }
    void setActiveBeatMap(std::shared_ptr<const BeatMap> map);
    std::shared_ptr<const BeatMap> getActiveBeatMap() const;

    void setActiveLightCueTrack(std::shared_ptr<const LightCueTrack> track);
    std::shared_ptr<const LightCueTrack> getActiveLightCueTrack() const;
    void setLightCuePlaybackSuppressed(bool suppressed);

    // Reine Hilfsfunktionen für RFC 6455 Client-Frames & Server-Nachrichten (auch in Unit-Tests geprüft)
    static std::vector<uint8_t> encodeClientFrame(uint8_t opcode,
                                                  const std::string& payload,
                                                  uint32_t maskKey);

    static bool parseServerJsonMessage(const juce::String& jsonText,
                                       std::vector<StageLightSceneInfo>& outScenes,
                                       juce::String& outVersion,
                                       bool& outHasLibrary,
                                       bool& outHasHello);

private:
    void workerLoop();
    void enqueueJson(const juce::var& rootVar);
    void saveSceneCacheLocked() const;
    void loadSceneCacheLocked();
    static juce::String buildMaskKeyHeader();
    static bool readExact(juce::StreamingSocket& sock, uint8_t* dst, size_t len, int timeoutMs);
    static bool readHttpResponseHeaders(juce::StreamingSocket& sock, juce::String& outHeaders, int timeoutMs);
    static bool readServerWsFrame(juce::StreamingSocket& sock, uint8_t& outOpcode, std::string& outPayload, int timeoutMs);

    mutable std::mutex stateMutex;
    juce::String hostCfg { "127.0.0.1" };
    int portCfg { 8090 };
    juce::String remoteVersionStr;
    juce::String lastErrorStr;
    std::vector<StageLightSceneInfo> sceneLibrary;
    juce::File sceneCacheFile;
    std::deque<std::string> txQueue;
    std::shared_ptr<const BeatMap> pendingBeatMap;
    uint64_t beatMapVersionCounter { 0 };
    std::shared_ptr<const LightCueTrack> pendingLightCueTrack;
    uint64_t lightCueVersionCounter { 0 };

    std::atomic<const StageEngine*> engineAtom { nullptr };
    std::atomic<int> latencyLeadMsAtom { 15 };
    std::atomic<bool> lightCueSuppressedAtom { false };
    std::atomic<bool> enabledAtom { false };
    std::atomic<bool> connectedAtom { false };
    std::atomic<bool> usingCachedScenesAtom { false };
    std::atomic<bool> stopRequestedAtom { false };
    std::atomic<uint64_t> txCountAtom { 0 };
    std::atomic<uint64_t> rxCountAtom { 0 };

    std::thread workerThread;
};

} // namespace stage
