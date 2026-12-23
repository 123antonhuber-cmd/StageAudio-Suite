#include "Core/PlaylistModel.h"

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
        return artist + juce::String::fromUTF8(" – ") + title;
    if (title.isNotEmpty())
        return title;
    return juce::File(filePath).getFileNameWithoutExtension();
}

bool PlaylistModel::isSupportedAudioFile(const juce::File& file)
{
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".flac" || ext == ".ogg" ||
           ext == ".mp3" || ext == ".aiff" || ext == ".aif";
}

juce::String PlaylistModel::getAudioWildcardPattern()
{
    return "*.wav;*.flac;*.ogg;*.mp3;*.aiff;*.aif";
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

int PlaylistModel::getNextIndex(int currentIndex, bool allowWrap) const
{
    if (tracks_.empty()) return -1;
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
            total += juce::jmax(0.0, tracks_[i].durationSeconds - tracks_[i].cuePointSeconds);
    }
    else
    {
        for (const auto& t : tracks_)
            total += juce::jmax(0.0, t.durationSeconds);
    }
    return total;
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
