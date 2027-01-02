#include "UI/MainComponent.h"
#include "UI/QrDialogComponent.h"

#include <algorithm>
#include <thread>

namespace wavedeck
{

namespace
{
class IconMiniButton : public juce::TextButton
{
public:
    IconMiniButton(VectorIcon icon, const juce::String& tooltip)
        : icon_(icon)
    {
        setTooltip(tooltip);
    }

    void setIcon(VectorIcon icon) { icon_ = icon; repaint(); }
    void setIconColour(juce::Colour c) { iconCol_ = c; repaint(); }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        getLookAndFeel().drawButtonBackground(g, *this,
            findColour(getToggleState() ? juce::TextButton::buttonOnColourId : juce::TextButton::buttonColourId),
            highlighted, down);
        const float sz = juce::jmin(static_cast<float>(getWidth()), static_cast<float>(getHeight())) * 0.56f;
        const juce::Rectangle<float> box((getWidth() - sz) * 0.5f, (getHeight() - sz) * 0.5f, sz, sz);
        drawVectorIcon(g, icon_, box, getToggleState() ? juce::Colours::white : iconCol_, 1.8f);
    }

private:
    VectorIcon icon_;
    juce::Colour iconCol_{ 0xffe2e8f0 };
};
} // namespace

MainComponent::MainComponent(int instanceNumber)
    : theme_(findThemeByKey("Cyan"))
{
    setLookAndFeel(&lookAndFeel_);
    setWantsKeyboardFocus(true);

    config_ = WaveDeckConfig::load(instanceNumber);
    loadedScenes_ = StageLightClient::getDefaultFallbackScenes();

    // Audio init
    applyDspConfigToAudio();
    const auto audioErr = audio_.initialiseAudio(2);

    // Header
    brandTitleLabel_.setText("WAVEDECK", juce::dontSendNotification);
    brandTitleLabel_.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    brandTitleLabel_.setColour(juce::Label::textColourId, juce::Colour(0xfff8fafc));
    addAndMakeVisible(brandTitleLabel_);

    brandSubLabel_.setText("INSTANZ " + juce::String(config_.instanceNumber), juce::dontSendNotification);
    brandSubLabel_.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    addAndMakeVisible(brandSubLabel_);

    audioSetupBtn_.onClick = [this] { openAudioSettings(); };
    addAndMakeVisible(audioSetupBtn_);

    const auto& allThemes = getAllThemes();
    int selThemeIdx = 1;
    for (size_t i = 0; i < allThemes.size(); ++i)
    {
        themeCombo_.addItem(getThemeDisplayName(allThemes[i]), static_cast<int>(i + 1));
        if (config_.themeKey.equalsIgnoreCase(allThemes[i].key))
            selThemeIdx = static_cast<int>(i + 1);
    }
    themeCombo_.setSelectedId(selThemeIdx, juce::dontSendNotification);
    themeCombo_.onChange = [this]
    {
        const int idx = themeCombo_.getSelectedId() - 1;
        if (idx >= 0 && idx < static_cast<int>(getAllThemes().size()))
        {
            config_.themeKey = getAllThemes()[static_cast<size_t>(idx)].key;
            applyTheme(config_.themeKey);
            config_.save();
        }
    };
    addAndMakeVisible(themeCombo_);

    addAndMakeVisible(vuMeter_);

    muteBtn_.setButtonText(config_.muted ? "Stumm" : "Ton");
    muteBtn_.setClickingTogglesState(true);
    muteBtn_.setToggleState(config_.muted, juce::dontSendNotification);
    muteBtn_.onClick = [this]
    {
        config_.muted = muteBtn_.getToggleState();
        audio_.setMuted(config_.muted);
        muteBtn_.setButtonText(config_.muted ? "Stumm" : "Ton");
    };
    addAndMakeVisible(muteBtn_);

    volumeSlider_.setRange(0.0, 100.0, 1.0);
    volumeSlider_.setValue(config_.volume * 100.0, juce::dontSendNotification);
    volumeSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    volumeSlider_.onValueChange = [this]
    {
        config_.volume = volumeSlider_.getValue() / 100.0;
        audio_.setVolume(config_.volume);
        volumeLabel_.setText(juce::String(static_cast<int>(volumeSlider_.getValue())) + "%", juce::dontSendNotification);
    };
    addAndMakeVisible(volumeSlider_);

    volumeLabel_.setText(juce::String(static_cast<int>(config_.volume * 100.0)) + "%", juce::dontSendNotification);
    volumeLabel_.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    volumeLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(volumeLabel_);

    // Player Hero + Waveform
    nowPlayingTitleLabel_.setText("Kein Track geladen", juce::dontSendNotification);
    nowPlayingTitleLabel_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    nowPlayingTitleLabel_.setColour(juce::Label::textColourId, juce::Colour(0xfff8fafc));
    addAndMakeVisible(nowPlayingTitleLabel_);

    nowPlayingSubLabel_.setText("Linux v1.3.0  |  ALSA / JACK", juce::dontSendNotification);
    nowPlayingSubLabel_.setFont(juce::FontOptions(11.5f));
    nowPlayingSubLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
    addAndMakeVisible(nowPlayingSubLabel_);

    timeDisplayLabel_.setText("00:00.0 / 00:00", juce::dontSendNotification);
    timeDisplayLabel_.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    timeDisplayLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(timeDisplayLabel_);

    remainingDisplayLabel_.setText("-00:00", juce::dontSendNotification);
    remainingDisplayLabel_.setFont(juce::FontOptions(17.0f, juce::Font::bold));
    remainingDisplayLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(remainingDisplayLabel_);

    waveform_.onSeekRequested = [this](double sec) { audio_.seek(sec); };
    waveform_.onAddCueRequested = [this](double sec) { addCueAtPosition(sec); };
    waveform_.onZoomChanged = [this](double z)
    {
        zoomSlider_.setValue(z, juce::dontSendNotification);
        zoomValueLabel_.setText(juce::String(z, 1) + "x", juce::dontSendNotification);
    };
    addAndMakeVisible(waveform_);

    addCueBtn_.onClick = [this] { addCueAtPosition(audio_.getPositionSeconds()); };
    prevCueBtn_.onClick = [this] { jumpToPrevCue(); };
    nextCueBtn_.onClick = [this] { jumpToNextCue(); };
    startCueBtn_.onClick = [this] { jumpToStartCue(); };
    clearCuesBtn_.onClick = [this] { removeLastCue(); };
    addAndMakeVisible(addCueBtn_);
    addAndMakeVisible(prevCueBtn_);
    addAndMakeVisible(nextCueBtn_);
    addAndMakeVisible(startCueBtn_);
    addAndMakeVisible(clearCuesBtn_);

    zoomOutBtn_.onClick = [this] { waveform_.zoomByFactor(1.0 / 1.5); };
    zoomInBtn_.onClick = [this] { waveform_.zoomByFactor(1.5); };
    zoomResetBtn_.onClick = [this] { waveform_.setZoomLevel(1.0); };
    zoomSlider_.setRange(1.0, 32.0, 0.5);
    zoomSlider_.setValue(1.0, juce::dontSendNotification);
    zoomSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    zoomSlider_.onValueChange = [this] { waveform_.setZoomLevel(zoomSlider_.getValue()); };
    zoomValueLabel_.setText("1.0x", juce::dontSendNotification);
    zoomValueLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    zoomValueLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(zoomOutBtn_);
    addAndMakeVisible(zoomSlider_);
    addAndMakeVisible(zoomInBtn_);
    addAndMakeVisible(zoomResetBtn_);
    addAndMakeVisible(zoomValueLabel_);

    // Transport Row 1
    playPauseBtn_.setCompactHorizontal(true);
    playPauseBtn_.onClick = [this]
    {
        if (audio_.isPlaying()) audio_.pause();
        else if (audio_.getDurationSeconds() > 0.0) audio_.play();
        else if (!playlist_.isEmpty()) loadTrackAtIndex(0, true);
    };
    addAndMakeVisible(playPauseBtn_);

    crossfadeBtn_.setCompactHorizontal(true);
    crossfadeBtn_.onClick = [this]
    {
        const int next = playlist_.getNextIndex(currentIndex_, true, config_.shuffleEnabled);
        if (next >= 0) loadTrackAtIndex(next, true, true);
    };
    addAndMakeVisible(crossfadeBtn_);

    for (double s : { 1.0, 2.0, 3.0, 4.0, 6.0, 8.0, 10.0 })
        cfTimeCombo_.addItem(juce::String(s, 0) + "s", static_cast<int>(s * 10));
    cfTimeCombo_.setSelectedId(juce::jmax(10, static_cast<int>(config_.crossfadeSeconds * 10)), juce::dontSendNotification);
    cfTimeCombo_.onChange = [this]
    {
        config_.crossfadeSeconds = static_cast<double>(cfTimeCombo_.getSelectedId()) / 10.0;
        audio_.setCrossfadeSeconds(config_.crossfadeSeconds);
    };
    addAndMakeVisible(cfTimeCombo_);

    fadeOutBtn_.setCompactHorizontal(true);
    fadeOutBtn_.onClick = [this]
    {
        if (audio_.isFadingOut()) audio_.cancelFadeOut();
        else if (audio_.isPlaying()) audio_.startFadeOut(config_.fadeOutSeconds);
    };
    addAndMakeVisible(fadeOutBtn_);

    for (double s : { 1.0, 2.0, 3.0, 5.0, 8.0, 12.0, 15.0 })
        foTimeCombo_.addItem(juce::String(s, 0) + "s", static_cast<int>(s * 10));
    foTimeCombo_.setSelectedId(juce::jmax(10, static_cast<int>(config_.fadeOutSeconds * 10)), juce::dontSendNotification);
    foTimeCombo_.onChange = [this]
    {
        config_.fadeOutSeconds = static_cast<double>(foTimeCombo_.getSelectedId()) / 10.0;
    };
    addAndMakeVisible(foTimeCombo_);

    moderationBtn_.onClick = [this]
    {
        const bool next = !audio_.isModerationActive();
        audio_.setModerationActive(next);
        updateHeroButtonStyles();
    };
    addAndMakeVisible(moderationBtn_);

    prevBtn_.setButtonText("Zur.");
    prevBtn_.setTooltip("Vorheriger Track");
    prevBtn_.onClick = [this]
    {
        const int prev = playlist_.getPrevIndex(currentIndex_, true);
        if (prev >= 0) loadTrackAtIndex(prev, audio_.isPlaying());
    };
    stopBtn_.setButtonText("Stop");
    stopBtn_.setTooltip("Stopp (zurueck zum Startpunkt)");
    stopBtn_.onClick = [this]
    {
        const auto* t = playlist_.get(currentIndex_);
        audio_.stop(t != nullptr ? t->getPrimaryCueSeconds() : 0.0);
    };
    nextBtn_.setButtonText("Weiter");
    nextBtn_.setTooltip(u8("N\xc3\xa4" "chster Track"));
    nextBtn_.onClick = [this]
    {
        const int next = playlist_.getNextIndex(currentIndex_, true, config_.shuffleEnabled);
        if (next >= 0) loadTrackAtIndex(next, audio_.isPlaying());
    };
    addAndMakeVisible(prevBtn_);
    addAndMakeVisible(stopBtn_);
    addAndMakeVisible(nextBtn_);

    repeatBtn_.onClick = [this]
    {
        config_.repeatMode = (config_.repeatMode + 1) % 3;
        repeatBtn_.setButtonText(config_.repeatMode == 0 ? "Wdh: Aus" : (config_.repeatMode == 1 ? "Wdh: Liste" : "Wdh: Track"));
    };
    repeatBtn_.setButtonText(config_.repeatMode == 0 ? "Wdh: Aus" : (config_.repeatMode == 1 ? "Wdh: Liste" : "Wdh: Track"));
    addAndMakeVisible(repeatBtn_);

    shuffleBtn_.setButtonText("Zufall");
    shuffleBtn_.setClickingTogglesState(true);
    shuffleBtn_.setToggleState(config_.shuffleEnabled, juce::dontSendNotification);
    shuffleBtn_.onClick = [this] { config_.shuffleEnabled = shuffleBtn_.getToggleState(); };
    addAndMakeVisible(shuffleBtn_);

    trackEndCombo_.addItem(u8("Ende: N\xc3\xa4" "chsten"), 1);
    trackEndCombo_.addItem("Ende: Stoppen", 2);
    trackEndCombo_.addItem("Ende: Pause", 3);
    trackEndCombo_.setSelectedId(static_cast<int>(config_.trackEndAction) + 1, juce::dontSendNotification);
    trackEndCombo_.onChange = [this]
    {
        config_.trackEndAction = static_cast<TrackEndAction>(juce::jlimit(0, 2, trackEndCombo_.getSelectedId() - 1));
        audio_.setCrossfadeEnabled(config_.crossfadeEnabled && config_.trackEndAction == TrackEndAction::AutoPlayNext);
    };
    addAndMakeVisible(trackEndCombo_);

    dockBtn_.setTooltip("Touch-Bedienfeld abdocken / andocken");
    dockBtn_.onClick = [this] { toggleTransportDock(); };
    addAndMakeVisible(dockBtn_);

    // Transport Row 2 (StageLight — full 44px height!)
    pauseEndBtn_.onClick = [this] { executePauseEnd(); };
    setEndBtn_.onClick = [this] { executeSetEnd(); };
    addAndMakeVisible(pauseEndBtn_);
    addAndMakeVisible(setEndBtn_);

    slStatusLabel_.setText(u8("StageLight: pr\xc3\xbc" "fe \xe2\x80\xa6"), juce::dontSendNotification);
    slStatusLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    addAndMakeVisible(slStatusLabel_);

    slHostEdit_.setText(config_.stageLightHost, false);
    slHostEdit_.onReturnKey = [this] { syncConfigFromUi(); refreshStageLightAsync(true); };
    addAndMakeVisible(slHostEdit_);

    slPortEdit_.setText(juce::String(config_.stageLightPort), false);
    slPortEdit_.onReturnKey = [this] { syncConfigFromUi(); refreshStageLightAsync(true); };
    addAndMakeVisible(slPortEdit_);

    populateSceneCombos(loadedScenes_);
    slSetStartCombo_.onChange = [this] { syncConfigFromUi(); config_.save(); };
    slPauseCombo_.onChange = [this] { syncConfigFromUi(); config_.save(); };
    addAndMakeVisible(slSetStartCombo_);
    addAndMakeVisible(slPauseCombo_);

    slTransitionSlider_.setRange(0.5, 20.0, 0.5);
    slTransitionSlider_.setValue(config_.stageLightTransitionSeconds, juce::dontSendNotification);
    slTransitionSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slTransitionSlider_.onValueChange = [this]
    {
        config_.stageLightTransitionSeconds = slTransitionSlider_.getValue();
        slTransitionLabel_.setText(juce::String(config_.stageLightTransitionSeconds, 1) + " s", juce::dontSendNotification);
    };
    addAndMakeVisible(slTransitionSlider_);

    slTransitionLabel_.setText(juce::String(config_.stageLightTransitionSeconds, 1) + " s", juce::dontSendNotification);
    slTransitionLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    slTransitionLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(slTransitionLabel_);

    slRefreshBtn_.onClick = [this] { syncConfigFromUi(); refreshStageLightAsync(true); };
    addAndMakeVisible(slRefreshBtn_);

    // Middle Zone
    playlistHeaderLabel_.setText("PLAYLIST  (0 Tracks)", juce::dontSendNotification);
    playlistHeaderLabel_.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    addAndMakeVisible(playlistHeaderLabel_);

    addFilesBtn_.onClick = [this] { addAudioFiles(); };
    moveUpBtn_.setButtonText(u8("\xe2\x96\xb2"));
    moveUpBtn_.setTooltip(u8("Ausgew\xc3\xa4hlte Tracks nach oben (Alt+\xe2\x86\x91)"));
    moveUpBtn_.onClick = [this] { moveSelectedTracksByOffset(-1); };
    moveDownBtn_.setButtonText(u8("\xe2\x96\xbc"));
    moveDownBtn_.setTooltip(u8("Ausgew\xc3\xa4hlte Tracks nach unten (Alt+\xe2\x86\x93)"));
    moveDownBtn_.onClick = [this] { moveSelectedTracksByOffset(+1); };
    loadM3uBtn_.onClick = [this] { loadPlaylistDialog(); };
    saveM3uBtn_.onClick = [this] { savePlaylistDialog(); };
    removeBtn_.onClick = [this] { removeSelectedTracks(); };
    clearBtn_.onClick = [this]
    {
        playlist_.clear();
        currentIndex_ = -1;
        waveform_.clear();
        playlistComp_.clearDraggingState();
        playlistComp_.updateContent();
    };
    addAndMakeVisible(addFilesBtn_);
    addAndMakeVisible(moveUpBtn_);
    addAndMakeVisible(moveDownBtn_);
    addAndMakeVisible(loadM3uBtn_);
    addAndMakeVisible(saveM3uBtn_);
    addAndMakeVisible(removeBtn_);
    addAndMakeVisible(clearBtn_);

    playlistComp_.onTrackDoubleClicked = [this](int row) { loadTrackAtIndex(row, true); };
    playlistComp_.onPlayCrossfade = [this](int row) { loadTrackAtIndex(row, true, true); };
    playlistComp_.onQueueNext = [this] { queueSelectedTracksNext(); };
    playlistComp_.onMoveUp = [this] { moveSelectedTracksByOffset(-1); };
    playlistComp_.onMoveDown = [this] { moveSelectedTracksByOffset(+1); };
    playlistComp_.onMoveTop = [this] { moveSelectedTracksToTop(); };
    playlistComp_.onMoveBottom = [this] { moveSelectedTracksToBottom(); };
    playlistComp_.onResetCue = [this] { resetCuesForSelectedTracks(); };
    playlistComp_.onRemoveSelected = [this] { removeSelectedTracks(); };
    playlistComp_.onInternalReorder = [this](const std::vector<int>& indices, int insertIdx)
    {
        reorderTracksToIndex(indices, insertIdx);
    };
    playlistComp_.onFilesDroppedAt = [this](const juce::Array<juce::File>& files, int insertIdx)
    {
        insertDroppedFilesAt(files, insertIdx);
    };
    addAndMakeVisible(playlistComp_);

    playlistBrowser_.onFileActivated = [this](const juce::File& f) { loadPlaylistFile(f, true); };
    playlistBrowser_.onFileAddRequested = [this](const juce::File& f) { loadPlaylistFile(f, false); };
    playlistBrowser_.onFilesAddRequested = [this](const juce::Array<juce::File>& files)
    {
        insertDroppedFilesAt(files, playlist_.size());
    };
    playlistBrowser_.onSavePlaylistHere = [this](const juce::File& dir) { savePlaylistIntoDir(dir); };
    playlistBrowser_.onDirectoryChanged = [this](const juce::File& d) { config_.playlistBrowserPath = d.getFullPathName(); };
    playlistBrowser_.navigateTo(config_.playlistBrowserPath.isNotEmpty()
        ? juce::File(config_.playlistBrowserPath)
        : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory));
    addAndMakeVisible(playlistBrowser_);

    mixerPanel_.loadFromConfig(config_);
    mixerPanel_.onSettingsChanged = [this]
    {
        mixerPanel_.saveToConfig(config_);
        applyDspConfigToAudio();
    };
    addAndMakeVisible(mixerPanel_);

    // Bottom Zone: 2 Audio File Browsers
    leftBrowser_.onFileActivated = [this](const juce::File& f)
    {
        playlist_.addFile(f);
        const int idx = playlist_.size() - 1;
        if (auto* t = playlist_.getMutable(idx))
            t->durationSeconds = audio_.getFileDurationSeconds(f);
        playlistComp_.updateContent();
        loadTrackAtIndex(idx, true);
    };
    leftBrowser_.onFileAddRequested = [this](const juce::File& f)
    {
        juce::Array<juce::File> arr;
        arr.add(f);
        insertDroppedFilesAt(arr, playlist_.size());
    };
    leftBrowser_.onFilesAddRequested = [this](const juce::Array<juce::File>& files)
    {
        insertDroppedFilesAt(files, playlist_.size());
    };
    leftBrowser_.onFilesQueueNextRequested = [this](const juce::Array<juce::File>& files)
    {
        queueBrowserFilesNext(files);
    };
    leftBrowser_.onDirectoryChanged = [this](const juce::File& d)
    {
        config_.leftBrowserPath = d.getFullPathName();
        refreshUsbBarVisualState();
    };
    leftBrowser_.navigateTo(config_.leftBrowserPath.isNotEmpty()
        ? juce::File(config_.leftBrowserPath)
        : juce::File::getSpecialLocation(juce::File::userMusicDirectory));
    addAndMakeVisible(leftBrowser_);

    rightBrowser_.onFileActivated = leftBrowser_.onFileActivated;
    rightBrowser_.onFileAddRequested = leftBrowser_.onFileAddRequested;
    rightBrowser_.onFilesAddRequested = leftBrowser_.onFilesAddRequested;
    rightBrowser_.onFilesQueueNextRequested = leftBrowser_.onFilesQueueNextRequested;
    rightBrowser_.onDirectoryChanged = [this](const juce::File& d) { config_.rightBrowserPath = d.getFullPathName(); };
    rightBrowser_.navigateTo(config_.rightBrowserPath.isNotEmpty()
        ? juce::File(config_.rightBrowserPath)
        : juce::File::getSpecialLocation(juce::File::userHomeDirectory));
    addAndMakeVisible(rightBrowser_);

    // USB-Stick-Schnellzugriff (Tanzgruppen / Faschingsgarden)
    usbBar_.onRefreshRequested = [this] { refreshUsbDrivesAsync(); };
    usbBar_.onOpenInLeftBrowser = [this](const UsbDriveInfo& d) { openUsbDriveInBrowser(d, false); };
    usbBar_.onOpenInRightBrowser = [this](const UsbDriveInfo& d) { openUsbDriveInBrowser(d, true); };
    usbBar_.onAddAllToPlaylist = [this](const UsbDriveInfo& d) { addAllUsbTracksToPlaylist(d); };
    usbBar_.onSafeCopyToPlaylist = [this](const UsbDriveInfo& d) { safeCopyUsbStickToPlaylist(d, false); };
    usbBar_.onRenameAlias = [this](const UsbDriveInfo& d) { promptRenameUsbAlias(d); };
    usbBar_.onResetAlias = [this](const UsbDriveInfo& d) { resetUsbAlias(d); };
    usbBar_.onSafeEject = [this](const UsbDriveInfo& d) { safeEjectUsbDrive(d); };
    usbBar_.onWarningVisibilityChanged = [this] { resized(); };
    addAndMakeVisible(usbBar_);

    // Footer
    statusBarLabel_.setText(audioErr.isEmpty()
        ? u8("Bereit  \xc2\xb7  [Leertaste] Play/Pause  \xc2\xb7  [\xe2\x86\x90/\xe2\x86\x92] \xc2\xb1" "5s  \xc2\xb7  [C] Cue  \xc2\xb7  [G] Start  \xc2\xb7  [F] Fade Out  \xc2\xb7  [X] Crossfade  \xc2\xb7  [D] Moderation  \xc2\xb7  [M] Mute")
        : ("Audio-Hinweis: " + audioErr),
        juce::dontSendNotification);
    statusBarLabel_.setFont(juce::FontOptions(10.5f));
    statusBarLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff64748b));
    addAndMakeVisible(statusBarLabel_);

    remoteLanToggle_.setToggleState(config_.remoteLanEnabled, juce::dontSendNotification);
    remoteLanToggle_.onClick = [this]
    {
        config_.remoteLanEnabled = remoteLanToggle_.getToggleState();
        restartRemoteServer();
        config_.save();
    };
    addAndMakeVisible(remoteLanToggle_);

    remoteQrBtn_.onClick = [this] { openQrDialog(); };
    addAndMakeVisible(remoteQrBtn_);

    showMixerToggle_.setToggleState(config_.showMixerPanel, juce::dontSendNotification);
    showPlBrowserToggle_.setToggleState(config_.showPlaylistBrowser, juce::dontSendNotification);
    showLeftBrowserToggle_.setToggleState(config_.showLeftBrowser, juce::dontSendNotification);
    showRightBrowserToggle_.setToggleState(config_.showRightBrowser, juce::dontSendNotification);

    auto onPanelToggle = [this]
    {
        config_.showMixerPanel = showMixerToggle_.getToggleState();
        config_.showPlaylistBrowser = showPlBrowserToggle_.getToggleState();
        config_.showLeftBrowser = showLeftBrowserToggle_.getToggleState();
        config_.showRightBrowser = showRightBrowserToggle_.getToggleState();
        resized();
        config_.save();
    };
    showMixerToggle_.onClick = onPanelToggle;
    showPlBrowserToggle_.onClick = onPanelToggle;
    showLeftBrowserToggle_.onClick = onPanelToggle;
    showRightBrowserToggle_.onClick = onPanelToggle;
    addAndMakeVisible(showMixerToggle_);
    addAndMakeVisible(showPlBrowserToggle_);
    addAndMakeVisible(showLeftBrowserToggle_);
    addAndMakeVisible(showRightBrowserToggle_);

    applyTheme(config_.themeKey);
    restartRemoteServer();
    updateStatusUi();
    refreshUsbDrivesAsync();

    setSize(1280, 820);
    startTimer(66);
    refreshStageLightAsync(true);
}

MainComponent::~MainComponent()
{
    stopTimer();
    dockWindow_.reset();
    syncConfigFromUi();
    mixerPanel_.saveToConfig(config_);
    config_.save();
    remote_.reset();
    setLookAndFeel(nullptr);
}

void MainComponent::applyTheme(const juce::String& themeKey)
{
    theme_ = findThemeByKey(themeKey);
    lookAndFeel_.applyTheme(theme_);

    brandSubLabel_.setColour(juce::Label::textColourId, theme_.getAccent());
    remainingDisplayLabel_.setColour(juce::Label::textColourId, theme_.getAccent());
    zoomValueLabel_.setColour(juce::Label::textColourId, theme_.getAccent());
    playlistHeaderLabel_.setColour(juce::Label::textColourId, theme_.getAccent());
    remoteQrBtn_.setColour(juce::TextButton::textColourOffId, theme_.getAccent());

    vuMeter_.setTheme(theme_);
    waveform_.setTheme(theme_);
    mixerPanel_.setTheme(theme_);
    playlistComp_.setTheme(theme_);
    usbBar_.setTheme(theme_);
    playlistBrowser_.setTheme(theme_);
    leftBrowser_.setTheme(theme_);
    rightBrowser_.setTheme(theme_);
    if (dockWindow_ != nullptr)
        dockWindow_->content().setTheme(theme_);

    updateHeroButtonStyles();
    repaint();
    playlistComp_.repaint();
}

void MainComponent::updateHeroButtonStyles()
{
    const bool playing = audio_.isPlaying();
    const bool fading = audio_.isFadingOut();
    const bool mod = audio_.isModerationActive();

    playPauseBtn_.setNeonGlow(theme_.isNeonGlow);
    playPauseBtn_.setIcon(playing ? VectorIcon::Pause : VectorIcon::Play);
    playPauseBtn_.setLabels(playing ? "PAUSE" : "PLAY");
    playPauseBtn_.setStyleColours(playing ? juce::Colour(0xff059669) : theme_.getAccentDark(),
                                  playing ? juce::Colour(0xff34d399) : theme_.getAccent(),
                                  juce::Colours::white, juce::Colours::white, juce::Colour(0xffe2e8f0));

    crossfadeBtn_.setNeonGlow(theme_.isNeonGlow);
    crossfadeBtn_.setLabels(u8("\xc3\x9c" "BERBLENDEN"));
    crossfadeBtn_.setStyleColours(theme_.getAccentSoft(), theme_.getAccent(), theme_.getAccent(), juce::Colour(0xfff8fafc), juce::Colour(0xffcbd5e1));

    fadeOutBtn_.setNeonGlow(theme_.isNeonGlow);
    fadeOutBtn_.setActiveState(fading);
    if (fading)
    {
        const int pct = static_cast<int>(std::llround((1.0f - audio_.getFadeOutProgress()) * 100.0f));
        fadeOutBtn_.setLabels("FADING " + juce::String(pct) + "%");
    }
    else
    {
        fadeOutBtn_.setLabels("FADE OUT");
    }
    fadeOutBtn_.setStyleColours(theme_.getAccent2Soft(), theme_.getAccent2(), theme_.getAccent2(), juce::Colour(0xfff8fafc), juce::Colour(0xffcbd5e1));

    moderationBtn_.setNeonGlow(theme_.isNeonGlow);
    moderationBtn_.setActiveState(mod);
    moderationBtn_.setLabels(mod ? "REDUZIERT" : "MODERATION",
                             mod ? ("Aktiv (" + juce::String(config_.moderationDuckDb, 0) + " dB)")
                                 : (u8("Normal (\xe2\x86\x92 ") + juce::String(config_.moderationDuckDb, 0) + " dB)"));
    moderationBtn_.setStyleColours(mod ? theme_.getAccent2Soft() : theme_.getBgHeader(),
                                   mod ? theme_.getAccent2() : theme_.getBorder(),
                                   mod ? theme_.getAccent2() : juce::Colour(0xffcbd5e1),
                                   juce::Colours::white, juce::Colour(0xff94a3b8));

    pauseEndBtn_.setLabels("PAUSE ENDE", "Fade-Out + Set-Start");
    pauseEndBtn_.setStyleColours(juce::Colour(0xff3b2510), juce::Colour(0xfff59e0b), juce::Colour(0xfffbbf24),
                                 juce::Colour(0xfffef3c7), juce::Colour(0xfffcd34d));

    setEndBtn_.setLabels("SET ENDE", "Fade-In + Pause-Licht");
    setEndBtn_.setStyleColours(juce::Colour(0xff102c3d), juce::Colour(0xff38bdf8), juce::Colour(0xff7dd3fc),
                               juce::Colour(0xffe0f2fe), juce::Colour(0xff7dd3fc));
}

void MainComponent::applyDspConfigToAudio()
{
    audio_.setVolume(config_.volume);
    audio_.setMuted(config_.muted);
    audio_.setGainEnabled(config_.gainEnabled);
    audio_.setGainDb(config_.gainDb);
    audio_.setModerationDuckDb(config_.moderationDuckDb);
    audio_.setPanEnabled(config_.panEnabled);
    audio_.setPan(config_.pan);
    audio_.setEqEnabled(config_.eqEnabled);
    for (int i = 0; i < 5; ++i)
        audio_.setEqBandDb(i, config_.eqGainsDb[static_cast<size_t>(i)]);
    audio_.setCrossfadeEnabled(config_.crossfadeEnabled && config_.trackEndAction == TrackEndAction::AutoPlayNext);
    audio_.setCrossfadeSeconds(config_.crossfadeSeconds);
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(theme_.getBgPrimary());
    g.setColour(theme_.getAccent());
    g.fillRect(0, 0, getWidth(), 3);

    // Subtle zone card backgrounds
    const auto pad = 10.0f;
    const float w = static_cast<float>(getWidth()) - pad * 2.0f;
    // Header card
    g.setColour(theme_.getBgPanel());
    g.fillRoundedRectangle(pad, 10.0f, w, 46.0f, 7.0f);
    g.setColour(theme_.getBorder());
    g.drawRoundedRectangle(pad + 0.5f, 10.5f, w - 1.0f, 45.0f, 7.0f, 1.0f);

    // Brand badge box
    const juce::Rectangle<float> badge(pad + 8.0f, 17.0f, 44.0f, 32.0f);
    g.setColour(theme_.getAccentDark());
    g.fillRoundedRectangle(badge, 5.0f);
    g.setColour(theme_.getAccent());
    g.drawRoundedRectangle(badge, 5.0f, 1.0f);
    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    g.drawText("WD " + juce::String(config_.instanceNumber), badge, juce::Justification::centred);
}

void MainComponent::resized()
{
    auto r = getLocalBounds().reduced(10);
    r.removeFromTop(3);

    // 1. Header bar (zero overlap!)
    auto hdr = r.removeFromTop(42).reduced(8, 5);
    hdr.removeFromLeft(52); // badge painted in paint()
    auto brandCol = hdr.removeFromLeft(96);
    brandTitleLabel_.setBounds(brandCol.removeFromTop(18));
    brandSubLabel_.setBounds(brandCol);
    hdr.removeFromLeft(8);
    audioSetupBtn_.setBounds(hdr.removeFromLeft(94));
    hdr.removeFromLeft(8);
    themeCombo_.setBounds(hdr.removeFromLeft(182));

    // Right side of header: Volume % + Slider + Mute + dedicated VU Meter
    volumeLabel_.setBounds(hdr.removeFromRight(38));
    volumeSlider_.setBounds(hdr.removeFromRight(92));
    hdr.removeFromRight(6);
    muteBtn_.setBounds(hdr.removeFromRight(52));
    hdr.removeFromRight(8);
    vuMeter_.setBounds(hdr.removeFromRight(108).reduced(0, 4));

    r.removeFromTop(8);

    // 2. Player Hero: Now Playing + Waveform + Cue/Zoom bar
    auto trackRow = r.removeFromTop(40);
    auto timeCol = trackRow.removeFromRight(220);
    remainingDisplayLabel_.setBounds(timeCol.removeFromRight(88));
    timeDisplayLabel_.setBounds(timeCol);
    nowPlayingTitleLabel_.setBounds(trackRow.removeFromTop(22));
    nowPlayingSubLabel_.setBounds(trackRow);

    r.removeFromTop(4);
    const int wfHeight = getHeight() < 700 ? 96 : 122;
    waveform_.setBounds(r.removeFromTop(wfHeight));
    r.removeFromTop(4);

    auto cueZoomRow = r.removeFromTop(26);
    addCueBtn_.setBounds(cueZoomRow.removeFromLeft(82)); cueZoomRow.removeFromLeft(4);
    prevCueBtn_.setBounds(cueZoomRow.removeFromLeft(78)); cueZoomRow.removeFromLeft(4);
    nextCueBtn_.setBounds(cueZoomRow.removeFromLeft(84)); cueZoomRow.removeFromLeft(4);
    startCueBtn_.setBounds(cueZoomRow.removeFromLeft(74)); cueZoomRow.removeFromLeft(4);
    clearCuesBtn_.setBounds(cueZoomRow.removeFromLeft(64));

    zoomValueLabel_.setBounds(cueZoomRow.removeFromRight(36));
    zoomResetBtn_.setBounds(cueZoomRow.removeFromRight(34)); cueZoomRow.removeFromRight(3);
    zoomInBtn_.setBounds(cueZoomRow.removeFromRight(24)); cueZoomRow.removeFromRight(3);
    zoomSlider_.setBounds(cueZoomRow.removeFromRight(90)); cueZoomRow.removeFromRight(3);
    zoomOutBtn_.setBounds(cueZoomRow.removeFromRight(24));

    r.removeFromTop(8);

    // 3. Transport Row 1 (44px Hero buttons + Utility)
    auto tRow1 = r.removeFromTop(44);
    auto utilArea = tRow1.removeFromRight(498);
    dockBtn_.setBounds(utilArea.removeFromRight(76).reduced(0, 3)); utilArea.removeFromRight(4);
    trackEndCombo_.setBounds(utilArea.removeFromRight(128).reduced(0, 3)); utilArea.removeFromRight(4);
    shuffleBtn_.setBounds(utilArea.removeFromRight(52).reduced(0, 3)); utilArea.removeFromRight(4);
    repeatBtn_.setBounds(utilArea.removeFromRight(78).reduced(0, 3)); utilArea.removeFromRight(4);
    nextBtn_.setBounds(utilArea.removeFromRight(52).reduced(0, 3)); utilArea.removeFromRight(3);
    stopBtn_.setBounds(utilArea.removeFromRight(44).reduced(0, 3)); utilArea.removeFromRight(3);
    prevBtn_.setBounds(utilArea.removeFromRight(44).reduced(0, 3));

    tRow1.removeFromRight(8);
    const int heroGap = 6;
    const int hw = (tRow1.getWidth() - heroGap * 3 - 54 * 2) / 4;
    playPauseBtn_.setBounds(tRow1.removeFromLeft(hw)); tRow1.removeFromLeft(heroGap);
    crossfadeBtn_.setBounds(tRow1.removeFromLeft(hw)); tRow1.removeFromLeft(3);
    cfTimeCombo_.setBounds(tRow1.removeFromLeft(51).reduced(0, 3)); tRow1.removeFromLeft(heroGap);
    fadeOutBtn_.setBounds(tRow1.removeFromLeft(hw)); tRow1.removeFromLeft(3);
    foTimeCombo_.setBounds(tRow1.removeFromLeft(51).reduced(0, 3)); tRow1.removeFromLeft(heroGap);
    moderationBtn_.setBounds(tRow1);

    r.removeFromTop(6);

    // 3b. Transport Row 2 (PAUSE ENDE + SET ENDE equal 44px height + StageLight controls)
    auto tRow2 = r.removeFromTop(44);
    auto slCfg = tRow2.removeFromRight(532);
    slRefreshBtn_.setBounds(slCfg.removeFromRight(62).reduced(0, 6)); slCfg.removeFromRight(4);
    slTransitionLabel_.setBounds(slCfg.removeFromRight(40));
    slTransitionSlider_.setBounds(slCfg.removeFromRight(72)); slCfg.removeFromRight(5);
    const int scW = 104;
    slPauseCombo_.setBounds(slCfg.removeFromRight(scW).reduced(0, 6)); slCfg.removeFromRight(4);
    slSetStartCombo_.setBounds(slCfg.removeFromRight(scW).reduced(0, 6)); slCfg.removeFromRight(4);
    slPortEdit_.setBounds(slCfg.removeFromRight(46).reduced(0, 6)); slCfg.removeFromRight(3);
    slHostEdit_.setBounds(slCfg.removeFromRight(86).reduced(0, 6));
    slStatusLabel_.setBounds(slCfg);

    tRow2.removeFromRight(8);
    const int halfSl = (tRow2.getWidth() - heroGap) / 2;
    pauseEndBtn_.setBounds(tRow2.removeFromLeft(halfSl));
    tRow2.removeFromLeft(heroGap);
    setEndBtn_.setBounds(tRow2);

    r.removeFromTop(8);

    // 5. Footer bar
    auto footer = r.removeFromBottom(26);
    showRightBrowserToggle_.setBounds(footer.removeFromRight(80)); footer.removeFromRight(4);
    showLeftBrowserToggle_.setBounds(footer.removeFromRight(80)); footer.removeFromRight(4);
    showPlBrowserToggle_.setBounds(footer.removeFromRight(78)); footer.removeFromRight(4);
    showMixerToggle_.setBounds(footer.removeFromRight(66)); footer.removeFromRight(8);
    remoteQrBtn_.setBounds(footer.removeFromRight(176)); footer.removeFromRight(6);
    remoteLanToggle_.setBounds(footer.removeFromRight(66)); footer.removeFromRight(8);
    statusBarLabel_.setBounds(footer);

    r.removeFromBottom(6);

    // 4. Bottom 2 Audio Browsers (if visible) + USB-Stick Bar directly above them
    const bool anyBottom = config_.showLeftBrowser || config_.showRightBrowser;
    leftBrowser_.setVisible(config_.showLeftBrowser);
    rightBrowser_.setVisible(config_.showRightBrowser);
    if (anyBottom)
    {
        auto bArea = r.removeFromBottom(juce::jmax(135, r.getHeight() * 44 / 100));
        r.removeFromBottom(5);
        if (config_.showLeftBrowser && config_.showRightBrowser)
        {
            const int bw = (bArea.getWidth() - 6) / 2;
            leftBrowser_.setBounds(bArea.removeFromLeft(bw));
            bArea.removeFromLeft(6);
            rightBrowser_.setBounds(bArea);
        }
        else if (config_.showLeftBrowser)
            leftBrowser_.setBounds(bArea);
        else
            rightBrowser_.setBounds(bArea);
    }

    usbBar_.setBounds(r.removeFromBottom(usbBar_.getPreferredHeight()));
    r.removeFromBottom(6);

    // Middle Zone: Playlist + PlaylistBrowser + Mixer Rack
    mixerPanel_.setVisible(config_.showMixerPanel);
    playlistBrowser_.setVisible(config_.showPlaylistBrowser);

    if (config_.showMixerPanel)
    {
        mixerPanel_.setBounds(r.removeFromRight(290));
        r.removeFromRight(6);
    }
    if (config_.showPlaylistBrowser)
    {
        playlistBrowser_.setBounds(r.removeFromRight(juce::jmax(260, r.getWidth() * 38 / 100)));
        r.removeFromRight(6);
    }

    auto plTop = r.removeFromTop(26);
    clearBtn_.setBounds(plTop.removeFromRight(58)); plTop.removeFromRight(3);
    removeBtn_.setBounds(plTop.removeFromRight(72)); plTop.removeFromRight(3);
    saveM3uBtn_.setBounds(plTop.removeFromRight(72)); plTop.removeFromRight(3);
    loadM3uBtn_.setBounds(plTop.removeFromRight(56)); plTop.removeFromRight(3);
    moveDownBtn_.setBounds(plTop.removeFromRight(28)); plTop.removeFromRight(2);
    moveUpBtn_.setBounds(plTop.removeFromRight(28)); plTop.removeFromRight(3);
    addFilesBtn_.setBounds(plTop.removeFromRight(74)); plTop.removeFromRight(6);
    playlistHeaderLabel_.setBounds(plTop);
    r.removeFromTop(3);
    playlistComp_.setBounds(r);
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if (key.getModifiers().isAltDown())
    {
        if (key.isKeyCode(juce::KeyPress::upKey))   { moveSelectedTracksByOffset(-1); return true; }
        if (key.isKeyCode(juce::KeyPress::downKey)) { moveSelectedTracksByOffset(+1); return true; }
        if (key.isKeyCode(juce::KeyPress::homeKey)) { moveSelectedTracksToTop(); return true; }
        if (key.isKeyCode(juce::KeyPress::endKey))  { moveSelectedTracksToBottom(); return true; }
    }
    if (key.isKeyCode(juce::KeyPress::deleteKey) || key.isKeyCode(juce::KeyPress::backspaceKey))
    {
        removeSelectedTracks();
        return true;
    }
    if (key == juce::KeyPress::spaceKey) { playPauseBtn_.onClick(); return true; }
    if (key == juce::KeyPress::leftKey)  { audio_.seek(juce::jmax(0.0, audio_.getPositionSeconds() - 5.0)); return true; }
    if (key == juce::KeyPress::rightKey) { audio_.seek(audio_.getPositionSeconds() + 5.0); return true; }
    const auto c = juce::CharacterFunctions::toLowerCase(key.getTextCharacter());
    if (c == 'c') { addCueAtPosition(audio_.getPositionSeconds()); return true; }
    if (c == 'g') { jumpToStartCue(); return true; }
    if (c == 'f') { fadeOutBtn_.onClick(); return true; }
    if (c == 'x') { crossfadeBtn_.onClick(); return true; }
    if (c == 'd') { moderationBtn_.onClick(); return true; }
    if (c == 'm') { muteBtn_.triggerClick(); return true; }
    return false;
}

bool MainComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& p : files)
    {
        const juce::File f(p);
        if (f.isDirectory() || PlaylistModel::isSupportedAudioFile(f) || PlaylistModel::isSupportedPlaylistFile(f))
            return true;
    }
    return false;
}

void MainComponent::filesDropped(const juce::StringArray& files, int, int)
{
    juce::Array<juce::File> fileArr;
    for (const auto& p : files)
        fileArr.add(juce::File(p));
    insertDroppedFilesAt(fileArr, playlist_.size());
}

void MainComponent::loadTrackAtIndex(int index, bool autoPlay, bool crossfade, double fadeInSeconds)
{
    auto* t = playlist_.getMutable(index);
    if (t == nullptr) return;
    const juce::File f(t->filePath);
    if (!f.existsAsFile())
    {
        statusBarLabel_.setText("Datei nicht gefunden: " + t->filePath, juce::dontSendNotification);
        return;
    }

    for (auto& item : playlist_.items()) item.isPlaying = false;
    const bool ok = (crossfade && audio_.isPlaying())
        ? audio_.crossfadeToTrack(f, t->getPrimaryCueSeconds(), config_.crossfadeSeconds)
        : audio_.loadTrack(f, autoPlay, t->getPrimaryCueSeconds(), fadeInSeconds);

    if (ok)
    {
        currentIndex_ = index;
        t->isPlaying = true;
        if (t->durationSeconds <= 0.0)
            t->durationSeconds = audio_.getDurationSeconds();
        nowPlayingTitleLabel_.setText(t->title, juce::dontSendNotification);
        nowPlayingSubLabel_.setText((t->artist.isNotEmpty() ? (t->artist + "  |  ") : juce::String()) + t->formatLabel, juce::dontSendNotification);
        playlistComp_.selectSingleRow(index);
        playlistComp_.repaint();
        statusBarLabel_.setText((autoPlay ? "Spielt: " : "Geladen: ") + t->getDisplayTitle(), juce::dontSendNotification);
        extractWaveformAsync(f, ++waveformReqId_);
    }
}

void MainComponent::extractWaveformAsync(const juce::File& file, uint64_t requestId)
{
    waveform_.setLoading(true);
    juce::Component::SafePointer<MainComponent> safeThis(this);
    std::thread([safeThis, file, requestId]
    {
        auto data = WaveDeckAudioEngine::extractWaveformPeaks(file, 1600);
        juce::MessageManager::callAsync([safeThis, data = std::move(data), requestId]
        {
            if (safeThis == nullptr || safeThis->waveformReqId_.load() != requestId)
                return;
            safeThis->waveform_.setWaveformData(data);
        });
    }).detach();
}

void MainComponent::addCueAtPosition(double posSeconds)
{
    auto* t = playlist_.getMutable(currentIndex_);
    if (t == nullptr) return;
    const auto& c = t->addCue(posSeconds);
    statusBarLabel_.setText("Cue \"" + c.name + "\" bei " + TrackItem::formatTimePrecise(c.positionSeconds) + " gesetzt.", juce::dontSendNotification);
}

void MainComponent::jumpToPrevCue()
{
    const auto* t = playlist_.get(currentIndex_);
    if (t == nullptr || t->cues.empty()) return;
    const double pos = audio_.getPositionSeconds();
    double target = t->cues.front().positionSeconds;
    for (const auto& c : t->cues)
        if (c.positionSeconds < pos - 0.8) target = c.positionSeconds;
    audio_.seek(target);
}

void MainComponent::jumpToNextCue()
{
    const auto* t = playlist_.get(currentIndex_);
    if (t == nullptr || t->cues.empty()) return;
    const double pos = audio_.getPositionSeconds();
    for (const auto& c : t->cues)
    {
        if (c.positionSeconds > pos + 0.25)
        {
            audio_.seek(c.positionSeconds);
            return;
        }
    }
}

void MainComponent::jumpToStartCue()
{
    const auto* t = playlist_.get(currentIndex_);
    if (t == nullptr) return;
    audio_.seek(t->getPrimaryCueSeconds());
}

void MainComponent::removeLastCue()
{
    if (auto* t = playlist_.getMutable(currentIndex_))
    {
        t->clearCues();
        statusBarLabel_.setText(u8("Alle Cues dieses Tracks gel\xc3\xb6scht."), juce::dontSendNotification);
    }
}

void MainComponent::executePauseEnd()
{
    syncConfigFromUi();
    const double sec = config_.stageLightTransitionSeconds;
    const int fadeMs = static_cast<int>(std::llround(sec * 1000.0));
    const auto host = config_.stageLightHost;
    const int port = config_.stageLightPort;
    const auto sceneId = config_.stageLightSetStartSceneId;

    const bool audioFading = audio_.isPlaying();
    if (audioFading)
        audio_.startFadeOut(sec);

    juce::Component::SafePointer<MainComponent> safeThis(this);
    std::thread([safeThis, host, port, sceneId, fadeMs, sec, audioFading]
    {
        StageLightClient client(1500);
        const auto res = client.activateScene(host, port, sceneId, fadeMs);
        juce::MessageManager::callAsync([safeThis, res, sceneId, sec, audioFading]
        {
            if (safeThis == nullptr) return;
            safeThis->stageLightConnected_.store(res.ok);
            safeThis->slStatusLabel_.setText(res.ok ? ("Online: " + sceneId) : "StageLight Offline", juce::dontSendNotification);
            safeThis->slStatusLabel_.setColour(juce::Label::textColourId, res.ok ? juce::Colour(0xff34d399) : juce::Colour(0xfff87171));
            safeThis->statusBarLabel_.setText(
                res.ok
                    ? ("Pause Ende (" + juce::String(sec, 1) + " s): " + (audioFading ? "Audio Fade-Out + " : "") + "StageLight " + sceneId)
                    : (u8("Pause Ende (") + juce::String(sec, 1) + u8(" s): Audio Fade-Out l\xc3\xa4uft \xe2\x80\x94 StageLight offline.")),
                juce::dontSendNotification);
        });
    }).detach();
}

void MainComponent::executeSetEnd()
{
    syncConfigFromUi();
    const double sec = config_.stageLightTransitionSeconds;
    const int fadeMs = static_cast<int>(std::llround(sec * 1000.0));
    const auto host = config_.stageLightHost;
    const int port = config_.stageLightPort;
    const auto sceneId = config_.stageLightPauseSceneId;

    if (audio_.isPlaying() && audio_.isFadingOut())
    {
        audio_.cancelFadeOut();
        audio_.playWithFadeIn(sec);
    }
    else if (!audio_.isPlaying() && currentIndex_ >= 0 &&
             audio_.getPositionSeconds() < juce::jmax(0.0, audio_.getDurationSeconds() - 1.0))
    {
        audio_.playWithFadeIn(sec);
    }
    else
    {
        const int next = playlist_.getNextIndex(currentIndex_, true, config_.shuffleEnabled);
        if (next >= 0) loadTrackAtIndex(next, true, false, sec);
    }

    juce::Component::SafePointer<MainComponent> safeThis(this);
    std::thread([safeThis, host, port, sceneId, fadeMs, sec]
    {
        StageLightClient client(1500);
        const auto res = client.activateScene(host, port, sceneId, fadeMs);
        juce::MessageManager::callAsync([safeThis, res, sceneId, sec]
        {
            if (safeThis == nullptr) return;
            safeThis->stageLightConnected_.store(res.ok);
            safeThis->slStatusLabel_.setText(res.ok ? ("Online: " + sceneId) : "StageLight Offline", juce::dontSendNotification);
            safeThis->slStatusLabel_.setColour(juce::Label::textColourId, res.ok ? juce::Colour(0xff34d399) : juce::Colour(0xfff87171));
            safeThis->statusBarLabel_.setText(
                res.ok
                    ? ("Set Ende (" + juce::String(sec, 1) + " s): Audio Fade-In + StageLight " + sceneId)
                    : (u8("Set Ende (") + juce::String(sec, 1) + u8(" s): Audio Fade-In l\xc3\xa4uft \xe2\x80\x94 StageLight offline.")),
                juce::dontSendNotification);
        });
    }).detach();
}

void MainComponent::refreshStageLightAsync(bool forceLoadScenes)
{
    if (stageLightPollBusy_.exchange(true))
        return;

    const auto host = config_.stageLightHost;
    const int port = config_.stageLightPort;
    juce::Component::SafePointer<MainComponent> safeThis(this);
    std::thread([safeThis, host, port, forceLoadScenes]
    {
        StageLightClient client(1500);
        const auto status = client.checkStatus(host, port);
        StageLightScenesResult scenesRes;
        if (status.ok && forceLoadScenes)
            scenesRes = client.fetchScenes(host, port);

        juce::MessageManager::callAsync([safeThis, status, scenesRes, forceLoadScenes]
        {
            if (safeThis == nullptr) return;
            safeThis->stageLightPollBusy_.store(false);
            const bool wasConnected = safeThis->stageLightConnected_.exchange(status.ok);
            safeThis->slStatusLabel_.setText(status.ok ? "StageLight Online" : "StageLight Offline", juce::dontSendNotification);
            safeThis->slStatusLabel_.setColour(juce::Label::textColourId, status.ok ? juce::Colour(0xff34d399) : juce::Colour(0xfff87171));
            if (status.ok && forceLoadScenes && !scenesRes.scenes.empty())
                safeThis->populateSceneCombos(scenesRes.scenes);
            else if (status.ok && !wasConnected)
                safeThis->refreshStageLightAsync(true);
        });
    }).detach();
}

void MainComponent::populateSceneCombos(const std::vector<StageLightSceneItem>& scenes)
{
    loadedScenes_ = scenes.empty() ? StageLightClient::getDefaultFallbackScenes() : scenes;
    slSetStartCombo_.clear(juce::dontSendNotification);
    slPauseCombo_.clear(juce::dontSendNotification);

    int startItemId = 0;
    int pauseItemId = 0;
    for (size_t i = 0; i < loadedScenes_.size(); ++i)
    {
        const int id = static_cast<int>(i + 1);
        slSetStartCombo_.addItem(loadedScenes_[i].name, id);
        slPauseCombo_.addItem(loadedScenes_[i].name, id);
        if (loadedScenes_[i].id == config_.stageLightSetStartSceneId) startItemId = id;
        if (loadedScenes_[i].id == config_.stageLightPauseSceneId) pauseItemId = id;
    }
    slSetStartCombo_.setSelectedId(startItemId > 0 ? startItemId : 1, juce::dontSendNotification);
    slPauseCombo_.setSelectedId(pauseItemId > 0 ? pauseItemId : juce::jmin(2, static_cast<int>(loadedScenes_.size())), juce::dontSendNotification);
}

void MainComponent::toggleTransportDock()
{
    if (dockWindow_ != nullptr)
    {
        dockWindow_.reset();
        dockBtn_.setButtonText("Abdocken");
        config_.save();
        return;
    }

    dockWindow_ = std::make_unique<TransportDockWindow>(
        "WaveDeck [" + juce::String(config_.instanceNumber) + u8("] \xe2\x80\x94 Live Touch-Dock"),
        config_, lookAndFeel_);
    auto& dc = dockWindow_->content();
    dc.onPlayPause = [this] { playPauseBtn_.onClick(); };
    dc.onCrossfade = [this] { crossfadeBtn_.onClick(); };
    dc.onFadeOut = [this] { fadeOutBtn_.onClick(); };
    dc.onModeration = [this] { moderationBtn_.onClick(); };
    dc.onPauseEnd = [this] { executePauseEnd(); };
    dc.onSetEnd = [this] { executeSetEnd(); };
    dc.onPrev = [this] { prevBtn_.onClick(); };
    dc.onStop = [this] { stopBtn_.onClick(); };
    dc.onNext = [this] { nextBtn_.onClick(); };
    dc.onRedock = [this] { toggleTransportDock(); };
    dc.onConfigChanged = [this] { config_.save(); };
    dc.onTopmostChanged = [this](bool top) { if (dockWindow_ != nullptr) dockWindow_->setAlwaysOnTop(top); };
    dockWindow_->onClosedByUser = [this] { toggleTransportDock(); };
    dockBtn_.setButtonText("Andocken");
}

void MainComponent::syncConfigFromUi()
{
    config_.stageLightHost = slHostEdit_.getText().trim().isNotEmpty() ? slHostEdit_.getText().trim() : "127.0.0.1";
    const int p = slPortEdit_.getText().getIntValue();
    config_.stageLightPort = (p >= 1 && p <= 65535) ? p : 8090;
    config_.stageLightTransitionSeconds = slTransitionSlider_.getValue();

    const int sIdx = slSetStartCombo_.getSelectedId() - 1;
    if (sIdx >= 0 && sIdx < static_cast<int>(loadedScenes_.size()))
        config_.stageLightSetStartSceneId = loadedScenes_[static_cast<size_t>(sIdx)].id;
    const int pIdx = slPauseCombo_.getSelectedId() - 1;
    if (pIdx >= 0 && pIdx < static_cast<int>(loadedScenes_.size()))
        config_.stageLightPauseSceneId = loadedScenes_[static_cast<size_t>(pIdx)].id;
}

void MainComponent::openAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent(audio_.getDeviceManager(), 0, 0, 2, 2, false, false, true, false);
    selector->setSize(500, 340);
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(selector);
    opts.dialogTitle = "WaveDeck Audio-Setup (ALSA / JACK)";
    opts.dialogBackgroundColour = theme_.getBgPanel();
    opts.useNativeTitleBar = true;
    opts.launchAsync();
}

juce::String MainComponent::getPrimaryRemoteUrl() const
{
    const int port = (remote_ != nullptr) ? remote_->getPort() : (RemoteServer::kBasePort + config_.instanceNumber);
    if (remote_ != nullptr && remote_->isLanBound())
    {
        const auto ip = juce::IPAddress::getLocalAddress().toString();
        if (ip.isNotEmpty())
            return "http://" + ip + ":" + juce::String(port);
    }
    return "http://127.0.0.1:" + juce::String(port);
}

void MainComponent::updateFooterUrlButton()
{
    if (remote_ == nullptr || !remote_->isRunning())
    {
        remoteQrBtn_.setButtonText("Remote offline");
        return;
    }
    remoteQrBtn_.setButtonText("QR " + getPrimaryRemoteUrl().fromFirstOccurrenceOf("://", false, false));
}

void MainComponent::openQrDialog()
{
    auto* qr = new QrDialogComponent(getPrimaryRemoteUrl(), theme_);
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(qr);
    opts.dialogTitle = "WaveDeck Tablet Web-Remote QR";
    opts.dialogBackgroundColour = theme_.getBgPanel();
    opts.useNativeTitleBar = true;
    opts.launchAsync();
}

void MainComponent::restartRemoteServer()
{
    remote_ = std::make_unique<RemoteServer>(
        config_.instanceNumber,
        [this]
        {
            std::lock_guard<std::mutex> lock(snapshotMutex_);
            return latestSnapshot_;
        },
        [this](const juce::String& cmd, const juce::StringPairArray& q)
        {
            return handleRemoteCommand(cmd, q);
        });
    remote_->start(config_.remoteLanEnabled);
    updateFooterUrlButton();
}

void MainComponent::addAudioFiles()
{
    fileChooser_ = std::make_unique<juce::FileChooser>(u8("Audio-Dateien hinzuf\xc3\xbcgen"),
        juce::File::getSpecialLocation(juce::File::userMusicDirectory), PlaylistModel::getAudioWildcardPattern());
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this](const juce::FileChooser& fc)
                              {
                                  insertDroppedFilesAt(fc.getResults(), playlist_.size());
                              });
}

void MainComponent::insertDroppedFilesAt(const juce::Array<juce::File>& files, int insertIndex)
{
    const int clampedInsert = juce::jlimit(0, playlist_.size(), insertIndex);
    const int inserted = playlist_.insertFilesAt(clampedInsert, files, currentIndex_);
    if (inserted <= 0)
        return;

    for (int i = clampedInsert; i < clampedInsert + inserted; ++i)
    {
        if (auto* t = playlist_.getMutable(i))
        {
            if (t->durationSeconds <= 0.0)
                t->durationSeconds = audio_.getFileDurationSeconds(juce::File(t->filePath));
        }
    }

    playlistComp_.updateContent();
    playlistComp_.selectRows(clampedInsert, inserted);
    statusBarLabel_.setText(
        juce::String(inserted) + (inserted == 1 ? " Track bei Pos. #" : " Tracks bei Pos. #")
            + juce::String(clampedInsert + 1) + u8(" eingef\xc3\xbcgt."),
        juce::dontSendNotification);
}

void MainComponent::reorderTracksToIndex(const std::vector<int>& indices, int insertIndex)
{
    const auto res = playlist_.moveIndicesToIndex(indices, insertIndex, currentIndex_);
    if (!res.changed)
        return;
    currentIndex_ = res.newCurrentIndex;
    playlistComp_.updateContent();
    playlistComp_.selectRows(res.newStartIndex, res.movedCount);
    statusBarLabel_.setText(
        juce::String(res.movedCount) + (res.movedCount == 1 ? " Track nach Pos. #" : " Tracks nach Pos. #")
            + juce::String(res.newStartIndex + 1) + " verschoben.",
        juce::dontSendNotification);
}

void MainComponent::moveSelectedTracksByOffset(int delta)
{
    const auto selected = playlistComp_.getSelectedIndices();
    if (selected.empty())
        return;

    const auto res = playlist_.moveIndicesByOffset(selected, delta, currentIndex_);
    if (!res.changed)
        return;

    const int n = playlist_.size();
    auto ordered = selected;
    std::sort(ordered.begin(), ordered.end());
    if (delta < 0)
    {
        for (size_t i = 0; i < ordered.size(); ++i)
        {
            const int target = ordered[i] - 1;
            if (target >= 0 && !(i > 0 && ordered[i - 1] == target))
                ordered[i] = target;
        }
    }
    else
    {
        for (int i = static_cast<int>(ordered.size()) - 1; i >= 0; --i)
        {
            const size_t ui = static_cast<size_t>(i);
            const int target = ordered[ui] + 1;
            if (target < n && !(ui + 1 < ordered.size() && ordered[ui + 1] == target))
                ordered[ui] = target;
        }
    }

    currentIndex_ = res.newCurrentIndex;
    playlistComp_.updateContent();
    playlistComp_.setSelectedIndices(ordered);
}

void MainComponent::moveSelectedTracksToTop()
{
    const auto selected = playlistComp_.getSelectedIndices();
    if (selected.empty()) return;
    const auto res = playlist_.moveIndicesToTop(selected, currentIndex_);
    if (!res.changed) return;
    currentIndex_ = res.newCurrentIndex;
    playlistComp_.updateContent();
    playlistComp_.selectRows(res.newStartIndex, res.movedCount);
}

void MainComponent::moveSelectedTracksToBottom()
{
    const auto selected = playlistComp_.getSelectedIndices();
    if (selected.empty()) return;
    const auto res = playlist_.moveIndicesToBottom(selected, currentIndex_);
    if (!res.changed) return;
    currentIndex_ = res.newCurrentIndex;
    playlistComp_.updateContent();
    playlistComp_.selectRows(res.newStartIndex, res.movedCount);
}

void MainComponent::queueSelectedTracksNext()
{
    const auto selected = playlistComp_.getSelectedIndices();
    if (selected.empty()) return;
    const auto res = playlist_.moveIndicesAfterReference(selected, currentIndex_, currentIndex_);
    if (!res.changed) return;
    currentIndex_ = res.newCurrentIndex;
    playlistComp_.updateContent();
    playlistComp_.selectRows(res.newStartIndex, res.movedCount);
    statusBarLabel_.setText(
        juce::String(res.movedCount) + u8(" Track(s) als N\xc3\xa4" "chstes eingereiht."),
        juce::dontSendNotification);
}

void MainComponent::queueBrowserFilesNext(const juce::Array<juce::File>& files)
{
    const int insertPos = (currentIndex_ >= 0 && currentIndex_ < playlist_.size()) ? (currentIndex_ + 1) : 0;
    insertDroppedFilesAt(files, insertPos);
}

void MainComponent::resetCuesForSelectedTracks()
{
    const auto selected = playlistComp_.getSelectedIndices();
    for (int idx : selected)
    {
        if (auto* t = playlist_.getMutable(idx))
            t->clearCues();
    }
    playlistComp_.repaint();
    waveform_.repaint();
    statusBarLabel_.setText(u8("Start-/Cue-Punkte f\xc3\xbcr Auswahl zur\xc3\xbc" "ckgesetzt."), juce::dontSendNotification);
}

void MainComponent::removeSelectedTracks()
{
    const auto selected = playlistComp_.getSelectedIndices();
    if (selected.empty())
        return;

    const int oldCurrent = currentIndex_;
    const int removed = playlist_.removeIndices(selected, currentIndex_);
    if (removed > 0)
    {
        if (oldCurrent >= 0 && currentIndex_ == -1)
            waveform_.clear();
        playlistComp_.clearDraggingState();
        playlistComp_.updateContent();
        statusBarLabel_.setText(juce::String(removed) + " Track(s) aus Playlist entfernt.", juce::dontSendNotification);
    }
}

void MainComponent::loadPlaylistFile(const juce::File& f, bool replace)
{
    if (f.existsAsFile() && playlist_.loadPlaylist(f, replace))
    {
        if (replace) { currentIndex_ = -1; waveform_.clear(); }
        playlistComp_.clearDraggingState();
        playlistComp_.updateContent();
        statusBarLabel_.setText("Playlist geladen: " + f.getFileName(), juce::dontSendNotification);
    }
}

void MainComponent::loadPlaylistDialog()
{
    fileChooser_ = std::make_unique<juce::FileChooser>("Playlist laden",
        juce::File::getSpecialLocation(juce::File::userMusicDirectory), PlaylistModel::getPlaylistWildcardPattern());
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this](const juce::FileChooser& fc) { loadPlaylistFile(fc.getResult(), true); });
}

void MainComponent::savePlaylistDialog()
{
    savePlaylistIntoDir(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory));
}

void MainComponent::savePlaylistIntoDir(const juce::File& dir)
{
    fileChooser_ = std::make_unique<juce::FileChooser>("M3U8-Playlist speichern", dir, "*.m3u8");
    fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this](const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f != juce::File{})
                                  {
                                      if (f.getFileExtension().isEmpty()) f = f.withFileExtension(".m3u8");
                                      if (playlist_.saveToM3u(f))
                                          statusBarLabel_.setText("Playlist gespeichert: " + f.getFileName(), juce::dontSendNotification);
                                  }
                              });
}

bool MainComponent::handleRemoteCommand(const juce::String& cmd, const juce::StringPairArray& query)
{
    juce::Component::SafePointer<MainComponent> safeThis(this);
    if (cmd == "playpause" || cmd == "play" || cmd == "pause" || cmd == "stop" ||
        cmd == "prev" || cmd == "next" || cmd == "fadeout" || cmd == "crossfade" ||
        cmd == "moderation/toggle" || cmd == "mute/toggle" || cmd == "volume" ||
        cmd == "crossfade-time" || cmd == "fadeout-time" || cmd == "trackend" ||
        cmd == "track/play" || cmd == "track/crossfade" ||
        cmd == "cue/prev" || cmd == "cue/next" || cmd == "cue/start" || cmd == "cue/add" || cmd == "cue/jump" ||
        cmd == "stagelight/pause-end" || cmd == "stagelight/set-end" || cmd == "stagelight/transition")
    {
        juce::MessageManager::callAsync([safeThis, cmd, query]
        {
            if (safeThis == nullptr) return;
            if (cmd == "playpause") safeThis->playPauseBtn_.onClick();
            else if (cmd == "play") safeThis->audio_.play();
            else if (cmd == "pause") safeThis->audio_.pause();
            else if (cmd == "stop") safeThis->stopBtn_.onClick();
            else if (cmd == "prev") safeThis->prevBtn_.onClick();
            else if (cmd == "next") safeThis->nextBtn_.onClick();
            else if (cmd == "fadeout") safeThis->fadeOutBtn_.onClick();
            else if (cmd == "crossfade") safeThis->crossfadeBtn_.onClick();
            else if (cmd == "moderation/toggle") safeThis->moderationBtn_.onClick();
            else if (cmd == "mute/toggle") safeThis->muteBtn_.triggerClick();
            else if (cmd == "volume") safeThis->volumeSlider_.setValue(juce::jlimit(0.0, 100.0, query.getValue("value", "85").getDoubleValue()), juce::sendNotification);
            else if (cmd == "crossfade-time")
            {
                const double s = juce::jlimit(0.5, 15.0, query.getValue("seconds", "4").getDoubleValue());
                safeThis->config_.crossfadeSeconds = s;
                safeThis->audio_.setCrossfadeSeconds(s);
            }
            else if (cmd == "fadeout-time")
                safeThis->config_.fadeOutSeconds = juce::jlimit(0.5, 20.0, query.getValue("seconds", "3").getDoubleValue());
            else if (cmd == "trackend")
                safeThis->trackEndCombo_.setSelectedId(juce::jlimit(1, 3, query.getValue("mode", "0").getIntValue() + 1), juce::sendNotification);
            else if (cmd == "track/play") safeThis->loadTrackAtIndex(query.getValue("index", "-1").getIntValue(), true, false);
            else if (cmd == "track/crossfade") safeThis->loadTrackAtIndex(query.getValue("index", "-1").getIntValue(), true, true);
            else if (cmd == "cue/prev") safeThis->jumpToPrevCue();
            else if (cmd == "cue/next") safeThis->jumpToNextCue();
            else if (cmd == "cue/start") safeThis->jumpToStartCue();
            else if (cmd == "cue/add") safeThis->addCueAtPosition(safeThis->audio_.getPositionSeconds());
            else if (cmd == "cue/jump")
            {
                const auto cid = query.getValue("id", {});
                if (const auto* t = safeThis->playlist_.get(safeThis->currentIndex_))
                    for (const auto& c : t->cues)
                        if (c.id == cid) { safeThis->audio_.seek(c.positionSeconds); break; }
            }
            else if (cmd == "stagelight/pause-end") safeThis->executePauseEnd();
            else if (cmd == "stagelight/set-end") safeThis->executeSetEnd();
            else if (cmd == "stagelight/transition")
            {
                const double sec = juce::jlimit(0.5, 20.0, query.getValue("seconds", "4").getDoubleValue());
                safeThis->slTransitionSlider_.setValue(sec, juce::sendNotification);
                safeThis->config_.save();
            }
        });
        return true;
    }
    return false;
}

RemoteStatusSnapshot MainComponent::buildRemoteSnapshot()
{
    RemoteStatusSnapshot s;
    s.instance = config_.instanceNumber;
    s.theme = config_.themeKey;
    s.isPlaying = audio_.isPlaying();
    s.isFadingOut = audio_.isFadingOut();
    s.isCrossfading = audio_.isCrossfading();
    s.isModeration = audio_.isModerationActive();
    s.isMuted = audio_.isMuted();
    s.volume = static_cast<int>(std::llround(config_.volume * 100.0));
    s.moderationDuckDb = config_.moderationDuckDb;
    s.fadeOutSeconds = config_.fadeOutSeconds;
    s.crossfadeSeconds = config_.crossfadeSeconds;
    s.crossfadeAuto = config_.crossfadeEnabled;
    s.trackEndAction = config_.trackEndAction == TrackEndAction::AutoPlayNext ? "AutoPlayNext"
        : (config_.trackEndAction == TrackEndAction::StopAtEnd ? "StopAtEnd" : "LoadNextPaused");

    const auto* cur = playlist_.get(currentIndex_);
    const double pos = audio_.getPositionSeconds();
    const double dur = audio_.getDurationSeconds();
    const double rem = juce::jmax(0.0, dur - pos);

    s.currentTitle = cur != nullptr ? cur->title : "Kein Track geladen";
    s.currentArtist = cur != nullptr ? cur->artist : "";
    s.currentDisplay = cur != nullptr ? cur->getDisplayTitle() : "Kein Track geladen";
    s.positionSeconds = pos;
    s.durationSeconds = dur;
    s.elapsedDisplay = TrackItem::formatTime(pos);
    s.remainingDisplay = "-" + TrackItem::formatTime(rem);
    s.remainingPreciseDisplay = "-" + TrackItem::formatTimePrecise(rem);
    s.remainingSeconds = rem;
    s.totalDisplay = TrackItem::formatTime(dur);

    const int nextIdx = playlist_.getNextIndex(currentIndex_, false);
    if (const auto* n = playlist_.get(nextIdx))
        s.nextTitle = n->getDisplayTitle();

    s.playlistRemainingDisplay = TrackItem::formatTime(playlist_.getRemainingPlaylistSeconds(currentIndex_, rem));
    s.playlistCount = playlist_.size();
    s.stageLightConnected = stageLightConnected_.load();
    s.stageLightTransitionSeconds = config_.stageLightTransitionSeconds;
    s.stageLightSetStartScene = config_.stageLightSetStartSceneId;
    s.stageLightPauseScene = config_.stageLightPauseSceneId;

    if (cur != nullptr)
    {
        for (size_t i = 0; i < cur->cues.size(); ++i)
        {
            const auto& c = cur->cues[i];
            s.cues.push_back({ c.id, c.name, TrackItem::formatTimePrecise(c.positionSeconds), c.positionSeconds, i == 0 });
        }
    }

    for (int i = 0; i < playlist_.size(); ++i)
    {
        const auto& t = playlist_.items()[static_cast<size_t>(i)];
        s.playlist.push_back({ i, i + 1, t.title, t.artist, TrackItem::formatTime(t.durationSeconds),
                               TrackItem::formatTimePrecise(t.getPrimaryCueSeconds()), t.isPlaying });
    }
    return s;
}

void MainComponent::updateStatusUi()
{
    const auto [pl, pr] = audio_.getPeakLevels();
    vuMeter_.updateLevels(pl, pr);

    const double pos = audio_.getPositionSeconds();
    const double dur = audio_.getDurationSeconds();
    const double rem = juce::jmax(0.0, dur - pos);

    timeDisplayLabel_.setText(TrackItem::formatTimePrecise(pos) + " / " + TrackItem::formatTime(dur), juce::dontSendNotification);
    remainingDisplayLabel_.setText("(-" + TrackItem::formatTime(rem) + ")", juce::dontSendNotification);

    const auto* cur = playlist_.get(currentIndex_);
    static const std::vector<CuePoint> kNoCues;
    waveform_.updatePlayback(pos, dur, cur != nullptr ? cur->cues : kNoCues);

    const double plRem = playlist_.getRemainingPlaylistSeconds(currentIndex_, rem);
    playlistHeaderLabel_.setText("PLAYLIST  (" + juce::String(playlist_.size()) + " Tracks  |  Rest: " + TrackItem::formatTime(plRem) + ")",
                                 juce::dontSendNotification);

    updateHeroButtonStyles();

    if (dockWindow_ != nullptr)
    {
        const int nextIdx = playlist_.getNextIndex(currentIndex_, false);
        const auto* n = playlist_.get(nextIdx);
        dockWindow_->content().updateLiveState(
            cur != nullptr ? cur->getDisplayTitle() : "Kein Track geladen",
            n != nullptr ? n->getDisplayTitle() : "-",
            "-" + TrackItem::formatTimePrecise(rem),
            rem,
            audio_.isPlaying(),
            audio_.isFadingOut(),
            audio_.isModerationActive(),
            stageLightConnected_.load(),
            config_.stageLightTransitionSeconds,
            config_.fadeOutSeconds,
            config_.crossfadeSeconds);
    }

    {
        std::lock_guard<std::mutex> lock(snapshotMutex_);
        latestSnapshot_ = buildRemoteSnapshot();
    }
}

void MainComponent::timerCallback()
{
    if (audio_.consumeAutoCrossfadeFlag())
    {
        const int next = playlist_.getNextIndex(currentIndex_, config_.repeatMode == 1, config_.shuffleEnabled);
        if (next >= 0) loadTrackAtIndex(next, true, true);
    }
    if (audio_.consumeTrackEndedFlag() || audio_.consumeFadeOutFinishedFlag())
    {
        if (config_.repeatMode == 2 && currentIndex_ >= 0)
            loadTrackAtIndex(currentIndex_, true);
        else if (config_.trackEndAction == TrackEndAction::AutoPlayNext)
        {
            const int next = playlist_.getNextIndex(currentIndex_, config_.repeatMode == 1, config_.shuffleEnabled);
            if (next >= 0) loadTrackAtIndex(next, true);
        }
    }

    updateStatusUi();

    if (++pollTickCounter_ >= 75)
    {
        pollTickCounter_ = 0;
        refreshStageLightAsync(false);
    }
    if (++usbPollTickCounter_ >= 60)
    {
        usbPollTickCounter_ = 0;
        refreshUsbDrivesAsync();
    }
}

void MainComponent::refreshUsbBarVisualState()
{
    std::map<juce::String, int> refCounts;
    juce::String playingMount;
    const auto* curTrack = playlist_.get(currentIndex_);
    for (const auto& d : connectedUsbDrives_)
    {
        const auto affected = UsbDriveService::findAffectedPlaylistIndices(playlist_, d.mountPath);
        if (!affected.empty())
            refCounts[d.mountPath] = static_cast<int>(affected.size());
        if (curTrack != nullptr && UsbDriveService::isPathOnMount(curTrack->filePath, d.mountPath))
            playingMount = d.mountPath;
    }
    usbBar_.updateDrives(connectedUsbDrives_,
                         cachedUsbStickIds_,
                         refCounts,
                         playingMount,
                         leftBrowser_.getCurrentDirectory().getFullPathName());
}

void MainComponent::refreshUsbDrivesAsync()
{
    if (usbScanBusy_.exchange(true))
        return;

    const auto aliasesSnapshot = config_.usbAliases;
    juce::Component::SafePointer<MainComponent> safeThis(this);
    std::thread([safeThis, aliasesSnapshot]
    {
        auto scanned = UsbDriveService::scanConnectedDrives(aliasesSnapshot);
        juce::MessageManager::callAsync([safeThis, scanned = std::move(scanned)]() mutable
        {
            if (safeThis == nullptr)
                return;
            safeThis->usbScanBusy_.store(false);

            const auto prev = safeThis->connectedUsbDrives_;
            // Auf abgezogene Sticks prüfen
            for (const auto& oldDrive : prev)
            {
                const bool stillThere = std::any_of(scanned.begin(), scanned.end(), [&](const UsbDriveInfo& d)
                {
                    return d.mountPath == oldDrive.mountPath;
                });
                if (!stillThere)
                {
                    const auto affected = UsbDriveService::findAffectedPlaylistIndices(safeThis->playlist_, oldDrive.mountPath);
                    const auto* curTrack = safeThis->playlist_.get(safeThis->currentIndex_);
                    const bool playingRemoved = (curTrack != nullptr
                        && UsbDriveService::isPathOnMount(curTrack->filePath, oldDrive.mountPath));

                    if (!affected.empty() || playingRemoved)
                    {
                        juce::String warn = u8("ACHTUNG: USB-Stick \"") + oldDrive.getDisplayName() + u8("\" wurde abgezogen! ");
                        if (playingRemoved)
                            warn += "Der aktuell geladene Track lag auf diesem Stick! ";
                        warn += juce::String(static_cast<int>(affected.size())) + " Playlist-Track(s) betroffen.";
                        safeThis->usbBar_.showUnplugWarning(warn);
                        safeThis->statusBarLabel_.setText(warn, juce::dontSendNotification);
                    }

                    const auto musicDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
                    if (UsbDriveService::isPathOnMount(safeThis->leftBrowser_.getCurrentDirectory().getFullPathName(), oldDrive.mountPath))
                        safeThis->leftBrowser_.navigateTo(musicDir);
                    if (UsbDriveService::isPathOnMount(safeThis->rightBrowser_.getCurrentDirectory().getFullPathName(), oldDrive.mountPath))
                        safeThis->rightBrowser_.navigateTo(musicDir);
                }
            }

            // Neu eingesteckte Sticks melden (nicht beim allerersten Start-Scan)
            if (!prev.empty() || scanned.size() == 1)
            {
                for (const auto& newDrive : scanned)
                {
                    const bool wasThere = std::any_of(prev.begin(), prev.end(), [&](const UsbDriveInfo& d)
                    {
                        return d.mountPath == newDrive.mountPath;
                    });
                    if (!wasThere)
                    {
                        safeThis->statusBarLabel_.setText(
                            "USB-Stick erkannt: \"" + newDrive.getDisplayName() + "\" ("
                                + juce::String(newDrive.audioFileCount) + " Audio-Datei(en))",
                            juce::dontSendNotification);
                    }
                }
            }

            safeThis->connectedUsbDrives_ = std::move(scanned);
            safeThis->refreshUsbBarVisualState();
        });
    }).detach();
}

void MainComponent::openUsbDriveInBrowser(const UsbDriveInfo& drive, bool targetRightBrowser)
{
    const juce::File mountDir(drive.mountPath);
    if (!mountDir.isDirectory())
    {
        statusBarLabel_.setText("USB-Stick nicht mehr erreichbar: " + drive.getDisplayName(), juce::dontSendNotification);
        refreshUsbDrivesAsync();
        return;
    }

    if (targetRightBrowser)
    {
        if (!config_.showRightBrowser)
        {
            config_.showRightBrowser = true;
            showRightBrowserToggle_.setToggleState(true, juce::dontSendNotification);
            resized();
            config_.save();
        }
        rightBrowser_.navigateTo(mountDir);
        statusBarLabel_.setText(u8("USB-Stick \"") + drive.getDisplayName() + u8("\" in Dateifenster 2 ge\xc3\xb6" "ffnet."), juce::dontSendNotification);
    }
    else
    {
        if (!config_.showLeftBrowser)
        {
            config_.showLeftBrowser = true;
            showLeftBrowserToggle_.setToggleState(true, juce::dontSendNotification);
            resized();
            config_.save();
        }
        leftBrowser_.navigateTo(mountDir);
        statusBarLabel_.setText(u8("USB-Stick \"") + drive.getDisplayName() + u8("\" in Dateifenster 1 ge\xc3\xb6" "ffnet."), juce::dontSendNotification);
    }
    refreshUsbBarVisualState();
}

void MainComponent::addAllUsbTracksToPlaylist(const UsbDriveInfo& drive)
{
    int audioCnt = 0;
    int plCnt = 0;
    juce::Array<juce::File> files;
    UsbDriveService::scanDriveMediaCounts(juce::File(drive.mountPath), audioCnt, plCnt, &files);
    if (files.isEmpty())
    {
        statusBarLabel_.setText("Keine Audio-Dateien auf \"" + drive.getDisplayName() + "\" gefunden.", juce::dontSendNotification);
        return;
    }
    insertDroppedFilesAt(files, playlist_.size());
    refreshUsbBarVisualState();
}

void MainComponent::safeCopyUsbStickToPlaylist(const UsbDriveInfo& drive, bool ejectAfterCopy)
{
    statusBarLabel_.setText("Kopiere Tracks von \"" + drive.getDisplayName() + "\" sicher lokal ...", juce::dontSendNotification);
    juce::Component::SafePointer<MainComponent> safeThis(this);
    std::thread([safeThis, drive, ejectAfterCopy]
    {
        const auto copyRes = UsbDriveService::copyStickTracksToCache(drive);
        juce::MessageManager::callAsync([safeThis, drive, ejectAfterCopy, copyRes]
        {
            if (safeThis == nullptr)
                return;
            if (!copyRes.ok)
            {
                safeThis->statusBarLabel_.setText("Lokale Sicherung fehlgeschlagen: " + copyRes.errorMessage, juce::dontSendNotification);
                return;
            }

            // Vorhandene Playlist-Einträge von diesem Stick auf lokale Kopie umbiegen (Cues bleiben erhalten!)
            int rewritten = 0;
            std::set<juce::String> presentPaths;
            for (auto& item : safeThis->playlist_.items())
            {
                const auto it = copyRes.originalToCachedPath.find(item.filePath);
                if (it != copyRes.originalToCachedPath.end())
                {
                    item.filePath = it->second;
                    ++rewritten;
                }
                presentPaths.insert(item.filePath);
            }

            // Noch nicht in der Playlist vorhandene Tracks vom Stick anhängen
            juce::Array<juce::File> toAppend;
            for (const auto& f : copyRes.copiedAudioFiles)
            {
                if (presentPaths.count(f.getFullPathName()) == 0)
                    toAppend.add(f);
            }
            if (!toAppend.isEmpty())
                safeThis->insertDroppedFilesAt(toAppend, safeThis->playlist_.size());
            else
                safeThis->playlistComp_.updateContent();

            safeThis->cachedUsbStickIds_.insert(drive.id);
            safeThis->refreshUsbBarVisualState();

            const juce::String summary = u8("\"") + drive.getDisplayName() + u8("\" sicher lokal gesichert (")
                + juce::String(copyRes.copiedAudioFiles.size()) + " Tracks, "
                + juce::String(rewritten) + u8(" verkn\xc3\xbcpft) \xe2\x80\x94 Stick kann abgezogen werden.");
            safeThis->statusBarLabel_.setText(summary, juce::dontSendNotification);

            if (ejectAfterCopy)
                safeThis->performUsbEjectAsync(drive);
        });
    }).detach();
}

void MainComponent::promptRenameUsbAlias(const UsbDriveInfo& drive)
{
    auto* aw = new juce::AlertWindow(
        "Tanzgruppen-Name / Alias vergeben",
        "Gib einen eindeutigen Namen fuer den USB-Stick \"" + drive.volumeLabel + "\" ein (z. B. Prinzengarde, Funkenmariechen):",
        juce::MessageBoxIconType::QuestionIcon,
        this);
    aw->addTextEditor("alias", drive.alias.isNotEmpty() ? drive.alias : drive.volumeLabel, "Name:");
    aw->addButton("Speichern", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, drive](int result)
    {
        if (result == 1)
        {
            const juce::String newName = aw->getTextEditorContents("alias").trim();
            if (newName.isNotEmpty())
                config_.usbAliases[drive.id] = newName;
            else
                config_.usbAliases.erase(drive.id);
            config_.save();
            for (auto& d : connectedUsbDrives_)
            {
                if (d.id == drive.id)
                    d.alias = newName;
            }
            refreshUsbBarVisualState();
            statusBarLabel_.setText("USB-Stick umbenannt: \"" + (newName.isNotEmpty() ? newName : drive.volumeLabel) + "\"",
                                    juce::dontSendNotification);
        }
    }), true);
}

void MainComponent::resetUsbAlias(const UsbDriveInfo& drive)
{
    config_.usbAliases.erase(drive.id);
    config_.save();
    for (auto& d : connectedUsbDrives_)
    {
        if (d.id == drive.id)
            d.alias.clear();
    }
    refreshUsbBarVisualState();
    statusBarLabel_.setText(u8("Alias zur\xc3\xbc" "ckgesetzt: \"") + drive.volumeLabel + "\"", juce::dontSendNotification);
}

void MainComponent::safeEjectUsbDrive(const UsbDriveInfo& drive)
{
    const auto affected = UsbDriveService::findAffectedPlaylistIndices(playlist_, drive.mountPath);
    if (!affected.empty())
    {
        auto* aw = new juce::AlertWindow(
            "USB-Stick wird noch verwendet",
            "Es liegen noch " + juce::String(static_cast<int>(affected.size()))
                + " ungesicherte Track(s) vom Stick \"" + drive.getDisplayName()
                + "\" in der Playlist.\n\nWie moechtest du vorgehen?",
            juce::MessageBoxIconType::WarningIcon,
            this);
        aw->addButton("Erst lokal kopieren & auswerfen", 1, juce::KeyPress(juce::KeyPress::returnKey));
        aw->addButton("Trotzdem auswerfen", 2);
        aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, drive](int res)
        {
            if (res == 1)
                safeCopyUsbStickToPlaylist(drive, true);
            else if (res == 2)
                performUsbEjectAsync(drive);
        }), true);
        return;
    }

    performUsbEjectAsync(drive);
}

void MainComponent::performUsbEjectAsync(const UsbDriveInfo& drive)
{
    const auto musicDir = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
    if (UsbDriveService::isPathOnMount(leftBrowser_.getCurrentDirectory().getFullPathName(), drive.mountPath))
        leftBrowser_.navigateTo(musicDir);
    if (UsbDriveService::isPathOnMount(rightBrowser_.getCurrentDirectory().getFullPathName(), drive.mountPath))
        rightBrowser_.navigateTo(musicDir);

    statusBarLabel_.setText("Werfe \"" + drive.getDisplayName() + "\" sicher aus ...", juce::dontSendNotification);
    juce::Component::SafePointer<MainComponent> safeThis(this);
    std::thread([safeThis, drive]
    {
        const auto res = UsbDriveService::ejectDrive(drive);
        juce::MessageManager::callAsync([safeThis, res]
        {
            if (safeThis == nullptr)
                return;
            safeThis->statusBarLabel_.setText(res.message, juce::dontSendNotification);
            safeThis->refreshUsbDrivesAsync();
        });
    }).detach();
}

} // namespace wavedeck
