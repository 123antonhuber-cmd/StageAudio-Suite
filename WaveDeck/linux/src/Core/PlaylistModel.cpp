#include "Core/PlaylistModel.h"
#include "Core/ThemePalette.h"

#include <algorithm>
#include <cmath>

namespace wavedeck
{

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

void PlaylistModel::addFile(const juce::File& file)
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
    tracks_.push_back(std::move(item));
}

void PlaylistModel::removeAt(int index)
{
    if (index >= 0 && index < static_cast<int>(tracks_.size()))
        tracks_.erase(tracks_.begin() + index);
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

bool PlaylistModel::loadFromM3u(const juce::File& m3uFile, bool replaceExisting)
{
    if (!m3uFile.existsAsFile())
        return false;

    juce::StringArray lines;
    m3uFile.readLines(lines);

    if (replaceExisting)
        tracks_.clear();

    const auto baseDir = m3uFile.getParentDirectory();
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
        tracks_.push_back(std::move(item));

        pendingTitle.clear();
        pendingArtist.clear();
        pendingDuration = 0.0;
    }

    return true;
}

bool PlaylistModel::loadFromPls(const juce::File& plsFile, bool replaceExisting)
{
    if (!plsFile.existsAsFile())
        return false;

    juce::StringArray lines;
    plsFile.readLines(lines);

    if (replaceExisting)
        tracks_.clear();

    const auto baseDir = plsFile.getParentDirectory();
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
        tracks_.push_back(std::move(item));
    }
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
