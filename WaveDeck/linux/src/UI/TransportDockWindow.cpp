#include "UI/TransportDockWindow.h"

namespace wavedeck
{

TransportDockContent::TransportDockContent(WaveDeckConfig& config)
    : config_(config)
{
    remLabel_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    remLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(remLabel_);

    curTrackLabel_.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    addAndMakeVisible(curTrackLabel_);

    nextTrackLabel_.setFont(juce::FontOptions(11.5f));
    addAndMakeVisible(nextTrackLabel_);

    fieldsBtn_.onClick = [this] { openFieldsMenu(); };
    pinBtn_.setClickingTogglesState(true);
    pinBtn_.setToggleState(config_.dockTopmost, juce::dontSendNotification);
    pinBtn_.onClick = [this]
    {
        config_.dockTopmost = pinBtn_.getToggleState();
        if (onTopmostChanged) onTopmostChanged(config_.dockTopmost);
        if (onConfigChanged) onConfigChanged();
    };
    redockBtn_.onClick = [this] { if (onRedock) onRedock(); };
    addAndMakeVisible(fieldsBtn_);
    addAndMakeVisible(pinBtn_);
    addAndMakeVisible(redockBtn_);

    playBtn_.onClick = [this] { if (onPlayPause) onPlayPause(); };
    xfBtn_.onClick = [this] { if (onCrossfade) onCrossfade(); };
    fadeBtn_.onClick = [this] { if (onFadeOut) onFadeOut(); };
    modBtn_.onClick = [this] { if (onModeration) onModeration(); };
    pauseEndBtn_.onClick = [this] { if (onPauseEnd) onPauseEnd(); };
    setEndBtn_.onClick = [this] { if (onSetEnd) onSetEnd(); };
    addAndMakeVisible(playBtn_);
    addAndMakeVisible(xfBtn_);
    addAndMakeVisible(fadeBtn_);
    addAndMakeVisible(modBtn_);
    addAndMakeVisible(pauseEndBtn_);
    addAndMakeVisible(setEndBtn_);

    slStateLabel_.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    addAndMakeVisible(slStateLabel_);

    prevBtn_.onClick = [this] { if (onPrev) onPrev(); };
    stopBtn_.onClick = [this] { if (onStop) onStop(); };
    nextBtn_.onClick = [this] { if (onNext) onNext(); };
    addAndMakeVisible(prevBtn_);
    addAndMakeVisible(stopBtn_);
    addAndMakeVisible(nextBtn_);

    setTheme(findThemeByKey(config_.themeKey));
}

void TransportDockContent::setTheme(const ThemeDefinition& theme)
{
    theme_ = theme;
    applyButtonStyles();
    repaint();
}

void TransportDockContent::applyButtonStyles()
{
    playBtn_.setNeonGlow(theme_.isNeonGlow);
    playBtn_.setStyleColours(isPlaying_ ? juce::Colour(0xff059669) : theme_.getAccentDark(),
                             isPlaying_ ? juce::Colour(0xff34d399) : theme_.getAccent(),
                             juce::Colours::white, juce::Colours::white, juce::Colour(0xffe2e8f0));
    xfBtn_.setNeonGlow(theme_.isNeonGlow);
    xfBtn_.setStyleColours(theme_.getAccentSoft(), theme_.getAccent(), theme_.getAccent(), juce::Colours::white, juce::Colour(0xffcbd5e1));
    fadeBtn_.setNeonGlow(theme_.isNeonGlow);
    fadeBtn_.setStyleColours(theme_.getAccent2Soft(), theme_.getAccent2(), theme_.getAccent2(), juce::Colours::white, juce::Colour(0xffcbd5e1));
    modBtn_.setNeonGlow(theme_.isNeonGlow);
    modBtn_.setStyleColours(isModeration_ ? theme_.getAccent2Soft() : theme_.getBgHeader(),
                            isModeration_ ? theme_.getAccent2() : theme_.getBorder(),
                            isModeration_ ? theme_.getAccent2() : juce::Colour(0xffcbd5e1),
                            juce::Colours::white, juce::Colour(0xff94a3b8));
    pauseEndBtn_.setStyleColours(juce::Colour(0xff3b2510), juce::Colour(0xfff59e0b), juce::Colour(0xfffbbf24), juce::Colour(0xfffef3c7), juce::Colour(0xfffcd34d));
    setEndBtn_.setStyleColours(juce::Colour(0xff102c3d), juce::Colour(0xff38bdf8), juce::Colour(0xff7dd3fc), juce::Colour(0xffe0f2fe), juce::Colour(0xff7dd3fc));
}

void TransportDockContent::updateLiveState(const juce::String& currentTitle,
                                           const juce::String& nextTitle,
                                           const juce::String& remainingText,
                                           double remainingSeconds,
                                           bool isPlaying,
                                           bool isFadingOut,
                                           bool isModeration,
                                           bool stageLightConnected,
                                           double transitionSeconds,
                                           double fadeOutSeconds,
                                           double crossfadeSeconds)
{
    isPlaying_ = isPlaying;
    isFadingOut_ = isFadingOut;
    isModeration_ = isModeration;
    slConnected_ = stageLightConnected;
    remSeconds_ = remainingSeconds;

    remLabel_.setText(remainingText, juce::dontSendNotification);
    remLabel_.setColour(juce::Label::textColourId,
                        (isPlaying && remainingSeconds <= 10.0) ? juce::Colour(0xfff87171) :
                        (isPlaying && remainingSeconds <= 20.0) ? juce::Colour(0xfffbbf24) : theme_.getAccent());
    curTrackLabel_.setText(currentTitle, juce::dontSendNotification);
    nextTrackLabel_.setText(u8("N\xc3\xa4" "chster: ") + nextTitle, juce::dontSendNotification);
    nextTrackLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));

    playBtn_.setIcon(isPlaying ? VectorIcon::Pause : VectorIcon::Play);
    playBtn_.setLabels(isPlaying ? "PAUSE" : "PLAY", "Start / Pause");
    xfBtn_.setLabels(u8("\xc3\x9c" "BERBLENDEN"), juce::String(crossfadeSeconds, 1) + " s");
    fadeBtn_.setLabels(isFadingOut ? "FADING..." : "FADE OUT", juce::String(fadeOutSeconds, 1) + " s");
    fadeBtn_.setActiveState(isFadingOut);
    modBtn_.setLabels(isModeration ? "REDUZIERT" : "MODERATION", isModeration ? "Aktiv" : "Normal");
    modBtn_.setActiveState(isModeration);
    pauseEndBtn_.setLabels("PAUSE ENDE", "Fade-Out + Set-Start");
    setEndBtn_.setLabels("SET ENDE", "Fade-In + Pause-Licht");

    slStateLabel_.setText(
        (stageLightConnected ? "StageLight: Verbunden  |  " : "StageLight: Offline  |  ") +
        juce::String(transitionSeconds, 1) + " s",
        juce::dontSendNotification);
    slStateLabel_.setColour(juce::Label::textColourId, stageLightConnected ? juce::Colour(0xff34d399) : juce::Colour(0xfff87171));

    applyButtonStyles();
}

void TransportDockContent::openFieldsMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader("Schnell-Layouts");
    m.addItem(100, "Live Touch (Kompakt)");
    m.addItem(101, "4 Kacheln (Minimal 2x2)");
    m.addItem(102, "Alle Felder");
    m.addSeparator();
    m.addSectionHeader("Info-Leiste oben");
    m.addItem(1, "Restzeit", true, config_.dockShowRemainingTime);
    m.addItem(2, "Aktueller Titel", true, config_.dockShowCurrentTrack);
    m.addItem(3, u8("N\xc3\xa4" "chster Titel"), true, config_.dockShowNextTrack);
    m.addSeparator();
    m.addSectionHeader(u8("Gro\xc3\x9f" "e Touch-Buttons (einheitliche Gr\xc3\xb6\xc3\x9f" "e)"));
    m.addItem(4, "Play / Pause", true, config_.dockShowPlayPause);
    m.addItem(5, u8("\xc3\x9c" "berblenden (Crossfade)"), true, config_.dockShowCrossfade);
    m.addItem(6, "Fade Out", true, config_.dockShowFadeOut);
    m.addItem(7, "Moderation", true, config_.dockShowModeration);
    m.addItem(8, "Pause Ende (Licht)", true, config_.dockShowPauseEnd);
    m.addItem(9, "Set Ende (Licht)", true, config_.dockShowSetEnd);
    m.addSeparator();
    m.addSectionHeader("Zusatzleisten");
    m.addItem(10, "StageLight-Status", true, config_.dockShowStageLightConfig);
    m.addItem(11, "Transport-Extras (Zur./Stop/Weiter)", true, config_.dockShowUtilityBar);
    m.addSeparator();
    m.addSectionHeader("Spalten");
    for (int col : { 0, 1, 2, 3, 4, 6 })
        m.addItem(200 + col, col == 0 ? "Auto" : (juce::String(col) + " Spalten"), true, config_.dockHeroColumns == col);

    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&fieldsBtn_), [this](int res)
    {
        if (res == 0) return;
        if (res >= 100 && res <= 102) { applyPreset(res); return; }
        if (res >= 200) { config_.dockHeroColumns = res - 200; }
        else
        {
            switch (res)
            {
                case 1: config_.dockShowRemainingTime = !config_.dockShowRemainingTime; break;
                case 2: config_.dockShowCurrentTrack = !config_.dockShowCurrentTrack; break;
                case 3: config_.dockShowNextTrack = !config_.dockShowNextTrack; break;
                case 4: config_.dockShowPlayPause = !config_.dockShowPlayPause; break;
                case 5: config_.dockShowCrossfade = !config_.dockShowCrossfade; break;
                case 6: config_.dockShowFadeOut = !config_.dockShowFadeOut; break;
                case 7: config_.dockShowModeration = !config_.dockShowModeration; break;
                case 8: config_.dockShowPauseEnd = !config_.dockShowPauseEnd; break;
                case 9: config_.dockShowSetEnd = !config_.dockShowSetEnd; break;
                case 10: config_.dockShowStageLightConfig = !config_.dockShowStageLightConfig; break;
                case 11: config_.dockShowUtilityBar = !config_.dockShowUtilityBar; break;
                default: break;
            }
        }
        resized();
        if (onConfigChanged) onConfigChanged();
    });
}

void TransportDockContent::applyPreset(int presetId)
{
    if (presetId == 100) // Live Touch
    {
        config_.dockShowRemainingTime = true;
        config_.dockShowCurrentTrack = true;
        config_.dockShowNextTrack = false;
        config_.dockShowPlayPause = true;
        config_.dockShowCrossfade = false;
        config_.dockShowFadeOut = true;
        config_.dockShowModeration = false;
        config_.dockShowPauseEnd = true;
        config_.dockShowSetEnd = true;
        config_.dockShowStageLightConfig = true;
        config_.dockShowUtilityBar = false;
        config_.dockHeroColumns = 0;
    }
    else if (presetId == 101) // Minimal 4
    {
        config_.dockShowRemainingTime = true;
        config_.dockShowCurrentTrack = false;
        config_.dockShowNextTrack = false;
        config_.dockShowPlayPause = true;
        config_.dockShowCrossfade = true;
        config_.dockShowFadeOut = false;
        config_.dockShowModeration = false;
        config_.dockShowPauseEnd = true;
        config_.dockShowSetEnd = true;
        config_.dockShowStageLightConfig = false;
        config_.dockShowUtilityBar = false;
        config_.dockHeroColumns = 2;
    }
    else // All
    {
        config_.dockShowRemainingTime = true;
        config_.dockShowCurrentTrack = true;
        config_.dockShowNextTrack = true;
        config_.dockShowPlayPause = true;
        config_.dockShowCrossfade = true;
        config_.dockShowFadeOut = true;
        config_.dockShowModeration = true;
        config_.dockShowPauseEnd = true;
        config_.dockShowSetEnd = true;
        config_.dockShowStageLightConfig = true;
        config_.dockShowUtilityBar = true;
        config_.dockHeroColumns = 0;
    }
    resized();
    if (onConfigChanged) onConfigChanged();
}

void TransportDockContent::paint(juce::Graphics& g)
{
    g.fillAll(theme_.getBgPrimary());
    g.setColour(theme_.getAccent());
    g.fillRect(0, 0, getWidth(), 3);
}

void TransportDockContent::resized()
{
    auto r = getLocalBounds().reduced(6);
    r.removeFromTop(4);

    auto hdr = r.removeFromTop(30);
    redockBtn_.setBounds(hdr.removeFromRight(76)); hdr.removeFromRight(4);
    pinBtn_.setBounds(hdr.removeFromRight(42)); hdr.removeFromRight(4);
    fieldsBtn_.setBounds(hdr.removeFromRight(58)); hdr.removeFromRight(6);

    remLabel_.setVisible(config_.dockShowRemainingTime);
    curTrackLabel_.setVisible(config_.dockShowCurrentTrack);
    nextTrackLabel_.setVisible(config_.dockShowNextTrack);

    if (config_.dockShowRemainingTime)
    {
        remLabel_.setBounds(hdr.removeFromLeft(110));
        hdr.removeFromLeft(6);
    }
    if (config_.dockShowCurrentTrack && config_.dockShowNextTrack)
    {
        curTrackLabel_.setBounds(hdr.removeFromLeft(hdr.getWidth() / 2 - 3));
        hdr.removeFromLeft(6);
        nextTrackLabel_.setBounds(hdr);
    }
    else if (config_.dockShowCurrentTrack)
    {
        curTrackLabel_.setBounds(hdr);
    }
    else if (config_.dockShowNextTrack)
    {
        nextTrackLabel_.setBounds(hdr);
    }

    r.removeFromTop(6);

    const bool showBottom = config_.dockShowStageLightConfig || config_.dockShowUtilityBar;
    juce::Rectangle<int> bottomArea;
    if (showBottom)
    {
        bottomArea = r.removeFromBottom(28);
        r.removeFromBottom(5);
    }

    slStateLabel_.setVisible(config_.dockShowStageLightConfig);
    prevBtn_.setVisible(config_.dockShowUtilityBar);
    stopBtn_.setVisible(config_.dockShowUtilityBar);
    nextBtn_.setVisible(config_.dockShowUtilityBar);

    if (showBottom)
    {
        if (config_.dockShowUtilityBar)
        {
            nextBtn_.setBounds(bottomArea.removeFromRight(58)); bottomArea.removeFromRight(3);
            stopBtn_.setBounds(bottomArea.removeFromRight(52)); bottomArea.removeFromRight(3);
            prevBtn_.setBounds(bottomArea.removeFromRight(52)); bottomArea.removeFromRight(8);
        }
        if (config_.dockShowStageLightConfig)
            slStateLabel_.setBounds(bottomArea);
    }

    std::vector<HeroIconButton*> active;
    if (config_.dockShowPlayPause) active.push_back(&playBtn_);
    if (config_.dockShowCrossfade) active.push_back(&xfBtn_);
    if (config_.dockShowFadeOut)   active.push_back(&fadeBtn_);
    if (config_.dockShowModeration)active.push_back(&modBtn_);
    if (config_.dockShowPauseEnd)  active.push_back(&pauseEndBtn_);
    if (config_.dockShowSetEnd)    active.push_back(&setEndBtn_);
    if (active.empty()) active.push_back(&playBtn_);

    for (auto* b : { &playBtn_, &xfBtn_, &fadeBtn_, &modBtn_, &pauseEndBtn_, &setEndBtn_ })
        b->setVisible(false);

    const int n = static_cast<int>(active.size());
    int cols = config_.dockHeroColumns > 0 ? juce::jmin(config_.dockHeroColumns, n) : 0;
    if (cols == 0)
    {
        if (n <= 3) cols = (r.getWidth() < 340 && n > 1) ? 1 : n;
        else if (n == 4) cols = (r.getWidth() >= 580 && r.getHeight() < 130) ? 4 : 2;
        else cols = (r.getWidth() >= 820 && r.getHeight() < 130) ? n : (r.getWidth() < 420 ? 2 : 3);
    }
    const int rows = (n + cols - 1) / cols;
    const int gap = 5;
    const int cellW = juce::jmax(40, (r.getWidth() - gap * (cols - 1)) / cols);
    const int cellH = juce::jmax(40, (r.getHeight() - gap * (rows - 1)) / rows);

    for (int i = 0; i < n; ++i)
    {
        const int col = i % cols;
        const int row = i / cols;
        active[static_cast<size_t>(i)]->setVisible(true);
        active[static_cast<size_t>(i)]->setBounds(r.getX() + col * (cellW + gap), r.getY() + row * (cellH + gap), cellW, cellH);
    }
}

TransportDockWindow::TransportDockWindow(const juce::String& title, WaveDeckConfig& config, WaveDeckLookAndFeel& lnf)
    : juce::DocumentWindow(title, lnf.getTheme().getBgPrimary(), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      config_(config)
{
    setUsingNativeTitleBar(true);
    setAlwaysOnTop(config.dockTopmost);
    content_ = new TransportDockContent(config);
    content_->setLookAndFeel(&lnf);
    content_->setSize(juce::jmax(320, config.dockWidth), juce::jmax(130, config.dockHeight));
    setContentOwned(content_, true);
    setResizable(true, true);
    setResizeLimits(300, 120, 2560, 1440);
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
}

void TransportDockWindow::closeButtonPressed()
{
    if (onClosedByUser) onClosedByUser();
}

void TransportDockWindow::resized()
{
    juce::DocumentWindow::resized();
    if (getWidth() >= 300 && getHeight() >= 120)
    {
        config_.dockWidth = getWidth();
        config_.dockHeight = getHeight();
    }
}

} // namespace wavedeck
