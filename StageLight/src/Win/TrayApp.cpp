#include "Util/PlatformWin32.h"
#include "Win/TrayApp.h"

#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace stagelight::win
{

namespace
{

constexpr UINT kTrayIconId = 1;
constexpr UINT kWmTrayIcon = WM_APP + 42;
constexpr UINT_PTR kTooltipTimerId = 1001;
constexpr UINT kTooltipTimerIntervalMs = 2000;

enum MenuCmdId : UINT
{
    kCmdOpenApp = 2001,
    kCmdOpenCompact = 2002,
    kCmdOpenBrowser = 2003,
    kCmdCopyLanUrl = 2004,
    kCmdStatusFx5 = 2005,
    kCmdStatusPlayer = 2006,
    kCmdToggleAutostart = 2007,
    kCmdReloadScenes = 2008,
    kCmdToggleBlackout = 2009,
    kCmdExit = 2010,
    kCmdCreateBackup = 2011,
    kCmdOpenBackupsDir = 2012,
    kCmdOpenManual = 2013
};

std::wstring utf8ToWide(const std::string& utf8)
{
    if (utf8.empty())
        return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0)
        return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

std::wstring getCurrentExePath()
{
    std::wstring buf(1024, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0)
        return {};
    buf.resize(len);
    return buf;
}

std::wstring findAppBrowserExecutable()
{
    wchar_t pf86[MAX_PATH] {};
    wchar_t pf64[MAX_PATH] {};
    wchar_t localApp[MAX_PATH] {};
    GetEnvironmentVariableW(L"ProgramFiles(x86)", pf86, MAX_PATH);
    GetEnvironmentVariableW(L"ProgramFiles", pf64, MAX_PATH);
    GetEnvironmentVariableW(L"LocalAppData", localApp, MAX_PATH);

    const std::vector<std::wstring> candidates = {
        std::wstring(pf86) + L"\\Microsoft\\Edge\\Application\\msedge.exe",
        std::wstring(pf64) + L"\\Microsoft\\Edge\\Application\\msedge.exe",
        std::wstring(pf64) + L"\\Google\\Chrome\\Application\\chrome.exe",
        std::wstring(pf86) + L"\\Google\\Chrome\\Application\\chrome.exe",
        std::wstring(localApp) + L"\\Google\\Chrome\\Application\\chrome.exe"
    };

    for (const auto& c : candidates)
    {
        if (c.size() > 12 && std::filesystem::exists(c))
            return c;
    }
    return {};
}

HICON createStageLightTrayIcon()
{
    if (HICON resIcon = static_cast<HICON>(LoadImageW(
            GetModuleHandleW(nullptr),
            MAKEINTRESOURCEW(101),
            IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON),
            GetSystemMetrics(SM_CYSMICON),
            LR_DEFAULTCOLOR)))
    {
        return resIcon;
    }

    constexpr int w = 32;
    constexpr int h = 32;

    BITMAPV5HEADER bi {};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = w;
    bi.bV5Height = -h; // top-down
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000U;
    bi.bV5GreenMask = 0x0000FF00U;
    bi.bV5BlueMask = 0x000000FFU;
    bi.bV5AlphaMask = 0xFF000000U;

    void* bits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP colorBmp = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, hdc);
    if (!colorBmp || !bits)
    {
        if (colorBmp)
            DeleteObject(colorBmp);
        return nullptr;
    }

    auto* pixels = static_cast<uint32_t*>(bits);
    const double cx = 15.5;
    const double cy = 15.5;
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const double dx = static_cast<double>(x) - cx;
            const double dy = static_cast<double>(y) - cy;
            const double dist = std::sqrt(dx * dx + dy * dy);
            uint32_t argb = 0x00000000U;

            if (dist <= 15.0)
            {
                // Dark slate circle badge with cyan rim + warm amber/gold stage core
                uint8_t a = 255;
                if (dist > 14.0)
                    a = static_cast<uint8_t>(std::clamp((15.0 - dist) * 255.0, 0.0, 255.0));

                uint8_t r = 18;
                uint8_t g = 24;
                uint8_t b = 38;

                if (dist >= 12.2 && dist <= 14.4)
                {
                    // Cyan ring
                    r = 34;
                    g = 211;
                    b = 238;
                }
                else if (dist <= 6.2)
                {
                    // Warm spotlight core
                    const double k = 1.0 - (dist / 6.2);
                    r = static_cast<uint8_t>(245 + 10 * k);
                    g = static_cast<uint8_t>(158 + 75 * k);
                    b = static_cast<uint8_t>(30 + 90 * k);
                }
                else if (y > 16 && std::abs(dx) <= (y - 12) * 0.62 && dist < 11.8)
                {
                    // Spotlight beam cone downwards
                    r = 56;
                    g = 189;
                    b = 248;
                }

                argb = (static_cast<uint32_t>(a) << 24)
                     | (static_cast<uint32_t>(r) << 16)
                     | (static_cast<uint32_t>(g) << 8)
                     | static_cast<uint32_t>(b);
            }
            pixels[static_cast<size_t>(y) * w + static_cast<size_t>(x)] = argb;
        }
    }

    HBITMAP maskBmp = CreateBitmap(w, h, 1, 1, nullptr);
    ICONINFO ii {};
    ii.fIcon = TRUE;
    ii.hbmMask = maskBmp;
    ii.hbmColor = colorBmp;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(maskBmp);
    DeleteObject(colorBmp);
    return icon;
}

bool copyTextToClipboard(HWND hwnd, const std::string& utf8Text)
{
    const std::wstring wide = utf8ToWide(utf8Text);
    if (wide.empty())
        return false;
    if (!OpenClipboard(hwnd))
        return false;

    EmptyClipboard();
    const size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hMem)
    {
        void* dst = GlobalLock(hMem);
        if (dst)
        {
            std::memcpy(dst, wide.c_str(), bytes);
            GlobalUnlock(hMem);
            SetClipboardData(CF_UNICODETEXT, hMem);
        }
        else
        {
            GlobalFree(hMem);
        }
    }
    CloseClipboard();
    return true;
}

constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"StageLight";

} // namespace

struct TrayApp::Impl
{
    dmx::DmxEngine* engine { nullptr };
    int port { 8090 };
    std::string primaryLanUrl;
    HWND hwnd { nullptr };
    HICON icon { nullptr };
    UINT taskbarCreatedMsg { 0 };
    bool trayAdded { false };

    void addOrUpdateTrayIcon(bool isAdd)
    {
        if (!hwnd)
            return;
        NOTIFYICONDATAW nid {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd;
        nid.uID = kTrayIconId;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = kWmTrayIcon;
        nid.hIcon = icon ? icon : LoadIconW(nullptr, MAKEINTRESOURCEW(32512));

        std::string tip = "StageLight v" + std::string(STAGELIGHT_VERSION);
        if (engine)
        {
            const auto snap = engine->getSnapshotJson();
            const bool fx5 = snap.at("fx5").getBool("connected", false);
            const bool sp = snap.at("sync").getBool("connected", false);
            const bool blk = snap.at("triggers").getBool("hardBlackout", false);
            tip += fx5 ? " | FX5: OK" : " | FX5: Sim";
            tip += sp ? " | Player: OK" : " | Player: --";
            if (blk)
                tip += " | BLACKOUT";
        }
        tip += " | :" + std::to_string(port);

        const std::wstring wTip = utf8ToWide(tip);
        const size_t copyLen = std::min<size_t>(wTip.size(), std::size(nid.szTip) - 1);
        wTip.copy(nid.szTip, copyLen);
        nid.szTip[copyLen] = L'\0';

        if (isAdd)
            trayAdded = (Shell_NotifyIconW(NIM_ADD, &nid) == TRUE);
        else if (trayAdded)
            Shell_NotifyIconW(NIM_MODIFY, &nid);
        else
            trayAdded = (Shell_NotifyIconW(NIM_ADD, &nid) == TRUE);
    }

    void showBalloon(const std::wstring& title, const std::wstring& body, DWORD infoFlags)
    {
        if (!hwnd)
            return;
        if (!trayAdded)
            addOrUpdateTrayIcon(true);

        NOTIFYICONDATAW nid {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd;
        nid.uID = kTrayIconId;
        nid.uFlags = NIF_INFO;
        nid.dwInfoFlags = infoFlags;

        const size_t titleLen = std::min<size_t>(title.size(), std::size(nid.szInfoTitle) - 1);
        title.copy(nid.szInfoTitle, titleLen);
        nid.szInfoTitle[titleLen] = L'\0';

        const size_t bodyLen = std::min<size_t>(body.size(), std::size(nid.szInfo) - 1);
        body.copy(nid.szInfo, bodyLen);
        nid.szInfo[bodyLen] = L'\0';

        Shell_NotifyIconW(NIM_MODIFY, &nid);
    }

    void removeTrayIcon()
    {
        if (hwnd && trayAdded)
        {
            NOTIFYICONDATAW nid {};
            nid.cbSize = sizeof(nid);
            nid.hWnd = hwnd;
            nid.uID = kTrayIconId;
            Shell_NotifyIconW(NIM_DELETE, &nid);
            trayAdded = false;
        }
    }

    void showContextMenu()
    {
        if (!hwnd)
            return;

        bool fx5Connected = false;
        bool playerConnected = false;
        bool hardBlackout = false;
        if (engine)
        {
            const auto snap = engine->getSnapshotJson();
            fx5Connected = snap.at("fx5").getBool("connected", false);
            playerConnected = snap.at("sync").getBool("connected", false);
            hardBlackout = snap.at("triggers").getBool("hardBlackout", false);
        }

        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;

        AppendMenuW(menu, MF_STRING, kCmdOpenApp, L"StageLight öffnen (App-Fenster)");
        SetMenuDefaultItem(menu, kCmdOpenApp, FALSE);
        AppendMenuW(menu, MF_STRING, kCmdOpenCompact, L"Kleine Live-Ansicht (Extra-Fenster)");
        AppendMenuW(menu, MF_STRING, kCmdOpenBrowser, L"Im Standard-Browser öffnen");
        AppendMenuW(menu, MF_STRING, kCmdOpenManual, L"Handbuch öffnen");
        if (!primaryLanUrl.empty())
        {
            const std::wstring copyLbl = L"WLAN-URL kopieren (" + utf8ToWide(primaryLanUrl) + L")";
            AppendMenuW(menu, MF_STRING, kCmdCopyLanUrl, copyLbl.c_str());
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        AppendMenuW(menu, MF_STRING | MF_GRAYED, kCmdStatusFx5,
                    fx5Connected ? L"FX5 DMX-Interface: Verbunden" : L"FX5 DMX-Interface: Sim-Modus");
        AppendMenuW(menu, MF_STRING | MF_GRAYED, kCmdStatusPlayer,
                    playerConnected ? L"StagePlayer Bridge: Verbunden" : L"StagePlayer Bridge: Getrennt");

        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING | (TrayApp::isAutostartEnabled() ? MF_CHECKED : MF_UNCHECKED),
                    kCmdToggleAutostart, L"Autostart mit Windows");
        AppendMenuW(menu, MF_STRING, kCmdReloadScenes, L"Szenen neu laden");
        AppendMenuW(menu, MF_STRING, kCmdCreateBackup, L"Backup jetzt erstellen");
        AppendMenuW(menu, MF_STRING, kCmdOpenBackupsDir, L"Backup-Ordner öffnen");
        AppendMenuW(menu, MF_STRING | (hardBlackout ? MF_CHECKED : MF_UNCHECKED),
                    kCmdToggleBlackout, L"Blackout (Not-Aus)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, kCmdExit, L"Beenden");

        POINT pt {};
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd);
        TrackPopupMenu(menu, TPM_RIGHTALIGN | TPM_BOTTOMALIGN | TPM_LEFTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
    }

    void handleCommand(UINT cmdId)
    {
        switch (cmdId)
        {
            case kCmdOpenApp:
                TrayApp::openAppWindow(port);
                break;
            case kCmdOpenCompact:
                TrayApp::openCompactWindow(port);
                break;
            case kCmdOpenBrowser:
                TrayApp::openDefaultBrowser(port);
                break;
            case kCmdOpenManual:
            {
                const std::wstring url = L"http://127.0.0.1:" + std::to_wstring(port) + L"/docs/StageLight_Handbuch.html";
                ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                break;
            }
            case kCmdCopyLanUrl:
                copyTextToClipboard(hwnd, primaryLanUrl);
                break;
            case kCmdToggleAutostart:
                TrayApp::setAutostartEnabled(!TrayApp::isAutostartEnabled());
                break;
            case kCmdReloadScenes:
                if (engine)
                {
                    util::Json cmd = util::Json::object();
                    cmd["action"] = "reload";
                    engine->applySceneCommand(cmd);
                }
                break;
            case kCmdCreateBackup:
                if (engine)
                {
                    util::BackupInfo info;
                    std::string err;
                    if (engine->createLocalBackup("full", "Tray-Backup", &info, &err))
                    {
                        const std::wstring msg = L"Gesichert: " + utf8ToWide(info.filename)
                            + L" (" + std::to_wstring(info.sceneCount) + L" Szenen)";
                        showBalloon(L"StageLight Backup erstellt", msg, NIIF_INFO);
                    }
                    else
                    {
                        showBalloon(L"StageLight Backup fehlgeschlagen", utf8ToWide(err), NIIF_ERROR);
                    }
                }
                break;
            case kCmdOpenBackupsDir:
                if (engine)
                {
                    const auto dir = engine->backupsDir();
                    if (!dir.empty())
                    {
                        std::error_code ec;
                        std::filesystem::create_directories(dir, ec);
                        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
                break;
            case kCmdToggleBlackout:
                if (engine)
                {
                    const bool cur = engine->getSnapshotJson().at("triggers").getBool("hardBlackout", false);
                    util::Json cmd = util::Json::object();
                    cmd["hardBlackout"] = !cur;
                    engine->applyTriggerCommand(cmd);
                    addOrUpdateTrayIcon(false);
                }
                break;
            case kCmdExit:
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
                break;
            default:
                break;
        }
    }

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE)
        {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            self = static_cast<Impl*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        if (self && self->taskbarCreatedMsg != 0 && msg == self->taskbarCreatedMsg)
        {
            self->addOrUpdateTrayIcon(true);
            return 0;
        }

        switch (msg)
        {
            case kWmTrayIcon:
                if (self)
                {
                    if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK)
                        TrayApp::openAppWindow(self->port);
                    else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU)
                        self->showContextMenu();
                }
                return 0;
            case WM_COMMAND:
                if (self)
                    self->handleCommand(LOWORD(wParam));
                return 0;
            case WM_TIMER:
                if (self && wParam == kTooltipTimerId)
                    self->addOrUpdateTrayIcon(false);
                return 0;
            case WM_QUERYENDSESSION:
                return TRUE;
            case WM_ENDSESSION:
                if (wParam)
                    PostQuitMessage(0);
                return 0;
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                if (self)
                {
                    KillTimer(hwnd, kTooltipTimerId);
                    self->removeTrayIcon();
                }
                PostQuitMessage(0);
                return 0;
            default:
                return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
    }
};

TrayApp::~TrayApp()
{
    stop();
}

bool TrayApp::start(dmx::DmxEngine& engine, int port, const std::string& primaryLanUrl)
{
    stop();

    impl_ = new Impl();
    impl_->engine = &engine;
    impl_->port = port;
    impl_->primaryLanUrl = primaryLanUrl;
    impl_->taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");
    impl_->icon = createStageLightTrayIcon();

    const HINSTANCE hInst = GetModuleHandleW(nullptr);
    constexpr wchar_t kClassName[] = L"StageLightTrayWindowClass";

    WNDCLASSEXW wc {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &Impl::wndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    impl_->hwnd = CreateWindowExW(
        0,
        kClassName,
        L"StageLight Tray",
        WS_OVERLAPPEDWINDOW,
        0, 0, 0, 0,
        nullptr,
        nullptr,
        hInst,
        impl_);
    if (!impl_->hwnd)
    {
        stop();
        return false;
    }

    impl_->addOrUpdateTrayIcon(true);
    SetTimer(impl_->hwnd, kTooltipTimerId, kTooltipTimerIntervalMs, nullptr);
    return true;
}

void TrayApp::stop()
{
    if (!impl_)
        return;
    if (impl_->hwnd)
    {
        KillTimer(impl_->hwnd, kTooltipTimerId);
        impl_->removeTrayIcon();
        DestroyWindow(impl_->hwnd);
        impl_->hwnd = nullptr;
    }
    if (impl_->icon)
    {
        DestroyIcon(impl_->icon);
        impl_->icon = nullptr;
    }
    delete impl_;
    impl_ = nullptr;
}

int TrayApp::runMessageLoop(const std::atomic<bool>& externalStopFlag)
{
    if (!impl_ || !impl_->hwnd)
        return 1;

    MSG msg {};
    for (;;)
    {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                return static_cast<int>(msg.wParam);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (externalStopFlag.load(std::memory_order_acquire))
        {
            PostMessageW(impl_->hwnd, WM_CLOSE, 0, 0);
        }

        MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
    }
}

void launchUrlAsAppWindow(const std::wstring& url, const std::wstring& extraArgs)
{
    const std::wstring browserExe = findAppBrowserExecutable();
    if (!browserExe.empty())
    {
        std::wstring args = L"--app=" + url;
        if (!extraArgs.empty())
            args += L" " + extraArgs;
        HINSTANCE res = ShellExecuteW(nullptr, L"open", browserExe.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(res) > 32)
            return;
    }
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void TrayApp::openAppWindow(int port)
{
    launchUrlAsAppWindow(L"http://127.0.0.1:" + std::to_wstring(port), {});
}

void TrayApp::openCompactWindow(int port)
{
    launchUrlAsAppWindow(L"http://127.0.0.1:" + std::to_wstring(port) + L"/?view=compact",
                         L"--window-size=1200,380");
}

void TrayApp::openDefaultBrowser(int port)
{
    const std::wstring url = L"http://127.0.0.1:" + std::to_wstring(port);
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool TrayApp::isAutostartEnabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;

    DWORD type = 0;
    DWORD size = 0;
    const LONG rc = RegQueryValueExW(key, kRunValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(key);
    return (rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(wchar_t));
}

bool TrayApp::setAutostartEnabled(bool enabled)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return false;

    bool ok = false;
    if (enabled)
    {
        const std::wstring exe = getCurrentExePath();
        if (!exe.empty())
        {
            const std::wstring cmd = L"\"" + exe + L"\" --no-open";
            const DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
            ok = (RegSetValueExW(key, kRunValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()), bytes) == ERROR_SUCCESS);
        }
    }
    else
    {
        const LONG rc = RegDeleteValueW(key, kRunValueName);
        ok = (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(key);
    return ok;
}

} // namespace stagelight::win
