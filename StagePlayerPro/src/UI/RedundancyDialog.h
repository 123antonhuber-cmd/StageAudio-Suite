#pragma once

#include "Config/AppConfig.h"
#include "Engine/SongLoader.h"
#include "Engine/StageEngine.h"
#include "Network/RedundancySyncManager.h"
#include "StageLookAndFeel.h"
#include "System/RuntimeHardening.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stage
{

class RedundancyContent : public juce::Component,
                          private juce::Timer
{
public:
    struct Actions
    {
        std::function<void()> applySettingsAndSave;
        std::function<void()> triggerBatchPreloadNow;
        std::function<void()> clearRamCacheNow;
        std::function<void()> triggerTakeoverNow;
        std::function<void()> returnToStandbyNow;
        std::function<void()> reclaimMasterNow;
    };

    RedundancyContent(AppConfigData& configDataRef,
                      StageEngine& engineRef,
                      SongLoader& songLoaderRef,
                      juce::AudioDeviceManager& deviceManagerRef,
                      RedundancySyncManager& syncManagerRef,
                      const std::vector<AudioTrackDefinition>& audioDefsRef,
                      Actions actionsIn);

    ~RedundancyContent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void populateAudioChannels();
    void applyNetworkFieldsFromUi();
    void refreshLiveStatus();

    AppConfigData& configData;
    StageEngine& engine;
    SongLoader& songLoader;
    juce::AudioDeviceManager& deviceManager;
    RedundancySyncManager& syncManager;
    std::vector<AudioTrackDefinition> audioDefs;
    Actions actions;

    // Sektion 1: LAN Master / Backup-Sync
    juce::ComboBox roleBox;
    juce::ComboBox backupModeBox;
    juce::ToggleButton muteMidiStandbyToggle { utf8("MIDI-Out im Backup-Standby stummschalten") };
    juce::TextEditor peerAddressEdit;
    juce::TextEditor syncPortEdit;
    juce::TextEditor timeoutMsEdit;
    juce::TextButton applyNetBtn       { utf8("LAN-Sync anwenden") };
    juce::TextButton takeoverBtn       { utf8("JETZT ÜBERNEHMEN") };
    juce::TextButton standbyBtn        { utf8("Zurück in Standby") };
    juce::TextButton reclaimMasterBtn  { utf8("Master wieder aktivieren") };
    juce::Label syncStatusLabel;

    // Sektion 2: Dauerhafter Life-Sign-Ausgang
    juce::ToggleButton lifeSignToggle  { utf8("1-kHz-Life-Sign dauerhaft senden (PlayAUDIO1U / Radial SW8)") };
    juce::ComboBox lifeSignChannelBox;
    juce::ComboBox lifeSignLevelBox;
    juce::Label lifeSignStatusLabel;

    // Sektion 3: RAM-Budget-Preloader
    juce::ToggleButton ramPreloadToggle { utf8("Hintergrund-Preload aktiv (Bibliothek & aktive Runde)") };
    juce::ComboBox ramBudgetBox;
    juce::TextButton preloadNowBtn     { "Jetzt vorladen" };
    juce::TextButton clearCacheBtn     { "RAM-Cache leeren" };
    juce::Label ramStatusLabel;

    juce::TextButton closeBtn          { utf8("Schließen") };
    bool suppressUiCallbacks { false };
};

class RedundancyDialog
{
public:
    static void show(juce::Component* parentComponent,
                     AppConfigData& configDataRef,
                     StageEngine& engineRef,
                     SongLoader& songLoaderRef,
                     juce::AudioDeviceManager& deviceManagerRef,
                     RedundancySyncManager& syncManagerRef,
                     const std::vector<AudioTrackDefinition>& audioDefs,
                     RedundancyContent::Actions actions);
};

} // namespace stage
