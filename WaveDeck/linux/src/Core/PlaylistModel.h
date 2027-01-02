#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace wavedeck
{

struct CuePoint
{
    juce::String id;
    juce::String name;
    double positionSeconds = 0.0;
};

struct TrackItem
{
    juce::String filePath;
    juce::String title;
    juce::String artist;
    juce::String formatLabel;
    double durationSeconds = 0.0;
    double cuePointSeconds = 0.0;
    std::vector<CuePoint> cues;
    bool isPlaying = false;

    static juce::String formatTime(double seconds);
    static juce::String formatTimePrecise(double seconds);
    juce::String getDisplayTitle() const;
    double getPrimaryCueSeconds() const noexcept;
    const CuePoint& addCue(double positionSeconds, const juce::String& name = {});
    bool removeCueById(const juce::String& cueId);
    void clearCues();
};

struct ReorderResult
{
    bool changed = false;
    int newStartIndex = 0;
    int movedCount = 0;
    int newCurrentIndex = -1;
};

class PlaylistModel
{
public:
    static bool isSupportedAudioFile(const juce::File& file);
    static bool isSupportedPlaylistFile(const juce::File& file);
    static juce::String getAudioWildcardPattern();
    static juce::String getPlaylistWildcardPattern();
    static juce::String formatFileSize(int64_t bytes);
    static TrackItem makeTrackFromFile(const juce::File& file);
    static std::vector<TrackItem> parsePlaylistTracks(const juce::File& playlistFile);

    void clear();
    void addTrack(const TrackItem& track);
    void addFile(const juce::File& file);
    int insertFileAt(int insertIndex, const juce::File& file);
    int insertFilesAt(int insertIndex, const juce::Array<juce::File>& files, int& currentIndexInOut);
    void removeAt(int index);
    int removeIndices(const std::vector<int>& selectedIndices, int& currentIndexInOut);

    ReorderResult moveIndicesToIndex(const std::vector<int>& selectedIndices, int insertBeforeIndex, int currentIndex);
    ReorderResult moveIndicesByOffset(const std::vector<int>& selectedIndices, int delta, int currentIndex);
    ReorderResult moveIndicesToTop(const std::vector<int>& selectedIndices, int currentIndex);
    ReorderResult moveIndicesToBottom(const std::vector<int>& selectedIndices, int currentIndex);
    ReorderResult moveIndicesAfterReference(const std::vector<int>& selectedIndices, int referenceIndex, int currentIndex);

    int size() const noexcept { return static_cast<int>(tracks_.size()); }
    bool isEmpty() const noexcept { return tracks_.empty(); }
    const std::vector<TrackItem>& items() const noexcept { return tracks_; }
    std::vector<TrackItem>& items() noexcept { return tracks_; }
    const TrackItem* get(int index) const noexcept;
    TrackItem* getMutable(int index) noexcept;

    int indexOfPath(const juce::String& filePath) const;
    int getNextIndex(int currentIndex, bool allowWrap, bool shuffle = false) const;
    int getPrevIndex(int currentIndex, bool allowWrap) const;
    double getRemainingPlaylistSeconds(int currentIndex, double currentRemainingSeconds) const;

    bool loadPlaylist(const juce::File& playlistFile, bool replaceExisting);
    bool loadFromM3u(const juce::File& m3uFile, bool replaceExisting);
    bool loadFromPls(const juce::File& plsFile, bool replaceExisting);
    bool saveToM3u(const juce::File& m3uFile) const;

private:
    std::vector<TrackItem> tracks_;
};

} // namespace wavedeck
