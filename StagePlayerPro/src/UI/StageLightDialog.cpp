#include "StageLightDialog.h"

namespace stage
{

StageLightDialog::StageLightDialog(StageLightBridgeClient& bridgeRef,
                                   bool initialEnabled,
                                   const juce::String& initialHost,
                                   int initialPort,
                                   int initialLeadMs,
                                   bool initialAutoStart,
                                   ApplyCallback onApplySettings,
                                   BeatCallbacks beatCallbacks)
    : bridge(bridgeRef),
      applyCallback(std::move(onApplySettings)),
      beatCbs(std::move(beatCallbacks))
{
    enabledToggle.setToggleState(initialEnabled, juce::dontSendNotification);
    enabledToggle.onClick = [this]() { applyConnectionSettings(); };
    addAndMakeVisible(enabledToggle);

    autoStartToggle.setToggleState(initialAutoStart, juce::dontSendNotification);
    autoStartToggle.onClick = [this]() { applyConnectionSettings(); };
    addAndMakeVisible(autoStartToggle);

    hostEditor.setText(initialHost.trim().isEmpty() ? juce::String("127.0.0.1") : initialHost.trim(), false);
    addAndMakeVisible(hostEditor);

    portEditor.setText(juce::String(juce::jlimit(1024, 65535, initialPort)), false);
    portEditor.setInputRestrictions(5, "0123456789");
    portEditor.setJustification(juce::Justification::centred);
    addAndMakeVisible(portEditor);

    leadMsEditor.setText(juce::String(juce::jlimit(0, 60, initialLeadMs)), false);
    leadMsEditor.setInputRestrictions(2, "0123456789");
    leadMsEditor.setJustification(juce::Justification::centred);
    addAndMakeVisible(leadMsEditor);

    applyBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    applyBtn.onClick = [this]() { applyConnectionSettings(); };
    addAndMakeVisible(applyBtn);

    addAndMakeVisible(sceneSelector);

    triggerSceneBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.35f));
    triggerSceneBtn.onClick = [this]()
    {
        const int idx = sceneSelector.getSelectedItemIndex();
        if (idx >= 0 && static_cast<size_t>(idx) < cachedScenes.size())
            bridge.sendTriggerScene(cachedScenes[static_cast<size_t>(idx)].id);
    };
    addAndMakeVisible(triggerSceneBtn);

    pauseLightBtn.onClick = [this]()
    {
        bridge.sendTransportState(false, "", "Pause", 0, 0.0);
    };
    addAndMakeVisible(pauseLightBtn);

    refreshLibBtn.onClick = [this]()
    {
        bridge.requestSceneLibrary();
    };
    addAndMakeVisible(refreshLibBtn);

    analyzeCurrentBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    analyzeCurrentBtn.onClick = [this]()
    {
        if (beatCbs.onAnalyzeCurrent)
            beatActionMsg = beatCbs.onAnalyzeCurrent();
        refreshFromBridge();
    };
    addAndMakeVisible(analyzeCurrentBtn);

    shiftBeatOneBtn.onClick = [this]()
    {
        if (beatCbs.onShiftBeatOne)
            beatActionMsg = beatCbs.onShiftBeatOne();
        refreshFromBridge();
    };
    addAndMakeVisible(shiftBeatOneBtn);

    analyzeAllBtn.onClick = [this]()
    {
        if (!beatCbs.onAnalyzeLibrary)
            return;
        analyzeAllBtn.setEnabled(false);
        beatActionMsg = utf8("Analysiere Bibliothek-Clickspuren...");
        repaint();

        juce::Component::SafePointer<StageLightDialog> safeThis(this);
        beatCbs.onAnalyzeLibrary([safeThis](const juce::String& statusLine)
        {
            juce::MessageManager::callAsync([safeThis, statusLine]()
            {
                if (safeThis == nullptr)
                    return;
                safeThis->beatActionMsg = statusLine;
                if (!statusLine.startsWithIgnoreCase("Laufend"))
                    safeThis->analyzeAllBtn.setEnabled(true);
                safeThis->refreshFromBridge();
            });
        });
    };
    addAndMakeVisible(analyzeAllBtn);

    importMidiCurrentBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.40f));
    importMidiCurrentBtn.onClick = [this]()
    {
        if (beatCbs.onImportMidiCurrent)
            lightActionMsg = beatCbs.onImportMidiCurrent();
        refreshFromBridge();
    };
    addAndMakeVisible(importMidiCurrentBtn);

    importMidiAllBtn.onClick = [this]()
    {
        if (!beatCbs.onImportMidiLibrary)
            return;
        importMidiAllBtn.setEnabled(false);
        lightActionMsg = utf8("Importiere DMXControl-MIDI-Spuren...");
        repaint();

        juce::Component::SafePointer<StageLightDialog> safeThis(this);
        beatCbs.onImportMidiLibrary([safeThis](const juce::String& statusLine)
        {
            juce::MessageManager::callAsync([safeThis, statusLine]()
            {
                if (safeThis == nullptr)
                    return;
                safeThis->lightActionMsg = statusLine;
                if (!statusLine.startsWithIgnoreCase("Laufend"))
                    safeThis->importMidiAllBtn.setEnabled(true);
                safeThis->refreshFromBridge();
            });
        });
    };
    addAndMakeVisible(importMidiAllBtn);

    auditRepertoireBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.35f));
    auditRepertoireBtn.onClick = [this]()
    {
        if (beatCbs.onAuditRepertoire)
            lightActionMsg = beatCbs.onAuditRepertoire();
        refreshFromBridge();
    };
    addAndMakeVisible(auditRepertoireBtn);

    clearLightsBtn.onClick = [this]()
    {
        if (beatCbs.onClearLightsCurrent)
            lightActionMsg = beatCbs.onClearLightsCurrent();
        refreshFromBridge();
    };
    addAndMakeVisible(clearLightsBtn);

    setSize(620, 570);
    refreshFromBridge();
    startTimer(250);
}

StageLightDialog::~StageLightDialog()
{
    stopTimer();
}

void StageLightDialog::applyConnectionSettings()
{
    const bool wantOn = enabledToggle.getToggleState();
    const bool wantAutoStart = autoStartToggle.getToggleState();
    const juce::String host = hostEditor.getText().trim().isEmpty() ? juce::String("127.0.0.1") : hostEditor.getText().trim();
    const int port = juce::jlimit(1024, 65535, portEditor.getText().getIntValue());
    const int leadMs = juce::jlimit(0, 60, leadMsEditor.getText().getIntValue());

    hostEditor.setText(host, false);
    portEditor.setText(juce::String(port), false);
    leadMsEditor.setText(juce::String(leadMs), false);

    if (applyCallback)
        applyCallback(wantOn, host, port, leadMs, wantAutoStart);
    refreshFromBridge();
}

void StageLightDialog::timerCallback()
{
    refreshFromBridge();
}

void StageLightDialog::refreshFromBridge()
{
    const auto st = bridge.getStatus();
    statusConnected = st.connected;
    lastTxCount = st.txCount;
    lastRxCount = st.rxCount;

    if (!st.enabled)
        statusLineText = utf8("Bridge ist deaktiviert.");
    else if (st.connected)
        statusLineText = utf8("Verbunden mit StageLight v") + (st.remoteVersion.isNotEmpty() ? st.remoteVersion : juce::String("?"))
                       + utf8(" · ") + juce::String(st.sceneCount) + utf8(" Szenen geladen");
    else if (bridge.isUsingCachedScenes() && st.sceneCount > 0)
        statusLineText = utf8("Offline · ") + juce::String(st.sceneCount) + utf8(" Szenen aus Cache geladen");
    else
        statusLineText = st.lastError.isNotEmpty() ? st.lastError : utf8("Wartet auf StageLight...");

    if (beatCbs.getSummary)
        beatSummaryText = beatCbs.getSummary();
    else if (st.beatSyncActive)
        beatSummaryText = utf8("BeatMap aktiv: ") + juce::String(st.beatMapBpm, 1) + " BPM (" + juce::String(st.beatMapCount) + " Beats)";
    else
        beatSummaryText = utf8("Keine beats.json für aktuellen Song geladen.");

    if (beatCbs.getLightSummary)
        lightSummaryText = beatCbs.getLightSummary();
    else if (st.lightCueCount > 0)
        lightSummaryText = utf8("lights.json aktiv: ") + juce::String(st.lightCueCount) + " Cues";
    else
        lightSummaryText = utf8("Keine lights.json für aktuellen Song geladen.");

    auto scenes = bridge.getSceneLibrary();
    if (scenes.size() != cachedScenes.size()
        || (!scenes.empty() && !cachedScenes.empty() && scenes.front().id != cachedScenes.front().id))
    {
        const juce::String prevId = (sceneSelector.getSelectedItemIndex() >= 0 &&
                                     static_cast<size_t>(sceneSelector.getSelectedItemIndex()) < cachedScenes.size())
            ? cachedScenes[static_cast<size_t>(sceneSelector.getSelectedItemIndex())].id
            : juce::String();
        cachedScenes = std::move(scenes);
        sceneSelector.clear(juce::dontSendNotification);
        int selIdx = 0;
        for (size_t i = 0; i < cachedScenes.size(); ++i)
        {
            const auto& sc = cachedScenes[i];
            const juce::String label = "[" + sc.category + "] " + sc.name + " (" + sc.id + ")";
            sceneSelector.addItem(label, static_cast<int>(i) + 1);
            if (sc.id == prevId)
                selIdx = static_cast<int>(i);
        }
        if (sceneSelector.getNumItems() > 0)
            sceneSelector.setSelectedItemIndex(selIdx, juce::dontSendNotification);
    }

    repaint();
}

void StageLightDialog::resized()
{
    auto area = getLocalBounds().reduced(18);
    enabledToggle.setBounds(area.removeFromTop(26));
    autoStartToggle.setBounds(area.removeFromTop(26));
    area.removeFromTop(18);

    auto row1 = area.removeFromTop(30);
    hostEditor.setBounds(row1.removeFromLeft(185));
    row1.removeFromLeft(8);
    portEditor.setBounds(row1.removeFromLeft(78));
    row1.removeFromLeft(8);
    leadMsEditor.setBounds(row1.removeFromLeft(76));
    row1.removeFromLeft(10);
    applyBtn.setBounds(row1);

    area.removeFromTop(66);
    auto sceneRow = area.removeFromTop(30);
    sceneSelector.setBounds(sceneRow);
    area.removeFromTop(10);

    auto btnRow = area.removeFromTop(30);
    triggerSceneBtn.setBounds(btnRow.removeFromLeft(155));
    btnRow.removeFromLeft(8);
    pauseLightBtn.setBounds(btnRow.removeFromLeft(160));
    btnRow.removeFromLeft(8);
    refreshLibBtn.setBounds(btnRow);

    area.removeFromTop(64);
    auto beatRow = area.removeFromTop(30);
    analyzeCurrentBtn.setBounds(beatRow.removeFromLeft(185));
    beatRow.removeFromLeft(8);
    shiftBeatOneBtn.setBounds(beatRow.removeFromLeft(105));
    beatRow.removeFromLeft(8);
    analyzeAllBtn.setBounds(beatRow);

    area.removeFromTop(64);
    auto lightRow = area.removeFromTop(30);
    importMidiCurrentBtn.setBounds(lightRow.removeFromLeft(168));
    lightRow.removeFromLeft(6);
    importMidiAllBtn.setBounds(lightRow.removeFromLeft(158));
    lightRow.removeFromLeft(6);
    auditRepertoireBtn.setBounds(lightRow.removeFromLeft(128));
    lightRow.removeFromLeft(6);
    clearLightsBtn.setBounds(lightRow);
}

void StageLightDialog::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgMain);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
    g.drawText("StageLight Host:", hostEditor.getX(), hostEditor.getY() - 18, 185, 16, juce::Justification::centredLeft, false);
    g.drawText("Port:", portEditor.getX(), portEditor.getY() - 18, 78, 16, juce::Justification::centredLeft, false);
    g.drawText("Vorlauf (ms):", leadMsEditor.getX(), leadMsEditor.getY() - 18, 90, 16, juce::Justification::centredLeft, false);

    auto statusCard = juce::Rectangle<int>(18, hostEditor.getBottom() + 12, getWidth() - 36, 44);
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(statusCard.toFloat(), 8.0f);
    g.setColour(statusConnected ? StageColours::startGreen.withAlpha(0.75f) : StageColours::border);
    g.drawRoundedRectangle(statusCard.toFloat(), 8.0f, 1.2f);

    g.setColour(statusConnected ? StageColours::startGreen : StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    g.drawText(statusLineText, statusCard.reduced(12, 4).removeFromTop(20), juce::Justification::centredLeft, true);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f)));
    g.drawText("TX: " + juce::String(lastTxCount) + "  |  RX: " + juce::String(lastRxCount)
               + "  |  Vorlauf: " + leadMsEditor.getText().trim() + " ms"
               + "  |  ws://" + hostEditor.getText().trim() + ":" + portEditor.getText().trim() + "/ws/stageplayer",
               statusCard.reduced(12, 4).removeFromBottom(16), juce::Justification::centredLeft, true);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
    g.drawText(utf8("Geladene StageLight-Szenen (Direkt-Test):"),
               sceneSelector.getX(), sceneSelector.getY() - 18, 360, 16, juce::Justification::centredLeft, false);

    // Sektion: Clickspur-Beat-Analyse (beats.json)
    auto beatCard = juce::Rectangle<int>(18, triggerSceneBtn.getBottom() + 14, getWidth() - 36, 42);
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(beatCard.toFloat(), 8.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(beatCard.toFloat(), 8.0f, 1.0f);

    g.setColour(StageColours::accentCyan);
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle("Bold")));
    g.drawText(beatSummaryText, beatCard.reduced(12, 4).removeFromTop(18), juce::Justification::centredLeft, true);

    const juce::String subMsg = beatActionMsg.isNotEmpty()
        ? beatActionMsg
        : utf8("Analysiert die Clickspur des Songs in beats.json (inkl. Beat-1 & Sprach-Cue-Filter).");
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.3f)));
    g.drawText(subMsg, beatCard.reduced(12, 4).removeFromBottom(16), juce::Justification::centredLeft, true);

    // Sektion: Licht-Timeline (lights.json) & DMXControl-3 MIDI-Import
    auto lightCard = juce::Rectangle<int>(18, analyzeCurrentBtn.getBottom() + 14, getWidth() - 36, 42);
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(lightCard.toFloat(), 8.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(lightCard.toFloat(), 8.0f, 1.0f);

    g.setColour(StageColours::warningAmber);
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle("Bold")));
    g.drawText(lightSummaryText, lightCard.reduced(12, 4).removeFromTop(18), juce::Justification::centredLeft, true);

    const juce::String lightSub = lightActionMsg.isNotEmpty()
        ? lightActionMsg
        : utf8("Wandelt bestehende DMXC3-Licht-MIDI-Cues in lights.json um (.mid bleibt unverändert).");
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.3f)));
    g.drawText(lightSub, lightCard.reduced(12, 4).removeFromBottom(16), juce::Justification::centredLeft, true);
}

void StageLightDialog::show(juce::Component* parent,
                            StageLightBridgeClient& bridgeRef,
                            bool initialEnabled,
                            const juce::String& initialHost,
                            int initialPort,
                            int initialLeadMs,
                            bool initialAutoStart,
                            ApplyCallback onApplySettings,
                            BeatCallbacks beatCallbacks)
{
    auto* content = new StageLightDialog(bridgeRef,
                                         initialEnabled,
                                         initialHost,
                                         initialPort,
                                         initialLeadMs,
                                         initialAutoStart,
                                         std::move(onApplySettings),
                                         std::move(beatCallbacks));

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(content);
    opts.dialogTitle = utf8("StagePlayer Pro – StageLight & Click-Sync");
    opts.dialogBackgroundColour = StageColours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.componentToCentreAround = parent;
    opts.launchAsync();
}

} // namespace stage
