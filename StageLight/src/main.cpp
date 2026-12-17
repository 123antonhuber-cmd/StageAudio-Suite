#include "Util/PlatformWin32.h"
#include "Dmx/DmxEngine.h"
#include "Dmx/Fx5HidDriver.h"
#include "Dmx/PatchModel.h"
#include "Engine/DmxControl3Importer.h"
#include "Engine/SceneEngine.h"
#include "Midi/MidiInputManager.h"
#include "Util/BackupManager.h"
#include "Web/HttpWsServer.h"
#ifdef _WIN32
#include "Win/TrayApp.h"
#include <shellapi.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace
{

std::atomic<bool> gStopRequested { false };

#ifdef _WIN32
BOOL WINAPI consoleCtrlHandler(DWORD ctrlType)
{
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_BREAK_EVENT || ctrlType == CTRL_CLOSE_EVENT)
    {
        gStopRequested.store(true, std::memory_order_release);
        return TRUE;
    }
    return FALSE;
}

std::string wideToUtf8(const std::wstring& wide)
{
    if (wide.empty())
        return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

void attachParentConsoleIfNeeded()
{
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != nullptr && hOut != INVALID_HANDLE_VALUE && GetFileType(hOut) != FILE_TYPE_UNKNOWN)
        return;

    if (AttachConsole(ATTACH_PARENT_PROCESS))
    {
        FILE* fOut = nullptr;
        FILE* fErr = nullptr;
        freopen_s(&fOut, "CONOUT$", "w", stdout);
        freopen_s(&fErr, "CONOUT$", "w", stderr);
        std::ios::sync_with_stdio(true);
    }
}
#else
void posixSignalHandler(int)
{
    gStopRequested.store(true, std::memory_order_release);
}

std::string wideToUtf8(const std::wstring& wide)
{
    std::string out;
    out.reserve(wide.size());
    for (wchar_t ch : wide)
        out.push_back(static_cast<char>(ch & 0x7F));
    return out;
}

void openBrowserDetached(int port)
{
    if (std::getenv("DISPLAY") == nullptr && std::getenv("WAYLAND_DISPLAY") == nullptr)
        return;

    const std::string url = "http://127.0.0.1:" + std::to_string(port);
    const pid_t pid = ::fork();
    if (pid == 0)
    {
        ::setsid();
        const int devNull = ::open("/dev/null", O_RDWR);
        if (devNull >= 0)
        {
            ::dup2(devNull, STDOUT_FILENO);
            ::dup2(devNull, STDERR_FILENO);
            if (devNull > STDERR_FILENO)
                ::close(devNull);
        }
        ::execlp("xdg-open", "xdg-open", url.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
}
#endif

fs::path resolveBaseDir(const char* argv0)
{
    const fs::path cwd = fs::current_path();
    if (fs::exists(cwd / "config" / "app_config.json"))
        return cwd;

    if (argv0 != nullptr)
    {
        std::error_code ec;
        fs::path exeDir = fs::weakly_canonical(fs::path(argv0), ec).parent_path();
        for (int up = 0; up < 3 && !exeDir.empty(); ++up)
        {
            if (fs::exists(exeDir / "config" / "app_config.json"))
                return exeDir;
            exeDir = exeDir.parent_path();
        }
    }
    return cwd;
}

} // namespace

int main(int argc, char* argv[])
{
    bool checkOnly = false;
    bool noOpen = false;
    bool consoleMode = false;
    bool doBackup = false;
    int portOverride = -1;
    fs::path importDmxc3Path;
    fs::path backupTargetPath;
    fs::path restoreSourcePath;

#ifdef _WIN32
    int wArgc = 0;
    LPWSTR* wArgv = CommandLineToArgvW(GetCommandLineW(), &wArgc);
#endif
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--check")
        {
            checkOnly = true;
        }
        else if (arg == "--no-open")
        {
            noOpen = true;
        }
        else if (arg == "--console")
        {
            consoleMode = true;
        }
        else if (arg == "--port" && i + 1 < argc)
        {
            portOverride = std::atoi(argv[++i]);
        }
        else if (arg == "--import-dmxc3" && i + 1 < argc)
        {
#ifdef _WIN32
            if (wArgv != nullptr && i + 1 < wArgc)
                importDmxc3Path = fs::path(wArgv[i + 1]);
            else
                importDmxc3Path = fs::path(argv[i + 1]);
#else
            importDmxc3Path = fs::path(argv[i + 1]);
#endif
            ++i;
        }
        else if (arg == "--backup")
        {
            doBackup = true;
            if (i + 1 < argc)
            {
                const std::string nextArg = argv[i + 1];
                if (nextArg.rfind("--", 0) != 0)
                {
#ifdef _WIN32
                    if (wArgv != nullptr && i + 1 < wArgc)
                        backupTargetPath = fs::path(wArgv[i + 1]);
                    else
                        backupTargetPath = fs::path(argv[i + 1]);
#else
                    backupTargetPath = fs::path(argv[i + 1]);
#endif
                    ++i;
                }
            }
        }
        else if (arg == "--restore" && i + 1 < argc)
        {
#ifdef _WIN32
            if (wArgv != nullptr && i + 1 < wArgc)
                restoreSourcePath = fs::path(wArgv[i + 1]);
            else
                restoreSourcePath = fs::path(argv[i + 1]);
#else
            restoreSourcePath = fs::path(argv[i + 1]);
#endif
            ++i;
        }
    }
#ifdef _WIN32
    if (wArgv != nullptr)
        LocalFree(wArgv);
#endif

    const bool cliUtilityMode = checkOnly || !importDmxc3Path.empty() || doBackup || !restoreSourcePath.empty();
#ifdef _WIN32
    if (cliUtilityMode || consoleMode)
    {
        attachParentConsoleIfNeeded();
        SetConsoleOutputCP(CP_UTF8);
    }
#endif

    const fs::path baseDir = resolveBaseDir(argc > 0 ? argv[0] : nullptr);
    const fs::path appConfigPath = baseDir / "config" / "app_config.json";
    const fs::path patchPath = baseDir / "config" / "patch.json";
    const fs::path scenesPath = baseDir / "config" / "scenes.json";
    const fs::path backupsDir = baseDir / "backups";

    stagelight::dmx::AppConfig config;
    std::string cfgErr;
    if (fs::exists(appConfigPath))
    {
        if (!stagelight::dmx::AppConfig::loadFromFile(appConfigPath, config, &cfgErr))
        {
            std::cerr << "[FEHLER] app_config.json: " << cfgErr << "\n";
#ifdef _WIN32
            if (!cliUtilityMode && !consoleMode)
                MessageBoxA(nullptr, cfgErr.c_str(), "StageLight Fehler", MB_OK | MB_ICONERROR);
#endif
            return 1;
        }
    }
    if (portOverride >= 1 && portOverride <= 65535)
        config.port = portOverride;

#ifdef _WIN32
    HANDLE singleInstanceMutex = nullptr;
    if (!cliUtilityMode)
    {
        singleInstanceMutex = CreateMutexW(nullptr, FALSE, L"Local\\StageLight_SingleInstance_Mutex");
        if (singleInstanceMutex && GetLastError() == ERROR_ALREADY_EXISTS)
        {
            if (!noOpen)
                stagelight::win::TrayApp::openAppWindow(config.port);
            CloseHandle(singleInstanceMutex);
            return 0;
        }
    }
#else
    int singleInstanceLockFd = -1;
    if (!cliUtilityMode)
    {
        singleInstanceLockFd = ::open("/tmp/stagelight.lock", O_CREAT | O_RDWR, 0666);
        if (singleInstanceLockFd >= 0 && ::flock(singleInstanceLockFd, LOCK_EX | LOCK_NB) != 0)
        {
            std::cout << "StageLight laeuft bereits (Port " << config.port << ").\n";
            if (!noOpen)
                openBrowserDetached(config.port);
            ::close(singleInstanceLockFd);
            return 0;
        }
    }
#endif

    if (!restoreSourcePath.empty())
    {
        stagelight::util::BackupPaths bPaths { scenesPath, patchPath, appConfigPath, backupsDir };
        stagelight::util::Json rawDoc;
        std::string rErr;
        if (!stagelight::util::BackupManager::readJsonFile(restoreSourcePath, rawDoc, &rErr))
        {
            std::cerr << "[FEHLER] Backup-Datei lesen: " << rErr << "\n";
            return 1;
        }
        stagelight::util::BackupRestoreOptions rOpts;
        stagelight::util::BackupRestoreResult rRes;
        if (!stagelight::util::BackupManager::restoreBackupToDisk(bPaths, rawDoc, rOpts, &rRes, &rErr))
        {
            std::cerr << "[FEHLER] Wiederherstellung: " << rErr << "\n";
            return 1;
        }
        std::cout << "Backup erfolgreich wiederhergestellt aus: " << restoreSourcePath.string() << "\n";
        if (!rRes.safetyBackupFilename.empty())
            std::cout << "  Sicherheitskopie: " << (backupsDir / rRes.safetyBackupFilename).string() << "\n";
        if (rRes.restoredScenes)
            std::cout << "  Szenen: " << rRes.sceneCount << " (" << rRes.folderCount << " Ordner)\n";
        if (rRes.restoredPatch)
            std::cout << "  Patch: " << rRes.fixtureCount << " Fixtures\n";
        if (rRes.restoredAppConfig)
            std::cout << "  App-Konfiguration wiederhergestellt\n";
        return 0;
    }

    stagelight::dmx::PatchModel patch;
    std::string patchErr;
    if (!patch.loadFromFile(patchPath, &patchErr))
    {
        std::cerr << "[FEHLER] patch.json: " << patchErr << "\n";
#ifdef _WIN32
        if (!cliUtilityMode && !consoleMode)
            MessageBoxA(nullptr, patchErr.c_str(), "StageLight Fehler", MB_OK | MB_ICONERROR);
        if (singleInstanceMutex)
            CloseHandle(singleInstanceMutex);
#else
        if (singleInstanceLockFd >= 0)
            ::close(singleInstanceLockFd);
#endif
        return 1;
    }

    stagelight::engine::SceneEngine sceneCheck;
    std::string scenesErr;
    if (!sceneCheck.loadFromFile(scenesPath, &scenesErr))
    {
        std::cerr << "[FEHLER] scenes.json: " << scenesErr << "\n";
#ifdef _WIN32
        if (!cliUtilityMode && !consoleMode)
            MessageBoxA(nullptr, scenesErr.c_str(), "StageLight Fehler", MB_OK | MB_ICONERROR);
        if (singleInstanceMutex)
            CloseHandle(singleInstanceMutex);
#else
        if (singleInstanceLockFd >= 0)
            ::close(singleInstanceLockFd);
#endif
        return 1;
    }

    if (doBackup)
    {
        stagelight::util::BackupPaths bPaths { scenesPath, patchPath, appConfigPath, backupsDir };
        stagelight::util::BackupCreateOptions bOpts;
        bOpts.scope = "full";
        bOpts.kind = "manual";
        bOpts.label = "CLI-Backup";

        stagelight::util::Json backupDoc;
        std::string bErr;
        if (!stagelight::util::BackupManager::buildBackupJsonFromFiles(bPaths, bOpts, backupDoc, &bErr))
        {
            std::cerr << "[FEHLER] Backup erstellen: " << bErr << "\n";
            return 1;
        }
        if (backupTargetPath.empty())
        {
            stagelight::util::BackupInfo info;
            if (!stagelight::util::BackupManager::saveBackupToDirectory(backupsDir, backupDoc, "stagelight_backup", &info, &bErr))
            {
                std::cerr << "[FEHLER] Backup speichern: " << bErr << "\n";
                return 1;
            }
            std::cout << "Backup erstellt: " << (backupsDir / info.filename).string()
                      << " (" << info.sceneCount << " Szenen, " << info.folderCount << " Ordner, "
                      << info.fixtureCount << " Fixtures)\n";
        }
        else
        {
            if (!stagelight::util::BackupManager::writeJsonFileAtomic(backupTargetPath, backupDoc, &bErr))
            {
                std::cerr << "[FEHLER] Backup speichern: " << bErr << "\n";
                return 1;
            }
            const auto& sum = backupDoc.at("summary");
            std::cout << "Backup exportiert: " << backupTargetPath.string()
                      << " (" << sum.getInt("sceneCount") << " Szenen, "
                      << sum.getInt("folderCount") << " Ordner, "
                      << sum.getInt("fixtureCount") << " Fixtures)\n";
        }
        return 0;
    }

    if (!importDmxc3Path.empty())
    {
        std::vector<stagelight::engine::SceneDef> imported;
        std::string impErr;
        if (!stagelight::engine::DmxControl3Importer::importFromFile(importDmxc3Path, imported, &impErr))
        {
            std::cerr << "[FEHLER] DMXControl-3-Import: " << impErr << "\n";
            return 1;
        }
        const int merged = sceneCheck.mergeImportedScenes(imported);
        if (!sceneCheck.saveToFile(scenesPath, &impErr))
        {
            std::cerr << "[FEHLER] Speichern von scenes.json: " << impErr << "\n";
            return 1;
        }
        std::cout << "DMXControl-3-Import erfolgreich: " << merged << " Szenen in " << scenesPath.string() << " gespeichert.\n";
        for (const auto& s : imported)
        {
            std::cout << "  [" << s.category << "] " << s.name << " -> " << s.backlight.pattern
                      << " (" << s.backlight.tempoDivider << ", " << s.backlight.palette.size() << " Farben)\n";
        }
        std::cout << "Gesamtanzahl in scenes.json: " << sceneCheck.scenes().size() << "\n";
        return 0;
    }

#ifdef _WIN32
    WSADATA wsaData {};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        std::cerr << "[FEHLER] Winsock2 Initialisierung fehlgeschlagen.\n";
        return 1;
    }

    std::cout << "StageLight v" << STAGELIGHT_VERSION << " (C++20 Win32 DMX Controller)\n";
#else
    std::signal(SIGPIPE, SIG_IGN);
    std::cout << "StageLight v" << STAGELIGHT_VERSION << " (C++20 Linux DMX Controller)\n";
#endif
    std::cout << "Basisverzeichnis: " << baseDir.string() << "\n";
    std::cout << "Port: " << config.port << " | Render-Loop: " << config.targetFps << " FPS | Gamma: " << config.gamma << "\n";
    std::cout << "Patch: " << patch.fixtures().size() << " Fixtures geladen ("
              << (patch.isConfirmed() ? "bestaetigt" : "provisorisch")
              << ", Ueberlappungen: " << patch.overlaps().size() << ")\n";
    std::cout << "Szenen: " << sceneCheck.scenes().size() << " Szenen aus config/scenes.json geladen (Hot-Reload aktiv).\n";
    const auto midiDevs = stagelight::midi::MidiInputManager::listInputDevices();
    std::cout << "MIDI-In Ports: " << midiDevs.size() << " erkannt";
    if (!midiDevs.empty())
        std::cout << " (" << midiDevs.front() << (midiDevs.size() > 1 ? ", ..." : "") << ")";
    std::cout << "\n";
    for (const auto& ov : patch.overlaps())
        std::cout << "  [WARNUNG] " << ov << "\n";

    const auto fx5Devices = stagelight::dmx::Fx5HidDriver::scanDevices(config.fx5VendorId, config.fx5ProductId);
    std::cout << "FX5 USB-HID Scan (VID 0x" << std::hex << std::uppercase << std::setw(4) << std::setfill('0')
              << config.fx5VendorId << ", PID 0x" << std::setw(4) << config.fx5ProductId
              << std::dec << "): ";
    if (fx5Devices.empty())
    {
        std::cout << "0 Geraete gefunden (Sim-Modus aktiv, Auto-Reconnect alle "
                  << config.reconnectIntervalMs << " ms).\n";
    }
    else
    {
        std::cout << fx5Devices.size() << " Geraet(e) gefunden:\n";
        for (size_t i = 0; i < fx5Devices.size(); ++i)
        {
            std::cout << "  #" << (i + 1) << " Ver=" << fx5Devices[i].versionNumber
                      << " Path=" << wideToUtf8(fx5Devices[i].path) << "\n";
        }
    }

    if (checkOnly)
    {
        std::cout << "Diagnose (--check) abgeschlossen.\n";
#ifdef _WIN32
        WSACleanup();
#endif
        return patch.hasOverlaps() ? 1 : 0;
    }

    stagelight::dmx::DmxEngine engine;
    engine.initialize(config, std::move(patch), patchPath, scenesPath, appConfigPath, backupsDir);
    std::string autoBackupFile;
    std::string autoBackupErr;
    if (engine.createAutoBackupIfChanged(&autoBackupFile, &autoBackupErr))
    {
        if (!autoBackupFile.empty())
            std::cout << "Auto-Backup erstellt: " << (backupsDir / autoBackupFile).string() << "\n";
    }
    else if (!autoBackupErr.empty())
    {
        std::cerr << "[WARNUNG] Auto-Backup: " << autoBackupErr << "\n";
    }
    engine.start();
#ifdef _WIN32
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
#endif

    const fs::path webRoot = fs::path(config.webRoot).is_absolute()
        ? fs::path(config.webRoot)
        : (baseDir / config.webRoot);

    stagelight::web::HttpWsServer server;
    if (!server.start(engine, config.bindAddress, config.port, webRoot))
    {
        std::cerr << "[FEHLER] HTTP/WebSocket-Server konnte auf Port " << config.port << " nicht gestartet werden.\n";
#ifdef _WIN32
        if (!consoleMode)
        {
            const std::string msg = "Port " + std::to_string(config.port) + " ist bereits belegt oder blockiert.";
            MessageBoxA(nullptr, msg.c_str(), "StageLight Fehler", MB_OK | MB_ICONERROR);
        }
        engine.stop();
        SetThreadExecutionState(ES_CONTINUOUS);
        WSACleanup();
        if (singleInstanceMutex)
            CloseHandle(singleInstanceMutex);
#else
        engine.stop();
        if (singleInstanceLockFd >= 0)
            ::close(singleInstanceLockFd);
#endif
        return 1;
    }

#ifdef _WIN32
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
#else
    std::signal(SIGINT, posixSignalHandler);
    std::signal(SIGTERM, posixSignalHandler);
#endif

    const auto ips = stagelight::web::HttpWsServer::listLocalIpv4Addresses();

#ifdef _WIN32
    const std::string primaryLanUrl = ips.empty()
        ? ("http://127.0.0.1:" + std::to_string(config.port))
        : ("http://" + ips.front() + ":" + std::to_string(config.port));

    if (consoleMode)
    {
        std::cout << "\nWeb-UI erreichbar unter:\n";
        std::cout << "  Lokal: http://127.0.0.1:" << config.port << "\n";
        for (const auto& ip : ips)
            std::cout << "  WLAN : http://" << ip << ":" << config.port << "\n";
        std::cout << "\nDruecke Strg+C zum Beenden.\n" << std::flush;

        while (!gStopRequested.load(std::memory_order_acquire))
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    else
    {
        stagelight::win::TrayApp trayApp;
        if (!trayApp.start(engine, config.port, primaryLanUrl))
        {
            std::cerr << "[FEHLER] System-Tray konnte nicht initialisiert werden.\n";
            server.stop();
            engine.stop();
            SetThreadExecutionState(ES_CONTINUOUS);
            WSACleanup();
            if (singleInstanceMutex)
                CloseHandle(singleInstanceMutex);
            return 1;
        }
        if (!noOpen)
            stagelight::win::TrayApp::openAppWindow(config.port);

        trayApp.runMessageLoop(gStopRequested);
        trayApp.stop();
    }

    std::cout << "\nBeende StageLight (sende Blackout an DMX)...\n";
    server.stop();
    engine.stop();
    SetThreadExecutionState(ES_CONTINUOUS);
    WSACleanup();
    if (singleInstanceMutex)
        CloseHandle(singleInstanceMutex);
#else
    std::cout << "\nWeb-UI erreichbar unter:\n";
    std::cout << "  Lokal: http://127.0.0.1:" << config.port << "\n";
    for (const auto& ip : ips)
        std::cout << "  WLAN : http://" << ip << ":" << config.port << "\n";
    std::cout << "\nDruecke Strg+C zum Beenden.\n" << std::flush;

    if (!noOpen && !consoleMode)
        openBrowserDetached(config.port);

    while (!gStopRequested.load(std::memory_order_acquire))
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

    std::cout << "\nBeende StageLight (sende Blackout an DMX)...\n";
    server.stop();
    engine.stop();
    if (singleInstanceLockFd >= 0)
        ::close(singleInstanceLockFd);
#endif
    return 0;
}
