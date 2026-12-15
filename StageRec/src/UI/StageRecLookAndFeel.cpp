#include "StageRecLookAndFeel.h"

namespace stagerec
{

StageRecLookAndFeel::StageRecLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, StageRecColours::bgMain);
    setColour(juce::Label::textColourId, StageRecColours::textPrimary);
    setColour(juce::TextButton::buttonColourId, StageRecColours::bgCard);
    setColour(juce::TextButton::textColourOffId, StageRecColours::textPrimary);
    setColour(juce::ComboBox::backgroundColourId, StageRecColours::bgCard);
    setColour(juce::ComboBox::textColourId, StageRecColours::textPrimary);
    setColour(juce::ComboBox::outlineColourId, StageRecColours::border);
    setColour(juce::ComboBox::arrowColourId, StageRecColours::textMuted);
    setColour(juce::PopupMenu::backgroundColourId, StageRecColours::bgPanel);
    setColour(juce::PopupMenu::textColourId, StageRecColours::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, StageRecColours::recRed.darker(0.35f));
    setColour(juce::TextEditor::backgroundColourId, StageRecColours::bgPanel);
    setColour(juce::TextEditor::textColourId, StageRecColours::textPrimary);
    setColour(juce::TextEditor::outlineColourId, StageRecColours::border);
    setColour(juce::Slider::thumbColourId, StageRecColours::vscAmber);
    setColour(juce::Slider::trackColourId, StageRecColours::border);
    setColour(juce::ScrollBar::thumbColourId, StageRecColours::border);
}

void StageRecLookAndFeel::installGermanTranslations()
{
}

void StageRecLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                               juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f, 0.5f);
    juce::Colour base = backgroundColour;

    if (!button.isEnabled())
        base = base.withAlpha(0.45f);
    else if (shouldDrawButtonAsDown)
        base = base.darker(0.18f);
    else if (shouldDrawButtonAsHighlighted)
        base = base.brighter(0.12f);

    g.setColour(base);
    g.fillRoundedRectangle(bounds, 5.5f);

    g.setColour(shouldDrawButtonAsHighlighted && button.isEnabled()
                    ? StageRecColours::border.brighter(0.4f)
                    : StageRecColours::border);
    g.drawRoundedRectangle(bounds, 5.5f, 1.0f);
}

void StageRecLookAndFeel::drawComboBox(juce::Graphics& g,
                                       int width,
                                       int height,
                                       bool /*isButtonDown*/,
                                       int /*buttonX*/,
                                       int /*buttonY*/,
                                       int /*buttonW*/,
                                       int /*buttonH*/,
                                       juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, 5.5f);

    g.setColour(box.hasKeyboardFocus(true) ? StageRecColours::recCoral : StageRecColours::border);
    g.drawRoundedRectangle(bounds, 5.5f, 1.0f);

    juce::Path arrow;
    const float cx = static_cast<float>(width) - 13.0f;
    const float cy = static_cast<float>(height) * 0.5f;
    arrow.startNewSubPath(cx - 4.0f, cy - 2.0f);
    arrow.lineTo(cx, cy + 2.5f);
    arrow.lineTo(cx + 4.0f, cy - 2.0f);
    g.setColour(box.isEnabled() ? StageRecColours::textMuted : StageRecColours::textMuted.withAlpha(0.4f));
    g.strokePath(arrow, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace stagerec
