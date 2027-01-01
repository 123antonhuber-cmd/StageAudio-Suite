#pragma once

#include "Engine/TrackTypes.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <cmath>
#include <map>
#include <vector>

namespace stage
{

enum class MidiTriggerType : int
{
    None          = 0,
    NoteOn        = 1,
    ControlChange = 2,
    ProgramChange = 3
};

struct MidiTriggerBinding
{
    MidiTriggerType type { MidiTriggerType::None };
    int channel { 0 };
    int number { 0 };
    int exactValue { -1 };
    int bankValue { -1 };

    bool isValid() const noexcept { return type != MidiTriggerType::None; }

    void clear() noexcept
    {
        type = MidiTriggerType::None;
        channel = 0;
        number = 0;
        exactValue = -1;
        bankValue = -1;
    }

    bool matchesMessage(const juce::MidiMessage& msg, int currentChannelBank) const noexcept
    {
        if (type == MidiTriggerType::None)
            return false;

        if (channel >= 1 && channel <= 16 && msg.getChannel() != channel)
            return false;

        if (bankValue >= 0 && currentChannelBank != bankValue)
            return false;

        switch (type)
        {
            case MidiTriggerType::NoteOn:
                return msg.isNoteOn() && msg.getNoteNumber() == number;

            case MidiTriggerType::ControlChange:
                if (!msg.isController() || msg.getControllerNumber() != number)
                    return false;
                if (exactValue >= 0)
                    return msg.getControllerValue() == exactValue;
                return msg.getControllerValue() >= 64;

            case MidiTriggerType::ProgramChange:
                return msg.isProgramChange() && msg.getProgramChangeNumber() == number;

            case MidiTriggerType::None:
                break;
        }
        return false;
    }

    juce::String toDisplayString() const
    {
        if (!isValid())
            return utf8("Nicht zugewiesen");

        juce::String prefix;
        if (bankValue >= 0)
            prefix = "Bank " + juce::String(bankValue) + " + ";

        const juce::String chText = (channel >= 1 && channel <= 16)
            ? (utf8(" • Ch ") + juce::String(channel))
            : utf8(" • Alle Ch");

        switch (type)
        {
            case MidiTriggerType::NoteOn:
                return prefix + "Note "
                     + juce::MidiMessage::getMidiNoteName(number, true, true, 3)
                     + " (" + juce::String(number) + ")" + chText;

            case MidiTriggerType::ControlChange:
                if (exactValue >= 0)
                    return prefix + "CC #" + juce::String(number) + " = " + juce::String(exactValue) + chText;
                return prefix + "CC #" + juce::String(number) + " (>=64)" + chText;

            case MidiTriggerType::ProgramChange:
                return prefix + "PC #" + juce::String(number + 1) + " (raw " + juce::String(number) + ")" + chText;

            case MidiTriggerType::None:
                break;
        }
        return utf8("Nicht zugewiesen");
    }
};

enum class GlobalSongSelectMode : int
{
    Off                   = 0,
    CcWithBank            = 1,
    NoteWithBank          = 2,
    ProgramChangeWithBank = 3
};

struct MidiRemoteConfig
{
    juce::String midiInputPortId { "*ALL*" };          // Transport & Steuerung (Start/Stopp, Mute, Weiter/Zurück)
    juce::String songSelectInputPortId { "*SAME*" };   // Song-Auswahl (BandHelper / PC / CC); "*SAME*" = wie Transport-Port

    MidiTriggerBinding toggleTrigger;                  // Start/Stopp-Trigger 1 (z. B. Drum-Pad Note; Stopp erst nach 2× in 5 s)
    MidiTriggerBinding toggleTrigger2;                 // Start/Stopp-Trigger 2 (z. B. BandHelper CC/PC; Transport- & Song-Port)
    MidiTriggerBinding havarieMuteTrigger;
    MidiTriggerBinding nextSongTrigger;
    MidiTriggerBinding prevSongTrigger;

    GlobalSongSelectMode songSelectMode { GlobalSongSelectMode::CcWithBank };
    int songSelectChannel { 0 };
    int bankSelectCcNumber { 32 };
    int songSelectCcNumber { 20 };
    bool songSelectTargetsActivePlaylist { false };
    bool startStopCcOnly { false };                    // Start/Stopp 1 & 2 akzeptieren bei MIDI Learn & Betrieb nur CC-Befehle
};

enum class PlaybackSwitchMode : int
{
    Immediate           = 0, // Songwechsel im Lauf sofort ausführen
    QueueUntilStop      = 1, // Song im Lauf vormerken & erst beim Stopp automatisch laden
    BlockDuringPlayback = 2  // Songwechsel während der Wiedergabe komplett blockieren
};

struct SongEntrySettings
{
    int fixedSongId { 0 }; // 0 = automatisch aus Ordner-Präfix, >0 = feste Song-ID (unabhängig von Reihenfolge/Löschungen!)
    double playbackSpeed { 1.0 };
    bool hasStartCue { false };
    double startCueSeconds { 0.0 };
    bool hasEndCue { false };
    double endCueSeconds { 0.0 };
    bool lockDuringPlayback { false };
    PlaybackSwitchMode playbackSwitchMode { PlaybackSwitchMode::Immediate };
    MidiTriggerBinding customMidiTrigger;
    std::map<juce::String, float> trackGainTrimDb; // Pro-Song Spur-Lautstärke-Trim in dB (Key = AudioTrackDefinition::id)

    float getTrackGainTrimDb(const juce::String& trackId) const noexcept
    {
        if (trackId.isEmpty())
            return 0.0f;
        const auto it = trackGainTrimDb.find(trackId);
        return (it != trackGainTrimDb.end()) ? it->second : 0.0f;
    }

    void setTrackGainTrimDb(const juce::String& trackId, float trimDb)
    {
        if (trackId.isEmpty())
            return;
        if (std::abs(trimDb) < 0.05f)
            trackGainTrimDb.erase(trackId);
        else
            trackGainTrimDb[trackId] = trimDb;
    }

    int countActiveTrackGainTrims() const noexcept
    {
        int count = 0;
        for (const auto& [id, val] : trackGainTrimDb)
            if (id.isNotEmpty() && std::abs(val) >= 0.05f)
                ++count;
        return count;
    }

    bool hasAnyTrackGainTrim() const noexcept
    {
        return countActiveTrackGainTrims() > 0;
    }

    void clearAllTrackGainTrims()
    {
        trackGainTrimDb.clear();
    }

    bool registeredInShowDb { false };
    std::vector<juce::String> expectedAudioTrackIds;
    std::vector<juce::String> expectedMidiTrackIds;

    bool isAudioTrackExpected(const juce::String& trackId) const noexcept
    {
        for (const auto& id : expectedAudioTrackIds)
            if (id == trackId)
                return true;
        return false;
    }

    bool isMidiTrackExpected(const juce::String& trackId) const noexcept
    {
        for (const auto& id : expectedMidiTrackIds)
            if (id == trackId)
                return true;
        return false;
    }

    void setAudioTrackExpected(const juce::String& trackId, bool expected)
    {
        if (trackId.isEmpty())
            return;
        for (auto it = expectedAudioTrackIds.begin(); it != expectedAudioTrackIds.end();)
        {
            if (*it == trackId)
            {
                if (expected)
                    return;
                it = expectedAudioTrackIds.erase(it);
            }
            else
            {
                ++it;
            }
        }
        if (expected)
            expectedAudioTrackIds.push_back(trackId);
    }

    void setMidiTrackExpected(const juce::String& trackId, bool expected)
    {
        if (trackId.isEmpty())
            return;
        for (auto it = expectedMidiTrackIds.begin(); it != expectedMidiTrackIds.end();)
        {
            if (*it == trackId)
            {
                if (expected)
                    return;
                it = expectedMidiTrackIds.erase(it);
            }
            else
            {
                ++it;
            }
        }
        if (expected)
            expectedMidiTrackIds.push_back(trackId);
    }

    PlaybackSwitchMode getEffectiveSwitchMode() const noexcept
    {
        if (playbackSwitchMode != PlaybackSwitchMode::Immediate)
            return playbackSwitchMode;
        return lockDuringPlayback ? PlaybackSwitchMode::BlockDuringPlayback : PlaybackSwitchMode::Immediate;
    }

    void setSwitchMode(PlaybackSwitchMode mode) noexcept
    {
        playbackSwitchMode = mode;
        lockDuringPlayback = (mode == PlaybackSwitchMode::BlockDuringPlayback);
    }
};

struct SongLibraryItem
{
    int libraryNumber { 1 };
    int parsedPrefixNumber { 1 };
    juce::String folderName;
    juce::String title;
    juce::File folder;
};

/**
 * Einzelnes Element innerhalb einer Gig-Playlist:
 * Entweder ein konkreter Song-Auftritt (mit eindeutiger uid, damit mehrfach vorkommende Songs
 * präzise an ihrer tatsächlichen Position markiert werden) ODER eine Runden-Marke (isRoundMarker).
 */
struct PlaylistEntry
{
    juce::String uid;
    bool isRoundMarker { false };
    juce::String folderName;
    juce::String roundTitle;

    static juce::String generateUid()
    {
        static std::atomic<uint64_t> counter { 1 };
        const uint64_t seq = counter.fetch_add(1, std::memory_order_relaxed);
        return "pe_" + juce::String(juce::Time::currentTimeMillis()) + "_" + juce::String(seq);
    }

    static PlaylistEntry makeSong(const juce::String& folder)
    {
        PlaylistEntry e;
        e.uid = generateUid();
        e.isRoundMarker = false;
        e.folderName = folder;
        return e;
    }

    static PlaylistEntry makeRound(const juce::String& title)
    {
        PlaylistEntry e;
        e.uid = generateUid();
        e.isRoundMarker = true;
        e.roundTitle = title;
        return e;
    }
};

struct PlaylistData
{
    juce::String id;
    juce::String name;
    std::vector<PlaylistEntry> entries;
};

struct ResolvedPlaylistRow
{
    juce::String entryUid;
    int rawEntryIndex { 0 };     // Index in PlaylistData::entries
    bool isRoundMarker { false };
    juce::String roundTitle;
    int songOrdinal { 0 };       // 1-basierte Song-Position innerhalb der Playlist (0 bei Runden-Markern)
    SongLibraryItem songItem;    // Gefüllt, wenn !isRoundMarker
};

struct PlaylistRoundJumpInfo
{
    juce::String roundEntryUid;
    juce::String roundTitle;
    int rawRoundEntryIndex { 0 };
    int firstSongRawEntryIndex { -1 }; // Erster Song direkt unterhalb dieser Runde (-1 falls leer)
};

} // namespace stage
