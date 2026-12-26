#include "Core/StageLightClient.h"

#include <sstream>

namespace wavedeck
{

StageLightClient::StageLightClient(int timeoutMs)
    : timeoutMs_(juce::jlimit(100, 10000, timeoutMs))
{
}

std::vector<StageLightSceneItem> StageLightClient::getDefaultFallbackScenes()
{
    return {
        { "dmxc3_21_song_setstart", "21 Song Setstart", "dmxc3_song" },
        { "dmxc3_20_song_setpause", "20 Song Setpause", "dmxc3_song" },
        { "pause_warm", "Pause / Ansage Warm", "pause" },
        { "auto_start_warm", "Auto-Start Grundlicht", "base_pause" },
        { "dmxc3_setpause_blau", "Setpause blau", "dmxc3_song" }
    };
}

std::vector<StageLightSceneItem> StageLightClient::parseScenesJson(const juce::String& jsonText)
{
    std::vector<StageLightSceneItem> out;
    const auto parsed = juce::JSON::parse(jsonText);
    juce::Array<juce::var>* arr = nullptr;
    if (parsed.isArray())
    {
        arr = parsed.getArray();
    }
    else if (auto* obj = parsed.getDynamicObject())
    {
        const auto& scenesVar = obj->getProperty("scenes");
        if (scenesVar.isArray())
            arr = scenesVar.getArray();
    }

    if (arr == nullptr)
        return out;

    for (const auto& entry : *arr)
    {
        if (auto* o = entry.getDynamicObject())
        {
            const auto id = o->getProperty("id").toString().trim();
            if (id.isEmpty()) continue;
            auto name = o->getProperty("name").toString().trim();
            if (name.isEmpty()) name = id;
            const auto category = o->getProperty("category").toString().trim();
            out.push_back({ id, name, category });
        }
    }
    return out;
}

StageLightClient::HttpResponse StageLightClient::sendRequest(
    const juce::String& method,
    const juce::String& host,
    int port,
    const juce::String& path,
    const juce::String& jsonBody) const
{
    HttpResponse resp;
    const juce::String cleanHost = host.trim().isEmpty() ? juce::String("127.0.0.1") : host.trim();
    const int cleanPort = (port >= 1 && port <= 65535) ? port : 8090;

    juce::StreamingSocket socket;
    if (!socket.connect(cleanHost, cleanPort, timeoutMs_))
    {
        resp.error = "Keine Verbindung zu " + cleanHost + ":" + juce::String(cleanPort);
        return resp;
    }

    const auto bodyUtf8 = jsonBody.toRawUTF8();
    const int bodyLen = static_cast<int>(std::strlen(bodyUtf8));

    juce::String req;
    req << method << " " << path << " HTTP/1.1\r\n"
        << "Host: " << cleanHost << ":" << cleanPort << "\r\n"
        << "Connection: close\r\n";
    if (bodyLen > 0)
    {
        req << "Content-Type: application/json; charset=utf-8\r\n"
            << "Content-Length: " << bodyLen << "\r\n";
    }
    req << "\r\n";
    if (bodyLen > 0)
        req << jsonBody;

    const auto reqUtf8 = req.toRawUTF8();
    const int reqLen = static_cast<int>(std::strlen(reqUtf8));
    if (socket.write(reqUtf8, reqLen) < reqLen)
    {
        resp.error = "Fehler beim Senden an StageLight.";
        socket.close();
        return resp;
    }

    juce::MemoryBlock data;
    char buf[4096];
    const auto startMs = juce::Time::getMillisecondCounter();
    while (static_cast<int>(juce::Time::getMillisecondCounter() - startMs) < timeoutMs_)
    {
        const int ready = socket.waitUntilReady(true, 100);
        if (ready < 0) break;
        if (ready == 0) continue;
        const int n = socket.read(buf, sizeof(buf), false);
        if (n <= 0) break;
        data.append(buf, static_cast<size_t>(n));
    }
    socket.close();

    if (data.getSize() == 0)
    {
        resp.error = "Leere Antwort von StageLight.";
        return resp;
    }

    const juce::String raw = juce::String::fromUTF8(static_cast<const char*>(data.getData()), static_cast<int>(data.getSize()));
    const int headerEnd = raw.indexOf("\r\n\r\n");
    const juce::String headers = headerEnd >= 0 ? raw.substring(0, headerEnd) : raw;
    resp.body = headerEnd >= 0 ? raw.substring(headerEnd + 4) : juce::String();

    const auto firstLine = headers.upToFirstOccurrenceOf("\r\n", false, false);
    const auto tokens = juce::StringArray::fromTokens(firstLine, " ", "");
    if (tokens.size() >= 2)
        resp.statusCode = tokens[1].getIntValue();

    resp.ok = (resp.statusCode >= 200 && resp.statusCode < 300);
    if (!resp.ok && resp.error.isEmpty())
        resp.error = "HTTP " + juce::String(resp.statusCode);
    return resp;
}

StageLightResult StageLightClient::checkStatus(const juce::String& host, int port) const
{
    const auto resp = sendRequest("GET", host, port, "/api/status");
    return { resp.ok, resp.ok ? juce::String() : resp.error };
}

StageLightScenesResult StageLightClient::fetchScenes(const juce::String& host, int port) const
{
    StageLightScenesResult out;
    const auto resp = sendRequest("GET", host, port, "/api/scenes");
    if (!resp.ok)
    {
        out.connected = false;
        out.error = resp.error;
        return out;
    }
    out.connected = true;
    out.scenes = parseScenesJson(resp.body);
    return out;
}

StageLightResult StageLightClient::activateScene(const juce::String& host, int port, const juce::String& sceneId, int fadeMs) const
{
    if (sceneId.trim().isEmpty())
        return { false, juce::String::fromUTF8("Keine StageLight-Szene ausgew\xc3\xa4hlt.") };

    auto* payload = new juce::DynamicObject();
    payload->setProperty("action", "activate");
    payload->setProperty("sceneId", sceneId.trim());
    payload->setProperty("fadeMs", juce::jlimit(0, 30000, fadeMs));
    const juce::String body = juce::JSON::toString(juce::var(payload), true);

    const auto resp = sendRequest("POST", host, port, "/api/scene", body);
    if (!resp.ok)
    {
        juce::String errMsg = resp.error;
        const auto errJson = juce::JSON::parse(resp.body);
        if (auto* o = errJson.getDynamicObject(); o != nullptr && o->hasProperty("error"))
            errMsg = o->getProperty("error").toString();
        return { false, errMsg };
    }
    return { true, {} };
}

} // namespace wavedeck
