#pragma once

#include "Library/SongLibraryManager.h"
#include "Midi/MidiRemoteController.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <vector>

namespace stage
{

class MidiControlContent : public juce::Component,
                           private juce::Timer
{
public:
    MidiControlContent(MidiRemoteController& controllerRef,
                       SongLibraryManager& libraryRef,
                       const juce::String& activeSongFolderName,
                       std::function<void()> onConfigModifiedCallback);
    ~MidiControlContent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct LearnRow
    {
        MidiLearnTarget target;
        juce::String title;
        juce::Label valueLabel;
        juce::TextButton learnBtn { "MIDI Learn" };
        juce::TextButton clearBtn { "x" };
        juce::Rectangle<int> rowBounds;
    };

    void timerCallback() override;
    void rebuildInputPortChoices();
    void refreshFromState();
    void pushUiSettingsToController();
    void clearTriggerForTarget(MidiLearnTarget target);

    MidiRemoteController& controller;
    SongLibraryManager& library;
    juce::String currentSongFolder;
    std::function<void()> onConfigModified;

    juce::ComboBox inputPortBox;
    juce::ComboBox songSelectPortBox;
    juce::TextButton refreshPortsBtn { "Ports aktualisieren" };
    std::vector<juce::String> inputPortIds;
    std::vector<juce::String> songSelectPortIds;

    std::array<LearnRow, 6> learnRows;
    juce::ToggleButton startStopCcOnlyToggle { utf8("Start / Stopp (1 & 2): Nur MIDI CC-Befehle akzeptieren (Learn & Betrieb)") };

    juce::ComboBox songModeBox;
    juce::ComboBox songChannelBox;
    juce::ComboBox bankCcBox;
    juce::ComboBox songCcBox;
    juce::ComboBox targetListBox;

    juce::String liveMidiMonitorText { "Kein Signal" };
    float inLedBrightness { 0.0f };
    bool suppressCallbacks { false };
};

class MidiControlDialog
{
public:
    static void show(juce::Component* parentComponent,
                     MidiRemoteController& controller,
                     SongLibraryManager& library,
                     const juce::String& currentSongFolder,
                     std::function<void()> onConfigModified);
};

} // namespace stage
