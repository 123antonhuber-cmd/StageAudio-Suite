#include "WingCueTrack.h"
#include "SongLoader.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>

namespace stage
{

void WingCueTrack::sortCues() noexcept
{
    std::stable_sort(cues.begin(), cues.end(), [](const WingCue& a, const WingCue& b)
    {
        return a.timeSec < b.timeSec;
    });
}

juce::String WingCueTrack::defaultLabelForAction(const juce::String& action)
{
    if (action == "mg1_toggle")
        return "MG1 FX";
    if (action == "mg2_toggle")
        return "MG2 Drums";
    if (action == "bus14_15_boost_toggle")
        return "+4dB Bus 14+15";
    return action;
}

int WingCueTrack::addOrReplaceCue(const WingCue& cue, double mergeToleranceSec)
{
    WingCue sanitized = cue;
    sanitized.timeSec = std::max(0.0, sanitized.timeSec);
    sanitized.action = sanitized.action.trim();
    if (sanitized.action.isEmpty())
        return -1;
    if (sanitized.label.isEmpty())
        sanitized.label = defaultLabelForAction(sanitized.action);
    if (sanitized.source.isEmpty())
        sanitized.source = "manual";

    if (mergeToleranceSec > 0.0)
    {
        for (size_t i = 0; i < cues.size(); ++i)
        {
            if (cues[i].action == sanitized.action
                && std::abs(cues[i].timeSec - sanitized.timeSec) <= mergeToleranceSec)
            {
                cues[i] = sanitized;
                sortCues();
                for (size_t k = 0; k < cues.size(); ++k)
                {
                    if (cues[k].action == sanitized.action
                        && std::abs(cues[k].timeSec - sanitized.timeSec) < 1.0e-5)
                        return static_cast<int>(k);
                }
                return static_cast<int>(i);
            }
        }
    }

    cues.push_back(sanitized);
    sortCues();
    for (size_t k = 0; k < cues.size(); ++k)
    {
        if (cues[k].action == sanitized.action
            && std::abs(cues[k].timeSec - sanitized.timeSec) < 1.0e-5)
            return static_cast<int>(k);
    }
    return static_cast<int>(cues.size()) - 1;
}

bool WingCueTrack::removeCueAt(size_t index)
{
    if (index >= cues.size())
        return false;
    cues.erase(cues.begin() + static_cast<ptrdiff_t>(index));
    return true;
}

bool WingCueTrack::moveCue(size_t index, double newTimeSec)
{
    if (index >= cues.size())
        return false;
    cues[index].timeSec = std::max(0.0, newTimeSec);
    sortCues();
    return true;
}

double WingCueTrack::calculateDelayMs(double bpm, const juce::String& noteDivision) noexcept
{
    if (bpm < 20.0 || bpm > 400.0)
        return 0.0;
    const juce::String div = noteDivision.trim().toLowerCase();
    if (div == "off" || div == "aus")
        return 0.0;
    if (div == "1/8")
        return 30000.0 / bpm;
    if (div == "1/8d" || div == "1/8.")
        return 45000.0 / bpm;
    if (div == "3/8d" || div == "3/8." || div == "3/8")
        return 90000.0 / bpm;
    return 60000.0 / bpm; // Standard: 1/4 Note
}

juce::File WingCueTrack::getWingFileForSongFolder(const juce::File& songFolder)
{
    return songFolder.getChildFile("wing.json");
}

bool WingCueTrack::saveToFile(const juce::File& file) const
{
    auto parent = file.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory())
        return false;

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("version", version);
    root->setProperty("delayNoteDivision", delayNoteDivision.isNotEmpty() ? delayNoteDivision : juce::String("1/4"));
    if (sourceInfo.isNotEmpty())
        root->setProperty("sourceInfo", sourceInfo);

    juce::Array<juce::var> arr;
    arr.ensureStorageAllocated(static_cast<int>(cues.size()));
    for (const auto& c : cues)
    {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        obj->setProperty("t", std::round(std::max(0.0, c.timeSec) * 10000.0) / 10000.0);
        obj->setProperty("action", c.action);
        if (c.label.isNotEmpty())
            obj->setProperty("label", c.label);
        if (c.source.isNotEmpty())
            obj->setProperty("source", c.source);
        arr.add(juce::var(obj.get()));
    }
    root->setProperty("cues", arr);

    const juce::String jsonText = juce::JSON::toString(juce::var(root.get()), false);
    const juce::File tmpFile = file.getSiblingFile(file.getFileName() + ".tmp");
    if (!tmpFile.replaceWithText(jsonText))
        return false;

    if (!tmpFile.moveFileTo(file))
    {
        tmpFile.deleteFile();
        return file.replaceWithText(jsonText);
    }
    return true;
}

bool WingCueTrack::loadFromFile(const juce::File& file, WingCueTrack& outTrack)
{
    if (!file.existsAsFile())
        return false;

    const auto parsed = juce::JSON::parse(file.loadFileAsString());
    const auto* root = parsed.getDynamicObject();
    if (root == nullptr)
        return false;

    WingCueTrack loaded;
    loaded.version = root->hasProperty("version") ? static_cast<int>(root->getProperty("version")) : 1;
    loaded.delayNoteDivision = root->hasProperty("delayNoteDivision")
        ? root->getProperty("delayNoteDivision").toString().trim()
        : juce::String("1/4");
    if (loaded.delayNoteDivision.isEmpty())
        loaded.delayNoteDivision = "1/4";
    loaded.sourceInfo = root->getProperty("sourceInfo").toString();

    if (const auto* arr = root->getProperty("cues").getArray())
    {
        loaded.cues.reserve(static_cast<size_t>(arr->size()));
        for (const auto& item : *arr)
        {
            if (const auto* cObj = item.getDynamicObject())
            {
                WingCue c;
                c.timeSec = std::max(0.0, static_cast<double>(cObj->getProperty("t")));
                c.action = cObj->getProperty("action").toString().trim();
                c.label = cObj->getProperty("label").toString();
                c.source = cObj->getProperty("source").toString();
                if (c.source.isEmpty())
                    c.source = "manual";
                if (c.action.isNotEmpty())
                    loaded.cues.push_back(std::move(c));
            }
        }
    }

    loaded.sortCues();
    outTrack = std::move(loaded);
    return true;
}

juce::File WingCueTrack::findFxMidiFileInSongFolder(const juce::File& songFolder,
                                                    const std::vector<MidiTrackDefinition>& midiDefs)
{
    if (!songFolder.isDirectory())
        return {};

    juce::Array<juce::File> files;
    songFolder.findChildFiles(files, juce::File::findFiles, false);

    for (const auto& def : midiDefs)
    {
        if (def.id.equalsIgnoreCase("fx")
            || def.displayName.containsIgnoreCase("fx")
            || def.displayName.containsIgnoreCase("effekt"))
        {
            const auto found = SongLoader::findMidiFileForDef(files, def);
            if (found.existsAsFile())
                return found;
        }
    }

    MidiTrackDefinition fallback;
    fallback.id = "fx";
    fallback.matchStems = { "fx", "effekt", "effects", "wing" };
    return SongLoader::findMidiFileForDef(files, fallback);
}

WingCueTrack WingCueTrack::importFromMidiEvents(const std::vector<TimedMidiEvent>& events, int* ignoredOtherOut)
{
    WingCueTrack track;
    track.version = 1;
    track.sourceInfo = "fx_midi_import";

    std::vector<TimedMidiEvent> sorted = events;
    std::stable_sort(sorted.begin(), sorted.end(), [](const TimedMidiEvent& a, const TimedMidiEvent& b)
    {
        return a.timeSeconds < b.timeSeconds;
    });

    int ignored = 0;
    int lastNote = -1;
    double lastTime = -10.0;

    for (const auto& ev : sorted)
    {
        if (ev.size < 3)
        {
            ++ignored;
            continue;
        }
        const uint8_t status = static_cast<uint8_t>(ev.bytes[0] & 0xF0u);
        const int ch = static_cast<int>(ev.bytes[0] & 0x0Fu) + 1; // 1..16
        const int note = static_cast<int>(ev.bytes[1]);
        const int vel = static_cast<int>(ev.bytes[2]);

        // Ch 1 oder Ch 7 Note-On (Vel > 0): Note 1 = MG1 FX, Note 3 = MG2 Drums, Note 5 = +4 dB Bus 14+15
        if (status != 0x90u || vel <= 0 || (ch != 7 && ch != 1))
        {
            if (status != 0x80u && !(status == 0x90u && vel == 0))
                ++ignored;
            continue;
        }

        if (note == lastNote && (ev.timeSeconds - lastTime) < 0.040)
            continue;

        WingCue cue;
        cue.timeSec = std::max(0.0, ev.timeSeconds);
        cue.source = "fx_midi";

        if (note == 1)
        {
            cue.action = "mg1_toggle";
            cue.label = "MG1 FX";
        }
        else if (note == 3)
        {
            cue.action = "mg2_toggle";
            cue.label = "MG2 Drums";
        }
        else if (note == 5)
        {
            cue.action = "bus14_15_boost_toggle";
            cue.label = "+4dB Bus 14+15";
        }
        else
        {
            ++ignored;
            continue;
        }

        lastNote = note;
        lastTime = ev.timeSeconds;
        track.cues.push_back(std::move(cue));
    }

    track.sortCues();
    if (ignoredOtherOut)
        *ignoredOtherOut = ignored;
    return track;
}

bool WingCueTrack::importAndSaveForSongFolder(const juce::File& songFolder,
                                              const std::vector<MidiTrackDefinition>& midiDefs,
                                              WingCueTrack& outTrack,
                                              juce::String* summaryOut)
{
    const juce::File midiFileObj = findFxMidiFileInSongFolder(songFolder, midiDefs);
    if (!midiFileObj.existsAsFile())
    {
        if (summaryOut)
            *summaryOut = juce::String::fromUTF8("Keine FX-MIDI-Datei (fx.mid) gefunden.");
        return false;
    }

    juce::FileInputStream stream(midiFileObj);
    if (!stream.openedOk())
    {
        if (summaryOut)
            *summaryOut = juce::String::fromUTF8("Konnte FX-MIDI-Datei nicht öffnen: ") + midiFileObj.getFileName();
        return false;
    }

    juce::MidiFile mf;
    if (!mf.readFrom(stream))
    {
        if (summaryOut)
            *summaryOut = juce::String::fromUTF8("Ungültiges MIDI-Format: ") + midiFileObj.getFileName();
        return false;
    }
    mf.convertTimestampTicksToSeconds();

    std::vector<TimedMidiEvent> events;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        const auto* seq = mf.getTrack(t);
        if (seq == nullptr)
            continue;
        for (int i = 0; i < seq->getNumEvents(); ++i)
        {
            const auto* holder = seq->getEventPointer(i);
            if (holder == nullptr)
                continue;
            const auto& msg = holder->message;
            if (msg.isMetaEvent() || msg.isSysEx())
                continue;
            const int rawSize = msg.getRawDataSize();
            if (rawSize < 1 || rawSize > 3)
                continue;
            const uint8_t* raw = msg.getRawData();
            TimedMidiEvent ev;
            ev.timeSeconds = std::max(0.0, msg.getTimeStamp());
            ev.size = static_cast<uint8_t>(rawSize);
            ev.bytes[0] = raw[0];
            ev.bytes[1] = (rawSize > 1) ? raw[1] : 0;
            ev.bytes[2] = (rawSize > 2) ? raw[2] : 0;
            events.push_back(ev);
        }
    }

    int ignored = 0;
    WingCueTrack converted = importFromMidiEvents(events, &ignored);
    if (converted.cues.empty())
    {
        if (summaryOut)
            *summaryOut = juce::String::fromUTF8("Keine FX-Cues (Note 1/3/5 auf Ch 1/7) in ") + midiFileObj.getFileName() + " gefunden.";
        return false;
    }

    const juce::File dstFile = getWingFileForSongFolder(songFolder);
    WingCueTrack existing;
    if (loadFromFile(dstFile, existing) && existing.delayNoteDivision.isNotEmpty())
        converted.delayNoteDivision = existing.delayNoteDivision;

    converted.sourceInfo = "fx_midi:" + midiFileObj.getFileName();
    if (!converted.saveToFile(dstFile))
    {
        if (summaryOut)
            *summaryOut = juce::String::fromUTF8("Konnte wing.json nicht speichern.");
        return false;
    }

    outTrack = std::move(converted);
    if (summaryOut)
    {
        *summaryOut = juce::String::fromUTF8("Importiert: ") + juce::String(static_cast<int>(outTrack.cues.size()))
                    + " WING-Cues aus " + midiFileObj.getFileName()
                    + " (" + juce::String(ignored) + " sonstige Events ignoriert)";
    }
    return true;
}

void WingCueScheduler::setWingCueTrack(std::shared_ptr<const WingCueTrack> newTrack)
{
    std::lock_guard<std::mutex> lk(mutex);
    track = std::move(newTrack);
    nextCueIndex = 0;
    wasPlaying = false;
    lastPosSec = 0.0;
}

std::shared_ptr<const WingCueTrack> WingCueScheduler::getWingCueTrack() const
{
    std::lock_guard<std::mutex> lk(mutex);
    return track;
}

void WingCueScheduler::reset() noexcept
{
    std::lock_guard<std::mutex> lk(mutex);
    nextCueIndex = 0;
    wasPlaying = false;
    lastPosSec = 0.0;
}

std::vector<WingCue> WingCueScheduler::poll(bool isPlaying, double songPosSec)
{
    std::vector<WingCue> due;
    std::lock_guard<std::mutex> lk(mutex);

    if (!isPlaying)
    {
        if (wasPlaying)
        {
            wasPlaying = false;
            nextCueIndex = 0;
        }
        lastPosSec = songPosSec;
        return due;
    }

    if (track == nullptr || track->cues.empty())
    {
        wasPlaying = true;
        lastPosSec = songPosSec;
        return due;
    }

    const bool seekOrStart = (!wasPlaying) || (songPosSec + 0.02 < lastPosSec) || ((songPosSec - lastPosSec) > 0.35);
    if (seekOrStart)
    {
        // Beim Einstieg / Seek zukünftige Cues ab songPosSec scharf schalten (keine veralteten Toggles nachholen!)
        nextCueIndex = 0;
        while (nextCueIndex < static_cast<int>(track->cues.size())
               && track->cues[static_cast<size_t>(nextCueIndex)].timeSec < songPosSec - 0.03)
        {
            ++nextCueIndex;
        }
    }

    while (nextCueIndex < static_cast<int>(track->cues.size())
           && track->cues[static_cast<size_t>(nextCueIndex)].timeSec <= songPosSec + 0.01)
    {
        due.push_back(track->cues[static_cast<size_t>(nextCueIndex)]);
        ++nextCueIndex;
    }

    wasPlaying = true;
    lastPosSec = songPosSec;
    return due;
}

void WingDelayTempoTracker::reset() noexcept
{
    lastSentEffectiveBpm = 0.0;
    lastSentNoteDivision.clear();
    lastPosSec = -1.0;
    lastSpeed = 1.0;
    lastBeatIndex = -2;
    candidateBpm = 0.0;
    candidateStableBeats = 0;
}

double WingDelayTempoTracker::resolveSongBpmAtPosition(const BeatMap& beatMap, double posSec) noexcept
{
    if (!beatMap.isValid())
        return 0.0;

    if (!beatMap.beats.empty() && posSec < beatMap.beats.front().timeSec)
    {
        const double firstBpm = beatMap.beats.front().localBpm;
        if (firstBpm >= 30.0 && firstBpm <= 300.0)
            return firstBpm;
        return beatMap.averageBpm;
    }

    return beatMap.getBpmAtTime(posSec);
}

bool WingDelayTempoTracker::update(const BeatMap& beatMap,
                                   double posSec,
                                   double playbackSpeed,
                                   const juce::String& noteDivision,
                                   bool forceImmediate,
                                   double& outDelayMs,
                                   double* outEffectiveBpm) noexcept
{
    const double safeSpeed = std::max(0.5, playbackSpeed);
    const double rawBpm = resolveSongBpmAtPosition(beatMap, posSec);
    if (rawBpm < 20.0)
        return false;

    const double effectiveBpm = rawBpm * safeSpeed;
    const double ms = WingCueTrack::calculateDelayMs(effectiveBpm, noteDivision);
    if (ms <= 0.0)
        return false;

    const bool seeked = (lastPosSec >= 0.0)
                     && (posSec + 0.02 < lastPosSec || (posSec - lastPosSec) > 0.45);
    const bool speedChanged = (std::abs(safeSpeed - lastSpeed) >= 0.005);
    const bool immediateTrigger = forceImmediate
                               || (lastSentEffectiveBpm <= 0.0)
                               || (noteDivision != lastSentNoteDivision)
                               || speedChanged
                               || seeked;

    if (immediateTrigger)
    {
        lastPosSec = posSec;
        lastSpeed = safeSpeed;
        lastBeatIndex = beatMap.findBeatIndexAtOrBefore(posSec);
        candidateBpm = 0.0;
        candidateStableBeats = 0;

        if (forceImmediate
            || lastSentEffectiveBpm <= 0.0
            || noteDivision != lastSentNoteDivision
            || std::abs(effectiveBpm - lastSentEffectiveBpm) >= 0.5)
        {
            lastSentEffectiveBpm = effectiveBpm;
            lastSentNoteDivision = noteDivision;
            outDelayMs = ms;
            if (outEffectiveBpm != nullptr)
                *outEffectiveBpm = effectiveBpm;
            return true;
        }
        return false;
    }

    lastPosSec = posSec;
    lastSpeed = safeSpeed;

    const int curBeatIdx = beatMap.findBeatIndexAtOrBefore(posSec);
    if (curBeatIdx == lastBeatIndex)
        return false;
    lastBeatIndex = curBeatIdx;

    constexpr double kTempoChangeThresholdBpm = 2.0;
    if (std::abs(effectiveBpm - lastSentEffectiveBpm) < kTempoChangeThresholdBpm)
    {
        candidateBpm = 0.0;
        candidateStableBeats = 0;
        return false;
    }

    if (candidateStableBeats > 0 && std::abs(effectiveBpm - candidateBpm) <= 2.5)
    {
        ++candidateStableBeats;
        candidateBpm = 0.5 * (candidateBpm + effectiveBpm);
    }
    else
    {
        candidateBpm = effectiveBpm;
        candidateStableBeats = 1;
    }

    if (candidateStableBeats >= 2)
    {
        lastSentEffectiveBpm = effectiveBpm;
        lastSentNoteDivision = noteDivision;
        candidateBpm = 0.0;
        candidateStableBeats = 0;
        outDelayMs = ms;
        if (outEffectiveBpm != nullptr)
            *outEffectiveBpm = effectiveBpm;
        return true;
    }

    return false;
}

} // namespace stage
