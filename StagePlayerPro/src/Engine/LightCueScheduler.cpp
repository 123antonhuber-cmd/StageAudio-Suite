#include "LightCueScheduler.h"
#include <algorithm>

namespace stage
{

void LightCueScheduler::setLightCueTrack(std::shared_ptr<const LightCueTrack> track)
{
    trackPtr = std::move(track);
    reset();
}

void LightCueScheduler::reset()
{
    wasPlaying = false;
    lastPosSec = 0.0;
    nextCueIndex = 0;
}

std::optional<LightCue> LightCueScheduler::poll(bool isPlaying,
                                                double songPosSec,
                                                double playbackSpeed,
                                                int leadMs)
{
    if (!isPlaying || trackPtr == nullptr || trackPtr->isEmpty())
    {
        wasPlaying = false;
        lastPosSec = songPosSec;
        return std::nullopt;
    }

    const double speed = std::clamp(playbackSpeed, 0.5, 1.5);
    const int clampedLead = std::clamp(leadMs, 0, 60);
    const double lookaheadSec = std::max(0.0, songPosSec) + (static_cast<double>(clampedLead) / 1000.0) * speed;

    const bool startedNow = !wasPlaying;
    const bool seekJump = wasPlaying && (songPosSec < lastPosSec - 0.04 || songPosSec > lastPosSec + 0.35);

    wasPlaying = true;
    lastPosSec = songPosSec;

    if (startedNow || seekJump)
    {
        const int idx = trackPtr->findCueIndexAtOrBefore(lookaheadSec);
        if (idx >= 0 && static_cast<size_t>(idx) < trackPtr->cues.size())
        {
            nextCueIndex = idx + 1;
            return trackPtr->cues[static_cast<size_t>(idx)];
        }
        nextCueIndex = 0;
        return std::nullopt;
    }

    int lastCrossed = -1;
    const int total = static_cast<int>(trackPtr->cues.size());
    while (nextCueIndex < total && lookaheadSec >= trackPtr->cues[static_cast<size_t>(nextCueIndex)].timeSec)
    {
        lastCrossed = nextCueIndex;
        ++nextCueIndex;
    }

    if (lastCrossed >= 0)
        return trackPtr->cues[static_cast<size_t>(lastCrossed)];

    return std::nullopt;
}

std::optional<LightCue> LightCueScheduler::findCueForPosition(double songPosSec) const
{
    if (trackPtr == nullptr || trackPtr->isEmpty())
        return std::nullopt;

    const int idx = trackPtr->findCueIndexAtOrBefore(std::max(0.0, songPosSec));
    if (idx >= 0 && static_cast<size_t>(idx) < trackPtr->cues.size())
        return trackPtr->cues[static_cast<size_t>(idx)];
    return std::nullopt;
}

} // namespace stage
