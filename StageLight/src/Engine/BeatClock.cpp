#include "Engine/BeatClock.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace stagelight::engine
{

namespace
{

constexpr double kTapTimeoutSec = 2.5;
constexpr double kFreewheelTimeoutSec = 2.5;
constexpr double kPulseDecaySec = 0.15;

} // namespace

void BeatClock::setBpm(double bpm, const std::string& source) noexcept
{
    bpm_ = std::clamp(bpm, 30.0, 260.0);
    if (!source.empty())
        source_ = source;
}

void BeatClock::tap(double nowSec) noexcept
{
    if (nowSec - lastTapSec_ > kTapTimeoutSec)
    {
        tapIntervals_.clear();
        tapCount_ = 1;
        lastTapSec_ = nowSec;
        beatPulse_ = 1.0;
        return;
    }

    const double dt = nowSec - lastTapSec_;
    if (dt >= 0.23 && dt <= 2.0)
    {
        tapIntervals_.push_back(dt);
        if (tapIntervals_.size() > 5)
            tapIntervals_.erase(tapIntervals_.begin());

        const double sum = std::accumulate(tapIntervals_.begin(), tapIntervals_.end(), 0.0);
        const double avgDt = sum / static_cast<double>(tapIntervals_.size());
        if (avgDt > 0.0)
            bpm_ = std::clamp(60.0 / avgDt, 30.0, 260.0);

        source_ = "tap";
        freewheel_ = true;
        ++tapCount_;
        lastTapSec_ = nowSec;

        // Align beat phase to nearest beat grid so patterns stay locked to tap feel.
        const double snapped = std::round(beatPhase_);
        beatPhase_ = std::max(0.0, snapped);
        const int64_t totalBeats = static_cast<int64_t>(std::floor(beatPhase_));
        beatInBar_ = static_cast<int>(totalBeats % 4) + 1;
        barIndex_ = static_cast<uint64_t>(totalBeats / 4);
        beatPulse_ = 1.0;
    }
}

void BeatClock::resetToBeatOne() noexcept
{
    const double barBoundary = std::floor(beatPhase_ / 4.0) * 4.0;
    beatPhase_ = std::max(0.0, barBoundary);
    beatInBar_ = 1;
    barIndex_ = static_cast<uint64_t>(std::floor(beatPhase_ / 4.0));
    beatPulse_ = 1.0;
}

void BeatClock::onExternalBeat(double bpm, int beatInBar, const std::string& sourceName) noexcept
{
    bpm_ = std::clamp(bpm, 30.0, 260.0);
    beatInBar_ = std::clamp(beatInBar, 1, 4);
    source_ = sourceName.empty() ? "stageplayer" : sourceName;
    freewheel_ = false;
    sinceExternalSyncSec_ = 0.0;

    if (beatInBar_ == 1 && static_cast<int64_t>(std::floor(beatPhase_)) % 4 != 0)
        ++barIndex_;

    beatPhase_ = static_cast<double>(barIndex_ * 4ULL + static_cast<uint64_t>(beatInBar_ - 1));
    beatPulse_ = 1.0;
}

bool BeatClock::tick(double dtSec) noexcept
{
    const double safeDt = std::max(0.0, dtSec);
    if (safeDt <= 0.0)
        return false;

    bool changed = false;

    const int64_t prevBeat = static_cast<int64_t>(std::floor(beatPhase_));
    beatPhase_ += (bpm_ / 60.0) * safeDt;
    if (beatPhase_ > 1000000.0)
        beatPhase_ = std::fmod(beatPhase_, 16.0);

    const int64_t newBeat = static_cast<int64_t>(std::floor(beatPhase_));
    if (newBeat != prevBeat)
    {
        beatInBar_ = static_cast<int>(newBeat % 4) + 1;
        barIndex_ = static_cast<uint64_t>(newBeat / 4);
        beatPulse_ = 1.0;
        changed = true;
    }
    else if (beatPulse_ > 0.0)
    {
        beatPulse_ = std::max(0.0, beatPulse_ - safeDt / kPulseDecaySec);
        changed = true;
    }

    if (!freewheel_)
    {
        sinceExternalSyncSec_ += safeDt;
        if (sinceExternalSyncSec_ > kFreewheelTimeoutSec)
        {
            freewheel_ = true;
            changed = true;
        }
    }

    return changed;
}

} // namespace stagelight::engine
