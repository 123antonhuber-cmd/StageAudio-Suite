#pragma once

#include "LibraryTypes.h"
#include <map>
#include <vector>

namespace stage
{

class SongLibraryManager
{
public:
    SongLibraryManager() = default;

    // --- Ordner-Scanner & Gesamtbibliothek ---
    int scanRootFolder(const juce::File& rootDir);
    const juce::File& getRootFolder() const noexcept { return rootFolder; }
    const std::vector<SongLibraryItem>& getLibraryItems() const noexcept { return libraryItems; }

    const SongLibraryItem* findByFolderName(const juce::String& folderName) const;
    const SongLibraryItem* findByNameOrFolder(const juce::String& query) const;
    const SongLibraryItem* getByLibraryNumber(int oneBasedNumber) const;

    // --- Pro-Song Einstellungen ---
    SongEntrySettings getSettingsForSong(const juce::String& folderName) const;
    void setSettingsForSong(const juce::String& folderName, const SongEntrySettings& settings);
    bool removeSongCompletely(const juce::String& folderName);
    const std::map<juce::String, SongEntrySettings>& getAllSongSettings() const noexcept { return songSettingsMap; }
    void setAllSongSettings(std::map<juce::String, SongEntrySettings> map);
    void setDefaultPlaybackSwitchMode(PlaybackSwitchMode mode) noexcept { defaultSwitchMode = mode; }
    PlaybackSwitchMode getDefaultPlaybackSwitchMode() const noexcept { return defaultSwitchMode; }
    void applyPlaybackSwitchModeToAllSongs(PlaybackSwitchMode mode);
    void refreshEffectiveSongIds();

    juce::String findSongFolderMatchingCustomTrigger(const juce::MidiMessage& msg, int currentBank) const;

    // --- Konfliktprüfung & Schutz gegen MIDI-Doppelbelegung ---
    juce::String findConflictForFixedSongId(int songId, const juce::String& excludeFolderName) const;
    juce::String findConflictForCustomTrigger(const MidiTriggerBinding& trigger, const juce::String& excludeFolderName) const;
    int findNextFreeSongId() const;
    static juce::String formatSongIdAsBankPc(int songId);

    // --- Playlists & Runden (Gig-Navigation) ---
    const std::vector<PlaylistData>& getPlaylists() const noexcept { return playlists; }
    void setPlaylists(std::vector<PlaylistData> list);

    int createPlaylist(const juce::String& name);
    int upsertPlaylist(PlaylistData playlist, bool overwriteByName);
    bool renamePlaylist(int playlistIndex, const juce::String& newName);
    bool deletePlaylist(int playlistIndex);

    void setActivePlaylistIndex(int index) noexcept;
    int getActivePlaylistIndex() const noexcept { return activePlaylistIndex; }
    const PlaylistData* getActivePlaylist() const noexcept;

    // Hinzufügen / Drag & Drop Einfügen (-1 = ans Ende anhängen)
    juce::String insertSongIntoActivePlaylist(const juce::String& folderName, int insertAtIndex = -1);
    juce::String insertRoundIntoActivePlaylist(const juce::String& roundTitle, int insertAtIndex = -1);
    bool addSongToActivePlaylist(const juce::String& folderName);

    bool renameRoundInActivePlaylist(int rawEntryIndex, const juce::String& newTitle);
    bool removeEntryFromActivePlaylist(int rawEntryIndex);
    bool removeSongFromActivePlaylist(int rawEntryIndex) { return removeEntryFromActivePlaylist(rawEntryIndex); }

    // Verschiebt Eintrag von fromIndex vor Zielposition targetIndex (Drag & Drop Reordering)
    bool moveEntryInActivePlaylist(int fromIndex, int targetInsertIndex);
    bool moveSongInActivePlaylist(int fromIndex, int toIndex);

    std::vector<ResolvedPlaylistRow> getResolvedActivePlaylistRows() const;
    std::vector<ResolvedPlaylistRow> getResolvedActivePlaylistSongsOnly() const;
    std::vector<SongLibraryItem> getResolvedActivePlaylistItems() const;
    std::vector<PlaylistRoundJumpInfo> getRoundsInActivePlaylist() const;

    static int findBestPlaylistRowIndex(const std::vector<ResolvedPlaylistRow>& rows,
                                        const juce::String& folderName,
                                        const juce::String& exactEntryUid,
                                        int referenceRowIndex) noexcept;

    void setPlaylistViewActive(bool usePlaylist) noexcept { playlistModeActive = usePlaylist; }
    bool isPlaylistViewActive() const noexcept { return playlistModeActive; }

private:
    juce::File rootFolder;
    std::vector<SongLibraryItem> libraryItems;
    std::map<juce::String, SongEntrySettings> songSettingsMap;
    PlaybackSwitchMode defaultSwitchMode { PlaybackSwitchMode::Immediate };

    std::vector<PlaylistData> playlists;
    int activePlaylistIndex { -1 };
    bool playlistModeActive { false };
};

} // namespace stage
