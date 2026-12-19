#pragma once

#include "Engine/WingCueTrack.h"
#include "Network/WingOscClient.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace stage
{

/**
 * Konfigurations-, Test- & Migrationsdialog für Behringer WING / WING Rack
 * direkt per OSC (UDP Port 2223, komplett ohne MIDI).
 */
class WingOscDialog : public juce::Component,
                      private juce::Timer
{
public:
    using ApplyCallback = std::function<void(bool enabled,
                                             const juce::String& host,
                                             int port,
                                             int delayFxSlot,
                                             const juce::String& delayParam,
                                             float busBoostDb,
                                             bool micBoostAutoEnabled,
                                             float micBoostDb,
                                             const std::array<int, 4>& micBoostChannels)>;
    using ActionCallback = std::function<juce::String()>;
    using BatchProgressFn = std::function<void(const juce::String& statusLine)>;
    using BatchImportCallback = std::function<void(BatchProgressFn onProgress)>;
    using NoteDivCallback = std::function<juce::String(const juce::String& noteDiv)>;
    using GetNoteDivCallback = std::function<juce::String()>;

    struct Callbacks
    {
        ActionCallback getWingSongSummary;
        GetNoteDivCallback getCurrentNoteDivision;
        NoteDivCallback onChangeNoteDivision;
        ActionCallback onTestDelayNow;
        ActionCallback onImportFxMidiCurrent;
        BatchImportCallback onImportFxMidiLibrary;
        ActionCallback onClearWingCurrent;
    };

    WingOscDialog(WingOscClient& clientRef,
                  bool initialEnabled,
                  const juce::String& initialHost,
                  int initialPort,
                  int initialDelayFxSlot,
                  const juce::String& initialDelayParam,
                  float initialBusBoostDb,
                  bool initialMicBoostAuto,
                  float initialMicBoostDb,
                  const std::array<int, 4>& initialMicBoostChannels,
                  ApplyCallback onApplySettings,
                  Callbacks callbacks);
    ~WingOscDialog() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    static void show(juce::Component* parent,
                     WingOscClient& clientRef,
                     bool initialEnabled,
                     const juce::String& initialHost,
                     int initialPort,
                     int initialDelayFxSlot,
                     const juce::String& initialDelayParam,
                     float initialBusBoostDb,
                     bool initialMicBoostAuto,
                     float initialMicBoostDb,
                     const std::array<int, 4>& initialMicBoostChannels,
                     ApplyCallback onApplySettings,
                     Callbacks callbacks);

private:
    void timerCallback() override;
    void refreshFromClient();
    void applySettings();

    WingOscClient& client;
    ApplyCallback applyCallback;
    Callbacks cbs;

    juce::ToggleButton enabledToggle { utf8("Behringer WING Direct OSC aktiv (ohne MIDI)") };
    juce::TextEditor hostEditor;
    juce::TextEditor portEditor;
    juce::TextButton discoverBtn { "WING suchen" };
    juce::TextButton applyBtn    { utf8("Übernehmen") };

    juce::ComboBox fxSlotSelector;
    juce::TextEditor delayParamEditor;
    juce::TextEditor boostDbEditor;
    juce::TextButton scanFxBtn   { "FX-Slots scannen" };

    juce::ComboBox noteDivSelector;
    juce::TextButton testDelayBtn { "Delay-Tempo senden" };

    juce::TextButton toggleMg1Btn   { "Toggle MG 1 (FX)" };
    juce::TextButton toggleMg2Btn   { "Toggle MG 2 (Drums)" };
    juce::TextButton toggleBoostBtn { "Toggle +4 dB Bus 14+15" };

    juce::TextButton importCurrentBtn { utf8("FX-MIDI → wing.json (Song)") };
    juce::TextButton importAllBtn     { utf8("Alle Songs (FX-MIDI → WING)") };
    juce::TextButton clearWingBtn     { utf8("wing.json löschen") };

    // Ansage-Boost (bis zu 4 frei wählbare Mikrofon-Kanäle)
    juce::ToggleButton micBoostAutoToggle { utf8("Automatik: Song-Stopp = lauter, Song-Start = normal") };
    juce::TextEditor micBoostDbEditor;
    std::array<juce::ComboBox, 4> micChannelSelectors;
    juce::TextButton scanChannelsBtn   { utf8("Kanäle laden") };
    juce::TextButton toggleMicBoostBtn { "Ansage-Boost testen" };
    juce::TextButton resetMicBoostBtn  { "Status Reset" };

    juce::String statusHeaderText;
    juce::String statusDetailText;
    juce::String songSummaryText;
    juce::String actionMsgText;
    bool wingEnabledState { false };
    bool mg1State { false };
    bool mg2State { false };
    bool boostState { false };
    bool micBoostState { false };
    bool micBoostErrorState { false };
};

} // namespace stage
