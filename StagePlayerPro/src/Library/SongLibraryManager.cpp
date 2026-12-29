#include "SongLibraryManager.h"
#include "Engine/SongLoader.h"
#include <algorithm>

namespace stage
{

int SongLibraryManager::scanRootFolder(const juce::File& rootDir)
{
    libraryItems.clear();
    rootFolder = rootDir;

    if (!rootDir.isDirectory())
        return 0;

    juce::Array<juce::File> subDirs;
    rootDir.findChildFiles(subDirs, juce::File::findDirectories, false);

    std::vector<juce::File> sortedDirs;
    sortedDirs.reserve(static_cast<size_t>(subDirs.size()));

    for (const auto& d : subDirs)
    {
        if (!d.getFileName().startsWithChar('.'))
            sortedDirs.push_back(d);
    }

    std::sort(sortedDirs.begin(), sortedDirs.end(),
              [](const juce::File& a, const juce::File& b)
              {
                  return a.getFileName().compareNatural(b.getFileName()) < 0;
              });

    for (const auto& dir : sortedDirs)
    {
        SongLibraryItem item;
        item.folder = dir;
        item.folderName = dir.getFileName();
        // fallbackProgram = 0: Nur echte Präfix-Nummern (z. B. 042_Song) werden als Standard-ID genommen,
        // damit das Löschen eines Ordners NIEMALS die IDs anderer Songs verschiebt!
        SongLoader::parseFolderName(item.folderName, 0, item.parsedPrefixNumber, item.title);
        item.libraryNumber = item.parsedPrefixNumber;
        libraryItems.push_back(std::move(item));
    }

    refreshEffectiveSongIds();
    return static_cast<int>(libraryItems.size());
}

void SongLibraryManager::refreshEffectiveSongIds()
{
    for (auto& item : libraryItems)
    {
        const auto s = getSettingsForSong(item.folderName);
        item.libraryNumber = (s.fixedSongId > 0) ? s.fixedSongId : item.parsedPrefixNumber;
    }
}

namespace
{

juce::String normalizeSongMatchKey(const juce::String& input)
{
    juce::String s = input.trim().toLowerCase().replaceCharacter('_', ' ');
    juce::String out;
    out.preallocateBytes(static_cast<size_t>(s.getNumBytesAsUTF8()));
    bool prevSpace = false;
    for (int i = 0; i < s.length(); ++i)
    {
        const auto ch = s[i];
        if (juce::CharacterFunctions::isWhitespace(ch))
        {
            if (!prevSpace)
            {
                out << ' ';
                prevSpace = true;
            }
        }
        else
        {
            out << ch;
            prevSpace = false;
        }
    }
    return out.trim();
}

} // namespace

const SongLibraryItem* SongLibraryManager::findByFolderName(const juce::String& folderName) const
{
    for (const auto& item : libraryItems)
        if (item.folderName == folderName)
            return &item;
    return nullptr;
}

const SongLibraryItem* SongLibraryManager::findByNameOrFolder(const juce::String& query) const
{
    const juce::String trimmed = query.trim();
    if (trimmed.isEmpty())
        return nullptr;

    // 1. Exakter Ordnername
    for (const auto& item : libraryItems)
        if (item.folderName == trimmed)
            return &item;

    // 2. Case-insensitive Ordnername oder Titel
    for (const auto& item : libraryItems)
        if (item.folderName.equalsIgnoreCase(trimmed) || item.title.equalsIgnoreCase(trimmed))
            return &item;

    // 3. Normalisierter Vergleich (Umlaute bleiben erhalten, '_' == ' ', Mehrfach-Leerzeichen kollabiert)
    const juce::String normQuery = normalizeSongMatchKey(trimmed);
    if (normQuery.isEmpty())
        return nullptr;

    for (const auto& item : libraryItems)
    {
        if (normalizeSongMatchKey(item.folderName) == normQuery
            || normalizeSongMatchKey(item.title) == normQuery)
        {
            return &item;
        }
    }

    return nullptr;
}

const SongLibraryItem* SongLibraryManager::getByLibraryNumber(int oneBasedNumber) const
{
    if (oneBasedNumber < 1)
        return nullptr;

    // 1. Exakte Übereinstimmung mit fester Song-ID (aus config.json oder Ordner-Präfix)
    for (const auto& item : libraryItems)
    {
        if (item.libraryNumber == oneBasedNumber)
            return &item;
    }

    return nullptr;
}

SongEntrySettings SongLibraryManager::getSettingsForSong(const juce::String& folderName) const
{
    auto it = songSettingsMap.find(folderName);
    if (it != songSettingsMap.end())
        return it->second;
    SongEntrySettings def;
    def.setSwitchMode(defaultSwitchMode);
    return def;
}

void SongLibraryManager::applyPlaybackSwitchModeToAllSongs(PlaybackSwitchMode mode)
{
    defaultSwitchMode = mode;
    for (auto& [key, s] : songSettingsMap)
        s.setSwitchMode(mode);
    for (const auto& item : libraryItems)
    {
        auto s = getSettingsForSong(item.folderName);
        s.setSwitchMode(mode);
        songSettingsMap[item.folderName] = s;
    }
}

void SongLibraryManager::setSettingsForSong(const juce::String& folderName, const SongEntrySettings& settings)
{
    if (folderName.isNotEmpty())
    {
        songSettingsMap[folderName] = settings;
        refreshEffectiveSongIds();
    }
}

bool SongLibraryManager::removeSongCompletely(const juce::String& folderName)
{
    if (folderName.isEmpty())
        return false;

    bool changed = (songSettingsMap.erase(folderName) > 0);

    for (auto& pl : playlists)
    {
        const auto oldSize = pl.entries.size();
        pl.entries.erase(
            std::remove_if(pl.entries.begin(),
                           pl.entries.end(),
                           [&folderName](const PlaylistEntry& entry)
                           {
                               return !entry.isRoundMarker && entry.folderName == folderName;
                           }),
            pl.entries.end());
        if (pl.entries.size() != oldSize)
            changed = true;
    }

    if (changed)
        refreshEffectiveSongIds();

    return changed;
}

void SongLibraryManager::setAllSongSettings(std::map<juce::String, SongEntrySettings> map)
{
    songSettingsMap = std::move(map);
    refreshEffectiveSongIds();
}

juce::String SongLibraryManager::findSongFolderMatchingCustomTrigger(const juce::MidiMessage& msg,
                                                                     int currentBank) const
{
    for (const auto& [folderName, settings] : songSettingsMap)
    {
        if (settings.customMidiTrigger.isValid()
            && settings.customMidiTrigger.matchesMessage(msg, currentBank))
        {
            if (findByFolderName(folderName) != nullptr)
                return folderName;
        }
    }
    return {};
}

juce::String SongLibraryManager::findConflictForFixedSongId(int songId,
                                                            const juce::String& excludeFolderName) const
{
    if (songId <= 0)
        return {};

    for (const auto& item : libraryItems)
    {
        if (item.folderName == excludeFolderName)
            continue;
        if (item.libraryNumber == songId)
            return item.folderName;
    }
    return {};
}

static bool triggersCollide(const MidiTriggerBinding& a, const MidiTriggerBinding& b) noexcept
{
    if (!a.isValid() || !b.isValid())
        return false;
    if (a.type != b.type || a.number != b.number)
        return false;

    const bool channelOverlap = (a.channel == 0 || b.channel == 0 || a.channel == b.channel);
    if (!channelOverlap)
        return false;

    const bool bankOverlap = (a.bankValue < 0 || b.bankValue < 0 || a.bankValue == b.bankValue);
    if (!bankOverlap)
        return false;

    if (a.type == MidiTriggerType::ControlChange)
        return (a.exactValue < 0 || b.exactValue < 0 || a.exactValue == b.exactValue);

    return true;
}

juce::String SongLibraryManager::findConflictForCustomTrigger(const MidiTriggerBinding& trigger,
                                                              const juce::String& excludeFolderName) const
{
    if (!trigger.isValid())
        return {};

    for (const auto& item : libraryItems)
    {
        if (item.folderName == excludeFolderName)
            continue;

        const auto s = getSettingsForSong(item.folderName);
        if (triggersCollide(trigger, s.customMidiTrigger))
            return item.folderName;
    }
    return {};
}

int SongLibraryManager::findNextFreeSongId() const
{
    int candidate = 1;
    while (findConflictForFixedSongId(candidate, {}).isNotEmpty())
        ++candidate;
    return candidate;
}

juce::String SongLibraryManager::formatSongIdAsBankPc(int songId)
{
    if (songId <= 0)
        return utf8("—");

    const int zeroBased = songId - 1;
    const int pc   = zeroBased % 128;
    const int bank = zeroBased / 128;
    const int lsb  = bank % 128;
    const int msb  = bank / 128;

    return juce::String::formatted("ID %03d  (MSB %d / LSB %d / PC %d)", songId, msb, lsb, pc);
}

void SongLibraryManager::setPlaylists(std::vector<PlaylistData> list)
{
    playlists = std::move(list);
    for (auto& pl : playlists)
    {
        for (auto& e : pl.entries)
            if (e.uid.isEmpty())
                e.uid = PlaylistEntry::generateUid();
    }

    if (playlists.empty())
        activePlaylistIndex = -1;
    else
        activePlaylistIndex = juce::jlimit(0, static_cast<int>(playlists.size()) - 1,
                                           activePlaylistIndex < 0 ? 0 : activePlaylistIndex);
}

int SongLibraryManager::createPlaylist(const juce::String& name)
{
    PlaylistData pl;
    pl.id = "pl_" + juce::String(juce::Time::currentTimeMillis());
    pl.name = name.trim().isNotEmpty() ? name.trim() : ("Gig-Playlist " + juce::String(playlists.size() + 1));
    playlists.push_back(std::move(pl));
    activePlaylistIndex = static_cast<int>(playlists.size()) - 1;
    return activePlaylistIndex;
}

int SongLibraryManager::upsertPlaylist(PlaylistData playlist, bool overwriteByName)
{
    juce::String cleanName = playlist.name.trim();
    if (cleanName.isEmpty())
        cleanName = "BandHelper Setlist " + juce::String(playlists.size() + 1);
    playlist.name = cleanName;

    for (auto& e : playlist.entries)
    {
        if (e.uid.isEmpty())
            e.uid = PlaylistEntry::generateUid();
    }

    if (overwriteByName)
    {
        for (size_t i = 0; i < playlists.size(); ++i)
        {
            if (playlists[i].name.equalsIgnoreCase(cleanName))
            {
                playlists[i].name = cleanName;
                playlists[i].entries = std::move(playlist.entries);
                activePlaylistIndex = static_cast<int>(i);
                return activePlaylistIndex;
            }
        }
    }
    else
    {
        auto nameExists = [&](const juce::String& candidate)
        {
            for (const auto& existing : playlists)
                if (existing.name.equalsIgnoreCase(candidate))
                    return true;
            return false;
        };

        if (nameExists(cleanName))
        {
            int suffix = 2;
            while (nameExists(cleanName + " (" + juce::String(suffix) + ")"))
                ++suffix;
            playlist.name = cleanName + " (" + juce::String(suffix) + ")";
        }
    }

    if (playlist.id.isEmpty())
        playlist.id = "pl_" + juce::String(juce::Time::currentTimeMillis()) + "_" + juce::String(playlists.size() + 1);

    playlists.push_back(std::move(playlist));
    activePlaylistIndex = static_cast<int>(playlists.size()) - 1;
    return activePlaylistIndex;
}

bool SongLibraryManager::renamePlaylist(int playlistIndex, const juce::String& newName)
{
    if (playlistIndex < 0 || static_cast<size_t>(playlistIndex) >= playlists.size() || newName.trim().isEmpty())
        return false;
    playlists[static_cast<size_t>(playlistIndex)].name = newName.trim();
    return true;
}

bool SongLibraryManager::deletePlaylist(int playlistIndex)
{
    if (playlistIndex < 0 || static_cast<size_t>(playlistIndex) >= playlists.size())
        return false;

    playlists.erase(playlists.begin() + playlistIndex);
    if (playlists.empty())
        activePlaylistIndex = -1;
    else
        activePlaylistIndex = juce::jlimit(0, static_cast<int>(playlists.size()) - 1, activePlaylistIndex);
    return true;
}

void SongLibraryManager::setActivePlaylistIndex(int index) noexcept
{
    if (playlists.empty())
        activePlaylistIndex = -1;
    else
        activePlaylistIndex = juce::jlimit(0, static_cast<int>(playlists.size()) - 1, index);
}

const PlaylistData* SongLibraryManager::getActivePlaylist() const noexcept
{
    if (activePlaylistIndex < 0 || static_cast<size_t>(activePlaylistIndex) >= playlists.size())
        return nullptr;
    return &playlists[static_cast<size_t>(activePlaylistIndex)];
}

juce::String SongLibraryManager::insertSongIntoActivePlaylist(const juce::String& folderName, int insertAtIndex)
{
    if (folderName.isEmpty())
        return {};
    if (playlists.empty())
        createPlaylist("Gig-Playlist 1");
    if (activePlaylistIndex < 0 || static_cast<size_t>(activePlaylistIndex) >= playlists.size())
        return {};

    auto& entries = playlists[static_cast<size_t>(activePlaylistIndex)].entries;
    auto entry = PlaylistEntry::makeSong(folderName);
    const juce::String uid = entry.uid;

    if (insertAtIndex < 0 || static_cast<size_t>(insertAtIndex) >= entries.size())
        entries.push_back(std::move(entry));
    else
        entries.insert(entries.begin() + insertAtIndex, std::move(entry));

    return uid;
}

juce::String SongLibraryManager::insertRoundIntoActivePlaylist(const juce::String& roundTitle, int insertAtIndex)
{
    if (playlists.empty())
        createPlaylist("Gig-Playlist 1");
    if (activePlaylistIndex < 0 || static_cast<size_t>(activePlaylistIndex) >= playlists.size())
        return {};

    auto& entries = playlists[static_cast<size_t>(activePlaylistIndex)].entries;

    int roundCount = 1;
    for (const auto& e : entries)
        if (e.isRoundMarker)
            ++roundCount;

    const juce::String cleanTitle = roundTitle.trim().isNotEmpty()
        ? roundTitle.trim()
        : ("Runde " + juce::String(roundCount));

    auto entry = PlaylistEntry::makeRound(cleanTitle);
    const juce::String uid = entry.uid;

    if (insertAtIndex < 0 || static_cast<size_t>(insertAtIndex) >= entries.size())
        entries.push_back(std::move(entry));
    else
        entries.insert(entries.begin() + insertAtIndex, std::move(entry));

    return uid;
}

bool SongLibraryManager::addSongToActivePlaylist(const juce::String& folderName)
{
    return insertSongIntoActivePlaylist(folderName, -1).isNotEmpty();
}

bool SongLibraryManager::renameRoundInActivePlaylist(int rawEntryIndex, const juce::String& newTitle)
{
    if (activePlaylistIndex < 0 || static_cast<size_t>(activePlaylistIndex) >= playlists.size())
        return false;
    auto& entries = playlists[static_cast<size_t>(activePlaylistIndex)].entries;
    if (rawEntryIndex < 0 || static_cast<size_t>(rawEntryIndex) >= entries.size())
        return false;
    if (!entries[static_cast<size_t>(rawEntryIndex)].isRoundMarker || newTitle.trim().isEmpty())
        return false;

    entries[static_cast<size_t>(rawEntryIndex)].roundTitle = newTitle.trim();
    return true;
}

bool SongLibraryManager::removeEntryFromActivePlaylist(int rawEntryIndex)
{
    if (activePlaylistIndex < 0 || static_cast<size_t>(activePlaylistIndex) >= playlists.size())
        return false;

    auto& entries = playlists[static_cast<size_t>(activePlaylistIndex)].entries;
    if (rawEntryIndex < 0 || static_cast<size_t>(rawEntryIndex) >= entries.size())
        return false;

    entries.erase(entries.begin() + rawEntryIndex);
    return true;
}

bool SongLibraryManager::moveEntryInActivePlaylist(int fromIndex, int targetInsertIndex)
{
    if (activePlaylistIndex < 0 || static_cast<size_t>(activePlaylistIndex) >= playlists.size())
        return false;

    auto& entries = playlists[static_cast<size_t>(activePlaylistIndex)].entries;
    const int n = static_cast<int>(entries.size());
    if (fromIndex < 0 || fromIndex >= n)
        return false;

    const int clampedTarget = juce::jlimit(0, n, targetInsertIndex);
    if (clampedTarget == fromIndex || clampedTarget == fromIndex + 1)
        return false;

    PlaylistEntry moved = std::move(entries[static_cast<size_t>(fromIndex)]);
    entries.erase(entries.begin() + fromIndex);

    const int finalIdx = (clampedTarget > fromIndex) ? (clampedTarget - 1) : clampedTarget;
    entries.insert(entries.begin() + finalIdx, std::move(moved));
    return true;
}

bool SongLibraryManager::moveSongInActivePlaylist(int fromIndex, int toIndex)
{
    if (activePlaylistIndex < 0 || static_cast<size_t>(activePlaylistIndex) >= playlists.size())
        return false;
    auto& entries = playlists[static_cast<size_t>(activePlaylistIndex)].entries;
    if (fromIndex < 0 || static_cast<size_t>(fromIndex) >= entries.size()
        || toIndex < 0 || static_cast<size_t>(toIndex) >= entries.size()
        || fromIndex == toIndex)
        return false;

    std::swap(entries[static_cast<size_t>(fromIndex)], entries[static_cast<size_t>(toIndex)]);
    return true;
}

std::vector<ResolvedPlaylistRow> SongLibraryManager::getResolvedActivePlaylistRows() const
{
    std::vector<ResolvedPlaylistRow> rows;
    const auto* pl = getActivePlaylist();
    if (pl == nullptr)
        return rows;

    rows.reserve(pl->entries.size());
    int songOrd = 1;

    for (size_t i = 0; i < pl->entries.size(); ++i)
    {
        const auto& e = pl->entries[i];
        if (e.isRoundMarker)
        {
            ResolvedPlaylistRow r;
            r.entryUid = e.uid;
            r.rawEntryIndex = static_cast<int>(i);
            r.isRoundMarker = true;
            r.roundTitle = e.roundTitle;
            r.songOrdinal = 0;
            rows.push_back(std::move(r));
        }
        else if (const auto* found = findByFolderName(e.folderName))
        {
            ResolvedPlaylistRow r;
            r.entryUid = e.uid;
            r.rawEntryIndex = static_cast<int>(i);
            r.isRoundMarker = false;
            r.songOrdinal = songOrd;
            r.songItem = *found;
            r.songItem.libraryNumber = songOrd;
            rows.push_back(std::move(r));
            ++songOrd;
        }
    }

    return rows;
}

std::vector<ResolvedPlaylistRow> SongLibraryManager::getResolvedActivePlaylistSongsOnly() const
{
    std::vector<ResolvedPlaylistRow> songs;
    for (auto& r : getResolvedActivePlaylistRows())
        if (!r.isRoundMarker)
            songs.push_back(std::move(r));
    return songs;
}

std::vector<SongLibraryItem> SongLibraryManager::getResolvedActivePlaylistItems() const
{
    std::vector<SongLibraryItem> items;
    for (const auto& s : getResolvedActivePlaylistSongsOnly())
        items.push_back(s.songItem);
    return items;
}

std::vector<PlaylistRoundJumpInfo> SongLibraryManager::getRoundsInActivePlaylist() const
{
    std::vector<PlaylistRoundJumpInfo> rounds;
    const auto* pl = getActivePlaylist();
    if (pl == nullptr)
        return rounds;

    for (size_t i = 0; i < pl->entries.size(); ++i)
    {
        const auto& e = pl->entries[i];
        if (!e.isRoundMarker)
            continue;

        PlaylistRoundJumpInfo info;
        info.roundEntryUid = e.uid;
        info.roundTitle = e.roundTitle;
        info.rawRoundEntryIndex = static_cast<int>(i);
        info.firstSongRawEntryIndex = -1;

        for (size_t j = i + 1; j < pl->entries.size(); ++j)
        {
            if (pl->entries[j].isRoundMarker)
                break; // Nächste Runde erreicht, bevor ein Song kam
            if (findByFolderName(pl->entries[j].folderName) != nullptr)
            {
                info.firstSongRawEntryIndex = static_cast<int>(j);
                break;
            }
        }

        rounds.push_back(std::move(info));
    }

    return rounds;
}

int SongLibraryManager::findBestPlaylistRowIndex(const std::vector<ResolvedPlaylistRow>& rows,
                                                 const juce::String& folderName,
                                                 const juce::String& exactEntryUid,
                                                 int referenceRowIndex) noexcept
{
    if (exactEntryUid.isNotEmpty())
    {
        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (!rows[i].isRoundMarker && rows[i].entryUid == exactEntryUid)
                return static_cast<int>(i);
        }
        return -1;
    }

    if (folderName.isNotEmpty())
    {
        int nearestAtOrAfter = -1;
        int nearestBefore = -1;

        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (rows[i].isRoundMarker || rows[i].songItem.folderName != folderName)
                continue;

            const int idx = static_cast<int>(i);
            if (referenceRowIndex < 0)
                return idx;

            if (idx >= referenceRowIndex)
            {
                if (nearestAtOrAfter < 0)
                    nearestAtOrAfter = idx;
            }
            else
            {
                nearestBefore = idx;
            }
        }

        return (nearestAtOrAfter >= 0) ? nearestAtOrAfter : nearestBefore;
    }

    return -1;
}

} // namespace stage
