#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace wavedeck
{

struct StageLightSceneItem
{
    juce::String id;
    juce::String name;
    juce::String category;
};

struct StageLightResult
{
    bool ok = false;
    juce::String error;
};

struct StageLightScenesResult
{
    bool connected = false;
    std::vector<StageLightSceneItem> scenes;
    juce::String error;
};

class StageLightClient
{
public:
    static std::vector<StageLightSceneItem> getDefaultFallbackScenes();
    static std::vector<StageLightSceneItem> parseScenesJson(const juce::String& jsonText);

    explicit StageLightClient(int timeoutMs = 1500);

    StageLightResult checkStatus(const juce::String& host, int port) const;
    StageLightScenesResult fetchScenes(const juce::String& host, int port) const;
    StageLightResult activateScene(const juce::String& host, int port, const juce::String& sceneId, int fadeMs) const;

private:
    struct HttpResponse
    {
        bool ok = false;
        int statusCode = 0;
        juce::String body;
        juce::String error;
    };

    HttpResponse sendRequest(const juce::String& method,
                             const juce::String& host,
                             int port,
                             const juce::String& path,
                             const juce::String& jsonBody = {}) const;

    int timeoutMs_;
};

} // namespace wavedeck
