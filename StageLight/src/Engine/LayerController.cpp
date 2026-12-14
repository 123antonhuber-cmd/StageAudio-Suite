#include "Engine/LayerController.h"

#include <algorithm>
#include <cmath>

namespace stagelight::engine
{

namespace
{

constexpr double kAnnounceRampMs = 800.0;
constexpr double kBlinderReleaseMs = 180.0;

double clamp01(double v) noexcept
{
    return std::clamp(v, 0.0, 1.0);
}

} // namespace

void LayerController::initialize(
    const dmx::AutoStartConfig& autoStartCfg,
    const std::vector<dmx::FixtureConfig>& fixtures,
    std::vector<dmx::FixtureState>& outBaseStates)
{
    triggers_ = LiveTriggerState{};
    announceBlend_ = 0.0;
    blinderBlend_ = 0.0;
    softBlackoutGain_ = 1.0;

    triggerAutoStartLook(autoStartCfg, fixtures, outBaseStates);
}

void LayerController::triggerAutoStartLook(
    const dmx::AutoStartConfig& autoStartCfg,
    const std::vector<dmx::FixtureConfig>& fixtures,
    std::vector<dmx::FixtureState>& outBaseStates)
{
    outBaseStates.assign(fixtures.size(), dmx::FixtureState{});
    autoStartFadeMs_ = std::clamp(autoStartCfg.fadeInMs, 100, 10000);

    if (!autoStartCfg.enabled)
    {
        autoStartGain_ = 1.0;
        return;
    }

    for (size_t i = 0; i < fixtures.size(); ++i)
    {
        auto& st = outBaseStates[i];
        if (fixtures[i].layer == dmx::FixtureLayer::Front)
        {
            st.cw = autoStartCfg.frontCw;
            st.ww = autoStartCfg.frontWw;
            st.amber = autoStartCfg.frontAmber;
            st.dimmer = autoStartCfg.frontDimmer;
        }
        else
        {
            st.r = autoStartCfg.backlightR;
            st.g = autoStartCfg.backlightG;
            st.b = autoStartCfg.backlightB;
            st.dimmer = autoStartCfg.backlightDimmer;
            st.strobe = 0.0;
        }
    }

    autoStartGain_ = 0.0;
}

void LayerController::setTriggerConfig(const dmx::LiveTriggerConfig& cfg) noexcept
{
    triggerCfg_ = cfg;
    triggerCfg_.announceFrontCw = clamp01(triggerCfg_.announceFrontCw);
    triggerCfg_.announceFrontWw = clamp01(triggerCfg_.announceFrontWw);
    triggerCfg_.announceFrontAmber = clamp01(triggerCfg_.announceFrontAmber);
    triggerCfg_.announceFrontMinDimmer = clamp01(triggerCfg_.announceFrontMinDimmer);
    triggerCfg_.announceBackR = clamp01(triggerCfg_.announceBackR);
    triggerCfg_.announceBackG = clamp01(triggerCfg_.announceBackG);
    triggerCfg_.announceBackB = clamp01(triggerCfg_.announceBackB);
    triggerCfg_.announceBackDimmer = clamp01(triggerCfg_.announceBackDimmer);
    triggerCfg_.announceRampMs = std::clamp(triggerCfg_.announceRampMs, 50, 10000);
    triggerCfg_.blinderR = clamp01(triggerCfg_.blinderR);
    triggerCfg_.blinderG = clamp01(triggerCfg_.blinderG);
    triggerCfg_.blinderB = clamp01(triggerCfg_.blinderB);
    triggerCfg_.blinderDimmer = clamp01(triggerCfg_.blinderDimmer);
    triggerCfg_.blinderReleaseMs = std::clamp(triggerCfg_.blinderReleaseMs, 20, 5000);
    triggerCfg_.softBlackoutRampMs = std::clamp(triggerCfg_.softBlackoutRampMs, 100, 10000);
    triggers_.softBlackoutRampMs = triggerCfg_.softBlackoutRampMs;
}

void LayerController::setAnnounce(bool enabled) noexcept
{
    triggers_.announce = enabled;
}

void LayerController::setBlinder(bool enabled) noexcept
{
    triggers_.blinder = enabled;
    if (enabled)
        blinderBlend_ = 1.0; // Instant attack on press
}

void LayerController::setBacklightBlackout(bool enabled) noexcept
{
    triggers_.backlightBlackout = enabled;
}

void LayerController::setSoftBlackout(bool enabled) noexcept
{
    triggers_.softBlackout = enabled;
}

void LayerController::setSoftBlackoutRampMs(int rampMs) noexcept
{
    triggers_.softBlackoutRampMs = std::clamp(rampMs, 100, 10000);
}

void LayerController::setHardBlackout(bool enabled) noexcept
{
    triggers_.hardBlackout = enabled;
}

void LayerController::releaseMomentary() noexcept
{
    triggers_.blinder = false;
}

bool LayerController::moveTowards(double& value, double target, double maxDelta) noexcept
{
    if (std::abs(value - target) <= 1e-6)
    {
        if (value == target)
            return false;
        value = target;
        return true;
    }
    if (value < target)
        value = std::min(target, value + maxDelta);
    else
        value = std::max(target, value - maxDelta);
    return true;
}

double LayerController::lerp(double a, double b, double t) noexcept
{
    const double ct = clamp01(t);
    return a + (b - a) * ct;
}

bool LayerController::tick(double dtSec) noexcept
{
    const double dtMs = std::max(0.0, dtSec) * 1000.0;
    if (dtMs <= 0.0)
        return false;

    bool changed = false;

    if (moveTowards(autoStartGain_, 1.0, dtMs / static_cast<double>(autoStartFadeMs_)))
        changed = true;

    const double announceRamp = static_cast<double>(std::clamp(triggerCfg_.announceRampMs, 50, 10000));
    const double announceTarget = triggers_.announce ? 1.0 : 0.0;
    if (moveTowards(announceBlend_, announceTarget, dtMs / announceRamp))
        changed = true;

    if (triggers_.blinder)
    {
        if (blinderBlend_ != 1.0)
        {
            blinderBlend_ = 1.0;
            changed = true;
        }
    }
    else
    {
        const double blinderRelease = static_cast<double>(std::clamp(triggerCfg_.blinderReleaseMs, 20, 5000));
        if (moveTowards(blinderBlend_, 0.0, dtMs / blinderRelease))
            changed = true;
    }

    const double softTarget = triggers_.softBlackout ? 0.0 : 1.0;
    if (moveTowards(softBlackoutGain_, softTarget, dtMs / static_cast<double>(triggers_.softBlackoutRampMs)))
        changed = true;

    return changed;
}

void LayerController::evaluate(
    const std::vector<dmx::FixtureState>& baseStates,
    const std::vector<dmx::FixtureConfig>& fixtures,
    double masterBacklight,
    double masterFront,
    std::vector<dmx::FixtureState>& outEffectiveStates,
    double& outEffMasterBacklight,
    double& outEffMasterFront,
    bool& outHardBlackout,
    bool& outBacklightBlackout) const noexcept
{
    const size_t count = std::min(baseStates.size(), fixtures.size());
    outEffectiveStates.resize(count);

    for (size_t i = 0; i < count; ++i)
    {
        dmx::FixtureState st = baseStates[i];

        if (fixtures[i].layer == dmx::FixtureLayer::Front)
        {
            // Ebene A (Frontlicht): nur von Ansage-Boost betroffen, nie von Backlight-Mustern oder Blinder.
            if (announceBlend_ > 0.0)
            {
                st.cw = lerp(st.cw, triggerCfg_.announceFrontCw, announceBlend_);
                st.ww = lerp(st.ww, triggerCfg_.announceFrontWw, announceBlend_);
                st.amber = lerp(st.amber, triggerCfg_.announceFrontAmber, announceBlend_);
                st.dimmer = lerp(st.dimmer, std::max(st.dimmer, triggerCfg_.announceFrontMinDimmer), announceBlend_);
            }
        }
        else
        {
            // Ebene B (Backlight): zuerst Ansage-Daempfung, danach ggf. Momentary Blinder.
            if (announceBlend_ > 0.0)
            {
                st.r = lerp(st.r, triggerCfg_.announceBackR, announceBlend_);
                st.g = lerp(st.g, triggerCfg_.announceBackG, announceBlend_);
                st.b = lerp(st.b, triggerCfg_.announceBackB, announceBlend_);
                st.dimmer = lerp(st.dimmer, triggerCfg_.announceBackDimmer, announceBlend_);
                st.strobe = lerp(st.strobe, 0.0, announceBlend_);
            }
            if (blinderBlend_ > 0.0)
            {
                st.r = lerp(st.r, triggerCfg_.blinderR, blinderBlend_);
                st.g = lerp(st.g, triggerCfg_.blinderG, blinderBlend_);
                st.b = lerp(st.b, triggerCfg_.blinderB, blinderBlend_);
                st.dimmer = lerp(st.dimmer, triggerCfg_.blinderDimmer, blinderBlend_);
                st.strobe = lerp(st.strobe, 0.0, blinderBlend_);
            }
        }

        outEffectiveStates[i] = st;
    }

    const double globalEnv = autoStartGain_ * softBlackoutGain_;
    outHardBlackout = triggers_.hardBlackout;
    outBacklightBlackout = triggers_.backlightBlackout;
    outEffMasterFront = clamp01(masterFront) * globalEnv;
    outEffMasterBacklight = triggers_.backlightBlackout ? 0.0 : (clamp01(masterBacklight) * globalEnv);
}

} // namespace stagelight::engine
