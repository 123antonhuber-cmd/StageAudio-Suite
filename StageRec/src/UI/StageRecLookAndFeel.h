#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stagerec
{

namespace StageRecColours
{
    inline const juce::Colour bgMain       { 0xff0d111a };
    inline const juce::Colour bgPanel      { 0xff141a26 };
    inline const juce::Colour bgCard       { 0xff1b2434 };
    inline const juce::Colour bgRowAlt     { 0xff171f2e };
    inline const juce::Colour border       { 0xff2b374d };
    inline const juce::Colour textPrimary  { 0xfff1f5f9 };
    inline const juce::Colour textMuted    { 0xff94a3b8 };
    inline const juce::Colour recRed       { 0xffef4444 };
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
};

} // namespace stagerec
