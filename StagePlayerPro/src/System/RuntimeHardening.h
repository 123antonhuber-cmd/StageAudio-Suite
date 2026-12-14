#pragma once

#include <juce_core/juce_core.h>

namespace stage
{

class RuntimeHardening
{
public:
    static bool setLivePowerAndPriority(bool preventSleep, bool highPriorityProcess);
    static void restoreNormalPowerAndPriority();

    static bool isSleepPreventionActive() noexcept;
    static bool isHighPriorityActive() noexcept;

    // Registriert den aktuellen Thread (Audio-Callback-Thread) einmalig per MMCSS "Pro Audio"
    // via dynamisch geladener avrt.dll (AvSetMmThreadCharacteristicsW + AvSetMmThreadPriority).
    // Speichert das Handle in einem thread_local RAII-Guard (wird beim Thread-Ende sauber freigegeben).
    static bool registerCurrentThreadAsProAudio() noexcept;
    static bool isAudioThreadProAudioRegistered() noexcept;

    // Crash-Minidump-Handler (SetUnhandledExceptionFilter + dynamisch geladene dbghelp.dll -> MiniDumpWriteDump)
    // Speichert crashDir in statischem wchar_t[512]-Puffer (keine Heap-Allokation im Crash-Handler!).
    // Schreibt bei Absturz StagePlayer_Crash_YYYYMMDD_HHMMSS.dmp + last_crash.txt (Exception-Code & Adresse).
    static void installCrashHandler(const juce::File& crashDirectory);
    static juce::File getDefaultCrashDirectory();
    static int getCrashDumpFileCount(const juce::File& crashDirectory);

    // Dirty-Shutdown / Crash-Recovery-Erkennung über session_running.marker
    struct StartupRecoveryInfo
    {
        bool previousDirtyShutdown { false };
        bool hasNewCrashReport { false };
        juce::String lastCrashSummary;
        int totalCrashDumps { 0 };
    };

    static StartupRecoveryInfo markSessionStartedAndInspectPrevious(const juce::File& stateDirectory,
                                                                    const juce::File& crashDirectory);
    static void markSessionCleanShutdown(const juce::File& stateDirectory);

    struct SystemMemoryInfo
    {
        uint64_t totalPhysicalMb { 0 };
        uint64_t availablePhysicalMb { 0 };
    };
    static SystemMemoryInfo querySystemMemoryInfo();
};

} // namespace stage
