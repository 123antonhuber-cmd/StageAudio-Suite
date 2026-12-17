#include "Web/HttpWsServer.h"
#include "Util/BackupManager.h"
#include "Util/Json.h"
#include "Web/QrCodeGenerator.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#ifndef _WIN32
#include <ifaddrs.h>
#endif

namespace stagelight::web
{

namespace
{

constexpr const char* kWsMagicGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

uint32_t rotl32(uint32_t v, int bits) noexcept
{
    return (v << bits) | (v >> (32 - bits));
}

std::array<uint8_t, 20> sha1(const std::string& input)
{
    std::vector<uint8_t> msg(input.begin(), input.end());
    const uint64_t bitLen = static_cast<uint64_t>(msg.size()) * 8ULL;

    msg.push_back(0x80);
    while ((msg.size() % 64) != 56)
        msg.push_back(0x00);

    for (int shift = 56; shift >= 0; shift -= 8)
        msg.push_back(static_cast<uint8_t>((bitLen >> shift) & 0xFF));

    uint32_t h0 = 0x67452301;
    uint32_t h1 = 0xEFCDAB89;
    uint32_t h2 = 0x98BADCFE;
    uint32_t h3 = 0x10325476;
    uint32_t h4 = 0xC3D2E1F0;

    for (size_t chunk = 0; chunk < msg.size(); chunk += 64)
    {
        uint32_t w[80] {};
        for (int i = 0; i < 16; ++i)
        {
            const size_t idx = chunk + static_cast<size_t>(i * 4);
            w[i] = (static_cast<uint32_t>(msg[idx]) << 24)
                 | (static_cast<uint32_t>(msg[idx + 1]) << 16)
                 | (static_cast<uint32_t>(msg[idx + 2]) << 8)
                 | static_cast<uint32_t>(msg[idx + 3]);
        }
        for (int i = 16; i < 80; ++i)
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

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
                k = 0x5A827999;
            }
            else if (i < 40)
            {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            }
            else if (i < 60)
            {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            }
            else
            {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            const uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = temp;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    std::array<uint8_t, 20> digest {};
    const uint32_t hs[5] = { h0, h1, h2, h3, h4 };
    for (int i = 0; i < 5; ++i)
    {
        digest[static_cast<size_t>(i * 4 + 0)] = static_cast<uint8_t>((hs[i] >> 24) & 0xFF);
        digest[static_cast<size_t>(i * 4 + 1)] = static_cast<uint8_t>((hs[i] >> 16) & 0xFF);
        digest[static_cast<size_t>(i * 4 + 2)] = static_cast<uint8_t>((hs[i] >> 8) & 0xFF);
        digest[static_cast<size_t>(i * 4 + 3)] = static_cast<uint8_t>(hs[i] & 0xFF);
    }
    return digest;
}

std::string base64Encode(const uint8_t* data, size_t len)
{
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);

    for (size_t i = 0; i < len; i += 3)
    {
        const uint32_t b0 = data[i];
        const uint32_t b1 = (i + 1 < len) ? data[i + 1] : 0;
        const uint32_t b2 = (i + 2 < len) ? data[i + 2] : 0;
        const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;

        out.push_back(kAlphabet[(triple >> 18) & 0x3F]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? kAlphabet[(triple >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? kAlphabet[triple & 0x3F] : '=');
    }
    return out;
}

std::string toLowerAscii(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimAscii(const std::string& s)
{
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
        ++start;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
        --end;
    return s.substr(start, end - start);
}

int hexVal(char c) noexcept
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

std::string urlDecode(const std::string& in)
{
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (in[i] == '+')
        {
            out.push_back(' ');
        }
        else if (in[i] == '%' && i + 2 < in.size())
        {
            const int hi = hexVal(in[i + 1]);
            const int lo = hexVal(in[i + 2]);
            if (hi >= 0 && lo >= 0)
            {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
            }
            else
            {
                out.push_back(in[i]);
            }
        }
        else
        {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::map<std::string, std::string> parseQueryString(const std::string& qs)
{
    std::map<std::string, std::string> out;
    size_t pos = 0;
    while (pos < qs.size())
    {
        const size_t amp = qs.find('&', pos);
        const std::string pair = (amp == std::string::npos) ? qs.substr(pos) : qs.substr(pos, amp - pos);
        if (!pair.empty())
        {
            const size_t eq = pair.find('=');
            if (eq == std::string::npos)
                out.insert_or_assign(urlDecode(pair), std::string());
            else
                out.insert_or_assign(urlDecode(pair.substr(0, eq)), urlDecode(pair.substr(eq + 1)));
        }
        if (amp == std::string::npos)
            break;
        pos = amp + 1;
    }
    return out;
}

bool recvExact(SOCKET sock, uint8_t* buf, size_t len, int timeoutMs)
{
    size_t received = 0;
    while (received < len)
    {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(sock, &readSet);

        timeval tv {};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;

        const int ready = select(static_cast<int>(sock) + 1, &readSet, nullptr, nullptr, &tv);
        if (ready <= 0)
            return false;

        const int n = recv(sock, reinterpret_cast<char*>(buf + received), static_cast<int>(len - received), 0);
        if (n <= 0)
            return false;
        received += static_cast<size_t>(n);
    }
    return true;
}

} // namespace

HttpWsServer::~HttpWsServer()
{
    stop();
}

std::string HttpWsServer::computeWebSocketAccept(const std::string& clientKey)
{
    const auto digest = sha1(trimAscii(clientKey) + kWsMagicGuid);
    return base64Encode(digest.data(), digest.size());
}

std::vector<std::string> HttpWsServer::listLocalIpv4Addresses()
{
    std::vector<std::string> ips;
#ifdef _WIN32
    char hostName[256] {};
    if (gethostname(hostName, sizeof(hostName)) != 0)
        return ips;

    addrinfo hints {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* res = nullptr;
    if (getaddrinfo(hostName, nullptr, &hints, &res) != 0 || res == nullptr)
        return ips;

    for (addrinfo* ptr = res; ptr != nullptr; ptr = ptr->ai_next)
    {
        if (ptr->ai_family != AF_INET || ptr->ai_addr == nullptr)
            continue;
        auto* addr = reinterpret_cast<sockaddr_in*>(ptr->ai_addr);
        char ipStr[INET_ADDRSTRLEN] {};
        if (inet_ntop(AF_INET, &(addr->sin_addr), ipStr, sizeof(ipStr)) != nullptr)
        {
            const std::string s(ipStr);
            if (s != "127.0.0.1" && std::find(ips.begin(), ips.end(), s) == ips.end())
                ips.push_back(s);
        }
    }
    freeaddrinfo(res);
#else
    ifaddrs* ifAddrList = nullptr;
    if (::getifaddrs(&ifAddrList) == 0 && ifAddrList != nullptr)
    {
        for (ifaddrs* ifa = ifAddrList; ifa != nullptr; ifa = ifa->ifa_next)
        {
            if (ifa->ifa_addr == nullptr || ifa->ifa_addr->sa_family != AF_INET)
                continue;
            const auto* addr = reinterpret_cast<const sockaddr_in*>(ifa->ifa_addr);
            char ipStr[INET_ADDRSTRLEN] {};
            if (inet_ntop(AF_INET, &(addr->sin_addr), ipStr, sizeof(ipStr)) != nullptr)
            {
                const std::string s(ipStr);
                if (s != "127.0.0.1" && std::find(ips.begin(), ips.end(), s) == ips.end())
                    ips.push_back(s);
            }
        }
        ::freeifaddrs(ifAddrList);
    }
#endif
    return ips;
}

bool HttpWsServer::start(
    dmx::DmxEngine& engine,
    const std::string& bindAddress,
    int port,
    const std::filesystem::path& webRoot)
{
    if (running_.load(std::memory_order_acquire))
        return true;

    engine_ = &engine;
    bindAddress_ = bindAddress.empty() ? "0.0.0.0" : bindAddress;
    port_ = port;
    webRoot_ = webRoot;

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET)
        return false;

    int reuseAddr = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuseAddr), sizeof(reuseAddr));

    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port_));
    if (bindAddress_ == "0.0.0.0")
    {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    }
    else
    {
        if (inet_pton(AF_INET, bindAddress_.c_str(), &addr.sin_addr) != 1)
            addr.sin_addr.s_addr = htonl(INADDR_ANY);
    }

    if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        closesocket(sock);
        return false;
    }

    if (listen(sock, SOMAXCONN) == SOCKET_ERROR)
    {
        closesocket(sock);
        return false;
    }

    listenSocket_ = sock;
    stopRequested_.store(false, std::memory_order_release);
    running_.store(true, std::memory_order_release);
    acceptThread_ = std::thread(&HttpWsServer::acceptLoop, this);
    return true;
}

void HttpWsServer::stop()
{
    stopRequested_.store(true, std::memory_order_release);

    if (listenSocket_ != INVALID_SOCKET)
    {
        closesocket(listenSocket_);
        listenSocket_ = INVALID_SOCKET;
    }

    if (acceptThread_.joinable())
        acceptThread_.join();

    std::vector<std::unique_ptr<ClientSession>> activeClients;
    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        for (auto& c : clients_)
        {
            if (c->socket != INVALID_SOCKET)
            {
                shutdown(c->socket, SD_BOTH);
                closesocket(c->socket);
                c->socket = INVALID_SOCKET;
            }
        }
        activeClients = std::move(clients_);
    }

    for (auto& c : activeClients)
    {
        if (c->thread.joinable())
            c->thread.join();
    }

    running_.store(false, std::memory_order_release);
}

void HttpWsServer::pruneFinishedClientsLocked()
{
    for (auto it = clients_.begin(); it != clients_.end();)
    {
        if ((*it)->finished.load(std::memory_order_acquire))
        {
            if ((*it)->thread.joinable())
                (*it)->thread.join();
            it = clients_.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void HttpWsServer::acceptLoop()
{
    while (!stopRequested_.load(std::memory_order_acquire))
    {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(listenSocket_, &readSet);

        timeval tv {};
        tv.tv_sec = 0;
        tv.tv_usec = 200000;

        const int ready = select(static_cast<int>(listenSocket_) + 1, &readSet, nullptr, nullptr, &tv);
        if (ready <= 0)
            continue;

        SOCKET clientSock = accept(listenSocket_, nullptr, nullptr);
        if (clientSock == INVALID_SOCKET)
            continue;

        int noDelay = 1;
        setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

        std::lock_guard<std::mutex> lock(clientsMutex_);
        pruneFinishedClientsLocked();

        auto session = std::make_unique<ClientSession>();
        session->socket = clientSock;
        ClientSession* rawPtr = session.get();
        session->thread = std::thread(&HttpWsServer::handleClient, this, rawPtr);
        clients_.push_back(std::move(session));
    }
}

void HttpWsServer::handleClient(ClientSession* session)
{
    SOCKET sock = session->socket;
    std::string buffer;
    buffer.reserve(4096);

    char chunk[2048];
    size_t headerEnd = std::string::npos;

    while (!stopRequested_.load(std::memory_order_acquire))
    {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(sock, &readSet);
        timeval tv {};
        tv.tv_sec = 2;
        tv.tv_usec = 0;

        const int ready = select(static_cast<int>(sock) + 1, &readSet, nullptr, nullptr, &tv);
        if (ready <= 0)
            break;

        const int n = recv(sock, chunk, sizeof(chunk), 0);
        if (n <= 0)
            break;

        buffer.append(chunk, static_cast<size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd != std::string::npos)
            break;
        if (buffer.size() > 32768)
            break;
    }

    if (headerEnd != std::string::npos)
    {
        const std::string headerBlock = buffer.substr(0, headerEnd);
        std::string body = buffer.substr(headerEnd + 4);

        std::istringstream headerStream(headerBlock);
        std::string requestLine;
        std::getline(headerStream, requestLine);
        if (!requestLine.empty() && requestLine.back() == '\r')
            requestLine.pop_back();

        std::istringstream reqParts(requestLine);
        std::string method;
        std::string path;
        reqParts >> method >> path;

        // Extract query string if present.
        std::string queryString;
        if (const size_t q = path.find('?'); q != std::string::npos)
        {
            queryString = path.substr(q + 1);
            path = path.substr(0, q);
        }
        const auto queryParams = parseQueryString(queryString);

        std::map<std::string, std::string> headers;
        std::string line;
        while (std::getline(headerStream, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            const size_t colon = line.find(':');
            if (colon != std::string::npos)
            {
                const std::string k = toLowerAscii(trimAscii(line.substr(0, colon)));
                const std::string v = trimAscii(line.substr(colon + 1));
                headers.insert_or_assign(k, v);
            }
        }

        constexpr size_t kMaxHttpBodyBytes = 16U * 1024U * 1024U;
        size_t contentLength = 0;
        bool payloadTooLarge = false;
        if (const auto it = headers.find("content-length"); it != headers.end())
        {
            try
            {
                const unsigned long long parsedLen = std::stoull(it->second);
                if (parsedLen > kMaxHttpBodyBytes)
                    payloadTooLarge = true;
                else
                    contentLength = static_cast<size_t>(parsedLen);
            }
            catch (...)
            {
                contentLength = 0;
            }
        }

        if (payloadTooLarge)
        {
            util::Json err = util::Json::object();
            err["ok"] = false;
            err["error"] = "Anfrage-Body ueberschreitet das 16-MB-Limit";
            sendHttpResponse(sock, 413, "Payload Too Large", "application/json; charset=utf-8", err.dump());
        }
        else
        {
            while (body.size() < contentLength && !stopRequested_.load(std::memory_order_acquire))
            {
                fd_set bodyReadSet;
                FD_ZERO(&bodyReadSet);
                FD_SET(sock, &bodyReadSet);
                timeval bodyTv {};
                bodyTv.tv_sec = 5;
                bodyTv.tv_usec = 0;
                if (select(static_cast<int>(sock) + 1, &bodyReadSet, nullptr, nullptr, &bodyTv) <= 0)
                    break;

                const int n = recv(sock, chunk, sizeof(chunk), 0);
                if (n <= 0)
                    break;
                body.append(chunk, static_cast<size_t>(n));
            }
            if (body.size() > contentLength)
                body.resize(contentLength);

        const std::string spPath = engine_->stagePlayerWsPath();
        const bool isUiWs = (path == "/ws/ui");
        const bool isStagePlayerWs = (path == spPath);
        const bool isWsUpgrade =
            method == "GET" &&
            (isUiWs || isStagePlayerWs) &&
            headers.count("upgrade") &&
            toLowerAscii(headers["upgrade"]) == "websocket" &&
            headers.count("sec-websocket-key");

        if (isWsUpgrade)
        {
            const std::string acceptKey = computeWebSocketAccept(headers["sec-websocket-key"]);
            std::ostringstream resp;
            resp << "HTTP/1.1 101 Switching Protocols\r\n"
                 << "Upgrade: websocket\r\n"
                 << "Connection: Upgrade\r\n"
                 << "Sec-WebSocket-Accept: " << acceptKey << "\r\n\r\n";
            const std::string respStr = resp.str();
            if (sendAll(sock, respStr.data(), respStr.size()))
            {
                if (isStagePlayerWs)
                    handleStagePlayerWebSocket(sock);
                else
                    handleWebSocket(sock);
            }
        }
        else if (method == "GET" && path == "/api/status")
        {
            const std::string jsonOut = engine_->getSnapshotJson().dump();
            sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", jsonOut);
        }
        else if (method == "GET" && path == "/api/scenes")
        {
            const std::string jsonOut = engine_->getScenesJson().dump();
            sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", jsonOut);
        }
        else if (method == "GET" && path == "/api/midi")
        {
            const std::string jsonOut = engine_->getMidiJson().dump();
            sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", jsonOut);
        }
        else if (method == "GET" && path == "/api/backups")
        {
            const std::string jsonOut = engine_->listLocalBackupsJson().dump();
            sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", jsonOut);
        }
        else if (method == "GET" && path == "/api/backup/export")
        {
            std::string fileParam;
            if (const auto it = queryParams.find("file"); it != queryParams.end())
                fileParam = it->second;

            if (!fileParam.empty())
            {
                std::string rawJson;
                std::string err;
                if (!engine_->readLocalBackupRaw(fileParam, rawJson, &err))
                {
                    util::Json errJson = util::Json::object();
                    errJson["ok"] = false;
                    errJson["error"] = err;
                    sendHttpResponse(sock, 404, "Not Found", "application/json; charset=utf-8", errJson.dump());
                }
                else
                {
                    const std::string hdr = "Content-Disposition: attachment; filename=\"" + fileParam + "\"\r\n";
                    sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", rawJson, hdr);
                }
            }
            else
            {
                std::string scope = "full";
                std::string label;
                if (const auto it = queryParams.find("scope"); it != queryParams.end() && !it->second.empty())
                    scope = it->second;
                if (const auto it = queryParams.find("label"); it != queryParams.end())
                    label = it->second;

                util::Json backupDoc;
                std::string err;
                if (!engine_->buildBackupJson(scope, label, backupDoc, &err))
                {
                    util::Json errJson = util::Json::object();
                    errJson["ok"] = false;
                    errJson["error"] = err;
                    sendHttpResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", errJson.dump());
                }
                else
                {
                    const std::string dlName = util::BackupManager::makeExportFilename(scope);
                    const std::string hdr = "Content-Disposition: attachment; filename=\"" + dlName + "\"\r\n";
                    sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", backupDoc.dump(2) + "\n", hdr);
                }
            }
        }
        else if (method == "POST" && (path == "/api/backup/create" || path == "/api/backup/restore" || path == "/api/backup/delete"))
        {
            util::Json reqJson;
            std::string parseErr;
            if (body.empty() && path == "/api/backup/create")
            {
                reqJson = util::Json::object();
            }
            else if (!util::Json::parse(body, reqJson, &parseErr))
            {
                util::Json err = util::Json::object();
                err["ok"] = false;
                err["error"] = parseErr;
                sendHttpResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", err.dump());
                reqJson = util::Json();
            }

            if (reqJson.isObject())
            {
                std::string cmdErr;
                if (path == "/api/backup/create")
                {
                    util::BackupInfo info;
                    const std::string scope = reqJson.getString("scope", "full");
                    const std::string label = reqJson.getString("label");
                    if (!engine_->createLocalBackup(scope, label, &info, &cmdErr))
                    {
                        util::Json err = util::Json::object();
                        err["ok"] = false;
                        err["error"] = cmdErr;
                        sendHttpResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", err.dump());
                    }
                    else
                    {
                        util::Json resp = util::Json::object();
                        resp["ok"] = true;
                        resp["backup"] = util::BackupManager::backupInfoToJson(info);
                        resp["backups"] = engine_->listLocalBackupsJson().at("backups");
                        sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", resp.dump());
                    }
                }
                else if (path == "/api/backup/restore")
                {
                    util::BackupRestoreResult res;
                    if (!engine_->applyBackupRestore(reqJson, &res, &cmdErr))
                    {
                        util::Json err = util::Json::object();
                        err["ok"] = false;
                        err["error"] = cmdErr;
                        sendHttpResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", err.dump());
                    }
                    else
                    {
                        util::Json resp = util::Json::object();
                        resp["ok"] = true;
                        resp["restoredScenes"] = res.restoredScenes;
                        resp["restoredPatch"] = res.restoredPatch;
                        resp["restoredAppConfig"] = res.restoredAppConfig;
                        resp["restartRecommended"] = res.restartRecommended;
                        resp["safetyBackup"] = res.safetyBackupFilename;
                        resp["sceneCount"] = res.sceneCount;
                        resp["folderCount"] = res.folderCount;
                        resp["fixtureCount"] = res.fixtureCount;
                        resp["snapshot"] = engine_->getSnapshotJson();
                        resp["backups"] = engine_->listLocalBackupsJson().at("backups");
                        sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", resp.dump());
                    }
                }
                else
                {
                    const std::string filename = reqJson.getString("filename");
                    if (!engine_->deleteLocalBackup(filename, &cmdErr))
                    {
                        util::Json err = util::Json::object();
                        err["ok"] = false;
                        err["error"] = cmdErr;
                        sendHttpResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", err.dump());
                    }
                    else
                    {
                        util::Json resp = util::Json::object();
                        resp["ok"] = true;
                        resp["backups"] = engine_->listLocalBackupsJson().at("backups");
                        sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", resp.dump());
                    }
                }
            }
        }
        else if (method == "GET" && path == "/api/network")
        {
            const auto lanIps = listLocalIpv4Addresses();
            std::vector<std::string> urls;
            for (const auto& ip : lanIps)
                urls.push_back("http://" + ip + ":" + std::to_string(port_));
            const std::string localUrl = "http://127.0.0.1:" + std::to_string(port_);
            if (urls.empty())
                urls.push_back(localUrl);

            util::Json net = util::Json::object();
            net["port"] = port_;
            net["primaryUrl"] = urls.front();
            net["localUrl"] = localUrl;
            util::Json arr = util::Json::array();
            for (const auto& u : urls)
                arr.pushBack(u);
            net["urls"] = std::move(arr);
            sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", net.dump());
        }
        else if (method == "GET" && path == "/api/qr.svg")
        {
            const auto lanIps = listLocalIpv4Addresses();
            const std::string primaryUrl = lanIps.empty()
                ? ("http://127.0.0.1:" + std::to_string(port_))
                : ("http://" + lanIps.front() + ":" + std::to_string(port_));
            const QrCode qr = QrCode::encodeText(primaryUrl);
            const std::string svg = qr.toSvg(4);
            if (svg.empty())
                sendHttpResponse(sock, 500, "Internal Server Error", "text/plain; charset=utf-8", "QR Error");
            else
                sendHttpResponse(sock, 200, "OK", "image/svg+xml; charset=utf-8", svg);
        }
        else if (method == "POST" && (path == "/api/fixture" || path == "/api/raw" || path == "/api/settings" || path == "/api/trigger" || path == "/api/calibration" || path == "/api/scene" || path == "/api/import/dmxc3" || path == "/api/clock" || path == "/api/midi"))
        {
            util::Json reqJson;
            std::string parseErr;
            if (!util::Json::parse(body, reqJson, &parseErr))
            {
                util::Json err = util::Json::object();
                err["ok"] = false;
                err["error"] = parseErr;
                sendHttpResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", err.dump());
            }
            else
            {
                std::string cmdErr;
                bool ok = false;
                int importedCount = 0;
                if (path == "/api/fixture")
                    ok = engine_->applyFixtureCommand(reqJson, &cmdErr);
                else if (path == "/api/raw")
                    ok = engine_->applyRawCommand(reqJson, &cmdErr);
                else if (path == "/api/settings")
                    ok = engine_->applySettingsCommand(reqJson, &cmdErr);
                else if (path == "/api/trigger")
                    ok = engine_->applyTriggerCommand(reqJson, &cmdErr);
                else if (path == "/api/calibration")
                    ok = engine_->applyCalibrationCommand(reqJson, &cmdErr);
                else if (path == "/api/scene")
                    ok = engine_->applySceneCommand(reqJson, &cmdErr);
                else if (path == "/api/clock")
                    ok = engine_->applyClockCommand(reqJson, &cmdErr);
                else if (path == "/api/midi")
                    ok = engine_->applyMidiCommand(reqJson, &cmdErr);
                else
                    ok = engine_->applyImportDmxc3Command(reqJson, &importedCount, &cmdErr);

                if (!ok)
                {
                    util::Json err = util::Json::object();
                    err["ok"] = false;
                    err["error"] = cmdErr;
                    sendHttpResponse(sock, 400, "Bad Request", "application/json; charset=utf-8", err.dump());
                }
                else
                {
                    auto snap = engine_->getSnapshotJson();
                    if (path == "/api/import/dmxc3")
                        snap["importedCount"] = importedCount;
                    sendHttpResponse(sock, 200, "OK", "application/json; charset=utf-8", snap.dump());
                }
            }
        }
        else if (method == "GET" && (path == "/docs/StageLight_Handbuch.html" || path == "/handbuch"))
        {
            const std::filesystem::path manualPath = webRoot_.parent_path() / "docs" / "StageLight_Handbuch.html";
            std::ifstream ifs(manualPath, std::ios::binary);
            if (!ifs)
            {
                sendHttpResponse(sock, 404, "Not Found", "text/plain; charset=utf-8", "Not Found");
            }
            else
            {
                std::ostringstream fileBuf;
                fileBuf << ifs.rdbuf();
                sendHttpResponse(sock, 200, "OK", "text/html; charset=utf-8", fileBuf.str());
            }
        }
        else if (method == "GET")
        {
            std::string rel = (path == "/") ? "index.html" : path.substr(1);
            if (rel.find("..") != std::string::npos)
            {
                sendHttpResponse(sock, 403, "Forbidden", "text/plain; charset=utf-8", "Forbidden");
            }
            else
            {
                const std::filesystem::path filePath = webRoot_ / rel;
                std::ifstream ifs(filePath, std::ios::binary);
                if (!ifs)
                {
                    sendHttpResponse(sock, 404, "Not Found", "text/plain; charset=utf-8", "Not Found");
                }
                else
                {
                    std::ostringstream fileBuf;
                    fileBuf << ifs.rdbuf();
                    sendHttpResponse(sock, 200, "OK", guessContentType(filePath), fileBuf.str());
                }
            }
        }
        else
        {
            sendHttpResponse(sock, 405, "Method Not Allowed", "text/plain; charset=utf-8", "Method Not Allowed");
        }
        }
    }

    if (session->socket != INVALID_SOCKET)
    {
        shutdown(session->socket, SD_BOTH);
        closesocket(session->socket);
        session->socket = INVALID_SOCKET;
    }
    session->finished.store(true, std::memory_order_release);
}

std::string HttpWsServer::handleCommandJson(const std::string& bodyUtf8) const
{
    util::Json cmd;
    std::string err;
    if (!util::Json::parse(bodyUtf8, cmd, &err) || !cmd.isObject())
        return {};

    const std::string type = cmd.getString("type");
    if (type == "set_fixture")
        engine_->applyFixtureCommand(cmd);
    else if (type == "set_raw")
        engine_->applyRawCommand(cmd);
    else if (type == "set_settings")
        engine_->applySettingsCommand(cmd);
    else if (type == "set_trigger")
        engine_->applyTriggerCommand(cmd);
    else if (type == "set_calibration")
        engine_->applyCalibrationCommand(cmd);
    else if (type == "scene_cmd")
        engine_->applySceneCommand(cmd);
    else if (type == "clock_cmd")
        engine_->applyClockCommand(cmd);
    else if (type == "midi_cmd")
        engine_->applyMidiCommand(cmd);
    else if (type == "blackout")
        engine_->setBlackout(cmd.getBool("enabled", true));
    else if (type == "request_state")
        return engine_->getSnapshotJson().dump();

    return {};
}

void HttpWsServer::handleWebSocket(SOCKET clientSock)
{
    wsClientCount_.fetch_add(1, std::memory_order_acq_rel);

    uint64_t lastRevisionSent = 0;
    auto lastPush = std::chrono::steady_clock::now() - std::chrono::seconds(1);

    // Send initial full snapshot immediately.
    if (!sendWsTextFrame(clientSock, engine_->getSnapshotJson().dump()))
    {
        wsClientCount_.fetch_sub(1, std::memory_order_acq_rel);
        return;
    }
    lastRevisionSent = engine_->stateRevision();
    lastPush = std::chrono::steady_clock::now();

    while (!stopRequested_.load(std::memory_order_acquire))
    {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(clientSock, &readSet);

        timeval tv {};
        tv.tv_sec = 0;
        tv.tv_usec = 40000; // 40 ms poll cadence (~25 Hz state push)

        const int ready = select(static_cast<int>(clientSock) + 1, &readSet, nullptr, nullptr, &tv);
        if (ready < 0)
            break;

        if (ready > 0)
        {
            uint8_t opcode = 0;
            std::string payload;
            if (!readWsFrame(clientSock, opcode, payload, 500))
                break;

            if (opcode == 0x8) // Close frame -> RFC 6455 close ack
            {
                const uint8_t closeAck[2] = { 0x88, 0x00 };
                sendAll(clientSock, reinterpret_cast<const char*>(closeAck), sizeof(closeAck));
                break;
            }
            if (opcode == 0x9) // Ping -> Pong
            {
                std::vector<uint8_t> pong;
                pong.push_back(0x8A);
                const size_t len = std::min<size_t>(payload.size(), 125);
                pong.push_back(static_cast<uint8_t>(len));
                pong.insert(pong.end(), payload.begin(), payload.begin() + static_cast<ptrdiff_t>(len));
                if (!sendAll(clientSock, reinterpret_cast<const char*>(pong.data()), pong.size()))
                    break;
            }
            else if (opcode == 0x1) // Text frame
            {
                const std::string immediateResp = handleCommandJson(payload);
                if (!immediateResp.empty())
                {
                    if (!sendWsTextFrame(clientSock, immediateResp))
                        break;
                    lastRevisionSent = engine_->stateRevision();
                    lastPush = std::chrono::steady_clock::now();
                }
            }
        }

        const uint64_t currentRev = engine_->stateRevision();
        const auto now = std::chrono::steady_clock::now();
        const auto msSincePush = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastPush).count();
        if (currentRev != lastRevisionSent || msSincePush >= 250)
        {
            if (!sendWsTextFrame(clientSock, engine_->getSnapshotJson().dump()))
                break;
            lastRevisionSent = currentRev;
            lastPush = now;
        }
    }

    if (wsClientCount_.fetch_sub(1, std::memory_order_acq_rel) == 1)
        engine_->releaseMomentaryTriggers();
}

void HttpWsServer::handleStagePlayerWebSocket(SOCKET clientSock)
{
    const int activeCount = stagePlayerClientCount_.fetch_add(1, std::memory_order_acq_rel) + 1;
    engine_->setStagePlayerClientCount(activeCount);

    // Send hello & current scene library immediately on connect.
    if (!sendWsTextFrame(clientSock, engine_->getStagePlayerHelloJson().dump()) ||
        !sendWsTextFrame(clientSock, engine_->getSceneLibrarySummaryJson().dump()))
    {
        const int rem = stagePlayerClientCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        engine_->setStagePlayerClientCount(std::max(0, rem));
        return;
    }

    uint64_t lastLibraryRev = engine_->sceneLibraryRevision();

    while (!stopRequested_.load(std::memory_order_acquire))
    {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(clientSock, &readSet);

        timeval tv {};
        tv.tv_sec = 0;
        tv.tv_usec = 50000; // 50 ms poll cadence

        const int ready = select(static_cast<int>(clientSock) + 1, &readSet, nullptr, nullptr, &tv);
        if (ready < 0)
            break;

        if (ready > 0)
        {
            uint8_t opcode = 0;
            std::string payload;
            if (!readWsFrame(clientSock, opcode, payload, 500))
                break;

            if (opcode == 0x8) // Close frame -> RFC 6455 close ack
            {
                const uint8_t closeAck[2] = { 0x88, 0x00 };
                sendAll(clientSock, reinterpret_cast<const char*>(closeAck), sizeof(closeAck));
                break;
            }
            if (opcode == 0x9) // Ping -> Pong
            {
                std::vector<uint8_t> pong;
                pong.push_back(0x8A);
                const size_t len = std::min<size_t>(payload.size(), 125);
                pong.push_back(static_cast<uint8_t>(len));
                pong.insert(pong.end(), payload.begin(), payload.begin() + static_cast<ptrdiff_t>(len));
                if (!sendAll(clientSock, reinterpret_cast<const char*>(pong.data()), pong.size()))
                    break;
            }
            else if (opcode == 0x1) // Text frame
            {
                util::Json msg;
                std::string parseErr;
                if (!util::Json::parse(payload, msg, &parseErr))
                {
                    util::Json err = util::Json::object();
                    err["type"] = "error";
                    err["message"] = parseErr;
                    if (!sendWsTextFrame(clientSock, err.dump()))
                        break;
                }
                else
                {
                    util::Json reply;
                    std::string cmdErr;
                    const bool ok = engine_->applyStagePlayerMessage(msg, &reply, &cmdErr);
                    if (reply.isObject())
                    {
                        if (!sendWsTextFrame(clientSock, reply.dump()))
                            break;
                    }
                    else if (!ok)
                    {
                        util::Json err = util::Json::object();
                        err["type"] = "error";
                        err["message"] = cmdErr;
                        if (!sendWsTextFrame(clientSock, err.dump()))
                            break;
                    }
                }
            }
        }

        const uint64_t curLibraryRev = engine_->sceneLibraryRevision();
        if (curLibraryRev != lastLibraryRev)
        {
            if (!sendWsTextFrame(clientSock, engine_->getSceneLibrarySummaryJson().dump()))
                break;
            lastLibraryRev = curLibraryRev;
        }
    }

    const int remaining = stagePlayerClientCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    engine_->setStagePlayerClientCount(std::max(0, remaining));
}

bool HttpWsServer::sendAll(SOCKET sock, const char* data, size_t len)
{
    size_t sent = 0;
#ifdef MSG_NOSIGNAL
    constexpr int flags = MSG_NOSIGNAL;
#else
    constexpr int flags = 0;
#endif
    while (sent < len)
    {
        const int n = send(sock, data + sent, static_cast<int>(len - sent), flags);
        if (n <= 0)
            return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

void HttpWsServer::sendHttpResponse(
    SOCKET sock,
    int statusCode,
    const std::string& statusText,
    const std::string& contentType,
    const std::string& body,
    const std::string& extraHeaders)
{
    std::ostringstream oss;
    oss << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Cache-Control: no-store\r\n";
    if (!extraHeaders.empty())
    {
        oss << extraHeaders;
        if (extraHeaders.size() < 2 || extraHeaders.substr(extraHeaders.size() - 2) != "\r\n")
            oss << "\r\n";
    }
    oss << "Connection: close\r\n\r\n"
        << body;
    const std::string raw = oss.str();
    sendAll(sock, raw.data(), raw.size());
}

bool HttpWsServer::sendWsTextFrame(SOCKET sock, const std::string& text)
{
    std::vector<uint8_t> frame;
    frame.reserve(text.size() + 10);
    frame.push_back(0x81); // FIN + text

    const size_t len = text.size();
    if (len <= 125)
    {
        frame.push_back(static_cast<uint8_t>(len));
    }
    else if (len <= 65535)
    {
        frame.push_back(126);
        frame.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        frame.push_back(static_cast<uint8_t>(len & 0xFF));
    }
    else
    {
        frame.push_back(127);
        const uint64_t len64 = static_cast<uint64_t>(len);
        for (int shift = 56; shift >= 0; shift -= 8)
            frame.push_back(static_cast<uint8_t>((len64 >> shift) & 0xFF));
    }

    frame.insert(frame.end(), text.begin(), text.end());
    return sendAll(sock, reinterpret_cast<const char*>(frame.data()), frame.size());
}

bool HttpWsServer::readWsFrame(SOCKET sock, uint8_t& outOpcode, std::string& outPayload, int timeoutMs)
{
    uint8_t header[2] {};
    if (!recvExact(sock, header, 2, timeoutMs))
        return false;

    outOpcode = static_cast<uint8_t>(header[0] & 0x0F);
    const bool masked = (header[1] & 0x80) != 0;
    uint64_t payloadLen = static_cast<uint64_t>(header[1] & 0x7F);

    if (payloadLen == 126)
    {
        uint8_t ext[2] {};
        if (!recvExact(sock, ext, 2, timeoutMs))
            return false;
        payloadLen = (static_cast<uint64_t>(ext[0]) << 8) | static_cast<uint64_t>(ext[1]);
    }
    else if (payloadLen == 127)
    {
        uint8_t ext[8] {};
        if (!recvExact(sock, ext, 8, timeoutMs))
            return false;
        payloadLen = 0;
        for (int i = 0; i < 8; ++i)
            payloadLen = (payloadLen << 8) | static_cast<uint64_t>(ext[i]);
    }

    if (payloadLen > 1024ULL * 1024ULL)
        return false;

    uint8_t maskKey[4] {};
    if (masked)
    {
        if (!recvExact(sock, maskKey, 4, timeoutMs))
            return false;
    }

    outPayload.resize(static_cast<size_t>(payloadLen));
    if (payloadLen > 0)
    {
        if (!recvExact(sock, reinterpret_cast<uint8_t*>(outPayload.data()), static_cast<size_t>(payloadLen), timeoutMs))
            return false;
        if (masked)
        {
            for (size_t i = 0; i < outPayload.size(); ++i)
                outPayload[i] = static_cast<char>(static_cast<uint8_t>(outPayload[i]) ^ maskKey[i % 4]);
        }
    }
    return true;
}

std::string HttpWsServer::guessContentType(const std::filesystem::path& p)
{
    const std::string ext = toLowerAscii(p.extension().string());
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".js") return "application/javascript; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".png") return "image/png";
    if (ext == ".ico") return "image/x-icon";
    return "application/octet-stream";
}

} // namespace stagelight::web
