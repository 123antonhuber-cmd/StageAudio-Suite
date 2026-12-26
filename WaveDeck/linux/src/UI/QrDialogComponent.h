#pragma once

#include "Core/QrCode.h"
#include "Core/ThemePalette.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace wavedeck
{

class QrDialogComponent : public juce::Component
{
public:
    QrDialogComponent(const juce::String& url, const ThemeDefinition& theme)
        : url_(url), theme_(theme), qr_(QrCode::encodeText(url.toStdString()))
    {
        urlLabel_.setText(url, juce::dontSendNotification);
        urlLabel_.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        urlLabel_.setJustificationType(juce::Justification::centred);
        urlLabel_.setColour(juce::Label::textColourId, theme.getAccent());
        addAndMakeVisible(urlLabel_);

        hintLabel_.setText(u8("Scanne den QR-Code mit Tablet oder Smartphone im selben WLAN.\nSteuert automatisch Deck 1 + Deck 2 inkl. PAUSE / SET ENDE."),
                           juce::dontSendNotification);
        hintLabel_.setFont(juce::FontOptions(12.0f));
        hintLabel_.setJustificationType(juce::Justification::centred);
        hintLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff94a3b8));
        addAndMakeVisible(hintLabel_);

        copyBtn_.setButtonText("URL kopieren");
        copyBtn_.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard(url_);
            copyBtn_.setButtonText("Kopiert!");
        };
        addAndMakeVisible(copyBtn_);
        setSize(340, 380);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(theme_.getBgPanel());
        const juce::Rectangle<float> qrBox(50.0f, 18.0f, static_cast<float>(getWidth() - 100), static_cast<float>(getWidth() - 100));
        g.setColour(juce::Colours::white);
        g.fillRoundedRectangle(qrBox, 8.0f);

        if (qr_.isValid())
        {
            const int qz = 3;
            const int total = qr_.getSize() + qz * 2;
            const float cell = qrBox.getWidth() / static_cast<float>(total);
            g.setColour(juce::Colours::black);
            for (int y = 0; y < qr_.getSize(); ++y)
                for (int x = 0; x < qr_.getSize(); ++x)
                    if (qr_.getModule(x, y))
                        g.fillRect(qrBox.getX() + static_cast<float>(x + qz) * cell,
                                   qrBox.getY() + static_cast<float>(y + qz) * cell,
                                   cell + 0.25f, cell + 0.25f);
        }
    }

    void resized() override
    {
        const int qrSize = getWidth() - 100;
        urlLabel_.setBounds(14, 24 + qrSize, getWidth() - 28, 26);
        hintLabel_.setBounds(16, 52 + qrSize, getWidth() - 32, 40);
        copyBtn_.setBounds((getWidth() - 140) / 2, getHeight() - 40, 140, 28);
    }

private:
    juce::String url_;
    ThemeDefinition theme_;
    QrCode qr_;
    juce::Label urlLabel_;
    juce::Label hintLabel_;
    juce::TextButton copyBtn_;
};

} // namespace wavedeck
