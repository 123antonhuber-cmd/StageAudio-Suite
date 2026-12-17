#include "VirtualSoundcheckPlayer.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace stagerec
{

VirtualSoundcheckPlayer::VirtualSoundcheckPlayer()
{
    formatManager.registerFormat(new juce::WavAudioFormat(), true);
    formatManager.registerFormat(new juce::FlacAudioFormat(), false);
    rtPhysicalToActiveOut.fill(-1);
    diskReaderThread.startThread(juce::Thread::Priority::high);
}

VirtualSoundcheckPlayer::~VirtualSoundcheckPlayer()
{
    closeSession();
    diskReaderThread.stopThread(1500);
}

void VirtualSoundcheckPlayer::closeSession()
{
    playingAtom.store(false, std::memory_order_release);
    std::lock_guard<std::mutex> lock(sessionMutex);
    tracks.clear();
    readers.clear();
    readerScratchBuffers.clear();
    markers.clear();
    currentSessionDir = juce::File();
    currentSessionName.clear();
    totalLengthSamples = 0;
    totalDurationSeconds = 0.0;
    playheadSampleAtom.store(0, std::memory_order_release);
}

bool VirtualSoundcheckPlayer::loadSession(const juce::File& sessionFolderOrJson, juce::String* outError)
{
    closeSession();

    juce::File sessionDir = sessionFolderOrJson;
    juce::File sessionJson;
    if (sessionFolderOrJson.existsAsFile())
    {
        sessionJson = sessionFolderOrJson;
        sessionDir = sessionFolderOrJson.getParentDirectory();
    }
    else if (sessionFolderOrJson.isDirectory())
    {
        sessionJson = sessionFolderOrJson.getChildFile("session.json");
    }
    else
    {
        if (outError != nullptr)
            *outError = "Session-Ordner nicht gefunden.";
        return false;
    }

    auto openOrReuseReader = [this](const juce::File& f, std::vector<ReaderEntry>& targetReaders) -> int
    {
        if (!f.existsAsFile())
            return -1;
        for (size_t i = 0; i < targetReaders.size(); ++i)
        {
            if (targetReaders[i].file == f)
                return static_cast<int>(i);
        }

        auto* rawReader = formatManager.createReaderFor(f);
        if (rawReader == nullptr)
            return -1;

        auto buffered = std::make_unique<juce::BufferingAudioReader>(rawReader, diskReaderThread, 131072);
        buffered->setReadTimeout(12);

        ReaderEntry re;
        re.file = f;
        re.reader = std::move(buffered);
        targetReaders.push_back(std::move(re));
        return static_cast<int>(targetReaders.size()) - 1;
    };

    std::vector<ReaderEntry> newReaders;
    std::vector<std::unique_ptr<TrackPlaybackSlot>> newTracks;
    std::vector<SessionMarker> newMarkers;
    juce::String newName = sessionDir.getFileName();
    double sr = 48000.0;

    if (sessionJson.existsAsFile())
    {
        const auto parsed = juce::JSON::parse(sessionJson.loadFileAsString());
        const auto* obj = parsed.getDynamicObject();
        if (obj == nullptr)
        {
            if (outError != nullptr)
                *outError = "Ungueltige session.json Datei.";
            return false;
        }

        if (obj->hasProperty("sessionName"))
        {
            const auto sn = obj->getProperty("sessionName").toString().trim();
            if (sn.isNotEmpty())
                newName = sn;
        }
        if (obj->hasProperty("sampleRate"))
            sr = std::max(8000.0, static_cast<double>(obj->getProperty("sampleRate")));

        const juce::String polyFileRel = obj->getProperty("polyFile").toString().trim();
        const bool isPoly = polyFileRel.isNotEmpty();

        if (const auto* tArr = obj->getProperty("tracks").getArray())
        {
            for (const auto& tv : *tArr)
            {
                const auto* tObj = tv.getDynamicObject();
                if (tObj == nullptr)
                    continue;

                auto slot = std::make_unique<TrackPlaybackSlot>();
                slot->info.id = tObj->getProperty("id").toString();
                slot->info.name = tObj->getProperty("name").toString();
                slot->info.isStereo = static_cast<bool>(tObj->getProperty("isStereo"));
                slot->info.vscOutputChannel = tObj->hasProperty("vscOutputChannel")
                    ? static_cast<int>(tObj->getProperty("vscOutputChannel")) : -1;
                slot->info.wingChannelNumber = static_cast<int>(tObj->getProperty("wingChannelNumber"));
                slot->info.muted = static_cast<bool>(tObj->getProperty("vscMuted"));
                slot->info.soloed = static_cast<bool>(tObj->getProperty("vscSolo"));
                slot->info.gainDb = tObj->hasProperty("vscGainDb")
                    ? static_cast<float>(static_cast<double>(tObj->getProperty("vscGainDb"))) : 0.0f;

                slot->vscOutChAtom.store(slot->info.vscOutputChannel, std::memory_order_relaxed);
                slot->mutedAtom.store(slot->info.muted, std::memory_order_relaxed);
                slot->soloedAtom.store(slot->info.soloed, std::memory_order_relaxed);
                slot->gainDbAtom.store(slot->info.gainDb, std::memory_order_relaxed);
                slot->gainLinAtom.store(juce::Decibels::decibelsToGain(slot->info.gainDb, -60.0f), std::memory_order_relaxed);

                if (isPoly)
                {
                    const int rIdx = openOrReuseReader(sessionDir.getChildFile(polyFileRel), newReaders);
                    const int offset = static_cast<int>(tObj->getProperty("polyChannelOffset"));
                    if (rIdx >= 0 && offset >= 0)
                    {
                        slot->readerLeftIdx = rIdx;
                        slot->channelLeftInReader = offset;
                        if (slot->info.isStereo)
                        {
                            slot->readerRightIdx = rIdx;
                            slot->channelRightInReader = offset + 1;
                        }
                    }
                }
                else
                {
                    const juce::String fLeft = tObj->getProperty("fileLeft").toString().trim();
                    const juce::String fRight = tObj->getProperty("fileRight").toString().trim();
                    if (fLeft.isNotEmpty())
                    {
                        slot->readerLeftIdx = openOrReuseReader(sessionDir.getChildFile(fLeft), newReaders);
                        slot->channelLeftInReader = 0;
                    }
                    if (slot->info.isStereo)
                    {
                        if (fRight.isNotEmpty())
                        {
                            slot->readerRightIdx = openOrReuseReader(sessionDir.getChildFile(fRight), newReaders);
                            slot->channelRightInReader = 0;
                        }
                        else if (slot->readerLeftIdx >= 0)
                        {
                            slot->readerRightIdx = slot->readerLeftIdx;
                            slot->channelRightInReader = 1;
                        }
                    }
                }

                if (slot->readerLeftIdx >= 0)
                    newTracks.push_back(std::move(slot));
            }
        }

        if (const auto* mArr = obj->getProperty("markers").getArray())
        {
            for (const auto& mv : *mArr)
            {
                if (const auto* mObj = mv.getDynamicObject())
                {
                    SessionMarker m;
                    m.timeSeconds = static_cast<double>(mObj->getProperty("timeSeconds"));
                    m.label = mObj->getProperty("label").toString();
                    newMarkers.push_back(std::move(m));
                }
            }
        }
    }
    else
    {
        // Fallback: Alle WAV/FLAC Dateien alphabetisch einlesen
        auto audioFiles = sessionDir.findChildFiles(juce::File::findFiles, false, "*.wav;*.flac");
        audioFiles.sort();
        int outCh = 10; // USB 11+
        for (const auto& f : audioFiles)
        {
            const int rIdx = openOrReuseReader(f, newReaders);
            if (rIdx < 0)
                continue;
            const auto* r = newReaders[static_cast<size_t>(rIdx)].reader.get();
            auto slot = std::make_unique<TrackPlaybackSlot>();
            slot->info.id = f.getFileNameWithoutExtension();
            slot->info.name = f.getFileNameWithoutExtension();
            slot->info.isStereo = (r->numChannels >= 2);
            slot->info.vscOutputChannel = (outCh < kMaxUsbChannels - (slot->info.isStereo ? 1 : 0)) ? outCh : -1;
            outCh += (slot->info.isStereo ? 2 : 1);
            slot->readerLeftIdx = rIdx;
            slot->channelLeftInReader = 0;
            if (slot->info.isStereo)
            {
                slot->readerRightIdx = rIdx;
                slot->channelRightInReader = 1;
            }
            slot->vscOutChAtom.store(slot->info.vscOutputChannel, std::memory_order_relaxed);
            newTracks.push_back(std::move(slot));
        }
    }

    if (newReaders.empty() || newTracks.empty())
    {
        if (outError != nullptr)
            *outError = "Keine abspielbaren Audiospuren in diesem Ordner gefunden.";
        return false;
    }

    int64_t maxSamples = 0;
    for (const auto& re : newReaders)
    {
        maxSamples = std::max<int64_t>(maxSamples, static_cast<int64_t>(re.reader->lengthInSamples));
        if (re.reader->sampleRate > 8000.0)
            sr = re.reader->sampleRate;
    }

    std::lock_guard<std::mutex> lock(sessionMutex);
    currentSessionDir = sessionDir;
    currentSessionName = newName;
    sessionSampleRate = sr;
    totalLengthSamples = maxSamples;
    totalDurationSeconds = (sr > 0.0) ? static_cast<double>(maxSamples) / sr : 0.0;
    readers = std::move(newReaders);
    tracks = std::move(newTracks);
    markers = std::move(newMarkers);

    readerScratchBuffers.resize(readers.size());
    for (size_t i = 0; i < readers.size(); ++i)
    {
        const int ch = static_cast<int>(std::max<unsigned int>(1u, readers[i].reader->numChannels));
        readerScratchBuffers[i].setSize(ch, 4096, false, true, false);
    }

    playheadSampleAtom.store(0, std::memory_order_release);
    loopStartSecAtom.store(0.0, std::memory_order_release);
    loopEndSecAtom.store(totalDurationSeconds, std::memory_order_release);
    return true;
}

bool VirtualSoundcheckPlayer::isSessionLoaded() const
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    return !tracks.empty();
}

juce::File VirtualSoundcheckPlayer::getSessionFolder() const
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    return currentSessionDir;
}

juce::String VirtualSoundcheckPlayer::getSessionName() const
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    return currentSessionName;
}

std::vector<VscTrackInfo> VirtualSoundcheckPlayer::getTracksSnapshot() const
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    std::vector<VscTrackInfo> out;
    out.reserve(tracks.size());
    for (const auto& t : tracks)
    {
        VscTrackInfo info = t->info;
        info.vscOutputChannel = t->vscOutChAtom.load(std::memory_order_relaxed);
        info.muted = t->mutedAtom.load(std::memory_order_relaxed);
        info.soloed = t->soloedAtom.load(std::memory_order_relaxed);
        info.gainDb = t->gainDbAtom.load(std::memory_order_relaxed);
        info.peakL = t->meterPeakL.exchange(0.0f, std::memory_order_relaxed);
        info.peakR = t->meterPeakR.exchange(0.0f, std::memory_order_relaxed);
        out.push_back(std::move(info));
    }
    return out;
}

std::vector<SessionMarker> VirtualSoundcheckPlayer::getMarkers() const
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    return markers;
}

void VirtualSoundcheckPlayer::play()
{
    if (isSessionLoaded())
        playingAtom.store(true, std::memory_order_release);
}

void VirtualSoundcheckPlayer::pause()
{
    playingAtom.store(false, std::memory_order_release);
}

void VirtualSoundcheckPlayer::stop()
{
    playingAtom.store(false, std::memory_order_release);
    playheadSampleAtom.store(0, std::memory_order_release);
}

void VirtualSoundcheckPlayer::seekToSeconds(double seconds)
{
    const double clampedSec = juce::jlimit(0.0, std::max(0.0, totalDurationSeconds), seconds);
    const int64_t targetSample = static_cast<int64_t>(std::llround(clampedSec * sessionSampleRate));
    playheadSampleAtom.store(juce::jlimit<int64_t>(0, totalLengthSamples, targetSample), std::memory_order_release);
}

double VirtualSoundcheckPlayer::getPositionSeconds() const noexcept
{
    const double sr = (sessionSampleRate > 0.0) ? sessionSampleRate : 48000.0;
    return static_cast<double>(playheadSampleAtom.load(std::memory_order_acquire)) / sr;
}

void VirtualSoundcheckPlayer::setLoopRangeSeconds(double startSec, double endSec) noexcept
{
    const double maxDur = std::max(0.0, totalDurationSeconds);
    const double s = juce::jlimit(0.0, maxDur, startSec);
    const double e = juce::jlimit(s, maxDur, endSec);
    loopStartSecAtom.store(s, std::memory_order_release);
    loopEndSecAtom.store(e, std::memory_order_release);
}

void VirtualSoundcheckPlayer::setTrackMuted(size_t trackIndex, bool muted)
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    if (trackIndex < tracks.size())
    {
        tracks[trackIndex]->info.muted = muted;
        tracks[trackIndex]->mutedAtom.store(muted, std::memory_order_relaxed);
    }
}

void VirtualSoundcheckPlayer::setTrackSoloed(size_t trackIndex, bool soloed)
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    if (trackIndex < tracks.size())
    {
        tracks[trackIndex]->info.soloed = soloed;
        tracks[trackIndex]->soloedAtom.store(soloed, std::memory_order_relaxed);
    }
}

void VirtualSoundcheckPlayer::setTrackGainDb(size_t trackIndex, float gainDb)
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    if (trackIndex < tracks.size())
    {
        const float clamped = juce::jlimit(-60.0f, 12.0f, gainDb);
        tracks[trackIndex]->info.gainDb = clamped;
        tracks[trackIndex]->gainDbAtom.store(clamped, std::memory_order_relaxed);
        tracks[trackIndex]->gainLinAtom.store(
            clamped <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain(clamped, -60.0f),
            std::memory_order_relaxed);
    }
}

void VirtualSoundcheckPlayer::setTrackOutputChannel(size_t trackIndex, int vscOutChannel0)
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    if (trackIndex < tracks.size())
    {
        tracks[trackIndex]->info.vscOutputChannel = vscOutChannel0;
        tracks[trackIndex]->vscOutChAtom.store(vscOutChannel0, std::memory_order_relaxed);
    }
}

void VirtualSoundcheckPlayer::applyTrackRoutingFromProfile(const RecProfile& profile)
{
    std::lock_guard<std::mutex> lock(sessionMutex);
    for (auto& slot : tracks)
    {
        for (const auto& pt : profile.tracks)
        {
            if (pt.id == slot->info.id || pt.name == slot->info.name)
            {
                slot->info.vscOutputChannel = pt.vscOutputChannel;
                slot->info.wingChannelNumber = pt.wingChannelNumber;
                slot->vscOutChAtom.store(pt.vscOutputChannel, std::memory_order_relaxed);
                break;
            }
        }
    }
}

void VirtualSoundcheckPlayer::prepareForHeadlessTest(double sampleRate, int /*bufferSize*/, int numPhysicalOutputs)
{
    deviceSampleRateAtom.store(sampleRate > 0.0 ? sampleRate : 48000.0, std::memory_order_release);
    rtPhysicalToActiveOut.fill(-1);
    for (int ch = 0; ch < std::min(kMaxUsbChannels, numPhysicalOutputs); ++ch)
        rtPhysicalToActiveOut[static_cast<size_t>(ch)] = ch;
}

void VirtualSoundcheckPlayer::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    rtPhysicalToActiveOut.fill(-1);
    if (device == nullptr)
        return;

    const double sr = device->getCurrentSampleRate();
    if (sr > 8000.0)
        deviceSampleRateAtom.store(sr, std::memory_order_release);

    const auto outBits = device->getActiveOutputChannels();
    int activeIdx = 0;
    for (int phys = 0; phys < kMaxUsbChannels; ++phys)
    {
        if (outBits[phys])
            rtPhysicalToActiveOut[static_cast<size_t>(phys)] = activeIdx++;
    }
}

void VirtualSoundcheckPlayer::audioDeviceStopped()
{
    playingAtom.store(false, std::memory_order_release);
}

void VirtualSoundcheckPlayer::renderBlockForTest(float* const* outputChannelData, int numOutputChannels, int numSamples)
{
    renderInternal(outputChannelData, numOutputChannels, numSamples, true);
}

void VirtualSoundcheckPlayer::audioDeviceIOCallbackWithContext(const float* const*,
                                                             int,
                                                             float* const* outputChannelData,
                                                             int numOutputChannels,
                                                             int numSamples,
                                                             const juce::AudioIODeviceCallbackContext&)
{
    renderInternal(outputChannelData, numOutputChannels, numSamples, false);
}

void VirtualSoundcheckPlayer::renderInternal(float* const* outputChannelData,
                                             int numOutputChannels,
                                             int numSamples,
                                             bool synchronousRead)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);
    }

    if (!playingAtom.load(std::memory_order_acquire) || numSamples <= 0)
        return;

    std::unique_lock<std::mutex> lock(sessionMutex, std::try_to_lock);
    if (!lock.owns_lock())
        return;

    if (tracks.empty() || readers.empty() || totalLengthSamples <= 0)
        return;

    int64_t pos = playheadSampleAtom.load(std::memory_order_acquire);
    const bool loopOn = loopEnabledAtom.load(std::memory_order_acquire);
    const int64_t loopStartSamp = static_cast<int64_t>(std::llround(loopStartSecAtom.load(std::memory_order_acquire) * sessionSampleRate));
    const int64_t loopEndSamp   = static_cast<int64_t>(std::llround(loopEndSecAtom.load(std::memory_order_acquire) * sessionSampleRate));
    const bool validLoop = loopOn && (loopEndSamp > loopStartSamp + 64) && (loopEndSamp <= totalLengthSamples);

    int64_t activeEnd = validLoop ? loopEndSamp : totalLengthSamples;
    if (pos >= activeEnd)
    {
        if (validLoop)
            pos = loopStartSamp;
        else
        {
            playingAtom.store(false, std::memory_order_release);
            playheadSampleAtom.store(0, std::memory_order_release);
            return;
        }
    }

    const int nToRead = static_cast<int>(std::min<int64_t>(numSamples, activeEnd - pos));
    if (nToRead <= 0)
        return;

    // Alle eindeutigen Reader einmal für diesen Block befüllen
    for (size_t rIdx = 0; rIdx < readers.size(); ++rIdx)
    {
        auto* r = readers[rIdx].reader.get();
        auto& buf = readerScratchBuffers[rIdx];
        if (buf.getNumSamples() < nToRead)
            buf.setSize(buf.getNumChannels(), nToRead, false, true, false);

        if (synchronousRead)
        {
            if (auto* br = dynamic_cast<juce::BufferingAudioReader*>(r))
                br->setReadTimeout(250);
        }

        buf.clear();
        r->read(&buf, 0, nToRead, pos, true, true);
    }

    bool anySolo = false;
    for (const auto& t : tracks)
        anySolo = anySolo || t->soloedAtom.load(std::memory_order_relaxed);

    for (auto& slot : tracks)
    {
        const bool muted = slot->mutedAtom.load(std::memory_order_relaxed);
        const bool solo = slot->soloedAtom.load(std::memory_order_relaxed);
        const bool audible = anySolo ? solo : !muted;
        const float gain = audible ? slot->gainLinAtom.load(std::memory_order_relaxed) : 0.0f;

        if (gain <= 0.00001f)
            continue;

        const int outPhys0 = slot->vscOutChAtom.load(std::memory_order_relaxed);
        if (outPhys0 < 0 || outPhys0 >= kMaxUsbChannels)
            continue;

        const int activeOutL = rtPhysicalToActiveOut[static_cast<size_t>(outPhys0)];
        const int activeOutR = (slot->info.isStereo && (outPhys0 + 1) < kMaxUsbChannels)
                                   ? rtPhysicalToActiveOut[static_cast<size_t>(outPhys0 + 1)]
                                   : -1;

        const auto& bufL = readerScratchBuffers[static_cast<size_t>(slot->readerLeftIdx)];
        if (slot->channelLeftInReader < 0 || slot->channelLeftInReader >= bufL.getNumChannels())
            continue;
        const float* srcL = bufL.getReadPointer(slot->channelLeftInReader);

        float peakL = 0.0f;
        float peakR = 0.0f;

        if (activeOutL >= 0 && activeOutL < numOutputChannels && outputChannelData[activeOutL] != nullptr)
        {
            float* dstL = outputChannelData[activeOutL];
            for (int f = 0; f < nToRead; ++f)
            {
                const float s = srcL[f] * gain;
                dstL[f] += s;
                peakL = std::max(peakL, std::abs(s));
            }
        }

        if (slot->info.isStereo && slot->readerRightIdx >= 0)
        {
            const auto& bufR = readerScratchBuffers[static_cast<size_t>(slot->readerRightIdx)];
            if (slot->channelRightInReader >= 0 && slot->channelRightInReader < bufR.getNumChannels())
            {
                const float* srcR = bufR.getReadPointer(slot->channelRightInReader);
                if (activeOutR >= 0 && activeOutR < numOutputChannels && outputChannelData[activeOutR] != nullptr)
                {
                    float* dstR = outputChannelData[activeOutR];
                    for (int f = 0; f < nToRead; ++f)
                    {
                        const float s = srcR[f] * gain;
                        dstR[f] += s;
                        peakR = std::max(peakR, std::abs(s));
                    }
                }
            }
        }
        else
        {
            peakR = peakL;
        }

        slot->meterPeakL.store(peakL, std::memory_order_relaxed);
        slot->meterPeakR.store(peakR, std::memory_order_relaxed);
    }

    int64_t nextPos = pos + nToRead;
    if (nextPos >= activeEnd)
    {
        if (validLoop)
            nextPos = loopStartSamp;
        else
        {
            playingAtom.store(false, std::memory_order_release);
            nextPos = 0;
        }
    }
    playheadSampleAtom.store(nextPos, std::memory_order_release);
}

} // namespace stagerec
