#include "SongLoader.h"
#include "System/RuntimeHardening.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace stage
{

SongLoader::SongLoader()
{
    preloadThread = std::thread([this]() { preloadWorkerLoop(); });
}

SongLoader::~SongLoader()
{
    {
        std::lock_guard<std::mutex> lock(preloadMutex);
        stopPreloadWorker = true;
        nextPreloadJob.reset();
        batchPreloadQueue.clear();
        batchPreloadRunning = false;
    }
    preloadCv.notify_all();
    if (preloadThread.joinable())
        preloadThread.join();
}

size_t SongLoader::computeAutoCacheBudgetBytes()
{
    const auto mem = RuntimeHardening::querySystemMemoryInfo();
    const uint64_t availMb = mem.availablePhysicalMb;
    uint64_t budgetMb = (availMb * 40ULL) / 100ULL;
    if (budgetMb < 1024ULL)
        budgetMb = 1024ULL;
    if (budgetMb > 24576ULL)
        budgetMb = 24576ULL;
    return static_cast<size_t>(budgetMb) * 1024ULL * 1024ULL;
}

size_t SongLoader::getEffectiveBudgetBytes() const noexcept
{
    const int mb = configuredBudgetMbAtom.load(std::memory_order_acquire);
    if (mb <= 0)
        return computeAutoCacheBudgetBytes();
    return static_cast<size_t>(mb) * 1024ULL * 1024ULL;
}

void SongLoader::setCacheBudgetMegabytes(int budgetMb)
{
    const int clamped = (budgetMb <= 0) ? 0 : juce::jlimit(64, 65536, budgetMb);
    configuredBudgetMbAtom.store(clamped, std::memory_order_release);

    std::lock_guard<std::mutex> lock(cacheMutex);
    evictCacheToBudgetLocked();
}

void SongLoader::clearCache()
{
    cancelBatchPreload();
    std::lock_guard<std::mutex> lock(cacheMutex);
    lruCache.clear();
    totalCachedBytes = 0;
}

void SongLoader::evictCacheToBudgetLocked()
{
    const size_t budgetBytes = getEffectiveBudgetBytes();
    while (lruCache.size() > 1 && (totalCachedBytes > budgetBytes || lruCache.size() > kHardMaxCachedSongs))
    {
        totalCachedBytes = (totalCachedBytes >= lruCache.back().memoryBytes)
            ? (totalCachedBytes - lruCache.back().memoryBytes)
            : 0;
        lruCache.pop_back();
    }
}

juce::String SongLoader::makeCacheKey(const juce::File& folder,
                                      const std::vector<AudioTrackDefinition>& audioDefs,
                                      const std::vector<MidiTrackDefinition>& midiDefs)
{
    juce::int64 newestModTime = folder.getLastModificationTime().toMilliseconds();
    juce::Array<juce::File> files;
    folder.findChildFiles(files, juce::File::findFiles, false);
    for (const auto& f : files)
        newestModTime = std::max(newestModTime, f.getLastModificationTime().toMilliseconds());

    juce::String sig = folder.getFullPathName() + "|" + juce::String(newestModTime)
                     + "|A" + juce::String(audioDefs.size())
                     + "|M" + juce::String(midiDefs.size());
    for (const auto& a : audioDefs)
        sig += "|" + a.id + (a.isStereo ? "S" : "M");
    for (const auto& m : midiDefs)
        sig += "|" + m.id;
    return sig;
}

std::shared_ptr<SongData> SongLoader::findInCache(const juce::String& key)
{
    std::lock_guard<std::mutex> lock(cacheMutex);
    for (auto it = lruCache.begin(); it != lruCache.end(); ++it)
    {
        if (it->cacheKey == key)
        {
            auto hit = it->song;
            const size_t bytes = it->memoryBytes;
            lruCache.erase(it);
            lruCache.push_front({ key, hit, bytes });
            return hit;
        }
    }
    return nullptr;
}

void SongLoader::storeInCache(const juce::String& key, std::shared_ptr<SongData> song)
{
    if (song == nullptr)
        return;

    const size_t songBytes = song->estimateMemoryBytes();
    std::lock_guard<std::mutex> lock(cacheMutex);
    for (auto it = lruCache.begin(); it != lruCache.end(); ++it)
    {
        if (it->cacheKey == key)
        {
            totalCachedBytes = (totalCachedBytes >= it->memoryBytes)
                ? (totalCachedBytes - it->memoryBytes)
                : 0;
            lruCache.erase(it);
            break;
        }
    }

    lruCache.push_front({ key, std::move(song), songBytes });
    totalCachedBytes += songBytes;
    evictCacheToBudgetLocked();
}

void SongLoader::queueBatchPreload(const std::vector<PreloadTarget>& targets,
                                   const std::vector<AudioTrackDefinition>& audioDefs,
                                   const std::vector<MidiTrackDefinition>& midiDefs)
{
    {
        std::lock_guard<std::mutex> lock(preloadMutex);
        batchPreloadQueue.clear();
        for (const auto& t : targets)
        {
            if (t.folder.isDirectory())
                batchPreloadQueue.push_back(PreloadJob { t.folder, t.fallbackProgram, audioDefs, midiDefs });
        }
        batchPreloadRunning = !batchPreloadQueue.empty();
    }
    preloadCv.notify_one();
}

void SongLoader::cancelBatchPreload()
{
    std::lock_guard<std::mutex> lock(preloadMutex);
    batchPreloadQueue.clear();
    batchPreloadRunning = false;
}

SongLoader::CacheStats SongLoader::getCacheStats() const
{
    CacheStats stats;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        stats.cachedSongCount = lruCache.size();
        stats.cachedBytes = totalCachedBytes;
    }
    stats.budgetBytes = getEffectiveBudgetBytes();
    {
        std::lock_guard<std::mutex> lock(preloadMutex);
        stats.batchRemainingCount = batchPreloadQueue.size();
        stats.batchPreloadActive = batchPreloadRunning || !batchPreloadQueue.empty();
    }
    return stats;
}

void SongLoader::preloadSongInBackground(const juce::File& songFolder,
                                         int fallbackProgramNumber,
                                         const std::vector<AudioTrackDefinition>& audioDefs,
                                         const std::vector<MidiTrackDefinition>& midiDefs)
{
    if (!songFolder.isDirectory())
        return;

    {
        std::lock_guard<std::mutex> lock(preloadMutex);
        nextPreloadJob = PreloadJob { songFolder, fallbackProgramNumber, audioDefs, midiDefs };
    }
    preloadCv.notify_one();
}

void SongLoader::preloadWorkerLoop()
{
    for (;;)
    {
        PreloadJob job;
        bool isBatchJob = false;
        {
            std::unique_lock<std::mutex> lock(preloadMutex);
            preloadCv.wait(lock, [this]()
            {
                return stopPreloadWorker || nextPreloadJob.has_value() || !batchPreloadQueue.empty();
            });
            if (stopPreloadWorker)
                return;

            if (nextPreloadJob.has_value())
            {
                job = std::move(*nextPreloadJob);
                nextPreloadJob.reset();
            }
            else if (!batchPreloadQueue.empty())
            {
                job = std::move(batchPreloadQueue.front());
                batchPreloadQueue.pop_front();
                isBatchJob = true;
            }
        }

        if (isBatchJob)
        {
            const size_t effBudget = getEffectiveBudgetBytes();
            size_t curCount = 0;
            size_t curBytes = 0;
            {
                std::lock_guard<std::mutex> cLock(cacheMutex);
                curCount = lruCache.size();
                curBytes = totalCachedBytes;
            }

            const bool budgetReached = (curCount >= 1 && curBytes >= (effBudget * 90ULL) / 100ULL);
            const bool lowSystemRam = (configuredBudgetMbAtom.load(std::memory_order_acquire) == 0)
                && (RuntimeHardening::querySystemMemoryInfo().availablePhysicalMb < 1024ULL);

            if (budgetReached || lowSystemRam)
            {
                std::lock_guard<std::mutex> lock(preloadMutex);
                batchPreloadQueue.clear();
                batchPreloadRunning = false;
                continue;
            }
        }

        const auto key = makeCacheKey(job.folder, job.audioDefs, job.midiDefs);
        if (findInCache(key) == nullptr)
        {
            auto res = loadUncachedInternal(job.folder, job.fallbackProgram, job.audioDefs, job.midiDefs);
            if (res.succeeded())
                storeInCache(key, res.song);
        }

        if (isBatchJob)
        {
            std::unique_lock<std::mutex> lock(preloadMutex);
            if (batchPreloadQueue.empty())
            {
                batchPreloadRunning = false;
            }
            else if (!stopPreloadWorker && !nextPreloadJob.has_value())
            {
                preloadCv.wait_for(lock, std::chrono::milliseconds(25), [this]()
                {
                    return stopPreloadWorker || nextPreloadJob.has_value() || batchPreloadQueue.empty();
                });
            }
        }
    }
}

void SongLoader::parseFolderName(const juce::String& folderName,
                                 int fallbackProgram,
                                 int& outProgramNumber,
                                 juce::String& outCleanTitle)
{
    outProgramNumber = fallbackProgram;
    auto trimmed = folderName.trim();

    int digitCount = 0;
    while (digitCount < trimmed.length() && juce::CharacterFunctions::isDigit(trimmed[digitCount]))
        ++digitCount;

    if (digitCount > 0 && digitCount < trimmed.length())
    {
        bool hasExplicitIdPrefixSeparator = false;
        const auto nextChar = trimmed[digitCount];
        if (nextChar == '_')
        {
            // Explizites Nummern-Präfix wie "001_LiveSong_1"
            hasExplicitIdPrefixSeparator = true;
        }
        else if (nextChar == '.')
        {
            // Explizites Nummern-Präfix wie "01. Song", aber nicht Dezimalzahlen wie "3.14 Pi"
            const bool followedByDigit = (digitCount + 1 < trimmed.length())
                && juce::CharacterFunctions::isDigit(trimmed[digitCount + 1]);
            hasExplicitIdPrefixSeparator = !followedByDigit;
        }
        else if (juce::CharacterFunctions::isWhitespace(nextChar))
        {
            // Explizites Nummern-Präfix wie "042 - Highway To Hell", aber nicht "9 to 5", "1000 Träume weit" oder "9-5"
            int wsEnd = digitCount;
            while (wsEnd < trimmed.length() && juce::CharacterFunctions::isWhitespace(trimmed[wsEnd]))
                ++wsEnd;
            if (wsEnd < trimmed.length()
                && trimmed[wsEnd] == '-'
                && (wsEnd + 1 < trimmed.length())
                && juce::CharacterFunctions::isWhitespace(trimmed[wsEnd + 1]))
            {
                hasExplicitIdPrefixSeparator = true;
            }
        }

        if (hasExplicitIdPrefixSeparator)
        {
            const int parsed = trimmed.substring(0, digitCount).getIntValue();
            if (parsed > 0)
                outProgramNumber = parsed;
        }
    }

    // Vollständigen Ordnernamen als Songtitel behalten (z. B. "1000 Träume weit" nicht zerschneiden)
    outCleanTitle = trimmed.replaceCharacter('_', ' ').trim();
    if (outCleanTitle.isEmpty())
        outCleanTitle = folderName;
}

static bool hasSupportedMidiExtension(const juce::File& f)
{
    const auto ext = f.getFileExtension().toLowerCase();
    return ext == ".mid" || ext == ".midi";
}

static bool matchesStemWithBoundary(const juce::String& baseLower, const juce::String& stemLower)
{
    if (stemLower.isEmpty())
        return false;

    int searchFrom = 0;
    while (searchFrom < baseLower.length())
    {
        const int idx = baseLower.indexOf(searchFrom, stemLower);
        if (idx < 0)
            return false;

        const auto firstCh = stemLower[0];
        const auto lastCh  = stemLower.getLastCharacter();

        const bool leftBoundary = (idx == 0)
            || (juce::CharacterFunctions::isLetter(firstCh)
                    ? !juce::CharacterFunctions::isLetter(baseLower[idx - 1])
                    : !juce::CharacterFunctions::isDigit(baseLower[idx - 1]));

        const int endIdx = idx + stemLower.length();
        const bool rightBoundary = (endIdx >= baseLower.length())
            || (juce::CharacterFunctions::isLetter(lastCh)
                    ? !juce::CharacterFunctions::isLetter(baseLower[endIdx])
                    : !juce::CharacterFunctions::isDigit(baseLower[endIdx]));

        if (leftBoundary && rightBoundary)
            return true;

        searchFrom = idx + 1;
    }

    return false;
}

juce::File SongLoader::findAudioFileForDef(const juce::Array<juce::File>& files,
                                           const AudioTrackDefinition& def)
{
    juce::StringArray stemsLower;
    for (const auto& s : def.matchStems)
        if (s.trim().isNotEmpty())
            stemsLower.add(s.trim().toLowerCase());

    if (stemsLower.isEmpty() && def.id.isNotEmpty())
        stemsLower.add(def.id.toLowerCase());

    for (const char* preferredExt : { ".wav", ".mp3", ".flac", ".aiff", ".aif" })
    {
        for (const auto& stemLower : stemsLower)
        {
            for (const auto& f : files)
            {
                if (f.getFileExtension().equalsIgnoreCase(preferredExt)
                    && f.getFileNameWithoutExtension().equalsIgnoreCase(stemLower))
                {
                    return f;
                }
            }
        }
    }

    for (const char* preferredExt : { ".wav", ".mp3", ".flac", ".aiff", ".aif" })
    {
        for (const auto& stemLower : stemsLower)
        {
            for (const auto& f : files)
            {
                if (f.getFileExtension().equalsIgnoreCase(preferredExt)
                    && matchesStemWithBoundary(f.getFileNameWithoutExtension().toLowerCase(), stemLower))
                {
                    return f;
                }
            }
        }
    }

    return {};
}

juce::File SongLoader::findMidiFileForDef(const juce::Array<juce::File>& files,
                                          const MidiTrackDefinition& def)
{
    juce::StringArray stemsLower;
    for (const auto& s : def.matchStems)
        if (s.trim().isNotEmpty())
            stemsLower.add(s.trim().toLowerCase());

    if (stemsLower.isEmpty() && def.id.isNotEmpty())
        stemsLower.add(def.id.toLowerCase());

    for (const auto& stemLower : stemsLower)
    {
        for (const auto& f : files)
        {
            if (hasSupportedMidiExtension(f)
                && f.getFileNameWithoutExtension().equalsIgnoreCase(stemLower))
            {
                return f;
            }
        }
    }

    for (const auto& stemLower : stemsLower)
    {
        for (const auto& f : files)
        {
            if (hasSupportedMidiExtension(f)
                && matchesStemWithBoundary(f.getFileNameWithoutExtension().toLowerCase(), stemLower))
            {
                return f;
            }
        }
    }

    return {};
}

bool SongLoader::loadAudioTrackParallel(const juce::File& file,
                                        const AudioTrackDefinition& def,
                                        AudioTrackData& outTrack,
                                        juce::String& outWarning)
{
    // Eigener FormatManager pro Worker-Thread -> null Lock-Contention, maximale Multicore-Skalierung!
    juce::AudioFormatManager localFm;
    localFm.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(localFm.createReaderFor(file));
    if (reader == nullptr)
    {
        outWarning = utf8("Audiodatei konnte nicht gelesen werden: ") + file.getFileName();
        return false;
    }

    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
    {
        outWarning = utf8("Audiodatei ist leer oder ungültig: ") + file.getFileName();
        return false;
    }

    constexpr juce::int64 kMaxSamples = 96000LL * 60LL * 45LL;
    const int numSourceSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, kMaxSamples));
    const int numFileChannels = std::max(1, static_cast<int>(reader->numChannels));
    const int targetChannels = def.isStereo ? 2 : 1;

    outTrack.trackName = def.displayName;
    outTrack.fileName = file.getFileName();
    outTrack.isStereo = def.isStereo;
    outTrack.preferShortGrain = (def.id.equalsIgnoreCase("click") || !def.isStereo);
    outTrack.originalSampleRate = reader->sampleRate;
    outTrack.bufferSampleRate = reader->sampleRate;
    outTrack.originalChannels = numFileChannels;
    outTrack.durationSeconds = static_cast<double>(numSourceSamples) / reader->sampleRate;

    if (def.isStereo)
    {
        // Zero-Copy Direkt-Dekodierung in den Zielpuffer (spart ~200 MB RAM-Kopien + Offline-Resampler!)
        outTrack.buffer.setSize(2, numSourceSamples, false, false, false);
        if (numFileChannels >= 2)
        {
            if (!reader->read(&outTrack.buffer, 0, numSourceSamples, 0, true, true))
            {
                outWarning = utf8("Fehler beim Dekodieren von: ") + file.getFileName();
                return false;
            }
        }
        else
        {
            if (!reader->read(&outTrack.buffer, 0, numSourceSamples, 0, true, false))
            {
                outWarning = utf8("Fehler beim Dekodieren von: ") + file.getFileName();
                return false;
            }
            outTrack.buffer.copyFrom(1, 0, outTrack.buffer, 0, 0, numSourceSamples);
        }
    }
    else
    {
        if (numFileChannels == 1)
        {
            outTrack.buffer.setSize(1, numSourceSamples, false, false, false);
            if (!reader->read(&outTrack.buffer, 0, numSourceSamples, 0, true, false))
            {
                outWarning = utf8("Fehler beim Dekodieren von: ") + file.getFileName();
                return false;
            }
        }
        else
        {
            juce::AudioBuffer<float> tempStereo(2, numSourceSamples);
            if (!reader->read(&tempStereo, 0, numSourceSamples, 0, true, true))
            {
                outWarning = utf8("Fehler beim Dekodieren von: ") + file.getFileName();
                return false;
            }

            outTrack.buffer.setSize(1, numSourceSamples, false, false, false);
            const float peakL = tempStereo.getMagnitude(0, 0, numSourceSamples);
            const float peakR = tempStereo.getMagnitude(1, 0, numSourceSamples);

            if (peakR < 1.0e-5f)
                outTrack.buffer.copyFrom(0, 0, tempStereo, 0, 0, numSourceSamples);
            else if (peakL < 1.0e-5f)
                outTrack.buffer.copyFrom(0, 0, tempStereo, 1, 0, numSourceSamples);
            else
            {
                outTrack.buffer.copyFromWithRamp(0, 0, tempStereo.getReadPointer(0), numSourceSamples, 0.5f, 0.5f);
                outTrack.buffer.addFromWithRamp(0, 0, tempStereo.getReadPointer(1), numSourceSamples, 0.5f, 0.5f);
            }
        }
    }

    // Pro Spur schnelle 2048-Punkte L/R Übersichts-Hüllkurve direkt im Worker-Thread berechnen
    {
        constexpr int kOverviewBins = 2048;
        outTrack.overviewPeaksL.assign(kOverviewBins, 0.0f);
        outTrack.overviewPeaksR.assign(kOverviewBins, 0.0f);

        const float* pL = outTrack.buffer.getReadPointer(0);
        const float* pR = (outTrack.buffer.getNumChannels() > 1) ? outTrack.buffer.getReadPointer(1) : pL;
        const double spb = std::max(1.0, static_cast<double>(numSourceSamples) / static_cast<double>(kOverviewBins));

        for (int b = 0; b < kOverviewBins; ++b)
        {
            const int s0 = static_cast<int>(std::floor(b * spb));
            const int s1 = std::min(numSourceSamples, static_cast<int>(std::ceil((b + 1) * spb)));
            const int span = s1 - s0;
            if (s0 >= numSourceSamples || span <= 0)
                continue;

            const int step = std::max(1, span / 64);
            float pkL = 0.0f;
            float pkR = 0.0f;
            for (int k = s0; k < s1; k += step)
            {
                pkL = std::max(pkL, std::abs(pL[k]));
                pkR = std::max(pkR, std::abs(pR[k]));
            }
            outTrack.overviewPeaksL[static_cast<size_t>(b)] = std::min(1.0f, pkL);
            outTrack.overviewPeaksR[static_cast<size_t>(b)] = std::min(1.0f, pkR);
        }
    }

    outTrack.loaded = true;
    return true;
}

bool SongLoader::loadMidiTrackParallel(const juce::File& file,
                                       const MidiTrackDefinition& def,
                                       MidiTrackData& outTrack,
                                       juce::String& outWarning)
{
    juce::FileInputStream stream(file);
    if (!stream.openedOk())
    {
        outWarning = utf8("MIDI-Datei konnte nicht geöffnet werden: ") + file.getFileName();
        return false;
    }

    juce::MidiFile midiFile;
    if (!midiFile.readFrom(stream))
    {
        outWarning = utf8("Ungültiges Standard-MIDI-Format: ") + file.getFileName();
        return false;
    }

    midiFile.convertTimestampTicksToSeconds();

    std::vector<TimedMidiEvent> parsedEvents;
    double maxTimeSeconds = 0.0;

    for (int t = 0; t < midiFile.getNumTracks(); ++t)
    {
        const auto* seq = midiFile.getTrack(t);
        if (seq == nullptr)
            continue;

        parsedEvents.reserve(parsedEvents.size() + static_cast<size_t>(seq->getNumEvents()));

        for (int i = 0; i < seq->getNumEvents(); ++i)
        {
            const auto* holder = seq->getEventPointer(i);
            if (holder == nullptr)
                continue;

            const auto& msg = holder->message;
            const double ts = std::max(0.0, msg.getTimeStamp());
            maxTimeSeconds = std::max(maxTimeSeconds, ts);

            if (msg.isMetaEvent() || msg.isSysEx())
                continue;

            const int rawSize = msg.getRawDataSize();
            if (rawSize < 1 || rawSize > 3)
                continue;

            const uint8_t* raw = msg.getRawData();
            TimedMidiEvent ev;
            ev.timeSeconds = ts;
            ev.size = static_cast<uint8_t>(rawSize);
            ev.bytes[0] = raw[0];
            ev.bytes[1] = (rawSize > 1) ? raw[1] : 0;
            ev.bytes[2] = (rawSize > 2) ? raw[2] : 0;

            parsedEvents.push_back(ev);
        }
    }

    std::stable_sort(parsedEvents.begin(), parsedEvents.end(),
                     [](const TimedMidiEvent& a, const TimedMidiEvent& b)
                     {
                         return a.timeSeconds < b.timeSeconds;
                     });

    outTrack.trackName = def.displayName;
    outTrack.fileName = file.getFileName();
    outTrack.events = std::move(parsedEvents);
    outTrack.durationSeconds = maxTimeSeconds;
    outTrack.loaded = true;
    return true;
}

void SongLoader::buildWaveformSummaryFast(SongData& song,
                                          const std::vector<AudioTrackDefinition>& audioDefs,
                                          int numBuckets)
{
    song.waveformPeaks.assign(static_cast<size_t>(std::max(1, numBuckets)), 0.0f);
    if (song.totalDurationSeconds <= 0.0)
        return;

    const AudioTrackData* refTrack = nullptr;

    for (const char* preferredId : { "backing", "havarie", "bass", "click" })
    {
        for (size_t i = 0; i < song.numAudioTracks && i < audioDefs.size(); ++i)
        {
            if (audioDefs[i].id.equalsIgnoreCase(preferredId)
                && song.audioTracks[i].loaded
                && song.audioTracks[i].buffer.getNumSamples() > 0)
            {
                refTrack = &song.audioTracks[i];
                break;
            }
        }
        if (refTrack != nullptr)
            break;
    }

    if (refTrack == nullptr)
    {
        for (size_t i = 0; i < song.numAudioTracks; ++i)
        {
            if (song.audioTracks[i].loaded && song.audioTracks[i].buffer.getNumSamples() > 0)
            {
                refTrack = &song.audioTracks[i];
                break;
            }
        }
    }

    if (refTrack == nullptr)
        return;

    const int totalRefSamples = refTrack->buffer.getNumSamples();
    const double songSamplesAtRefRate = song.totalDurationSeconds * refTrack->bufferSampleRate;
    const double samplesPerBucket = std::max(1.0, songSamplesAtRefRate / static_cast<double>(numBuckets));
    const int numCh = refTrack->buffer.getNumChannels();
    const float* ch0 = refTrack->buffer.getReadPointer(0);
    const float* ch1 = (numCh > 1) ? refTrack->buffer.getReadPointer(1) : nullptr;

    float globalPeak = 0.01f;
    for (int b = 0; b < numBuckets; ++b)
    {
        const int startSample = static_cast<int>(std::floor(b * samplesPerBucket));
        const int endSample = std::min(totalRefSamples, static_cast<int>(std::ceil((b + 1) * samplesPerBucket)));
        const int span = endSample - startSample;
        if (startSample >= totalRefSamples || span <= 0)
            continue;

        // Schnelles Stride-Sampling (max. 96 Messpunkte pro Bucket -> < 0.1 ms Gesamtdauer!)
        const int step = std::max(1, span / 96);
        float peak = 0.0f;
        for (int idx = startSample; idx < endSample; idx += step)
        {
            peak = std::max(peak, std::abs(ch0[idx]));
            if (ch1 != nullptr)
                peak = std::max(peak, std::abs(ch1[idx]));
        }

        song.waveformPeaks[static_cast<size_t>(b)] = peak;
        globalPeak = std::max(globalPeak, peak);
    }

    if (globalPeak > 0.01f)
    {
        const float inv = 1.0f / globalPeak;
        for (auto& v : song.waveformPeaks)
            v = juce::jlimit(0.0f, 1.0f, v * inv);
    }
}

SongLoader::LoadResult SongLoader::loadSongFromFolder(const juce::File& songFolder,
                                                      double targetSampleRate,
                                                      int fallbackProgramNumber)
{
    return loadSongFromFolder(songFolder,
                              targetSampleRate,
                              fallbackProgramNumber,
                              createDefaultAudioTrackDefinitions(),
                              createDefaultMidiTrackDefinitions());
}

SongLoader::LoadResult SongLoader::loadUncachedInternal(const juce::File& songFolder,
                                                        int fallbackProgramNumber,
                                                        const std::vector<AudioTrackDefinition>& audioDefs,
                                                        const std::vector<MidiTrackDefinition>& midiDefs)
{
    LoadResult result;

    auto song = std::make_shared<SongData>();
    song->folder = songFolder;
    song->folderName = songFolder.getFileName();
    parseFolderName(song->folderName, fallbackProgramNumber, song->programNumber, song->title);

    song->numAudioTracks = std::min(audioDefs.size(), kMaxAudioTrackSlots);
    song->numMidiTracks  = std::min(midiDefs.size(),  kMaxMidiTrackSlots);

    juce::Array<juce::File> childFiles;
    songFolder.findChildFiles(childFiles, juce::File::findFiles, false);

    // Alle Audio- & MIDI-Spuren parallel auf mehreren CPU-Kernen dekodieren!
    struct TaskStatus
    {
        bool ok { false };
        juce::String warning;
    };

    std::vector<std::future<TaskStatus>> audioFutures;
    audioFutures.reserve(song->numAudioTracks);

    for (size_t i = 0; i < song->numAudioTracks; ++i)
    {
        song->audioTracks[i].trackName = audioDefs[i].displayName;
        song->audioTracks[i].isStereo  = audioDefs[i].isStereo;

        const auto file = findAudioFileForDef(childFiles, audioDefs[i]);
        if (file.existsAsFile())
        {
            const AudioTrackDefinition defCopy = audioDefs[i];
            AudioTrackData* dstTrack = &song->audioTracks[i];
            audioFutures.push_back(std::async(std::launch::async, [file, defCopy, dstTrack]()
            {
                TaskStatus st;
                st.ok = loadAudioTrackParallel(file, defCopy, *dstTrack, st.warning);
                return st;
            }));
        }
    }

    std::vector<std::future<TaskStatus>> midiFutures;
    midiFutures.reserve(song->numMidiTracks);

    for (size_t i = 0; i < song->numMidiTracks; ++i)
    {
        song->midiTracks[i].trackName = midiDefs[i].displayName;

        const auto file = findMidiFileForDef(childFiles, midiDefs[i]);
        if (file.existsAsFile())
        {
            const MidiTrackDefinition defCopy = midiDefs[i];
            MidiTrackData* dstMidi = &song->midiTracks[i];
            midiFutures.push_back(std::async(std::launch::async, [file, defCopy, dstMidi]()
            {
                TaskStatus st;
                st.ok = loadMidiTrackParallel(file, defCopy, *dstMidi, st.warning);
                return st;
            }));
        }
    }

    for (auto& fut : audioFutures)
    {
        const auto st = fut.get();
        if (!st.ok && st.warning.isNotEmpty())
            result.warnings.add(st.warning);
    }

    for (auto& fut : midiFutures)
    {
        const auto st = fut.get();
        if (!st.ok && st.warning.isNotEmpty())
            result.warnings.add(st.warning);
    }

    double maxDuration = 0.0;
    for (size_t i = 0; i < song->numAudioTracks; ++i)
        if (song->audioTracks[i].loaded)
            maxDuration = std::max(maxDuration, song->audioTracks[i].durationSeconds);

    for (size_t i = 0; i < song->numMidiTracks; ++i)
        if (song->midiTracks[i].loaded)
            maxDuration = std::max(maxDuration, song->midiTracks[i].durationSeconds);

    if (!song->hasAnyContent())
    {
        result.errorMessage = utf8("Keine gültigen Audio- (.wav/.mp3) oder MIDI-Spuren (.mid) im Ordner \"")
                            + songFolder.getFileName() + utf8("\" gefunden.");
        return result;
    }

    song->totalDurationSeconds = maxDuration;
    buildWaveformSummaryFast(*song, audioDefs);

    const auto beatsFile = BeatMap::getBeatsFileForSongFolder(songFolder);
    if (beatsFile.existsAsFile())
        BeatMap::loadFromFile(beatsFile, song->beatMap);

    const auto lightsFile = LightCueTrack::getLightsFileForSongFolder(songFolder);
    if (lightsFile.existsAsFile())
        LightCueTrack::loadFromFile(lightsFile, song->lightCues);

    const auto wingFile = WingCueTrack::getWingFileForSongFolder(songFolder);
    if (wingFile.existsAsFile())
        WingCueTrack::loadFromFile(wingFile, song->wingCues);

    result.song = std::move(song);
    return result;
}

SongLoader::LoadResult SongLoader::loadSongFromFolder(const juce::File& songFolder,
                                                      double /*targetSampleRate*/,
                                                      int fallbackProgramNumber,
                                                      const std::vector<AudioTrackDefinition>& audioDefs,
                                                      const std::vector<MidiTrackDefinition>& midiDefs)
{
    const double t0 = juce::Time::getMillisecondCounterHiRes();

    if (!songFolder.isDirectory())
    {
        LoadResult err;
        err.errorMessage = utf8("Der gewählte Song-Ordner existiert nicht: ") + songFolder.getFullPathName();
        return err;
    }

    const auto key = makeCacheKey(songFolder, audioDefs, midiDefs);
    if (auto cached = findInCache(key))
    {
        LoadResult hit;
        hit.song = cached;
        hit.fromCache = true;
        hit.loadTimeMs = juce::Time::getMillisecondCounterHiRes() - t0;
        return hit;
    }

    auto res = loadUncachedInternal(songFolder, fallbackProgramNumber, audioDefs, midiDefs);
    if (res.succeeded())
        storeInCache(key, res.song);

    res.loadTimeMs = juce::Time::getMillisecondCounterHiRes() - t0;
    return res;
}

} // namespace stage
