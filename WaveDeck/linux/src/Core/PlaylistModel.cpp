#include "Core/PlaylistModel.h"
#include "Core/ThemePalette.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace wavedeck
{

namespace
{

std::vector<int> normalizeUniqueSortedIndices(const std::vector<int>& raw, int listSize)
{
    std::set<int> unique;
    for (int idx : raw)
    {
        if (idx >= 0 && idx < listSize)
            unique.insert(idx);
    }
    return { unique.begin(), unique.end() };
}

} // namespace

juce::String TrackItem::formatTime(double seconds)
{
    const int totalSec = juce::jmax(0, static_cast<int>(std::floor(seconds + 0.0001)));
    const int hrs = totalSec / 3600;
    const int mins = (totalSec % 3600) / 60;
    const int secs = totalSec % 60;
    if (hrs > 0)
        return juce::String::formatted("%d:%02d:%02d", hrs, mins, secs);
    return juce::String::formatted("%02d:%02d", mins, secs);
}

juce::String TrackItem::formatTimePrecise(double seconds)
{
    const double safe = juce::jmax(0.0, seconds);
    const int totalTenths = static_cast<int>(std::floor(safe * 10.0 + 0.0001));
    const int tenths = totalTenths % 10;
    const int totalSec = totalTenths / 10;
    const int mins = totalSec / 60;
    const int secs = totalSec % 60;
    return juce::String::formatted("%02d:%02d.%d", mins, secs, tenths);
}

juce::String TrackItem::getDisplayTitle() const
{
    if (artist.isNotEmpty() && title.isNotEmpty())
        return artist + u8(" \xe2\x80\x93 ") + title;
    if (title.isNotEmpty())
        return title;
    return juce::File(filePath).getFileNameWithoutExtension();
}

double TrackItem::getPrimaryCueSeconds() const noexcept
{
    if (!cues.empty())
        return cues.front().positionSeconds;
    return cuePointSeconds;
}

const CuePoint& TrackItem::addCue(double positionSeconds, const juce::String& name)
{
    CuePoint cp;
    cp.id = juce::Uuid().toString();
    cp.positionSeconds = juce::jmax(0.0, positionSeconds);
    cp.name = name.trim().isNotEmpty()
        ? name.trim()
        : (cues.empty() ? juce::String("Start") : ("Cue " + juce::String(static_cast<int>(cues.size() + 1))));

    cues.push_back(cp);
    std::sort(cues.begin(), cues.end(), [](const CuePoint& a, const CuePoint& b)
    {
        return a.positionSeconds < b.positionSeconds;
    });
    cuePointSeconds = cues.front().positionSeconds;

    for (const auto& c : cues)
    {
        if (c.id == cp.id)
            return c;
    }
    return cues.front();
}

bool TrackItem::removeCueById(const juce::String& cueId)
{
    const auto oldSize = cues.size();
    cues.erase(std::remove_if(cues.begin(), cues.end(), [&](const CuePoint& c) { return c.id == cueId; }), cues.end());
    if (cues.size() != oldSize)
    {
        cuePointSeconds = cues.empty() ? 0.0 : cues.front().positionSeconds;
        return true;
    }
    return false;
}

void TrackItem::clearCues()
{
    cues.clear();
    cuePointSeconds = 0.0;
}

bool PlaylistModel::isSupportedAudioFile(const juce::File& file)
{
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".flac" || ext == ".ogg" ||
           ext == ".mp3" || ext == ".aiff" || ext == ".aif";
}

bool PlaylistModel::isSupportedPlaylistFile(const juce::File& file)
{
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".m3u" || ext == ".m3u8" || ext == ".pls";
}

juce::String PlaylistModel::getAudioWildcardPattern()
{
    return "*.wav;*.flac;*.ogg;*.mp3;*.aiff;*.aif";
}

juce::String PlaylistModel::getPlaylistWildcardPattern()
{
    return "*.m3u;*.m3u8;*.pls";
}

juce::String PlaylistModel::formatFileSize(int64_t bytes)
{
    if (bytes < 1024) return juce::String(bytes) + " B";
    if (bytes < 1024 * 1024) return juce::String(static_cast<double>(bytes) / 1024.0, 1) + " KB";
    return juce::String(static_cast<double>(bytes) / (1024.0 * 1024.0), 1) + " MB";
}

void PlaylistModel::clear()
{
    tracks_.clear();
}

void PlaylistModel::addTrack(const TrackItem& track)
{
    tracks_.push_back(track);
}

TrackItem PlaylistModel::makeTrackFromFile(const juce::File& file)
{
    TrackItem item;
    item.filePath = file.getFullPathName();
    item.formatLabel = file.getFileExtension().trimCharactersAtStart(".").toUpperCase();
    const auto base = file.getFileNameWithoutExtension();
    const int sepIdx = base.indexOf(" - ");
    if (sepIdx > 0)
    {
        item.artist = base.substring(0, sepIdx).trim();
        item.title = base.substring(sepIdx + 3).trim();
    }
    else
    {
        item.title = base;
    }
    return item;
}

void PlaylistModel::addFile(const juce::File& file)
{
    tracks_.push_back(makeTrackFromFile(file));
}

int PlaylistModel::insertFileAt(int insertIndex, const juce::File& file)
{
    const int clamped = juce::jlimit(0, size(), insertIndex);
    tracks_.insert(tracks_.begin() + clamped, makeTrackFromFile(file));
    return 1;
}

int PlaylistModel::insertFilesAt(int insertIndex, const juce::Array<juce::File>& files, int& currentIndexInOut)
{
    std::vector<TrackItem> collected;
    for (const auto& f : files)
    {
        if (!f.exists())
            continue;

        if (f.isDirectory())
        {
            juce::Array<juce::File> children;
            f.findChildFiles(children, juce::File::findFiles, true);
            children.sort();
            for (const auto& child : children)
            {
                if (isSupportedAudioFile(child))
                    collected.push_back(makeTrackFromFile(child));
            }
        }
        else if (isSupportedPlaylistFile(f))
        {
            auto parsed = parsePlaylistTracks(f);
            for (auto& item : parsed)
                collected.push_back(std::move(item));
        }
        else if (isSupportedAudioFile(f))
        {
            collected.push_back(makeTrackFromFile(f));
        }
    }

    if (collected.empty())
        return 0;

    const int clamped = juce::jlimit(0, size(), insertIndex);
    const int count = static_cast<int>(collected.size());
    tracks_.insert(tracks_.begin() + clamped,
                   std::make_move_iterator(collected.begin()),
                   std::make_move_iterator(collected.end()));

    if (currentIndexInOut >= clamped)
        currentIndexInOut += count;

    return count;
}

void PlaylistModel::removeAt(int index)
{
    if (index >= 0 && index < static_cast<int>(tracks_.size()))
        tracks_.erase(tracks_.begin() + index);
}

int PlaylistModel::removeIndices(const std::vector<int>& selectedIndices, int& currentIndexInOut)
{
    const auto ordered = normalizeUniqueSortedIndices(selectedIndices, size());
    if (ordered.empty())
        return 0;

    int removedBeforeCurrent = 0;
    bool currentRemoved = false;
    for (int idx : ordered)
    {
        if (idx == currentIndexInOut)
            currentRemoved = true;
        else if (idx < currentIndexInOut)
            ++removedBeforeCurrent;
    }

    for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
        tracks_.erase(tracks_.begin() + *it);

    if (currentRemoved)
        currentIndexInOut = -1;
    else if (currentIndexInOut >= 0)
        currentIndexInOut -= removedBeforeCurrent;

    return static_cast<int>(ordered.size());
}

ReorderResult PlaylistModel::moveIndicesToIndex(const std::vector<int>& selectedIndices,
                                                int insertBeforeIndex,
                                                int currentIndex)
{
    const int n = size();
    if (n == 0)
        return { false, 0, 0, currentIndex };

    const auto ordered = normalizeUniqueSortedIndices(selectedIndices, n);
    if (ordered.empty())
        return { false, 0, 0, currentIndex };

    const int clampedInsert = juce::jlimit(0, n, insertBeforeIndex);
    int removedBefore = 0;
    for (int idx : ordered)
    {
        if (idx < clampedInsert)
            ++removedBefore;
    }

    const int destIndex = clampedInsert - removedBefore;
    bool alreadyInPlace = true;
    for (size_t i = 0; i < ordered.size(); ++i)
    {
        if (ordered[i] != destIndex + static_cast<int>(i))
        {
            alreadyInPlace = false;
            break;
        }
    }

    if (alreadyInPlace)
        return { false, destIndex, static_cast<int>(ordered.size()), currentIndex };

    std::set<int> selectedSet(ordered.begin(), ordered.end());
    std::vector<TrackItem> moved;
    std::vector<TrackItem> remaining;
    moved.reserve(ordered.size());
    remaining.reserve(static_cast<size_t>(n) - ordered.size());

    int newCurrentIndex = -1;
    for (int i = 0; i < n; ++i)
    {
        if (selectedSet.count(i) != 0)
        {
            if (i == currentIndex)
                newCurrentIndex = destIndex + static_cast<int>(moved.size());
            moved.push_back(std::move(tracks_[static_cast<size_t>(i)]));
        }
        else
        {
            if (i == currentIndex)
            {
                const int remPos = static_cast<int>(remaining.size());
                newCurrentIndex = (remPos < destIndex) ? remPos : (remPos + static_cast<int>(ordered.size()));
            }
            remaining.push_back(std::move(tracks_[static_cast<size_t>(i)]));
        }
    }

    remaining.insert(remaining.begin() + destIndex,
                     std::make_move_iterator(moved.begin()),
                     std::make_move_iterator(moved.end()));
    tracks_ = std::move(remaining);

    return { true, destIndex, static_cast<int>(ordered.size()), (currentIndex >= 0 ? newCurrentIndex : -1) };
}

ReorderResult PlaylistModel::moveIndicesByOffset(const std::vector<int>& selectedIndices,
                                                 int delta,
                                                 int currentIndex)
{
    const int n = size();
    if (n == 0 || delta == 0)
        return { false, 0, 0, currentIndex };

    auto ordered = normalizeUniqueSortedIndices(selectedIndices, n);
    if (ordered.empty())
        return { false, 0, 0, currentIndex };

    bool changed = false;
    int trackedCurrent = currentIndex;

    if (delta < 0)
    {
        for (size_t i = 0; i < ordered.size(); ++i)
        {
            const int idx = ordered[i];
            const int target = idx - 1;
            if (target < 0)
                continue;
            if (i > 0 && ordered[i - 1] == target)
                continue;

            std::swap(tracks_[static_cast<size_t>(target)], tracks_[static_cast<size_t>(idx)]);
            if (trackedCurrent == idx) trackedCurrent = target;
            else if (trackedCurrent == target) trackedCurrent = idx;
            ordered[i] = target;
            changed = true;
        }
    }
    else
    {
        for (int i = static_cast<int>(ordered.size()) - 1; i >= 0; --i)
        {
            const size_t ui = static_cast<size_t>(i);
            const int idx = ordered[ui];
            const int target = idx + 1;
            if (target >= n)
                continue;
            if (ui + 1 < ordered.size() && ordered[ui + 1] == target)
                continue;

            std::swap(tracks_[static_cast<size_t>(target)], tracks_[static_cast<size_t>(idx)]);
            if (trackedCurrent == idx) trackedCurrent = target;
            else if (trackedCurrent == target) trackedCurrent = idx;
            ordered[ui] = target;
            changed = true;
        }
    }

    return { changed, ordered.front(), static_cast<int>(ordered.size()), trackedCurrent };
}

ReorderResult PlaylistModel::moveIndicesToTop(const std::vector<int>& selectedIndices, int currentIndex)
{
    return moveIndicesToIndex(selectedIndices, 0, currentIndex);
}

ReorderResult PlaylistModel::moveIndicesToBottom(const std::vector<int>& selectedIndices, int currentIndex)
{
    return moveIndicesToIndex(selectedIndices, size(), currentIndex);
}

ReorderResult PlaylistModel::moveIndicesAfterReference(const std::vector<int>& selectedIndices,
                                                       int referenceIndex,
                                                       int currentIndex)
{
    std::vector<int> filtered;
    filtered.reserve(selectedIndices.size());
    for (int idx : selectedIndices)
    {
        if (idx != referenceIndex)
            filtered.push_back(idx);
    }

    if (filtered.empty())
        return { false, 0, 0, currentIndex };

    const int insertBefore = (referenceIndex >= 0 && referenceIndex < size()) ? (referenceIndex + 1) : 0;
    return moveIndicesToIndex(filtered, insertBefore, currentIndex);
}

const TrackItem* PlaylistModel::get(int index) const noexcept
{
    if (index >= 0 && index < static_cast<int>(tracks_.size()))
        return &tracks_[static_cast<size_t>(index)];
    return nullptr;
}

TrackItem* PlaylistModel::getMutable(int index) noexcept
{
    if (index >= 0 && index < static_cast<int>(tracks_.size()))
        return &tracks_[static_cast<size_t>(index)];
    return nullptr;
}

int PlaylistModel::indexOfPath(const juce::String& filePath) const
{
    for (size_t i = 0; i < tracks_.size(); ++i)
    {
        if (tracks_[i].filePath == filePath)
            return static_cast<int>(i);
    }
    return -1;
}

int PlaylistModel::getNextIndex(int currentIndex, bool allowWrap, bool shuffle) const
{
    if (tracks_.empty()) return -1;
    if (shuffle && tracks_.size() > 1)
    {
        int next = currentIndex;
        auto& rng = juce::Random::getSystemRandom();
        for (int tries = 0; tries < 8 && next == currentIndex; ++tries)
            next = rng.nextInt(static_cast<int>(tracks_.size()));
        return next;
    }
    if (currentIndex < 0) return 0;
    if (currentIndex + 1 < static_cast<int>(tracks_.size()))
        return currentIndex + 1;
    return allowWrap ? 0 : -1;
}

int PlaylistModel::getPrevIndex(int currentIndex, bool allowWrap) const
{
    if (tracks_.empty()) return -1;
    if (currentIndex < 0) return 0;
    if (currentIndex > 0) return currentIndex - 1;
    return allowWrap ? static_cast<int>(tracks_.size()) - 1 : 0;
}

double PlaylistModel::getRemainingPlaylistSeconds(int currentIndex, double currentRemainingSeconds) const
{
    double total = 0.0;
    if (currentIndex >= 0 && currentIndex < static_cast<int>(tracks_.size()))
    {
        total += juce::jmax(0.0, currentRemainingSeconds);
        for (size_t i = static_cast<size_t>(currentIndex + 1); i < tracks_.size(); ++i)
            total += juce::jmax(0.0, tracks_[i].durationSeconds - tracks_[i].getPrimaryCueSeconds());
    }
    else
    {
        for (const auto& t : tracks_)
            total += juce::jmax(0.0, t.durationSeconds);
    }
    return total;
}

bool PlaylistModel::loadPlaylist(const juce::File& playlistFile, bool replaceExisting)
{
    if (playlistFile.getFileExtension().equalsIgnoreCase(".pls"))
        return loadFromPls(playlistFile, replaceExisting);
    return loadFromM3u(playlistFile, replaceExisting);
}

std::vector<TrackItem> PlaylistModel::parsePlaylistTracks(const juce::File& playlistFile)
{
    std::vector<TrackItem> result;
    if (!playlistFile.existsAsFile())
        return result;

    juce::StringArray lines;
    playlistFile.readLines(lines);
    const auto baseDir = playlistFile.getParentDirectory();

    if (playlistFile.getFileExtension().equalsIgnoreCase(".pls"))
    {
        std::map<int, juce::String> files;
        std::map<int, juce::String> titles;
        std::map<int, double> lengths;

        for (const auto& rawLine : lines)
        {
            const auto line = rawLine.trim();
            const int eq = line.indexOfChar('=');
            if (eq <= 0) continue;
            const auto key = line.substring(0, eq).trim();
            const auto val = line.substring(eq + 1).trim();

            if (key.startsWithIgnoreCase("File"))
                files[key.substring(4).getIntValue()] = val;
            else if (key.startsWithIgnoreCase("Title"))
                titles[key.substring(5).getIntValue()] = val;
            else if (key.startsWithIgnoreCase("Length"))
                lengths[key.substring(6).getIntValue()] = juce::jmax(0.0, val.getDoubleValue());
        }

        for (const auto& [idx, pathStr] : files)
        {
            const juce::File resolved = juce::File::isAbsolutePath(pathStr)
                ? juce::File(pathStr)
                : baseDir.getChildFile(pathStr);

            TrackItem item;
            item.filePath = resolved.getFullPathName();
            item.formatLabel = resolved.getFileExtension().trimCharactersAtStart(".").toUpperCase();
            const auto tIt = titles.find(idx);
            item.title = (tIt != titles.end() && tIt->second.isNotEmpty()) ? tIt->second : resolved.getFileNameWithoutExtension();
            const auto lIt = lengths.find(idx);
            item.durationSeconds = (lIt != lengths.end()) ? lIt->second : 0.0;
            result.push_back(std::move(item));
        }
        return result;
    }

    juce::String pendingTitle;
    juce::String pendingArtist;
    double pendingDuration = 0.0;

    for (const auto& rawLine : lines)
    {
        const auto line = rawLine.trim();
        if (line.isEmpty())
            continue;

        if (line.startsWithIgnoreCase("#EXTINF:"))
        {
            const auto after = line.substring(8);
            const int comma = after.indexOfChar(',');
            if (comma >= 0)
            {
                pendingDuration = juce::jmax(0.0, after.substring(0, comma).getDoubleValue());
                const auto display = after.substring(comma + 1).trim();
                const int dash = display.indexOf(" - ");
                if (dash > 0)
                {
                    pendingArtist = display.substring(0, dash).trim();
                    pendingTitle = display.substring(dash + 3).trim();
                }
                else
                {
                    pendingArtist.clear();
                    pendingTitle = display;
                }
            }
            continue;
        }

        if (line.startsWithChar('#'))
            continue;

        const juce::File resolved = juce::File::isAbsolutePath(line)
            ? juce::File(line)
            : baseDir.getChildFile(line);

        TrackItem item;
        item.filePath = resolved.getFullPathName();
        item.formatLabel = resolved.getFileExtension().trimCharactersAtStart(".").toUpperCase();
        item.title = pendingTitle.isNotEmpty() ? pendingTitle : resolved.getFileNameWithoutExtension();
        item.artist = pendingArtist;
        item.durationSeconds = pendingDuration;
        result.push_back(std::move(item));

        pendingTitle.clear();
        pendingArtist.clear();
        pendingDuration = 0.0;
    }

    return result;
}

bool PlaylistModel::loadFromM3u(const juce::File& m3uFile, bool replaceExisting)
{
    if (!m3uFile.existsAsFile())
        return false;

    auto parsed = parsePlaylistTracks(m3uFile);
    if (replaceExisting)
        tracks_.clear();
    tracks_.insert(tracks_.end(),
                   std::make_move_iterator(parsed.begin()),
                   std::make_move_iterator(parsed.end()));
    return true;
}

bool PlaylistModel::loadFromPls(const juce::File& plsFile, bool replaceExisting)
{
    if (!plsFile.existsAsFile())
        return false;

    auto parsed = parsePlaylistTracks(plsFile);
    if (replaceExisting)
        tracks_.clear();
    tracks_.insert(tracks_.end(),
                   std::make_move_iterator(parsed.begin()),
                   std::make_move_iterator(parsed.end()));
    return true;
}

bool PlaylistModel::saveToM3u(const juce::File& m3uFile) const
{
    juce::String out = "#EXTM3U\n";
    for (const auto& t : tracks_)
    {
        const int sec = juce::jmax(0, static_cast<int>(std::llround(t.durationSeconds)));
        const juce::String display = t.artist.isNotEmpty() ? (t.artist + " - " + t.title) : t.title;
        out << "#EXTINF:" << sec << "," << display << "\n" << t.filePath << "\n";
    }
    return m3uFile.replaceWithText(out);
}

} // namespace wavedeck
