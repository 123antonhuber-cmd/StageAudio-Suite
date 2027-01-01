#include "TransportHeaderComponent.h"
#include <cmath>

namespace stage
{

TransportHeaderComponent::TransportHeaderComponent(StageEngine& engineRef)
    : engine(engineRef)
{
    startButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff0c2f24));
    startButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffdcfce7));
    startButton.onClick = [this]()
    {
        if (onStartRequested)
            onStartRequested();
        else
            engine.startPlayback("App (START-Button)");
    };
    addAndMakeVisible(startButton);

    stopButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff311217));
    stopButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xfffee2e2));
    stopButton.onClick = [this]()
    {
        if (onStopRequested)
            onStopRequested();
        else
            engine.stopPlayback("App (STOPP-Button)");
    };
    addAndMakeVisible(stopButton);

    panicButton.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    panicButton.setColour(juce::TextButton::textColourOffId, StageColours::warningAmber);
    panicButton.setTooltip(utf8("Sendet sofort Note-Off & All Notes Off (CC #123) auf allen MIDI-Spuren"));
    panicButton.onClick = [this]() { engine.getMidiDispatcher().triggerManualPanic(); };
    addAndMakeVisible(panicButton);

    // Variable Abspielrate ohne Tonhöhenveränderung (50 % .. 150 %)
    speedSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    speedSlider.setRange(50.0, 150.0, 0.5);
    speedSlider.setValue(100.0, juce::dontSendNotification);
    speedSlider.setTextValueSuffix(" %");
    speedSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 24);
    speedSlider.setColour(juce::Slider::trackColourId, StageColours::accentCyan);
    speedSlider.setColour(juce::Slider::thumbColourId, StageColours::textPrimary);
    speedSlider.setTooltip(utf8("Variable Abspielrate dieses Songs ohne Tonhöhenveränderung (inkl. MIDI-Sync)"));
    speedSlider.onValueChange = [this]()
    {
        if (suppressSliderCallback)
            return;
        const double ratio = speedSlider.getValue() / 100.0;
        if (onSpeedChanged)
            onSpeedChanged(ratio);
    };
    addAndMakeVisible(speedSlider);

    resetSpeedBtn.setTooltip(utf8("Abspielrate auf 100 % (Originaltempo) zurücksetzen"));
    resetSpeedBtn.onClick = [this]()
    {
        speedSlider.setValue(100.0, juce::sendNotificationSync);
    };
    addAndMakeVisible(resetSpeedBtn);

    setStartCueBtn.setTooltip(utf8("Setzt den optionalen Start-Cue (IN) auf die aktuelle Playhead-Position"));
    setStartCueBtn.onClick = [this]() { if (onSetStartCueAtPlayhead) onSetStartCueAtPlayhead(); };
    addAndMakeVisible(setStartCueBtn);

    clearStartCueBtn.setTooltip(utf8("Start-Cue löschen (Start wieder bei 00:00)"));
    clearStartCueBtn.onClick = [this]() { if (onClearStartCue) onClearStartCue(); };
    addAndMakeVisible(clearStartCueBtn);

    setEndCueBtn.setTooltip(utf8("Setzt den optionalen End-Cue (OUT) auf die aktuelle Playhead-Position"));
    setEndCueBtn.onClick = [this]() { if (onSetEndCueAtPlayhead) onSetEndCueAtPlayhead(); };
    addAndMakeVisible(setEndCueBtn);

    clearEndCueBtn.setTooltip(utf8("End-Cue löschen (spielt wieder bis Song-Ende)"));
    clearEndCueBtn.onClick = [this]() { if (onClearEndCue) onClearEndCue(); };
    addAndMakeVisible(clearEndCueBtn);

    songMixBtn.setTooltip(utf8("Pro-Song Spur-Lautstärke öffnen (additiver Trim in dB zum globalen Mixer)"));
    songMixBtn.onClick = [this]()
    {
        if (onOpenSongMixPopup)
            onOpenSongMixPopup(&songMixBtn);
    };
    addAndMakeVisible(songMixBtn);

    switchModeBtn.setTooltip(utf8("Verhalten bei Songwechsel während der Wiedergabe: Sofort, nach Stopp (Queue) oder gesperrt"));
    switchModeBtn.onClick = [this]()
    {
        juce::PopupMenu menu;
        menu.addItem(1, utf8("Sofort wechseln (keine Sperre)"), true, currentSwitchMode == PlaybackSwitchMode::Immediate);
        menu.addItem(2, utf8("nach Stopp (Queue)"), true, currentSwitchMode == PlaybackSwitchMode::QueueUntilStop);
        menu.addItem(3, utf8("Im Lauf komplett gesperrt"), true, currentSwitchMode == PlaybackSwitchMode::BlockDuringPlayback);
        menu.addSeparator();
        menu.addItem(10, utf8("Aktuelle Option für ALLE Songs übernehmen"));

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&switchModeBtn), [this](int choice)
        {
            if (choice >= 1 && choice <= 3)
            {
                const auto mode = static_cast<PlaybackSwitchMode>(choice - 1);
                if (onPlaybackSwitchModeChanged)
                    onPlaybackSwitchModeChanged(mode);
            }
            else if (choice == 10)
            {
                if (onApplySwitchModeToAllSongs)
                    onApplySwitchModeToAllSongs(currentSwitchMode);
            }
        });
    };
    addAndMakeVisible(switchModeBtn);

    cancelQueueBtn.setTooltip(utf8("Vorgemerkten nächsten Song abbrechen"));
    cancelQueueBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.35f));
    cancelQueueBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    cancelQueueBtn.onClick = [this]() { if (onCancelQueuedSong) onCancelQueuedSong(); };
    cancelQueueBtn.setVisible(false);
    addAndMakeVisible(cancelQueueBtn);

    applyThemeColours();
}

void TransportHeaderComponent::applyThemeColours()
{
    updateStartButtonAppearance();
    updateStopButtonAppearance();

    panicButton.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    panicButton.setColour(juce::TextButton::textColourOffId, StageColours::warningAmber);

    speedSlider.setColour(juce::Slider::trackColourId, StageColours::accentCyan);
    speedSlider.setColour(juce::Slider::thumbColourId, StageColours::textPrimary);
    speedSlider.setColour(juce::Slider::textBoxTextColourId, StageColours::textPrimary);
    speedSlider.setColour(juce::Slider::textBoxBackgroundColourId, StageColours::bgMain);
    speedSlider.setColour(juce::Slider::textBoxOutlineColourId, StageColours::border);

    resetSpeedBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
    resetSpeedBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    clearStartCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
    clearStartCueBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    clearEndCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
    clearEndCueBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);

    updateSongMixButtonAppearance();

    repaint();
}

void TransportHeaderComponent::setLiveLockEnabled(bool locked)
{
    liveLockActive = locked;
    speedSlider.setEnabled(!locked);
    resetSpeedBtn.setEnabled(!locked);
    setStartCueBtn.setEnabled(!locked);
    clearStartCueBtn.setEnabled(!locked && cachedHasStartCue);
    setEndCueBtn.setEnabled(!locked);
    clearEndCueBtn.setEnabled(!locked && setEndCueBtn.getButtonText().startsWith("OUT:"));
    switchModeBtn.setEnabled(!locked);
}

juce::String TransportHeaderComponent::formatTimeMmSs(double seconds, bool withMinusPrefix)
{
    const int totalSecs = std::max(0, static_cast<int>(std::floor(seconds + 0.0001)));
    const int mins = totalSecs / 60;
    const int secs = totalSecs % 60;

    juce::String text = juce::String::formatted("%02d:%02d", mins, secs);
    return withMinusPrefix ? ("-" + text) : text;
}

juce::String TransportHeaderComponent::formatCueTime(double seconds)
{
    const double clamped = std::max(0.0, seconds);
    const int mins = static_cast<int>(clamped) / 60;
    const double rem = clamped - static_cast<double>(mins * 60);
    return juce::String::formatted("%02d:%06.3f", mins, rem);
}

void TransportHeaderComponent::syncFromSongSettings(const SongEntrySettings& settings)
{
    {
        juce::ScopedValueSetter<bool> guard(suppressSliderCallback, true);
        speedSlider.setValue(settings.playbackSpeed * 100.0, juce::dontSendNotification);
    }

    cachedHasStartCue = settings.hasStartCue;
    if (settings.hasStartCue)
    {
        setStartCueBtn.setButtonText("IN: " + formatCueTime(settings.startCueSeconds));
        setStartCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.45f));
    }
    else
    {
        setStartCueBtn.setButtonText("Start-Cue (IN)");
        setStartCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
    }
    updateStopButtonAppearance();
    clearStartCueBtn.setEnabled(!liveLockActive && settings.hasStartCue);

    if (settings.hasEndCue)
    {
        setEndCueBtn.setButtonText("OUT: " + formatCueTime(settings.endCueSeconds));
        setEndCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::stopRed.darker(0.45f));
    }
    else
    {
        setEndCueBtn.setButtonText("End-Cue (OUT)");
        setEndCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
    }
    clearEndCueBtn.setEnabled(!liveLockActive && settings.hasEndCue);

    cachedActiveTrimCount = settings.countActiveTrackGainTrims();
    updateSongMixButtonAppearance();

    currentSwitchMode = settings.getEffectiveSwitchMode();
    switch (currentSwitchMode)
    {
        case PlaybackSwitchMode::Immediate:
            switchModeBtn.setButtonText(utf8("Im Lauf: Sofort ▾"));
            switchModeBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
            switchModeBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
            break;

        case PlaybackSwitchMode::QueueUntilStop:
            switchModeBtn.setButtonText(utf8("nach Stopp (Queue) ▾"));
            switchModeBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.32f));
            switchModeBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
            break;

        case PlaybackSwitchMode::BlockDuringPlayback:
            switchModeBtn.setButtonText(utf8("Im Lauf: Gesperrt ▾"));
            switchModeBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.18f));
            switchModeBtn.setColour(juce::TextButton::textColourOffId, StageColours::bgMain);
            break;
    }

    repaint();
}

void TransportHeaderComponent::updateSongMixButtonAppearance()
{
    if (cachedActiveTrimCount > 0)
    {
        songMixBtn.setButtonText(utf8("Song-Mix (") + juce::String(cachedActiveTrimCount) + utf8(") ▾"));
        songMixBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.32f));
        songMixBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    }
    else
    {
        songMixBtn.setButtonText(utf8("Song-Mix ▾"));
        songMixBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
        songMixBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    }
}

void TransportHeaderComponent::updateStartButtonAppearance()
{
    const bool startArmed = (cachedStartArmRemainingSec > 0.0 && !cachedPlaying);
    if (startArmed)
    {
        startButton.setButtonText(utf8("BESTÄTIGEN (") + juce::String(cachedStartArmRemainingSec, 1) + "s)");
        startButton.setColour(juce::TextButton::buttonColourId, StageColours::startGreen);
        startButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff052319));
    }
    else
    {
        startButton.setButtonText("START");
        startButton.setColour(juce::TextButton::buttonColourId,
                              cachedPlaying ? StageColours::startGreen : StageColours::startBtnBg);
        startButton.setColour(juce::TextButton::textColourOffId,
                              cachedPlaying ? juce::Colour(0xff052319) : StageColours::startBtnText);
    }
}

void TransportHeaderComponent::updateStopButtonAppearance()
{
    const bool stopArmed = (cachedStopArmRemainingSec > 0.0 && cachedPlaying);
    if (stopArmed)
    {
        const juce::String prefix = (cachedStopArmSource == 1) ? utf8("BESTÄTIGEN (") : utf8("STOPP? (");
        stopButton.setButtonText(prefix + juce::String(cachedStopArmRemainingSec, 1) + "s)");
        stopButton.setColour(juce::TextButton::buttonColourId, StageColours::stopRed);
        stopButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    }
    else
    {
        stopButton.setButtonText(cachedHasStartCue ? "STOPP (IN)" : "STOPP (00:00)");
        stopButton.setColour(juce::TextButton::buttonColourId, StageColours::stopBtnBg);
        stopButton.setColour(juce::TextButton::textColourOffId, StageColours::stopBtnText);
    }
}

void TransportHeaderComponent::setMidiStopArmedRemainingSeconds(double remainingSeconds)
{
    setStopArmedState(remainingSeconds, 0);
}

void TransportHeaderComponent::setStopArmedState(double remainingSeconds, int sourceKind)
{
    const double clamped = std::max(0.0, remainingSeconds);
    const bool wasArmed = (cachedStopArmRemainingSec > 0.0);
    const bool nowArmed = (clamped > 0.0 && cachedPlaying);
    const bool sourceChanged = (nowArmed && cachedStopArmSource != sourceKind);

    if (wasArmed != nowArmed || sourceChanged || (nowArmed && std::abs(clamped - cachedStopArmRemainingSec) >= 0.04))
    {
        cachedStopArmRemainingSec = nowArmed ? clamped : 0.0;
        cachedStopArmSource = nowArmed ? sourceKind : 0;
        const bool startArmed = (cachedStartArmRemainingSec > 0.0 && !cachedPlaying);
        cancelQueueBtn.setVisible(!nowArmed && !startArmed && queuedBannerText.isNotEmpty());
        updateStopButtonAppearance();
        repaint();
    }
}

void TransportHeaderComponent::setStartArmedState(double remainingSeconds)
{
    const double clamped = std::max(0.0, remainingSeconds);
    const bool wasArmed = (cachedStartArmRemainingSec > 0.0);
    const bool nowArmed = (clamped > 0.0 && !cachedPlaying);

    if (wasArmed != nowArmed || (nowArmed && std::abs(clamped - cachedStartArmRemainingSec) >= 0.04))
    {
        cachedStartArmRemainingSec = nowArmed ? clamped : 0.0;
        const bool stopArmed = (cachedStopArmRemainingSec > 0.0 && cachedPlaying);
        cancelQueueBtn.setVisible(!stopArmed && !nowArmed && queuedBannerText.isNotEmpty());
        updateStartButtonAppearance();
        repaint();
    }
}

void TransportHeaderComponent::setQueuedSongInfo(const juce::String& queuedDisplayText)
{
    if (queuedBannerText != queuedDisplayText)
    {
        queuedBannerText = queuedDisplayText;
        const bool anyArm = (cachedStopArmRemainingSec > 0.0 && cachedPlaying)
                         || (cachedStartArmRemainingSec > 0.0 && !cachedPlaying);
        cancelQueueBtn.setVisible(!anyArm && queuedBannerText.isNotEmpty());
        resized();
        repaint();
    }
}

void TransportHeaderComponent::refreshFromEngine()
{
    const double pos = engine.getCurrentPositionSeconds();
    const double effEnd = engine.getEffectiveEndSeconds();
    const double speed = engine.getPlaybackSpeed();
    const bool playing = engine.isPlaying();

    if (std::abs(pos - cachedPositionSec) > 0.008
        || std::abs(effEnd - cachedEffectiveEndSec) > 0.008
        || std::abs(speed - cachedSpeed) > 0.001
        || playing != cachedPlaying)
    {
        const bool playingChanged = (playing != cachedPlaying);
        cachedPositionSec = pos;
        cachedEffectiveEndSec = effEnd;
        cachedSpeed = speed;
        cachedPlaying = playing;

        if (!playing && cachedStopArmRemainingSec > 0.0)
        {
            cachedStopArmRemainingSec = 0.0;
            cancelQueueBtn.setVisible(cachedStartArmRemainingSec <= 0.0 && queuedBannerText.isNotEmpty());
            updateStopButtonAppearance();
        }
        else if (playingChanged)
        {
            updateStopButtonAppearance();
        }

        if (playing && cachedStartArmRemainingSec > 0.0)
        {
            cachedStartArmRemainingSec = 0.0;
            cancelQueueBtn.setVisible(cachedStopArmRemainingSec <= 0.0 && queuedBannerText.isNotEmpty());
            updateStartButtonAppearance();
        }
        else if (playingChanged)
        {
            updateStartButtonAppearance();
        }
        repaint();
    }
}

void TransportHeaderComponent::resized()
{
    auto area = getLocalBounds().reduced(14, 10);
    area.removeFromTop(3); // Platz für Akzentlinie oben

    // Unterste 30px gehören der Pro-Song-Steuerungsleiste (Tempo, Cues, MIDI Panic, Sperre)
    auto bottomBar = area.removeFromBottom(30);
    area.removeFromBottom(10); // Abstand + Trennlinie

    // Gesamte verbleibende Höhe skaliert das Song- & Start/Stopp-Feld dynamisch!
    auto topRow = area;
    const int topH = std::max(46, topRow.getHeight());
    const float scale = juce::jlimit(0.95f, 2.25f, static_cast<float>(topH) / 56.0f);

    const int startW = juce::jlimit(112, 154, static_cast<int>(118.0f * (0.72f + 0.28f * scale)));
    const int stopW  = juce::jlimit(122, 166, static_cast<int>(128.0f * (0.72f + 0.28f * scale)));
    const int btnRowW = startW + 8 + stopW;

    auto rightBtns = topRow.removeFromRight(btnRowW);
    startButton.setBounds(rightBtns.removeFromLeft(startW));
    rightBtns.removeFromLeft(8);
    stopButton.setBounds(rightBtns.removeFromLeft(stopW));

    // Untere Leiste responsiv verteilen, damit auch bei schmaleren Fenstern nichts überlappt
    const int barW = bottomBar.getWidth();
    const bool compactBar = (barW < 920);

    const int tempoLblW   = compactBar ? 42 : 50;
    const int resetW      = compactBar ? 40 : 46;
    const int cueBtnW     = compactBar ? 98 : 124;
    const int cueClearW   = 24;
    const int songMixW    = compactBar ? 96 : 114;
    const int panicW      = compactBar ? 74 : 88;
    const int switchW     = compactBar ? 142 : 168;
    const int fixedOthers = tempoLblW + 4 + resetW + 8
                          + cueBtnW + 2 + cueClearW + 6
                          + cueBtnW + 2 + cueClearW + 8
                          + songMixW + 8
                          + panicW + 6 + switchW;
    const int sliderW = juce::jlimit(76, 175, barW - fixedOthers);

    bottomBar.removeFromLeft(tempoLblW); // Label "Tempo:"
    speedSlider.setBounds(bottomBar.removeFromLeft(sliderW));
    bottomBar.removeFromLeft(4);
    resetSpeedBtn.setBounds(bottomBar.removeFromLeft(resetW));
    bottomBar.removeFromLeft(8);

    setStartCueBtn.setBounds(bottomBar.removeFromLeft(cueBtnW));
    bottomBar.removeFromLeft(2);
    clearStartCueBtn.setBounds(bottomBar.removeFromLeft(cueClearW));
    bottomBar.removeFromLeft(6);

    setEndCueBtn.setBounds(bottomBar.removeFromLeft(cueBtnW));
    bottomBar.removeFromLeft(2);
    clearEndCueBtn.setBounds(bottomBar.removeFromLeft(cueClearW));
    bottomBar.removeFromLeft(8);

    songMixBtn.setBounds(bottomBar.removeFromLeft(std::min(songMixW, bottomBar.getWidth())));

    switchModeBtn.setBounds(bottomBar.removeFromRight(std::min(switchW, bottomBar.getWidth())));
    bottomBar.removeFromRight(6);
    panicButton.setBounds(bottomBar.removeFromRight(std::min(panicW, bottomBar.getWidth())));

    if (queuedBannerText.isNotEmpty())
    {
        const int approxTimeW = (topH >= 80) ? 156 : 225;
        const int btnX = std::max(14, startButton.getX() - approxTimeW - 38);
        const int btnY = bottomBar.getY() - 34;
        cancelQueueBtn.setBounds(btnX, std::max(12, btnY), 24, 22);
    }
}

void TransportHeaderComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Deutlich abgesetzte Hero-Bühnenkarte mit Tiefenverlauf & farbiger Kante
    juce::ColourGradient grad(StageColours::heroBgTop, 0.0f, 0.0f,
                              StageColours::heroBgBottom, 0.0f, bounds.getHeight(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(bounds, 10.0f);

    // Akzentstreifen am oberen Rand (Cyan im Standby, sattes Grün im Lauf)
    const juce::Colour accentCol = cachedPlaying ? StageColours::startGreen : StageColours::accentCyan;
    {
        juce::Graphics::ScopedSaveState clipState(g);
        juce::Path clipPath;
        clipPath.addRoundedRectangle(bounds, 10.0f);
        g.reduceClipRegion(clipPath);
        g.setColour(accentCol);
        g.fillRect(0.0f, 0.0f, bounds.getWidth(), 3.5f);
    }

    g.setColour(cachedPlaying ? StageColours::startGreen : StageColours::accentCyan.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds.reduced(1.0f), 10.0f, cachedPlaying ? 2.2f : 1.7f);

    const SongData* song = engine.getCurrentSong();
    auto area = getLocalBounds().reduced(14, 10);
    area.removeFromTop(3);

    auto bottomBar = area.removeFromBottom(30);
    const int dividerY = bottomBar.getY() - 5;
    g.setColour(StageColours::border.brighter(0.15f));
    g.drawHorizontalLine(dividerY, 12.0f, static_cast<float>(getWidth() - 12));

    area.removeFromBottom(10);
    auto topArea = area;
    const int topH = std::max(46, topArea.getHeight());
    const float scale = juce::jlimit(0.95f, 2.25f, static_cast<float>(topH) / 56.0f);

    const int rightReserve = (getWidth() - startButton.getX()) + 14;
    topArea.removeFromRight(std::max(0, rightReserve));

    // Kompakte, exakt bemessene Zeitanzeige (Vergangen / reale Restzeit inkl. Abspielrate & End-Cue)
    const double musicalRem = std::max(0.0, cachedEffectiveEndSec - cachedPositionSec);
    const double realRem = musicalRem / std::max(0.50, cachedSpeed);

    const float elapsedFontSz = juce::jlimit(24.0f, 44.0f, 26.0f * scale);
    const float remFontSz     = juce::jlimit(17.5f, 32.0f, 19.0f * scale);
    const juce::Font elapsedFont(juce::FontOptions(elapsedFontSz).withStyle("Bold"));
    const juce::Font remFont(juce::FontOptions(remFontSz).withStyle("Bold"));

    const juce::String elapsedStr = formatTimeMmSs(cachedPositionSec, false);
    const juce::String remStr     = formatTimeMmSs(realRem, true);

    const int elapsedSampleW = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(elapsedFont, "00:00")));
    const int remSampleW     = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(remFont, "-00:00")));

    if (topH >= 80)
    {
        const int neededTimeW = std::min(std::max(elapsedSampleW, remSampleW) + 12,
                                         std::max(96, topArea.getWidth() / 3));
        auto timeArea = topArea.removeFromRight(neededTimeW);

        auto tTop = timeArea.removeFromTop(static_cast<int>(topH * 0.58f));
        g.setColour(StageColours::textPrimary);
        g.setFont(elapsedFont);
        g.drawText(elapsedStr, tTop, juce::Justification::centredRight, false);

        g.setColour(StageColours::textMuted);
        g.setFont(remFont);
        g.drawText(remStr, timeArea, juce::Justification::centredRight, false);
    }
    else
    {
        const int neededTimeW = std::min(elapsedSampleW + remSampleW + 22,
                                         std::max(140, static_cast<int>(topArea.getWidth() * 0.40f)));
        auto timeArea = topArea.removeFromRight(neededTimeW);
        const int remColW = std::min(remSampleW + 10, timeArea.getWidth() / 2);

        auto remArea = timeArea.removeFromRight(remColW);
        g.setColour(StageColours::textPrimary);
        g.setFont(elapsedFont);
        g.drawText(elapsedStr, timeArea, juce::Justification::centredRight, false);

        g.setColour(StageColours::textMuted);
        g.setFont(remFont);
        g.drawText(remStr, remArea, juce::Justification::centredRight, false);
    }

    topArea.removeFromRight(14);

    // Song-Titel & Statuszeile nutzen die GESAMTE verbleibende Breite links (kein NR-Badge!)
    const juce::String titleText = (song != nullptr) ? song->title : utf8("Bitte Hauptordner oder Song wählen");
    juce::String subText = utf8("Bereit");
    if (song != nullptr)
    {
        int audioCount = 0;
        int midiCount = 0;
        for (size_t i = 0; i < song->numAudioTracks; ++i) if (song->audioTracks[i].loaded) ++audioCount;
        for (size_t m = 0; m < song->numMidiTracks; ++m)  if (song->midiTracks[m].loaded) ++midiCount;

        subText = juce::String(audioCount) + "/" + juce::String(song->numAudioTracks) + utf8(" Audio  •  ")
                + juce::String(midiCount) + "/" + juce::String(song->numMidiTracks) + utf8(" MIDI  •  ")
                + (cachedPlaying ? utf8("LÄUFT") : utf8("BEREIT"));
    }

    const float maxTitleFontSz = juce::jlimit(22.0f, 44.0f, 24.0f * scale);
    const float subFontSz      = juce::jlimit(12.0f, 17.0f, 12.5f * (0.75f + 0.25f * scale));
    const int titleH = static_cast<int>(topArea.getHeight() * 0.66f);
    auto titleRect = topArea.removeFromTop(titleH);

    // Automatische Schriftgrößen-Anpassung, damit auch lange Songtitel ungekürzt lesbar bleiben!
    const float availTitleW = std::max(40.0f, static_cast<float>(titleRect.getWidth() - 4));
    float chosenTitleFontSz = maxTitleFontSz;
    const juce::Font maxFont(juce::FontOptions(maxTitleFontSz).withStyle("Bold"));
    const float rawWidth = juce::GlyphArrangement::getStringWidth(maxFont, titleText);
    if (rawWidth > availTitleW && rawWidth > 1.0f)
    {
        chosenTitleFontSz = juce::jlimit(16.0f, maxTitleFontSz, maxTitleFontSz * (availTitleW / rawWidth));
    }

    const juce::Font titleFont(juce::FontOptions(chosenTitleFontSz).withStyle("Bold"));
    g.setColour(StageColours::textPrimary);
    g.setFont(titleFont);

    const float fittedWidth = juce::GlyphArrangement::getStringWidth(titleFont, titleText);
    if (fittedWidth > availTitleW && titleRect.getHeight() >= 38)
    {
        g.drawFittedText(titleText, titleRect, juce::Justification::centredLeft, 2, 0.90f);
    }
    else
    {
        g.drawText(titleText, titleRect, juce::Justification::centredLeft, true);
    }

    if (cachedStopArmRemainingSec > 0.0 && cachedPlaying)
    {
        auto armRect = topArea.reduced(0, 1).toFloat();
        g.setColour(StageColours::stopRed.withAlpha(0.24f));
        g.fillRoundedRectangle(armRect, 5.0f);

        const float frac = static_cast<float>(juce::jlimit(0.0, 1.0, cachedStopArmRemainingSec / 5.0));
        auto progRect = armRect.withWidth(armRect.getWidth() * frac);
        g.setColour(StageColours::stopRed.withAlpha(0.52f));
        g.fillRoundedRectangle(progRect, 5.0f);

        g.setColour(StageColours::warningAmber);
        g.drawRoundedRectangle(armRect, 5.0f, 1.6f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(std::max(12.5f, subFontSz)).withStyle("Bold")));
        juce::String armText = utf8("MIDI-STOPP BEREIT – NOCHMAL TRIGGERN (");
        if (cachedStopArmSource == 1)
            armText = utf8("STOPP BESTÄTIGEN – NOCHMAL KLICKEN (");
        else if (cachedStopArmSource == 2)
            armText = utf8("TASTATUR-STOPP BEREIT – NOCHMAL DRÜCKEN (");
        else if (cachedStopArmSource == 3)
            armText = utf8("OSC-STOPP BEREIT – NOCHMAL TRIGGERN (");
        g.drawText(armText + juce::String(cachedStopArmRemainingSec, 1) + " s)",
                   armRect.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);
    }
    else if (cachedStartArmRemainingSec > 0.0 && !cachedPlaying)
    {
        auto armRect = topArea.reduced(0, 1).toFloat();
        g.setColour(StageColours::startGreen.withAlpha(0.22f));
        g.fillRoundedRectangle(armRect, 5.0f);

        const float frac = static_cast<float>(juce::jlimit(0.0, 1.0, cachedStartArmRemainingSec / 5.0));
        auto progRect = armRect.withWidth(armRect.getWidth() * frac);
        g.setColour(StageColours::startGreen.withAlpha(0.50f));
        g.fillRoundedRectangle(progRect, 5.0f);

        g.setColour(StageColours::warningAmber);
        g.drawRoundedRectangle(armRect, 5.0f, 1.6f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(std::max(12.5f, subFontSz)).withStyle("Bold")));
        g.drawText(utf8("START BESTÄTIGEN – NOCHMAL KLICKEN (") + juce::String(cachedStartArmRemainingSec, 1) + " s)",
                   armRect.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);
    }
    else if (queuedBannerText.isNotEmpty())
    {
        auto qRect = topArea.reduced(0, 1).withTrimmedRight(30).toFloat();
        g.setColour(StageColours::warningAmber.withAlpha(0.22f));
        g.fillRoundedRectangle(qRect, 5.0f);
        g.setColour(StageColours::warningAmber);
        g.drawRoundedRectangle(qRect, 5.0f, 1.3f);
        g.setColour(juce::Colour(0xfffef3c7));
        g.setFont(juce::Font(juce::FontOptions(std::max(12.5f, subFontSz)).withStyle("Bold")));
        g.drawText(utf8("Nächster Song: ") + queuedBannerText,
                   qRect.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);
    }
    else
    {
        g.setColour(cachedPlaying ? StageColours::startGreen : StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(subFontSz)));
        g.drawText(subText, topArea, juce::Justification::centredLeft, true);
    }

    // Unterzeile Label für Abspielrate
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
    const int tempoLblW = (bottomBar.getWidth() < 820) ? 44 : 52;
    g.drawText("Tempo:", bottomBar.removeFromLeft(tempoLblW), juce::Justification::centredLeft, false);
}

void TransportHeaderComponent::paintOverChildren(juce::Graphics& g)
{
    // Kräftige, auf der Bühne sofort sichtbare grüne bzw. rote Rahmen um START und STOPP
    if (!startButton.getBounds().isEmpty())
    {
        auto r = startButton.getBounds().toFloat().reduced(1.5f);
        const bool startArmed = (cachedStartArmRemainingSec > 0.0 && !cachedPlaying);
        if (startArmed)
        {
            const float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(cachedStartArmRemainingSec * 12.0));
            const auto borderCol = juce::Colour(0xff22c55e).interpolatedWith(juce::Colour(0xfffef08a), pulse);
            g.setColour(borderCol.withAlpha(0.55f));
            g.drawRoundedRectangle(r.expanded(1.5f), 7.0f, 2.5f);
            g.setColour(borderCol);
            g.drawRoundedRectangle(r, 6.0f, 4.0f);
        }
        else
        {
            g.setColour(juce::Colour(0xff22c55e).withAlpha(cachedPlaying ? 0.45f : 0.25f));
            g.drawRoundedRectangle(r.expanded(1.0f), 7.0f, 2.0f);
            g.setColour(cachedPlaying ? juce::Colour(0xffbbf7d0) : juce::Colour(0xff22c55e));
            g.drawRoundedRectangle(r, 6.0f, 3.5f);
        }
    }
    if (!stopButton.getBounds().isEmpty())
    {
        auto r = stopButton.getBounds().toFloat().reduced(1.5f);
        const bool midiStopArmed = (cachedStopArmRemainingSec > 0.0 && cachedPlaying);
        if (midiStopArmed)
        {
            const float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(cachedStopArmRemainingSec * 12.0));
            const auto borderCol = juce::Colour(0xffff3b3b).interpolatedWith(juce::Colour(0xfffef08a), pulse);
            g.setColour(borderCol.withAlpha(0.55f));
            g.drawRoundedRectangle(r.expanded(1.5f), 7.0f, 2.5f);
            g.setColour(borderCol);
            g.drawRoundedRectangle(r, 6.0f, 4.0f);
        }
        else
        {
            g.setColour(juce::Colour(0xffff3b3b).withAlpha(0.28f));
            g.drawRoundedRectangle(r.expanded(1.0f), 7.0f, 2.0f);
            g.setColour(juce::Colour(0xffff3b3b));
            g.drawRoundedRectangle(r, 6.0f, 3.5f);
        }
    }
}

} // namespace stage
