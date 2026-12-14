#pragma once

#include "Dmx/DmxEngine.h"

#include <atomic>
#include <string>

namespace stagelight::win
{

class TrayApp
{
public:
    TrayApp() = default;
    ~TrayApp();

    TrayApp(const TrayApp&) = delete;
    TrayApp& operator=(const TrayApp&) = delete;

    bool start(dmx::DmxEngine& engine, int port, const std::string& primaryLanUrl);
    void stop();
    int runMessageLoop(const std::atomic<bool>& externalStopFlag);

    static void openAppWindow(int port);
    static void openCompactWindow(int port);
    static void openDefaultBrowser(int port);
    static bool isAutostartEnabled();
    static bool setAutostartEnabled(bool enabled);

private:
    struct Impl;
    Impl* impl_ { nullptr };
};

} // namespace stagelight::win
