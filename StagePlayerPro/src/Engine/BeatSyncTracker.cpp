#include "BeatSyncTracker.h"
#include <algorithm>
#include <cmath>

namespace stage
{

void BeatSyncTracker::setBeatMap(std::shared_ptr<const BeatMap> map)
{
    beatMap = std::move(map);
    reset();
}

void BeatSyncTracker::reset()
{
    wasPlaying = false;
    lastPosSec = 0.0;
    nextBeatIndex = 0;
}

std::optional<BeatSyncPulse> BeatSyncTracker::poll(bool isPlaying,
                                                   double songPosSec,
                                                   double playbackSpeed,
                                                   int leadMs)
{
    if (!isPlaying || beatMap == nullptr || !beatMap->isValid())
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
        const int idx = beatMap->findBeatIndexAtOrBefore(lookaheadSec);
        if (idx >= 0 && static_cast<size_t>(idx) < beatMap->beats.size())
        {
            nextBeatIndex = idx + 1;
            const auto& bm = beatMap->beats[static_cast<size_t>(idx)];
            BeatSyncPulse pulse;
            pulse.bpm = std::clamp(bm.localBpm * speed, 30.0, 300.0);
            pulse.beatInBar = bm.beatInBar;
            pulse.barIndex = bm.barIndex;
            pulse.leadMs = clampedLead;
            pulse.beatIndex = idx;
            return pulse;
        }

        nextBeatIndex = 0;
        return std::nullopt;
    }

    int lastCrossed = -1;
    const int total = static_cast<int>(beatMap->beats.size());
    while (nextBeatIndex < total && lookaheadSec >= beatMap->beats[static_cast<size_t>(nextBeatIndex)].timeSec)
    {
        lastCrossed = nextBeatIndex;
        ++nextBeatIndex;
    }

    if (lastCrossed >= 0)
    {
        const auto& bm = beatMap->beats[static_cast<size_t>(lastCrossed)];
        BeatSyncPulse pulse;
        pulse.bpm = std::clamp(bm.localBpm * speed, 30.0, 300.0);
        pulse.beatInBar = bm.beatInBar;
        pulse.barIndex = bm.barIndex;
        pulse.leadMs = clampedLead;
        pulse.beatIndex = lastCrossed;
        return pulse;
    }

    return std::nullopt;
}

} // namespace stage
