#pragma once

#include "Dmx/PatchModel.h"

#include <vector>

namespace stagelight::engine
{

struct LiveTriggerState
{
    bool announce { false };
    bool blinder { false };
    bool backlightBlackout { false };
    bool softBlackout { false };
    bool hardBlackout { false };
    int softBlackoutRampMs { 1500 };
};

class LayerController
{
public:
    void initialize(
        const dmx::AutoStartConfig& autoStartCfg,
        const std::vector<dmx::FixtureConfig>& fixtures,
        std::vector<dmx::FixtureState>& outBaseStates);

    void triggerAutoStartLook(
        const dmx::AutoStartConfig& autoStartCfg,
        const std::vector<dmx::FixtureConfig>& fixtures,
        std::vector<dmx::FixtureState>& outBaseStates);

    void setTriggerConfig(const dmx::LiveTriggerConfig& cfg) noexcept;
    const dmx::LiveTriggerConfig& triggerConfig() const noexcept { return triggerCfg_; }

    void setAnnounce(bool enabled) noexcept;
    void setBlinder(bool enabled) noexcept;
    void setBacklightBlackout(bool enabled) noexcept;
    void setSoftBlackout(bool enabled) noexcept;
    void setSoftBlackoutRampMs(int rampMs) noexcept;
    void setHardBlackout(bool enabled) noexcept;
    void releaseMomentary() noexcept;

    // Advances ramps by dtSec. Returns true if any blend/gain changed.
    bool tick(double dtSec) noexcept;

    void evaluate(
        const std::vector<dmx::FixtureState>& baseStates,
        const std::vector<dmx::FixtureConfig>& fixtures,
        double masterBacklight,
        double masterFront,
        std::vector<dmx::FixtureState>& outEffectiveStates,
        double& outEffMasterBacklight,
        double& outEffMasterFront,
        bool& outHardBlackout,
        bool& outBacklightBlackout) const noexcept;

    const LiveTriggerState& triggers() const noexcept { return triggers_; }
    double announceBlend() const noexcept { return announceBlend_; }
    double blinderBlend() const noexcept { return blinderBlend_; }
    double softBlackoutGain() const noexcept { return softBlackoutGain_; }
    double autoStartGain() const noexcept { return autoStartGain_; }

private:
    static bool moveTowards(double& value, double target, double maxDelta) noexcept;
    static double lerp(double a, double b, double t) noexcept;

    LiveTriggerState triggers_;
    dmx::LiveTriggerConfig triggerCfg_;
    int autoStartFadeMs_ { 1500 };

    double autoStartGain_ { 1.0 };
    double announceBlend_ { 0.0 };
    double blinderBlend_ { 0.0 };
    double softBlackoutGain_ { 1.0 };
};

} // namespace stagelight::engine
