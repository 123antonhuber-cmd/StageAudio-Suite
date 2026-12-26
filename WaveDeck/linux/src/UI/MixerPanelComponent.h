#pragma once

#include "Core/ThemePalette.h"
#include "Core/WaveDeckConfig.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace wavedeck
{

class MixerPanelComponent : public juce::Component
{
public:
    std::function<void()> onSettingsChanged;

    MixerPanelComponent();

    void setTheme(const ThemeDefinition& theme);
    void loadFromConfig(const WaveDeckConfig& cfg);
    void saveToConfig(WaveDeckConfig& cfg) const;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void applyEqPreset(const std::array<double, 5>& gains);
    void updateLabels();

    ThemeDefinition theme_ = findThemeByKey("Cyan");
    bool suppress_ = false;

    juce::Label headerLabel_;
    juce::ToggleButton gainToggle_{ "Gain" };
    juce::Slider gainSlider_;
    juce::Label gainValLabel_;

    juce::Label modLabel_{ {}, "Moderation-Ducking" };
    juce::Slider modSlider_;
    juce::Label modValLabel_;

    juce::ToggleButton panToggle_{ "Pan" };
    juce::Slider panSlider_;
    juce::Label panValLabel_;

    juce::ToggleButton eqToggle_{ "5-Band Equalizer" };
    juce::TextButton eqFlatBtn_{ "Flat" };
    juce::TextButton eqBassBtn_{ "Bass" };
    juce::TextButton eqVoiceBtn_{ "Sprache" };
    juce::TextButton eqWarmBtn_{ "Warm" };
    std::array<juce::Slider, 5> eqSliders_;
    std::array<juce::Label, 5> eqFreqLabels_;
    std::array<juce::Label, 5> eqValLabels_;
};

} // namespace wavedeck
