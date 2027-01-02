#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace stage
{

struct WebTelemetryPacket
{
    double positionSeconds { 0.0 };
    double remainingSeconds { 0.0 };
    bool playing { false };
    float midiInLed { 0.0f };
    float midiOutLed { 0.0f };
    double midiStopArmedRemainingSec { 0.0 };
    float cpuLoadPercent { 0.0f };
    uint64_t xrunCount { 0 };
    bool limiterActive { false };
    bool clipLatched { false };
    std::vector<float> meterLeft;
    std::vector<float> meterRight;
    std::vector<float> midiTrackLeds;
};

struct WebServerCallbacks
{
    std::function<void()> onStart;
    std::function<void()> onStop;
    std::function<void(const juce::String& clientLabel)> onStartFromClient;
    std::function<void(const juce::String& clientLabel)> onStopFromClient;
    std::function<void()> onPanic;
    std::function<void(int delta)> onStepSong;
    std::function<void(const juce::String& folderName)> onSelectLibrarySong;
    std::function<void(const juce::String& folderName, const juce::String& entryUid, int ordinal)> onSelectPlaylistSong;
    std::function<void(int playlistIndex)> onSelectActivePlaylist;
    std::function<void(int roundIndex)> onJumpRound;
    std::function<void(int trackIndex, bool muted)> onSetMute;
    std::function<void(int trackIndex, bool solo)> onSetSolo;
    std::function<void(int trackIndex, float gainDb)> onSetGainDb;
    std::function<void(const juce::String& trackId, float trimDb, bool commitSave)> onSetSongTrimDb;
    std::function<void()> onResetAllSongTrims;
    std::function<void()> onToggleMicBoost;
    std::function<void()> onResetMicBoostState;
};

/**
 * Eingebetteter Zero-Dependency HTTP/1.1 + RFC 6455 WebSocket-Server
 * für die Bühnen-Web-App (Tablets & Smartphones im lokalen WLAN/LAN).
 *
 * Thread-Sicherheits-Architektur:
 * Jede Client-Verbindung besitzt ihren eigenen Worker-Thread, der EXKLUSIV
 * alle Socket-Operationen (read, write, waitUntilReady, close) ausführt.
 * Kein anderer Thread greift jemals direkt auf denselben StreamingSocket zu.
 */
class StageWebServer
{
public:
    StageWebServer();
    ~StageWebServer();

    bool start(int port = 8080, const juce::String& bindAddress = {});
    void stop();

    bool isRunning() const noexcept { return running.load(std::memory_order_acquire); }
    int getPort() const noexcept { return activePort.load(std::memory_order_acquire); }
    int getConnectedClientCount() const noexcept { return connectedWsClients.load(std::memory_order_acquire); }

    void setCallbacks(WebServerCallbacks newCallbacks);
    void setDispatchOnMessageThread(bool useMessageThread) noexcept { dispatchOnMessageThread = useMessageThread; }

    /**
     * Speichert den vollständigen JSON-Zustand ("type":"state") für /api/state
     * sowie neue/verbundene WebSocket-Clients.
     */
    void publishFullStateJson(const juce::String& stateJsonUtf8);

    /**
     * Aktualisiert die hochfrequente Live-Telemetrie (Playhead, Pegel, MIDI-LEDs).
     * Wird mit ca. 25 Hz an verbundene WebSocket-Clients gestreamt.
     */
    void updateTelemetry(const WebTelemetryPacket& packet);

    /**
     * Sendet eine kurze Toast-Meldung ("type":"notice") an alle verbundenen Tablets.
     */
    void sendNoticeToClients(const juce::String& messageText);

    /**
     * Ermittelt lokale IPv4-Adressen (bevorzugt LAN/WLAN 192.168.x.x, 10.x.x.x, 172.16-31.x.x).
     */
    static juce::StringArray getLocalIpv4Addresses();

    /**
     * Berechnet den RFC 6455 Sec-WebSocket-Accept-Header für einen Client-Key.
     */
    static juce::String computeWebSocketAcceptKey(const juce::String& clientKey);
    static juce::String describeWebClient(const juce::String& peerIp, const juce::String& userAgent);

private:
    struct ClientSession
    {
        // socket wird AUSSCHLIESSLICH vom eigenen worker-Thread genutzt und geschlossen!
        std::unique_ptr<juce::StreamingSocket> socket;
        std::atomic<bool> finished { false };
        std::atomic<bool> isWebSocket { false };
        juce::String clientLabel { "Web-Remote" };

        // Ausgehende Nachrichten-Queue (nur von broadcastLoop/sendNotice befüllt,
        // nur vom eigenen worker-Thread geleert)
        std::mutex outMutex;
        std::deque<std::string> pendingNotices;
        uint64_t lastSentStateGen { 0 };
        uint64_t lastSentTelemetryGen { 0 };

        std::thread worker;
    };

    void acceptLoop();
    void maintenanceLoop();
    void handleClientSession(std::shared_ptr<ClientSession> session);
    void handleWebSocketLoop(const std::shared_ptr<ClientSession>& session);
    bool flushPendingOutgoingFrames(const std::shared_ptr<ClientSession>& session);
    void handleIncomingCommandJson(const std::string& jsonText, const juce::String& clientLabel);

    static bool sendAll(juce::StreamingSocket& sock, const void* data, size_t numBytes);
    static bool sendHttpResponse(juce::StreamingSocket& sock,
                                 const char* statusLine,
                                 const char* contentType,
                                 const std::string& body);
    static bool sendWebSocketFrame(juce::StreamingSocket& sock,
                                   uint8_t opcode,
                                   const void* payload,
                                   size_t length);
    static bool readExact(juce::StreamingSocket& sock,
                          void* dst,
                          size_t count,
                          const std::atomic<bool>& keepRunning);
    static std::string buildTelemetryJson(const WebTelemetryPacket& pkt);

    void pruneFinishedSessions(bool forceJoinAll);
    void dispatchAction(std::function<void()> fn);

    std::atomic<bool> running { false };
    std::atomic<int> activePort { 8080 };
    std::atomic<int> connectedWsClients { 0 };
    bool dispatchOnMessageThread { true };

    std::unique_ptr<juce::StreamingSocket> listenSocket;
    std::thread acceptThread;
    std::thread maintenanceThread;

    mutable std::mutex stateMutex;
    std::string cachedFullStateJson { R"({"type":"state","songTitle":"Initialisiere...","tracks":[],"library":[],"playlistRows":[],"rounds":[]})" };
    uint64_t stateGeneration { 1 };

    mutable std::mutex telemetryMutex;
    WebTelemetryPacket latestTelemetry;
    bool telemetryDirty { false };
    std::string cachedTelemetryJson;
    uint64_t telemetryGeneration { 0 };

    mutable std::mutex callbackMutex;
    WebServerCallbacks callbacks;

    std::mutex sessionsMutex;
    std::vector<std::shared_ptr<ClientSession>> sessions;
};

} // namespace stage
