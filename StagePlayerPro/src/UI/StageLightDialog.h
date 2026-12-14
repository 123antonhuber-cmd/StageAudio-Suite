#pragma once

#include "Engine/TrackTypes.h"
#include "StageLookAndFeel.h"
#include "Web/StageLightBridgeClient.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stage
{

/**
 * Dialog zur Konfiguration und Kontrolle der direkten StageLight-DMX-Bridge
 * (ws://127.0.0.1:8090/ws/stageplayer): Verbindungsstatus, Latenzvorlauf,
 * Clickspur-Beat-Analyse (beats.json), Szenen-Liste & Sofort-Test.
 */
class StageLightDialog : public juce::Component,
                         private juce::Timer
{
public:
    using ApplyCallback = std::function<void(bool enabled, const juce::String& host, int port, int leadMs, bool autoStart)>;
    using BeatActionCallback = std::function<juce::String()>;
    using BatchProgressFn = std::function<void(const juce::String& statusLine)>;
    using BatchAnalyzeCallback = std::function<void(BatchProgressFn onProgress)>;

    struct BeatCallbacks
    {
        BeatActionCallback getSummary;
        BeatActionCallback onAnalyzeCurrent;
        BeatActionCallback onShiftBeatOne;
        BatchAnalyzeCallback onAnalyzeLibrary;

        BeatActionCallback getLightSummary;
        BeatActionCallback onImportMidiCurrent;
        BatchAnalyzeCallback onImportMidiLibrary;
        BeatActionCallback onAuditRepertoire;
        BeatActionCallback onClearLightsCurrent;
    };

    StageLightDialog(StageLightBridgeClient& bridgeRef,
                     bool initialEnabled,
                     const juce::String& initialHost,
                     int initialPort,
                     int initialLeadMs,
                     bool initialAutoStart,
                     ApplyCallback onApplySettings,
                     BeatCallbacks beatCallbacks);
    ~StageLightDialog() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    static void show(juce::Component* parent,
                     StageLightBridgeClient& bridgeRef,
                     bool initialEnabled,
                     const juce::String& initialHost,
                     int initialPort,
                     int initialLeadMs,
                     bool initialAutoStart,
                     ApplyCallback onApplySettings,
                     BeatCallbacks beatCallbacks);

private:
    void timerCallback() override;
    void refreshFromBridge();
    void applyConnectionSettings();

    StageLightBridgeClient& bridge;
    ApplyCallback applyCallback;
    BeatCallbacks beatCbs;

    juce::ToggleButton enabledToggle { utf8("StageLight WebSocket-Bridge aktiv (/ws/stageplayer)") };
    juce::ToggleButton autoStartToggle { utf8("StageLight beim Start automatisch starten (lokal)") };
    juce::TextEditor hostEditor;
    juce::TextEditor portEditor;
    juce::TextEditor leadMsEditor;
    juce::TextButton applyBtn { utf8("Übernehmen") };

    juce::ComboBox sceneSelector;
    juce::TextButton triggerSceneBtn { utf8("Szene auslösen") };
    juce::TextButton pauseLightBtn { utf8("Pausenlicht (Stop)") };
    juce::TextButton refreshLibBtn { "Bibliothek laden" };

    juce::TextButton analyzeCurrentBtn { "Clickspur analysieren" };
    juce::TextButton shiftBeatOneBtn   { "Beat-1 +1" };
    juce::TextButton analyzeAllBtn     { "Alle Songs analysieren" };

    juce::TextButton importMidiCurrentBtn { utf8("MIDI → lights.json (Song)") };
    juce::TextButton importMidiAllBtn     { utf8("Alle Songs (MIDI → Licht)") };
    juce::TextButton auditRepertoireBtn   { "Repertoire-Check" };
    juce::TextButton clearLightsBtn       { utf8("lights.json löschen") };

    std::vector<StageLightSceneInfo> cachedScenes;
    juce::String statusLineText;
    juce::String beatSummaryText;
    juce::String beatActionMsg;
    juce::String lightSummaryText;
    juce::String lightActionMsg;
    bool statusConnected { false };
    uint64_t lastTxCount { 0 };
    uint64_t lastRxCount { 0 };
};

} // namespace stage
