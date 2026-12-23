#include "UI/MainComponent.h"

#include <thread>

namespace wavedeck
{

namespace
{
const juce::Colour kBgPrimary   { 0xff0d1118 };
const juce::Colour kBgPanel     { 0xff141924 };
const juce::Colour kBgInset     { 0xff0a0e16 };
const juce::Colour kBorder      { 0xff26344a };
const juce::Colour kAccent      { 0xff38bdf8 };
const juce::Colour kAccentDark  { 0xff0284c7 };
const juce::Colour kAmberBg     { 0xff3b2510 };
const juce::Colour kAmberBorder { 0xfff59e0b };
const juce::Colour kBlueBg      { 0xff102c3d };
const juce::Colour kTextMain    { 0xfff1f5f9 };
const juce::Colour kTextMuted   { 0xff94a3b8 };
} // namespace

MainComponent::MainComponent(int instanceNumber)
{
    config_ = WaveDeckConfig::load(instanceNumber);
    loadedScenes_ = StageLightClient::getDefaultFallbackScenes();

    audio_.setVolume(config_.volume);
    audio_.setModerationDuckDb(config_.moderationDuckDb);
    audio_.setCrossfadeEnabled(config_.crossfadeEnabled);
    audio_.setCrossfadeSeconds(config_.crossfadeSeconds);
    const auto audioErr = audio_.initialiseAudio(2);

    titleLabel_.setText("WAVEDECK [" + juce::String(config_.instanceNumber) + "] — Linux v1.2.0", juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(17.0f, juce::Font::bold));
    titleLabel_.setColour(juce::Label::textColourId, kAccent);
    addAndMakeVisible(titleLabel_);

    remoteInfoLabel_.setColour(juce::Label::textColourId, kTextMuted);
    remoteInfoLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(remoteInfoLabel_);

    audioSetupBtn_.onClick = [this] { openAudioSettings(); };
    addAndMakeVisible(audioSetupBtn_);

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
    volumeLabel_.setColour(juce::Label::textColourId, kTextMain);
    addAndMakeVisible(volumeLabel_);

    nowPlayingLabel_.setText("Kein Track geladen", juce::dontSendNotification);
    nowPlayingLabel_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    nowPlayingLabel_.setColour(juce::Label::textColourId, kTextMain);
    addAndMakeVisible(nowPlayingLabel_);

    remainingLabel_.setText("-00:00.0", juce::dontSendNotification);
    remainingLabel_.setFont(juce::FontOptions(24.0f, juce::Font::bold));
    remainingLabel_.setColour(juce::Label::textColourId, kAccent);
    remainingLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(remainingLabel_);

    seekSlider_.setRange(0.0, 1.0, 0.001);
    seekSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    seekSlider_.onDragStart = [this] { draggingSeek_ = true; };
    seekSlider_.onDragEnd = [this]
    {
        draggingSeek_ = false;
        const double dur = audio_.getDurationSeconds();
        if (dur > 0.1)
            audio_.seek(seekSlider_.getValue() * dur);
    };
    addAndMakeVisible(seekSlider_);

    playPauseBtn_.setColour(juce::TextButton::buttonColourId, kAccentDark);
    playPauseBtn_.onClick = [this]
    {
        if (audio_.isPlaying()) audio_.pause();
        else if (audio_.getDurationSeconds() > 0.0) audio_.play();
        else if (!playlist_.isEmpty()) loadTrackAtIndex(0, true);
    };
    addAndMakeVisible(playPauseBtn_);

    crossfadeBtn_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff143858));
    crossfadeBtn_.onClick = [this]
    {
        const int next = playlist_.getNextIndex(currentIndex_, true);
        if (next >= 0) loadTrackAtIndex(next, true, true);
    };
    addAndMakeVisible(crossfadeBtn_);

    fadeOutBtn_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff113435));
    fadeOutBtn_.onClick = [this]
    {
        if (audio_.isFadingOut()) audio_.cancelFadeOut();
        else if (audio_.isPlaying()) audio_.startFadeOut(config_.fadeOutSeconds);
    };
    addAndMakeVisible(fadeOutBtn_);

    moderationBtn_.setClickingTogglesState(true);
    moderationBtn_.onClick = [this]
    {
        audio_.setModerationActive(moderationBtn_.getToggleState());
        moderationBtn_.setButtonText(moderationBtn_.getToggleState() ? "REDUZIERT" : "MODERATION");
    };
    addAndMakeVisible(moderationBtn_);

    pauseEndBtn_.setColour(juce::TextButton::buttonColourId, kAmberBg);
    pauseEndBtn_.setColour(juce::TextButton::textColourOffId, juce::Colour(0xfffef3c7));
    pauseEndBtn_.onClick = [this] { executePauseEnd(); };
    addAndMakeVisible(pauseEndBtn_);

    setEndBtn_.setColour(juce::TextButton::buttonColourId, kBlueBg);
    setEndBtn_.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffe0f2fe));
    setEndBtn_.onClick = [this] { executeSetEnd(); };
    addAndMakeVisible(setEndBtn_);

    prevBtn_.onClick = [this]
    {
        const int prev = playlist_.getPrevIndex(currentIndex_, true);
        if (prev >= 0) loadTrackAtIndex(prev, audio_.isPlaying());
    };
    stopBtn_.onClick = [this]
    {
        const auto* t = playlist_.get(currentIndex_);
        audio_.stop(t != nullptr ? t->cuePointSeconds : 0.0);
    };
    nextBtn_.onClick = [this]
    {
        const int next = playlist_.getNextIndex(currentIndex_, true);
        if (next >= 0) loadTrackAtIndex(next, audio_.isPlaying());
    };
    addAndMakeVisible(prevBtn_);
    addAndMakeVisible(stopBtn_);
    addAndMakeVisible(nextBtn_);

    slStatusLabel_.setText("StageLight: prüfe Verbindung…", juce::dontSendNotification);
    slStatusLabel_.setColour(juce::Label::textColourId, kAmberBorder);
    addAndMakeVisible(slStatusLabel_);

    slHostEdit_.setText(config_.stageLightHost, false);
    slHostEdit_.onReturnKey = [this] { syncConfigFromUi(); refreshStageLightAsync(true); };
    addAndMakeVisible(slHostEdit_);

    slPortEdit_.setText(juce::String(config_.stageLightPort), false);
    slPortEdit_.onReturnKey = [this] { syncConfigFromUi(); refreshStageLightAsync(true); };
    addAndMakeVisible(slPortEdit_);

    populateSceneCombos(loadedScenes_);
    slSetStartCombo_.onChange = [this] { syncConfigFromUi(); };
    slPauseCombo_.onChange = [this] { syncConfigFromUi(); };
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
    slTransitionLabel_.setColour(juce::Label::textColourId, kAccent);
    addAndMakeVisible(slTransitionLabel_);

    slRefreshBtn_.onClick = [this] { syncConfigFromUi(); refreshStageLightAsync(true); };
    addAndMakeVisible(slRefreshBtn_);

    playlistBox_.setModel(this);
    playlistBox_.setColour(juce::ListBox::backgroundColourId, kBgInset);
    playlistBox_.setRowHeight(28);
    addAndMakeVisible(playlistBox_);

    addFilesBtn_.onClick = [this] { addAudioFiles(); };
    loadM3uBtn_.onClick = [this] { loadPlaylist(); };
    saveM3uBtn_.onClick = [this] { savePlaylist(); };
    removeBtn_.onClick = [this]
    {
        const int sel = playlistBox_.getSelectedRow();
        if (sel >= 0)
        {
            playlist_.removeAt(sel);
            if (currentIndex_ == sel) currentIndex_ = -1;
            else if (currentIndex_ > sel) --currentIndex_;
            playlistBox_.updateContent();
        }
    };
    clearBtn_.onClick = [this]
    {
        playlist_.clear();
        currentIndex_ = -1;
        playlistBox_.updateContent();
    };
    addAndMakeVisible(addFilesBtn_);
    addAndMakeVisible(loadM3uBtn_);
    addAndMakeVisible(saveM3uBtn_);
    addAndMakeVisible(removeBtn_);
    addAndMakeVisible(clearBtn_);

    statusBarLabel_.setText(audioErr.isEmpty() ? "Bereit — StageAudio WaveDeck Linux" : ("Audio-Hinweis: " + audioErr),
                            juce::dontSendNotification);
    statusBarLabel_.setColour(juce::Label::textColourId, kTextMuted);
    addAndMakeVisible(statusBarLabel_);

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

    if (remote_->start(config_.remoteLanEnabled))
    {
        const auto localIp = juce::IPAddress::getLocalAddress().toString();
        const juce::String host = remote_->isLanBound() && localIp.isNotEmpty() ? localIp : juce::String("127.0.0.1");
        remoteInfoLabel_.setText("Web-Remote: http://" + host + ":" + juce::String(remote_->getPort()), juce::dontSendNotification);
    }
    else
    {
        remoteInfoLabel_.setText("Web-Remote offline", juce::dontSendNotification);
    }

    updateStatusUi();
    setSize(1024, 640);
    startTimer(100);
    refreshStageLightAsync(true);
}

MainComponent::~MainComponent()
{
    stopTimer();
    syncConfigFromUi();
    config_.save();
    remote_.reset();
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(kBgPrimary);
    g.setColour(kAccent);
    g.fillRect(0, 0, getWidth(), 3);

    // Simple L/R VU bar at top right
    const auto vuArea = juce::Rectangle<int>(getWidth() - 250, 18, 90, 14);
    g.setColour(kBgInset);
    g.fillRoundedRectangle(vuArea.toFloat(), 3.0f);
    g.setColour(juce::Colour(0xff22c55e));
    g.fillRect(vuArea.getX() + 1, vuArea.getY() + 2, static_cast<int>((vuArea.getWidth() - 2) * juce::jlimit(0.0, 1.0, peakL_)), 4);
    g.fillRect(vuArea.getX() + 1, vuArea.getY() + 8, static_cast<int>((vuArea.getWidth() - 2) * juce::jlimit(0.0, 1.0, peakR_)), 4);
}

void MainComponent::resized()
{
    auto r = getLocalBounds().reduced(12);
    r.removeFromTop(4);

    auto header = r.removeFromTop(34);
    titleLabel_.setBounds(header.removeFromLeft(330));
    audioSetupBtn_.setBounds(header.removeFromRight(100));
    header.removeFromRight(8);
    volumeLabel_.setBounds(header.removeFromRight(42));
    volumeSlider_.setBounds(header.removeFromRight(110));
    header.removeFromRight(108);
    remoteInfoLabel_.setBounds(header);

    r.removeFromTop(8);
    auto nowRow = r.removeFromTop(38);
    remainingLabel_.setBounds(nowRow.removeFromRight(140));
    nowPlayingLabel_.setBounds(nowRow);
    seekSlider_.setBounds(r.removeFromTop(22));

    r.removeFromTop(6);
    auto heroRow = r.removeFromTop(54);
    const int gap = 6;
    const int bw = (heroRow.getWidth() - gap * 5) / 6;
    playPauseBtn_.setBounds(heroRow.removeFromLeft(bw)); heroRow.removeFromLeft(gap);
    crossfadeBtn_.setBounds(heroRow.removeFromLeft(bw)); heroRow.removeFromLeft(gap);
    fadeOutBtn_.setBounds(heroRow.removeFromLeft(bw)); heroRow.removeFromLeft(gap);
    moderationBtn_.setBounds(heroRow.removeFromLeft(bw)); heroRow.removeFromLeft(gap);
    pauseEndBtn_.setBounds(heroRow.removeFromLeft(bw)); heroRow.removeFromLeft(gap);
    setEndBtn_.setBounds(heroRow);

    r.removeFromTop(8);
    auto slRow = r.removeFromTop(28);
    prevBtn_.setBounds(slRow.removeFromLeft(36)); slRow.removeFromLeft(4);
    stopBtn_.setBounds(slRow.removeFromLeft(36)); slRow.removeFromLeft(4);
    nextBtn_.setBounds(slRow.removeFromLeft(36)); slRow.removeFromLeft(12);
    slStatusLabel_.setBounds(slRow.removeFromLeft(185)); slRow.removeFromLeft(6);
    slHostEdit_.setBounds(slRow.removeFromLeft(110)); slRow.removeFromLeft(4);
    slPortEdit_.setBounds(slRow.removeFromLeft(56)); slRow.removeFromLeft(6);
    slRefreshBtn_.setBounds(slRow.removeFromRight(80)); slRow.removeFromRight(6);
    slTransitionLabel_.setBounds(slRow.removeFromRight(46));
    slTransitionSlider_.setBounds(slRow.removeFromRight(90)); slRow.removeFromRight(6);
    const int comboW = (slRow.getWidth() - 6) / 2;
    slSetStartCombo_.setBounds(slRow.removeFromLeft(comboW)); slRow.removeFromLeft(6);
    slPauseCombo_.setBounds(slRow);

    r.removeFromTop(8);
    auto plBar = r.removeFromTop(26);
    addFilesBtn_.setBounds(plBar.removeFromLeft(88)); plBar.removeFromLeft(4);
    loadM3uBtn_.setBounds(plBar.removeFromLeft(90)); plBar.removeFromLeft(4);
    saveM3uBtn_.setBounds(plBar.removeFromLeft(86)); plBar.removeFromLeft(4);
    removeBtn_.setBounds(plBar.removeFromLeft(84)); plBar.removeFromLeft(4);
    clearBtn_.setBounds(plBar.removeFromLeft(70));

    r.removeFromTop(4);
    statusBarLabel_.setBounds(r.removeFromBottom(22));
    r.removeFromBottom(4);
    playlistBox_.setBounds(r);
}

int MainComponent::getNumRows()
{
    return playlist_.size();
}

void MainComponent::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    const auto* t = playlist_.get(rowNumber);
    if (t == nullptr) return;

    if (rowIsSelected)
        g.fillAll(juce::Colour(0xff1e3a5f));
    else if (t->isPlaying)
        g.fillAll(juce::Colour(0xff123142));
    else
        g.fillAll((rowNumber % 2 == 0) ? kBgInset : kBgPanel);

    g.setColour(t->isPlaying ? kAccent : kTextMain);
    g.setFont(juce::FontOptions(13.5f, t->isPlaying ? juce::Font::bold : juce::Font::plain));
    const juce::String prefix = t->isPlaying ? juce::String::fromUTF8("▶ ") : "  ";
    g.drawText(prefix + juce::String(rowNumber + 1) + ". " + t->getDisplayTitle(),
               8, 0, width - 90, height, juce::Justification::centredLeft, true);

    g.setColour(kTextMuted);
    g.drawText(TrackItem::formatTime(t->durationSeconds),
               width - 80, 0, 72, height, juce::Justification::centredRight);
}

void MainComponent::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    loadTrackAtIndex(row, true);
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
    bool ok = false;
    if (crossfade && audio_.isPlaying())
        ok = audio_.crossfadeToTrack(f, t->cuePointSeconds, config_.crossfadeSeconds);
    else
        ok = audio_.loadTrack(f, autoPlay, t->cuePointSeconds, fadeInSeconds);

    if (ok)
    {
        currentIndex_ = index;
        t->isPlaying = true;
        if (t->durationSeconds <= 0.0)
            t->durationSeconds = audio_.getDurationSeconds();
        nowPlayingLabel_.setText(t->getDisplayTitle(), juce::dontSendNotification);
        playlistBox_.selectRow(index);
        playlistBox_.repaint();
        statusBarLabel_.setText((autoPlay ? "Spielt: " : "Geladen: ") + t->getDisplayTitle(), juce::dontSendNotification);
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
            safeThis->slStatusLabel_.setText(res.ok ? ("StageLight: " + sceneId) : "StageLight: Offline", juce::dontSendNotification);
            safeThis->slStatusLabel_.setColour(juce::Label::textColourId, res.ok ? juce::Colour(0xff34d399) : juce::Colour(0xfff87171));
            safeThis->statusBarLabel_.setText(
                res.ok
                    ? ("Pause Ende (" + juce::String(sec, 1) + " s): " + (audioFading ? "Audio Fade-Out + " : "") + "StageLight " + sceneId)
                    : ("Pause Ende (" + juce::String(sec, 1) + " s): Audio Fade-Out läuft — StageLight offline."),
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
        const int next = playlist_.getNextIndex(currentIndex_, true);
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
            safeThis->slStatusLabel_.setText(res.ok ? ("StageLight: " + sceneId) : "StageLight: Offline", juce::dontSendNotification);
            safeThis->slStatusLabel_.setColour(juce::Label::textColourId, res.ok ? juce::Colour(0xff34d399) : juce::Colour(0xfff87171));
            safeThis->statusBarLabel_.setText(
                res.ok
                    ? ("Set Ende (" + juce::String(sec, 1) + " s): Audio Fade-In + StageLight " + sceneId)
                    : ("Set Ende (" + juce::String(sec, 1) + " s): Audio Fade-In läuft — StageLight offline."),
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
            safeThis->slStatusLabel_.setText(status.ok ? "StageLight: Verbunden" : "StageLight: Offline", juce::dontSendNotification);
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
    selector->setSize(480, 320);
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(selector);
    opts.dialogTitle = "WaveDeck Audio-Setup (ALSA / JACK)";
    opts.dialogBackgroundColour = kBgPanel;
    opts.useNativeTitleBar = true;
    opts.launchAsync();
}

void MainComponent::addAudioFiles()
{
    fileChooser_ = std::make_unique<juce::FileChooser>("Audio-Dateien hinzufügen", juce::File::getSpecialLocation(juce::File::userMusicDirectory), PlaylistModel::getAudioWildcardPattern());
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this](const juce::FileChooser& fc)
                              {
                                  for (const auto& f : fc.getResults())
                                  {
                                      playlist_.addFile(f);
                                      if (auto* t = playlist_.getMutable(playlist_.size() - 1))
                                          t->durationSeconds = audio_.getFileDurationSeconds(f);
                                  }
                                  playlistBox_.updateContent();
                              });
}

void MainComponent::loadPlaylist()
{
    fileChooser_ = std::make_unique<juce::FileChooser>("M3U-Playlist laden", juce::File::getSpecialLocation(juce::File::userMusicDirectory), "*.m3u;*.m3u8");
    fileChooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this](const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile() && playlist_.loadFromM3u(f, true))
                                  {
                                      currentIndex_ = -1;
                                      playlistBox_.updateContent();
                                  }
                              });
}

void MainComponent::savePlaylist()
{
    fileChooser_ = std::make_unique<juce::FileChooser>("M3U-Playlist speichern", juce::File::getSpecialLocation(juce::File::userMusicDirectory), "*.m3u8");
    fileChooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this](const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f != juce::File{})
                                  {
                                      if (f.getFileExtension().isEmpty()) f = f.withFileExtension(".m3u8");
                                      playlist_.saveToM3u(f);
                                  }
                              });
}

bool MainComponent::handleRemoteCommand(const juce::String& cmd, const juce::StringPairArray& query)
{
    juce::Component::SafePointer<MainComponent> safeThis(this);
    if (cmd == "playpause" || cmd == "play" || cmd == "pause" || cmd == "stop" ||
        cmd == "prev" || cmd == "next" || cmd == "fadeout" || cmd == "crossfade" ||
        cmd == "moderation/toggle" || cmd == "volume" || cmd == "track/play" ||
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
            else if (cmd == "moderation/toggle")
            {
                const bool next = !safeThis->moderationBtn_.getToggleState();
                safeThis->moderationBtn_.setToggleState(next, juce::sendNotification);
            }
            else if (cmd == "volume")
            {
                const double v = juce::jlimit(0.0, 100.0, query.getValue("value", "85").getDoubleValue());
                safeThis->volumeSlider_.setValue(v, juce::sendNotification);
            }
            else if (cmd == "track/play")
            {
                const int idx = query.getValue("index", "-1").getIntValue();
                if (idx >= 0) safeThis->loadTrackAtIndex(idx, true);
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

    for (int i = 0; i < playlist_.size(); ++i)
    {
        const auto& t = playlist_.items()[static_cast<size_t>(i)];
        RemoteTrackDto dto;
        dto.index = i;
        dto.number = i + 1;
        dto.title = t.title;
        dto.artist = t.artist;
        dto.durationDisplay = TrackItem::formatTime(t.durationSeconds);
        dto.cueDisplay = TrackItem::formatTimePrecise(t.cuePointSeconds);
        dto.isPlaying = t.isPlaying;
        s.playlist.push_back(std::move(dto));
    }
    return s;
}

void MainComponent::updateStatusUi()
{
    const auto [pl, pr] = audio_.getPeakLevels();
    peakL_ = juce::jmax(pl, static_cast<float>(peakL_ * 0.85));
    peakR_ = juce::jmax(pr, static_cast<float>(peakR_ * 0.85));

    playPauseBtn_.setButtonText(audio_.isPlaying() ? "PAUSE" : "PLAY");
    fadeOutBtn_.setButtonText(audio_.isFadingOut() ? "FADING..." : "FADE OUT");

    const double pos = audio_.getPositionSeconds();
    const double dur = audio_.getDurationSeconds();
    const double rem = juce::jmax(0.0, dur - pos);
    remainingLabel_.setText("-" + TrackItem::formatTimePrecise(rem), juce::dontSendNotification);
    if (!draggingSeek_ && dur > 0.0)
        seekSlider_.setValue(juce::jlimit(0.0, 1.0, pos / dur), juce::dontSendNotification);

    {
        std::lock_guard<std::mutex> lock(snapshotMutex_);
        latestSnapshot_ = buildRemoteSnapshot();
    }
    repaint(getWidth() - 260, 10, 110, 30);
}

void MainComponent::timerCallback()
{
    if (audio_.consumeAutoCrossfadeFlag())
    {
        const int next = playlist_.getNextIndex(currentIndex_, false);
        if (next >= 0) loadTrackAtIndex(next, true, true);
    }
    if (audio_.consumeTrackEndedFlag() || audio_.consumeFadeOutFinishedFlag())
    {
        if (config_.trackEndAction == TrackEndAction::AutoPlayNext)
        {
            const int next = playlist_.getNextIndex(currentIndex_, false);
            if (next >= 0) loadTrackAtIndex(next, true);
        }
    }

    updateStatusUi();

    if (++pollTickCounter_ >= 50)
    {
        pollTickCounter_ = 0;
        refreshStageLightAsync(false);
    }
}

} // namespace wavedeck
