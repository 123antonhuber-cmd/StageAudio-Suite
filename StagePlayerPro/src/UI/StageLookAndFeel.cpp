#include "StageLookAndFeel.h"

namespace stage
{

namespace StageColours
{

juce::String getThemeDisplayName(StageTheme theme)
{
    switch (theme)
    {
        case StageTheme::LightSidebar: return juce::String::fromUTF8("Bühne Dunkel + Helle Playlist (Standard)");
        case StageTheme::ContrastDark: return juce::String::fromUTF8("Bühne Dunkel + Kontrast-Sidebar");
        case StageTheme::OledNight:    return juce::String::fromUTF8("Bühne Nacht (OLED Tiefschwarz)");
        case StageTheme::StudioLight:  return juce::String::fromUTF8("Studio Hell (Tageslicht komplett)");
    }
    return "Standard";
}

void applyThemePalette(StageTheme theme)
{
    activeTheme = theme;

    switch (theme)
    {
        case StageTheme::LightSidebar:
            bgMain       = juce::Colour(0xff0c1017);
            bgPanel      = juce::Colour(0xff141b26);
            bgCard       = juce::Colour(0xff1b2433);
            bgCardHover  = juce::Colour(0xff232f42);
            border       = juce::Colour(0xff2c3a4f);
            textPrimary  = juce::Colour(0xfff1f5f9);
            textMuted    = juce::Colour(0xff94a3b8);
            accentCyan   = juce::Colour(0xff38bdf8);
            startGreen   = juce::Colour(0xff10b981);
            stopRed      = juce::Colour(0xffef4444);
            muteActive   = juce::Colour(0xffef4444);
            soloActive   = juce::Colour(0xffeab308);
            warningAmber = juce::Colour(0xfff59e0b);

            heroBgTop    = juce::Colour(0xff1b263b);
            heroBgBottom = juce::Colour(0xff111927);
            heroBadgeBg  = juce::Colour(0xff0b1220);
            startBtnBg   = juce::Colour(0xff0c3526);
            startBtnText = juce::Colour(0xffecfdf5);
            stopBtnBg    = juce::Colour(0xff3b1218);
            stopBtnText  = juce::Colour(0xfffef2f2);

            // Klar hell abgesetzte Playlist-/Bibliotheks-Seitenleiste
            sidebarPanel     = juce::Colour(0xffe4eaf2);
            sidebarListBg    = juce::Colour(0xfff5f8fc);
            sidebarRowAlt    = juce::Colour(0xffe9eff7);
            sidebarBorder    = juce::Colour(0xffb5c4d7);
            sidebarText      = juce::Colour(0xff0f172a);
            sidebarTextMuted = juce::Colour(0xff475569);
            sidebarNumber    = juce::Colour(0xff0369a1);
            sidebarControlBg = juce::Colour(0xffffffff);
            sidebarButtonBg  = juce::Colour(0xffd4dfed);
            sidebarIsLight   = true;
            break;

        case StageTheme::ContrastDark:
            bgMain       = juce::Colour(0xff0b0f16);
            bgPanel      = juce::Colour(0xff131a25);
            bgCard       = juce::Colour(0xff1a2332);
            bgCardHover  = juce::Colour(0xff232f43);
            border       = juce::Colour(0xff2c3a4f);
            textPrimary  = juce::Colour(0xfff1f5f9);
            textMuted    = juce::Colour(0xff94a3b8);
            accentCyan   = juce::Colour(0xff38bdf8);
            startGreen   = juce::Colour(0xff10b981);
            stopRed      = juce::Colour(0xffef4444);
            muteActive   = juce::Colour(0xffef4444);
            soloActive   = juce::Colour(0xffeab308);
            warningAmber = juce::Colour(0xfff59e0b);

            heroBgTop    = juce::Colour(0xff1c2940);
            heroBgBottom = juce::Colour(0xff111a2a);
            heroBadgeBg  = juce::Colour(0xff0b1220);
            startBtnBg   = juce::Colour(0xff0c3526);
            startBtnText = juce::Colour(0xffecfdf5);
            stopBtnBg    = juce::Colour(0xff3b1218);
            stopBtnText  = juce::Colour(0xfffef2f2);

            // Helleres Schiefer-Blaugrau für die Seitenleiste
            sidebarPanel     = juce::Colour(0xff232f42);
            sidebarListBg    = juce::Colour(0xff1b2536);
            sidebarRowAlt    = juce::Colour(0xff243247);
            sidebarBorder    = juce::Colour(0xff3b4d68);
            sidebarText      = juce::Colour(0xfff8fafc);
            sidebarTextMuted = juce::Colour(0xffcbd5e1);
            sidebarNumber    = juce::Colour(0xff38bdf8);
            sidebarControlBg = juce::Colour(0xff141d2b);
            sidebarButtonBg  = juce::Colour(0xff2c3b52);
            sidebarIsLight   = false;
            break;

        case StageTheme::OledNight:
            bgMain       = juce::Colour(0xff040609);
            bgPanel      = juce::Colour(0xff0a0e15);
            bgCard       = juce::Colour(0xff111722);
            bgCardHover  = juce::Colour(0xff192232);
            border       = juce::Colour(0xff222d40);
            textPrimary  = juce::Colour(0xffe2e8f0);
            textMuted    = juce::Colour(0xff7c8ea6);
            accentCyan   = juce::Colour(0xff38bdf8);
            startGreen   = juce::Colour(0xff10b981);
            stopRed      = juce::Colour(0xffef4444);
            muteActive   = juce::Colour(0xffef4444);
            soloActive   = juce::Colour(0xffeab308);
            warningAmber = juce::Colour(0xfff59e0b);

            heroBgTop    = juce::Colour(0xff121a29);
            heroBgBottom = juce::Colour(0xff090d14);
            heroBadgeBg  = juce::Colour(0xff05080e);
            startBtnBg   = juce::Colour(0xff08281d);
            startBtnText = juce::Colour(0xffd1fae5);
            stopBtnBg    = juce::Colour(0xff2d0d12);
            stopBtnText  = juce::Colour(0xfffee2e2);

            sidebarPanel     = juce::Colour(0xff0f1520);
            sidebarListBg    = juce::Colour(0xff080c12);
            sidebarRowAlt    = juce::Colour(0xff101622);
            sidebarBorder    = juce::Colour(0xff263348);
            sidebarText      = juce::Colour(0xffe2e8f0);
            sidebarTextMuted = juce::Colour(0xff8496ad);
            sidebarNumber    = juce::Colour(0xff38bdf8);
            sidebarControlBg = juce::Colour(0xff070a0f);
            sidebarButtonBg  = juce::Colour(0xff161f2e);
            sidebarIsLight   = false;
            break;

        case StageTheme::StudioLight:
            bgMain       = juce::Colour(0xffd8e1ec);
            bgPanel      = juce::Colour(0xffedf2f8);
            bgCard       = juce::Colour(0xffffffff);
            bgCardHover  = juce::Colour(0xffe2eaf4);
            border       = juce::Colour(0xffb4c3d6);
            textPrimary  = juce::Colour(0xff0f172a);
            textMuted    = juce::Colour(0xff475569);
            accentCyan   = juce::Colour(0xff0284c7);
            startGreen   = juce::Colour(0xff059669);
            stopRed      = juce::Colour(0xffdc2626);
            muteActive   = juce::Colour(0xffdc2626);
            soloActive   = juce::Colour(0xffca8a04);
            warningAmber = juce::Colour(0xffd97706);

            heroBgTop    = juce::Colour(0xffffffff);
            heroBgBottom = juce::Colour(0xffe9f0f8);
            heroBadgeBg  = juce::Colour(0xffeff6ff);
            startBtnBg   = juce::Colour(0xffd1fae5);
            startBtnText = juce::Colour(0xff064e3b);
            stopBtnBg    = juce::Colour(0xfffee2e2);
            stopBtnText  = juce::Colour(0xff7f1d1d);

            sidebarPanel     = juce::Colour(0xfff4f7fb);
            sidebarListBg    = juce::Colour(0xffffffff);
            sidebarRowAlt    = juce::Colour(0xfff1f5f9);
            sidebarBorder    = juce::Colour(0xffbccada);
            sidebarText      = juce::Colour(0xff0f172a);
            sidebarTextMuted = juce::Colour(0xff475569);
            sidebarNumber    = juce::Colour(0xff0369a1);
            sidebarControlBg = juce::Colour(0xffffffff);
            sidebarButtonBg  = juce::Colour(0xffe2eaf4);
            sidebarIsLight   = true;
            break;
    }
}

} // namespace StageColours

StageLookAndFeel::StageLookAndFeel()
{
    applyTheme(StageColours::activeTheme);
}

void StageLookAndFeel::applyTheme(StageTheme theme)
{
    StageColours::applyThemePalette(theme);

    setColourScheme(juce::LookAndFeel_V4::ColourScheme {
        StageColours::bgMain,
        StageColours::bgPanel,
        StageColours::bgCard,
        StageColours::border,
        StageColours::textPrimary,
        StageColours::bgCardHover,
        StageColours::textPrimary,
        StageColours::accentCyan,
        StageColours::textPrimary });

    setColour(juce::ResizableWindow::backgroundColourId, StageColours::bgMain);
    setColour(juce::Label::textColourId, StageColours::textPrimary);
    setColour(juce::ComboBox::backgroundColourId, StageColours::bgMain);
    setColour(juce::ComboBox::textColourId, StageColours::textPrimary);
    setColour(juce::ComboBox::outlineColourId, StageColours::border);
    setColour(juce::ComboBox::arrowColourId, StageColours::accentCyan);
    setColour(juce::PopupMenu::backgroundColourId, StageColours::bgCard);
    setColour(juce::PopupMenu::textColourId, StageColours::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, StageColours::accentCyan.withAlpha(0.24f));
    setColour(juce::PopupMenu::highlightedTextColourId, StageColours::textPrimary);
    setColour(juce::TextButton::buttonColourId, StageColours::bgCard);
    setColour(juce::TextButton::buttonOnColourId, StageColours::accentCyan);
    setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    setColour(juce::TextButton::textColourOnId, StageColours::bgMain);
    setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
    setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
    setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    setColour(juce::TextEditor::outlineColourId, StageColours::border);
}

void StageLookAndFeel::installGermanTranslations()
{
    static const char* germanMappings =
        "language: German\n"
        "\"Audio device type:\" = \"Audio-Treiber:\"\n"
        "\"Output:\" = \"Audio-Interface (Ausgang):\"\n"
        "\"Input:\" = \"Audio-Interface (Eingang):\"\n"
        "\"Sample rate:\" = \"Samplerate:\"\n"
        "\"Audio buffer size:\" = \"Puffergröße:\"\n"
        "\"Active output channels:\" = \"Aktive Ausgangskanäle:\"\n"
        "\"Active input channels:\" = \"Aktive Eingangskanäle:\"\n"
        "\"Test\" = \"Testton\"\n"
        "\"Plays a test tone\" = \"Spielt einen kurzen Testton ab\"\n"
        "\"Control Panel\" = \"Treiber-Bedienfeld (ASIO)\"\n"
        "\"Opens the device's own control panel\" = \"Öffnet das eigene Bedienfeld des Audio-Interfaces\"\n"
        "\"Reset Device\" = \"Gerät zurücksetzen\"\n"
        "\"Show advanced settings...\" = \"Erweiterte Einstellungen anzeigen...\"\n"
        "\"<< none >>\" = \"<< Kein Gerät >>\"\n"
        "\"Cancel\" = \"Abbrechen\"\n"
        "\"Open\" = \"Öffnen\"\n"
        "\"Choose\" = \"Auswählen\"\n";

    juce::LocalisedStrings::setCurrentMappings(
        new juce::LocalisedStrings(juce::String::fromUTF8(germanMappings), false));
}

void StageLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                            juce::Button& button,
                                            const juce::Colour& backgroundColour,
                                            bool shouldDrawButtonAsHighlighted,
                                            bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    constexpr float cornerRadius = 6.0f;

    juce::Colour base = backgroundColour;
    const bool isLightBg = (base.getPerceivedBrightness() > 0.62f);

    if (!button.isEnabled())
        base = base.withMultipliedAlpha(0.45f);
    else if (shouldDrawButtonAsDown)
        base = isLightBg ? base.darker(0.14f) : base.brighter(0.18f);
    else if (shouldDrawButtonAsHighlighted)
        base = isLightBg ? base.darker(0.07f) : base.brighter(0.09f);

    g.setColour(base);
    g.fillRoundedRectangle(bounds, cornerRadius);

    g.setColour(button.getToggleState() ? base.brighter(0.35f) : (isLightBg ? StageColours::sidebarBorder : StageColours::border));
    g.drawRoundedRectangle(bounds, cornerRadius, 1.2f);
}

void StageLookAndFeel::drawComboBox(juce::Graphics& g,
                                    int width,
                                    int height,
                                    bool /*isButtonDown*/,
                                    int /*buttonX*/,
                                    int /*buttonY*/,
                                    int /*buttonW*/,
                                    int /*buttonH*/,
                                    juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(1.0f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, 5.0f);

    g.setColour(box.isPopupActive() ? StageColours::accentCyan : box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(bounds, 5.0f, 1.2f);

    juce::Path arrow;
    const float cx = static_cast<float>(width) - 14.0f;
    const float cy = static_cast<float>(height) * 0.5f;
    arrow.startNewSubPath(cx - 4.5f, cy - 2.2f);
    arrow.lineTo(cx, cy + 2.8f);
    arrow.lineTo(cx + 4.5f, cy - 2.2f);

    g.setColour(box.findColour(juce::ComboBox::arrowColourId));
    g.strokePath(arrow, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font StageLookAndFeel::getComboBoxFont(juce::ComboBox& /*box*/)
{
    return juce::Font(juce::FontOptions(14.0f));
}

juce::Font StageLookAndFeel::getTextButtonFont(juce::TextButton& /*button*/, int buttonHeight)
{
    const float size = juce::jlimit(12.5f, 18.0f, static_cast<float>(buttonHeight) * 0.44f);
    return juce::Font(juce::FontOptions(size).withStyle("Bold"));
}

} // namespace stage
