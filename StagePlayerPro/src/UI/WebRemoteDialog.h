#pragma once

#include "Engine/TrackTypes.h"
#include "StageLookAndFeel.h"
#include "Web/QrCodeGenerator.h"
#include "Web/StageWebServer.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace stage
{

/**
 * Dialog zur Konfiguration & Verbindung der Tablet-/Smartphone-Web-Remote
 * inklusive live generiertem QR-Code, IP-Auswahl, Port-Konfiguration und Client-Zähler.
 */
class WebRemoteDialog : public juce::Component,
                        private juce::Timer
{
public:
    using ApplyCallback = std::function<bool(bool enabled, int port)>;

    WebRemoteDialog(StageWebServer& serverRef,
                    bool initialEnabled,
                    int initialPort,
                    ApplyCallback onApplySettings);
    ~WebRemoteDialog() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    static void show(juce::Component* parent,
                     StageWebServer& serverRef,
                     bool initialEnabled,
                     int initialPort,
                     ApplyCallback onApplySettings);

private:
    void timerCallback() override;
    void refreshUrlAndQr();
    juce::String buildActiveUrl() const;

    StageWebServer& webServer;
    ApplyCallback applyCallback;

    juce::ToggleButton enabledToggle { utf8("Web-Fernsteuerung aktiv (HTTP & WebSocket)") };
    juce::ComboBox ipSelector;
    juce::TextEditor portEditor;
    juce::TextButton applyPortBtn   { utf8("Port übernehmen") };
    juce::TextButton copyUrlBtn     { "URL kopieren" };
    juce::TextButton openBrowserBtn { utf8("Im Browser öffnen") };
    juce::TextButton refreshIpsBtn  { utf8("IPs aktualisieren") };

    juce::String currentUrl;
    QrCode currentQr;
    juce::String statusBannerText;
    bool statusIsError { false };
    int lastClientCount { -1 };

    juce::Rectangle<int> qrCardBounds;
    juce::Rectangle<int> urlBoxBounds;
};

} // namespace stage
