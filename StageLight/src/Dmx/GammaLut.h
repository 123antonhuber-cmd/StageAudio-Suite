#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace stagelight::dmx
{

class GammaLut
{
public:
    explicit GammaLut(double gamma = 2.2)
    {
        setGamma(gamma);
    }

    void setGamma(double gamma) noexcept
    {
        gamma_ = std::clamp(gamma, 0.5, 4.0);
        for (size_t i = 0; i < lut_.size(); ++i)
        {
            const double normalized = static_cast<double>(i) / 255.0;
            const double corrected = std::pow(normalized, gamma_) * 255.0;
            const long rounded = std::lround(corrected);
            lut_[i] = static_cast<uint8_t>(std::clamp<long>(rounded, 0, 255));
        }
    }

    double gamma() const noexcept { return gamma_; }

    uint8_t applyByte(uint8_t input, bool enabled = true) const noexcept
    {
        return enabled ? lut_[input] : input;
    }

    uint8_t applyNormalized(double value01, bool enabled = true) const noexcept
    {
        const double clamped = std::clamp(value01, 0.0, 1.0);
        const double curved = enabled ? std::pow(clamped, gamma_) : clamped;
        const long rounded = std::lround(curved * 255.0);
        return static_cast<uint8_t>(std::clamp<long>(rounded, 0, 255));
    }

    const std::array<uint8_t, 256>& table() const noexcept { return lut_; }

private:
    double gamma_ { 2.2 };
    std::array<uint8_t, 256> lut_ {};
};

} // namespace stagelight::dmx
