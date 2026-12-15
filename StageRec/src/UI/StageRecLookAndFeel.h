#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stagerec
{

namespace StageRecColours
{
    inline const juce::Colour bgMain       { 0xff121115 };
    inline const juce::Colour bgPanel      { 0xff19181e };
    inline const juce::Colour bgCard       { 0xff222029 };
    inline const juce::Colour bgRowAlt     { 0xff1c1b23 };
    inline const juce::Colour bgLcd        { 0xff0b0a0e };
    inline const juce::Colour border       { 0xff353240 };
    inline const juce::Colour textPrimary  { 0xfff3f4f6 };
    inline const juce::Colour textMuted    { 0xff9ca3af };
    inline const juce::Colour recRed       { 0xffef4444 };
    inline const juce::Colour recCoral     { 0xfff87171 };
    inline const juce::Colour liveGreen    { 0xff10b981 };
    inline const juce::Colour vscAmber     { 0xfff59e0b };
    inline const juce::Colour accentCyan   { 0xff38bdf8 };
    inline const juce::Colour meterGreen   { 0xff22c55e };
    inline const juce::Colour meterYellow  { 0xffeab308 };
    inline const juce::Colour meterRed     { 0xffef4444 };
}

class StageRecLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StageRecLookAndFeel();
    static void installGermanTranslations();

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g,
                      int width,
                      int height,
                      bool isButtonDown,
                      int buttonX,
                      int buttonY,
                      int buttonW,
                      int buttonH,
                      juce::ComboBox& box) override;
};

} // namespace stagerec
