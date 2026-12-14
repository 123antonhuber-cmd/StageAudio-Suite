#include "WebRemoteDialog.h"
#include "Engine/TrackTypes.h"

namespace stage
{

WebRemoteDialog::WebRemoteDialog(StageWebServer& serverRef,
                                 bool initialEnabled,
                                 int initialPort,
                                 ApplyCallback onApplySettings)
    : webServer(serverRef),
      applyCallback(std::move(onApplySettings))
{
    enabledToggle.setToggleState(initialEnabled && webServer.isRunning(), juce::dontSendNotification);
    enabledToggle.onClick = [this]()
    {
        const bool wantOn = enabledToggle.getToggleState();
        const int port = juce::jlimit(1024, 65535, portEditor.getText().getIntValue());
        portEditor.setText(juce::String(port), false);

        if (applyCallback)
        {
            const bool ok = applyCallback(wantOn, port);
            if (!ok && wantOn)
            {
                statusIsError = true;
                statusBannerText = utf8("Port ") + juce::String(port) + utf8(" konnte nicht geöffnet werden (evtl. belegt).");
                enabledToggle.setToggleState(false, juce::dontSendNotification);
            }
            else
            {
                statusIsError = false;
                statusBannerText = wantOn ? utf8("Web-Server gestartet.") : utf8("Web-Server gestoppt.");
            }
        }
        refreshUrlAndQr();
        repaint();
    };
    addAndMakeVisible(enabledToggle);

    auto populateIps = [this]()
    {
        const juce::String prev = ipSelector.getText();
        ipSelector.clear(juce::dontSendNotification);
        const auto ips = StageWebServer::getLocalIpv4Addresses();
        int idxToSelect = 0;
        for (int i = 0; i < ips.size(); ++i)
        {
            ipSelector.addItem(ips[i], i + 1);
            if (ips[i] == prev)
                idxToSelect = i;
        }
        if (ipSelector.getNumItems() > 0)
            ipSelector.setSelectedItemIndex(idxToSelect, juce::dontSendNotification);
    };

    populateIps();
    ipSelector.onChange = [this]()
    {
        refreshUrlAndQr();
        repaint();
    };
    addAndMakeVisible(ipSelector);

    refreshIpsBtn.onClick = [this, populateIps]()
    {
        populateIps();
        refreshUrlAndQr();
        repaint();
    };
    addAndMakeVisible(refreshIpsBtn);

    portEditor.setText(juce::String(juce::jlimit(1024, 65535, initialPort)), false);
    portEditor.setInputRestrictions(5, "0123456789");
    portEditor.setJustification(juce::Justification::centred);
    addAndMakeVisible(portEditor);

    applyPortBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    applyPortBtn.onClick = [this]()
    {
        const int port = juce::jlimit(1024, 65535, portEditor.getText().getIntValue());
        portEditor.setText(juce::String(port), false);
        const bool wantOn = enabledToggle.getToggleState();

        if (applyCallback)
        {
            const bool ok = applyCallback(wantOn, port);
            if (!ok && wantOn)
            {
                statusIsError = true;
                statusBannerText = utf8("Port ") + juce::String(port) + utf8(" ist belegt – bitte anderen Port wählen.");
            }
            else
            {
                statusIsError = false;
                statusBannerText = wantOn
                    ? (utf8("Server läuft auf Port ") + juce::String(port) + ".")
                    : utf8("Port gespeichert (Server ist aktuell pausiert).");
            }
        }
        refreshUrlAndQr();
        repaint();
    };
    addAndMakeVisible(applyPortBtn);

    copyUrlBtn.onClick = [this]()
    {
        juce::SystemClipboard::copyTextToClipboard(currentUrl);
        statusIsError = false;
        statusBannerText = "Adresse in die Zwischenablage kopiert: " + currentUrl;
        repaint();
    };
    addAndMakeVisible(copyUrlBtn);

    openBrowserBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.38f));
    openBrowserBtn.onClick = [this]()
    {
        if (currentUrl.isNotEmpty())
            juce::URL(currentUrl).launchInDefaultBrowser();
    };
    addAndMakeVisible(openBrowserBtn);

    refreshUrlAndQr();
    setSize(680, 410);
    startTimerHz(4);
}

WebRemoteDialog::~WebRemoteDialog()
{
    stopTimer();
}

juce::String WebRemoteDialog::buildActiveUrl() const
{
    juce::String ip = ipSelector.getText().trim();
    if (ip.isEmpty())
        ip = "127.0.0.1";
    const int port = webServer.isRunning()
        ? webServer.getPort()
        : juce::jlimit(1024, 65535, portEditor.getText().getIntValue());
    return "http://" + ip + ":" + juce::String(port);
}

void WebRemoteDialog::refreshUrlAndQr()
{
    currentUrl = buildActiveUrl();
    currentQr = QrCode::encodeText(currentUrl.toStdString());
}

void WebRemoteDialog::timerCallback()
{
    const int count = webServer.getConnectedClientCount();
    if (count != lastClientCount)
    {
        lastClientCount = count;
        repaint();
    }
}

void WebRemoteDialog::resized()
{
    auto area = getLocalBounds().reduced(18);
    area.removeFromTop(42); // Kopfbereich

    qrCardBounds = area.removeFromLeft(252).withSizeKeepingCentre(244, 244);
    area.removeFromLeft(18);

    enabledToggle.setBounds(area.removeFromTop(30));
    area.removeFromTop(10);

    // Netzwerk-IP Zeile
    area.removeFromTop(18); // Label-Platz
    auto ipRow = area.removeFromTop(30);
    refreshIpsBtn.setBounds(ipRow.removeFromRight(126));
    ipRow.removeFromRight(6);
    ipSelector.setBounds(ipRow);
    area.removeFromTop(12);

    // Port Zeile
    area.removeFromTop(18); // Label-Platz
    auto portRow = area.removeFromTop(30);
    portEditor.setBounds(portRow.removeFromLeft(90));
    portRow.removeFromLeft(8);
    applyPortBtn.setBounds(portRow.removeFromLeft(142));
    area.removeFromTop(16);

    // URL-Box & Quick-Actions
    urlBoxBounds = area.removeFromTop(40);
    area.removeFromTop(10);

    auto btnRow = area.removeFromTop(34);
    copyUrlBtn.setBounds(btnRow.removeFromLeft(138));
    btnRow.removeFromLeft(8);
    openBrowserBtn.setBounds(btnRow.removeFromLeft(168));
}

void WebRemoteDialog::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgMain);

    auto area = getLocalBounds().reduced(18);
    auto header = area.removeFromTop(36);

    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(18.0f).withStyle("Bold")));
    g.drawText(utf8("WEB-REMOTE FÜR TABLETS & SMARTPHONES"), header.removeFromLeft(400), juce::Justification::centredLeft, false);

    // Live-Status-Pill rechts oben
    const bool isRun = webServer.isRunning();
    const int clients = webServer.getConnectedClientCount();
    auto pill = header.removeFromRight(220).withSizeKeepingCentre(216, 28).toFloat();
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(pill, 14.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(pill, 14.0f, 1.0f);

    g.setColour(isRun ? StageColours::startGreen : StageColours::stopRed);
    g.fillEllipse(pill.getX() + 10.0f, pill.getCentreY() - 5.0f, 10.0f, 10.0f);

    const juce::String pillTxt = isRun
        ? (utf8("ONLINE  •  ") + juce::String(clients) + (clients == 1 ? " Tablet aktiv" : " Tablets aktiv"))
        : "SERVER GESTOPPT";
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
    g.drawText(pillTxt, pill.withTrimmedLeft(26.0f), juce::Justification::centredLeft, true);

    // QR-Code-Karte (weißer Hintergrund + Quiet-Zone für sofortiges Scannen auf der Bühne)
    g.setColour(juce::Colours::white);
    g.fillRoundedRectangle(qrCardBounds.toFloat(), 12.0f);
    g.setColour(StageColours::accentCyan);
    g.drawRoundedRectangle(qrCardBounds.toFloat(), 12.0f, 2.0f);

    if (currentQr.isValid() && isRun)
    {
        const int sz = currentQr.getSize();
        const int quietModules = 3;
        const int totalModules = sz + quietModules * 2;
        const float cellSize = static_cast<float>(qrCardBounds.getWidth()) / static_cast<float>(totalModules);
        const float ox = static_cast<float>(qrCardBounds.getX()) + quietModules * cellSize;
        const float oy = static_cast<float>(qrCardBounds.getY()) + quietModules * cellSize;

        g.setColour(juce::Colours::black);
        for (int y = 0; y < sz; ++y)
        {
            for (int x = 0; x < sz; ++x)
            {
                if (currentQr.getModule(x, y))
                {
                    g.fillRect(ox + static_cast<float>(x) * cellSize,
                               oy + static_cast<float>(y) * cellSize,
                               cellSize + 0.35f,
                               cellSize + 0.35f);
                }
            }
        }
    }
    else
    {
        g.setColour(juce::Colours::darkgrey);
        g.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));
        g.drawFittedText(isRun ? "QR-Code wird erzeugt..." : "Server ist ausgeschaltet",
                         qrCardBounds.reduced(20), juce::Justification::centred, 2);
    }

    // Beschriftung unter QR-Code
    auto qrHint = juce::Rectangle<int>(qrCardBounds.getX(), qrCardBounds.getBottom() + 8, qrCardBounds.getWidth(), 36);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.8f)));
    g.drawFittedText(utf8("Mit Kamera-App am Tablet/Handy scannen (im selben WLAN/Hotspot)."),
                     qrHint, juce::Justification::centredTop, 2);

    // Rechte Feld-Labels
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
    g.drawText("Netzwerk-IP dieses Rechners (LAN / WLAN):",
               ipSelector.getX(), ipSelector.getY() - 18, 360, 16, juce::Justification::centredLeft, false);
    g.drawText("HTTP- & WebSocket-Port:",
               portEditor.getX(), portEditor.getY() - 18, 260, 16, juce::Justification::centredLeft, false);

    // URL-Anzeigefeld
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(urlBoxBounds.toFloat(), 8.0f);
    g.setColour(StageColours::accentCyan.withAlpha(0.6f));
    g.drawRoundedRectangle(urlBoxBounds.toFloat(), 8.0f, 1.2f);
    g.setColour(StageColours::accentCyan);
    g.setFont(juce::Font(juce::FontOptions(16.0f).withStyle("Bold")));
    g.drawText(currentUrl, urlBoxBounds.reduced(12, 0), juce::Justification::centredLeft, true);

    // Hinweisbox / Status unten rechts
    auto infoRect = juce::Rectangle<int>(urlBoxBounds.getX(),
                                         openBrowserBtn.getBottom() + 14,
                                         urlBoxBounds.getWidth(),
                                         getHeight() - openBrowserBtn.getBottom() - 28);
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(infoRect.toFloat(), 8.0f);
    g.setColour(statusIsError ? StageColours::stopRed : StageColours::border);
    g.drawRoundedRectangle(infoRect.toFloat(), 8.0f, 1.0f);

    const juce::String tipText = statusBannerText.isNotEmpty()
        ? statusBannerText
        : utf8("Tipp: Für maximale Bühnen-Stabilität einen eigenen Bühnen-Router/WLAN ohne Internet nutzen. Falls die Firewall fragt, eingehende Verbindungen für StagePlayer erlauben.");

    g.setColour(statusIsError ? StageColours::stopRed : StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.8f)));
    g.drawFittedText(tipText, infoRect.reduced(10, 6), juce::Justification::centredLeft, 4);
}

void WebRemoteDialog::show(juce::Component* parent,
                           StageWebServer& serverRef,
                           bool initialEnabled,
                           int initialPort,
                           ApplyCallback onApplySettings)
{
    auto* content = new WebRemoteDialog(serverRef, initialEnabled, initialPort, std::move(onApplySettings));

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(content);
    opts.dialogTitle = utf8("StagePlayer – Web-Remote & QR-Code");
    opts.dialogBackgroundColour = StageColours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.componentToCentreAround = parent;
    opts.launchAsync();
}

} // namespace stage
