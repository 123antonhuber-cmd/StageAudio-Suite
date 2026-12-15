#include "MultitrackRecorderEngine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace stagerec
{

MultitrackRecorderEngine::MultitrackRecorderEngine()
{
    formatManager.registerFormat(new juce::WavAudioFormat(), true);
    formatManager.registerFormat(new juce::FlacAudioFormat(), false);

    activeProfile = createSoundCelebrationWingDefaultProfile();
    rtDirectInMap.fill(-1);
    for (auto& a : meterPeakLevels)
        a.store(0.0f, std::memory_order_relaxed);
    for (auto& c : clipLatches)
        c.store(false, std::memory_order_relaxed);

    scratchChannelBufs.resize(kMaxUsbChannels);
    scratchChannelPtrs.resize(kMaxUsbChannels, nullptr);
}

MultitrackRecorderEngine::~MultitrackRecorderEngine()
{
    stopInputPump();
    stopRecording();
}

void MultitrackRecorderEngine::setBridgeMappingName(const wchar_t* customName)
{
    std::lock_guard<std::mutex> lock(profileMutex);
    bridgeMappingName = (customName != nullptr && customName[0] != L'\0')
                            ? customName
                            : stage::kRecTapDefaultMappingName;
}

void MultitrackRecorderEngine::applyProfile(const RecProfile& profile)
{
    int preSec = 0;
    double sr = 48000.0;
    {
        std::lock_guard<std::mutex> lock(profileMutex);
        if (activeProfile.recordingRootDir != profile.recordingRootDir)
            lastFreeDiskCheckMsAtom.store(0, std::memory_order_relaxed);
        activeProfile = profile;
        preSec = juce::jlimit(0, 10, activeProfile.preRollSeconds);
        sr = currentSampleRateAtom.load(std::memory_order_relaxed);
    }
    std::lock_guard<std::mutex> prLock(preRollMutex);
    resizePreRollBufferLocked(sr, preSec);
}

void MultitrackRecorderEngine::startInputPump()
{
    if (pumpRunning.exchange(true))
        return;

    bridgeThread = std::thread([this]() { bridgePumpLoop(); });
}

void MultitrackRecorderEngine::stopInputPump()
{
    if (pumpRunning.exchange(false))
    {
        if (bridgeThread.joinable())
            bridgeThread.join();
    }
    tapConsumer.disconnect();
}

void MultitrackRecorderEngine::resizePreRollBufferLocked(double sampleRate, int preRollSec)
{
    const double safeSr = (sampleRate > 8000.0) ? sampleRate : 48000.0;
    const int neededFrames = (preRollSec > 0) ? static_cast<int>(std::llround(safeSr * preRollSec)) : 0;
    if (neededFrames == preRollCapacityFrames && std::abs(safeSr - preRollSampleRate) < 1.0)
        return;

    preRollCapacityFrames = neededFrames;
    preRollSampleRate = safeSr;
    preRollWriteCursor = 0;
    preRollValidFrames = 0;
    if (neededFrames > 0)
        preRollRing.assign(static_cast<size_t>(neededFrames) * kMaxUsbChannels, 0.0f);
    else
        preRollRing.clear();
}

void MultitrackRecorderEngine::pushFramesToPreRollLocked(const float* interleaved48Ch, int numFrames)
{
    if (preRollCapacityFrames <= 0 || numFrames <= 0 || interleaved48Ch == nullptr)
        return;

    if (numFrames >= preRollCapacityFrames)
    {
        const int skip = numFrames - preRollCapacityFrames;
        std::memcpy(preRollRing.data(),
                    interleaved48Ch + static_cast<size_t>(skip) * kMaxUsbChannels,
                    static_cast<size_t>(preRollCapacityFrames) * kMaxUsbChannels * sizeof(float));
        preRollWriteCursor = 0;
        preRollValidFrames = preRollCapacityFrames;
        return;
    }

    int remaining = numFrames;
    int srcOffset = 0;
    while (remaining > 0)
    {
        const int spaceToEnd = preRollCapacityFrames - preRollWriteCursor;
        const int chunk = std::min(remaining, spaceToEnd);
        std::memcpy(preRollRing.data() + static_cast<size_t>(preRollWriteCursor) * kMaxUsbChannels,
                    interleaved48Ch + static_cast<size_t>(srcOffset) * kMaxUsbChannels,
                    static_cast<size_t>(chunk) * kMaxUsbChannels * sizeof(float));
        preRollWriteCursor = (preRollWriteCursor + chunk) % preRollCapacityFrames;
        preRollValidFrames = std::min(preRollCapacityFrames, preRollValidFrames + chunk);
        srcOffset += chunk;
        remaining -= chunk;
    }
}

void MultitrackRecorderEngine::handleIncomingFrames(const float* interleaved48Ch, int numFrames, double sampleRate)
{
    if (interleaved48Ch == nullptr || numFrames <= 0)
        return;

    if (sampleRate > 8000.0)
        currentSampleRateAtom.store(sampleRate, std::memory_order_relaxed);

    // Live-Peak-Meter & Clip-Flags aktualisieren
    std::array<float, kMaxUsbChannels> localPeaks {};
    std::array<bool, kMaxUsbChannels> localClips {};
    for (int f = 0; f < numFrames; ++f)
    {
        const float* frame = interleaved48Ch + static_cast<size_t>(f) * kMaxUsbChannels;
        for (int ch = 0; ch < kMaxUsbChannels; ++ch)
        {
            const float v = std::abs(frame[ch]);
            if (v > localPeaks[static_cast<size_t>(ch)])
                localPeaks[static_cast<size_t>(ch)] = v;
            if (v >= 0.999f)
                localClips[static_cast<size_t>(ch)] = true;
        }
    }
    for (int ch = 0; ch < kMaxUsbChannels; ++ch)
    {
        float prev = meterPeakLevels[static_cast<size_t>(ch)].load(std::memory_order_relaxed);
        const float cand = localPeaks[static_cast<size_t>(ch)];
        while (cand > prev
               && !meterPeakLevels[static_cast<size_t>(ch)].compare_exchange_weak(prev, cand, std::memory_order_relaxed))
        {
        }
        if (localClips[static_cast<size_t>(ch)])
            clipLatches[static_cast<size_t>(ch)].store(true, std::memory_order_relaxed);
    }

    int preSec = 0;
    {
        std::lock_guard<std::mutex> lock(profileMutex);
        preSec = juce::jlimit(0, 10, activeProfile.preRollSeconds);
    }

    {
        std::lock_guard<std::mutex> prLock(preRollMutex);
        resizePreRollBufferLocked(sampleRate, preSec);
        pushFramesToPreRollLocked(interleaved48Ch, numFrames);
    }

    if (recordingAtom.load(std::memory_order_acquire))
    {
        std::vector<float> chunk(interleaved48Ch,
                                 interleaved48Ch + static_cast<size_t>(numFrames) * kMaxUsbChannels);
        {
            std::lock_guard<std::mutex> dqLock(diskQueueMutex);
            if (diskQueueFrames + static_cast<uint64_t>(numFrames) <= kMaxDiskQueueFrames)
            {
                diskQueueFrames += static_cast<uint64_t>(numFrames);
                diskQueue.push_back(std::move(chunk));
            }
            else
            {
                droppedFramesAtom.fetch_add(static_cast<uint64_t>(numFrames), std::memory_order_relaxed);
            }
        }
        diskCv.notify_one();
    }
}

void MultitrackRecorderEngine::pushTestFrames(const float* interleaved48Ch, int numFrames, double sampleRate)
{
    handleIncomingFrames(interleaved48Ch, numFrames, sampleRate);
}

void MultitrackRecorderEngine::bridgePumpLoop()
{
    std::vector<float> rxBuf(4096u * kMaxUsbChannels, 0.0f);
    int64_t lastConnectTryMs = 0;

    while (pumpRunning.load(std::memory_order_acquire))
    {
        AudioSourceMode mode = AudioSourceMode::StagePlayerBridge;
        std::wstring mapNameCopy;
        {
            std::lock_guard<std::mutex> lock(profileMutex);
            mode = activeProfile.audioSourceMode;
            mapNameCopy = bridgeMappingName;
        }

        if (mode != AudioSourceMode::StagePlayerBridge)
        {
            if (tapConsumer.isConnected())
                tapConsumer.disconnect();
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            continue;
        }

        const int64_t nowMs = juce::Time::currentTimeMillis();
        if (!tapConsumer.isConnected())
        {
            if (nowMs - lastConnectTryMs >= 200)
            {
                lastConnectTryMs = nowMs;
                tapConsumer.connect(mapNameCopy.c_str());
            }
            std::lock_guard<std::mutex> bLock(bridgeStatusMutex);
            lastBridgeStatus = BridgeLiveStatus{};
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }

        stage::RecTapTransportSnapshot snap;
        const bool gotSnap = tapConsumer.readTransportMetadata(snap);
        const bool alive = tapConsumer.isConnectedAndAlive(nowMs, 2500);

        {
            std::lock_guard<std::mutex> bLock(bridgeStatusMutex);
            lastBridgeStatus.connected = true;
            lastBridgeStatus.producerAlive = alive;
            if (gotSnap)
            {
                lastBridgeStatus.stagePlayerPlaying = snap.playing;
                lastBridgeStatus.stagePlayerLiveLock = snap.liveLockActive;
                lastBridgeStatus.sampleRate = (snap.sampleRateHz > 0u) ? static_cast<double>(snap.sampleRateHz) : 48000.0;
                lastBridgeStatus.activeInputCount = static_cast<int>(snap.numActiveInputs);
                lastBridgeStatus.songFolder = juce::String::fromUTF8(snap.songFolder);
                lastBridgeStatus.songTitle  = juce::String::fromUTF8(snap.songTitle);
                lastBridgeStatus.audioDeviceName = juce::String::fromUTF8(snap.audioDeviceName);
            }
        }

        if (gotSnap && snap.sampleRateHz > 0u)
            currentSampleRateAtom.store(static_cast<double>(snap.sampleRateHz), std::memory_order_relaxed);

        uint64_t dropped = 0;
        const int readN = tapConsumer.readFrames(rxBuf.data(), 4096, dropped);
        if (dropped > 0)
            droppedFramesAtom.fetch_add(dropped, std::memory_order_relaxed);

        if (readN > 0)
        {
            const double sr = currentSampleRateAtom.load(std::memory_order_relaxed);
            handleIncomingFrames(rxBuf.data(), readN, sr);
        }
        else
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
    }
}

void MultitrackRecorderEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    rtDirectInMap.fill(-1);
    if (device == nullptr)
        return;

    const double sr = device->getCurrentSampleRate();
    if (sr > 8000.0)
        currentSampleRateAtom.store(sr, std::memory_order_relaxed);

    const auto inBits = device->getActiveInputChannels();
    int activeIdx = 0;
    for (int phys = 0; phys < kMaxUsbChannels; ++phys)
    {
        if (inBits[phys])
            rtDirectInMap[static_cast<size_t>(phys)] = activeIdx++;
    }
    directScratchInterleaved.assign(static_cast<size_t>(std::max(256, device->getCurrentBufferSizeSamples())) * kMaxUsbChannels, 0.0f);
}

void MultitrackRecorderEngine::audioDeviceStopped()
{
    rtDirectInMap.fill(-1);
}

void MultitrackRecorderEngine::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                              int numInputChannels,
                                                              float* const* outputChannelData,
                                                              int numOutputChannels,
                                                              int numSamples,
                                                              const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
    }

    AudioSourceMode mode = AudioSourceMode::StagePlayerBridge;
    {
        std::lock_guard<std::mutex> lock(profileMutex);
        mode = activeProfile.audioSourceMode;
    }
    if (mode != AudioSourceMode::DirectAsio || inputChannelData == nullptr || numInputChannels <= 0 || numSamples <= 0)
        return;

    if (directScratchInterleaved.size() < static_cast<size_t>(numSamples) * kMaxUsbChannels)
        directScratchInterleaved.resize(static_cast<size_t>(numSamples) * kMaxUsbChannels, 0.0f);

    for (int f = 0; f < numSamples; ++f)
    {
        float* dst = directScratchInterleaved.data() + static_cast<size_t>(f) * kMaxUsbChannels;
        for (int ch = 0; ch < kMaxUsbChannels; ++ch)
        {
            const int activeIdx = rtDirectInMap[static_cast<size_t>(ch)];
            dst[ch] = (activeIdx >= 0 && activeIdx < numInputChannels && inputChannelData[activeIdx] != nullptr)
                          ? inputChannelData[activeIdx][f]
                          : 0.0f;
        }
    }

    handleIncomingFrames(directScratchInterleaved.data(),
                         numSamples,
                         currentSampleRateAtom.load(std::memory_order_relaxed));
}

juce::File MultitrackRecorderEngine::makeUniqueSessionFolder(const juce::File& dateDir, const juce::String& baseName)
{
    const auto cleanBase = sanitizeFilename(baseName);
    auto candidate = dateDir.getChildFile(cleanBase);
    if (!candidate.exists())
        return candidate;

    for (int take = 2; take <= 999; ++take)
    {
        candidate = dateDir.getChildFile(cleanBase + "_Take" + juce::String(take));
        if (!candidate.exists())
            return candidate;
    }
    return dateDir.getChildFile(cleanBase + "_" + juce::Time::getCurrentTime().formatted("%H%M%S"));
}

bool MultitrackRecorderEngine::startRecording(const juce::File& rootDir,
                                              const juce::String& sessionBaseName,
                                              bool songSyncAuto,
                                              const juce::String& songKey)
{
    if (recordingAtom.load(std::memory_order_acquire))
        stopRecording();

    RecProfile profileCopy;
    {
        std::lock_guard<std::mutex> lock(profileMutex);
        profileCopy = activeProfile;
    }

    const double sr = currentSampleRateAtom.load(std::memory_order_relaxed);
    const double safeSr = (sr > 8000.0) ? sr : 48000.0;

    const juce::File effectiveRoot = rootDir.getFullPathName().isNotEmpty()
        ? rootDir
        : juce::File(profileCopy.recordingRootDir);
    if (!effectiveRoot.isDirectory() && !effectiveRoot.createDirectory())
        return false;

    const auto now = juce::Time::getCurrentTime();
    const juce::File dateDir = effectiveRoot.getChildFile(now.formatted("%Y-%m-%d") + "_Show");
    if (!dateDir.isDirectory() && !dateDir.createDirectory())
        return false;

    const juce::File sessionDir = makeUniqueSessionFolder(dateDir, sessionBaseName);
    if (!sessionDir.isDirectory() && !sessionDir.createDirectory())
        return false;

    auto createFormatWriter = [this, safeSr](const juce::File& outFile, int numChannels, RecOutputFormat fmt) -> std::unique_ptr<juce::AudioFormatWriter>
    {
        outFile.deleteFile();
        auto stream = outFile.createOutputStream();
        if (stream == nullptr)
            return nullptr;

        juce::StringPairArray meta;
        std::unique_ptr<juce::AudioFormatWriter> w;
        if (fmt == RecOutputFormat::Flac24Split)
        {
            if (auto* flac = formatManager.findFormatForFileExtension("flac"))
                w.reset(flac->createWriterFor(stream.release(), safeSr, static_cast<unsigned int>(numChannels), 24, meta, 5));
        }
        else if (fmt == RecOutputFormat::PolyWav24Rf64)
        {
            if (auto* wav = formatManager.findFormatForFileExtension("wav"))
                w.reset(wav->createWriterFor(stream.release(), safeSr, juce::AudioChannelSet::discreteChannels(numChannels), 24, meta, 0));
        }
        else
        {
            const int bits = (fmt == RecOutputFormat::Wav16Split) ? 16 : 24;
            if (auto* wav = formatManager.findFormatForFileExtension("wav"))
                w.reset(wav->createWriterFor(stream.release(), safeSr, static_cast<unsigned int>(numChannels), bits, meta, 0));
        }
        return w;
    };

    std::lock_guard<std::mutex> sLock(sessionMutex);
    writerSlots.clear();
    openOutputFiles.clear();
    polyWriter.reset();
    polyFileName.clear();
    polyMode = (profileCopy.outputFormat == RecOutputFormat::PolyWav24Rf64);
    activeMarkers.clear();
    markersDirty = false;
    recordedFramesAtom.store(0, std::memory_order_relaxed);
    writtenBytesAtom.store(0, std::memory_order_relaxed);
    droppedFramesAtom.store(0, std::memory_order_relaxed);

    if (polyMode)
    {
        int totalPolyCh = 0;
        for (const auto& t : profileCopy.tracks)
        {
            if (!t.armed)
                continue;
            WriterSlot slot;
            slot.trackDef = t;
            slot.channelCount = t.isStereo ? 2 : 1;
            slot.polyChannelOffset = totalPolyCh;
            totalPolyCh += slot.channelCount;
            writerSlots.push_back(std::move(slot));
        }
        if (totalPolyCh <= 0)
            return false;

        polyFileName = "Multitrack_" + juce::String(totalPolyCh) + "ch.wav";
        const auto polyFile = sessionDir.getChildFile(polyFileName);
        polyWriter = createFormatWriter(polyFile, totalPolyCh, RecOutputFormat::PolyWav24Rf64);
        if (polyWriter == nullptr)
        {
            writerSlots.clear();
            polyFileName.clear();
            return false;
        }
        openOutputFiles.push_back(polyFile);
    }
    else
    {
        const juce::String ext = (profileCopy.outputFormat == RecOutputFormat::Flac24Split) ? ".flac" : ".wav";
        int idx = 0;
        for (const auto& t : profileCopy.tracks)
        {
            if (!t.armed)
                continue;
            ++idx;
            const juce::String prefix = juce::String(idx).paddedLeft('0', 2) + "_" + sanitizeFilename(t.name);

            WriterSlot slot;
            slot.trackDef = t;
            slot.channelCount = t.isStereo ? 2 : 1;

            if (t.isStereo && profileCopy.stereoPairMode == StereoPairMode::DualMonoFiles)
            {
                slot.fileLeftName  = prefix + "_L" + ext;
                slot.fileRightName = prefix + "_R" + ext;
                const auto fL = sessionDir.getChildFile(slot.fileLeftName);
                const auto fR = sessionDir.getChildFile(slot.fileRightName);
                slot.writerL = createFormatWriter(fL, 1, profileCopy.outputFormat);
                slot.writerR = createFormatWriter(fR, 1, profileCopy.outputFormat);
                if (slot.writerL == nullptr || slot.writerR == nullptr)
                {
                    writerSlots.clear();
                    openOutputFiles.clear();
                    return false;
                }
                openOutputFiles.push_back(fL);
                openOutputFiles.push_back(fR);
            }
            else
            {
                slot.fileLeftName = prefix + ext;
                const auto fMain = sessionDir.getChildFile(slot.fileLeftName);
                slot.writerL = createFormatWriter(fMain, slot.channelCount, profileCopy.outputFormat);
                if (slot.writerL == nullptr)
                {
                    writerSlots.clear();
                    openOutputFiles.clear();
                    return false;
                }
                openOutputFiles.push_back(fMain);
            }
            writerSlots.push_back(std::move(slot));
        }
        if (writerSlots.empty())
            return false;
    }

    currentSessionFolder = sessionDir;
    currentSessionTitle  = sessionBaseName;
    sessionSampleRate    = safeSr;
    sessionFormat        = profileCopy.outputFormat;
    lastPeriodicJsonSaveMs = juce::Time::currentTimeMillis();

    if (songSyncAuto)
    {
        syncAutoRecordingActive = true;
        activeSyncSongFolder = songKey;
    }
    postRollPending = false;
    postRollDeadlineMs = 0;

    // Pre-Roll aus dem RAM-Puffer nahtlos als ersten Block einreihen
    {
        std::lock_guard<std::mutex> dqLock(diskQueueMutex);
        diskQueue.clear();
        diskQueueFrames = 0;

        std::lock_guard<std::mutex> prLock(preRollMutex);
        if (profileCopy.preRollSeconds > 0 && preRollValidFrames > 0 && preRollCapacityFrames > 0)
        {
            const int startIdx = (preRollWriteCursor - preRollValidFrames + preRollCapacityFrames) % preRollCapacityFrames;
            std::vector<float> preChunk(static_cast<size_t>(preRollValidFrames) * kMaxUsbChannels, 0.0f);
            const int firstPart = std::min(preRollValidFrames, preRollCapacityFrames - startIdx);
            std::memcpy(preChunk.data(),
                        preRollRing.data() + static_cast<size_t>(startIdx) * kMaxUsbChannels,
                        static_cast<size_t>(firstPart) * kMaxUsbChannels * sizeof(float));
            const int secondPart = preRollValidFrames - firstPart;
            if (secondPart > 0)
            {
                std::memcpy(preChunk.data() + static_cast<size_t>(firstPart) * kMaxUsbChannels,
                            preRollRing.data(),
                            static_cast<size_t>(secondPart) * kMaxUsbChannels * sizeof(float));
            }
            diskQueueFrames += static_cast<uint64_t>(preRollValidFrames);
            diskQueue.push_back(std::move(preChunk));
        }
    }

    writeSessionJsonLocked(false);

    writerThreadRunning.store(true, std::memory_order_release);
    recordingAtom.store(true, std::memory_order_release);
    diskThread = std::thread([this]() { diskWriterLoop(); });
    diskCv.notify_one();
    return true;
}

void MultitrackRecorderEngine::diskWriterLoop()
{
    while (true)
    {
        std::vector<float> block;
        {
            std::unique_lock<std::mutex> lock(diskQueueMutex);
            diskCv.wait(lock, [this]()
            {
                return !diskQueue.empty() || !writerThreadRunning.load(std::memory_order_acquire);
            });

            if (!diskQueue.empty())
            {
                block = std::move(diskQueue.front());
                diskQueue.pop_front();
                const uint64_t blockFrames = block.size() / kMaxUsbChannels;
                diskQueueFrames = (diskQueueFrames >= blockFrames) ? (diskQueueFrames - blockFrames) : 0;
            }
            else if (!writerThreadRunning.load(std::memory_order_acquire))
            {
                break;
            }
        }

        if (block.empty())
            continue;

        const int frames = static_cast<int>(block.size() / kMaxUsbChannels);
        if (frames <= 0)
            continue;

        for (auto& buf : scratchChannelBufs)
        {
            if (static_cast<int>(buf.size()) < frames)
                buf.resize(static_cast<size_t>(frames), 0.0f);
        }

        std::lock_guard<std::mutex> sLock(sessionMutex);
        if (polyMode && polyWriter != nullptr)
        {
            int polyCh = 0;
            for (const auto& slot : writerSlots)
            {
                const int in0 = slot.trackDef.recInputChannel;
                for (int c = 0; c < slot.channelCount; ++c)
                {
                    const int srcCh = in0 + c;
                    float* dst = scratchChannelBufs[static_cast<size_t>(polyCh)].data();
                    if (srcCh >= 0 && srcCh < kMaxUsbChannels)
                    {
                        for (int f = 0; f < frames; ++f)
                            dst[f] = block[static_cast<size_t>(f) * kMaxUsbChannels + static_cast<size_t>(srcCh)];
                    }
                    else
                    {
                        std::fill(dst, dst + frames, 0.0f);
                    }
                    scratchChannelPtrs[static_cast<size_t>(polyCh)] = dst;
                    ++polyCh;
                }
            }
            polyWriter->writeFromFloatArrays(scratchChannelPtrs.data(), polyCh, frames);
        }
        else
        {
            for (auto& slot : writerSlots)
            {
                const int chL = slot.trackDef.recInputChannel;
                float* dstL = scratchChannelBufs[0].data();
                if (chL >= 0 && chL < kMaxUsbChannels)
                {
                    for (int f = 0; f < frames; ++f)
                        dstL[f] = block[static_cast<size_t>(f) * kMaxUsbChannels + static_cast<size_t>(chL)];
                }
                else
                {
                    std::fill(dstL, dstL + frames, 0.0f);
                }

                if (slot.channelCount == 2)
                {
                    const int chR = chL + 1;
                    float* dstR = scratchChannelBufs[1].data();
                    if (chR >= 0 && chR < kMaxUsbChannels)
                    {
                        for (int f = 0; f < frames; ++f)
                            dstR[f] = block[static_cast<size_t>(f) * kMaxUsbChannels + static_cast<size_t>(chR)];
                    }
                    else
                    {
                        std::fill(dstR, dstR + frames, 0.0f);
                    }

                    if (slot.writerR != nullptr)
                    {
                        const float* ptrL = dstL;
                        const float* ptrR = dstR;
                        slot.writerL->writeFromFloatArrays(&ptrL, 1, frames);
                        slot.writerR->writeFromFloatArrays(&ptrR, 1, frames);
                    }
                    else if (slot.writerL != nullptr)
                    {
                        const float* ptrs[2] = { dstL, dstR };
                        slot.writerL->writeFromFloatArrays(ptrs, 2, frames);
                    }
                }
                else if (slot.writerL != nullptr)
                {
                    const float* ptrL = dstL;
                    slot.writerL->writeFromFloatArrays(&ptrL, 1, frames);
                }
            }
        }

        const uint64_t totalFrames = recordedFramesAtom.fetch_add(static_cast<uint64_t>(frames), std::memory_order_relaxed)
                                   + static_cast<uint64_t>(frames);

        const int64_t nowMs = juce::Time::currentTimeMillis();
        if (markersDirty || (nowMs - lastPeriodicJsonSaveMs >= 5000))
        {
            lastPeriodicJsonSaveMs = nowMs;
            markersDirty = false;
            writeSessionJsonLocked(false);

            uint64_t bytes = 0;
            for (const auto& f : openOutputFiles)
                bytes += static_cast<uint64_t>(std::max<juce::int64>(0, f.getSize()));
            if (bytes == 0)
                bytes = totalFrames * static_cast<uint64_t>(std::max<size_t>(1, openOutputFiles.size())) * 3u;
            writtenBytesAtom.store(bytes, std::memory_order_relaxed);
        }
    }
}

juce::File MultitrackRecorderEngine::stopRecording()
{
    recordingAtom.store(false, std::memory_order_release);
    writerThreadRunning.store(false, std::memory_order_release);
    diskCv.notify_all();
    if (diskThread.joinable())
        diskThread.join();

    juce::File finishedFolder;
    {
        std::lock_guard<std::mutex> sLock(sessionMutex);
        finishedFolder = currentSessionFolder;

        if (polyWriter != nullptr)
        {
            polyWriter->flush();
            polyWriter.reset();
        }
        for (auto& slot : writerSlots)
        {
            if (slot.writerL != nullptr)
            {
                slot.writerL->flush();
                slot.writerL.reset();
            }
            if (slot.writerR != nullptr)
            {
                slot.writerR->flush();
                slot.writerR.reset();
            }
        }

        uint64_t totalBytes = 0;
        for (const auto& f : openOutputFiles)
            totalBytes += static_cast<uint64_t>(std::max<juce::int64>(0, f.getSize()));
        writtenBytesAtom.store(totalBytes, std::memory_order_relaxed);

        if (currentSessionFolder.isDirectory())
            writeSessionJsonLocked(true);

        writerSlots.clear();
        openOutputFiles.clear();
    }

    syncAutoRecordingActive = false;
    activeSyncSongFolder.clear();
    postRollPending = false;
    postRollDeadlineMs = 0;
    return finishedFolder;
}

void MultitrackRecorderEngine::addMarker(const juce::String& label)
{
    if (!recordingAtom.load(std::memory_order_acquire))
        return;

    const double sr = (sessionSampleRate > 0.0) ? sessionSampleRate : 48000.0;
    const double sec = static_cast<double>(recordedFramesAtom.load(std::memory_order_relaxed)) / sr;

    std::lock_guard<std::mutex> sLock(sessionMutex);
    activeMarkers.push_back({ sec, label.trim().isNotEmpty() ? label.trim() : juce::String("Marker") });
    markersDirty = true;
}

void MultitrackRecorderEngine::tickAutomation(int64_t nowMs)
{
    const auto bs = getBridgeStatus();
    if (!bs.connected || !bs.producerAlive)
        return;

    tickSongSync(bs.stagePlayerPlaying, bs.songFolder, bs.songTitle, nowMs);
}

void MultitrackRecorderEngine::tickSongSync(bool stagePlayerPlaying,
                                            const juce::String& songFolder,
                                            const juce::String& songTitle,
                                            int64_t nowMs)
{
    RecProfile prof;
    {
        std::lock_guard<std::mutex> lock(profileMutex);
        prof = activeProfile;
    }

    const juce::String songDisplay = songTitle.trim().isNotEmpty()
        ? songTitle.trim()
        : (songFolder.trim().isNotEmpty() ? songFolder.trim() : juce::String("Song"));

    if (prof.recTriggerMode == RecTriggerMode::ContinuousShow)
    {
        if (recordingAtom.load(std::memory_order_acquire))
        {
            const bool justStarted = stagePlayerPlaying && !prevStagePlayerPlaying;
            const bool switchedWhilePlaying = stagePlayerPlaying && (songDisplay != prevContinuousSongKey);
            if (justStarted || switchedWhilePlaying)
            {
                addMarker(songDisplay);
                prevContinuousSongKey = songDisplay;
            }
        }
        prevStagePlayerPlaying = stagePlayerPlaying;
        return;
    }

    if (prof.recTriggerMode == RecTriggerMode::SongSync)
    {
        if (stagePlayerPlaying)
        {
            postRollPending = false;
            postRollDeadlineMs = 0;

            if (!recordingAtom.load(std::memory_order_acquire))
            {
                startRecording(juce::File(prof.recordingRootDir), songDisplay, true, songDisplay);
            }
            else if (syncAutoRecordingActive && songDisplay != activeSyncSongFolder)
            {
                stopRecording();
                startRecording(juce::File(prof.recordingRootDir), songDisplay, true, songDisplay);
            }
        }
        else if (recordingAtom.load(std::memory_order_acquire) && syncAutoRecordingActive)
        {
            if (prof.postRollSeconds <= 0)
            {
                stopRecording();
            }
            else if (!postRollPending)
            {
                postRollPending = true;
                postRollDeadlineMs = nowMs + static_cast<int64_t>(prof.postRollSeconds) * 1000LL;
            }
            else if (nowMs >= postRollDeadlineMs)
            {
                stopRecording();
            }
        }
    }

    prevStagePlayerPlaying = stagePlayerPlaying;
}

void MultitrackRecorderEngine::writeSessionJsonLocked(bool isFinal) const
{
    if (!currentSessionFolder.isDirectory())
        return;

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", 1);
    root->setProperty("sessionName", currentSessionTitle);
    root->setProperty("finalized", isFinal);
    root->setProperty("createdAt", juce::Time::getCurrentTime().toISO8601(true));
    root->setProperty("sampleRate", sessionSampleRate);
    root->setProperty("outputFormat", static_cast<int>(sessionFormat));
    root->setProperty("polyFile", polyMode ? polyFileName : juce::String());

    juce::Array<juce::var> trackArr;
    int idx = 0;
    for (const auto& slot : writerSlots)
    {
        juce::DynamicObject::Ptr tObj = new juce::DynamicObject();
        tObj->setProperty("index", idx++);
        tObj->setProperty("id", slot.trackDef.id);
        tObj->setProperty("name", slot.trackDef.name);
        tObj->setProperty("isStereo", slot.trackDef.isStereo);
        tObj->setProperty("fileLeft", slot.fileLeftName);
        tObj->setProperty("fileRight", slot.fileRightName);
        tObj->setProperty("polyChannelOffset", slot.polyChannelOffset);
        tObj->setProperty("vscOutputChannel", slot.trackDef.vscOutputChannel);
        tObj->setProperty("wingChannelNumber", slot.trackDef.wingChannelNumber);
        tObj->setProperty("vscMuted", slot.trackDef.vscMuted);
        tObj->setProperty("vscSolo", slot.trackDef.vscSolo);
        tObj->setProperty("vscGainDb", static_cast<double>(slot.trackDef.vscGainDb));
        trackArr.add(juce::var(tObj.get()));
    }
    root->setProperty("tracks", trackArr);

    juce::Array<juce::var> markerArr;
    for (const auto& m : activeMarkers)
    {
        juce::DynamicObject::Ptr mObj = new juce::DynamicObject();
        mObj->setProperty("timeSeconds", m.timeSeconds);
        mObj->setProperty("label", m.label);
        markerArr.add(juce::var(mObj.get()));
    }
    root->setProperty("markers", markerArr);

    const auto sessionFile = currentSessionFolder.getChildFile("session.json");
    const auto tmpFile = currentSessionFolder.getChildFile("session.json.tmp");
    if (tmpFile.replaceWithText(juce::JSON::toString(juce::var(root.get())), false, false, "\n"))
        tmpFile.moveFileTo(sessionFile);
}

BridgeLiveStatus MultitrackRecorderEngine::getBridgeStatus() const
{
    std::lock_guard<std::mutex> lock(bridgeStatusMutex);
    return lastBridgeStatus;
}

RecorderStatusSnapshot MultitrackRecorderEngine::getRecorderStatus() const
{
    RecorderStatusSnapshot snap;
    snap.recording = recordingAtom.load(std::memory_order_acquire);
    snap.recordedFrames = recordedFramesAtom.load(std::memory_order_relaxed);
    snap.writtenBytes = writtenBytesAtom.load(std::memory_order_relaxed);
    snap.droppedFrames = droppedFramesAtom.load(std::memory_order_relaxed);

    const double sr = currentSampleRateAtom.load(std::memory_order_relaxed);
    snap.sampleRate = (sr > 8000.0) ? sr : 48000.0;
    snap.recordedSeconds = static_cast<double>(snap.recordedFrames) / snap.sampleRate;
    snap.postRollActive = postRollPending && snap.recording;
    if (snap.postRollActive)
    {
        const int64_t remMs = std::max<int64_t>(0, postRollDeadlineMs - juce::Time::currentTimeMillis());
        snap.postRollRemainingSec = static_cast<double>(remMs) / 1000.0;
    }

    juce::File rootForSpace;
    {
        std::lock_guard<std::mutex> lock(profileMutex);
        rootForSpace = juce::File(activeProfile.recordingRootDir);
    }

    // Lock-frei nur UI-seitig; kurze Session-Metadaten lesen
    if (snap.recording)
    {
        std::lock_guard<std::mutex> sLock(const_cast<std::mutex&>(sessionMutex));
        snap.sessionFolder = currentSessionFolder;
        snap.sessionTitle = currentSessionTitle;
        snap.markerCount = activeMarkers.size();
        if (currentSessionFolder.exists())
            rootForSpace = currentSessionFolder;
    }

    if (rootForSpace.getFullPathName().isNotEmpty())
    {
        const int64_t nowMs = juce::Time::currentTimeMillis();
        const int64_t lastMs = lastFreeDiskCheckMsAtom.load(std::memory_order_relaxed);
        uint64_t cached = cachedFreeDiskBytesAtom.load(std::memory_order_relaxed);
        if (cached == 0 || (nowMs - lastMs) >= 5000)
        {
            cached = static_cast<uint64_t>(std::max<juce::int64>(0, rootForSpace.getBytesFreeOnVolume()));
            cachedFreeDiskBytesAtom.store(cached, std::memory_order_relaxed);
            lastFreeDiskCheckMsAtom.store(nowMs, std::memory_order_relaxed);
        }
        snap.freeDiskBytes = cached;
    }

    return snap;
}

std::array<float, kMaxUsbChannels> MultitrackRecorderEngine::consumePeakLevelsAndClips(std::array<bool, kMaxUsbChannels>& outClips)
{
    std::array<float, kMaxUsbChannels> peaks {};
    for (int ch = 0; ch < kMaxUsbChannels; ++ch)
    {
        peaks[static_cast<size_t>(ch)] = meterPeakLevels[static_cast<size_t>(ch)].exchange(0.0f, std::memory_order_relaxed);
        outClips[static_cast<size_t>(ch)] = clipLatches[static_cast<size_t>(ch)].load(std::memory_order_relaxed);
    }
    return peaks;
}

void MultitrackRecorderEngine::resetClipLatches()
{
    for (auto& c : clipLatches)
        c.store(false, std::memory_order_relaxed);
}

} // namespace stagerec
