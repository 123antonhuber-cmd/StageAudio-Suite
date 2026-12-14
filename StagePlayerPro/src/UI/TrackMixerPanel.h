#pragma once

#include "Engine/StageEngine.h"
#include "LevelMeterComponent.h"
#include "StageLookAndFeel.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace stage
{

class TrackMixerPanel : public juce::Component
{
public:
    TrackMixerPanel(StageEngine& engineRef, juce::AudioDeviceManager& deviceManagerRef);
    ~TrackMixerPanel() override;

    void setTrackDefinitions(const std::vector<AudioTrackDefinition>& audioDefs,
                             const std::vector<MidiTrackDefinition>& midiDefs);

    const std::vector<AudioTrackDefinition>& getAudioDefinitions() const noexcept { return audioDefs; }
    const std::vector<MidiTrackDefinition>&  getMidiDefinitions() const noexcept  { return midiDefs; }

    void rebuildAudioOutputChoices();
    void rebuildMidiOutputChoices();
    void refreshSongMetadata();
    void updateLiveTelemetry();
    void fillLiveTelemetrySnapshot(std::vector<float>& outLeft,
                                   std::vector<float>& outRight,
                                   std::vector<float>& outMidiLeds,
                                   float& outMaxMidiLed) const;

    void applyStageDefaultRouting();
    void applyStereoMixdownRouting();

    void setMidiSectionCollapsed(bool shouldCollapse, bool notify = false);
    bool isMidiSectionCollapsed() const noexcept { return midiSectionCollapsed; }
    void setMidiSectionVisible(bool shouldShow);
    bool isMidiSectionVisible() const noexcept { return midiSectionVisible; }
    void setLiveLockEnabled(bool locked);
    bool isLiveLockEnabled() const noexcept { return liveLockActive; }

    std::function<void()> onConfigurationChanged;
    std::function<void()> onTrackStructureChanged;
    std::function<void(bool collapsed)> onMidiCollapseChanged;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;

private:
    class AudioListContent;
    class MidiListContent;

    struct AudioStripWidgets
    {
        std::unique_ptr<juce::TextButton> modeBtn;
        std::unique_ptr<juce::ComboBox> outputBox;
        std::unique_ptr<juce::Slider> gainSlider;
        std::unique_ptr<juce::Label> gainValueLabel;
        std::unique_ptr<juce::TextButton> muteBtn;
        std::unique_ptr<juce::TextButton> soloBtn;
        std::unique_ptr<juce::TextButton> editBtn;
        std::unique_ptr<juce::TextButton> removeBtn;
        std::unique_ptr<LevelMeterComponent> meter;
        juce::Rectangle<int> rowBounds;
        juce::String fileStatusText { "Keine Datei geladen" };
        bool isLoaded { false };
    };

    struct MidiStripWidgets
    {
        std::unique_ptr<juce::ComboBox> portBox;
        std::unique_ptr<juce::ComboBox> channelBox;
        std::unique_ptr<juce::TextButton> removeBtn;
        juce::Rectangle<int> rowBounds;
        juce::String fileStatusText { "Keine Datei geladen" };
        juce::String lastMsgText { "Bereit" };
        uint32_t sentCount { 0 };
        float ledBrightness { 0.0f };
        bool isLoaded { false };
        std::vector<juce::String> itemPortIds;
    };

    void rebuildStripComponents();
    void layoutInternalLists();
    void paintAudioRows(juce::Graphics& g);
    void paintMidiRows(juce::Graphics& g);

    void promptAddAudioTrack();
    void promptEditAudioTrack(size_t index);
    void promptAddMidiTrack();
    void toggleAudioTrackStereoMode(size_t index);
    void removeCustomAudioTrack(size_t index);
    void removeCustomMidiTrack(size_t index);

    void updateMuteSoloButtonColours(size_t trackIdx);
    void updateGainLabelText(size_t trackIdx);
    void applyLiveLockToStrips();
    void notifyConfigChanged();

    StageEngine& engine;
    juce::AudioDeviceManager& deviceManager;

    std::vector<AudioTrackDefinition> audioDefs;
    std::vector<MidiTrackDefinition> midiDefs;

    juce::TextButton addAudioTrackBtn { "+ Audiospur" };
    juce::TextButton stagePresetBtn   { utf8("Bühne (Out 1–8)") };
    juce::TextButton mixdownPresetBtn { "Test-Mix (Out 1/2)" };

    juce::TextButton toggleMidiCollapseBtn { utf8("▾ Einklappen") };
    juce::TextButton addMidiTrackBtn  { "+ MIDI-Spur" };
    juce::TextButton rescanMidiBtn    { "MIDI-Ports aktualisieren" };

    juce::Viewport audioViewport;
    juce::Viewport midiViewport;
    std::unique_ptr<AudioListContent> audioContent;
    std::unique_ptr<MidiListContent> midiContent;

    std::vector<AudioStripWidgets> audioStrips;
    std::vector<MidiStripWidgets> midiStrips;

    juce::Rectangle<int> audioSectionBounds;
    juce::Rectangle<int> midiSectionBounds;
    juce::Rectangle<int> midiHeaderClickBounds;
    bool midiSectionCollapsed { false };
    bool midiSectionVisible { true };
    bool suppressCallbacks { false };
    bool liveLockActive { false };
};

} // namespace stage
