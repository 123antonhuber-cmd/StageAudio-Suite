#include "RuntimeHardening.h"
#include <atomic>
#include <cstdio>
#include <cwchar>

#if JUCE_WINDOWS
 #include <windows.h>
 #include <dbghelp.h>
#elif JUCE_LINUX
 #include <fstream>
 #include <pthread.h>
 #include <sched.h>
 #include <string>
#endif

namespace stage
{

namespace
{

std::atomic<bool> gSleepPreventionActive { false };
std::atomic<bool> gHighPriorityActive { false };
std::atomic<bool> gAudioProAudioRegistered { false };

#if JUCE_WINDOWS

constexpr const wchar_t* kSessionMarkerFileName = L"session_running.marker";
constexpr const char* kCrashSummaryFileName = "last_crash.txt";
constexpr const char* kCrashSeenFileName = "last_crash_seen.txt";

wchar_t gCrashDirectoryBuffer[512] {};
std::atomic<bool> gCrashDirReady { false };
std::atomic<bool> gCrashHandlerInstalled { false };
std::atomic<LONG> gHandlingCrash { 0 };

using AvSetMmThreadCharacteristicsWFn = HANDLE(WINAPI*)(LPCWSTR, LPDWORD);
using AvSetMmThreadPriorityFn = BOOL(WINAPI*)(HANDLE, int);
using AvRevertMmThreadCharacteristicsFn = BOOL(WINAPI*)(HANDLE);
using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE,
                                           DWORD,
                                           HANDLE,
                                           MINIDUMP_TYPE,
                                           PMINIDUMP_EXCEPTION_INFORMATION,
                                           PMINIDUMP_USER_STREAM_INFORMATION,
                                           PMINIDUMP_CALLBACK_INFORMATION);

struct AvrtThreadGuard
{
    HMODULE module { nullptr };
    HANDLE mmcssHandle { nullptr };
    AvRevertMmThreadCharacteristicsFn revertFn { nullptr };

    ~AvrtThreadGuard()
    {
        if (mmcssHandle != nullptr && revertFn != nullptr)
            revertFn(mmcssHandle);
        if (module != nullptr)
            FreeLibrary(module);
        mmcssHandle = nullptr;
        revertFn = nullptr;
        module = nullptr;
        gAudioProAudioRegistered.store(false, std::memory_order_release);
    }

    bool ensureRegistered() noexcept
    {
        if (mmcssHandle != nullptr)
            return true;

        if (module == nullptr)
            module = LoadLibraryW(L"avrt.dll");
        if (module == nullptr)
            return false;

        auto setCharFn = reinterpret_cast<AvSetMmThreadCharacteristicsWFn>(
            GetProcAddress(module, "AvSetMmThreadCharacteristicsW"));
        auto setPrioFn = reinterpret_cast<AvSetMmThreadPriorityFn>(
            GetProcAddress(module, "AvSetMmThreadPriority"));
        revertFn = reinterpret_cast<AvRevertMmThreadCharacteristicsFn>(
            GetProcAddress(module, "AvRevertMmThreadCharacteristics"));

        if (setCharFn == nullptr || revertFn == nullptr)
            return false;

        DWORD taskIndex = 0;
        mmcssHandle = setCharFn(L"Pro Audio", &taskIndex);
        if (mmcssHandle == nullptr)
            return false;

        if (setPrioFn != nullptr)
        {
            constexpr int kAvrtPriorityCritical = 2;
            setPrioFn(mmcssHandle, kAvrtPriorityCritical);
        }

        gAudioProAudioRegistered.store(true, std::memory_order_release);
        return true;
    }
};

thread_local AvrtThreadGuard tAvrtGuard;

LONG WINAPI unhandledExceptionFilter(EXCEPTION_POINTERS* exceptionInfo)
{
    if (gHandlingCrash.exchange(1, std::memory_order_acq_rel) != 0)
        return EXCEPTION_CONTINUE_SEARCH;

    if (gCrashDirReady.load(std::memory_order_acquire) && gCrashDirectoryBuffer[0] != L'\0')
    {
        SYSTEMTIME st {};
        GetLocalTime(&st);

        wchar_t dumpPath[640] {};
        std::swprintf(dumpPath,
                      sizeof(dumpPath) / sizeof(dumpPath[0]),
                      L"%ls\\StagePlayerPro_Crash_%04u%02u%02u_%02u%02u%02u.dmp",
                      gCrashDirectoryBuffer,
                      static_cast<unsigned>(st.wYear),
                      static_cast<unsigned>(st.wMonth),
                      static_cast<unsigned>(st.wDay),
                      static_cast<unsigned>(st.wHour),
                      static_cast<unsigned>(st.wMinute),
                      static_cast<unsigned>(st.wSecond));

        bool dumpWritten = false;
        HMODULE dbgHelpMod = LoadLibraryW(L"dbghelp.dll");
        if (dbgHelpMod != nullptr)
        {
            auto writeDumpFn = reinterpret_cast<MiniDumpWriteDumpFn>(
                GetProcAddress(dbgHelpMod, "MiniDumpWriteDump"));
            if (writeDumpFn != nullptr)
            {
                HANDLE hDumpFile = CreateFileW(dumpPath,
                                               GENERIC_WRITE,
                                               FILE_SHARE_READ,
                                               nullptr,
                                               CREATE_ALWAYS,
                                               FILE_ATTRIBUTE_NORMAL,
                                               nullptr);
                if (hDumpFile != INVALID_HANDLE_VALUE)
                {
                    MINIDUMP_EXCEPTION_INFORMATION exInfo {};
                    exInfo.ThreadId = GetCurrentThreadId();
                    exInfo.ExceptionPointers = exceptionInfo;
                    exInfo.ClientPointers = FALSE;

                    const MINIDUMP_TYPE richType = static_cast<MINIDUMP_TYPE>(
                        MiniDumpWithDataSegs | MiniDumpWithHandleData | MiniDumpWithThreadInfo);
                    dumpWritten = (writeDumpFn(GetCurrentProcess(),
                                               GetCurrentProcessId(),
                                               hDumpFile,
                                               richType,
                                               exceptionInfo != nullptr ? &exInfo : nullptr,
                                               nullptr,
                                               nullptr) != FALSE);
                    if (!dumpWritten)
                    {
                        SetFilePointer(hDumpFile, 0, nullptr, FILE_BEGIN);
                        SetEndOfFile(hDumpFile);
                        dumpWritten = (writeDumpFn(GetCurrentProcess(),
                                                   GetCurrentProcessId(),
                                                   hDumpFile,
                                                   MiniDumpNormal,
                                                   exceptionInfo != nullptr ? &exInfo : nullptr,
                                                   nullptr,
                                                   nullptr) != FALSE);
                    }
                    CloseHandle(hDumpFile);
                }
            }
            FreeLibrary(dbgHelpMod);
        }

        wchar_t summaryPath[640] {};
        std::swprintf(summaryPath,
                      sizeof(summaryPath) / sizeof(summaryPath[0]),
                      L"%ls\\last_crash.txt",
                      gCrashDirectoryBuffer);

        HANDLE hSummaryFile = CreateFileW(summaryPath,
                                          GENERIC_WRITE,
                                          FILE_SHARE_READ,
                                          nullptr,
                                          CREATE_ALWAYS,
                                          FILE_ATTRIBUTE_NORMAL,
                                          nullptr);
        if (hSummaryFile != INVALID_HANDLE_VALUE)
        {
            const DWORD exCode = (exceptionInfo != nullptr && exceptionInfo->ExceptionRecord != nullptr)
                ? exceptionInfo->ExceptionRecord->ExceptionCode
                : 0UL;
            const void* exAddr = (exceptionInfo != nullptr && exceptionInfo->ExceptionRecord != nullptr)
                ? exceptionInfo->ExceptionRecord->ExceptionAddress
                : nullptr;

            char summaryUtf8[512] {};
            const int len = std::snprintf(
                summaryUtf8,
                sizeof(summaryUtf8),
                "Timestamp: %04u-%02u-%02u %02u:%02u:%02u | Exception: 0x%08lX | Adresse: %p | Minidump: %s\r\n",
                static_cast<unsigned>(st.wYear),
                static_cast<unsigned>(st.wMonth),
                static_cast<unsigned>(st.wDay),
                static_cast<unsigned>(st.wHour),
                static_cast<unsigned>(st.wMinute),
                static_cast<unsigned>(st.wSecond),
                static_cast<unsigned long>(exCode),
                exAddr,
                dumpWritten ? "OK" : "nicht geschrieben");
            if (len > 0)
            {
                DWORD written = 0;
                WriteFile(hSummaryFile, summaryUtf8, static_cast<DWORD>(len), &written, nullptr);
            }
            CloseHandle(hSummaryFile);
        }
    }

    return EXCEPTION_CONTINUE_SEARCH;
}

#endif

} // namespace

bool RuntimeHardening::setLivePowerAndPriority(bool preventSleep, bool highPriorityProcess)
{
    bool ok = true;

#if JUCE_WINDOWS
    const EXECUTION_STATE execFlags = preventSleep
        ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED)
        : ES_CONTINUOUS;
    if (SetThreadExecutionState(execFlags) == 0)
        ok = false;

    const DWORD prioClass = highPriorityProcess ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS;
    if (!SetPriorityClass(GetCurrentProcess(), prioClass))
        ok = false;

    gSleepPreventionActive.store(preventSleep, std::memory_order_release);
    gHighPriorityActive.store(highPriorityProcess, std::memory_order_release);
#else
    gSleepPreventionActive.store(preventSleep, std::memory_order_release);
    gHighPriorityActive.store(highPriorityProcess, std::memory_order_release);
#endif

    return ok;
}

void RuntimeHardening::restoreNormalPowerAndPriority()
{
    setLivePowerAndPriority(false, false);
}

bool RuntimeHardening::isSleepPreventionActive() noexcept
{
    return gSleepPreventionActive.load(std::memory_order_acquire);
}

bool RuntimeHardening::isHighPriorityActive() noexcept
{
    return gHighPriorityActive.load(std::memory_order_acquire);
}

bool RuntimeHardening::registerCurrentThreadAsProAudio() noexcept
{
#if JUCE_WINDOWS
    return tAvrtGuard.ensureRegistered();
#elif JUCE_LINUX
    thread_local bool tChecked { false };
    thread_local bool tRegistered { false };
    if (tChecked)
        return tRegistered;
    tChecked = true;

    sched_param sp {};
    sp.sched_priority = 65;
    if (::pthread_setschedparam(::pthread_self(), SCHED_FIFO, &sp) == 0)
    {
        tRegistered = true;
        gAudioProAudioRegistered.store(true, std::memory_order_release);
    }
    return tRegistered;
#else
    return false;
#endif
}

bool RuntimeHardening::isAudioThreadProAudioRegistered() noexcept
{
    return gAudioProAudioRegistered.load(std::memory_order_acquire);
}

juce::File RuntimeHardening::getDefaultCrashDirectory()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("StagePlayerPro")
        .getChildFile("crashes");
}

int RuntimeHardening::getCrashDumpFileCount(const juce::File& crashDirectory)
{
    if (!crashDirectory.isDirectory())
        return 0;

    return crashDirectory.findChildFiles(juce::File::findFiles, false, "*.dmp").size();
}

void RuntimeHardening::installCrashHandler(const juce::File& crashDirectory)
{
    if (!crashDirectory.isDirectory())
        crashDirectory.createDirectory();

#if JUCE_WINDOWS
    const juce::String widePath = crashDirectory.getFullPathName();
    const wchar_t* src = widePath.toWideCharPointer();
    if (src != nullptr)
    {
        std::wcsncpy(gCrashDirectoryBuffer, src, (sizeof(gCrashDirectoryBuffer) / sizeof(gCrashDirectoryBuffer[0])) - 1);
        gCrashDirectoryBuffer[(sizeof(gCrashDirectoryBuffer) / sizeof(gCrashDirectoryBuffer[0])) - 1] = L'\0';
        gCrashDirReady.store(true, std::memory_order_release);
    }

    if (!gCrashHandlerInstalled.exchange(true, std::memory_order_acq_rel))
        SetUnhandledExceptionFilter(&unhandledExceptionFilter);
#else
    juce::ignoreUnused(crashDirectory);
#endif
}

RuntimeHardening::StartupRecoveryInfo RuntimeHardening::markSessionStartedAndInspectPrevious(
    const juce::File& stateDirectory,
    const juce::File& crashDirectory)
{
    StartupRecoveryInfo info;
    if (!stateDirectory.isDirectory())
        stateDirectory.createDirectory();

    const auto markerFile = stateDirectory.getChildFile("session_running.marker");
    if (markerFile.existsAsFile())
        info.previousDirtyShutdown = true;

    markerFile.replaceWithText(juce::Time::getCurrentTime().toISO8601(true));

    if (crashDirectory.isDirectory())
    {
        info.totalCrashDumps = getCrashDumpFileCount(crashDirectory);
        const auto crashTxt = crashDirectory.getChildFile("last_crash.txt");
        if (crashTxt.existsAsFile())
        {
            info.hasNewCrashReport = true;
            info.lastCrashSummary = crashTxt.loadFileAsString().trim();
            const auto seenTxt = crashDirectory.getChildFile("last_crash_seen.txt");
            seenTxt.deleteFile();
            if (!crashTxt.moveFileTo(seenTxt))
                crashTxt.deleteFile();
        }
    }

    return info;
}

void RuntimeHardening::markSessionCleanShutdown(const juce::File& stateDirectory)
{
    if (!stateDirectory.isDirectory())
        return;

    const auto markerFile = stateDirectory.getChildFile("session_running.marker");
    if (markerFile.existsAsFile())
        markerFile.deleteFile();
}

RuntimeHardening::SystemMemoryInfo RuntimeHardening::querySystemMemoryInfo()
{
    SystemMemoryInfo info;
#if JUCE_WINDOWS
    MEMORYSTATUSEX st {};
    st.dwLength = sizeof(st);
    if (GlobalMemoryStatusEx(&st) != FALSE)
    {
        info.totalPhysicalMb = static_cast<uint64_t>(st.ullTotalPhys / (1024ULL * 1024ULL));
        info.availablePhysicalMb = static_cast<uint64_t>(st.ullAvailPhys / (1024ULL * 1024ULL));
        return info;
    }
#elif JUCE_LINUX
    std::ifstream meminfo("/proc/meminfo");
    if (meminfo.is_open())
    {
        std::string key;
        uint64_t valueKb = 0;
        std::string unit;
        uint64_t totalKb = 0;
        uint64_t availKb = 0;
        while (meminfo >> key >> valueKb >> unit)
        {
            if (key == "MemTotal:")
                totalKb = valueKb;
            else if (key == "MemAvailable:")
                availKb = valueKb;
            if (totalKb > 0 && availKb > 0)
                break;
        }
        if (totalKb > 0)
        {
            info.totalPhysicalMb = totalKb / 1024ULL;
            info.availablePhysicalMb = (availKb > 0) ? (availKb / 1024ULL) : (info.totalPhysicalMb / 2ULL);
            return info;
        }
    }
#endif
    const auto totalMb = static_cast<uint64_t>(std::max(0, juce::SystemStats::getMemorySizeInMegabytes()));
    info.totalPhysicalMb = totalMb;
    info.availablePhysicalMb = totalMb / 2ULL;
    return info;
}

} // namespace stage
