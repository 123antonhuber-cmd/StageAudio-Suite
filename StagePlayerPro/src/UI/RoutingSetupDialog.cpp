#include "RoutingSetupDialog.h"

namespace stage
{

RoutingSetupContent::RoutingSetupContent(juce::AudioDeviceManager& deviceManagerRef,
                                         const juce::File& configFilePath)
    : deviceManager(deviceManagerRef), configFile(configFilePath)
{
    selector = std::make_unique<juce::AudioDeviceSelectorComponent>(
        deviceManager,
        0, 48,   // Bis zu 48 Hardware-Eingangskanäle für StageRec ASIO-Bridge
        1, 64,   // Bis zu 64 Hardware-Ausgangskanäle
        false,   // MIDI-In folgt in Meilenstein 2
        false,   // MIDI-Out wird pro Spur im Mixer zugewiesen
        false,   // Kanäle einzeln statt nur als Stereo-Paare schaltbar
        false);  // Alle Optionen sofort sichtbar (nicht versteckt)
    addAndMakeVisible(*selector);

    enableRecInputsBtn.setTooltip(juce::String::fromUTF8("Aktiviert die ersten 27 ASIO-Eingangskanäle für den parallelen Multitrack-Mitschnitt über StageRec"));
    enableRecInputsBtn.onClick = [this]() { activateRecBridgeInputs(); };
    addAndMakeVisible(enableRecInputsBtn);

    enableAllOutputsBtn.onClick = [this]() { activateAllOutputChannels(); };
    addAndMakeVisible(enableAllOutputsBtn);

    statusLabel.setJustificationType(juce::Justification::centredLeft);
    statusLabel.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
    statusLabel.setColour(juce::Label::textColourId, StageColours::startGreen);
    addAndMakeVisible(statusLabel);

    configPathLabel.setJustificationType(juce::Justification::centredLeft);
    configPathLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    configPathLabel.setColour(juce::Label::textColourId, StageColours::textMuted);
    configPathLabel.setText("Konfigurationsdatei: " + configFile.getFullPathName(), juce::dontSendNotification);
    addAndMakeVisible(configPathLabel);

    deviceManager.addChangeListener(this);
    updateStatusSummary();
    setSize(680, 520);
}

RoutingSetupContent::~RoutingSetupContent()
{
    deviceManager.removeChangeListener(this);
}

void RoutingSetupContent::activateAllOutputChannels()
{
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        const int numOut = dev->getOutputChannelNames().size();
        setup.useDefaultOutputChannels = false;
        setup.outputChannels.clear();
        setup.outputChannels.setRange(0, std::min(64, numOut), true);
        deviceManager.setAudioDeviceSetup(setup, true);
        updateStatusSummary();
    }
}

void RoutingSetupContent::activateRecBridgeInputs()
{
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        const int numIn = dev->getInputChannelNames().size();
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange(0, std::min(27, numIn), true);
        deviceManager.setAudioDeviceSetup(setup, true);
        updateStatusSummary();
    }
}

void RoutingSetupContent::changeListenerCallback(juce::ChangeBroadcaster* /*source*/)
{
    updateStatusSummary();
}

void RoutingSetupContent::updateStatusSummary()
{
    if (auto* dev = deviceManager.getCurrentAudioDevice())
    {
        const double sr = dev->getCurrentSampleRate();
        const int buf = dev->getCurrentBufferSizeSamples();
        const double latencyMs = (sr > 0.0) ? (static_cast<double>(buf) * 1000.0 / sr) : 0.0;
        const int activeIn  = dev->getActiveInputChannels().countNumberOfSetBits();
        const int totalIn   = dev->getInputChannelNames().size();
        const int activeOut = dev->getActiveOutputChannels().countNumberOfSetBits();
        const int totalOut  = dev->getOutputChannelNames().size();

        const juce::String summary =
            "Aktiv: " + dev->getTypeName() + juce::String::fromUTF8("  •  ") + dev->getName()
            + juce::String::fromUTF8("  •  ") + juce::String(sr / 1000.0, 1) + " kHz"
            + juce::String::fromUTF8("  •  ") + juce::String(buf) + " smp (" + juce::String(latencyMs, 1) + " ms)"
            + juce::String::fromUTF8("  •  ") + juce::String(activeIn) + "/" + juce::String(totalIn) + " In"
            + juce::String::fromUTF8("  •  ") + juce::String(activeOut) + "/" + juce::String(totalOut) + " Out";

        statusLabel.setColour(juce::Label::textColourId, StageColours::startGreen);
        statusLabel.setText(summary, juce::dontSendNotification);
    }
    else
    {
        statusLabel.setColour(juce::Label::textColourId, StageColours::stopRed);
        statusLabel.setText(juce::String::fromUTF8("Kein aktives Audio-Interface ausgewählt!"), juce::dontSendNotification);
    }
}

void RoutingSetupContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgPanel);

    auto footer = getLocalBounds().removeFromBottom(82).reduced(14, 6).toFloat();
    g.setColour(StageColours::bgCard);
    g.fillRoundedRectangle(footer, 8.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(footer, 8.0f, 1.0f);
}

void RoutingSetupContent::resized()
{
    auto area = getLocalBounds();
    auto footer = area.removeFromBottom(82).reduced(24, 12);

    auto topFooterRow = footer.removeFromTop(30);
    enableAllOutputsBtn.setBounds(topFooterRow.removeFromRight(175));
    topFooterRow.removeFromRight(6);
    enableRecInputsBtn.setBounds(topFooterRow.removeFromRight(195));
    topFooterRow.removeFromRight(8);
    statusLabel.setBounds(topFooterRow);

    footer.removeFromTop(4);
    configPathLabel.setBounds(footer);

    selector->setBounds(area.reduced(10, 10));
}

void RoutingSetupDialog::show(juce::Component* parentComponent,
                              juce::AudioDeviceManager& deviceManager,
                              const juce::File& configFile)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new RoutingSetupContent(deviceManager, configFile));
    opts.dialogTitle = "Audio-Interface & Treiber-Einstellungen (ASIO / WASAPI / CoreAudio)";
    opts.dialogBackgroundColour = StageColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(580, 440, 1000, 900);
}

} // namespace stage
