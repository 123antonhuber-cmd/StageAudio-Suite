#pragma once

#include "LightCueTrack.h"
#include <memory>
#include <optional>

namespace stage
{

/**
 * Deterministischer Scheduler für zeitgestempelte Licht-Cues (lights.json):
 * - berücksichtigt Latenzvorlauf (leadMs) und Time-Stretch-Abspielrate
 * - unterstützt Sofort-Rekonstruktion beim Start oder Seek mitten im Song
 */
class LightCueScheduler
{
public:
    void setLightCueTrack(std::shared_ptr<const LightCueTrack> track);
    std::shared_ptr<const LightCueTrack> getLightCueTrack() const noexcept { return trackPtr; }
    void reset();

    std::optional<LightCue> poll(bool isPlaying,
                                 double songPosSec,
                                 double playbackSpeed,
                                 int leadMs);

    std::optional<LightCue> findCueForPosition(double songPosSec) const;

private:
    std::shared_ptr<const LightCueTrack> trackPtr;
    bool wasPlaying { false };
    double lastPosSec { 0.0 };
    int nextCueIndex { 0 };
};

} // namespace stage
