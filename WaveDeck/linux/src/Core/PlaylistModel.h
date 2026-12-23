#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace wavedeck
{

struct TrackItem
{
    juce::String filePath;
    juce::String title;
    juce::String artist;
    double durationSeconds = 0.0;
    double cuePointSeconds = 0.0;
    bool isPlaying = false;

    static juce::String formatTime(double seconds);
    static juce::String formatTimePrecise(double seconds);
    juce::String getDisplayTitle() const;
};

class PlaylistModel
{
public:
    static bool isSupportedAudioFile(const juce::File& file);
    static juce::String getAudioWildcardPattern();

    void clear();
    void addTrack(const TrackItem& track);
    void addFile(const juce::File& file);
    void removeAt(int index);

    int size() const noexcept { return static_cast<int>(tracks_.size()); }
    bool isEmpty() const noexcept { return tracks_.empty(); }
    const std::vector<TrackItem>& items() const noexcept { return tracks_; }
    std::vector<TrackItem>& items() noexcept { return tracks_; }
    const TrackItem* get(int index) const noexcept;
    TrackItem* getMutable(int index) noexcept;

    int indexOfPath(const juce::String& filePath) const;
    int getNextIndex(int currentIndex, bool allowWrap) const;
    int getPrevIndex(int currentIndex, bool allowWrap) const;
    double getRemainingPlaylistSeconds(int currentIndex, double currentRemainingSeconds) const;

    bool loadFromM3u(const juce::File& m3uFile, bool replaceExisting);
    bool saveToM3u(const juce::File& m3uFile) const;

private:
    std::vector<TrackItem> tracks_;
};

} // namespace wavedeck
