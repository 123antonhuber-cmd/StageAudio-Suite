#pragma once

#include "Core/MultitrackRecorderEngine.h"
#include "Core/RecConfig.h"
#include "Core/VirtualSoundcheckPlayer.h"
#include "Core/WingVscOscController.h"
#include "ProfileEditorDialog.h"
#include "StageRecLookAndFeel.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>
#include <vector>

namespace stagerec
{

class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void requestApplicationQuit(std::function<void()> onConfirmedQuit);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    enum class AppTab
    {
        Recorder = 0,
        VirtualSoundcheck = 1
    };

    class RecTransportButton;
    class RecMatrixContent;
    class VscTimelineComponent;
    class VscMixerContent;

    void timerCallback() override;

    void applyActiveProfile(bool rebuildUi = true);
    void saveConfig();
    void switchTab(AppTab newTab);

    void showProfileMenu();
    void promptNewProfile();
    void openProfileEditor();
    void openAudioSetupDialog();
    void openManual();

    void handleRecButtonClick();
    void handleAddMarkerClick();
    void syncRecorderComboBoxesFromProfile();

    void scanRecentSessions();
    void loadVscSession(const juce::File& folder);
    void promptBrowseVscSession();
    void ensureDirectAudioOpenForVsc();
    void releaseDirectAudioIfBridgeActive();

    void handleWingAltButtonClick();
    void revertWingToMainNow(const juce::String& logMessage, bool showBannerNotice = false);
    void updateWingSafetyButtonAppearance();
    void updateProfileButtonText();
    void updateTopStatusText();

    StageRecLookAndFeel lookAndFeel;
    RecConfig recConfig;
    juce::AudioDeviceManager deviceManager;
    MultitrackRecorderEngine recorderEngine;
    VirtualSoundcheckPlayer vscPlayer;
    WingVscOscController wingOsc;
    WingSafetyWatchdogState wingSafety;

    AppTab currentTab { AppTab::Recorder };
    int64_t lastAutomationTickMs { 0 };
    int64_t lastLcdRefreshMs { 0 };
    int64_t lastDisplayedClockSec { -1 };
    bool lastDisplayedRecording { false };
    bool lastBridgeHealthy { false };
    juce::String lastDisplayedBridgeText;
    juce::String lastDisplayedFooterText;

    // Kopfleiste
    juce::TextButton tabRecBtn { "RECORDER" };
    juce::TextButton tabVscBtn { "VIRTUAL SOUNDCHECK" };
    juce::TextButton profileBtn { utf8("Profil \xE2\x96\xBE") };
    juce::TextButton wingAltBtn { "WING: LIVE (MAIN)" };
    juce::TextButton audioSetupBtn { "Audio-Setup..." };
    juce::TextButton editProfileBtn { utf8("Profil & Kanäle...") };
    juce::TextButton manualBtn { "Handbuch" };

    // Rotes Sicherheitsbanner bei aktivem WING ALT
    juce::Rectangle<int> safetyBannerBounds;
    juce::TextButton safetyRevertNowBtn { utf8("SOFORT ZURÜCK AUF LIVE (MAIN)") };

    // Studio-Transport-Deck & Recorder-Ansicht
    juce::Rectangle<int> transportDeckBounds;
    juce::Rectangle<int> lcdPanelBounds;
    juce::Rectangle<int> matrixHeaderBounds;
    std::unique_ptr<RecTransportButton> recStartStopBtn;
    juce::Label triggerLbl { {}, "Modus:" };
    juce::ComboBox triggerBox;
    juce::Label formatLbl { {}, "Format:" };
    juce::ComboBox formatBox;
    juce::TextButton addMarkerBtn { "+ Marker" };
    juce::TextButton clearClipsBtn { "Clip Reset" };
    juce::TextButton openRecFolderBtn { "Ordner..." };

    juce::Viewport recMatrixViewport;
    std::unique_ptr<RecMatrixContent> recMatrixContent;
    std::array<float, kMaxUsbChannels> latestRecPeaks {};
    std::array<bool, kMaxUsbChannels> latestRecClips {};

    // Virtual-Soundcheck-Ansicht
    juce::Label sessionLbl { {}, "Aufnahme:" };
    juce::ComboBox recentSessionsBox;
    juce::TextButton browseSessionBtn { utf8("Session wählen...") };
    juce::TextButton vscPlayBtn { utf8("▶ PLAY") };
    juce::TextButton vscPauseBtn { "|| PAUSE" };
    juce::TextButton vscStopBtn { "STOPP" };
    juce::TextButton vscSetABtn { "Set A" };
    juce::TextButton vscSetBBtn { "Set B" };
    juce::ToggleButton vscLoopToggle { "Loop A-B" };
    juce::TextButton vscWingToggleBtn { "WING VSC (ALT)" };

    std::unique_ptr<VscTimelineComponent> vscTimeline;
    juce::Viewport vscMixerViewport;
    std::unique_ptr<VscMixerContent> vscMixerContent;
    juce::Viewport vscMarkersViewport;
    std::unique_ptr<juce::Component> vscMarkersContainer;
    std::vector<std::unique_ptr<juce::TextButton>> vscMarkerButtons;
    std::vector<juce::File> discoveredSessionFolders;

    juce::String bridgeBadgeText { "Bridge: Warte auf StagePlayer Pro..." };
    bool bridgeHealthy { false };
    juce::String footerStatusText { "Bereit." };
    std::unique_ptr<juce::FileChooser> activeFileChooser;
};

} // namespace stagerec
