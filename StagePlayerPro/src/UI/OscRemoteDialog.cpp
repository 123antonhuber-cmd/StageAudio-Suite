#include "OscRemoteDialog.h"
#include "Web/StageWebServer.h"
#include <algorithm>

namespace stage
{

namespace
{

juce::String deriveSubnetBroadcast(const juce::String& ip)
{
    const auto octets = juce::StringArray::fromTokens(ip.trim(), ".", "");
    if (octets.size() == 4)
        return octets[0] + "." + octets[1] + "." + octets[2] + ".255";
    return {};
}

juce::String formatTimestampHms(int64_t ms)
{
    return juce::Time(ms).formatted("%H:%M:%S");
}

} // namespace

OscRemoteDialog::OscRemoteDialog(OscRemoteServer& serverRef,
                                 const OscRemoteConfig& initialConfig,
                                 const juce::String& currentSongTitle,
                                 ApplyCallback onApply)
    : server(serverRef),
      sampleSongTitle(currentSongTitle.trim().isNotEmpty() ? currentSongTitle.trim() : juce::String("9 to 5")),
      applyCallback(std::move(onApply)),
      cachedConfig(initialConfig)
{
    networkInfoText = buildNetworkInfoText();

    enabledToggle.setToggleState(initialConfig.enabled, juce::dontSendNotification);
    enabledToggle.onClick = [this]() { applySettingsFromUi(false); };
    addAndMakeVisible(enabledToggle);

    portEditor.setText(juce::String(juce::jlimit(1024, 65535, initialConfig.listenPort)), false);
    portEditor.setInputRestrictions(5, "0123456789");
    portEditor.setJustification(juce::Justification::centred);
    portEditor.onReturnKey = [this]() { applySettingsFromUi(false); };
    addAndMakeVisible(portEditor);

    applyBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    applyBtn.onClick = [this]() { applySettingsFromUi(true); };
    addAndMakeVisible(applyBtn);

    sendTestPacketBtn.onClick = [this]()
    {
        const auto st = server.getStatus();
        if (!st.listening)
        {
            actionNoticeText = utf8("Bitte OSC-Fernsteuerung zuerst aktivieren (Port muss lauschen).");
            repaint();
            return;
        }
        const auto pkt = OscRemoteServer::buildOscMessageString("/stageplayer/song", sampleSongTitle);
        const bool ok = OscRemoteServer::sendRawPacket("127.0.0.1", st.listenPort, pkt);
        actionNoticeText = ok
            ? (utf8("Test-Paket gesendet an 127.0.0.1:") + juce::String(st.listenPort) + " -> \"" + sampleSongTitle + "\"")
            : utf8("Fehler beim Senden des Test-Pakets.");
        repaint();
    };
    addAndMakeVisible(sendTestPacketBtn);

    allowTransportToggle.setToggleState(initialConfig.allowTransport, juce::dontSendNotification);
    allowTransportToggle.onClick = [this]() { applySettingsFromUi(false); };
    addAndMakeVisible(allowTransportToggle);

    dryRunToggle.setToggleState(server.isDryRunMonitorMode(), juce::dontSendNotification);
    dryRunToggle.onClick = [this]()
    {
        server.setDryRunMonitorMode(dryRunToggle.getToggleState());
        actionNoticeText = dryRunToggle.getToggleState()
            ? utf8("Dry-Run AKTIV: Eingehende OSC-Befehle werden nur protokolliert.")
            : utf8("Dry-Run AUS: Eingehende OSC-Befehle werden normal ausgeführt.");
        refreshStatus();
    };
    addAndMakeVisible(dryRunToggle);

    // Sender-IP-Filter (benannte Geräte)
    filterModeBox.onChange = [this]()
    {
        if (!suppressFilterComboCb)
            applyFilterSelectionFromBox();
    };
    addAndMakeVisible(filterModeBox);

    saveSendersBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.40f));
    saveSendersBtn.onClick = [this]() { applySettingsFromUi(true); };
    addAndMakeVisible(saveSendersBtn);

    static constexpr std::array<const char*, kSenderSlotCount> kNamePlaceholders {{
        "z. B. Wolfi",
        "z. B. J\xc3\xb6rg",
        "z. B. Anton",
        "z. B. Reserve"
    }};
    static constexpr std::array<const char*, kSenderSlotCount> kIpPlaceholders {{
        "z. B. 192.168.0.51",
        "z. B. 192.168.0.52",
        "z. B. 192.168.0.53",
        "z. B. 192.168.0.54"
    }};

    for (size_t i = 0; i < kSenderSlotCount; ++i)
    {
        auto& row = senderSlots[i];
        row.nameEditor.setTextToShowWhenEmpty(juce::String::fromUTF8(kNamePlaceholders[i]), StageColours::textMuted.withAlpha(0.65f));
        row.nameEditor.setInputRestrictions(32);
        row.nameEditor.onReturnKey = [this]() { applySettingsFromUi(true); };
        addAndMakeVisible(row.nameEditor);

        row.ipEditor.setTextToShowWhenEmpty(kIpPlaceholders[i], StageColours::textMuted.withAlpha(0.65f));
        row.ipEditor.setInputRestrictions(45, "0123456789.:abcdefABCDEF");
        row.ipEditor.onReturnKey = [this]() { applySettingsFromUi(true); };
        row.ipEditor.onTextChange = [this]() { refreshSlotButtonStates(cachedConfig); };
        addAndMakeVisible(row.ipEditor);

        row.grabLastIpBtn.setTooltip(utf8("Übernimmt die zuletzt empfangene externe Tablet-IP in diesen Slot"));
        row.grabLastIpBtn.onClick = [this, i]() { grabLastExternalIpIntoSlot(i); };
        addAndMakeVisible(row.grabLastIpBtn);

        row.onlyThisBtn.setTooltip(utf8("Aktiviert den Filter sofort nur für dieses Gerät"));
        row.onlyThisBtn.onClick = [this, i]() { selectOnlySenderSlot(i); };
        addAndMakeVisible(row.onlyThisBtn);

        row.clearBtn.setColour(juce::TextButton::textColourOffId, StageColours::stopRed.brighter(0.15f));
        row.clearBtn.setTooltip(utf8("Gerät aus diesem Slot entfernen"));
        row.clearBtn.onClick = [this, i]() { clearSenderSlot(i); };
        addAndMakeVisible(row.clearBtn);

        if (i < initialConfig.allowedSenders.size())
        {
            row.nameEditor.setText(initialConfig.allowedSenders[i].name, false);
            row.ipEditor.setText(initialConfig.allowedSenders[i].ipAddress, false);
        }
    }

    for (size_t i = kSenderSlotCount; i < initialConfig.allowedSenders.size(); ++i)
        extraSenders.push_back(initialConfig.allowedSenders[i]);

    copySongCmdBtn.onClick = [this]()
    {
        const juce::String clip = "/stageplayer/song " + sampleSongTitle;
        juce::SystemClipboard::copyTextToClipboard(clip);
        actionNoticeText = utf8("In Zwischenablage kopiert: ") + clip;
        repaint();
    };
    addAndMakeVisible(copySongCmdBtn);

    clearLogBtn.onClick = [this]()
    {
        server.clearLog();
        cachedLog.clear();
        actionNoticeText = "OSC-Protokoll geleert.";
        repaint();
    };
    addAndMakeVisible(clearLogBtn);

    rebuildFilterModeCombo(cachedConfig);
    refreshSlotButtonStates(cachedConfig);
    refreshStatus();
    startTimerHz(10);
    setSize(880, 660);
}

OscRemoteDialog::~OscRemoteDialog()
{
    stopTimer();
}

juce::String OscRemoteDialog::buildNetworkInfoText() const
{
    const auto ips = StageWebServer::getLocalIpv4Addresses();
    if (ips.isEmpty())
        return utf8("Lokale IP: Keine LAN-/WLAN-Adresse gefunden (nur 127.0.0.1)");

    juce::StringArray parts;
    for (const auto& ip : ips)
    {
        const auto bcast = deriveSubnetBroadcast(ip);
        if (bcast.isNotEmpty())
            parts.add(ip + " (Broadcast: " + bcast + ")");
        else
            parts.add(ip);
    }
    return "Lokale IP: " + parts.joinIntoString("  |  ");
}

std::vector<OscAllowedSender> OscRemoteDialog::collectSendersFromUi() const
{
    std::vector<OscAllowedSender> list;
    for (size_t i = 0; i < kSenderSlotCount; ++i)
    {
        OscAllowedSender entry;
        entry.name = senderSlots[i].nameEditor.getText().trim();
        entry.ipAddress = OscRemoteServer::normalizeIpAddress(senderSlots[i].ipEditor.getText());
        if (entry.name.isNotEmpty() || entry.ipAddress.isNotEmpty())
            list.push_back(std::move(entry));
    }
    for (const auto& ex : extraSenders)
    {
        OscAllowedSender entry;
        entry.name = ex.name.trim();
        entry.ipAddress = OscRemoteServer::normalizeIpAddress(ex.ipAddress);
        if (entry.name.isNotEmpty() || entry.ipAddress.isNotEmpty())
            list.push_back(std::move(entry));
    }
    return list;
}

void OscRemoteDialog::rebuildFilterModeCombo(const OscRemoteConfig& cfg)
{
    suppressFilterComboCb = true;
    filterModeBox.clear(juce::dontSendNotification);
    filterModeBox.addItem(utf8("Alle Geräte erlauben (Filter aus)"), 1);
    filterModeBox.addItem(utf8("Alle eingetragenen Geräte erlauben"), 2);

    const juce::String activeIp = OscRemoteServer::normalizeIpAddress(cfg.activeSenderFilterIp);
    int selectedId = cfg.ipFilterEnabled ? 2 : 1;

    int nextId = 10;
    for (const auto& s : cfg.allowedSenders)
    {
        const juce::String ip = OscRemoteServer::normalizeIpAddress(s.ipAddress);
        if (ip.isEmpty())
            continue;
        const juce::String label = "Nur " + (s.name.trim().isNotEmpty() ? s.name.trim() : ip) + " (" + ip + ")";
        filterModeBox.addItem(label, nextId);
        if (cfg.ipFilterEnabled && activeIp.isNotEmpty() && activeIp == ip)
            selectedId = nextId;
        ++nextId;
    }

    if (cfg.ipFilterEnabled && activeIp.isNotEmpty() && selectedId == 2)
    {
        filterModeBox.addItem("Nur " + activeIp, nextId);
        selectedId = nextId;
    }

    filterModeBox.setSelectedId(selectedId, juce::dontSendNotification);
    suppressFilterComboCb = false;
}

void OscRemoteDialog::refreshSlotButtonStates(const OscRemoteConfig& cfg)
{
    const juce::String activeIp = OscRemoteServer::normalizeIpAddress(cfg.activeSenderFilterIp);

    for (size_t i = 0; i < kSenderSlotCount; ++i)
    {
        auto& row = senderSlots[i];
        const juce::String ip = OscRemoteServer::normalizeIpAddress(row.ipEditor.getText());
        const bool isOnlyActive = cfg.ipFilterEnabled && ip.isNotEmpty() && activeIp == ip;

        row.onlyThisBtn.setButtonText(isOnlyActive ? utf8("Aktiv ✓") : "Nur diesen");
        row.onlyThisBtn.setColour(juce::TextButton::buttonColourId,
                                  isOnlyActive ? StageColours::startGreen.darker(0.35f) : StageColours::bgPanel.brighter(0.10f));
        row.onlyThisBtn.setColour(juce::TextButton::textColourOffId,
                                  isOnlyActive ? juce::Colours::white : StageColours::textPrimary);
        row.onlyThisBtn.setEnabled(ip.isNotEmpty());
    }
}

void OscRemoteDialog::applyFilterSelectionFromBox()
{
    const int selId = filterModeBox.getSelectedId();
    OscRemoteConfig cfg = server.getConfig();
    cfg.allowedSenders = collectSendersFromUi();

    if (selId == 1)
    {
        cfg.ipFilterEnabled = false;
        cfg.activeSenderFilterIp.clear();
    }
    else if (selId == 2)
    {
        cfg.ipFilterEnabled = true;
        cfg.activeSenderFilterIp.clear();
    }
    else if (selId >= 10)
    {
        int curId = 10;
        juce::String chosenIp;
        for (const auto& s : cfg.allowedSenders)
        {
            const juce::String ip = OscRemoteServer::normalizeIpAddress(s.ipAddress);
            if (ip.isEmpty())
                continue;
            if (curId == selId)
            {
                chosenIp = ip;
                break;
            }
            ++curId;
        }
        if (chosenIp.isNotEmpty())
        {
            cfg.ipFilterEnabled = true;
            cfg.activeSenderFilterIp = chosenIp;
        }
        else
        {
            return;
        }
    }

    cachedConfig = cfg;
    if (applyCallback)
        applyCallback(cfg);
    else
        server.applyConfig(cfg);

    refreshSlotButtonStates(cfg);
    actionNoticeText = "Sender-Filter aktiv: " + OscRemoteServer::buildFilterSummary(cfg);
    refreshStatus();
}

void OscRemoteDialog::grabLastExternalIpIntoSlot(size_t slotIndex)
{
    if (slotIndex >= kSenderSlotCount)
        return;

    const juce::String lastIp = OscRemoteServer::normalizeIpAddress(server.getStatus().lastExternalSenderIp);
    if (lastIp.isEmpty())
    {
        actionNoticeText = utf8("Noch kein externes OSC-Paket empfangen – erst kurz in BandHelper senden.");
        repaint();
        return;
    }

    auto& row = senderSlots[slotIndex];
    row.ipEditor.setText(lastIp, false);
    if (row.nameEditor.getText().trim().isEmpty())
        row.nameEditor.setText(utf8("Gerät ") + juce::String(static_cast<int>(slotIndex + 1)), false);

    applySettingsFromUi(true);
    actionNoticeText = utf8("Letzte externe IP übernommen: ") + row.nameEditor.getText().trim() + " (" + lastIp + ")";
    repaint();
}

void OscRemoteDialog::selectOnlySenderSlot(size_t slotIndex)
{
    if (slotIndex >= kSenderSlotCount)
        return;

    const juce::String slotIp = OscRemoteServer::normalizeIpAddress(senderSlots[slotIndex].ipEditor.getText());
    if (slotIp.isEmpty())
    {
        actionNoticeText = utf8("Bitte zuerst eine IP-Adresse in diesem Slot eintragen.");
        repaint();
        return;
    }

    OscRemoteConfig cfg = server.getConfig();
    cfg.enabled = enabledToggle.getToggleState();
    const int parsedPort = portEditor.getText().getIntValue();
    cfg.listenPort = juce::jlimit(1024, 65535, parsedPort > 0 ? parsedPort : 9000);
    cfg.allowTransport = allowTransportToggle.getToggleState();
    cfg.allowedSenders = collectSendersFromUi();
    cfg.ipFilterEnabled = true;
    cfg.activeSenderFilterIp = slotIp;

    cachedConfig = cfg;
    if (applyCallback)
        applyCallback(cfg);
    else
        server.applyConfig(cfg);

    rebuildFilterModeCombo(cfg);
    refreshSlotButtonStates(cfg);
    actionNoticeText = "Sender-Filter aktiv: " + OscRemoteServer::buildFilterSummary(cfg);
    refreshStatus();
}

void OscRemoteDialog::clearSenderSlot(size_t slotIndex)
{
    if (slotIndex >= kSenderSlotCount)
        return;

    const juce::String removedIp = OscRemoteServer::normalizeIpAddress(senderSlots[slotIndex].ipEditor.getText());
    senderSlots[slotIndex].nameEditor.clear();
    senderSlots[slotIndex].ipEditor.clear();

    OscRemoteConfig cfg = server.getConfig();
    cfg.allowedSenders = collectSendersFromUi();
    if (removedIp.isNotEmpty() && OscRemoteServer::normalizeIpAddress(cfg.activeSenderFilterIp) == removedIp)
    {
        cfg.ipFilterEnabled = false;
        cfg.activeSenderFilterIp.clear();
    }

    cachedConfig = cfg;
    if (applyCallback)
        applyCallback(cfg);
    else
        server.applyConfig(cfg);

    rebuildFilterModeCombo(cfg);
    refreshSlotButtonStates(cfg);
    actionNoticeText = utf8("Geräte-Slot geleert.");
    refreshStatus();
}

void OscRemoteDialog::applySettingsFromUi(bool forceRebuildFilterBox)
{
    OscRemoteConfig cfg = server.getConfig();
    cfg.enabled = enabledToggle.getToggleState();
    const int parsedPort = portEditor.getText().getIntValue();
    cfg.listenPort = juce::jlimit(1024, 65535, parsedPort > 0 ? parsedPort : 9000);
    portEditor.setText(juce::String(cfg.listenPort), false);
    cfg.allowTransport = allowTransportToggle.getToggleState();
    cfg.allowedSenders = collectSendersFromUi();

    cachedConfig = cfg;
    if (applyCallback)
        applyCallback(cfg);
    else
        server.applyConfig(cfg);

    if (forceRebuildFilterBox)
        rebuildFilterModeCombo(cfg);
    refreshSlotButtonStates(cfg);

    const auto st = server.getStatus();
    if (st.lastError.isNotEmpty())
        actionNoticeText = st.lastError;
    else if (st.enabled && st.listening)
        actionNoticeText = utf8("Übernommen – Port ") + juce::String(st.listenPort) + utf8(" • Filter: ") + st.activeFilterSummary;
    else
        actionNoticeText = utf8("OSC-Fernsteuerung deaktiviert.");

    refreshStatus();
}

void OscRemoteDialog::refreshStatus()
{
    const auto st = server.getStatus();
    isEnabledState = st.enabled;
    isListeningState = st.listening;
    hasErrorState = st.lastError.isNotEmpty();
    lastSeenExternalIp = st.lastExternalSenderIp;

    if (hasErrorState)
        statusHeadline = "FEHLER: " + st.lastError;
    else if (st.enabled && st.listening)
        statusHeadline = "Aktiv – Lauscht auf UDP-Port " + juce::String(st.listenPort) + " (Unicast & Broadcast)";
    else if (st.enabled)
        statusHeadline = "Aktiv – Port nicht gebunden";
    else
        statusHeadline = "Aus (nur MIDI aktiv)";

    statusDetail = "Pakete: " + juce::String(st.rxCount)
        + utf8("  •  Aktionen: ") + juce::String(st.matchedCount)
        + utf8("  •  Filter: ") + st.activeFilterSummary
        + (st.dryRun ? utf8("  •  DRY-RUN") : juce::String());

    const juce::String grabTip = lastSeenExternalIp.isNotEmpty()
        ? (utf8("Übernimmt letzte externe Tablet-IP: ") + lastSeenExternalIp)
        : utf8("Noch keine externe Tablet-IP empfangen");
    for (auto& row : senderSlots)
        row.grabLastIpBtn.setTooltip(grabTip);

    cachedLog = server.getRecentLog();
    repaint();
}

void OscRemoteDialog::timerCallback()
{
    const float pulse = server.consumeActivityPulse();
    if (pulse > 0.0f)
        rxLedBrightness = std::max(rxLedBrightness, pulse);
    else
        rxLedBrightness = std::max(0.0f, rxLedBrightness - 0.14f);

    refreshStatus();
}

void OscRemoteDialog::resized()
{
    constexpr int pad = 18;
    const int w = getWidth();

    // Card 2: Grundeinstellungen (y=118, h=86)
    enabledToggle.setBounds(pad + 12, 126, 390, 24);
    portEditor.setBounds(pad + 482, 126, 72, 24);
    applyBtn.setBounds(pad + 562, 126, 118, 24);
    sendTestPacketBtn.setBounds(pad + 688, 126, 144, 24);

    allowTransportToggle.setBounds(pad + 12, 156, 444, 22);
    dryRunToggle.setBounds(pad + 466, 156, 366, 22);

    // Card 3: Sender-IP-Filter (y=210, h=176)
    filterModeBox.setBounds(pad + 250, 218, 420, 24);
    saveSendersBtn.setBounds(pad + 678, 218, 154, 24);

    for (size_t i = 0; i < kSenderSlotCount; ++i)
    {
        const int ry = 264 + static_cast<int>(i) * 28;
        auto& row = senderSlots[i];
        row.nameEditor.setBounds(pad + 14, ry, 170, 24);
        row.ipEditor.setBounds(pad + 194, ry, 190, 24);
        row.grabLastIpBtn.setBounds(pad + 394, ry, 108, 24);
        row.onlyThisBtn.setBounds(pad + 508, ry, 108, 24);
        row.clearBtn.setBounds(pad + 622, ry, 32, 24);
    }

    // Card 4: BandHelper OSC-Befehle (y=392, h=74)
    copySongCmdBtn.setBounds(w - pad - 170, 397, 158, 22);

    // Card 5: Live OSC-In Monitor (y=472, h=176)
    clearLogBtn.setBounds(w - pad - 104, 478, 92, 24);
}

void OscRemoteDialog::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgMain);
    const int w = getWidth();
    constexpr int pad = 18;

    auto drawCard = [&](int y, int h)
    {
        auto r = juce::Rectangle<float>(static_cast<float>(pad), static_cast<float>(y),
                                        static_cast<float>(w - 2 * pad), static_cast<float>(h));
        g.setColour(StageColours::bgPanel);
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(StageColours::border);
        g.drawRoundedRectangle(r, 8.0f, 1.0f);
    };

    // Header
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(17.5f).withStyle("Bold")));
    g.drawText(utf8("OSC-Fernsteuerung (BandHelper / Netzwerk)"),
               pad, 10, w - 2 * pad, 24, juce::Justification::centredLeft, true);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.4f)));
    g.drawText(utf8("UDP-OSC 1.0 (Unicast & Broadcast) parallel zu MIDI – mit benanntem Sender-IP-Filter gegen doppelte Live-Sharing-Trigger."),
               pad, 33, w - 2 * pad, 16, juce::Justification::centredLeft, true);

    // Card 1: Status & Netzwerk (y=56, h=56)
    drawCard(56, 56);
    const juce::Colour ledCol = hasErrorState
        ? StageColours::stopRed
        : (isListeningState ? StageColours::startGreen : StageColours::textMuted.withAlpha(0.5f));
    g.setColour(ledCol);
    g.fillEllipse(static_cast<float>(pad + 14), 67.0f, 12.0f, 12.0f);

    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(12.8f).withStyle("Bold")));
    g.drawText(statusHeadline, pad + 34, 62, w - 2 * pad - 160, 20, juce::Justification::centredLeft, true);

    const float rxX = static_cast<float>(w - pad - 104);
    g.setColour(rxLedBrightness > 0.08f
        ? StageColours::accentCyan.interpolatedWith(juce::Colours::white, rxLedBrightness * 0.4f)
        : StageColours::border);
    g.fillEllipse(rxX, 68.0f, 10.0f, 10.0f);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText("OSC-RX", static_cast<int>(rxX + 15), 62, 80, 20, juce::Justification::centredLeft, false);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.2f)));
    g.drawText(networkInfoText, pad + 14, 86, 490, 18, juce::Justification::centredLeft, true);
    g.drawText(statusDetail, pad + 510, 86, w - 2 * pad - 524, 18, juce::Justification::centredRight, true);

    // Card 2: Grundeinstellungen (y=118, h=86)
    drawCard(118, 86);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(11.8f)));
    g.drawText("UDP-Port:", pad + 410, 126, 68, 24, juce::Justification::centredRight, false);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.8f)));
    g.drawText(utf8("Standard: 9000  •  Windows-Firewall: UDP-Eingang im privaten Netz erlauben  •  Lokaler Selbsttest (127.0.0.1) bleibt immer erlaubt."),
               pad + 14, 181, w - 2 * pad - 28, 18, juce::Justification::centredLeft, true);

    // Card 3: Sender-IP-Filter (y=210, h=176)
    drawCard(210, 176);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(12.8f).withStyle("Bold")));
    g.drawText(utf8("Sender-IP-Filter (Geräte)"), pad + 14, 218, 230, 24, juce::Justification::centredLeft, false);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.6f).withStyle("Bold")));
    g.drawText("Name", pad + 16, 246, 168, 15, juce::Justification::centredLeft, false);
    g.drawText("Feste IP-Adresse", pad + 196, 246, 188, 15, juce::Justification::centredLeft, false);
    g.drawText("Schnellzugriff", pad + 396, 246, 250, 15, juce::Justification::centredLeft, false);
    g.drawText("Status", pad + 664, 246, 166, 15, juce::Justification::centredLeft, false);

    const juce::String activeFilterIp = OscRemoteServer::normalizeIpAddress(cachedConfig.activeSenderFilterIp);
    for (size_t i = 0; i < kSenderSlotCount; ++i)
    {
        const int ry = 264 + static_cast<int>(i) * 28;
        const juce::String slotIp = OscRemoteServer::normalizeIpAddress(senderSlots[i].ipEditor.getText());

        juce::String badgeText = utf8("—");
        juce::Colour badgeCol = StageColours::textMuted.withAlpha(0.45f);
        if (slotIp.isNotEmpty())
        {
            if (!cachedConfig.ipFilterEnabled)
            {
                badgeText = "Erlaubt (Filter aus)";
                badgeCol = StageColours::accentCyan;
            }
            else if (activeFilterIp.isNotEmpty())
            {
                if (activeFilterIp == slotIp)
                {
                    badgeText = "AKTIV (einziger Sender)";
                    badgeCol = StageColours::startGreen;
                }
                else
                {
                    badgeText = "Gesperrt";
                    badgeCol = StageColours::warningAmber.withAlpha(0.85f);
                }
            }
            else
            {
                badgeText = "Erlaubt (Whitelist)";
                badgeCol = StageColours::accentCyan;
            }
        }

        const auto badgeRect = juce::Rectangle<float>(static_cast<float>(pad + 664), static_cast<float>(ry + 2), 168.0f, 20.0f);
        if (slotIp.isNotEmpty())
        {
            g.setColour(badgeCol.withAlpha(0.14f));
            g.fillRoundedRectangle(badgeRect, 4.0f);
            g.setColour(badgeCol.withAlpha(0.55f));
            g.drawRoundedRectangle(badgeRect, 4.0f, 1.0f);
        }
        g.setColour(badgeCol);
        g.setFont(juce::Font(juce::FontOptions(10.8f).withStyle(slotIp.isNotEmpty() ? "Bold" : "Regular")));
        g.drawText(badgeText, badgeRect.reduced(6.0f, 0.0f), juce::Justification::centredLeft, true);
    }

    // Card 4: BandHelper OSC-Befehle (y=392, h=74)
    drawCard(392, 74);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(12.4f).withStyle("Bold")));
    g.drawText("BandHelper OSC-Befehle", pad + 14, 397, 250, 22, juce::Justification::centredLeft, false);

    if (lastSeenExternalIp.isNotEmpty())
    {
        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(10.8f)));
        g.drawText("Letzte externe IP: " + lastSeenExternalIp, pad + 260, 397, w - 2 * pad - 442, 22, juce::Justification::centredRight, true);
    }

    auto drawCmdMini = [&](int x, int y, int colW, const juce::String& addr, const juce::String& desc)
    {
        g.setColour(StageColours::accentCyan);
        g.setFont(juce::Font(juce::FontOptions(11.0f).withStyle("Bold")));
        g.drawText(addr, x, y, 162, 18, juce::Justification::centredLeft, false);
        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(10.8f)));
        g.drawText(desc, x + 164, y, colW - 164, 18, juce::Justification::centredLeft, true);
    };

    drawCmdMini(pad + 16, 422, 404, "/stageplayer/song",      "String \"" + sampleSongTitle + "\" (Name)");
    drawCmdMini(pad + 16, 441, 404, "/stageplayer/song",      "Int 42  oder  .../song/42 (ID)");
    drawCmdMini(pad + 436, 422, 394, "/stageplayer/startstop", utf8("(kein Arg / Int 1)  •  Start / 5s-Stopp"));
    drawCmdMini(pad + 436, 441, 394, "/stageplayer/havarie",   utf8("(kein Arg / Int 1)  •  Havarie-Mute"));

    // Card 5: Live OSC-In Monitor (y=472, h=176)
    drawCard(472, 176);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(12.4f).withStyle("Bold")));
    g.drawText("Live OSC-In Monitor (letzte Pakete)", pad + 14, 478, 260, 24, juce::Justification::centredLeft, false);

    if (actionNoticeText.isNotEmpty())
    {
        g.setColour(hasErrorState && actionNoticeText == statusHeadline ? StageColours::stopRed : StageColours::accentCyan.brighter(0.2f));
        g.setFont(juce::Font(juce::FontOptions(10.8f)));
        g.drawText(actionNoticeText, pad + 278, 478, w - 2 * pad - 392, 24, juce::Justification::centredRight, true);
    }

    const int logTop = 506;
    const int logH = 132;
    const auto logArea = juce::Rectangle<int>(pad + 12, logTop, w - 2 * pad - 24, logH);
    g.setColour(StageColours::bgMain);
    g.fillRoundedRectangle(logArea.toFloat(), 5.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(logArea.toFloat(), 5.0f, 1.0f);

    if (cachedLog.empty())
    {
        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.6f)));
        g.drawText("Noch keine OSC-Pakete empfangen.", logArea, juce::Justification::centred, false);
    }
    else
    {
        const int rowH = 20;
        const int maxRows = std::max(1, (logArea.getHeight() - 8) / rowH);
        int row = 0;
        for (auto it = cachedLog.rbegin(); it != cachedLog.rend() && row < maxRows; ++it, ++row)
        {
            const int ry = logTop + 4 + row * rowH;
            juce::Colour col = StageColours::textMuted;
            if (it->filteredOut)
                col = StageColours::warningAmber.withAlpha(0.85f);
            else if (it->dryRunBlocked)
                col = StageColours::warningAmber;
            else if (it->matchedAction)
                col = StageColours::startGreen;
            else if (it->resolvedActionText.containsIgnoreCase("nicht gefunden"))
                col = StageColours::stopRed;

            const juce::String who = it->senderName.isNotEmpty()
                ? (it->senderName + " (" + it->senderIp + ")")
                : it->senderIp;

            g.setColour(StageColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(10.6f)));
            g.drawText(formatTimestampHms(it->timestampMs) + " " + who,
                       logArea.getX() + 8, ry, 212, rowH, juce::Justification::centredLeft, true);

            g.setColour(it->filteredOut ? StageColours::textMuted : StageColours::textPrimary);
            g.drawText(it->address + " " + it->argText,
                       logArea.getX() + 224, ry, 290, rowH, juce::Justification::centredLeft, true);

            g.setColour(col);
            const juce::String prefix = it->dryRunBlocked ? "[DRY] " : (it->filteredOut ? "[FILTER] " : "");
            g.drawText(prefix + it->resolvedActionText,
                       logArea.getX() + 518, ry, logArea.getWidth() - 526, rowH, juce::Justification::centredLeft, true);
        }
    }
}

void OscRemoteDialog::show(juce::Component* parent,
                           OscRemoteServer& serverRef,
                           const OscRemoteConfig& initialConfig,
                           const juce::String& currentSongTitle,
                           ApplyCallback onApply)
{
    auto* content = new OscRemoteDialog(serverRef, initialConfig, currentSongTitle, std::move(onApply));
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(content);
    opts.dialogTitle = utf8("StagePlayer Pro – OSC-Fernsteuerung (BandHelper)");
    opts.dialogBackgroundColour = StageColours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.componentToCentreAround = parent;
    opts.launchAsync();
}

} // namespace stage
