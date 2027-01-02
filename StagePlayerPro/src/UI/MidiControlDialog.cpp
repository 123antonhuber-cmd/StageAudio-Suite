#include "MidiControlDialog.h"

namespace stage
{

MidiControlContent::MidiControlContent(MidiRemoteController& controllerRef,
                                       SongLibraryManager& libraryRef,
                                       const juce::String& activeSongFolderName,
                                       std::function<void()> onConfigModifiedCallback)
    : controller(controllerRef),
      library(libraryRef),
      currentSongFolder(activeSongFolderName),
      onConfigModified(std::move(onConfigModifiedCallback))
{
    inputPortBox.onChange = [this]()
    {
        if (suppressCallbacks) return;
        pushUiSettingsToController();
    };
    addAndMakeVisible(inputPortBox);

    songSelectPortBox.onChange = [this]()
    {
        if (suppressCallbacks) return;
        pushUiSettingsToController();
    };
    addAndMakeVisible(songSelectPortBox);

    refreshPortsBtn.onClick = [this]() { rebuildInputPortChoices(); };
    addAndMakeVisible(refreshPortsBtn);

    const std::array<std::pair<MidiLearnTarget, juce::String>, 6> defs {{
        { MidiLearnTarget::StartStopToggle,    utf8("Start / Stopp 1 (Drums / Transport)") },
        { MidiLearnTarget::StartStopToggle2,   utf8("Start / Stopp 2 (BandHelper / CC, PC)") },
        { MidiLearnTarget::HavarieMuteToggle,  utf8("Havarie / Playback Mute-Toggle") },
        { MidiLearnTarget::PrevSong,           utf8("Vorheriger Song") },
        { MidiLearnTarget::NextSong,           utf8("Nächster Song") },
        { MidiLearnTarget::CurrentSongTrigger, utf8("Individueller Trigger (aktueller Song)") }
    }};

    for (size_t i = 0; i < learnRows.size(); ++i)
    {
        auto& r = learnRows[i];
        r.target = defs[i].first;
        r.title  = defs[i].second;

        r.valueLabel.setJustificationType(juce::Justification::centredLeft);
        r.valueLabel.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
        addAndMakeVisible(r.valueLabel);

        r.learnBtn.onClick = [this, i]()
        {
            const auto t = learnRows[i].target;
            if (controller.getArmedLearnTarget() == t)
                controller.cancelMidiLearn();
            else
                controller.armMidiLearn(t);
            refreshFromState();
        };
        addAndMakeVisible(r.learnBtn);

        r.clearBtn.setColour(juce::TextButton::textColourOffId, StageColours::stopRed);
        r.clearBtn.onClick = [this, i]()
        {
            const auto target = learnRows[i].target;
            const auto label  = learnRows[i].title;
            auto* aw = new juce::AlertWindow(
                utf8("MIDI-Zuweisung löschen?"),
                utf8("Möchtest du die gelernte MIDI-Zuweisung für \"") + label + utf8("\" wirklich löschen?"),
                juce::MessageBoxIconType::WarningIcon,
                this);
            aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
            aw->addButton(utf8("Löschen"), 1);

            aw->enterModalState(true, juce::ModalCallbackFunction::create([this, target](int res)
            {
                if (res == 1)
                {
                    clearTriggerForTarget(target);
                    refreshFromState();
                    if (onConfigModified) onConfigModified();
                }
            }), true);
        };
        addAndMakeVisible(r.clearBtn);
    }

    startStopCcOnlyToggle.setColour(juce::ToggleButton::textColourId, StageColours::textPrimary);
    startStopCcOnlyToggle.setColour(juce::ToggleButton::tickColourId, StageColours::accentCyan);
    startStopCcOnlyToggle.setTooltip(utf8("Wenn aktiv, akzeptieren Start/Stopp 1 & 2 sowohl beim MIDI Learn als auch im Live-Betrieb ausschließlich MIDI Control Change (CC)-Befehle. Noten und Program Changes werden ignoriert."));
    startStopCcOnlyToggle.onClick = [this]() { if (!suppressCallbacks) pushUiSettingsToController(); };
    addAndMakeVisible(startStopCcOnlyToggle);

    // Globales >128-Song-Auswahl-Schema ohne Kanalwechsel
    songModeBox.addItem(utf8("MIDI CC + Bank-CC (>128 Songs auf 1 Kanal)"),   1 + static_cast<int>(GlobalSongSelectMode::CcWithBank));
    songModeBox.addItem(utf8("MIDI Note + Bank-CC (>128 Songs auf 1 Kanal)"), 1 + static_cast<int>(GlobalSongSelectMode::NoteWithBank));
    songModeBox.addItem(utf8("Program Change + Bank Select (CC #0/#32)"),     1 + static_cast<int>(GlobalSongSelectMode::ProgramChangeWithBank));
    songModeBox.addItem(utf8("Aus (nur individuelle Song-Trigger)"),          1 + static_cast<int>(GlobalSongSelectMode::Off));
    songModeBox.onChange = [this]() { if (!suppressCallbacks) pushUiSettingsToController(); };
    addAndMakeVisible(songModeBox);

    songChannelBox.addItem(utf8("Alle Kanäle"), 1);
    for (int ch = 1; ch <= 16; ++ch)
        songChannelBox.addItem("Kanal " + juce::String(ch), ch + 1);
    songChannelBox.onChange = [this]() { if (!suppressCallbacks) pushUiSettingsToController(); };
    addAndMakeVisible(songChannelBox);

    for (int cc = 0; cc <= 127; ++cc)
    {
        bankCcBox.addItem("Bank-CC #" + juce::String(cc), cc + 1);
        songCcBox.addItem("Song-CC #" + juce::String(cc), cc + 1);
    }
    bankCcBox.onChange = [this]() { if (!suppressCallbacks) pushUiSettingsToController(); };
    songCcBox.onChange = [this]() { if (!suppressCallbacks) pushUiSettingsToController(); };
    addAndMakeVisible(bankCcBox);
    addAndMakeVisible(songCcBox);

    targetListBox.addItem("Ziel: Gesamtbibliothek (1..130+)", 1);
    targetListBox.addItem("Ziel: Aktive Playlist / Setlist",  2);
    targetListBox.onChange = [this]() { if (!suppressCallbacks) pushUiSettingsToController(); };
    addAndMakeVisible(targetListBox);

    rebuildInputPortChoices();
    refreshFromState();

    startTimerHz(25);
    setSize(790, 634);
}

MidiControlContent::~MidiControlContent()
{
    stopTimer();
    controller.cancelMidiLearn();
}

void MidiControlContent::rebuildInputPortChoices()
{
    juce::ScopedValueSetter<bool> guard(suppressCallbacks, true);

    const auto cfg = controller.getConfig();
    const auto ports = controller.getAvailableInputPorts();

    // 1. Transport / Steuerung MIDI-Port
    inputPortBox.clear(juce::dontSendNotification);
    inputPortIds.clear();

    int selIdx = 0;
    int idCounter = 1;
    for (const auto& p : ports)
    {
        inputPortBox.addItem(p.displayName, idCounter++);
        inputPortIds.push_back(p.identifier);
        if (p.identifier == cfg.midiInputPortId)
            selIdx = static_cast<int>(inputPortIds.size()) - 1;
    }

    if (cfg.midiInputPortId.isNotEmpty() && selIdx == 0)
    {
        inputPortBox.addItem("[Nicht verbunden] " + cfg.midiInputPortId, idCounter++);
        inputPortIds.push_back(cfg.midiInputPortId);
        selIdx = static_cast<int>(inputPortIds.size()) - 1;
    }
    inputPortBox.setSelectedItemIndex(selIdx, juce::dontSendNotification);

    // 2. Separater MIDI-Port für Song-Auswahl (BandHelper / PC / CC)
    songSelectPortBox.clear(juce::dontSendNotification);
    songSelectPortIds.clear();

    int songSelIdx = 0;
    int sIdCounter = 1;
    songSelectPortBox.addItem(utf8("Wie Transport-Port (selbe Schnittstelle)"), sIdCounter++);
    songSelectPortIds.push_back("*SAME*");

    for (const auto& p : ports)
    {
        songSelectPortBox.addItem(p.displayName, sIdCounter++);
        songSelectPortIds.push_back(p.identifier);
        if (p.identifier == cfg.songSelectInputPortId)
            songSelIdx = static_cast<int>(songSelectPortIds.size()) - 1;
    }

    if (cfg.songSelectInputPortId.isNotEmpty() && cfg.songSelectInputPortId != "*SAME*" && songSelIdx == 0)
    {
        songSelectPortBox.addItem("[Nicht verbunden] " + cfg.songSelectInputPortId, sIdCounter++);
        songSelectPortIds.push_back(cfg.songSelectInputPortId);
        songSelIdx = static_cast<int>(songSelectPortIds.size()) - 1;
    }
    songSelectPortBox.setSelectedItemIndex(songSelIdx, juce::dontSendNotification);
}

void MidiControlContent::clearTriggerForTarget(MidiLearnTarget target)
{
    if (target == MidiLearnTarget::CurrentSongTrigger)
    {
        if (currentSongFolder.isNotEmpty())
        {
            auto s = library.getSettingsForSong(currentSongFolder);
            s.customMidiTrigger.clear();
            library.setSettingsForSong(currentSongFolder, s);
        }
        return;
    }

    auto cfg = controller.getConfig();
    switch (target)
    {
        case MidiLearnTarget::StartStopToggle:   cfg.toggleTrigger.clear(); break;
        case MidiLearnTarget::StartStopToggle2:  cfg.toggleTrigger2.clear(); break;
        case MidiLearnTarget::HavarieMuteToggle: cfg.havarieMuteTrigger.clear(); break;
        case MidiLearnTarget::PrevSong:          cfg.prevSongTrigger.clear(); break;
        case MidiLearnTarget::NextSong:          cfg.nextSongTrigger.clear(); break;
        default: break;
    }
    controller.applyConfig(cfg);
}

void MidiControlContent::pushUiSettingsToController()
{
    auto cfg = controller.getConfig();

    const int portIdx = inputPortBox.getSelectedItemIndex();
    if (portIdx >= 0 && static_cast<size_t>(portIdx) < inputPortIds.size())
        cfg.midiInputPortId = inputPortIds[static_cast<size_t>(portIdx)];

    const int songPortIdx = songSelectPortBox.getSelectedItemIndex();
    if (songPortIdx >= 0 && static_cast<size_t>(songPortIdx) < songSelectPortIds.size())
        cfg.songSelectInputPortId = songSelectPortIds[static_cast<size_t>(songPortIdx)];

    cfg.songSelectMode    = static_cast<GlobalSongSelectMode>(juce::jlimit(0, 3, songModeBox.getSelectedId() - 1));
    cfg.songSelectChannel = juce::jlimit(0, 16, songChannelBox.getSelectedId() - 1);
    cfg.bankSelectCcNumber = juce::jlimit(0, 127, bankCcBox.getSelectedId() - 1);
    cfg.songSelectCcNumber = juce::jlimit(0, 127, songCcBox.getSelectedId() - 1);
    cfg.songSelectTargetsActivePlaylist = (targetListBox.getSelectedId() == 2);
    cfg.startStopCcOnly = startStopCcOnlyToggle.getToggleState();

    controller.applyConfig(cfg);
    refreshFromState();
    if (onConfigModified)
        onConfigModified();
}

void MidiControlContent::refreshFromState()
{
    juce::ScopedValueSetter<bool> guard(suppressCallbacks, true);

    const auto cfg = controller.getConfig();
    const auto armed = controller.getArmedLearnTarget();

    MidiTriggerBinding currentSongTrig;
    if (currentSongFolder.isNotEmpty())
        currentSongTrig = library.getSettingsForSong(currentSongFolder).customMidiTrigger;

    const std::array<MidiTriggerBinding, 6> bindings {{
        cfg.toggleTrigger,
        cfg.toggleTrigger2,
        cfg.havarieMuteTrigger,
        cfg.prevSongTrigger,
        cfg.nextSongTrigger,
        currentSongTrig
    }};

    for (size_t i = 0; i < learnRows.size(); ++i)
    {
        auto& r = learnRows[i];
        const bool isArmed = (armed == r.target);
        const bool isStartStopRow = (r.target == MidiLearnTarget::StartStopToggle
                                  || r.target == MidiLearnTarget::StartStopToggle2);

        if (isArmed)
        {
            r.valueLabel.setText(
                (isStartStopRow && cfg.startStopCcOnly)
                    ? utf8("Warte auf eingehenden MIDI CC-Befehl...")
                    : utf8("Warte auf eingehenden MIDI-Befehl..."),
                juce::dontSendNotification);
            r.valueLabel.setColour(juce::Label::textColourId, StageColours::warningAmber);
            r.learnBtn.setButtonText("Abbrechen");
            r.learnBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.25f));
        }
        else
        {
            const bool blockedByCcOnly = isStartStopRow
                                      && cfg.startStopCcOnly
                                      && bindings[i].isValid()
                                      && bindings[i].type != MidiTriggerType::ControlChange;
            r.valueLabel.setText(
                blockedByCcOnly
                    ? (bindings[i].toDisplayString() + utf8(" [inaktiv: nur CC]"))
                    : bindings[i].toDisplayString(),
                juce::dontSendNotification);
            r.valueLabel.setColour(juce::Label::textColourId,
                                   blockedByCcOnly
                                       ? StageColours::warningAmber
                                       : (bindings[i].isValid() ? StageColours::accentCyan : StageColours::textMuted));
            r.learnBtn.setButtonText("MIDI Learn");
            r.learnBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
        }

        r.clearBtn.setEnabled(bindings[i].isValid());
        if (r.target == MidiLearnTarget::CurrentSongTrigger && currentSongFolder.isEmpty())
            r.learnBtn.setEnabled(false);
    }

    startStopCcOnlyToggle.setToggleState(cfg.startStopCcOnly, juce::dontSendNotification);

    songModeBox.setSelectedId(1 + static_cast<int>(cfg.songSelectMode), juce::dontSendNotification);
    songChannelBox.setSelectedId(cfg.songSelectChannel + 1, juce::dontSendNotification);
    bankCcBox.setSelectedId(cfg.bankSelectCcNumber + 1, juce::dontSendNotification);
    songCcBox.setSelectedId(cfg.songSelectCcNumber + 1, juce::dontSendNotification);
    songCcBox.setEnabled(cfg.songSelectMode == GlobalSongSelectMode::CcWithBank);
    bankCcBox.setEnabled(cfg.songSelectMode == GlobalSongSelectMode::CcWithBank
                         || cfg.songSelectMode == GlobalSongSelectMode::NoteWithBank);
    targetListBox.setSelectedId(cfg.songSelectTargetsActivePlaylist ? 2 : 1, juce::dontSendNotification);

    repaint();
}

void MidiControlContent::timerCallback()
{
    const float pulse = controller.consumeMidiInActivityPulse();
    inLedBrightness = std::max(pulse, inLedBrightness * 0.82f);
    liveMidiMonitorText = controller.getLastReceivedDescription();

    refreshFromState();
}

void MidiControlContent::resized()
{
    auto area = getLocalBounds().reduced(16, 14);

    // 1. MIDI-Input Auswahl (getrennt für Transport & Song-Auswahl!)
    area.removeFromTop(22);
    auto inRow1 = area.removeFromTop(30);
    refreshPortsBtn.setBounds(inRow1.removeFromRight(146));
    inRow1.removeFromRight(8);
    inRow1.removeFromLeft(195); // Label "Start / Stopp / Steuerung:"
    inputPortBox.setBounds(inRow1.removeFromLeft(280));

    area.removeFromTop(6);
    auto inRow2 = area.removeFromTop(30);
    inRow2.removeFromLeft(195); // Label "Song-Auswahl (BandHelper):"
    songSelectPortBox.setBounds(inRow2.removeFromLeft(280));

    area.removeFromTop(14);

    // 2. MIDI-Learn Tabelle (6 Zeilen + Bühnen-Schutz-Hinweis + CC-only Option)
    area.removeFromTop(22);
    area.removeFromTop(32); // Info-Banner für 5s-Doppeltrigger-Schutz
    area.removeFromTop(6);
    startStopCcOnlyToggle.setBounds(area.removeFromTop(26));
    area.removeFromTop(8);
    for (auto& r : learnRows)
    {
        auto row = area.removeFromTop(34);
        area.removeFromTop(4);
        r.rowBounds = row;

        auto inner = row.reduced(10, 3);
        inner.removeFromLeft(285);
        r.clearBtn.setBounds(inner.removeFromRight(28));
        inner.removeFromRight(6);
        r.learnBtn.setBounds(inner.removeFromRight(98));
        inner.removeFromRight(8);
        r.valueLabel.setBounds(inner);
    }

    area.removeFromTop(12);

    // 3. Globale >128-Song-Auswahl ohne Kanalwechsel
    area.removeFromTop(22);
    auto globRow1 = area.removeFromTop(30);
    songModeBox.setBounds(globRow1.removeFromLeft(300));
    globRow1.removeFromLeft(8);
    songChannelBox.setBounds(globRow1.removeFromLeft(135));
    globRow1.removeFromLeft(8);
    targetListBox.setBounds(globRow1);

    area.removeFromTop(6);
    auto globRow2 = area.removeFromTop(30);
    bankCcBox.setBounds(globRow2.removeFromLeft(150));
    globRow2.removeFromLeft(8);
    songCcBox.setBounds(globRow2.removeFromLeft(150));
}

void MidiControlContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgPanel);

    auto area = getLocalBounds().reduced(16, 14);

    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));
    g.drawText(utf8("1. MIDI-SCHNITTSTELLEN (GETRENNT FÜR TRANSPORT & SONG-AUSWAHL)"),
               area.removeFromTop(22), juce::Justification::centredLeft, false);

    auto inRow1 = area.removeFromTop(30);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle("Bold")));
    g.drawText("Start / Stopp / Steuerung:", inRow1.removeFromLeft(192), juce::Justification::centredLeft, true);

    area.removeFromTop(6);
    auto inRow2 = area.removeFromTop(30);
    g.drawText("Song-Auswahl (BandHelper):", inRow2.removeFromLeft(192), juce::Justification::centredLeft, true);

    // Live-Monitor rechts neben Song-Auswahl-Port
    inRow2.removeFromLeft(292);
    auto led = juce::Rectangle<float>(static_cast<float>(inRow2.getX()), static_cast<float>(inRow2.getCentreY() - 5), 10.0f, 10.0f);
    g.setColour(juce::Colour(0xff1e293b).interpolatedWith(StageColours::startGreen, inLedBrightness));
    g.fillEllipse(led);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f)));
    g.drawText("Signal: " + liveMidiMonitorText, inRow2.withTrimmedLeft(16), juce::Justification::centredLeft, true);

    area.removeFromTop(14);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));
    g.drawText("2. MIDI LEARN ZUWEISUNGEN", area.removeFromTop(22), juce::Justification::centredLeft, false);

    auto infoBanner = area.removeFromTop(32).toFloat();
    g.setColour(StageColours::startGreen.withAlpha(0.14f));
    g.fillRoundedRectangle(infoBanner, 6.0f);
    g.setColour(StageColours::startGreen.withAlpha(0.65f));
    g.drawRoundedRectangle(infoBanner, 6.0f, 1.0f);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle("Bold")));
    g.drawText(utf8("Bühnen-Schutz aktiv: 1× Trigger = Start  •  Im Lauf: 2× innerhalb von 5 Sek. = Stopp (250 ms Prellschutz)"),
               infoBanner.reduced(10.0f, 0.0f), juce::Justification::centredLeft, true);
    area.removeFromTop(6 + 26 + 8); // Abstand + CC-only Toggle + Abstand

    for (const auto& r : learnRows)
    {
        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(r.rowBounds.toFloat(), 5.0f);
        g.setColour(StageColours::border);
        g.drawRoundedRectangle(r.rowBounds.toFloat(), 5.0f, 1.0f);

        auto titleRect = r.rowBounds.reduced(10, 0).removeFromLeft(280);
        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(12.8f)));
        g.drawText(r.title, titleRect, juce::Justification::centredLeft, true);
    }

    area.removeFromTop(static_cast<int>(learnRows.size()) * 38 + 12);

    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));
    g.drawText(utf8("3. SONG-AUSWAHL (>128 SONGS AUF EINEM MIDI-KANAL)"),
               area.removeFromTop(22), juce::Justification::centredLeft, false);

    area.removeFromTop(30 + 6);
    auto globRow2 = area.removeFromTop(30);
    globRow2.removeFromLeft(316);

    const auto cfg = controller.getConfig();
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f)));
    const juce::String hint = utf8("Bank 0 = Song 1–128  •  Bank 1 (CC #")
                            + juce::String(cfg.bankSelectCcNumber)
                            + utf8(" = 1) = Song 129–256 auf demselben Kanal!");
    g.drawText(hint, globRow2, juce::Justification::centredLeft, true);
}

void MidiControlDialog::show(juce::Component* parentComponent,
                             MidiRemoteController& controller,
                             SongLibraryManager& library,
                             const juce::String& currentSongFolder,
                             std::function<void()> onConfigModified)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new MidiControlContent(controller, library, currentSongFolder, std::move(onConfigModified)));
    opts.dialogTitle = utf8("MIDI-Fernsteuerung & MIDI Learn");
    opts.dialogBackgroundColour = StageColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(700, 584, 1040, 890);
}

} // namespace stage
