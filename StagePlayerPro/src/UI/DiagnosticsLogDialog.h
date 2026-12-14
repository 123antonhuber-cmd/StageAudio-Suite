#pragma once

#include "Config/AppConfig.h"
#include "Engine/StageEngine.h"
#include "Midi/MidiRemoteController.h"
#include "StageLookAndFeel.h"
#include "System/RuntimeHardening.h"
#include "System/ShowBlackboxLog.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stage
{

class DiagnosticsLogContent : public juce::Component,
                              private juce::Timer
{
public:
    struct HardwareStatusProvider
    {
        std::function<juce::String()> getHardwareAlertText;
        std::function<juce::String()> getLastWatchdogStatus;
        std::function<StageEngine::AudioDiagnosticsSnapshot()> getLatestAudioDiag;
        std::function<uint64_t()> getTotalXruns;
        std::function<void()> triggerWatchdogCheckNow;
        std::function<void()> applyRuntimeSettings;
        std::function<void()> resetAudioDiagCounters;
    };

    DiagnosticsLogContent(AppConfigData& configDataRef,
                          StageEngine& engineRef,
                          juce::AudioDeviceManager& deviceManagerRef,
                          MidiRemoteController& midiRemoteRef,
                          HardwareStatusProvider provider);

    ~DiagnosticsLogContent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class LogListModel : public juce::ListBoxModel
    {
    public:
        explicit LogListModel(DiagnosticsLogContent& o) : owner(o) {}
        int getNumRows() override { return static_cast<int>(owner.filteredLogEntries.size()); }
        void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    private:
        DiagnosticsLogContent& owner;
    };

    void timerCallback() override;
    void refreshDiagnostics();
    void refreshLogEntries(bool forceScrollToBottom);

    AppConfigData& configData;
    StageEngine& engine;
    juce::AudioDeviceManager& deviceManager;
    MidiRemoteController& midiRemote;
    HardwareStatusProvider hwProvider;

    // Karte 1: System & Energie
    juce::ToggleButton sleepPreventToggle  { utf8("Windows-Standby & Display-Aus blockieren") };
    juce::ToggleButton highPriorityToggle  { utf8("Hohe Prozess-Priorität (HIGH_PRIORITY_CLASS)") };
    juce::ToggleButton confirmExitToggle   { utf8("Rückfrage beim Beenden (Schließen-Schutz)") };
    juce::ToggleButton liveLockSpaceToggle { utf8("Leertaste (Start/Stopp) im Live-Lock aktiv") };
    juce::Label systemStatusLabel;

    // Karte 2: Audio-Ausgangsschutz & Echtzeit-Diagnose
    juce::ToggleButton softLimiterToggle   { utf8("Soft-Limiter aktiv (-0,8 bis -0,1 dBFS)") };
    juce::TextButton resetDiagBtn          { utf8("Zähler zurücksetzen") };
    juce::Label audioDiagLabel;

    // Karte 3: Hardware-Watchdog & Crash-Recovery
    juce::TextButton checkHardwareNowBtn   { utf8("Hardware jetzt prüfen") };
    juce::TextButton openCrashFolderBtn    { utf8("Crash-Ordner öffnen") };
    juce::Label hwStatusLabel;

    // Blackbox-Show-Log
    juce::TextButton filterAllBtn          { "Alle Einträge" };
    juce::TextButton filterWarnErrBtn      { "Nur Warnungen & Fehler" };
    juce::TextButton openLogFolderBtn      { utf8("Log-Ordner öffnen") };
    juce::TextButton closeBtn              { utf8("Schließen") };

    bool onlyWarningsAndErrors { false };
    std::vector<BlackboxEntry> filteredLogEntries;
    int64_t lastSeenNewestTimestampMs { 0 };
    size_t lastSeenTotalCount { 0 };

    LogListModel logListModel { *this };
    juce::ListBox logListBox { "BlackboxLogList", &logListModel };
};

class DiagnosticsLogDialog
{
public:
    static void show(juce::Component* parentComponent,
                     AppConfigData& configDataRef,
                     StageEngine& engineRef,
                     juce::AudioDeviceManager& deviceManagerRef,
                     MidiRemoteController& midiRemoteRef,
                     DiagnosticsLogContent::HardwareStatusProvider provider);
};

} // namespace stage
