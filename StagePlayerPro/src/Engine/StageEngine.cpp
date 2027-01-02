#include "StageEngine.h"
#include "System/RuntimeHardening.h"
#include <algorithm>
#include <cmath>

namespace stage
{

StageEngine::StageEngine()
{
    const auto defaultAudio = createDefaultAudioTrackDefinitions();
    for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
    {
        const int defCh = (i < defaultAudio.size()) ? defaultAudio[i].defaultFirstOutputCh : -1;
        const bool defStereo = (i < defaultAudio.size()) ? defaultAudio[i].isStereo : true;
        audioTrackFirstOutCh[i].store(defCh, std::memory_order_relaxed);
        audioTrackStereoMode[i].store(defStereo, std::memory_order_relaxed);
        audioTrackGainDbAtom[i].store(0.0f, std::memory_order_relaxed);
        audioTrackSongTrimDbAtom[i].store(0.0f, std::memory_order_relaxed);
        audioTrackGainLinearAtom[i].store(1.0f, std::memory_order_relaxed);
        audioTrackMuted[i].store(false, std::memory_order_relaxed);
        audioTrackSoloed[i].store(false, std::memory_order_relaxed);
        meterPeakL[i].store(0.0f, std::memory_order_relaxed);
        meterPeakR[i].store(0.0f, std::memory_order_relaxed);
        rtCurrentTrackGain[i] = 1.0f;
    }

    for (int ch = 0; ch < kMaxPhysicalOutputs; ++ch)
        physicalToActiveOutputMap[static_cast<size_t>(ch)].store(ch, std::memory_order_relaxed);
    rtPhysicalToActiveIn.fill(-1);

    midiDispatcher.startDispatcher();
}

StageEngine::~StageEngine()
{
    recTapEnabledAtom.store(false, std::memory_order_release);
    recTapProducer.close();
    activeSongAtom.store(nullptr, std::memory_order_release);
    midiDispatcher.stopDispatcher();
    retiredSongs.clear();
    ownedSong.reset();
}

bool StageEngine::setRecTapBridgeEnabled(bool enabled, const wchar_t* customMappingName)
{
    if (!enabled)
    {
        recTapEnabledAtom.store(false, std::memory_order_release);
        recTapProducer.close();
        return true;
    }

    if (!recTapProducer.isOpen() && !recTapProducer.open(customMappingName))
        return false;

    uint64_t mask = 0;
    int activeCount = 0;
    for (int ch = 0; ch < kMaxRecTapChannels; ++ch)
    {
        if (rtPhysicalToActiveIn[static_cast<size_t>(ch)] >= 0)
        {
            mask |= (uint64_t(1) << ch);
            ++activeCount;
        }
    }
    recTapProducer.setStreamFormat(sampleRateAtom.load(std::memory_order_relaxed),
                                 mask,
                                 activeCount,
                                 rtAudioDeviceNameBuf);
    recTapProducer.setStreamActive(deviceRunningAtom.load(std::memory_order_acquire));
    recTapEnabledAtom.store(true, std::memory_order_release);
    return true;
}

void StageEngine::updateRecTapMetadata(bool liveLockActive,
                                       const juce::String& folderName,
                                       const juce::String& songTitle)
{
    if (!recTapEnabledAtom.load(std::memory_order_acquire) || !recTapProducer.isOpen())
        return;

    recTapProducer.updateTransportMetadata(isPlaying(),
                                         liveLockActive,
                                         getCurrentPositionSeconds(),
                                         folderName.toRawUTF8(),
                                         songTitle.toRawUTF8(),
                                         juce::Time::currentTimeMillis());
}

void StageEngine::configureTrackDefinitions(const std::vector<AudioTrackDefinition>& audioDefs,
                                            const std::vector<MidiTrackDefinition>& midiDefs)
{
    const size_t countA = std::min(audioDefs.size(), kMaxAudioTrackSlots);
    for (size_t i = 0; i < countA; ++i)
        audioTrackStereoMode[i].store(audioDefs[i].isStereo, std::memory_order_relaxed);

    activeAudioCountAtom.store(countA, std::memory_order_release);
    activeMidiCountAtom.store(std::min(midiDefs.size(),  kMaxMidiTrackSlots),  std::memory_order_release);
    midiDispatcher.setMidiTrackDefinitions(midiDefs);
}

void StageEngine::resetAllStretchers() noexcept
{
    for (auto& st : rtStretchers)
        st.reset();
    rtWasStretching = false;
}

void StageEngine::reclaimRetiredSongs()
{
    const bool running = deviceRunningAtom.load(std::memory_order_acquire);
    const uint64_t enters = callbackEnterCount.load(std::memory_order_acquire);
    const uint64_t exits  = callbackExitCount.load(std::memory_order_acquire);

    retiredSongs.erase(
        std::remove_if(retiredSongs.begin(), retiredSongs.end(),
                       [running, enters, exits](const RetiredSongEntry& entry)
                       {
                           if (!running && enters == exits)
                               return true;
                           return exits >= entry.requiredExitCount;
                       }),
        retiredSongs.end());
}

void StageEngine::setSong(std::unique_ptr<SongData> newSong)
{
    const int prg = (newSong != nullptr) ? newSong->programNumber : 1;
    setSong(std::shared_ptr<const SongData>(std::move(newSong)), prg);
}

void StageEngine::setSong(std::shared_ptr<const SongData> newSong, int overrideProgramNumber)
{
    playingStateAtom.store(false, std::memory_order_release);

    const SongData* rawNew = newSong.get();
    if (overrideProgramNumber > 0)
        displayProgramNumberAtom.store(overrideProgramNumber, std::memory_order_relaxed);
    else if (rawNew != nullptr)
        displayProgramNumberAtom.store(rawNew->programNumber, std::memory_order_relaxed);

    activeSongAtom.store(rawNew, std::memory_order_release);

    const double sr = sampleRateAtom.load(std::memory_order_relaxed);
    const double startSec = getEffectiveStartSeconds();
    musicalPosSamplesAtom.store(startSec * ((sr > 0.0) ? sr : 48000.0), std::memory_order_release);
    pendingStopSeq.fetch_add(1, std::memory_order_acq_rel);

    if (!deviceRunningAtom.load(std::memory_order_acquire))
        midiDispatcher.triggerManualPanic();

    if (ownedSong != nullptr)
    {
        RetiredSongEntry retired;
        retired.song = std::move(ownedSong);
        retired.requiredExitCount = callbackEnterCount.load(std::memory_order_acquire) + 1;
        retiredSongs.push_back(std::move(retired));
    }

    ownedSong = std::move(newSong);
    reclaimRetiredSongs();
}

void StageEngine::setPlaybackSpeed(double speedRatio) noexcept
{
    playbackSpeedAtom.store(juce::jlimit(0.50, 1.50, speedRatio), std::memory_order_release);
}

void StageEngine::setStartCue(bool enabled, double positionSeconds) noexcept
{
    const double clamped = std::max(0.0, positionSeconds);
    startCueSecAtom.store(clamped, std::memory_order_release);
    startCueEnabledAtom.store(enabled, std::memory_order_release);

    if (!isPlaying())
        seekToSeconds(enabled ? clamped : 0.0);
}

void StageEngine::setEndCue(bool enabled, double positionSeconds) noexcept
{
    endCueSecAtom.store(std::max(0.0, positionSeconds), std::memory_order_release);
    endCueEnabledAtom.store(enabled, std::memory_order_release);
}

double StageEngine::getEffectiveStartSeconds() const noexcept
{
    const double total = getTotalDurationSeconds();
    if (!startCueEnabledAtom.load(std::memory_order_acquire))
        return 0.0;

    const double cue = startCueSecAtom.load(std::memory_order_acquire);
    return (total > 0.0) ? juce::jlimit(0.0, std::max(0.0, total - 0.02), cue) : std::max(0.0, cue);
}

double StageEngine::getEffectiveEndSeconds() const noexcept
{
    const double total = getTotalDurationSeconds();
    if (total <= 0.0)
        return 0.0;

    if (!endCueEnabledAtom.load(std::memory_order_acquire))
        return total;

    const double startSec = getEffectiveStartSeconds();
    const double endCue = endCueSecAtom.load(std::memory_order_acquire);
    if (endCue <= startSec + 0.005)
        return total;

    return std::min(total, endCue);
}

void StageEngine::startPlayback() noexcept
{
    const SongData* song = activeSongAtom.load(std::memory_order_acquire);
    if (song == nullptr || song->totalDurationSeconds <= 0.0)
        return;

    if (playingStateAtom.load(std::memory_order_acquire))
        return;

    stopTrackPilotTone();
    playingStateAtom.store(true, std::memory_order_release);
    pendingStartSeq.fetch_add(1, std::memory_order_acq_rel);
}

void StageEngine::startTrackPilotTone(int trackIndex, float levelDb) noexcept
{
    if (playingStateAtom.load(std::memory_order_acquire))
    {
        pilotToneTrackIndexAtom.store(-1, std::memory_order_release);
        return;
    }

    const float clampedDb = juce::jlimit(-36.0f, -6.0f, levelDb);
    const float linear = juce::Decibels::decibelsToGain(clampedDb, -60.0f);
    pilotToneLevelDbAtom.store(clampedDb, std::memory_order_release);
    pilotToneGainLinearAtom.store(linear, std::memory_order_release);

    if (trackIndex < 0 || static_cast<size_t>(trackIndex) >= kMaxAudioTrackSlots)
        pilotToneTrackIndexAtom.store(-1, std::memory_order_release);
    else
        pilotToneTrackIndexAtom.store(trackIndex, std::memory_order_release);
}

void StageEngine::stopTrackPilotTone() noexcept
{
    pilotToneTrackIndexAtom.store(-1, std::memory_order_release);
}

int StageEngine::getActivePilotToneTrackIndex() const noexcept
{
    return pilotToneTrackIndexAtom.load(std::memory_order_acquire);
}

float StageEngine::getPilotToneLevelDb() const noexcept
{
    return pilotToneLevelDbAtom.load(std::memory_order_acquire);
}

void StageEngine::stopPlayback() noexcept
{
    playingStateAtom.store(false, std::memory_order_release);

    const double sr = sampleRateAtom.load(std::memory_order_relaxed);
    const double startSec = getEffectiveStartSeconds();
    musicalPosSamplesAtom.store(startSec * ((sr > 0.0) ? sr : 48000.0), std::memory_order_release);
    pendingStopSeq.fetch_add(1, std::memory_order_acq_rel);

    if (!deviceRunningAtom.load(std::memory_order_acquire))
    {
        midiDispatcher.triggerManualPanic();
        for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
        {
            meterPeakL[i].store(0.0f, std::memory_order_relaxed);
            meterPeakR[i].store(0.0f, std::memory_order_relaxed);
        }
    }
}

void StageEngine::toggleStartStop() noexcept
{
    if (isPlaying())
        stopPlayback();
    else
        startPlayback();
}

void StageEngine::setLastTransportCommandSource(bool isStart, const juce::String& sourceLabel)
{
    const std::lock_guard<std::mutex> lock(transportSourceMutex);
    if (isStart)
        lastStartSourceLabel = sourceLabel;
    else
        lastStopSourceLabel = sourceLabel;
}

juce::String StageEngine::consumeLastTransportCommandSource(bool isStart)
{
    const std::lock_guard<std::mutex> lock(transportSourceMutex);
    juce::String& slot = isStart ? lastStartSourceLabel : lastStopSourceLabel;
    juce::String out = std::move(slot);
    slot.clear();
    return out;
}

void StageEngine::startPlayback(const juce::String& sourceLabel)
{
    setLastTransportCommandSource(true, sourceLabel);
    startPlayback();
}

void StageEngine::stopPlayback(const juce::String& sourceLabel)
{
    setLastTransportCommandSource(false, sourceLabel);
    stopPlayback();
}

void StageEngine::toggleStartStop(const juce::String& sourceLabel)
{
    if (isPlaying())
        stopPlayback(sourceLabel);
    else
        startPlayback(sourceLabel);
}

void StageEngine::seekToSeconds(double seconds) noexcept
{
    const double total = getTotalDurationSeconds();
    const double clamped = juce::jlimit(0.0, std::max(0.0, total), seconds);

    pendingSeekSecondsAtom.store(clamped, std::memory_order_release);
    pendingSeekSeq.fetch_add(1, std::memory_order_acq_rel);

    const double sr = sampleRateAtom.load(std::memory_order_relaxed);
    if (sr > 0.0)
        musicalPosSamplesAtom.store(clamped * sr, std::memory_order_release);
}

double StageEngine::getCurrentPositionSeconds() const noexcept
{
    const double sr = sampleRateAtom.load(std::memory_order_relaxed);
    if (sr <= 0.0)
        return 0.0;

    return musicalPosSamplesAtom.load(std::memory_order_acquire) / sr;
}

double StageEngine::getTotalDurationSeconds() const noexcept
{
    const SongData* song = activeSongAtom.load(std::memory_order_acquire);
    return (song != nullptr) ? song->totalDurationSeconds : 0.0;
}

void StageEngine::setAudioTrackOutputChannel(size_t trackIndex, int firstChannelIndex) noexcept
{
    if (trackIndex < kMaxAudioTrackSlots)
        audioTrackFirstOutCh[trackIndex].store(juce::jlimit(-1, kMaxPhysicalOutputs - 1, firstChannelIndex),
                                               std::memory_order_relaxed);
}

int StageEngine::getAudioTrackOutputChannel(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return -1;
    return audioTrackFirstOutCh[trackIndex].load(std::memory_order_relaxed);
}

void StageEngine::updateAudioTrackEffectiveGainLinear(size_t trackIndex) noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return;

    const float globalDb = audioTrackGainDbAtom[trackIndex].load(std::memory_order_relaxed);
    const float trimDb   = audioTrackSongTrimDbAtom[trackIndex].load(std::memory_order_relaxed);

    float linear = 0.0f;
    if (globalDb > (kMinGainDb + 0.25f))
    {
        const float combinedDb = juce::jlimit(kMinGainDb, kMaxGainDb + kMaxSongTrimDb, globalDb + trimDb);
        linear = (combinedDb <= (kMinGainDb + 0.25f))
            ? 0.0f
            : juce::Decibels::decibelsToGain(combinedDb, kMinGainDb);
    }

    audioTrackGainLinearAtom[trackIndex].store(linear, std::memory_order_relaxed);
}

void StageEngine::setAudioTrackGainDb(size_t trackIndex, float gainDb) noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return;

    const float clampedDb = juce::jlimit(kMinGainDb, kMaxGainDb, gainDb);
    audioTrackGainDbAtom[trackIndex].store(clampedDb, std::memory_order_relaxed);
    updateAudioTrackEffectiveGainLinear(trackIndex);
}

float StageEngine::getAudioTrackGainDb(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return 0.0f;
    return audioTrackGainDbAtom[trackIndex].load(std::memory_order_relaxed);
}

void StageEngine::setAudioTrackSongTrimDb(size_t trackIndex, float trimDb) noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return;

    const float clampedDb = juce::jlimit(kMinSongTrimDb, kMaxSongTrimDb, trimDb);
    audioTrackSongTrimDbAtom[trackIndex].store(clampedDb, std::memory_order_relaxed);
    updateAudioTrackEffectiveGainLinear(trackIndex);
}

float StageEngine::getAudioTrackSongTrimDb(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return 0.0f;
    return audioTrackSongTrimDbAtom[trackIndex].load(std::memory_order_relaxed);
}

void StageEngine::resetAllAudioTrackSongTrims() noexcept
{
    for (size_t i = 0; i < kMaxAudioTrackSlots; ++i)
    {
        audioTrackSongTrimDbAtom[i].store(0.0f, std::memory_order_relaxed);
        updateAudioTrackEffectiveGainLinear(i);
    }
}

float StageEngine::getAudioTrackEffectiveGainDb(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return 0.0f;

    const float globalDb = audioTrackGainDbAtom[trackIndex].load(std::memory_order_relaxed);
    const float trimDb   = audioTrackSongTrimDbAtom[trackIndex].load(std::memory_order_relaxed);
    if (globalDb <= (kMinGainDb + 0.25f))
        return kMinGainDb;

    return juce::jlimit(kMinGainDb, kMaxGainDb + kMaxSongTrimDb, globalDb + trimDb);
}

void StageEngine::setAudioTrackMuted(size_t trackIndex, bool shouldMute) noexcept
{
    if (trackIndex < kMaxAudioTrackSlots)
        audioTrackMuted[trackIndex].store(shouldMute, std::memory_order_relaxed);
}

bool StageEngine::isAudioTrackMuted(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return false;
    return audioTrackMuted[trackIndex].load(std::memory_order_relaxed);
}

void StageEngine::setAudioTrackSoloed(size_t trackIndex, bool shouldSolo) noexcept
{
    if (trackIndex < kMaxAudioTrackSlots)
        audioTrackSoloed[trackIndex].store(shouldSolo, std::memory_order_relaxed);
}

bool StageEngine::isAudioTrackSoloed(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return false;
    return audioTrackSoloed[trackIndex].load(std::memory_order_relaxed);
}

StageEngine::StereoMeterLevels StageEngine::consumeAudioTrackPeakLevels(size_t trackIndex) noexcept
{
    if (trackIndex >= kMaxAudioTrackSlots)
        return {};

    StereoMeterLevels levels;
    levels.left  = meterPeakL[trackIndex].exchange(0.0f, std::memory_order_relaxed);
    levels.right = meterPeakR[trackIndex].exchange(0.0f, std::memory_order_relaxed);
    return levels;
}

void StageEngine::updateAtomicMax(std::atomic<float>& atom, float candidate) noexcept
{
    float prev = atom.load(std::memory_order_relaxed);
    while (candidate > prev && !atom.compare_exchange_weak(prev, candidate, std::memory_order_relaxed))
    {
    }
}

void StageEngine::setOutputSoftLimiterEnabled(bool enabled) noexcept
{
    outputSoftLimiterEnabledAtom.store(enabled, std::memory_order_release);
}

StageEngine::AudioDiagnosticsSnapshot StageEngine::consumeAudioDiagnostics() noexcept
{
    AudioDiagnosticsSnapshot snap;
    snap.cpuLoadPercent      = cpuLoadPercentAtom.load(std::memory_order_relaxed);
    snap.peakCpuLoadPercent  = peakCpuLoadPercentAtom.exchange(snap.cpuLoadPercent, std::memory_order_relaxed);
    snap.xrunCount           = xrunCountAtom.load(std::memory_order_relaxed);
    snap.clipSampleCount     = clipSampleCountAtom.load(std::memory_order_relaxed);
    snap.lastGainReductionDb = maxGainReductionDbAtom.exchange(0.0f, std::memory_order_relaxed);
    snap.masterPeakLinear    = masterPeakLinearAtom.exchange(0.0f, std::memory_order_relaxed);
    snap.limiterActiveNow    = limiterActivePulseAtom.exchange(false, std::memory_order_relaxed);
    snap.clipLatched         = clipLatchedAtom.load(std::memory_order_acquire);
    snap.softLimiterEnabled  = outputSoftLimiterEnabledAtom.load(std::memory_order_acquire);
    snap.msSinceLastCallback = getMillisecondsSinceLastAudioCallback();
    return snap;
}

void StageEngine::resetAudioDiagnosticsCounters() noexcept
{
    peakCpuLoadPercentAtom.store(cpuLoadPercentAtom.load(std::memory_order_relaxed), std::memory_order_relaxed);
    xrunCountAtom.store(0, std::memory_order_relaxed);
    clipSampleCountAtom.store(0, std::memory_order_relaxed);
    maxGainReductionDbAtom.store(0.0f, std::memory_order_relaxed);
    masterPeakLinearAtom.store(0.0f, std::memory_order_relaxed);
    limiterActivePulseAtom.store(false, std::memory_order_relaxed);
    clipLatchedAtom.store(false, std::memory_order_release);
}

double StageEngine::getMillisecondsSinceLastAudioCallback() const noexcept
{
    if (!deviceRunningAtom.load(std::memory_order_acquire))
        return 0.0;

    const int64_t lastTicks = lastCallbackTicksAtom.load(std::memory_order_acquire);
    if (lastTicks <= 0)
        return 0.0;

    const int64_t nowTicks = juce::Time::getHighResolutionTicks();
    return std::max(0.0, juce::Time::highResolutionTicksToSeconds(nowTicks - lastTicks) * 1000.0);
}

void StageEngine::applyOutputProtectionAndDiagnostics(float* const* outputChannelData,
                                                      int numOutputChannels,
                                                      int numSamples) noexcept
{
    if (outputChannelData == nullptr || numOutputChannels <= 0 || numSamples <= 0)
        return;

    const bool limiterOn = outputSoftLimiterEnabledAtom.load(std::memory_order_acquire);
    constexpr float kHeadroom = kSoftLimitCeiling - kSoftLimitThreshold;

    float blockPeak = 0.0f;
    float blockMinRatio = 1.0f;
    uint64_t blockClipSamples = 0;
    bool blockLimiterHit = false;

    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        float* channelPtr = outputChannelData[ch];
        if (channelPtr == nullptr)
            continue;

        for (int i = 0; i < numSamples; ++i)
        {
            float x = channelPtr[i];
            if (!std::isfinite(x))
            {
                x = 0.0f;
                channelPtr[i] = 0.0f;
                continue;
            }

            const float absX = std::abs(x);
            if (absX > blockPeak)
                blockPeak = absX;

            if (absX >= 1.0f)
                ++blockClipSamples;

            if (limiterOn && absX > kSoftLimitThreshold)
            {
                const float excess = absX - kSoftLimitThreshold;
                const float limitedAbs = kSoftLimitThreshold + kHeadroom * std::tanh(excess / kHeadroom);
                channelPtr[i] = std::copysign(limitedAbs, x);
                if (absX > 1.0e-6f)
                    blockMinRatio = std::min(blockMinRatio, limitedAbs / absX);
                blockLimiterHit = true;
            }
        }
    }

    updateAtomicMax(masterPeakLinearAtom, blockPeak);

    if (blockClipSamples > 0)
    {
        clipSampleCountAtom.fetch_add(blockClipSamples, std::memory_order_relaxed);
        clipLatchedAtom.store(true, std::memory_order_release);
    }

    if (blockLimiterHit)
    {
        limiterActivePulseAtom.store(true, std::memory_order_relaxed);
        const float grDb = -juce::Decibels::gainToDecibels(std::max(1.0e-4f, blockMinRatio));
        updateAtomicMax(maxGainReductionDbAtom, grDb);
    }
}

void StageEngine::finishCallbackTiming(int64_t cbStartTicks, int numSamples, double currentSampleRate) noexcept
{
    if (currentSampleRate > 0.0 && numSamples > 0)
    {
        const int64_t cbEndTicks = juce::Time::getHighResolutionTicks();
        const double elapsedSec = std::max(0.0, juce::Time::highResolutionTicksToSeconds(cbEndTicks - cbStartTicks));
        const double expectedPeriodSec = static_cast<double>(numSamples) / currentSampleRate;
        const float instantCpu = static_cast<float>((elapsedSec / expectedPeriodSec) * 100.0);

        rtSmoothedCpuPct = (rtWarmupCallbacks <= 1)
            ? instantCpu
            : (rtSmoothedCpuPct * 0.88f + instantCpu * 0.12f);

        cpuLoadPercentAtom.store(rtSmoothedCpuPct, std::memory_order_relaxed);
        updateAtomicMax(peakCpuLoadPercentAtom, instantCpu);

        if (!rtHeadlessTestMode && elapsedSec > expectedPeriodSec)
            xrunCountAtom.fetch_add(1, std::memory_order_relaxed);
    }

    callbackExitCount.fetch_add(1, std::memory_order_acq_rel);
}

float StageEngine::interpolateHermite4pt(const float* data, int numSamples, double pos) noexcept
{
    const int i1 = static_cast<int>(pos);
    if (i1 < 0 || i1 >= numSamples)
        return 0.0f;

    const float frac = static_cast<float>(pos - static_cast<double>(i1));
    const float y0 = data[(i1 > 0) ? (i1 - 1) : 0];
    const float y1 = data[i1];
    const float y2 = (i1 + 1 < numSamples) ? data[i1 + 1] : 0.0f;
    const float y3 = (i1 + 2 < numSamples) ? data[i1 + 2] : 0.0f;

    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

void StageEngine::advanceMidiCursorsToTime(const SongData& song, double timeSeconds) noexcept
{
    const size_t midiCount = std::min(song.numMidiTracks, kMaxMidiTrackSlots);
    for (size_t m = 0; m < midiCount; ++m)
    {
        const auto& events = song.midiTracks[m].events;
        auto it = std::lower_bound(events.begin(), events.end(), timeSeconds,
                                   [](const TimedMidiEvent& ev, double t)
                                   {
                                       return ev.timeSeconds < t;
                                   });
        rtMidiCursors[m] = static_cast<size_t>(std::distance(events.begin(), it));
    }
}

void StageEngine::renderPilotToneIfActive(float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          double sampleRate) noexcept
{
    const int reqTrack = pilotToneTrackIndexAtom.load(std::memory_order_acquire);
    const int targetTrack = (reqTrack >= 0 && static_cast<size_t>(reqTrack) < kMaxAudioTrackSlots) ? reqTrack : -1;

    if (rtPilotLastTrack < 0 && targetTrack < 0 && rtPilotCurrentGain <= 0.0f)
        return;

    const float targetGain = (targetTrack >= 0) ? pilotToneGainLinearAtom.load(std::memory_order_relaxed) : 0.0f;
    const double phaseInc = juce::MathConstants<double>::twoPi * 1000.0 / sampleRate;
    const float rampSamples = std::max(1.0f, static_cast<float>(0.008 * sampleRate));
    const float maxStepGain = std::max(0.05f, std::max(targetGain, rtPilotCurrentGain)) / rampSamples;

    for (int i = 0; i < numSamples; ++i)
    {
        if (targetTrack != rtPilotLastTrack)
        {
            if (rtPilotLastTrack >= 0 && rtPilotCurrentGain > 1.0e-5f)
            {
                rtPilotCurrentGain = std::max(0.0f, rtPilotCurrentGain - maxStepGain);
            }
            else
            {
                if (rtPilotLastTrack >= 0 && static_cast<size_t>(rtPilotLastTrack) < kMaxAudioTrackSlots)
                {
                    meterPeakL[static_cast<size_t>(rtPilotLastTrack)].store(0.0f, std::memory_order_relaxed);
                    meterPeakR[static_cast<size_t>(rtPilotLastTrack)].store(0.0f, std::memory_order_relaxed);
                }
                rtPilotLastTrack = targetTrack;
                rtPilotCurrentGain = 0.0f;
                rtPilotPhaseRad = 0.0;
                if (rtPilotLastTrack < 0)
                    break;
            }
        }
        else
        {
            if (rtPilotCurrentGain < targetGain)
                rtPilotCurrentGain = std::min(targetGain, rtPilotCurrentGain + maxStepGain);
            else if (rtPilotCurrentGain > targetGain)
                rtPilotCurrentGain = std::max(targetGain, rtPilotCurrentGain - maxStepGain);
        }

        if (rtPilotLastTrack < 0 || rtPilotCurrentGain <= 0.0f)
            continue;

        const float sample = static_cast<float>(std::sin(rtPilotPhaseRad)) * rtPilotCurrentGain;
        rtPilotPhaseRad += phaseInc;
        if (rtPilotPhaseRad >= juce::MathConstants<double>::twoPi)
            rtPilotPhaseRad -= juce::MathConstants<double>::twoPi;

        const size_t trackIdx = static_cast<size_t>(rtPilotLastTrack);
        const int firstPhys = audioTrackFirstOutCh[trackIdx].load(std::memory_order_relaxed);
        const bool isStereo = audioTrackStereoMode[trackIdx].load(std::memory_order_relaxed);

        if (firstPhys >= 0 && firstPhys < kMaxPhysicalOutputs)
        {
            const int activeL = physicalToActiveOutputMap[static_cast<size_t>(firstPhys)].load(std::memory_order_relaxed);
            if (activeL >= 0 && activeL < numOutputChannels && outputChannelData[activeL] != nullptr)
                outputChannelData[activeL][i] += sample;

            if (isStereo && (firstPhys + 1) < kMaxPhysicalOutputs)
            {
                const int activeR = physicalToActiveOutputMap[static_cast<size_t>(firstPhys + 1)].load(std::memory_order_relaxed);
                if (activeR >= 0 && activeR < numOutputChannels && outputChannelData[activeR] != nullptr)
                    outputChannelData[activeR][i] += sample;
            }
        }
    }

    if (rtPilotLastTrack >= 0 && static_cast<size_t>(rtPilotLastTrack) < kMaxAudioTrackSlots)
    {
        const size_t trackIdx = static_cast<size_t>(rtPilotLastTrack);
        const bool isStereo = audioTrackStereoMode[trackIdx].load(std::memory_order_relaxed);
        meterPeakL[trackIdx].store(rtPilotCurrentGain, std::memory_order_relaxed);
        meterPeakR[trackIdx].store(isStereo ? rtPilotCurrentGain : 0.0f, std::memory_order_relaxed);
    }
}

void StageEngine::setGlobalOutputSuppressed(bool suppressed) noexcept
{
    globalOutputSuppressedAtom.store(suppressed, std::memory_order_release);
}

void StageEngine::configureLifeSignOutput(bool enabled,
                                          int physicalChannelZeroBased,
                                          float levelDb,
                                          float freqHz) noexcept
{
    const float clampedDb = juce::jlimit(-36.0f, -3.0f, levelDb);
    const float clampedHz = juce::jlimit(200.0f, 4000.0f, freqHz);
    const int clampedCh = (physicalChannelZeroBased >= 0 && physicalChannelZeroBased < kMaxPhysicalOutputs)
        ? physicalChannelZeroBased
        : -1;

    lifeSignLevelDbAtom.store(clampedDb, std::memory_order_relaxed);
    lifeSignGainLinearAtom.store(juce::Decibels::decibelsToGain(clampedDb, -60.0f), std::memory_order_relaxed);
    lifeSignFreqHzAtom.store(clampedHz, std::memory_order_relaxed);
    lifeSignChannelAtom.store(clampedCh, std::memory_order_release);
    lifeSignEnabledAtom.store(enabled && (clampedCh >= 0), std::memory_order_release);
}

void StageEngine::applyGlobalOutputSuppression(float* const* outputChannelData,
                                               int numOutputChannels,
                                               int numSamples,
                                               double sampleRate) noexcept
{
    if (outputChannelData == nullptr || numOutputChannels <= 0 || numSamples <= 0)
        return;

    const bool suppressed = globalOutputSuppressedAtom.load(std::memory_order_acquire);
    const float targetGain = suppressed ? 0.0f : 1.0f;

    if (rtGlobalOutputGain >= 0.9999f && targetGain >= 0.9999f)
    {
        rtGlobalOutputGain = 1.0f;
        return;
    }

    if (rtGlobalOutputGain <= 1.0e-6f && targetGain <= 1.0e-6f)
    {
        rtGlobalOutputGain = 0.0f;
        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
        }
        return;
    }

    const float rampSamples = std::max(16.0f, static_cast<float>(sampleRate * 0.005));
    const float step = 1.0f / rampSamples;
    float g = rtGlobalOutputGain;

    for (int i = 0; i < numSamples; ++i)
    {
        if (g < targetGain)
            g = std::min(targetGain, g + step);
        else if (g > targetGain)
            g = std::max(targetGain, g - step);

        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            if (outputChannelData[ch] != nullptr)
                outputChannelData[ch][i] *= g;
        }
    }
    rtGlobalOutputGain = g;
}

void StageEngine::renderLifeSignIfActive(float* const* outputChannelData,
                                         int numOutputChannels,
                                         int numSamples,
                                         double sampleRate) noexcept
{
    if (outputChannelData == nullptr || numOutputChannels <= 0 || numSamples <= 0 || sampleRate <= 0.0)
    {
        lifeSignEmittingAtom.store(false, std::memory_order_release);
        return;
    }

    const bool enabled = lifeSignEnabledAtom.load(std::memory_order_acquire);
    const bool suppressed = globalOutputSuppressedAtom.load(std::memory_order_acquire);
    const int reqCh = (enabled && !suppressed) ? lifeSignChannelAtom.load(std::memory_order_acquire) : -1;
    const int targetCh = (reqCh >= 0 && reqCh < kMaxPhysicalOutputs) ? reqCh : -1;

    if (rtLifeSignLastChannel < 0 && targetCh < 0 && rtLifeSignCurrentGain <= 0.0f)
    {
        lifeSignEmittingAtom.store(false, std::memory_order_release);
        return;
    }

    const float targetGain = (targetCh >= 0) ? lifeSignGainLinearAtom.load(std::memory_order_relaxed) : 0.0f;
    const double freqHz = static_cast<double>(lifeSignFreqHzAtom.load(std::memory_order_relaxed));
    const double phaseInc = juce::MathConstants<double>::twoPi * freqHz / sampleRate;
    const float rampSamples = std::max(1.0f, static_cast<float>(0.008 * sampleRate));
    const float maxStepGain = std::max(0.05f, std::max(targetGain, rtLifeSignCurrentGain)) / rampSamples;

    for (int i = 0; i < numSamples; ++i)
    {
        if (targetCh != rtLifeSignLastChannel)
        {
            if (rtLifeSignLastChannel >= 0 && rtLifeSignCurrentGain > 1.0e-5f)
            {
                rtLifeSignCurrentGain = std::max(0.0f, rtLifeSignCurrentGain - maxStepGain);
            }
            else
            {
                rtLifeSignLastChannel = targetCh;
                rtLifeSignCurrentGain = 0.0f;
                rtLifeSignPhaseRad = 0.0;
                if (rtLifeSignLastChannel < 0)
                    break;
            }
        }
        else
        {
            if (rtLifeSignCurrentGain < targetGain)
                rtLifeSignCurrentGain = std::min(targetGain, rtLifeSignCurrentGain + maxStepGain);
            else if (rtLifeSignCurrentGain > targetGain)
                rtLifeSignCurrentGain = std::max(targetGain, rtLifeSignCurrentGain - maxStepGain);
        }

        if (rtLifeSignLastChannel < 0 || rtLifeSignCurrentGain <= 0.0f)
            continue;

        const float sample = static_cast<float>(std::sin(rtLifeSignPhaseRad)) * rtLifeSignCurrentGain;
        rtLifeSignPhaseRad += phaseInc;
        if (rtLifeSignPhaseRad >= juce::MathConstants<double>::twoPi)
            rtLifeSignPhaseRad -= juce::MathConstants<double>::twoPi;

        const int activeOut = physicalToActiveOutputMap[static_cast<size_t>(rtLifeSignLastChannel)].load(std::memory_order_relaxed);
        if (activeOut >= 0 && activeOut < numOutputChannels && outputChannelData[activeOut] != nullptr)
            outputChannelData[activeOut][i] = sample;
    }

    const bool activeNow = (rtLifeSignLastChannel >= 0 && rtLifeSignCurrentGain > 1.0e-4f);
    lifeSignEmittingAtom.store(activeNow, std::memory_order_release);
}

void StageEngine::prepareForHeadlessTest(double sampleRate, int bufferSize, int numPhysicalOutputs)
{
    sampleRateAtom.store(sampleRate, std::memory_order_release);
    bufferSizeAtom.store(bufferSize, std::memory_order_release);
    numPhysicalOutputsAtom.store(juce::jlimit(1, kMaxPhysicalOutputs, numPhysicalOutputs), std::memory_order_release);

    for (int ch = 0; ch < kMaxPhysicalOutputs; ++ch)
        physicalToActiveOutputMap[static_cast<size_t>(ch)].store((ch < numPhysicalOutputs) ? ch : -1,
                                                                 std::memory_order_relaxed);

    uint64_t inMask = 0;
    const int headlessIn = std::min(kMaxRecTapChannels, std::max(1, numPhysicalOutputs));
    for (int ch = 0; ch < kMaxRecTapChannels; ++ch)
    {
        if (ch < headlessIn)
        {
            rtPhysicalToActiveIn[static_cast<size_t>(ch)] = ch;
            inMask |= (uint64_t(1) << ch);
        }
        else
        {
            rtPhysicalToActiveIn[static_cast<size_t>(ch)] = -1;
        }
    }
    numPhysicalInputsAtom.store(headlessIn, std::memory_order_release);
    std::snprintf(rtAudioDeviceNameBuf, sizeof(rtAudioDeviceNameBuf), "HeadlessTest");
    if (recTapProducer.isOpen())
    {
        recTapProducer.setStreamFormat(sampleRate, inMask, headlessIn, rtAudioDeviceNameBuf);
        recTapProducer.setStreamActive(true);
    }

    resetAllStretchers();
    rtHeadlessTestMode = true;
    rtMmcssAttempted = true;
    rtPrevCallbackStartTicks = 0;
    rtWarmupCallbacks = 0;
    lastCallbackTicksAtom.store(juce::Time::getHighResolutionTicks(), std::memory_order_release);
    deviceRunningAtom.store(true, std::memory_order_release);
}

void StageEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    if (device == nullptr)
        return;

    const double sr = device->getCurrentSampleRate();
    const int bufSize = device->getCurrentBufferSizeSamples();
    const int totalPhysOutputs = juce::jlimit(0, kMaxPhysicalOutputs, device->getOutputChannelNames().size());
    const auto activeBits = device->getActiveOutputChannels();

    sampleRateAtom.store((sr > 0.0) ? sr : 48000.0, std::memory_order_release);
    bufferSizeAtom.store((bufSize > 0) ? bufSize : 256, std::memory_order_release);
    numPhysicalOutputsAtom.store(std::max(totalPhysOutputs, activeBits.countNumberOfSetBits()), std::memory_order_release);

    int activeIndex = 0;
    for (int phys = 0; phys < kMaxPhysicalOutputs; ++phys)
    {
        if (activeBits[phys])
            physicalToActiveOutputMap[static_cast<size_t>(phys)].store(activeIndex++, std::memory_order_relaxed);
        else
            physicalToActiveOutputMap[static_cast<size_t>(phys)].store(-1, std::memory_order_relaxed);
    }

    const auto activeInBits = device->getActiveInputChannels();
    int activeInIndex = 0;
    uint64_t inputMask = 0;
    for (int phys = 0; phys < kMaxRecTapChannels; ++phys)
    {
        if (activeInBits[phys])
        {
            rtPhysicalToActiveIn[static_cast<size_t>(phys)] = activeInIndex++;
            inputMask |= (uint64_t(1) << phys);
        }
        else
        {
            rtPhysicalToActiveIn[static_cast<size_t>(phys)] = -1;
        }
    }
    numPhysicalInputsAtom.store(activeInIndex, std::memory_order_release);
    {
        const auto devUtf8 = device->getName().toUTF8();
        std::snprintf(rtAudioDeviceNameBuf, sizeof(rtAudioDeviceNameBuf), "%s", devUtf8.getAddress() != nullptr ? devUtf8.getAddress() : "");
    }
    if (recTapProducer.isOpen())
    {
        recTapProducer.setStreamFormat((sr > 0.0) ? sr : 48000.0, inputMask, activeInIndex, rtAudioDeviceNameBuf);
        recTapProducer.setStreamActive(true);
    }

    resetAllStretchers();
    rtHeadlessTestMode = false;
    rtMmcssAttempted = false;
    rtPrevCallbackStartTicks = 0;
    rtWarmupCallbacks = 0;
    lastCallbackTicksAtom.store(juce::Time::getHighResolutionTicks(), std::memory_order_release);
    deviceRunningAtom.store(true, std::memory_order_release);
}

void StageEngine::audioDeviceStopped()
{
    const bool wasPlaying = playingStateAtom.load(std::memory_order_acquire);
    recTapProducer.setStreamActive(false);
    deviceRunningAtom.store(false, std::memory_order_release);
    if (wasPlaying)
        audioDeviceDropStopCounterAtom.fetch_add(1, std::memory_order_release);
    rtIsPlaying = false;
    const double startSec = getEffectiveStartSeconds();
    const double sr = sampleRateAtom.load(std::memory_order_relaxed);
    rtMusicalSamplePos = startSec * ((sr > 0.0) ? sr : 48000.0);
    rtMidiCursors.fill(0);
    resetAllStretchers();
    rtPilotCurrentGain = 0.0f;
    rtPilotLastTrack = -1;
    rtPilotPhaseRad = 0.0;
    rtLifeSignCurrentGain = 0.0f;
    rtLifeSignLastChannel = -1;
    rtLifeSignPhaseRad = 0.0;
    rtGlobalOutputGain = globalOutputSuppressedAtom.load(std::memory_order_acquire) ? 0.0f : 1.0f;
    lifeSignEmittingAtom.store(false, std::memory_order_release);
    rtPrevCallbackStartTicks = 0;
    rtWarmupCallbacks = 0;
    rtMmcssAttempted = false;
    lastCallbackTicksAtom.store(0, std::memory_order_release);

    playingStateAtom.store(false, std::memory_order_release);
    musicalPosSamplesAtom.store(rtMusicalSamplePos, std::memory_order_release);
    midiDispatcher.triggerManualPanic();
}

void StageEngine::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                   int numInputChannels,
                                                   float* const* outputChannelData,
                                                   int numOutputChannels,
                                                   int numSamples,
                                                   const juce::AudioIODeviceCallbackContext& context)
{
    juce::ignoreUnused(inputChannelData, numInputChannels, context);

    callbackEnterCount.fetch_add(1, std::memory_order_acq_rel);

    const int64_t cbStartTicks = juce::Time::getHighResolutionTicks();
    lastCallbackTicksAtom.store(cbStartTicks, std::memory_order_release);

    if (!rtMmcssAttempted && !rtHeadlessTestMode)
    {
        rtMmcssAttempted = true;
        RuntimeHardening::registerCurrentThreadAsProAudio();
    }

    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
    }

    if (recTapEnabledAtom.load(std::memory_order_acquire)
        && inputChannelData != nullptr && numInputChannels > 0 && numSamples > 0)
    {
        recTapProducer.pushAudioBlock(inputChannelData,
                                      numInputChannels,
                                      rtPhysicalToActiveIn.data(),
                                      numSamples);
    }

    const SongData* song = activeSongAtom.load(std::memory_order_acquire);
    const double currentSampleRate = sampleRateAtom.load(std::memory_order_relaxed);

    if (!rtHeadlessTestMode && rtWarmupCallbacks >= 4 && rtPrevCallbackStartTicks > 0
        && currentSampleRate > 0.0 && numSamples > 0)
    {
        const double expectedPeriodSec = static_cast<double>(numSamples) / currentSampleRate;
        const double wallDeltaSec = juce::Time::highResolutionTicksToSeconds(cbStartTicks - rtPrevCallbackStartTicks);
        if (wallDeltaSec > std::max(0.012, expectedPeriodSec * 2.25))
            xrunCountAtom.fetch_add(1, std::memory_order_relaxed);
    }
    rtPrevCallbackStartTicks = cbStartTicks;
    if (rtWarmupCallbacks < 10)
        ++rtWarmupCallbacks;
    const double effectiveStartSec = getEffectiveStartSeconds();
    const double effectiveEndSec   = getEffectiveEndSeconds();

    const uint32_t stopSeq = pendingStopSeq.load(std::memory_order_acquire);
    if (stopSeq != handledStopSeq)
    {
        handledStopSeq = stopSeq;
        rtMusicalSamplePos = std::floor(effectiveStartSec * currentSampleRate + 0.5);
        musicalPosSamplesAtom.store(rtMusicalSamplePos, std::memory_order_release);
        if (song != nullptr)
            advanceMidiCursorsToTime(*song, effectiveStartSec);
        else
            rtMidiCursors.fill(0);

        resetAllStretchers();
        ++rtPlayGeneration;
        midiDispatcher.requestStopAndAllNotesOffFromAudioThread(rtPlayGeneration);

        if (!playingStateAtom.load(std::memory_order_acquire))
            rtIsPlaying = false;
    }

    const uint32_t seekSeq = pendingSeekSeq.load(std::memory_order_acquire);
    if (seekSeq != handledSeekSeq)
    {
        handledSeekSeq = seekSeq;
        const double targetSec = pendingSeekSecondsAtom.load(std::memory_order_acquire);
        rtMusicalSamplePos = std::floor(targetSec * currentSampleRate + 0.5);
        musicalPosSamplesAtom.store(rtMusicalSamplePos, std::memory_order_release);
        resetAllStretchers();

        if (song != nullptr)
            advanceMidiCursorsToTime(*song, targetSec);

        if (rtIsPlaying)
        {
            ++rtPlayGeneration;
            midiDispatcher.requestStopAndAllNotesOffFromAudioThread(rtPlayGeneration);
        }
    }

    const uint32_t startSeq = pendingStartSeq.load(std::memory_order_acquire);
    if (startSeq != handledStartSeq)
    {
        handledStartSeq = startSeq;
        if (playingStateAtom.load(std::memory_order_acquire) && !rtIsPlaying && song != nullptr)
        {
            const double curSec = rtMusicalSamplePos / currentSampleRate;
            if (curSec < effectiveStartSec - 1.0e-4 || curSec >= effectiveEndSec - 1.0e-4)
                rtMusicalSamplePos = std::floor(effectiveStartSec * currentSampleRate + 0.5);

            rtIsPlaying = true;
            rtPilotCurrentGain = 0.0f;
            rtPilotLastTrack = -1;
            rtPilotPhaseRad = 0.0;
            resetAllStretchers();
            ++rtPlayGeneration;
            midiDispatcher.resetCountersForNewStart(rtPlayGeneration);
            advanceMidiCursorsToTime(*song, rtMusicalSamplePos / currentSampleRate);

            const size_t numAudio = std::min(song->numAudioTracks, kMaxAudioTrackSlots);
            bool anySoloInit = false;
            for (size_t t = 0; t < numAudio; ++t)
                anySoloInit = anySoloInit || audioTrackSoloed[t].load(std::memory_order_relaxed);

            for (size_t t = 0; t < numAudio; ++t)
            {
                const bool audible = anySoloInit ? audioTrackSoloed[t].load(std::memory_order_relaxed)
                                                 : !audioTrackMuted[t].load(std::memory_order_relaxed);
                const float faderLin = audioTrackGainLinearAtom[t].load(std::memory_order_relaxed);
                rtCurrentTrackGain[t] = audible ? faderLin : 0.0f;
            }
        }
    }

    if (!playingStateAtom.load(std::memory_order_acquire))
        rtIsPlaying = false;

    if (!rtIsPlaying || song == nullptr || currentSampleRate <= 0.0 || numSamples <= 0)
    {
        if (!rtIsPlaying && currentSampleRate > 0.0 && numSamples > 0)
        {
            renderPilotToneIfActive(outputChannelData, numOutputChannels, numSamples, currentSampleRate);
            applyGlobalOutputSuppression(outputChannelData, numOutputChannels, numSamples, currentSampleRate);
            renderLifeSignIfActive(outputChannelData, numOutputChannels, numSamples, currentSampleRate);
            applyOutputProtectionAndDiagnostics(outputChannelData, numOutputChannels, numSamples);
        }

        finishCallbackTiming(cbStartTicks, numSamples, currentSampleRate);
        return;
    }

    const double speed = juce::jlimit(0.50, 1.50, playbackSpeedAtom.load(std::memory_order_relaxed));
    const bool unitSpeed = (std::abs(speed - 1.0) < 0.0005);
    if (unitSpeed && rtWasStretching)
        resetAllStretchers();
    rtWasStretching = !unitSpeed;

    const double effectiveSpeed = unitSpeed ? 1.0 : speed;
    const double endMusicalSamples = std::ceil(effectiveEndSec * currentSampleRate);

    if (endMusicalSamples <= 0.0 || rtMusicalSamplePos >= endMusicalSamples - 1.0e-6)
    {
        rtIsPlaying = false;
        rtMusicalSamplePos = std::floor(effectiveStartSec * currentSampleRate + 0.5);
        advanceMidiCursorsToTime(*song, effectiveStartSec);
        resetAllStretchers();
        playingStateAtom.store(false, std::memory_order_release);
        musicalPosSamplesAtom.store(rtMusicalSamplePos, std::memory_order_release);
        ++rtPlayGeneration;
        midiDispatcher.requestStopAndAllNotesOffFromAudioThread(rtPlayGeneration);
        autoStopCountAtom.fetch_add(1, std::memory_order_relaxed);

        if (currentSampleRate > 0.0 && numSamples > 0)
        {
            renderLifeSignIfActive(outputChannelData, numOutputChannels, numSamples, currentSampleRate);
            applyOutputProtectionAndDiagnostics(outputChannelData, numOutputChannels, numSamples);
        }
        finishCallbackTiming(cbStartTicks, numSamples, currentSampleRate);
        return;
    }

    const double remainingMusicalSamples = endMusicalSamples - rtMusicalSamplePos;
    const int maxWallSamplesUntilEnd = std::max(1, static_cast<int>(std::ceil(remainingMusicalSamples / effectiveSpeed)));
    const int samplesToPlay = std::min(numSamples, maxWallSamplesUntilEnd);
    const double musicalAdvance = static_cast<double>(samplesToPlay) * effectiveSpeed;
    const bool reachesEnd = (rtMusicalSamplePos + musicalAdvance >= endMusicalSamples - 1.0e-4);

    // MIDI-Spuren
    const double callbackStartMs = juce::Time::getMillisecondCounterHiRes();
    const double invSampleRate = 1.0 / currentSampleRate;
    const double blockStartMusicalSec = rtMusicalSamplePos * invSampleRate;
    const double blockEndMusicalSec   = std::min(effectiveEndSec, (rtMusicalSamplePos + musicalAdvance) * invSampleRate);

    const size_t numMidi = std::min(song->numMidiTracks, kMaxMidiTrackSlots);
    for (size_t m = 0; m < numMidi; ++m)
    {
        const auto& midiTrack = song->midiTracks[m];
        if (!midiTrack.loaded)
            continue;

        const auto& events = midiTrack.events;
        size_t cursor = rtMidiCursors[m];

        while (cursor < events.size())
        {
            const auto& ev = events[cursor];
            const bool inWindow = reachesEnd ? (ev.timeSeconds <= blockEndMusicalSec + 1.0e-6)
                                             : (ev.timeSeconds < blockEndMusicalSec);
            if (!inWindow)
                break;

            const double musicalDeltaSec = std::max(0.0, ev.timeSeconds - blockStartMusicalSec);
            const double wallDeltaMs = (musicalDeltaSec / effectiveSpeed) * 1000.0;
            midiDispatcher.enqueueFromAudioThread(static_cast<uint8_t>(m),
                                                  ev.bytes,
                                                  ev.size,
                                                  callbackStartMs + wallDeltaMs,
                                                  rtPlayGeneration);
            ++cursor;
        }

        rtMidiCursors[m] = cursor;
    }

    // Audiospuren inkl. Fader-Gain, Mute/Solo & WSOLA
    const size_t numAudio = std::min(song->numAudioTracks, kMaxAudioTrackSlots);
    bool anySolo = false;
    for (size_t t = 0; t < numAudio; ++t)
        anySolo = anySolo || audioTrackSoloed[t].load(std::memory_order_relaxed);

    const float gainRampStep = 2.0f / std::max(32.0f, static_cast<float>(currentSampleRate * 0.004));

    for (size_t t = 0; t < numAudio; ++t)
    {
        const auto& track = song->audioTracks[t];
        if (!track.loaded || track.buffer.getNumSamples() <= 0)
            continue;

        const bool isStereo = audioTrackStereoMode[t].load(std::memory_order_relaxed);
        const bool srcHasTwoCh = (track.buffer.getNumChannels() > 1);
        const bool audible = anySolo ? audioTrackSoloed[t].load(std::memory_order_relaxed)
                                     : !audioTrackMuted[t].load(std::memory_order_relaxed);
        const float faderLinear = audioTrackGainLinearAtom[t].load(std::memory_order_relaxed);
        const float targetGain = audible ? faderLinear : 0.0f;
        float gain = rtCurrentTrackGain[t];

        const int firstPhysOut = audioTrackFirstOutCh[t].load(std::memory_order_relaxed);
        float* outPtrL = nullptr;
        float* outPtrR = nullptr;

        if (firstPhysOut >= 0 && firstPhysOut < kMaxPhysicalOutputs)
        {
            const int activeIdxL = physicalToActiveOutputMap[static_cast<size_t>(firstPhysOut)].load(std::memory_order_relaxed);
            if (activeIdxL >= 0 && activeIdxL < numOutputChannels)
                outPtrL = outputChannelData[activeIdxL];

            if (isStereo && (firstPhysOut + 1) < kMaxPhysicalOutputs)
            {
                const int activeIdxR = physicalToActiveOutputMap[static_cast<size_t>(firstPhysOut + 1)].load(std::memory_order_relaxed);
                if (activeIdxR >= 0 && activeIdxR < numOutputChannels)
                    outPtrR = outputChannelData[activeIdxR];
            }
        }

        const int trackSamples = track.buffer.getNumSamples();
        const float* srcL = track.buffer.getReadPointer(0);
        const float* srcR = srcHasTwoCh ? track.buffer.getReadPointer(1) : srcL;

        const bool exactRateMatch = (std::abs(track.bufferSampleRate - currentSampleRate) < 0.5);
        const double rateRatio = track.bufferSampleRate * invSampleRate;

        float peakL = 0.0f;
        float peakR = 0.0f;

        if (unitSpeed && exactRateMatch)
        {
            const int64_t startSample = static_cast<int64_t>(std::llround(rtMusicalSamplePos));
            if (startSample >= 0 && startSample < trackSamples)
            {
                const int avail = static_cast<int>(std::min<int64_t>(samplesToPlay, trackSamples - startSample));
                const float* pL = srcL + startSample;
                const float* pR = srcR + startSample;

                for (int i = 0; i < avail; ++i)
                {
                    if (gain < targetGain)
                        gain = std::min(targetGain, gain + gainRampStep);
                    else if (gain > targetGain)
                        gain = std::max(targetGain, gain - gainRampStep);

                    if (isStereo)
                    {
                        const float sL = pL[i] * gain;
                        const float sR = pR[i] * gain;
                        peakL = std::max(peakL, std::abs(sL));
                        peakR = std::max(peakR, std::abs(sR));
                        if (outPtrL != nullptr)
                            outPtrL[i] += sL;
                        if (outPtrR != nullptr)
                            outPtrR[i] += sR;
                    }
                    else
                    {
                        const float monoIn = srcHasTwoCh ? (0.5f * (pL[i] + pR[i])) : pL[i];
                        const float sM = monoIn * gain;
                        peakL = std::max(peakL, std::abs(sM));
                        if (outPtrL != nullptr)
                            outPtrL[i] += sM;
                    }
                }
            }
        }
        else if (!unitSpeed)
        {
            auto& stretcher = rtStretchers[t];
            for (int i = 0; i < samplesToPlay; ++i)
            {
                if (gain < targetGain)
                    gain = std::min(targetGain, gain + gainRampStep);
                else if (gain > targetGain)
                    gain = std::max(targetGain, gain - gainRampStep);

                const double musicalSampleAtI = (rtMusicalSamplePos + static_cast<double>(i) * effectiveSpeed) * rateRatio;

                float rawL = 0.0f;
                float rawR = 0.0f;
                stretcher.nextSample(srcL, srcR, isStereo, trackSamples, musicalSampleAtI, rateRatio, track.preferShortGrain, rawL, rawR);

                const float sL = rawL * gain;
                peakL = std::max(peakL, std::abs(sL));
                if (outPtrL != nullptr)
                    outPtrL[i] += sL;

                if (isStereo)
                {
                    const float sR = rawR * gain;
                    peakR = std::max(peakR, std::abs(sR));
                    if (outPtrR != nullptr)
                        outPtrR[i] += sR;
                }
            }
        }
        else
        {
            for (int i = 0; i < samplesToPlay; ++i)
            {
                if (gain < targetGain)
                    gain = std::min(targetGain, gain + gainRampStep);
                else if (gain > targetGain)
                    gain = std::max(targetGain, gain - gainRampStep);

                const double srcPos = (rtMusicalSamplePos + static_cast<double>(i)) * rateRatio;
                if (srcPos >= static_cast<double>(trackSamples))
                    break;

                const float sL = interpolateHermite4pt(srcL, trackSamples, srcPos) * gain;
                peakL = std::max(peakL, std::abs(sL));
                if (outPtrL != nullptr)
                    outPtrL[i] += sL;

                if (isStereo)
                {
                    const float sR = interpolateHermite4pt(srcR, trackSamples, srcPos) * gain;
                    peakR = std::max(peakR, std::abs(sR));
                    if (outPtrR != nullptr)
                        outPtrR[i] += sR;
                }
            }
        }

        rtCurrentTrackGain[t] = gain;
        updateAtomicMax(meterPeakL[t], peakL);
        updateAtomicMax(meterPeakR[t], isStereo ? peakR : peakL);
    }

    rtMusicalSamplePos += musicalAdvance;

    if (reachesEnd)
    {
        const double endOffsetMs = static_cast<double>(samplesToPlay) * 1000.0 * invSampleRate;
        midiDispatcher.enqueueScheduledAllNotesOffFromAudioThread(callbackStartMs + endOffsetMs + 0.05,
                                                                  rtPlayGeneration);

        rtIsPlaying = false;
        rtMusicalSamplePos = std::floor(effectiveStartSec * currentSampleRate + 0.5);
        advanceMidiCursorsToTime(*song, effectiveStartSec);
        resetAllStretchers();
        playingStateAtom.store(false, std::memory_order_release);
        musicalPosSamplesAtom.store(rtMusicalSamplePos, std::memory_order_release);
        autoStopCountAtom.fetch_add(1, std::memory_order_relaxed);
    }
    else
    {
        musicalPosSamplesAtom.store(rtMusicalSamplePos, std::memory_order_release);
    }

    applyGlobalOutputSuppression(outputChannelData, numOutputChannels, numSamples, currentSampleRate);
    renderLifeSignIfActive(outputChannelData, numOutputChannels, numSamples, currentSampleRate);
    applyOutputProtectionAndDiagnostics(outputChannelData, numOutputChannels, numSamples);
    finishCallbackTiming(cbStartTicks, numSamples, currentSampleRate);
}

} // namespace stage
