#pragma once

#include "StageLookAndFeel.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>

namespace stage
{

class LevelMeterComponent : public juce::Component
{
public:
    explicit LevelMeterComponent(bool stereoMode = true)
        : isStereo(stereoMode)
    {
        setOpaque(false);
    }

    void pushLevels(float linearLeft, float linearRight) noexcept
    {
        // Sanfter Ballistik-Abfall für 60 Hz UI-Refresh
        constexpr float decay = 0.84f;
        levelL = std::max(linearLeft, levelL * decay);
        levelR = std::max(linearRight, levelR * decay);

        if (linearLeft >= holdL)
        {
            holdL = linearLeft;
            holdFramesL = 35;
        }
        else if (--holdFramesL <= 0)
        {
            holdL *= 0.92f;
        }

        if (linearRight >= holdR)
        {
            holdR = linearRight;
            holdFramesR = 35;
        }
        else if (--holdFramesR <= 0)
        {
            holdR *= 0.92f;
        }

        repaint();
    }

    void reset() noexcept
    {
        levelL = levelR = holdL = holdR = 0.0f;
        repaint();
    }

    float getLevelL() const noexcept { return levelL; }
    float getLevelR() const noexcept { return levelR; }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        if (isStereo)
        {
            const float gap = 3.0f;
            const float barH = (bounds.getHeight() - gap) * 0.5f;
            drawSingleBar(g, bounds.removeFromTop(barH), levelL, holdL);
            bounds.removeFromTop(gap);
            drawSingleBar(g, bounds, levelR, holdR);
        }
        else
        {
            const float barH = std::min(14.0f, bounds.getHeight());
            drawSingleBar(g, bounds.withSizeKeepingCentre(bounds.getWidth(), barH), levelL, holdL);
        }
    }

private:
    static float linearToNormDb(float linear) noexcept
    {
        if (linear <= 0.0001f)
            return 0.0f;
        const float db = juce::Decibels::gainToDecibels(linear, -60.0f);
        return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    }

    static void drawSingleBar(juce::Graphics& g, juce::Rectangle<float> rect, float level, float hold)
    {
        g.setColour(juce::Colour(0xff0b0f17));
        g.fillRoundedRectangle(rect, 3.0f);

        g.setColour(StageColours::border.withAlpha(0.6f));
        g.drawRoundedRectangle(rect, 3.0f, 1.0f);

        auto inner = rect.reduced(1.5f);
        const float norm = linearToNormDb(level);
        if (norm > 0.002f)
        {
            const float fillW = inner.getWidth() * norm;
            auto fillRect = inner.withWidth(fillW);

            juce::Colour barCol = StageColours::startGreen;
            if (norm > 0.95f)
                barCol = StageColours::stopRed;
            else if (norm > 0.78f)
                barCol = StageColours::warningAmber;

            g.setColour(barCol);
            g.fillRoundedRectangle(fillRect, 2.0f);
        }

        const float holdNorm = linearToNormDb(hold);
        if (holdNorm > 0.02f)
        {
            const float hx = inner.getX() + inner.getWidth() * holdNorm;
            g.setColour(holdNorm > 0.97f ? StageColours::stopRed : StageColours::textPrimary.withAlpha(0.85f));
            g.fillRect(juce::Rectangle<float>(hx - 1.0f, inner.getY(), 2.0f, inner.getHeight()));
        }
    }

    bool isStereo { true };
    float levelL { 0.0f };
    float levelR { 0.0f };
    float holdL { 0.0f };
    float holdR { 0.0f };
    int holdFramesL { 0 };
    int holdFramesR { 0 };
};

} // namespace stage
