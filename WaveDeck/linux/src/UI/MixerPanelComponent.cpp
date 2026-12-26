#include "UI/MixerPanelComponent.h"

namespace wavedeck
{

MixerPanelComponent::MixerPanelComponent()
{
    headerLabel_.setText("STUDIO MIXER / DSP", juce::dontSendNotification);
    headerLabel_.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    addAndMakeVisible(headerLabel_);

    gainToggle_.onClick = [this] { gainSlider_.setEnabled(gainToggle_.getToggleState()); if (!suppress_ && onSettingsChanged) onSettingsChanged(); };
    addAndMakeVisible(gainToggle_);

    gainSlider_.setRange(-18.0, 12.0, 0.5);
    gainSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    gainSlider_.onValueChange = [this] { updateLabels(); if (!suppress_ && onSettingsChanged) onSettingsChanged(); };
    addAndMakeVisible(gainSlider_);
    addAndMakeVisible(gainValLabel_);

    modLabel_.setFont(juce::FontOptions(11.5f));
    addAndMakeVisible(modLabel_);
    modSlider_.setRange(-36.0, 0.0, 1.0);
    modSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    modSlider_.onValueChange = [this] { updateLabels(); if (!suppress_ && onSettingsChanged) onSettingsChanged(); };
    addAndMakeVisible(modSlider_);
    addAndMakeVisible(modValLabel_);

    panToggle_.onClick = [this] { panSlider_.setEnabled(panToggle_.getToggleState()); if (!suppress_ && onSettingsChanged) onSettingsChanged(); };
    addAndMakeVisible(panToggle_);
    panSlider_.setRange(-100.0, 100.0, 1.0);
    panSlider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    panSlider_.onValueChange = [this] { updateLabels(); if (!suppress_ && onSettingsChanged) onSettingsChanged(); };
    addAndMakeVisible(panSlider_);
    addAndMakeVisible(panValLabel_);

    eqToggle_.onClick = [this]
    {
        const bool en = eqToggle_.getToggleState();
        for (auto& s : eqSliders_) s.setEnabled(en);
        if (!suppress_ && onSettingsChanged) onSettingsChanged();
    };
    addAndMakeVisible(eqToggle_);

    eqFlatBtn_.onClick = [this] { applyEqPreset({ { 0, 0, 0, 0, 0 } }); };
    eqBassBtn_.onClick = [this] { applyEqPreset({ { 5, 3, -1, 0, 1 } }); };
    eqVoiceBtn_.onClick = [this] { applyEqPreset({ { -4, -1, 2, 4, 1 } }); };
    eqWarmBtn_.onClick = [this] { applyEqPreset({ { 3, 2, 0, -1, -2 } }); };
    addAndMakeVisible(eqFlatBtn_);
    addAndMakeVisible(eqBassBtn_);
    addAndMakeVisible(eqVoiceBtn_);
    addAndMakeVisible(eqWarmBtn_);

    static constexpr const char* kFreqNames[5] = { "60", "230", "910", "3.6k", "14k" };
    for (size_t i = 0; i < 5; ++i)
    {
        eqSliders_[i].setSliderStyle(juce::Slider::LinearVertical);
        eqSliders_[i].setRange(-12.0, 12.0, 0.5);
        eqSliders_[i].setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        eqSliders_[i].onValueChange = [this] { updateLabels(); if (!suppress_ && onSettingsChanged) onSettingsChanged(); };
        addAndMakeVisible(eqSliders_[i]);

        eqFreqLabels_[i].setText(kFreqNames[i], juce::dontSendNotification);
        eqFreqLabels_[i].setFont(juce::FontOptions(10.0f));
        eqFreqLabels_[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(eqFreqLabels_[i]);

        eqValLabels_[i].setFont(juce::FontOptions(9.5f));
        eqValLabels_[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(eqValLabels_[i]);
    }

    gainValLabel_.setJustificationType(juce::Justification::centredRight);
    modValLabel_.setJustificationType(juce::Justification::centredRight);
    panValLabel_.setJustificationType(juce::Justification::centredRight);
    updateLabels();
}

void MixerPanelComponent::setTheme(const ThemeDefinition& theme)
{
    theme_ = theme;
    headerLabel_.setColour(juce::Label::textColourId, theme_.getAccent());
    repaint();
}

void MixerPanelComponent::loadFromConfig(const WaveDeckConfig& cfg)
{
    suppress_ = true;
    gainToggle_.setToggleState(cfg.gainEnabled, juce::dontSendNotification);
    gainSlider_.setValue(cfg.gainDb, juce::dontSendNotification);
    gainSlider_.setEnabled(cfg.gainEnabled);

    modSlider_.setValue(cfg.moderationDuckDb, juce::dontSendNotification);

    panToggle_.setToggleState(cfg.panEnabled, juce::dontSendNotification);
    panSlider_.setValue(cfg.pan * 100.0, juce::dontSendNotification);
    panSlider_.setEnabled(cfg.panEnabled);

    eqToggle_.setToggleState(cfg.eqEnabled, juce::dontSendNotification);
    for (size_t i = 0; i < 5; ++i)
    {
        eqSliders_[i].setValue(cfg.eqGainsDb[i], juce::dontSendNotification);
        eqSliders_[i].setEnabled(cfg.eqEnabled);
    }
    suppress_ = false;
    updateLabels();
}

void MixerPanelComponent::saveToConfig(WaveDeckConfig& cfg) const
{
    cfg.gainEnabled = gainToggle_.getToggleState();
    cfg.gainDb = gainSlider_.getValue();
    cfg.moderationDuckDb = modSlider_.getValue();
    cfg.panEnabled = panToggle_.getToggleState();
    cfg.pan = panSlider_.getValue() / 100.0;
    cfg.eqEnabled = eqToggle_.getToggleState();
    for (size_t i = 0; i < 5; ++i)
        cfg.eqGainsDb[i] = eqSliders_[i].getValue();
}

void MixerPanelComponent::applyEqPreset(const std::array<double, 5>& gains)
{
    suppress_ = true;
    for (size_t i = 0; i < 5; ++i)
        eqSliders_[i].setValue(gains[i], juce::dontSendNotification);
    suppress_ = false;
    updateLabels();
    if (onSettingsChanged) onSettingsChanged();
}

void MixerPanelComponent::updateLabels()
{
    gainValLabel_.setText(juce::String::formatted("%+.1f dB", gainSlider_.getValue()), juce::dontSendNotification);
    modValLabel_.setText(juce::String::formatted("%.0f dB", modSlider_.getValue()), juce::dontSendNotification);
    const double pv = panSlider_.getValue();
    panValLabel_.setText(std::abs(pv) < 1.0 ? juce::String("Mitte")
        : (pv < 0 ? ("L " + juce::String(static_cast<int>(-pv)) + "%") : ("R " + juce::String(static_cast<int>(pv)) + "%")),
        juce::dontSendNotification);

    for (size_t i = 0; i < 5; ++i)
        eqValLabels_[i].setText(juce::String::formatted("%+.0f", eqSliders_[i].getValue()), juce::dontSendNotification);
}

void MixerPanelComponent::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour(theme_.getBgPanel());
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(theme_.getBorder());
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
}

void MixerPanelComponent::resized()
{
    auto r = getLocalBounds().reduced(8);
    headerLabel_.setBounds(r.removeFromTop(20));
    r.removeFromTop(4);

    auto gRow = r.removeFromTop(22);
    gainToggle_.setBounds(gRow.removeFromLeft(66));
    gainValLabel_.setBounds(gRow.removeFromRight(58));
    gainSlider_.setBounds(gRow);

    r.removeFromTop(4);
    auto mRow = r.removeFromTop(22);
    modLabel_.setBounds(mRow.removeFromLeft(120));
    modValLabel_.setBounds(mRow.removeFromRight(50));
    modSlider_.setBounds(mRow);

    r.removeFromTop(4);
    auto pRow = r.removeFromTop(22);
    panToggle_.setBounds(pRow.removeFromLeft(60));
    panValLabel_.setBounds(pRow.removeFromRight(58));
    panSlider_.setBounds(pRow);

    r.removeFromTop(8);
    eqToggle_.setBounds(r.removeFromTop(20));
    r.removeFromTop(3);
    auto presetRow = r.removeFromTop(22);
    const int pw = (presetRow.getWidth() - 9) / 4;
    eqFlatBtn_.setBounds(presetRow.removeFromLeft(pw)); presetRow.removeFromLeft(3);
    eqBassBtn_.setBounds(presetRow.removeFromLeft(pw)); presetRow.removeFromLeft(3);
    eqVoiceBtn_.setBounds(presetRow.removeFromLeft(pw)); presetRow.removeFromLeft(3);
    eqWarmBtn_.setBounds(presetRow);

    r.removeFromTop(4);
    auto valRow = r.removeFromTop(14);
    auto freqRow = r.removeFromBottom(16);
    const int bw = r.getWidth() / 5;
    for (size_t i = 0; i < 5; ++i)
    {
        eqValLabels_[i].setBounds(valRow.removeFromLeft(bw));
        eqSliders_[i].setBounds(r.removeFromLeft(bw));
        eqFreqLabels_[i].setBounds(freqRow.removeFromLeft(bw));
    }
}

} // namespace wavedeck
