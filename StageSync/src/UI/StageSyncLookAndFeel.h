#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stagesync
{

namespace Colours
{
    inline const juce::Colour bgMain       { 0xff0c1017 };
    inline const juce::Colour bgPanel      { 0xff141b26 };
    inline const juce::Colour bgCard       { 0xff1b2433 };
    inline const juce::Colour bgCardHover  { 0xff222d40 };
    inline const juce::Colour bgInput      { 0xff0f1622 };
    inline const juce::Colour border       { 0xff2c3a4f };
    inline const juce::Colour textPrimary  { 0xfff1f5f9 };
    inline const juce::Colour textMuted    { 0xff94a3b8 };
    inline const juce::Colour accentCyan   { 0xff38bdf8 };
    inline const juce::Colour startGreen   { 0xff10b981 };
    inline const juce::Colour startBtnBg   { 0xff0c3629 };
    inline const juce::Colour startBtnText { 0xffdcfce7 };
    inline const juce::Colour stopRed      { 0xffef4444 };
    inline const juce::Colour stopBtnBg    { 0xff3b141a };
    inline const juce::Colour stopBtnText  { 0xfffee2e2 };
    inline const juce::Colour warningAmber { 0xfff59e0b };
    inline const juce::Colour offlineSlate { 0xff64748b };
}

class StageSyncLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StageSyncLookAndFeel();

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

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    void drawTableHeaderBackground(juce::Graphics& g,
                                   juce::TableHeaderComponent& header) override;

    void drawTableHeaderColumn(juce::Graphics& g,
                               juce::TableHeaderComponent& header,
                               const juce::String& columnName,
                               int columnId,
                               int width,
                               int height,
                               bool isMouseOver,
                               bool isMouseDown,
                               int columnFlags) override;
};

} // namespace stagesync
