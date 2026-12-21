#pragma once

#include "Engine/TrackTypes.h"
#include "Library/LibraryTypes.h"
#include "Network/OscRemoteServer.h"
#include "Network/RedundancySyncManager.h"
#include <juce_core/juce_core.h>
#include <array>
#include <map>
#include <vector>

namespace stage
{

static constexpr int kMaxMicBoostChannels = 4;

struct HardwareProfile
{
    juce::String id;
    juce::String name;
    bool locked { false };

    juce::String audioDeviceType;
    juce::String audioDeviceName;
    juce::String audioDeviceStateXml;

    std::array<int,   kMaxAudioTrackSlots> audioOutputChannels {};
    std::array<float, kMaxAudioTrackSlots> audioGainDb {};
    std::array<bool,  kMaxAudioTrackSlots> audioMuted {};

    std::array<juce::String, kMaxMidiTrackSlots> midiOutputPortIds {};
    std::array<int,          kMaxMidiTrackSlots> midiChannelOverrides {};

    juce::String midiRemoteInputPortId;
    juce::String midiRemoteSongSelectInputPortId { "*SAME*" };

    bool lifeSignEnabled { false };
    int lifeSignOutputChannel { -1 };
    float lifeSignLevelDb { -12.0f };

    bool wingOscEnabled { false };
    juce::String wingHost { "192.168.1.50" };
    int wingPort { 2223 };
    int wingDelayFxSlot { 2 };
    juce::String wingDelayParam { "time" };
    float wingBusBoostDb { 4.0f };
    bool wingMicBoostAutoEnabled { false };
    float wingMicBoostDb { 3.0f };
    std::array<int, kMaxMicBoostChannels> wingMicBoostChannels { 1, 0, 0, 0 };

    HardwareProfile()
    {
        audioOutputChannels.fill(-1);
        audioGainDb.fill(0.0f);
        audioMuted.fill(false);
        midiChannelOverrides.fill(0);
    }
};

struct AppConfigData
{
    juce::String audioDeviceStateXml;
    bool audioRoutingInitialized { false };

    std::vector<HardwareProfile> hardwareProfiles;
    juce::String activeHardwareProfileId;
    bool autoSwitchHardwareProfileOnStartup { true };

    // Rechnerunabhängige Show-Daten (werden zusätzlich portabel in <SongsRoot>/stageplayer_library.json gespeichert)
    std::vector<AudioTrackDefinition> audioTrackDefs { createDefaultAudioTrackDefinitions() };
    std::vector<MidiTrackDefinition>  midiTrackDefs  { createDefaultMidiTrackDefinitions() };

    std::array<int,   kMaxAudioTrackSlots> audioOutputChannels {};
    std::array<float, kMaxAudioTrackSlots> audioGainDb {};
    std::array<bool,  kMaxAudioTrackSlots> audioMuted {};

    std::array<juce::String, kMaxMidiTrackSlots> midiOutputPortIds {};
    std::array<int,          kMaxMidiTrackSlots> midiChannelOverrides {};

    juce::String lastSongFolder;
    juce::String songsRootFolder;

    std::vector<PlaylistData> playlists;
    int activePlaylistIndex { -1 };
    bool playlistViewActive { false };

    std::map<juce::String, SongEntrySettings> songSettings;
    PlaybackSwitchMode defaultPlaybackSwitchMode { PlaybackSwitchMode::Immediate };
    MidiRemoteConfig midiRemote;

    // Web-Fernsteuerung (Meilenstein 3)
    int webServerPort { 8080 };
    bool webServerEnabled { true };

    // BandHelper / Netzwerk OSC-Fernsteuerung (parallel zu MIDI, lokal pro Rechner)
    OscRemoteConfig oscRemote;

    // StageLight DMX-Bridge (Phase 5 & 6, lokal pro Rechner)
    bool stageLightEnabled { true };
    bool stageLightAutoStart { false };
    bool stageRecBridgeEnabled { true };
    juce::String stageLightHost { "127.0.0.1" };
    int stageLightPort { 8090 };
    int stageLightLeadMs { 15 };

    // Behringer WING Rack Direct OSC (Zero-MIDI, lokal pro Rechner)
    bool wingOscEnabled { false };
    juce::String wingHost { "192.168.1.50" };
    int wingPort { 2223 };
    int wingDelayFxSlot { 2 };
    juce::String wingDelayParam { "time" };
    float wingBusBoostDb { 4.0f };
    bool wingMicBoostAutoEnabled { false };
    float wingMicBoostDb { 3.0f };
    std::array<int, kMaxMicBoostChannels> wingMicBoostChannels { 1, 0, 0, 0 };

    // Laufzeit-Härtung & Ausgangsschutz (Paket B, lokal pro Rechner)
    bool preventSystemSleepEnabled { true };
    bool highPriorityAudioEnabled  { true };
    bool outputSoftLimiterEnabled  { true };
    bool confirmBeforeExitEnabled  { true };
    bool liveLockSpacebarTransportEnabled { true };

    // Redundanz, Life-Sign & RAM-Preload (Paket C, lokal pro Rechner)
    RedundancyConfig redundancy;
    bool lifeSignEnabled { false };
    int lifeSignOutputChannel { -1 };
    float lifeSignLevelDb { -12.0f };
    bool ramPreloadEnabled { true };
    int ramCacheBudgetMb { 0 }; // 0 = Auto (40 % freier RAM)

    // UI-Layout-Präferenzen (lokal)
    int transportHeaderHeightPx { 122 };
    float timelineHeightRatio { 0.40f };
    bool timelineCollapsed { false };
    bool midiMixerCollapsed { false };
    bool showMidiUi { true };
    float uiScaleFactor { 1.0f }; // 0.75 .. 1.25
    int uiThemeIndex { 0 }; // 0=LightSidebar (Standard), 1=ContrastDark, 2=OledNight, 3=StudioLight

    AppConfigData()
    {
        audioOutputChannels.fill(-1);
        for (size_t i = 0; i < audioTrackDefs.size() && i < kMaxAudioTrackSlots; ++i)
            audioOutputChannels[i] = audioTrackDefs[i].defaultFirstOutputCh;

        audioGainDb.fill(0.0f);
        audioMuted.fill(false);
        midiChannelOverrides.fill(0);
    }

    static void extractAudioDeviceIdentity(const juce::String& stateXml,
                                           juce::String& outType,
                                           juce::String& outName);
    HardwareProfile captureCurrentHardwareProfile(const juce::String& name,
                                                  const juce::String& existingId = {},
                                                  bool locked = false) const;
    void applyHardwareProfileToData(const HardwareProfile& profile);
    const HardwareProfile* findHardwareProfileById(const juce::String& id) const;
    HardwareProfile* findHardwareProfileById(const juce::String& id);
    const HardwareProfile* findMatchingHardwareProfileForDevice(const juce::String& deviceType,
                                                                const juce::String& deviceName) const;
    bool isCurrentHardwareMatchingProfile(const HardwareProfile& profile) const;
};

class AppConfig
{
public:
    static constexpr const char* kPortableLibraryFileName = "stageplayer_library.json";

    AppConfig();
    explicit AppConfig(const juce::File& customConfigFile);

    // Lokale Konfigurationsdatei (Geräte-Setup + lokaler Fallback)
    bool load();
    bool save() const;

    // Portable Show-Datei direkt im Songs-Hauptordner (<root>/stageplayer_library.json)
    bool loadPortableLibrary(const juce::File& songsRootFolder);
    bool savePortableLibrary(const juce::File& songsRootFolder) const;
    static juce::File getPortableLibraryFile(const juce::File& songsRootFolder);

    // 1-Klick Backup Export & Import
    bool exportBackup(const juce::File& targetFile, bool includeHardwareSetup) const;
    bool importBackup(const juce::File& sourceFile, bool importHardwareSetup);
    static bool backupContainsHardwareSetup(const juce::File& sourceFile);

    const juce::File& getConfigFile() const noexcept { return configFile; }

    AppConfigData data;

private:
    static bool writeTextAtomicallyWithBackup(const juce::File& targetFile, const juce::String& content);
    static juce::String readTextWithBackupFallback(const juce::File& targetFile);

    void writeShowDataProperties(juce::DynamicObject& target) const;
    void readShowDataProperties(const juce::DynamicObject& source);

    void writeHardwareProperties(juce::DynamicObject& target) const;
    void readHardwareProperties(const juce::DynamicObject& source, int savedVersion);

    juce::File configFile;
};

} // namespace stage
