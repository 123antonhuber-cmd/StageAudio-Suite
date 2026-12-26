#pragma once

#include "Core/ThemePalette.h"
#include "Core/WaveDeckConfig.h"
#include "UI/WaveDeckLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace wavedeck
{

class TransportDockContent : public juce::Component
{
public:
    std::function<void()> onPlayPause;
    std::function<void()> onCrossfade;
    std::function<void()> onFadeOut;
    std::function<void()> onModeration;
    std::function<void()> onPauseEnd;
    std::function<void()> onSetEnd;
    std::function<void()> onPrev;
    std::function<void()> onStop;
    std::function<void()> onNext;
    std::function<void()> onRedock;
    std::function<void()> onConfigChanged;
    std::function<void(bool)> onTopmostChanged;

    explicit TransportDockContent(WaveDeckConfig& config);

    void setTheme(const ThemeDefinition& theme);
    void updateLiveState(const juce::String& currentTitle,
                         const juce::String& nextTitle,
                         const juce::String& remainingText,
                         double remainingSeconds,
                         bool isPlaying,
                         bool isFadingOut,
                         bool isModeration,
                         bool stageLightConnected,
                         double transitionSeconds,
                         double fadeOutSeconds,
                         double crossfadeSeconds);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void openFieldsMenu();
    void applyPreset(int presetId);
    void applyButtonStyles();

    WaveDeckConfig& config_;
    ThemeDefinition theme_ = findThemeByKey("Cyan");
    bool isPlaying_ = false;
    bool isFadingOut_ = false;
    bool isModeration_ = false;
    bool slConnected_ = false;
    double remSeconds_ = 0.0;

    juce::Label remLabel_;
    juce::Label curTrackLabel_;
    juce::Label nextTrackLabel_;
    juce::TextButton fieldsBtn_{ "Felder" };
    juce::TextButton pinBtn_{ "Top" };
    juce::TextButton redockBtn_{ "Andocken" };

    HeroIconButton playBtn_{ "PLAY", VectorIcon::Play };
    HeroIconButton xfBtn_{ u8("\xc3\x9c" "BERBLENDEN"), VectorIcon::Crossfade };
    HeroIconButton fadeBtn_{ "FADE OUT", VectorIcon::FadeOut };
    HeroIconButton modBtn_{ "MODERATION", VectorIcon::Mic };
    HeroIconButton pauseEndBtn_{ "PAUSE ENDE", VectorIcon::Sun };
    HeroIconButton setEndBtn_{ "SET ENDE", VectorIcon::MusicNote };

    juce::Label slStateLabel_;
    juce::TextButton prevBtn_{ "Zur." };
    juce::TextButton stopBtn_{ "Stop" };
    juce::TextButton nextBtn_{ "Weiter" };
};

class TransportDockWindow : public juce::DocumentWindow
{
public:
    std::function<void()> onClosedByUser;

    TransportDockWindow(const juce::String& title, WaveDeckConfig& config, WaveDeckLookAndFeel& lnf);
    TransportDockContent& content() noexcept { return *content_; }
    void closeButtonPressed() override;
    void resized() override;

private:
    WaveDeckConfig& config_;
    TransportDockContent* content_ = nullptr;
};

} // namespace wavedeck
