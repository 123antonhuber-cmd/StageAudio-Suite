#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace stagelight::engine
{

class BeatClock
{
public:
    void setBpm(double bpm, const std::string& source = "standalone") noexcept;
    void tap(double nowSec) noexcept;
    void resetToBeatOne() noexcept;
    void onExternalBeat(double bpm, int beatInBar, const std::string& sourceName) noexcept;

    // Advances beat phase and pulse decay. Returns true if beat crossed or pulse/freewheel changed.
    bool tick(double dtSec) noexcept;

    double bpm() const noexcept { return bpm_; }
    double beatPhase() const noexcept { return beatPhase_; }
    int beatInBar() const noexcept { return beatInBar_; }
    uint64_t barIndex() const noexcept { return barIndex_; }
    double beatPulse() const noexcept { return beatPulse_; }
    const std::string& source() const noexcept { return source_; }
    bool isFreewheel() const noexcept { return freewheel_; }
    int tapCount() const noexcept { return tapCount_; }

private:
    double bpm_ { 120.0 };
    double beatPhase_ { 0.0 };
    int beatInBar_ { 1 };
    uint64_t barIndex_ { 0 };
    double beatPulse_ { 0.0 };
    std::string source_ { "standalone" };
    bool freewheel_ { true };
    double sinceExternalSyncSec_ { 10.0 };

    double lastTapSec_ { -100.0 };
    std::vector<double> tapIntervals_;
    int tapCount_ { 0 };
};

} // namespace stagelight::engine
