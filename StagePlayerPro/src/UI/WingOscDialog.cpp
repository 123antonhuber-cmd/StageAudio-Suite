#include "WingOscDialog.h"

namespace stage
{

WingOscDialog::WingOscDialog(WingOscClient& clientRef,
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
                             Callbacks callbacks)
    : client(clientRef),
      applyCallback(std::move(onApplySettings)),
      cbs(std::move(callbacks))
{
    enabledToggle.setToggleState(initialEnabled, juce::dontSendNotification);
    enabledToggle.onClick = [this]() { applySettings(); };
    addAndMakeVisible(enabledToggle);

    hostEditor.setText(initialHost.trim().isEmpty() ? juce::String("192.168.1.50") : initialHost.trim(), false);
    addAndMakeVisible(hostEditor);

    portEditor.setText(juce::String(juce::jlimit(1024, 65535, initialPort)), false);
    portEditor.setInputRestrictions(5, "0123456789");
    portEditor.setJustification(juce::Justification::centred);
    addAndMakeVisible(portEditor);

    discoverBtn.onClick = [this]()
    {
        const auto found = WingOscClient::discoverWingConsoles(700);
        if (found.empty())
        {
            actionMsgText = utf8("Kein Behringer WING per Broadcast (UDP 2222) gefunden — IP bitte manuell prüfen.");
        }
        else
        {
            hostEditor.setText(found.front().ip, false);
            applySettings();

            juce::String extra;
            const auto details = client.scanFxSlotDetails();
            for (const auto& d : details)
            {
                if (d.isDelay)
                {
                    fxSlotSelector.setSelectedId(d.slot, juce::dontSendNotification);
                    delayParamEditor.setText(d.recommendedDelayParam, false);
                    applySettings();
                    extra = " | Delay: FX " + juce::String(d.slot) + " (" + d.model + ") -> /fx/"
                          + juce::String(d.slot) + "/" + d.recommendedDelayParam;
                    break;
                }
            }
            actionMsgText = utf8("Gefunden: ") + found.front().name + " (" + found.front().model + ") @ "
                          + found.front().ip + extra;
        }
        refreshFromClient();
    };
    addAndMakeVisible(discoverBtn);

    applyBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    applyBtn.onClick = [this]() { applySettings(); };
    addAndMakeVisible(applyBtn);

    for (int s = 1; s <= 16; ++s)
        fxSlotSelector.addItem("FX Slot " + juce::String(s), s);
    fxSlotSelector.setSelectedId(juce::jlimit(1, 16, initialDelayFxSlot), juce::dontSendNotification);
    fxSlotSelector.onChange = [this]() { applySettings(); };
    addAndMakeVisible(fxSlotSelector);

    delayParamEditor.setText(initialDelayParam.trim().isEmpty() ? juce::String("time") : initialDelayParam.trim(), false);
    delayParamEditor.setJustification(juce::Justification::centred);
    addAndMakeVisible(delayParamEditor);

    boostDbEditor.setText(juce::String(juce::jlimit(0.5f, 12.0f, initialBusBoostDb), 1), false);
    boostDbEditor.setInputRestrictions(5, "0123456789.");
    boostDbEditor.setJustification(juce::Justification::centred);
    addAndMakeVisible(boostDbEditor);

    scanFxBtn.onClick = [this]()
    {
        applySettings();
        const auto details = client.scanFxSlotDetails();
        if (details.empty())
        {
            actionMsgText = utf8("Keine aktiven FX-Slots auf /fx/1..16/mdl gefunden — WING erreichbar?");
        }
        else
        {
            juce::StringArray parts;
            const WingFxSlotInfo* foundDelay = nullptr;
            for (const auto& d : details)
            {
                parts.add("FX " + juce::String(d.slot) + ": " + d.model);
                if (foundDelay == nullptr && d.isDelay)
                    foundDelay = &d;
            }
            const juce::String activeSummary = parts.joinIntoString(", ");
            if (foundDelay != nullptr)
            {
                fxSlotSelector.setSelectedId(foundDelay->slot, juce::dontSendNotification);
                delayParamEditor.setText(foundDelay->recommendedDelayParam, false);
                applySettings();
                actionMsgText = utf8("Delay erkannt: FX ") + juce::String(foundDelay->slot)
                              + " (" + foundDelay->model + ") -> /fx/" + juce::String(foundDelay->slot)
                              + "/" + foundDelay->recommendedDelayParam + " | " + activeSummary;
            }
            else
            {
                actionMsgText = utf8("Kein Delay erkannt. Aktiv: ") + activeSummary;
            }
        }
        refreshFromClient();
    };
    addAndMakeVisible(scanFxBtn);

    noteDivSelector.addItem("1/4 Note (Standard)", 1);
    noteDivSelector.addItem("1/8 Note (Doppelt)", 2);
    noteDivSelector.addItem("1/8. (Punktiert)", 3);
    noteDivSelector.addItem("3/8. (Langsam punktiert)", 4);
    noteDivSelector.addItem("Aus (Kein Delay-Sync)", 5);
    const juce::String curDiv = cbs.getCurrentNoteDivision ? cbs.getCurrentNoteDivision() : juce::String("1/4");
    int divId = 1;
    if (curDiv == "1/8") divId = 2;
    else if (curDiv == "1/8d" || curDiv == "1/8.") divId = 3;
    else if (curDiv == "3/8d" || curDiv == "3/8.") divId = 4;
    else if (curDiv == "off" || curDiv == "aus") divId = 5;
    noteDivSelector.setSelectedId(divId, juce::dontSendNotification);
    noteDivSelector.onChange = [this]()
    {
        if (!cbs.onChangeNoteDivision)
            return;
        const int sel = noteDivSelector.getSelectedId();
        juce::String val = "1/4";
        if (sel == 2) val = "1/8";
        else if (sel == 3) val = "1/8d";
        else if (sel == 4) val = "3/8d";
        else if (sel == 5) val = "off";
        actionMsgText = cbs.onChangeNoteDivision(val);
        refreshFromClient();
    };
    addAndMakeVisible(noteDivSelector);

    testDelayBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.35f));
    testDelayBtn.onClick = [this]()
    {
        applySettings();
        if (cbs.onTestDelayNow)
            actionMsgText = cbs.onTestDelayNow();
        refreshFromClient();
    };
    addAndMakeVisible(testDelayBtn);

    toggleMg1Btn.onClick = [this]()
    {
        applySettings();
        bool newState = false;
        client.toggleMuteGroup(1, &newState);
        actionMsgText = client.getStatus().lastMessage;
        refreshFromClient();
    };
    addAndMakeVisible(toggleMg1Btn);

    toggleMg2Btn.onClick = [this]()
    {
        applySettings();
        bool newState = false;
        client.toggleMuteGroup(2, &newState);
        actionMsgText = client.getStatus().lastMessage;
        refreshFromClient();
    };
    addAndMakeVisible(toggleMg2Btn);

    toggleBoostBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.40f));
    toggleBoostBtn.onClick = [this]()
    {
        applySettings();
        bool newState = false;
        client.toggleBus1415Boost(&newState);
        actionMsgText = client.getStatus().lastMessage;
        refreshFromClient();
    };
    addAndMakeVisible(toggleBoostBtn);

    importCurrentBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    importCurrentBtn.onClick = [this]()
    {
        if (cbs.onImportFxMidiCurrent)
            actionMsgText = cbs.onImportFxMidiCurrent();
        refreshFromClient();
    };
    addAndMakeVisible(importCurrentBtn);

    importAllBtn.onClick = [this]()
    {
        if (!cbs.onImportFxMidiLibrary)
            return;
        importAllBtn.setEnabled(false);
        actionMsgText = utf8("Importiere FX-MIDI-Spuren (Ch 7 Note 1/3/5)...");
        repaint();

        juce::Component::SafePointer<WingOscDialog> safeThis(this);
        cbs.onImportFxMidiLibrary([safeThis](const juce::String& statusLine)
        {
            juce::MessageManager::callAsync([safeThis, statusLine]()
            {
                if (safeThis == nullptr)
                    return;
                safeThis->actionMsgText = statusLine;
                if (!statusLine.startsWithIgnoreCase("Laufend"))
                    safeThis->importAllBtn.setEnabled(true);
                safeThis->refreshFromClient();
            });
        });
    };
    addAndMakeVisible(importAllBtn);

    clearWingBtn.onClick = [this]()
    {
        if (cbs.onClearWingCurrent)
            actionMsgText = cbs.onClearWingCurrent();
        refreshFromClient();
    };
    addAndMakeVisible(clearWingBtn);

    micBoostAutoToggle.setToggleState(initialMicBoostAuto, juce::dontSendNotification);
    micBoostAutoToggle.onClick = [this]() { applySettings(); };
    addAndMakeVisible(micBoostAutoToggle);

    micBoostDbEditor.setText(juce::String(juce::jlimit(0.5f, 10.0f, initialMicBoostDb), 1), false);
    micBoostDbEditor.setInputRestrictions(5, "0123456789.");
    micBoostDbEditor.setJustification(juce::Justification::centred);
    addAndMakeVisible(micBoostDbEditor);

    for (size_t i = 0; i < micChannelSelectors.size(); ++i)
    {
        auto& box = micChannelSelectors[i];
        box.addItem("Aus", 1);
        for (int ch = 1; ch <= 40; ++ch)
            box.addItem("CH " + juce::String(ch), ch + 1);
        const int initialCh = juce::jlimit(0, 40, initialMicBoostChannels[i]);
        box.setSelectedId(initialCh + 1, juce::dontSendNotification);
        box.onChange = [this]() { applySettings(); };
        addAndMakeVisible(box);
    }

    scanChannelsBtn.onClick = [this]()
    {
        applySettings();
        const auto channels = client.scanChannelNames(40);
        if (channels.empty())
        {
            actionMsgText = utf8("Keine Kanalnamen vom WING empfangen — IP/Verbindung prüfen.");
        }
        else
        {
            for (auto& box : micChannelSelectors)
            {
                const int prevId = box.getSelectedId();
                for (const auto& info : channels)
                {
                    if (info.channel >= 1 && info.channel <= 40)
                    {
                        const juce::String label = info.name.isNotEmpty()
                            ? ("CH " + juce::String(info.channel) + utf8(" – ") + info.name)
                            : ("CH " + juce::String(info.channel));
                        box.changeItemText(info.channel + 1, label);
                    }
                }
                box.setSelectedId(prevId, juce::dontSendNotification);
            }
            actionMsgText = utf8("Kanalnamen vom WING geladen (") + juce::String(static_cast<int>(channels.size())) + utf8(" Kanäle).");
        }
        refreshFromClient();
    };
    addAndMakeVisible(scanChannelsBtn);

    toggleMicBoostBtn.onClick = [this]()
    {
        applySettings();
        bool newState = false;
        client.toggleMicBoost(&newState);
        actionMsgText = client.getStatus().lastMessage;
        refreshFromClient();
    };
    addAndMakeVisible(toggleMicBoostBtn);

    resetMicBoostBtn.onClick = [this]()
    {
        client.resetMicBoostStateWithoutMovingFaders();
        actionMsgText = client.getStatus().lastMessage;
        refreshFromClient();
    };
    addAndMakeVisible(resetMicBoostBtn);

    setSize(650, 600);
    refreshFromClient();
    startTimer(250);
}

WingOscDialog::~WingOscDialog()
{
    stopTimer();
}

void WingOscDialog::applySettings()
{
    const bool en = enabledToggle.getToggleState();
    const juce::String host = hostEditor.getText().trim().isEmpty() ? juce::String("192.168.1.50") : hostEditor.getText().trim();
    const int port = juce::jlimit(1024, 65535, portEditor.getText().getIntValue());
    const int fxSlot = juce::jlimit(1, 16, fxSlotSelector.getSelectedId());
    const juce::String dParam = delayParamEditor.getText().trim().isEmpty() ? juce::String("time") : delayParamEditor.getText().trim();
    const float boostDb = juce::jlimit(0.5f, 12.0f, boostDbEditor.getText().getFloatValue());
    const bool micAuto = micBoostAutoToggle.getToggleState();
    const float micBoostDb = juce::jlimit(0.5f, 10.0f, micBoostDbEditor.getText().getFloatValue());
    std::array<int, 4> micChannels { 0, 0, 0, 0 };
    for (size_t i = 0; i < micChannelSelectors.size(); ++i)
        micChannels[i] = juce::jlimit(0, 40, micChannelSelectors[i].getSelectedId() - 1);

    hostEditor.setText(host, false);
    portEditor.setText(juce::String(port), false);
    delayParamEditor.setText(dParam, false);
    boostDbEditor.setText(juce::String(boostDb, 1), false);
    micBoostDbEditor.setText(juce::String(micBoostDb, 1), false);

    if (applyCallback)
        applyCallback(en, host, port, fxSlot, dParam, boostDb, micAuto, micBoostDb, micChannels);
    refreshFromClient();
}

void WingOscDialog::timerCallback()
{
    refreshFromClient();
}

void WingOscDialog::refreshFromClient()
{
    const auto st = client.getStatus();
    wingEnabledState = st.enabled;
    mg1State = st.mg1Muted;
    mg2State = st.mg2Muted;
    boostState = st.boostActive;
    micBoostState = st.micBoostActive;
    micBoostErrorState = st.micBoostError;

    toggleMicBoostBtn.setButtonText(st.micBoostActive ? "Ansage -> Normal" : "Normal -> Ansage");
    toggleMicBoostBtn.setColour(juce::TextButton::buttonColourId,
                                st.micBoostError ? StageColours::stopRed.darker(0.15f)
                                                 : (st.micBoostActive ? StageColours::warningAmber.darker(0.25f)
                                                                      : StageColours::startGreen.darker(0.35f)));

    statusHeaderText = st.enabled
        ? ("WING OSC aktiv -> " + st.host + ":" + juce::String(st.port) + " | Delay-Pfad: " + client.getDelayOscPath())
        : "WING OSC deaktiviert (Checkbox aktivieren)";

    statusDetailText = "TX: " + juce::String(st.txCount)
                     + "  |  RX: " + juce::String(st.rxCount)
                     + "  |  MG1 FX: " + (st.mg1Muted ? "MUTED" : "AN")
                     + "  |  MG2 Drums: " + (st.mg2Muted ? "MUTED" : "AN")
                     + "  |  Mic-Boost: " + (st.micBoostError ? juce::String("FEHLER")
                                                              : (st.micBoostActive ? ("ANSAGE +" + juce::String(st.micBoostDb, 1) + " dB")
                                                                                   : juce::String("Normal")))
                     + (st.lastDelayMs > 0.0 ? ("  |  Delay: " + juce::String(st.lastDelayMs, 1) + " ms") : juce::String());

    songSummaryText = cbs.getWingSongSummary ? cbs.getWingSongSummary() : juce::String("Kein Song geladen.");
    repaint();
}

void WingOscDialog::resized()
{
    auto area = getLocalBounds().reduced(18);
    enabledToggle.setBounds(area.removeFromTop(28));
    area.removeFromTop(18);

    auto row1 = area.removeFromTop(30);
    hostEditor.setBounds(row1.removeFromLeft(195));
    row1.removeFromLeft(8);
    portEditor.setBounds(row1.removeFromLeft(78));
    row1.removeFromLeft(8);
    discoverBtn.setBounds(row1.removeFromLeft(130));
    row1.removeFromLeft(8);
    applyBtn.setBounds(row1);

    area.removeFromTop(68);
    auto fxRow = area.removeFromTop(30);
    fxSlotSelector.setBounds(fxRow.removeFromLeft(135));
    fxRow.removeFromLeft(8);
    delayParamEditor.setBounds(fxRow.removeFromLeft(145));
    fxRow.removeFromLeft(8);
    boostDbEditor.setBounds(fxRow.removeFromLeft(76));
    fxRow.removeFromLeft(8);
    scanFxBtn.setBounds(fxRow);

    area.removeFromTop(24);
    auto divRow = area.removeFromTop(30);
    noteDivSelector.setBounds(divRow.removeFromLeft(370));
    divRow.removeFromLeft(10);
    testDelayBtn.setBounds(divRow);

    area.removeFromTop(20);
    auto liveRow = area.removeFromTop(32);
    toggleMg1Btn.setBounds(liveRow.removeFromLeft(180));
    liveRow.removeFromLeft(8);
    toggleMg2Btn.setBounds(liveRow.removeFromLeft(190));
    liveRow.removeFromLeft(8);
    toggleBoostBtn.setBounds(liveRow);

    area.removeFromTop(66);
    auto impRow = area.removeFromTop(30);
    importCurrentBtn.setBounds(impRow.removeFromLeft(190));
    impRow.removeFromLeft(8);
    importAllBtn.setBounds(impRow.removeFromLeft(225));
    impRow.removeFromLeft(8);
    clearWingBtn.setBounds(impRow);

    area.removeFromTop(36);
    auto micTopRow = area.removeFromTop(30);
    micBoostAutoToggle.setBounds(micTopRow.removeFromLeft(385));
    micTopRow.removeFromLeft(8);
    micBoostDbEditor.setBounds(micTopRow.removeFromLeft(74));
    micTopRow.removeFromLeft(8);
    scanChannelsBtn.setBounds(micTopRow);

    area.removeFromTop(22);
    auto micChRow = area.removeFromTop(30);
    const int chBoxW = (micChRow.getWidth() - 24) / 4;
    for (size_t i = 0; i < micChannelSelectors.size(); ++i)
    {
        micChannelSelectors[i].setBounds(micChRow.removeFromLeft(chBoxW));
        if (i + 1 < micChannelSelectors.size())
            micChRow.removeFromLeft(8);
    }

    area.removeFromTop(12);
    auto micActRow = area.removeFromTop(32);
    toggleMicBoostBtn.setBounds(micActRow.removeFromLeft(205));
    micActRow.removeFromLeft(8);
    resetMicBoostBtn.setBounds(micActRow.removeFromLeft(135));
}

void WingOscDialog::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgMain);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
    g.drawText("WING Rack IP:", hostEditor.getX(), hostEditor.getY() - 17, 195, 16, juce::Justification::centredLeft, false);
    g.drawText("OSC Port:", portEditor.getX(), portEditor.getY() - 17, 78, 16, juce::Justification::centredLeft, false);

    auto statusCard = juce::Rectangle<int>(18, hostEditor.getBottom() + 12, getWidth() - 36, 44);
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(statusCard.toFloat(), 8.0f);
    g.setColour(wingEnabledState ? StageColours::accentCyan.withAlpha(0.75f) : StageColours::border);
    g.drawRoundedRectangle(statusCard.toFloat(), 8.0f, 1.2f);

    g.setColour(wingEnabledState ? StageColours::accentCyan : StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(12.6f).withStyle("Bold")));
    g.drawText(statusHeaderText, statusCard.reduced(12, 4).removeFromTop(18), juce::Justification::centredLeft, true);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.2f)));
    g.drawText(statusDetailText, statusCard.reduced(12, 4).removeFromBottom(16), juce::Justification::centredLeft, true);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
    g.drawText("Delay FX-Slot:", fxSlotSelector.getX(), fxSlotSelector.getY() - 17, 135, 16, juce::Justification::centredLeft, false);
    g.drawText("Delay Param / Pfad:", delayParamEditor.getX(), delayParamEditor.getY() - 17, 145, 16, juce::Justification::centredLeft, false);
    g.drawText("Boost (dB):", boostDbEditor.getX(), boostDbEditor.getY() - 17, 80, 16, juce::Justification::centredLeft, false);

    g.drawText("Song Delay-Notenwert (aus beats.json):", noteDivSelector.getX(), noteDivSelector.getY() - 17, 360, 16, juce::Justification::centredLeft, false);

    auto songCard = juce::Rectangle<int>(18, toggleMg1Btn.getBottom() + 14, getWidth() - 36, 44);
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(songCard.toFloat(), 8.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(songCard.toFloat(), 8.0f, 1.0f);

    g.setColour(StageColours::warningAmber);
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle("Bold")));
    g.drawText(songSummaryText, songCard.reduced(12, 4).removeFromTop(18), juce::Justification::centredLeft, true);

    const juce::String subMsg = actionMsgText.isNotEmpty()
        ? actionMsgText
        : utf8("FX-MIDI Import: Ch7 Note 1 = MG1 FX | Note 3 = MG2 Drums | Note 5 = +4dB Bus 14+15.");
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.2f)));
    g.drawText(subMsg, songCard.reduced(12, 4).removeFromBottom(16), juce::Justification::centredLeft, true);

    const int sepY = importCurrentBtn.getBottom() + 12;
    g.setColour(StageColours::border);
    g.drawLine(18.0f, static_cast<float>(sepY), static_cast<float>(getWidth() - 18), static_cast<float>(sepY), 1.0f);

    g.setColour(StageColours::accentCyan);
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle("Bold")));
    g.drawText(utf8("Ansage-Boost (Mikrofone – bis zu 4 Kanäle)"),
               18, sepY + 4, 380, 18, juce::Justification::centredLeft, false);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
    g.drawText("Boost (dB):", micBoostDbEditor.getX(), micBoostDbEditor.getY() - 17, 90, 16, juce::Justification::centredLeft, false);

    for (size_t i = 0; i < micChannelSelectors.size(); ++i)
    {
        g.drawText("Kanal " + juce::String(static_cast<int>(i + 1)) + ":",
                   micChannelSelectors[i].getX(),
                   micChannelSelectors[i].getY() - 17,
                   micChannelSelectors[i].getWidth(),
                   16,
                   juce::Justification::centredLeft,
                   false);
    }

    const int statusX = resetMicBoostBtn.getRight() + 12;
    const auto micStatusRect = juce::Rectangle<int>(statusX, toggleMicBoostBtn.getY(), getWidth() - 18 - statusX, toggleMicBoostBtn.getHeight());
    g.setColour(micBoostErrorState ? StageColours::stopRed : (micBoostState ? StageColours::warningAmber : StageColours::textMuted));
    g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
    const juce::String micStatusLabel = micBoostErrorState
        ? client.getStatus().micBoostLastError
        : (micBoostState ? utf8("Aktiv: Ansage-Pegel (") + client.getMicBoostChannelsSummary() + ")"
                         : utf8("Normal-Pegel (") + client.getMicBoostChannelsSummary() + ")");
    g.drawText(micStatusLabel, micStatusRect, juce::Justification::centredLeft, true);
}

void WingOscDialog::show(juce::Component* parent,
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
                         Callbacks callbacks)
{
    auto* content = new WingOscDialog(clientRef,
                                      initialEnabled,
                                      initialHost,
                                      initialPort,
                                      initialDelayFxSlot,
                                      initialDelayParam,
                                      initialBusBoostDb,
                                      initialMicBoostAuto,
                                      initialMicBoostDb,
                                      initialMicBoostChannels,
                                      std::move(onApplySettings),
                                      std::move(callbacks));
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(content);
    opts.dialogTitle = utf8("StagePlayer Pro – Behringer WING Rack (Direct OSC)");
    opts.dialogBackgroundColour = StageColours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.componentToCentreAround = parent;
    opts.launchAsync();
}

} // namespace stage
