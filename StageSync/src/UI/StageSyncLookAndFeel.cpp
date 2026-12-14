#include "StageSyncLookAndFeel.h"

namespace stagesync
{

StageSyncLookAndFeel::StageSyncLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, Colours::bgMain);
    setColour(juce::TextButton::buttonColourId, Colours::bgCard);
    setColour(juce::TextButton::buttonOnColourId, Colours::accentCyan.withAlpha(0.28f));
    setColour(juce::TextButton::textColourOffId, Colours::textPrimary);
    setColour(juce::TextButton::textColourOnId, Colours::textPrimary);

    setColour(juce::TextEditor::backgroundColourId, Colours::bgInput);
    setColour(juce::TextEditor::textColourId, Colours::textPrimary);
    setColour(juce::TextEditor::outlineColourId, Colours::border);
    setColour(juce::TextEditor::focusedOutlineColourId, Colours::accentCyan);

    setColour(juce::ComboBox::backgroundColourId, Colours::bgInput);
    setColour(juce::ComboBox::textColourId, Colours::textPrimary);
    setColour(juce::ComboBox::outlineColourId, Colours::border);
    setColour(juce::ComboBox::arrowColourId, Colours::textMuted);

    setColour(juce::PopupMenu::backgroundColourId, Colours::bgPanel);
    setColour(juce::PopupMenu::textColourId, Colours::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, Colours::accentCyan.withAlpha(0.25f));
    setColour(juce::PopupMenu::highlightedTextColourId, Colours::textPrimary);

    setColour(juce::Label::textColourId, Colours::textPrimary);
    setColour(juce::ToggleButton::textColourId, Colours::textPrimary);
    setColour(juce::ToggleButton::tickColourId, Colours::accentCyan);
    setColour(juce::ToggleButton::tickDisabledColourId, Colours::textMuted);

    setColour(juce::ProgressBar::backgroundColourId, Colours::bgInput);
    setColour(juce::ProgressBar::foregroundColourId, Colours::accentCyan);

    setColour(juce::ListBox::backgroundColourId, Colours::bgInput);
    setColour(juce::ListBox::outlineColourId, Colours::border);
    setColour(juce::ScrollBar::thumbColourId, Colours::border.brighter(0.35f));

    setColour(juce::AlertWindow::backgroundColourId, Colours::bgPanel);
    setColour(juce::AlertWindow::textColourId, Colours::textPrimary);
    setColour(juce::AlertWindow::outlineColourId, Colours::border);
}

void StageSyncLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour& backgroundColour,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    juce::Colour base = backgroundColour;

    if (!button.isEnabled())
        base = base.withAlpha(0.42f);
    else if (shouldDrawButtonAsDown)
        base = base.brighter(0.18f);
    else if (shouldDrawButtonAsHighlighted)
        base = base.brighter(0.10f);

    g.setColour(base);
    g.fillRoundedRectangle(bounds, 6.0f);

    g.setColour(button.isEnabled() ? Colours::border.brighter(0.18f) : Colours::border.withAlpha(0.45f));
    g.drawRoundedRectangle(bounds, 6.0f, 1.0f);
}

void StageSyncLookAndFeel::drawComboBox(juce::Graphics& g,
                                        int width,
                                        int height,
                                        bool,
                                        int buttonX,
                                        int buttonY,
                                        int buttonW,
                                        int buttonH,
                                        juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(box.hasKeyboardFocus(false) ? Colours::accentCyan : Colours::border);
    g.drawRoundedRectangle(bounds, 6.0f, 1.0f);

    juce::Path arrow;
    const float cx = static_cast<float>(buttonX) + static_cast<float>(buttonW) * 0.5f;
    const float cy = static_cast<float>(buttonY) + static_cast<float>(buttonH) * 0.5f;
    arrow.addTriangle(cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.5f);
    g.setColour(Colours::textMuted);
    g.fillPath(arrow);
}

void StageSyncLookAndFeel::drawToggleButton(juce::Graphics& g,
                                            juce::ToggleButton& button,
                                            bool shouldDrawButtonAsHighlighted,
                                            bool)
{
    const float boxSize = 16.0f;
    const float yCenter = static_cast<float>(button.getHeight()) * 0.5f;
    const juce::Rectangle<float> boxRect(4.0f, yCenter - boxSize * 0.5f, boxSize, boxSize);

    const bool enabled = button.isEnabled();
    const bool checked = button.getToggleState();

    g.setColour(checked ? (enabled ? Colours::accentCyan : Colours::offlineSlate) : Colours::bgInput);
    g.fillRoundedRectangle(boxRect, 4.0f);

    g.setColour(shouldDrawButtonAsHighlighted && enabled ? Colours::accentCyan : Colours::border.brighter(0.25f));
    g.drawRoundedRectangle(boxRect, 4.0f, 1.2f);

    if (checked)
    {
        juce::Path tick;
        tick.startNewSubPath(boxRect.getX() + 3.5f, boxRect.getCentreY() + 0.5f);
        tick.lineTo(boxRect.getX() + 6.8f, boxRect.getBottom() - 4.0f);
        tick.lineTo(boxRect.getRight() - 3.2f, boxRect.getY() + 3.8f);
        g.setColour(Colours::bgMain);
        g.strokePath(tick, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const int textX = 26;
    g.setColour(enabled ? Colours::textPrimary : Colours::textMuted.withAlpha(0.65f));
    g.setFont(juce::Font(juce::FontOptions(13.0f)));
    g.drawFittedText(button.getButtonText(),
                     textX, 0, std::max(10, button.getWidth() - textX - 4), button.getHeight(),
                     juce::Justification::centredLeft, 1);
}

void StageSyncLookAndFeel::drawTableHeaderBackground(juce::Graphics& g, juce::TableHeaderComponent& header)
{
    g.fillAll(Colours::bgPanel);
    g.setColour(Colours::border);
    g.drawLine(0.0f, static_cast<float>(header.getHeight() - 1),
               static_cast<float>(header.getWidth()), static_cast<float>(header.getHeight() - 1), 1.0f);
}

void StageSyncLookAndFeel::drawTableHeaderColumn(juce::Graphics& g,
                                                 juce::TableHeaderComponent&,
                                                 const juce::String& columnName,
                                                 int,
                                                 int width,
                                                 int height,
                                                 bool isMouseOver,
                                                 bool,
                                                 int)
{
    if (isMouseOver)
        g.fillAll(Colours::bgCardHover);

    g.setColour(Colours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
    g.drawFittedText(columnName, 8, 0, std::max(4, width - 12), height, juce::Justification::centredLeft, 1);

    g.setColour(Colours::border);
    g.drawLine(static_cast<float>(width - 1), 4.0f, static_cast<float>(width - 1), static_cast<float>(height - 4), 1.0f);
}

} // namespace stagesync
