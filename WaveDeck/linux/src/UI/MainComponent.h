#pragma once

#include "Audio/WaveDeckAudioEngine.h"
#include "Core/PlaylistModel.h"
#include "Core/StageLightClient.h"
#include "Core/ThemePalette.h"
#include "Core/UsbDriveService.h"
#include "Core/WaveDeckConfig.h"
#include "Net/RemoteServer.h"
#include "UI/FileBrowserPane.h"
#include "UI/MixerPanelComponent.h"
#include "UI/PlaylistComponent.h"
#include "UI/TransportDockWindow.h"
#include "UI/UsbStickBarComponent.h"
#include "UI/VuMeterComponent.h"
#include "UI/WaveDeckLookAndFeel.h"
#include "UI/WaveformComponent.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <vector>

namespace wavedeck
{

class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer
{
public:
    explicit MainComponent(int instanceNumber = 1);
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    // Fallback FileDragAndDropTarget (Drops außerhalb der Playlist hängen ans Ende an)
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void applyTheme(const juce::String& themeKey);
    void applyDspConfigToAudio();
    void loadTrackAtIndex(int index, bool autoPlay, bool crossfade = false, double fadeInSeconds = 0.0);
    void extractWaveformAsync(const juce::File& file, uint64_t requestId);
    void addCueAtPosition(double posSeconds);
    void jumpToPrevCue();
    void jumpToNextCue();
    void jumpToStartCue();
    void removeLastCue();

    void executePauseEnd();
    void executeSetEnd();
    void refreshStageLightAsync(bool forceLoadScenes);
    void populateSceneCombos(const std::vector<StageLightSceneItem>& scenes);
    void refreshUsbDrivesAsync();
    void refreshUsbBarVisualState();
    void openUsbDriveInBrowser(const UsbDriveInfo& drive, bool targetRightBrowser);
    void addAllUsbTracksToPlaylist(const UsbDriveInfo& drive);
    void safeCopyUsbStickToPlaylist(const UsbDriveInfo& drive, bool ejectAfterCopy = false);
    void promptRenameUsbAlias(const UsbDriveInfo& drive);
    void resetUsbAlias(const UsbDriveInfo& drive);
    void safeEjectUsbDrive(const UsbDriveInfo& drive);
    void performUsbEjectAsync(const UsbDriveInfo& drive);
    void toggleTransportDock();
    void openAudioSettings();
    void openQrDialog();
    void restartRemoteServer();
    void addAudioFiles();
    void insertDroppedFilesAt(const juce::Array<juce::File>& files, int insertIndex);
    void reorderTracksToIndex(const std::vector<int>& indices, int insertIndex);
    void moveSelectedTracksByOffset(int delta);
    void moveSelectedTracksToTop();
    void moveSelectedTracksToBottom();
    void queueSelectedTracksNext();
    void queueBrowserFilesNext(const juce::Array<juce::File>& files);
    void resetCuesForSelectedTracks();
    void removeSelectedTracks();
    void loadPlaylistFile(const juce::File& f, bool replace);
    void loadPlaylistDialog();
    void savePlaylistDialog();
    void savePlaylistIntoDir(const juce::File& dir);
    bool handleRemoteCommand(const juce::String& cmd, const juce::StringPairArray& query);
    RemoteStatusSnapshot buildRemoteSnapshot();
    void updateStatusUi();
    void syncConfigFromUi();
    void updateHeroButtonStyles();
    void updateFooterUrlButton();
    juce::String getPrimaryRemoteUrl() const;

    WaveDeckLookAndFeel lookAndFeel_;
    ThemeDefinition theme_;
    WaveDeckConfig config_;
    PlaylistModel playlist_;
    WaveDeckAudioEngine audio_;
    std::unique_ptr<RemoteServer> remote_;
    std::unique_ptr<TransportDockWindow> dockWindow_;
    std::unique_ptr<juce::FileChooser> fileChooser_;

    int currentIndex_ = -1;
    std::atomic<uint64_t> waveformReqId_{ 0 };
    std::atomic<bool> stageLightConnected_{ false };
    std::atomic<bool> stageLightPollBusy_{ false };
    int pollTickCounter_ = 0;

    std::atomic<bool> usbScanBusy_{ false };
    int usbPollTickCounter_ = 0;
    std::vector<UsbDriveInfo> connectedUsbDrives_;
    std::set<juce::String> cachedUsbStickIds_;

    std::mutex snapshotMutex_;
    RemoteStatusSnapshot latestSnapshot_;
    std::vector<StageLightSceneItem> loadedScenes_;

    // Header
    juce::Label brandTitleLabel_;
    juce::Label brandSubLabel_;
    juce::TextButton audioSetupBtn_{ "Audio-Setup" };
    juce::ComboBox themeCombo_;
    VuMeterComponent vuMeter_;
    juce::TextButton muteBtn_;
    juce::Slider volumeSlider_;
    juce::Label volumeLabel_;

    // Player Hero + Waveform
    juce::Label nowPlayingTitleLabel_;
    juce::Label nowPlayingSubLabel_;
    juce::Label timeDisplayLabel_;
    juce::Label remainingDisplayLabel_;
    WaveformComponent waveform_;
    juce::TextButton addCueBtn_{ "+ Cue (C)" };
    juce::TextButton prevCueBtn_{ "Vorh. Cue" };
    juce::TextButton nextCueBtn_{ u8("N\xc3\xa4" "chst. Cue") };
    juce::TextButton startCueBtn_{ "Start (G)" };
    juce::TextButton clearCuesBtn_{ "Cues l." };
    juce::Slider zoomSlider_;
    juce::TextButton zoomOutBtn_{ "-" };
    juce::TextButton zoomInBtn_{ "+" };
    juce::TextButton zoomResetBtn_{ "1x" };
    juce::Label zoomValueLabel_;

    // Transport Row 1 (Hero buttons + Utility)
    HeroIconButton playPauseBtn_{ "PLAY", VectorIcon::Play };
    HeroIconButton crossfadeBtn_{ u8("\xc3\x9c" "BERBLENDEN"), VectorIcon::Crossfade };
    juce::ComboBox cfTimeCombo_;
    HeroIconButton fadeOutBtn_{ "FADE OUT", VectorIcon::FadeOut };
    juce::ComboBox foTimeCombo_;
    HeroIconButton moderationBtn_{ "MODERATION", VectorIcon::Mic };
    juce::TextButton prevBtn_;
    juce::TextButton stopBtn_;
    juce::TextButton nextBtn_;
    juce::TextButton repeatBtn_;
    juce::TextButton shuffleBtn_;
    juce::ComboBox trackEndCombo_;
    juce::TextButton dockBtn_{ "Abdocken" };

    // Transport Row 2 (StageLight — equal 44px height!)
    HeroIconButton pauseEndBtn_{ "PAUSE ENDE", VectorIcon::Sun };
    HeroIconButton setEndBtn_{ "SET ENDE", VectorIcon::MusicNote };
    juce::Label slStatusLabel_;
    juce::TextEditor slHostEdit_;
    juce::TextEditor slPortEdit_;
    juce::ComboBox slSetStartCombo_;
    juce::ComboBox slPauseCombo_;
    juce::Slider slTransitionSlider_;
    juce::Label slTransitionLabel_;
    juce::TextButton slRefreshBtn_{ "Szenen" };

    // Middle Zone: Playlist + Playlist Browser + Mixer Rack
    juce::Label playlistHeaderLabel_;
    juce::TextButton addFilesBtn_{ "+ Dateien" };
    juce::TextButton moveUpBtn_{ "^" };
    juce::TextButton moveDownBtn_{ "v" };
    juce::TextButton loadM3uBtn_{ "Laden" };
    juce::TextButton saveM3uBtn_{ "Speichern" };
    juce::TextButton removeBtn_{ "Entfernen" };
    juce::TextButton clearBtn_{ "Leeren" };
    PlaylistComponent playlistComp_{ playlist_ };
    FileBrowserPane playlistBrowser_{ "Playlists", FileBrowserPane::Mode::Playlists };
    MixerPanelComponent mixerPanel_;

    // Bottom Zone: USB-Stick Bar + 2 Audio File Browsers
    UsbStickBarComponent usbBar_;
    FileBrowserPane leftBrowser_{ "Dateifenster 1", FileBrowserPane::Mode::AudioFiles };
    FileBrowserPane rightBrowser_{ "Dateifenster 2", FileBrowserPane::Mode::AudioFiles };

    // Footer
    juce::Label statusBarLabel_;
    juce::ToggleButton remoteLanToggle_{ "Tablet" };
    juce::TextButton remoteQrBtn_{ "QR Remote" };
    juce::ToggleButton showMixerToggle_{ "Mixer" };
    juce::ToggleButton showPlBrowserToggle_{ "Playlists" };
    juce::ToggleButton showLeftBrowserToggle_{ "Fenster 1" };
    juce::ToggleButton showRightBrowserToggle_{ "Fenster 2" };
};

} // namespace wavedeck
