#pragma once

#include "SongData.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace stage
{

class SongLoader
{
public:
    SongLoader();
    ~SongLoader();

    struct LoadResult
    {
        std::shared_ptr<SongData> song;
        juce::StringArray warnings;
        juce::String errorMessage;
        bool fromCache { false };
        double loadTimeMs { 0.0 };

        bool succeeded() const noexcept { return song != nullptr && errorMessage.isEmpty(); }
    };

    LoadResult loadSongFromFolder(const juce::File& songFolder,
                                  double targetSampleRate,
                                  int fallbackProgramNumber = 1);

    LoadResult loadSongFromFolder(const juce::File& songFolder,
                                  double targetSampleRate,
                                  int fallbackProgramNumber,
                                  const std::vector<AudioTrackDefinition>& audioDefs,
                                  const std::vector<MidiTrackDefinition>& midiDefs);

    /**
     * Lädt einen Song im Hintergrund vorab in den schnellen LRU-RAM-Cache (z. B. den nächsten
     * Song der aktiven Gig-Playlist), sodass der spätere Wechsel in < 1 ms erfolgt.
     */
    void preloadSongInBackground(const juce::File& songFolder,
                                 int fallbackProgramNumber,
                                 const std::vector<AudioTrackDefinition>& audioDefs,
                                 const std::vector<MidiTrackDefinition>& midiDefs);

    struct PreloadTarget
    {
        juce::File folder;
        int fallbackProgram { 1 };
    };

    struct CacheStats
    {
        size_t cachedSongCount { 0 };
        size_t cachedBytes { 0 };
        size_t budgetBytes { 0 };
        size_t batchRemainingCount { 0 };
        bool batchPreloadActive { false };
    };

    // 0 = Auto (40 % des aktuell freien physischen RAMs, begrenzt auf 1024..24576 MB)
    void setCacheBudgetMegabytes(int budgetMb);
    int getConfiguredBudgetMegabytes() const noexcept { return configuredBudgetMbAtom.load(std::memory_order_acquire); }
    size_t getEffectiveBudgetBytes() const noexcept;
    static size_t computeAutoCacheBudgetBytes();

    void queueBatchPreload(const std::vector<PreloadTarget>& targets,
                           const std::vector<AudioTrackDefinition>& audioDefs,
                           const std::vector<MidiTrackDefinition>& midiDefs);
    void cancelBatchPreload();
    CacheStats getCacheStats() const;

    void clearCache();

    static void parseFolderName(const juce::String& folderName,
                                int fallbackProgram,
                                int& outProgramNumber,
                                juce::String& outCleanTitle);

    static juce::File findAudioFileForDef(const juce::Array<juce::File>& files, const AudioTrackDefinition& def);
    static juce::File findMidiFileForDef(const juce::Array<juce::File>& files, const MidiTrackDefinition& def);

private:
    struct CacheEntry
    {
        juce::String cacheKey;
        std::shared_ptr<SongData> song;
        size_t memoryBytes { 0 };
    };

    static constexpr size_t kHardMaxCachedSongs = 512;

    static juce::String makeCacheKey(const juce::File& folder,
                                     const std::vector<AudioTrackDefinition>& audioDefs,
                                     const std::vector<MidiTrackDefinition>& midiDefs);

    std::shared_ptr<SongData> findInCache(const juce::String& key);
    void storeInCache(const juce::String& key, std::shared_ptr<SongData> song);
    void evictCacheToBudgetLocked();

    LoadResult loadUncachedInternal(const juce::File& songFolder,
                                    int fallbackProgramNumber,
                                    const std::vector<AudioTrackDefinition>& audioDefs,
                                    const std::vector<MidiTrackDefinition>& midiDefs);


    static bool loadAudioTrackParallel(const juce::File& file,
                                       const AudioTrackDefinition& def,
                                       AudioTrackData& outTrack,
                                       juce::String& outWarning);

    static bool loadMidiTrackParallel(const juce::File& file,
                                      const MidiTrackDefinition& def,
                                      MidiTrackData& outTrack,
                                      juce::String& outWarning);

    static void buildWaveformSummaryFast(SongData& song,
                                         const std::vector<AudioTrackDefinition>& audioDefs,
                                         int numBuckets = 1024);

    mutable std::mutex cacheMutex;
    std::deque<CacheEntry> lruCache;
    size_t totalCachedBytes { 0 };
    std::atomic<int> configuredBudgetMbAtom { 0 };

    // Hintergrund-Preload-Worker
    struct PreloadJob
    {
        juce::File folder;
        int fallbackProgram { 1 };
        std::vector<AudioTrackDefinition> audioDefs;
        std::vector<MidiTrackDefinition> midiDefs;
    };

    void preloadWorkerLoop();
    mutable std::mutex preloadMutex;
    std::condition_variable preloadCv;
    std::optional<PreloadJob> nextPreloadJob;
    std::deque<PreloadJob> batchPreloadQueue;
    bool batchPreloadRunning { false };
    bool stopPreloadWorker { false };
    std::thread preloadThread;
};

} // namespace stage
