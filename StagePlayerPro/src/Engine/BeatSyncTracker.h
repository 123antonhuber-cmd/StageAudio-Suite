#pragma once

#include "BeatMap.h"
#include <memory>
#include <optional>

namespace stage
{

struct BeatSyncPulse
{
    double bpm { 120.0 };
    int beatInBar { 1 };
    int barIndex { 0 };
    int leadMs { 15 };
    int beatIndex { 0 };
};

/**
 * Deterministischer Beat-Tracker für Echtzeit-Wiedergabe (außerhalb des Audio-Threads):
 * - berücksichtigt konfigurierbaren Latenzvorlauf (leadMs) und Abspielrate (playbackSpeed)
 * - erkennt Song-Start, Seek-Sprünge (Vor-/Zurückspulen) und Einstieg mitten im Song
 * - gibt pro überschrittenem Beat genau einen BeatSyncPulse aus
 */
class BeatSyncTracker
{
public:
    void setBeatMap(std::shared_ptr<const BeatMap> map);
    std::shared_ptr<const BeatMap> getBeatMap() const noexcept { return beatMap; }
    void reset();

    std::optional<BeatSyncPulse> poll(bool isPlaying,
                                      double songPosSec,
                                      double playbackSpeed,
                                      int leadMs);

private:
    std::shared_ptr<const BeatMap> beatMap;
    bool wasPlaying { false };
    double lastPosSec { 0.0 };
    int nextBeatIndex { 0 };
};

} // namespace stage
