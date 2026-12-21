#pragma once

#include "Network/OscRemoteServer.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <vector>

namespace stage
{

/**
 * Konfigurations-, Sender-Filter-, Test- & Live-Monitor-Dialog für die
 * BandHelper / Netzwerk OSC-Fernsteuerung (UDP Unicast & Broadcast, parallel zu MIDI).
 */
class OscRemoteDialog : public juce::Component,
                        private juce::Timer
{
public:
    static constexpr size_t kSenderSlotCount = 4;

    using ApplyCallback = std::function<void(const OscRemoteConfig& newConfig)>;

    OscRemoteDialog(OscRemoteServer& serverRef,
                    const OscRemoteConfig& initialConfig,
                    const juce::String& currentSongTitle,
                    ApplyCallback onApply);
    ~OscRemoteDialog() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    static void show(juce::Component* parent,
                     OscRemoteServer& serverRef,
                     const OscRemoteConfig& initialConfig,
                     const juce::String& currentSongTitle,
                     ApplyCallback onApply);

private:
    struct SenderSlotRow
    {
        juce::TextEditor nameEditor;
        juce::TextEditor ipEditor;
        juce::TextButton grabLastIpBtn { utf8("← Letzte IP") };
        juce::TextButton onlyThisBtn   { "Nur diesen" };
        juce::TextButton clearBtn      { utf8("×") };
    };

    void timerCallback() override;
    void applySettingsFromUi(bool forceRebuildFilterBox = false);
    void applyFilterSelectionFromBox();
    void grabLastExternalIpIntoSlot(size_t slotIndex);
    void selectOnlySenderSlot(size_t slotIndex);
    void clearSenderSlot(size_t slotIndex);
    std::vector<OscAllowedSender> collectSendersFromUi() const;
    void rebuildFilterModeCombo(const OscRemoteConfig& cfg);
    void refreshSlotButtonStates(const OscRemoteConfig& cfg);
    void refreshStatus();
    juce::String buildNetworkInfoText() const;

    OscRemoteServer& server;
    juce::String sampleSongTitle;
    ApplyCallback applyCallback;
    std::vector<OscAllowedSender> extraSenders; // Zusätzliche Einträge ab Index 4 (z. B. aus config.json)

    juce::ToggleButton enabledToggle       { utf8("OSC-Fernsteuerung aktiv (BandHelper / parallel zu MIDI)") };
    juce::TextEditor   portEditor;
    juce::TextButton   applyBtn            { utf8("Übernehmen") };
    juce::ToggleButton allowTransportToggle{ utf8("Transport per OSC erlauben (/stageplayer/startstop & /stageplayer/havarie)") };
    juce::ToggleButton dryRunToggle        { utf8("Dry-Run (Bühnentest: Befehle nur anzeigen)") };

    juce::ComboBox     filterModeBox;
    juce::TextButton   saveSendersBtn      { utf8("Geräte speichern") };
    std::array<SenderSlotRow, kSenderSlotCount> senderSlots;

    juce::TextButton   copySongCmdBtn      { "Song-Befehl kopieren" };
    juce::TextButton   sendTestPacketBtn   { "Test-Paket senden" };
    juce::TextButton   clearLogBtn         { "Log leeren" };

    juce::String networkInfoText;
    juce::String statusHeadline;
    juce::String statusDetail;
    juce::String actionNoticeText;
    juce::String lastSeenExternalIp;
    bool isListeningState { false };
    bool isEnabledState { false };
    bool hasErrorState { false };
    bool suppressFilterComboCb { false };
    float rxLedBrightness { 0.0f };
    OscRemoteConfig cachedConfig;
    std::vector<OscLogEntry> cachedLog;
};

} // namespace stage
