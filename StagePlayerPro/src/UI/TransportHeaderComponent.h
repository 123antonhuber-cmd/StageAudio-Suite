#pragma once

#include "Engine/StageEngine.h"
#include "Library/LibraryTypes.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace stage
{

class TransportHeaderComponent : public juce::Component
{
public:
    explicit TransportHeaderComponent(StageEngine& engineRef);

    void syncFromSongSettings(const SongEntrySettings& settings);
    void setQueuedSongInfo(const juce::String& queuedDisplayText);
    void setMidiStopArmedRemainingSeconds(double remainingSeconds);
    void setStopArmedState(double remainingSeconds, int sourceKind = 0);
    void setStartArmedState(double remainingSeconds);
    void applyThemeColours();
    void refreshFromEngine();
    void setLiveLockEnabled(bool locked);
    bool isLiveLockEnabled() const noexcept { return liveLockActive; }

    std::function<void(double newSpeedRatio)> onSpeedChanged;
    std::function<void()> onSetStartCueAtPlayhead;
    std::function<void()> onClearStartCue;
    std::function<void()> onSetEndCueAtPlayhead;
    std::function<void()> onClearEndCue;
    std::function<void(PlaybackSwitchMode newMode)> onPlaybackSwitchModeChanged;
    std::function<void(PlaybackSwitchMode modeToApplyAll)> onApplySwitchModeToAllSongs;
    std::function<void()> onCancelQueuedSong;
    std::function<void(juce::Component* targetButton)> onOpenSongMixPopup;
    std::function<void()> onStartRequested;
    std::function<void()> onStopRequested;

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;

private:
    static juce::String formatTimeMmSs(double seconds, bool withMinusPrefix = false);
    static juce::String formatCueTime(double seconds);
    void updateStartButtonAppearance();
    void updateStopButtonAppearance();
    void updateSongMixButtonAppearance();

    StageEngine& engine;

    juce::TextButton startButton { "START" };
    juce::TextButton stopButton  { "STOPP  (00:00)" };
    juce::TextButton panicButton { "MIDI Panic" };

    // Pro-Song Steuerung (Abspielrate ohne Pitch, Start-/End-Cue, Sperre)
    juce::Slider speedSlider;
    juce::TextButton resetSpeedBtn { "100%" };

    juce::TextButton setStartCueBtn   { "Start-Cue: Aus" };
    juce::TextButton clearStartCueBtn { "x" };

    juce::TextButton setEndCueBtn     { "End-Cue: Ende" };
    juce::TextButton clearEndCueBtn   { "x" };

    juce::TextButton songMixBtn       { utf8("Song-Mix ▾") };

    juce::TextButton switchModeBtn  { utf8("Im Lauf: Sofort ▾") };
    juce::TextButton cancelQueueBtn { "x" };

    PlaybackSwitchMode currentSwitchMode { PlaybackSwitchMode::Immediate };
    juce::String queuedBannerText;
    double cachedPositionSec { 0.0 };
    double cachedEffectiveEndSec { 0.0 };
    double cachedSpeed { 1.0 };
    double cachedStartArmRemainingSec { 0.0 };
    double cachedStopArmRemainingSec { 0.0 };
    int cachedStopArmSource { 0 };
    bool cachedPlaying { false };
    bool cachedHasStartCue { false };
    int cachedActiveTrimCount { 0 };
    bool suppressSliderCallback { false };
    bool liveLockActive { false };
};

} // namespace stage
