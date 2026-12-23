#pragma once

#include "Audio/WaveDeckAudioEngine.h"
#include "Core/PlaylistModel.h"
#include "Core/StageLightClient.h"
#include "Core/WaveDeckConfig.h"
#include "Net/RemoteServer.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <mutex>

namespace wavedeck
{

class MainComponent : public juce::Component,
                      private juce::Timer,
                      private juce::ListBoxModel
{
public:
    explicit MainComponent(int instanceNumber = 1);
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void loadTrackAtIndex(int index, bool autoPlay, bool crossfade = false, double fadeInSeconds = 0.0);
    void executePauseEnd();
    void executeSetEnd();
    void refreshStageLightAsync(bool forceLoadScenes);
    void populateSceneCombos(const std::vector<StageLightSceneItem>& scenes);
    void openAudioSettings();
    void addAudioFiles();
    void loadPlaylist();
    void savePlaylist();
    bool handleRemoteCommand(const juce::String& cmd, const juce::StringPairArray& query);
    RemoteStatusSnapshot buildRemoteSnapshot();
    void updateStatusUi();
    void syncConfigFromUi();

    WaveDeckConfig config_;
    PlaylistModel playlist_;
    WaveDeckAudioEngine audio_;
    StageLightClient stageLight_{ 1500 };
    std::unique_ptr<RemoteServer> remote_;
    std::unique_ptr<juce::FileChooser> fileChooser_;

    int currentIndex_ = -1;
    std::atomic<bool> stageLightConnected_{ false };
    std::atomic<bool> stageLightPollBusy_{ false };
    int pollTickCounter_ = 0;

    std::mutex snapshotMutex_;
    RemoteStatusSnapshot latestSnapshot_;

    std::vector<StageLightSceneItem> loadedScenes_;

    // Header
    juce::Label titleLabel_;
    juce::Label remoteInfoLabel_;
    juce::TextButton audioSetupBtn_{ "Audio-Setup" };
    juce::Slider volumeSlider_;
    juce::Label volumeLabel_;

    // Now playing
    juce::Label nowPlayingLabel_;
    juce::Label remainingLabel_;
    juce::Slider seekSlider_;
    bool draggingSeek_ = false;
    double peakL_ = 0.0;
    double peakR_ = 0.0;

    // Hero buttons (uniform size)
    juce::TextButton playPauseBtn_{ "PLAY" };
    juce::TextButton crossfadeBtn_{ "ÜBERBLENDEN" };
    juce::TextButton fadeOutBtn_{ "FADE OUT" };
    juce::TextButton moderationBtn_{ "MODERATION" };
    juce::TextButton pauseEndBtn_{ "PAUSE ENDE" };
    juce::TextButton setEndBtn_{ "SET ENDE" };

    // Secondary transport + StageLight controls
    juce::TextButton prevBtn_{ "⏮" };
    juce::TextButton stopBtn_{ "⏹" };
    juce::TextButton nextBtn_{ "⏭" };
    juce::Label slStatusLabel_;
    juce::TextEditor slHostEdit_;
    juce::TextEditor slPortEdit_;
    juce::ComboBox slSetStartCombo_;
    juce::ComboBox slPauseCombo_;
    juce::Slider slTransitionSlider_;
    juce::Label slTransitionLabel_;
    juce::TextButton slRefreshBtn_{ "↻ Szenen" };

    // Playlist
    juce::ListBox playlistBox_;
    juce::TextButton addFilesBtn_{ "+ Dateien" };
    juce::TextButton loadM3uBtn_{ "M3U Laden" };
    juce::TextButton saveM3uBtn_{ "Speichern" };
    juce::TextButton removeBtn_{ "Entfernen" };
    juce::TextButton clearBtn_{ "Leeren" };
    juce::Label statusBarLabel_;
};

} // namespace wavedeck
