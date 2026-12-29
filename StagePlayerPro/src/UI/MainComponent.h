#pragma once

#include "Config/AppConfig.h"
#include "Engine/ClickBeatAnalyzer.h"
#include "Engine/Dmxc3MidiLightImporter.h"
#include "Engine/LightCueTrack.h"
#include "Engine/SongLoader.h"
#include "Engine/StageEngine.h"
#include "Engine/WingCueTrack.h"
#include "Library/SongLibraryManager.h"
#include "Library/ShowIntegrityChecker.h"
#include "Midi/MidiRemoteController.h"
#include "Network/OscRemoteServer.h"
#include "Network/RedundancySyncManager.h"
#include "Network/WingOscClient.h"
#include "System/RuntimeHardening.h"
#include "System/ShowBlackboxLog.h"
#include "DiagnosticsLogDialog.h"
#include "RedundancyDialog.h"
#include "LibraryPlaylistPanel.h"
#include "MidiControlDialog.h"
#include "MidiOverviewDialog.h"
#include "PlaylistEditorDialog.h"
#include "BandHelperImportDialog.h"
#include "Library/BandHelperImporter.h"
#include "RoutingSetupDialog.h"
#include "ShowCheckDialog.h"
#include "SongMixPopover.h"
#include "StageLookAndFeel.h"
#include "TimelineWaveformComponent.h"
#include "TrackMixerPanel.h"
#include "TransportHeaderComponent.h"
#include "Web/StageLightBridgeClient.h"
#include "Web/StageWebServer.h"
#include "StageLightDialog.h"
#include "OscRemoteDialog.h"
#include "WingOscDialog.h"
#include "WebRemoteDialog.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace stage
{

class MainComponent : public juce::Component,
                      private juce::Timer,
                      private juce::ChangeListener
{
public:
    explicit MainComponent(const RuntimeHardening::StartupRecoveryInfo& recoveryInfo = {});
    ~MainComponent() override;

    void requestApplicationQuit(std::function<void()> onConfirmedQuit);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    bool keyStateChanged(bool isKeyDown) override;

private:
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;

    void initialiseAllSystems();
    void saveConfiguration();
    void applyLoadedShowDataToUiAndEngine();

    // Setup-Menü (Audio, MIDI & Learn, MIDI-Liste, Backup, UI-Skalierung, Farbdesign)
    void showSetupMenu();
    void applyUiTheme(StageTheme theme, bool persistToConfig);
    void applyUiScale(float newScaleFactor, bool persistToConfig);
    void stepUiScale(int direction);
    void promptExportBackup(bool includeHardwareSetup);
    void promptImportBackup();
    void promptImportBandHelperSetlists();
    void finishBackupImport(const juce::File& file, bool importHardwareSetup);

    // Hardware-Profile (z. B. Live WING vs. Zuhause XR18, mit Auto-Erkennung & Schreibschutz)
    void showHardwareProfileMenu(juce::Component* targetComp);
    void updateProfileButtonAppearance();
    bool activateHardwareProfile(const juce::String& profileId, bool isAutoStartup = false);
    void tryAutoSelectHardwareProfileOnStartup();
    void promptSaveNewHardwareProfile();
    void updateActiveHardwareProfileFromCurrent();
    void promptRenameActiveHardwareProfile();
    void promptDeleteActiveHardwareProfile();
    void toggleActiveHardwareProfileLock();

    // Web-Remote (Meilenstein 3)
    void setupWebServerCallbacks();
    bool restartWebServer(bool enabled, int port);
    void publishWebFullState();
    void updateWebRemoteButtonLabel();

    // Show-Datenbank, Integritätsprüfung & Bühnentest (Paket A)
    void runSilentShowCheck();
    void updateShowCheckButtonAppearance();
    void openShowCheckDialog(int initialTabIndex = 0);

    // Laufzeit-Härtung, Live-Lock, Watchdog & Diagnose (Paket B)
    void applyRuntimeHardeningSettings();
    void setLiveLockEnabled(bool locked);
    void handleLiveLockButtonClick();
    void runHardwareWatchdog(bool forceAudioScan = false);
    void openDiagnosticsLogDialog();
    void updateLiveLockButtonAppearance();
    void updateHardwareAlertBannerLayout();

    // Redundanz, LAN-Sync, Life-Sign & RAM-Budget-Preload (Paket C)
    void applyRedundancyAndPreloadSettings();
    void syncOutputSuppressionFromRedundancy();
    bool isMasterAudioHardDisconnected() const;
    bool isMasterAudioInterfaceHealthy() const;
    juce::String describeMasterAudioHealth() const;
    MasterSyncPayload buildMasterSyncPayload(const juce::String& eventKind, bool forceTakeover = false) const;
    BackupSyncPayload buildBackupSyncPayload(bool handbackToMaster = false, bool manualTakeover = false) const;
    void broadcastMasterSyncState(const juce::String& eventKind, bool criticalRepeat = false, bool forceTakeover = false);
    void handleIncomingMasterSyncState(const MasterSyncPayload& payload);
    void handleIncomingBackupSyncState(const BackupSyncPayload& payload);
    void reclaimMasterFromBackup(const BackupSyncPayload* preferredBackupState = nullptr);
    void triggerSmartRamPreload();
    void openRedundancyDialog();
    void updateRedundancyBannerUi();

    void promptChooseRootSongsFolder();
    void promptLoadSingleSongFolder();
    bool requestLoadSongFolder(const juce::File& folder,
                               int programNumberOverride = -1,
                               bool checkPlaybackLock = true,
                               const juce::String& playlistEntryUid = {});
    void clearQueuedSong();
    void commitPendingQueuedSong();
    void triggerNextSongPreload();
    void applyCurrentSongSettingsToEngine();
    void applySongTrackTrimsToEngine(const SongEntrySettings& settings);
    void openSongMixPopover(juce::Component* targetButton);
    void updateCurrentSongSetting(std::function<void(SongEntrySettings&)> mutator);

    void handleRemoteSelectByNumber(int oneBasedNumber, bool targetPlaylist, const juce::String& sourceLabel = "MIDI");
    void handleRemoteSelectByFolder(const juce::String& folderName);
    void updateFocusedPlaylistPosition();
    int findHavarieTrackIndex() const;

    juce::File findBundledDemoRootFolder() const;
    void updateAudioDeviceBadgeText();

    juce::String getCurrentBeatMapSummaryText() const;
    juce::String analyzeCurrentSongClickTrack();
    juce::String shiftCurrentSongBeatOnePhase();
    void analyzeLibraryMissingBeatsAsync(std::function<void(const juce::String&)> onProgress);

    juce::String getCurrentLightCueSummaryText() const;
    void handleRecordOrAddLightCue(const LightCue& cue);
    void handleMoveLightCue(size_t cueIndex, double newTimeSec);
    void handleChangeLightCueScene(size_t cueIndex, const juce::String& sceneId, const juce::String& label);
    void handleDeleteLightCue(size_t cueIndex);
    void handleTimelineScrubbed(double sec);
    juce::String importDmxc3MidiForCurrentSong();
    juce::String clearLightsForCurrentSong();
    void importDmxc3MidiLibraryAsync(std::function<void(const juce::String&)> onProgress);

    void applyUpdatedLightCueTrack(const juce::File& songFolder, const LightCueTrack& track);

    void syncWingDelayTempoForCurrentSong(bool forceImmediate = true);
    juce::String getCurrentWingSummaryText() const;
    void openOscRemoteDialog();
    void openWingOscDialog();
    bool isMicBoostConfigured() const;
    void updateMicBoostButtonAppearance();
    void applyMicBoostState(bool active, const juce::String& reason);
    void handleManualToggleMicBoost();
    void showMicBoostContextMenu();
    void applyUpdatedWingCueTrack(const juce::File& songFolder, const WingCueTrack& track);
    void handleAddWingCue(const WingCue& cue);
    void handleMoveWingCue(size_t cueIndex, double newTimeSec);
    void handleChangeWingCueAction(size_t cueIndex, const juce::String& action, const juce::String& label);
    void handleDeleteWingCue(size_t cueIndex);
    juce::String importFxMidiForCurrentSong();
    juce::String clearWingForCurrentSong();
    void importFxMidiLibraryAsync(std::function<void(const juce::String&)> onProgress);

    StageLookAndFeel stageLookAndFeel;
    AppConfig appConfig;
    juce::AudioDeviceManager deviceManager;
    StageEngine engine;
    SongLoader songLoader;
    SongLibraryManager libraryManager;
    MidiRemoteController midiRemote;
    OscRemoteServer oscRemote;
    RedundancySyncManager redundancySync;
    StageWebServer webServer;
    StageLightBridgeClient stageLightBridge;
    WingOscClient wingOscClient;
    WingCueScheduler wingCueScheduler;
    WingDelayTempoTracker wingDelayTempoTracker;

    LibraryPlaylistPanel libraryPanel;
    TransportHeaderComponent transportHeader;
    TimelineWaveformComponent timelineComponent;
    TrackMixerPanel mixerPanel;

    juce::TextButton profileBtn       { utf8("Profile ▾") };
    juce::TextButton micBoostBtn      { "MIC: AUS" };
    juce::TextButton liveLockBtn      { "Live-Lock" };
    juce::TextButton showCheckBtn     { "Show-Check" };
    juce::TextButton webRemoteBtn     { "Web-Remote" };
    juce::TextButton setupBtn         { utf8("Setup ▾") };
    juce::TextButton hwRetryBtn       { utf8("Jetzt prüfen") };
    juce::TextButton redundancyActionBtn { utf8("JETZT ÜBERNEHMEN") };

    RuntimeHardening::StartupRecoveryInfo startupRecoveryInfo;
    bool liveLockActive { false };
    bool isSwitchingHardwareProfile { false };
    bool spaceKeyHeld { false };
    bool escapeKeyHeld { false };
    bool quitConfirmDialogOpen { false };
    bool lastObservedEnginePlaying { false };
    uint64_t lastObservedAutoStopCount { 0 };
    uint64_t lastObservedDeviceDropStopCount { 0 };
    juce::String lastKnownGoodAudioStateXml;
    juce::String hardwareAlertText;
    juce::String lastWatchdogStatusText { "Alle Geräte OK" };
    int64_t lastWatchdogCheckMs { 0 };
    int64_t lastDiagLogMs { 0 };
    int64_t lastDiagSampleMs { 0 };
    StageEngine::AudioDiagnosticsSnapshot cachedAudioDiag;
    uint64_t cachedTotalXruns { 0 };
    int baselineDriverXruns { 0 };
    juce::Rectangle<int> hwAlertBannerBounds;
    juce::Rectangle<int> redundancyBannerBounds;
    juce::Rectangle<int> footerDiagBounds;
    int64_t lastRedundancyHeartbeatMs { 0 };
    int64_t lastAudioFailoverLogMs { 0 };
    int64_t pendingMicBoostActivateAtMs { 0 };
    int consecutiveAudioCbStallTicks { 0 };
    bool suppressMasterSyncBroadcast { false };
    RedundancyStatusSnapshot lastRedundancyStatus;

    CheckSeverity lastShowCheckSeverity { CheckSeverity::Ok };
    int lastShowCheckIssuesCount { 0 };
    int lastShowCheckSongsCount { 0 };

    std::unique_ptr<juce::FileChooser> activeFolderChooser;

    struct PendingQueuedSong
    {
        juce::File folder;
        juce::String folderName;
        juce::String title;
        int programNumber { -1 };
        juce::String playlistEntryUid;

        bool isValid() const noexcept { return folder.isDirectory(); }
        void clear()
        {
            folder = juce::File();
            folderName.clear();
            title.clear();
            programNumber = -1;
            playlistEntryUid.clear();
        }
    };

    PendingQueuedSong pendingQueuedSong;

    juce::String currentLoadedFolderKey;
    juce::String currentLoadedPlaylistUid;
    int lastFocusedPlaylistIndex { -1 };
    int lastFocusedPlaylistRowIndex { -1 };
    juce::String focusedPlaylistRowUid;
    juce::String deviceBadgeText { "Audio-Engine initialisiert..." };
    juce::String footerStatusText { "Bereit." };
    bool hasActiveAudioDevice { false };
    float midiInLedBrightness { 0.0f };
    int lastWebClientCount { -1 };
    bool lastWebRunning { false };
    int lastWebPort { 8080 };
    std::vector<float> cachedTelemetryL;
    std::vector<float> cachedTelemetryR;
    std::vector<float> cachedTelemetryMidi;

    juce::Rectangle<int> headerSplitterBounds;
    int transportHeaderHeightPx { 122 };
    bool draggingHeaderSplitter { false };
    int headerDragStartY { 0 };
    int headerDragStartHeight { 122 };

    juce::Rectangle<int> timelineSplitterBounds;
    float timelineHeightRatio { 0.40f };
    float uiScaleFactor { 1.0f };
    bool draggingSplitter { false };
    int splitterDragStartY { 0 };
    float splitterDragStartRatio { 0.45f };
};

} // namespace stage
