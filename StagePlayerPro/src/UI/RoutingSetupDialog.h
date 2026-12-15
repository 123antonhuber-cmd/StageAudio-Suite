#pragma once

#include "StageLookAndFeel.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace stage
{

class RoutingSetupContent : public juce::Component,
                            private juce::ChangeListener
{
public:
    RoutingSetupContent(juce::AudioDeviceManager& deviceManagerRef,
                        const juce::File& configFilePath);
    ~RoutingSetupContent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster* source) override;
    void activateAllOutputChannels();
    void activateRecBridgeInputs();
    void updateStatusSummary();

    juce::AudioDeviceManager& deviceManager;
    juce::File configFile;

    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::TextButton enableRecInputsBtn  { juce::String::fromUTF8("Eingänge 1–27 (StageRec)") };
    juce::TextButton enableAllOutputsBtn { juce::String::fromUTF8("Alle Ausgänge aktivieren") };
    juce::Label statusLabel;
    juce::Label configPathLabel;
};

class RoutingSetupDialog
{
public:
    static void show(juce::Component* parentComponent,
                     juce::AudioDeviceManager& deviceManager,
                     const juce::File& configFile);
};

} // namespace stage
