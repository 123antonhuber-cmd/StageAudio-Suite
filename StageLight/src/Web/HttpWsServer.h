#pragma once

#include "Util/PlatformWin32.h"
#include "Dmx/DmxEngine.h"

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace stagelight::web
{

class HttpWsServer
{
public:
    HttpWsServer() = default;
    ~HttpWsServer();

    HttpWsServer(const HttpWsServer&) = delete;
    HttpWsServer& operator=(const HttpWsServer&) = delete;

    bool start(
        dmx::DmxEngine& engine,
        const std::string& bindAddress,
        int port,
        const std::filesystem::path& webRoot);
    void stop();

    bool isRunning() const noexcept { return running_.load(std::memory_order_acquire); }
    int port() const noexcept { return port_; }
    int connectedWsClients() const noexcept { return wsClientCount_.load(std::memory_order_acquire); }
    int connectedStagePlayerClients() const noexcept { return stagePlayerClientCount_.load(std::memory_order_acquire); }

    static std::string computeWebSocketAccept(const std::string& clientKey);
    static std::vector<std::string> listLocalIpv4Addresses();

private:
    struct ClientSession
    {
        SOCKET socket { INVALID_SOCKET };
        std::thread thread;
        std::atomic<bool> finished { false };
    };

    void acceptLoop();
    void handleClient(ClientSession* session);
    void handleWebSocket(SOCKET clientSock);
    void handleStagePlayerWebSocket(SOCKET clientSock);
    void pruneFinishedClientsLocked();

    std::string handleCommandJson(const std::string& bodyUtf8) const;
    static bool sendAll(SOCKET sock, const char* data, size_t len);
    static void sendHttpResponse(
        SOCKET sock,
        int statusCode,
        const std::string& statusText,
        const std::string& contentType,
        const std::string& body,
        const std::string& extraHeaders = {});
    static bool sendWsTextFrame(SOCKET sock, const std::string& text);
    static bool readWsFrame(SOCKET sock, uint8_t& outOpcode, std::string& outPayload, int timeoutMs);
    static std::string guessContentType(const std::filesystem::path& p);

    dmx::DmxEngine* engine_ { nullptr };
    std::string bindAddress_ { "0.0.0.0" };
    int port_ { 8090 };
    std::filesystem::path webRoot_;

    SOCKET listenSocket_ { INVALID_SOCKET };
    std::atomic<bool> running_ { false };
    std::atomic<bool> stopRequested_ { false };
    std::atomic<int> wsClientCount_ { 0 };
    std::atomic<int> stagePlayerClientCount_ { 0 };

    std::thread acceptThread_;
    mutable std::mutex clientsMutex_;
    std::vector<std::unique_ptr<ClientSession>> clients_;
};

} // namespace stagelight::web
