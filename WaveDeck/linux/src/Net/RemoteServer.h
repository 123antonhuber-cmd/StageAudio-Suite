#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>
#include <memory>

namespace wavedeck
{

struct RemoteCueDto
{
    juce::String id;
    juce::String name;
    juce::String timeDisplay = "00:00.0";
    double positionSeconds = 0.0;
    bool isActive = false;
};

struct RemoteTrackDto
{
    int index = 0;
    int number = 1;
    juce::String title;
    juce::String artist;
    juce::String durationDisplay = "00:00";
    juce::String cueDisplay = "00:00.0";
    bool isPlaying = false;
};

struct RemoteStatusSnapshot
{
    int instance = 1;
    juce::String theme = "Cyan";
    bool isPlaying = false;
    bool isFadingOut = false;
    bool isCrossfading = false;
    bool isModeration = false;
    bool isMuted = false;
    int volume = 85;
    double moderationDuckDb = -14.0;
    double fadeOutSeconds = 3.0;
    double crossfadeSeconds = 4.0;
    bool crossfadeAuto = true;
    juce::String trackEndAction = "AutoPlayNext";
    juce::String currentTitle;
    juce::String currentArtist;
    juce::String currentDisplay = "Kein Track geladen";
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    juce::String elapsedDisplay = "00:00";
    juce::String remainingDisplay = "-00:00";
    juce::String remainingPreciseDisplay = "-00:00.0";
    double remainingSeconds = 0.0;
    juce::String totalDisplay = "00:00";
    juce::String nextTitle = "-";
    juce::String playlistRemainingDisplay = "00:00";
    int playlistCount = 0;
    bool stageLightConnected = false;
    double stageLightTransitionSeconds = 4.0;
    juce::String stageLightSetStartScene;
    juce::String stageLightPauseScene;
    std::vector<RemoteCueDto> cues;
    std::vector<RemoteTrackDto> playlist;

    juce::String toJsonString() const;
};

class RemoteServer : private juce::Thread
{
public:
    static constexpr int kBasePort = 18400;

    using StatusProvider = std::function<RemoteStatusSnapshot()>;
    using CommandHandler = std::function<bool(const juce::String& cmd, const juce::StringPairArray& query)>;

    static const char* getWebRemoteHtml();

    RemoteServer(int instanceNumber, StatusProvider statusProvider, CommandHandler commandHandler);
    ~RemoteServer() override;

    bool start(bool allowLan = true);
    void stop();

    int getPort() const noexcept { return port_; }
    bool isRunning() const noexcept { return running_.load(); }
    bool isLanBound() const noexcept { return lanBound_.load(); }

private:
    void run() override;
    void handleClient(std::unique_ptr<juce::StreamingSocket> client);
    void writeHttpResponse(juce::StreamingSocket& client,
                           int statusCode,
                           const juce::String& contentType,
                           const juce::String& body);
    void proxyRequest(juce::StreamingSocket& client, int targetInst, const juce::String& subPathAndQuery);

    int instanceNumber_ = 1;
    int port_ = kBasePort + 1;
    StatusProvider statusProvider_;
    CommandHandler commandHandler_;

    std::atomic<bool> running_{ false };
    std::atomic<bool> lanBound_{ false };
    std::unique_ptr<juce::StreamingSocket> serverSocket_;
};

} // namespace wavedeck
