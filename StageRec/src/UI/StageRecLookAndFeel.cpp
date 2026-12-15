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
    setColour(juce::PopupMenu::backgroundColourId, StageRecColours::bgPanel);
    setColour(juce::PopupMenu::textColourId, StageRecColours::textPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, StageRecColours::accentCyan.darker(0.35f));
    setColour(juce::TextEditor::backgroundColourId, StageRecColours::bgPanel);
    setColour(juce::TextEditor::textColourId, StageRecColours::textPrimary);
    setColour(juce::TextEditor::outlineColourId, StageRecColours::border);
    setColour(juce::Slider::thumbColourId, StageRecColours::accentCyan);
    setColour(juce::Slider::trackColourId, StageRecColours::border);
    setColour(juce::ScrollBar::thumbColourId, StageRecColours::border);
}

void StageRecLookAndFeel::installGermanTranslations()
{
    // Standard LookAndFeel handles custom German strings directly
}

} // namespace stagerec
