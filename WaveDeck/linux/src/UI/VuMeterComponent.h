#pragma once

#include "Core/ThemePalette.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace wavedeck
{

class VuMeterComponent : public juce::Component
{
public:
    void setTheme(const ThemeDefinition& theme) { theme_ = theme; repaint(); }

    void updateLevels(float left, float right)
    {
        const float clampedL = juce::jlimit(0.0f, 1.0f, left);
        const float clampedR = juce::jlimit(0.0f, 1.0f, right);
        levelL_ = clampedL > levelL_ ? clampedL : levelL_ * 0.80f;
        levelR_ = clampedR > levelR_ ? clampedR : levelR_ * 0.80f;
        holdL_ = clampedL >= holdL_ ? clampedL : juce::jmax(0.0f, holdL_ - 0.025f);
        holdR_ = clampedR >= holdR_ ? clampedR : juce::jmax(0.0f, holdR_ - 0.025f);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour(theme_.getBgInset());
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(theme_.getBorder());
        g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.0f);

        const float pad = 3.0f;
        const float barH = (r.getHeight() - pad * 3.0f) * 0.5f;
        drawBar(g, { r.getX() + pad, r.getY() + pad, r.getWidth() - pad * 2.0f, barH }, levelL_, holdL_);
        drawBar(g, { r.getX() + pad, r.getY() + pad * 2.0f + barH, r.getWidth() - pad * 2.0f, barH }, levelR_, holdR_);
    }

private:
    static void drawBar(juce::Graphics& g, juce::Rectangle<float> area, float level, float hold)
    {
        g.setColour(juce::Colour(0xff131a26));
        g.fillRoundedRectangle(area, 1.5f);

        const float w = area.getWidth() * level;
        if (w > 1.0f)
        {
            juce::ColourGradient grad(juce::Colour(0xff22c55e), area.getX(), area.getY(),
                                      juce::Colour(0xfff43f5e), area.getRight(), area.getY(), false);
            grad.addColour(0.68, juce::Colour(0xff4ade80));
            grad.addColour(0.84, juce::Colour(0xfffbbf24));
            g.setGradientFill(grad);
            g.fillRoundedRectangle(area.getX(), area.getY(), w, area.getHeight(), 1.5f);
        }

        if (hold > 0.02f)
        {
            const float hx = area.getX() + area.getWidth() * hold - 1.5f;
            g.setColour(hold > 0.9f ? juce::Colour(0xfffb7185) : juce::Colours::white.withAlpha(0.85f));
            g.fillRect(hx, area.getY(), 2.0f, area.getHeight());
        }
    }

    ThemeDefinition theme_ = findThemeByKey("Cyan");
    float levelL_ = 0.0f;
    float levelR_ = 0.0f;
    float holdL_ = 0.0f;
    float holdR_ = 0.0f;
};

} // namespace wavedeck
