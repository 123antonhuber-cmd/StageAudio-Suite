#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace stage
{

enum class StageTheme : int
{
    LightSidebar = 0, // Dunkle Bühne + klar abgesetzte helle Playlist-/Bibliotheks-Sektion (Standard)
    ContrastDark = 1, // Dunkle Bühne + mittelhell abgesetzte Schiefer-Sidebar
    OledNight    = 2, // Tiefschwarz (OLED / dunkle Bühne ohne Blendung)
    StudioLight  = 3  // Komplett helles Tageslicht-/Proberaum-Design
};

namespace StageColours
{
    inline StageTheme activeTheme { StageTheme::LightSidebar };

    inline juce::Colour bgMain       { 0xff0c1017 };
    inline juce::Colour bgPanel      { 0xff141b26 };
    inline juce::Colour bgCard       { 0xff1b2433 };
    inline juce::Colour bgCardHover  { 0xff222d40 };
    inline juce::Colour border       { 0xff2c3a4f };
    inline juce::Colour textPrimary  { 0xfff1f5f9 };
    inline juce::Colour textMuted    { 0xff94a3b8 };
    inline juce::Colour accentCyan   { 0xff38bdf8 };
    inline juce::Colour startGreen   { 0xff10b981 };
    inline juce::Colour stopRed      { 0xffef4444 };
    inline juce::Colour muteActive   { 0xffef4444 };
    inline juce::Colour soloActive   { 0xffeab308 };
    inline juce::Colour warningAmber { 0xfff59e0b };

    // Abgesetzte Hero-Karte (Song-Anzeige + START/STOPP)
    inline juce::Colour heroBgTop    { 0xff1b263b };
    inline juce::Colour heroBgBottom { 0xff111927 };
    inline juce::Colour heroBadgeBg  { 0xff0b1220 };
    inline juce::Colour startBtnBg   { 0xff0c2f24 };
    inline juce::Colour startBtnText { 0xffdcfce7 };
    inline juce::Colour stopBtnBg    { 0xff311217 };
    inline juce::Colour stopBtnText  { 0xfffee2e2 };

    // Eigene Farbpalette für die Playlist-/Bibliotheks-Seitenleiste
    inline juce::Colour sidebarPanel     { 0xffe4eaf2 };
    inline juce::Colour sidebarListBg    { 0xfff4f7fb };
    inline juce::Colour sidebarRowAlt    { 0xffe8eef6 };
    inline juce::Colour sidebarBorder    { 0xffb7c5d7 };
    inline juce::Colour sidebarText      { 0xff0f172a };
    inline juce::Colour sidebarTextMuted { 0xff475569 };
    inline juce::Colour sidebarNumber    { 0xff0369a1 };
    inline juce::Colour sidebarControlBg { 0xffffffff };
    inline juce::Colour sidebarButtonBg  { 0xffd5dfec };
    inline bool sidebarIsLight           { true };

    void applyThemePalette(StageTheme theme);
    juce::String getThemeDisplayName(StageTheme theme);
}

class StageLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StageLookAndFeel();

    void applyTheme(StageTheme theme);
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

    juce::Font getComboBoxFont(juce::ComboBox& box) override;
    juce::Font getTextButtonFont(juce::TextButton& button, int buttonHeight) override;
};

} // namespace stage
