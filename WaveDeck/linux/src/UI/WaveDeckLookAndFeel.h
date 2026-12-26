#pragma once

#include "Core/ThemePalette.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace wavedeck
{

enum class VectorIcon
{
    Play,
    Pause,
    Stop,
    Prev,
    Next,
    Crossfade,
    FadeOut,
    Mic,
    Sun,
    MusicNote,
    Refresh,
    Shuffle,
    Repeat,
    Mute,
    Speaker,
    Undock,
    Dock,
    FolderUp,
    Gear,
    Flag,
    Sliders
};

void drawVectorIcon(juce::Graphics& g,
                    VectorIcon icon,
                    juce::Rectangle<float> area,
                    juce::Colour colour,
                    float strokeWidth = 1.8f);

class WaveDeckLookAndFeel : public juce::LookAndFeel_V4
{
public:
    WaveDeckLookAndFeel();
    void applyTheme(const ThemeDefinition& theme);
    const ThemeDefinition& getTheme() const noexcept { return theme_; }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override;

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawScrollbar(juce::Graphics& g, juce::ScrollBar& scrollbar,
                       int x, int y, int width, int height,
                       bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                       bool isMouseOver, bool isMouseDown) override;

private:
    ThemeDefinition theme_;
};

// Crisp custom button displaying a vector icon + title + optional subtitle
class HeroIconButton : public juce::Button
{
public:
    HeroIconButton(const juce::String& name, VectorIcon icon);

    void setLabels(const juce::String& title, const juce::String& subtitle = {});
    void setIcon(VectorIcon icon);
    void setStyleColours(juce::Colour bg, juce::Colour border, juce::Colour iconCol, juce::Colour textCol, juce::Colour subCol);
    void setNeonGlow(bool glow) noexcept { neonGlow_ = glow; repaint(); }
    void setActiveState(bool active) noexcept { activeState_ = active; repaint(); }
    void setCompactHorizontal(bool horizontal) noexcept { horizontal_ = horizontal; repaint(); }

    void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

private:
    VectorIcon icon_;
    juce::String title_;
    juce::String subtitle_;
    juce::Colour bg_{ 0xff143858 };
    juce::Colour border_{ 0xff38bdf8 };
    juce::Colour iconCol_{ 0xff38bdf8 };
    juce::Colour textCol_{ 0xfff8fafc };
    juce::Colour subCol_{ 0xff94a3b8 };
    bool neonGlow_ = false;
    bool activeState_ = false;
    bool horizontal_ = false;
};

} // namespace wavedeck
