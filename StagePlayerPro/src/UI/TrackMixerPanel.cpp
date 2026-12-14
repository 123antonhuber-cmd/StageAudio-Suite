#include "TrackMixerPanel.h"
#include <algorithm>
#include <cmath>

namespace stage
{

class TrackMixerPanel::AudioListContent : public juce::Component
{
public:
    explicit AudioListContent(TrackMixerPanel& o) : owner(o) {}
    void paint(juce::Graphics& g) override { owner.paintAudioRows(g); }
    void mouseDoubleClick(const juce::MouseEvent& event) override
    {
        if (owner.liveLockActive)
            return;
        for (size_t i = 0; i < owner.audioStrips.size(); ++i)
        {
            const auto& row = owner.audioStrips[i].rowBounds;
            if (row.contains(event.getPosition()) && event.position.x <= static_cast<float>(row.getX() + 165))
            {
                owner.promptEditAudioTrack(i);
                break;
            }
        }
    }
private:
    TrackMixerPanel& owner;
};

class TrackMixerPanel::MidiListContent : public juce::Component
{
public:
    explicit MidiListContent(TrackMixerPanel& o) : owner(o) {}
    void paint(juce::Graphics& g) override { owner.paintMidiRows(g); }
private:
    TrackMixerPanel& owner;
};

TrackMixerPanel::TrackMixerPanel(StageEngine& engineRef, juce::AudioDeviceManager& deviceManagerRef)
    : engine(engineRef),
      deviceManager(deviceManagerRef),
      audioDefs(createDefaultAudioTrackDefinitions()),
      midiDefs(createDefaultMidiTrackDefinitions())
{
    addAudioTrackBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.42f));
    addAudioTrackBtn.setTooltip(utf8("Weitere benutzerdefinierte Audiospur hinzufügen (z. B. Keys, Gitarre, Percussion)"));
    addAudioTrackBtn.onClick = [this]() { promptAddAudioTrack(); };
    addAndMakeVisible(addAudioTrackBtn);

    stagePresetBtn.setTooltip(utf8("Standard-Bühnenausgänge zuweisen (Click/Cue=Out 1/2, Bass=Out 3/4, Backing=Out 5/6, Havarie=Out 7/8 ...)"));
    stagePresetBtn.onClick = [this]() { applyStageDefaultRouting(); };
    addAndMakeVisible(stagePresetBtn);

    mixdownPresetBtn.setTooltip(utf8("Routet alle Audiospuren auf Out 1/2 (ideal zum Testen am Laptop / Kopfhörer)"));
    mixdownPresetBtn.onClick = [this]() { applyStereoMixdownRouting(); };
    addAndMakeVisible(mixdownPresetBtn);

    toggleMidiCollapseBtn.setTooltip(utf8("MIDI-Spuren ein- oder ausklappen (eingeklappt erhalten die Audiospuren mehr Platz)"));
    toggleMidiCollapseBtn.onClick = [this]()
    {
        setMidiSectionCollapsed(!midiSectionCollapsed, true);
    };
    addAndMakeVisible(toggleMidiCollapseBtn);

    addMidiTrackBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.42f));
    addMidiTrackBtn.setTooltip(utf8("Weitere MIDI-Spur hinzufügen (z. B. Kemper, VocalFX, Video)"));
    addMidiTrackBtn.onClick = [this]() { promptAddMidiTrack(); };
    addAndMakeVisible(addMidiTrackBtn);

    rescanMidiBtn.onClick = [this]() { rebuildMidiOutputChoices(); };
    addAndMakeVisible(rescanMidiBtn);

    audioContent = std::make_unique<AudioListContent>(*this);
    audioViewport.setViewedComponent(audioContent.get(), false);
    audioViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(audioViewport);

    midiContent = std::make_unique<MidiListContent>(*this);
    midiViewport.setViewedComponent(midiContent.get(), false);
    midiViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(midiViewport);

    rebuildStripComponents();
}

TrackMixerPanel::~TrackMixerPanel() = default;

void TrackMixerPanel::setTrackDefinitions(const std::vector<AudioTrackDefinition>& newAudioDefs,
                                          const std::vector<MidiTrackDefinition>& newMidiDefs)
{
    audioDefs = newAudioDefs;
    midiDefs  = newMidiDefs;
    if (audioDefs.size() > kMaxAudioTrackSlots)
        audioDefs.resize(kMaxAudioTrackSlots);
    if (midiDefs.size() > kMaxMidiTrackSlots)
        midiDefs.resize(kMaxMidiTrackSlots);

    engine.configureTrackDefinitions(audioDefs, midiDefs);
    rebuildStripComponents();
    refreshSongMetadata();
    layoutInternalLists();
}

void TrackMixerPanel::updateGainLabelText(size_t trackIdx)
{
    if (trackIdx >= audioStrips.size() || audioStrips[trackIdx].gainValueLabel == nullptr)
        return;

    const float db = engine.getAudioTrackGainDb(trackIdx);
    juce::String txt;
    if (db <= StageEngine::kMinGainDb + 0.25f)
        txt = "Aus";
    else if (db > 0.04f)
        txt = "+" + juce::String(db, 1) + " dB";
    else
        txt = juce::String(db, 1) + " dB";

    audioStrips[trackIdx].gainValueLabel->setText(txt, juce::dontSendNotification);
}

void TrackMixerPanel::rebuildStripComponents()
{
    audioContent->removeAllChildren();
    midiContent->removeAllChildren();
    audioStrips.clear();
    midiStrips.clear();

    audioStrips.resize(audioDefs.size());
    for (size_t i = 0; i < audioDefs.size(); ++i)
    {
        auto& strip = audioStrips[i];
        const auto& def = audioDefs[i];

        strip.meter = std::make_unique<LevelMeterComponent>(def.isStereo);
        audioContent->addAndMakeVisible(*strip.meter);

        strip.editBtn = std::make_unique<juce::TextButton>("Edit");
        strip.editBtn->setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
        strip.editBtn->setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
        strip.editBtn->setTooltip(utf8("Audiospur bearbeiten (Bezeichnung & Schlüsselwörter)"));
        strip.editBtn->onClick = [this, i]()
        {
            juce::MessageManager::callAsync([this, i]() { promptEditAudioTrack(i); });
        };
        audioContent->addAndMakeVisible(*strip.editBtn);

        strip.modeBtn = std::make_unique<juce::TextButton>(def.isStereo ? "STEREO" : "MONO");
        strip.modeBtn->setColour(juce::TextButton::buttonColourId,
                                 def.isStereo ? StageColours::accentCyan.darker(0.45f)
                                              : StageColours::warningAmber.darker(0.35f));
        strip.modeBtn->setColour(juce::TextButton::textColourOffId,
                                 def.isStereo ? StageColours::accentCyan.brighter(0.4f)
                                              : StageColours::warningAmber.brighter(0.4f));
        strip.modeBtn->setTooltip(utf8("Klicken, um diese Audiospur zwischen Stereo (Ausgangspaar) und Mono (Einzelausgang) umzuschalten"));
        strip.modeBtn->onClick = [this, i]()
        {
            juce::MessageManager::callAsync([this, i]() { toggleAudioTrackStereoMode(i); });
        };
        audioContent->addAndMakeVisible(*strip.modeBtn);

        strip.outputBox = std::make_unique<juce::ComboBox>();
        strip.outputBox->onChange = [this, i]()
        {
            if (suppressCallbacks || i >= audioStrips.size())
                return;
            const int selectedId = audioStrips[i].outputBox->getSelectedId();
            const int firstCh = (selectedId >= 100) ? (selectedId - 100) : -1;
            engine.setAudioTrackOutputChannel(i, firstCh);
            notifyConfigChanged();
        };
        audioContent->addAndMakeVisible(*strip.outputBox);

        // Lautstärke-Regler pro Audiospur (-60 dB .. +6 dB, Doppelklick = 0.0 dB)
        strip.gainSlider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
        strip.gainSlider->setRange(StageEngine::kMinGainDb, StageEngine::kMaxGainDb, 0.1);
        strip.gainSlider->setSkewFactorFromMidPoint(-12.0);
        strip.gainSlider->setDoubleClickReturnValue(true, 0.0);
        strip.gainSlider->setValue(engine.getAudioTrackGainDb(i), juce::dontSendNotification);
        strip.gainSlider->setColour(juce::Slider::trackColourId, StageColours::accentCyan);
        strip.gainSlider->setColour(juce::Slider::thumbColourId, StageColours::textPrimary);
        strip.gainSlider->setTooltip(utf8("Spur-Lautstärke (-60 dB bis +6 dB, Doppelklick setzt auf 0.0 dB zurück)"));
        strip.gainSlider->onValueChange = [this, i]()
        {
            if (suppressCallbacks || i >= audioStrips.size())
                return;
            const float db = static_cast<float>(audioStrips[i].gainSlider->getValue());
            engine.setAudioTrackGainDb(i, db);
            updateGainLabelText(i);
            notifyConfigChanged();
        };
        audioContent->addAndMakeVisible(*strip.gainSlider);

        strip.gainValueLabel = std::make_unique<juce::Label>();
        strip.gainValueLabel->setJustificationType(juce::Justification::centredRight);
        strip.gainValueLabel->setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
        strip.gainValueLabel->setColour(juce::Label::textColourId, StageColours::textMuted);
        updateGainLabelText(i);
        audioContent->addAndMakeVisible(*strip.gainValueLabel);

        strip.muteBtn = std::make_unique<juce::TextButton>("M");
        strip.muteBtn->setClickingTogglesState(true);
        strip.muteBtn->setToggleState(engine.isAudioTrackMuted(i), juce::dontSendNotification);
        strip.muteBtn->setTooltip("Spur stummschalten (Mute)");
        strip.muteBtn->onClick = [this, i]()
        {
            if (i >= audioStrips.size()) return;
            engine.setAudioTrackMuted(i, audioStrips[i].muteBtn->getToggleState());
            updateMuteSoloButtonColours(i);
            notifyConfigChanged();
        };
        audioContent->addAndMakeVisible(*strip.muteBtn);

        strip.soloBtn = std::make_unique<juce::TextButton>("S");
        strip.soloBtn->setClickingTogglesState(true);
        strip.soloBtn->setToggleState(engine.isAudioTrackSoloed(i), juce::dontSendNotification);
        strip.soloBtn->setTooltip(utf8("Spur einzeln vorhören (Solo)"));
        strip.soloBtn->onClick = [this, i]()
        {
            if (i >= audioStrips.size()) return;
            engine.setAudioTrackSoloed(i, audioStrips[i].soloBtn->getToggleState());
            updateMuteSoloButtonColours(i);
        };
        audioContent->addAndMakeVisible(*strip.soloBtn);

        if (!def.isBuiltIn)
        {
            strip.removeBtn = std::make_unique<juce::TextButton>("x");
            strip.removeBtn->setColour(juce::TextButton::textColourOffId, StageColours::stopRed);
            strip.removeBtn->setTooltip(utf8("Benutzerdefinierte Audiospur entfernen"));
            strip.removeBtn->onClick = [this, i]()
            {
                juce::MessageManager::callAsync([this, i]() { removeCustomAudioTrack(i); });
            };
            audioContent->addAndMakeVisible(*strip.removeBtn);
        }

        updateMuteSoloButtonColours(i);
    }

    midiStrips.resize(midiDefs.size());
    for (size_t m = 0; m < midiDefs.size(); ++m)
    {
        auto& strip = midiStrips[m];
        const auto& def = midiDefs[m];

        strip.channelBox = std::make_unique<juce::ComboBox>();
        strip.channelBox->addItem("Original (.mid)", 1);
        for (int ch = 1; ch <= 16; ++ch)
            strip.channelBox->addItem("Kanal " + juce::String(ch), ch + 1);

        strip.channelBox->setSelectedId(engine.getMidiDispatcher().getTrackChannelOverride(m) + 1,
                                        juce::dontSendNotification);
        strip.channelBox->onChange = [this, m]()
        {
            if (suppressCallbacks || m >= midiStrips.size())
                return;
            const int selId = midiStrips[m].channelBox->getSelectedId();
            engine.getMidiDispatcher().setTrackChannelOverride(m, juce::jlimit(0, 16, selId - 1));
            notifyConfigChanged();
        };
        midiContent->addAndMakeVisible(*strip.channelBox);

        strip.portBox = std::make_unique<juce::ComboBox>();
        strip.portBox->onChange = [this, m]()
        {
            if (suppressCallbacks || m >= midiStrips.size())
                return;
            const int selIdx = midiStrips[m].portBox->getSelectedItemIndex();
            juce::String portId;
            if (selIdx >= 0 && static_cast<size_t>(selIdx) < midiStrips[m].itemPortIds.size())
                portId = midiStrips[m].itemPortIds[static_cast<size_t>(selIdx)];

            engine.getMidiDispatcher().setTrackOutputPort(m, portId);
            notifyConfigChanged();
        };
        midiContent->addAndMakeVisible(*strip.portBox);

        if (!def.isBuiltIn)
        {
            strip.removeBtn = std::make_unique<juce::TextButton>("x");
            strip.removeBtn->setColour(juce::TextButton::textColourOffId, StageColours::stopRed);
            strip.removeBtn->setTooltip(utf8("Benutzerdefinierte MIDI-Spur entfernen"));
            strip.removeBtn->onClick = [this, m]()
            {
                juce::MessageManager::callAsync([this, m]() { removeCustomMidiTrack(m); });
            };
            midiContent->addAndMakeVisible(*strip.removeBtn);
        }
    }

    rebuildAudioOutputChoices();
    rebuildMidiOutputChoices();
    applyLiveLockToStrips();
}

void TrackMixerPanel::setLiveLockEnabled(bool locked)
{
    liveLockActive = locked;
    addAudioTrackBtn.setEnabled(!locked);
    stagePresetBtn.setEnabled(!locked);
    mixdownPresetBtn.setEnabled(!locked);
    addMidiTrackBtn.setEnabled(!locked);
    rescanMidiBtn.setEnabled(!locked);
    applyLiveLockToStrips();
}

void TrackMixerPanel::applyLiveLockToStrips()
{
    const bool en = !liveLockActive;
    for (auto& strip : audioStrips)
    {
        if (strip.editBtn != nullptr)    strip.editBtn->setEnabled(en);
        if (strip.modeBtn != nullptr)    strip.modeBtn->setEnabled(en);
        if (strip.outputBox != nullptr)  strip.outputBox->setEnabled(en);
        if (strip.gainSlider != nullptr) strip.gainSlider->setEnabled(en);
        if (strip.removeBtn != nullptr)  strip.removeBtn->setEnabled(en);
    }
    for (auto& strip : midiStrips)
    {
        if (strip.portBox != nullptr)    strip.portBox->setEnabled(en);
        if (strip.channelBox != nullptr) strip.channelBox->setEnabled(en);
        if (strip.removeBtn != nullptr)  strip.removeBtn->setEnabled(en);
    }
}

void TrackMixerPanel::promptAddAudioTrack()
{
    if (audioDefs.size() >= kMaxAudioTrackSlots)
        return;

    auto* aw = new juce::AlertWindow(utf8("Neue Audiospur hinzufügen"),
                                     utf8("Lege Name, Dateinamen-Suchbegriffe (z. B. keys, synth) und Kanalmodus fest:"),
                                     juce::MessageBoxIconType::NoIcon,
                                     this);
    aw->addTextEditor("name", "Keys", "Anzeigename:");
    aw->addTextEditor("stems", "keys, keyboard", utf8("Dateinamen im Song-Ordner (kommagetrennt, ohne .wav/.mp3):"));
    aw->addComboBox("mode", { utf8("Stereo (Ausgangspaar, z. B. Out 9/10)"), utf8("Mono (Einzelausgang)") }, "Spur-Typ:");
    aw->addButton(utf8("Hinzufügen"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int result)
    {
        if (result == 1 && audioDefs.size() < kMaxAudioTrackSlots)
        {
            const juce::String name = aw->getTextEditorContents("name").trim();
            const juce::String stemsRaw = aw->getTextEditorContents("stems").trim();
            const bool stereo = (aw->getComboBoxComponent("mode")->getSelectedItemIndex() == 0);

            if (name.isNotEmpty())
            {
                AudioTrackDefinition def;
                def.id = "custom_audio_" + juce::String(juce::Time::currentTimeMillis());
                def.displayName = name;
                def.description = stereo ? utf8("Zusatzspur (Stereo)") : utf8("Zusatzspur (Mono)");
                def.isStereo = stereo;
                def.defaultFirstOutputCh = -1;
                def.isBuiltIn = false;

                def.matchStems.addTokens(stemsRaw, ",;", "\"");
                def.matchStems.trim();
                def.matchStems.removeEmptyStrings();
                if (def.matchStems.isEmpty())
                    def.matchStems.add(name.toLowerCase());

                const size_t newIdx = audioDefs.size();
                audioDefs.push_back(std::move(def));
                engine.setAudioTrackOutputChannel(newIdx, 0);
                engine.setAudioTrackGainDb(newIdx, 0.0f);
                engine.setAudioTrackMuted(newIdx, false);
                engine.configureTrackDefinitions(audioDefs, midiDefs);

                rebuildStripComponents();
                layoutInternalLists();
                notifyConfigChanged();
                if (onTrackStructureChanged)
                    onTrackStructureChanged();
            }
        }
    }), true);
}

void TrackMixerPanel::promptEditAudioTrack(size_t index)
{
    if (liveLockActive || index >= audioDefs.size())
        return;

    auto* aw = new juce::AlertWindow(utf8("Audiospur bearbeiten"),
                                     utf8("Bearbeite Bezeichnung und Datei-Schlüsselwörter (kommagetrennt, ohne .wav/.mp3):"),
                                     juce::MessageBoxIconType::NoIcon,
                                     this);
    aw->addTextEditor("name", audioDefs[index].displayName, "Bezeichnung:");
    aw->addTextEditor("stems", audioDefs[index].matchStems.joinIntoString(", "), utf8("Schlüsselwörter (kommagetrennt):"));
    aw->addButton(utf8("Speichern"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, index](int result)
    {
        if (result == 1 && !liveLockActive && index < audioDefs.size())
        {
            const juce::String name = aw->getTextEditorContents("name").trim();
            const juce::String stemsRaw = aw->getTextEditorContents("stems").trim();

            if (name.isNotEmpty())
                audioDefs[index].displayName = name;

            juce::StringArray parsedStems;
            parsedStems.addTokens(stemsRaw, ",;", "\"");
            parsedStems.trim();
            parsedStems.removeEmptyStrings();
            if (parsedStems.isEmpty())
                parsedStems.add(audioDefs[index].displayName.toLowerCase());
            audioDefs[index].matchStems = std::move(parsedStems);

            engine.configureTrackDefinitions(audioDefs, midiDefs);
            refreshSongMetadata();
            audioContent->repaint();
            notifyConfigChanged();
            if (onTrackStructureChanged)
                onTrackStructureChanged();
        }
    }), true);
}

void TrackMixerPanel::promptAddMidiTrack()
{
    if (midiDefs.size() >= kMaxMidiTrackSlots)
        return;

    auto* aw = new juce::AlertWindow(utf8("Neue MIDI-Spur hinzufügen"),
                                     utf8("Lege Anzeigename und Dateinamen-Suchbegriffe (z. B. kemper, git) für .mid-Dateien fest:"),
                                     juce::MessageBoxIconType::NoIcon,
                                     this);
    aw->addTextEditor("name", "Kemper", "Anzeigename:");
    aw->addTextEditor("stems", "kemper", utf8("Dateinamen im Song-Ordner (kommagetrennt, ohne .mid):"));
    aw->addButton(utf8("Hinzufügen"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int result)
    {
        if (result == 1 && midiDefs.size() < kMaxMidiTrackSlots)
        {
            const juce::String name = aw->getTextEditorContents("name").trim();
            const juce::String stemsRaw = aw->getTextEditorContents("stems").trim();

            if (name.isNotEmpty())
            {
                MidiTrackDefinition def;
                def.id = "custom_midi_" + juce::String(juce::Time::currentTimeMillis());
                def.displayName = name;
                def.description = utf8("Zusatz-MIDI");
                def.isBuiltIn = false;

                def.matchStems.addTokens(stemsRaw, ",;", "\"");
                def.matchStems.trim();
                def.matchStems.removeEmptyStrings();
                if (def.matchStems.isEmpty())
                    def.matchStems.add(name.toLowerCase());

                const size_t newIdx = midiDefs.size();
                midiDefs.push_back(std::move(def));
                engine.getMidiDispatcher().setTrackOutputPort(newIdx, {});
                engine.getMidiDispatcher().setTrackChannelOverride(newIdx, 0);
                engine.configureTrackDefinitions(audioDefs, midiDefs);

                rebuildStripComponents();
                layoutInternalLists();
                notifyConfigChanged();
                if (onTrackStructureChanged)
                    onTrackStructureChanged();
            }
        }
    }), true);
}

void TrackMixerPanel::toggleAudioTrackStereoMode(size_t index)
{
    if (index >= audioDefs.size())
        return;

    audioDefs[index].isStereo = !audioDefs[index].isStereo;

    // Beim Wechsel Mono -> Stereo ggf. ungeraden Kanal auf den Anfang des Stereo-Paars ausrichten
    if (audioDefs[index].isStereo)
    {
        const int curCh = engine.getAudioTrackOutputChannel(index);
        if (curCh > 0 && (curCh % 2) == 1)
            engine.setAudioTrackOutputChannel(index, curCh - 1);
    }

    engine.configureTrackDefinitions(audioDefs, midiDefs);
    rebuildStripComponents();
    rebuildAudioOutputChoices();
    refreshSongMetadata();
    layoutInternalLists();
    notifyConfigChanged();
    if (onTrackStructureChanged)
        onTrackStructureChanged();
}

void TrackMixerPanel::removeCustomAudioTrack(size_t index)
{
    if (index >= audioDefs.size() || audioDefs[index].isBuiltIn)
        return;

    const juce::String trackName = audioDefs[index].displayName;
    auto* aw = new juce::AlertWindow(
        utf8("Audiospur entfernen?"),
        utf8("Möchtest du die Audiospur \"") + trackName + utf8("\" wirklich löschen?"),
        juce::MessageBoxIconType::WarningIcon,
        this);
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton(utf8("Löschen"), 1);

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, index](int res)
    {
        if (res != 1 || index >= audioDefs.size() || audioDefs[index].isBuiltIn)
            return;

        for (size_t i = index; i + 1 < audioDefs.size(); ++i)
        {
            engine.setAudioTrackOutputChannel(i, engine.getAudioTrackOutputChannel(i + 1));
            engine.setAudioTrackGainDb(i, engine.getAudioTrackGainDb(i + 1));
            engine.setAudioTrackMuted(i, engine.isAudioTrackMuted(i + 1));
            engine.setAudioTrackSoloed(i, engine.isAudioTrackSoloed(i + 1));
        }
        engine.setAudioTrackOutputChannel(audioDefs.size() - 1, -1);
        engine.setAudioTrackGainDb(audioDefs.size() - 1, 0.0f);
        engine.setAudioTrackMuted(audioDefs.size() - 1, false);
        engine.setAudioTrackSoloed(audioDefs.size() - 1, false);

        audioDefs.erase(audioDefs.begin() + static_cast<std::ptrdiff_t>(index));
        engine.configureTrackDefinitions(audioDefs, midiDefs);

        rebuildStripComponents();
        layoutInternalLists();
        notifyConfigChanged();
        if (onTrackStructureChanged)
            onTrackStructureChanged();
    }), true);
}

void TrackMixerPanel::removeCustomMidiTrack(size_t index)
{
    if (index >= midiDefs.size() || midiDefs[index].isBuiltIn)
        return;

    const juce::String trackName = midiDefs[index].displayName;
    auto* aw = new juce::AlertWindow(
        utf8("MIDI-Spur entfernen?"),
        utf8("Möchtest du die MIDI-Spur \"") + trackName + utf8("\" wirklich löschen?"),
        juce::MessageBoxIconType::WarningIcon,
        this);
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton(utf8("Löschen"), 1);

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, index](int res)
    {
        if (res != 1 || index >= midiDefs.size() || midiDefs[index].isBuiltIn)
            return;

        auto& disp = engine.getMidiDispatcher();
        for (size_t i = index; i + 1 < midiDefs.size(); ++i)
        {
            disp.setTrackOutputPort(i, disp.getTrackOutputPort(i + 1));
            disp.setTrackChannelOverride(i, disp.getTrackChannelOverride(i + 1));
        }
        disp.setTrackOutputPort(midiDefs.size() - 1, {});
        disp.setTrackChannelOverride(midiDefs.size() - 1, 0);

        midiDefs.erase(midiDefs.begin() + static_cast<std::ptrdiff_t>(index));
        engine.configureTrackDefinitions(audioDefs, midiDefs);

        rebuildStripComponents();
        layoutInternalLists();
        notifyConfigChanged();
        if (onTrackStructureChanged)
            onTrackStructureChanged();
    }), true);
}

void TrackMixerPanel::updateMuteSoloButtonColours(size_t trackIdx)
{
    if (trackIdx >= audioStrips.size())
        return;
    auto& strip = audioStrips[trackIdx];

    strip.muteBtn->setColour(juce::TextButton::buttonOnColourId, StageColours::muteActive);
    strip.muteBtn->setColour(juce::TextButton::textColourOnId, StageColours::textPrimary);
    strip.muteBtn->setColour(juce::TextButton::buttonColourId, StageColours::bgMain);

    strip.soloBtn->setColour(juce::TextButton::buttonOnColourId, StageColours::soloActive);
    strip.soloBtn->setColour(juce::TextButton::textColourOnId, StageColours::bgMain);
    strip.soloBtn->setColour(juce::TextButton::buttonColourId, StageColours::bgMain);
}

void TrackMixerPanel::notifyConfigChanged()
{
    if (!suppressCallbacks && onConfigurationChanged)
        onConfigurationChanged();
}

void TrackMixerPanel::rebuildAudioOutputChoices()
{
    juce::ScopedValueSetter<bool> guard(suppressCallbacks, true);

    juce::StringArray hwChannelNames;
    if (auto* dev = deviceManager.getCurrentAudioDevice())
        hwChannelNames = dev->getOutputChannelNames();

    const int activeHwCount = hwChannelNames.size();
    const int displayMaxChannels = std::max(16, activeHwCount);

    for (size_t i = 0; i < audioStrips.size() && i < audioDefs.size(); ++i)
    {
        auto& box = *audioStrips[i].outputBox;
        const bool isStereo = audioDefs[i].isStereo;
        const int assignedFirstCh = engine.getAudioTrackOutputChannel(i);

        box.clear(juce::dontSendNotification);
        box.addItem("Kein Ausgang (Aus)", 1);

        if (!isStereo)
        {
            for (int ch = 0; ch < displayMaxChannels; ++ch)
            {
                juce::String label = "Out " + juce::String(ch + 1);
                if (ch < activeHwCount && hwChannelNames[ch].isNotEmpty())
                    label += "  (" + hwChannelNames[ch] + ")";
                else if (activeHwCount > 0 && ch >= activeHwCount)
                    label += "  [Inaktiv]";
                box.addItem(label, 100 + ch);
            }
        }
        else
        {
            for (int ch = 0; ch + 1 < displayMaxChannels; ch += 2)
            {
                juce::String label = "Out " + juce::String(ch + 1) + "/" + juce::String(ch + 2);
                if (activeHwCount > 0 && (ch + 1) >= activeHwCount)
                    label += "  [Inaktiv]";
                box.addItem(label, 100 + ch);
            }

            if (assignedFirstCh >= 0 && (assignedFirstCh % 2) == 1)
                box.addItem("Out " + juce::String(assignedFirstCh + 1) + "/" + juce::String(assignedFirstCh + 2),
                            100 + assignedFirstCh);
        }

        box.setSelectedId((assignedFirstCh >= 0) ? (100 + assignedFirstCh) : 1, juce::dontSendNotification);
        audioStrips[i].gainSlider->setValue(engine.getAudioTrackGainDb(i), juce::dontSendNotification);
        updateGainLabelText(i);
        audioStrips[i].muteBtn->setToggleState(engine.isAudioTrackMuted(i), juce::dontSendNotification);
        audioStrips[i].soloBtn->setToggleState(engine.isAudioTrackSoloed(i), juce::dontSendNotification);
        updateMuteSoloButtonColours(i);
    }
}

void TrackMixerPanel::rebuildMidiOutputChoices()
{
    juce::ScopedValueSetter<bool> guard(suppressCallbacks, true);
    const auto availablePorts = engine.getMidiDispatcher().getAvailableOutputPorts();

    for (size_t m = 0; m < midiStrips.size(); ++m)
    {
        auto& strip = midiStrips[m];
        const juce::String currentId = engine.getMidiDispatcher().getTrackOutputPort(m);

        strip.portBox->clear(juce::dontSendNotification);
        strip.itemPortIds.clear();

        strip.portBox->addItem("Kein MIDI-Out", 1);
        strip.itemPortIds.push_back({});

        int selectedIndex = 0;
        int nextItemId = 2;

        for (const auto& port : availablePorts)
        {
            strip.portBox->addItem(port.displayName, nextItemId++);
            strip.itemPortIds.push_back(port.identifier);
            if (port.identifier == currentId && currentId.isNotEmpty())
                selectedIndex = static_cast<int>(strip.itemPortIds.size()) - 1;
        }

        if (currentId.isNotEmpty() && selectedIndex == 0)
        {
            strip.portBox->addItem("[Nicht verbunden] " + currentId, nextItemId++);
            strip.itemPortIds.push_back(currentId);
            selectedIndex = static_cast<int>(strip.itemPortIds.size()) - 1;
        }

        strip.portBox->setSelectedItemIndex(selectedIndex, juce::dontSendNotification);
        strip.channelBox->setSelectedId(engine.getMidiDispatcher().getTrackChannelOverride(m) + 1,
                                        juce::dontSendNotification);
    }
}

void TrackMixerPanel::applyStageDefaultRouting()
{
    int nextFreeChannel = 0;
    for (size_t i = 0; i < audioDefs.size(); ++i)
    {
        if (audioDefs[i].isStereo && (nextFreeChannel % 2 == 1))
            ++nextFreeChannel;
        engine.setAudioTrackOutputChannel(i, nextFreeChannel);
        nextFreeChannel += audioDefs[i].isStereo ? 2 : 1;
    }

    rebuildAudioOutputChoices();
    notifyConfigChanged();
}

void TrackMixerPanel::applyStereoMixdownRouting()
{
    for (size_t i = 0; i < audioDefs.size(); ++i)
        engine.setAudioTrackOutputChannel(i, 0);

    rebuildAudioOutputChoices();
    notifyConfigChanged();
}

void TrackMixerPanel::refreshSongMetadata()
{
    const SongData* song = engine.getCurrentSong();

    for (size_t i = 0; i < audioStrips.size(); ++i)
    {
        auto& strip = audioStrips[i];
        strip.meter->reset();

        if (song != nullptr && i < song->numAudioTracks && song->audioTracks[i].loaded)
        {
            const auto& td = song->audioTracks[i];
            strip.isLoaded = true;
            strip.fileStatusText = td.fileName + utf8("  •  ")
                                 + juce::String(td.originalSampleRate / 1000.0, 1) + " kHz";
        }
        else
        {
            strip.isLoaded = false;
            strip.fileStatusText = "Nicht im Ordner (" + audioDefs[i].matchStems[0] + ")";
        }
    }

    for (size_t m = 0; m < midiStrips.size(); ++m)
    {
        auto& strip = midiStrips[m];
        strip.ledBrightness = 0.0f;
        strip.sentCount = 0;
        strip.lastMsgText = "Bereit";

        if (song != nullptr && m < song->numMidiTracks && song->midiTracks[m].loaded)
        {
            const auto& md = song->midiTracks[m];
            strip.isLoaded = true;
            strip.fileStatusText = md.fileName + utf8("  •  ") + juce::String(md.events.size()) + " Events";
        }
        else
        {
            strip.isLoaded = false;
            strip.fileStatusText = "Nicht im Ordner (" + midiDefs[m].matchStems[0] + ".mid)";
        }
    }

    audioContent->repaint();
    midiContent->repaint();
}

void TrackMixerPanel::updateLiveTelemetry()
{
    for (size_t i = 0; i < audioStrips.size(); ++i)
    {
        const auto peaks = engine.consumeAudioTrackPeakLevels(i);
        audioStrips[i].meter->pushLevels(peaks.left, peaks.right);
    }

    bool midiDirty = false;
    auto& dispatcher = engine.getMidiDispatcher();

    for (size_t m = 0; m < midiStrips.size(); ++m)
    {
        auto& strip = midiStrips[m];
        const float pulse = dispatcher.consumeActivityPulse(m);
        const float nextBrightness = std::max(pulse, strip.ledBrightness * 0.82f);

        if (std::abs(nextBrightness - strip.ledBrightness) > 0.01f)
        {
            strip.ledBrightness = (nextBrightness < 0.02f) ? 0.0f : nextBrightness;
            midiDirty = true;
        }

        const uint32_t count = dispatcher.getSentEventCount(m);
        if (count != strip.sentCount)
        {
            strip.sentCount = count;
            strip.lastMsgText = MidiOutputDispatcher::formatPackedMessage(dispatcher.getLastPackedMessage(m));
            midiDirty = true;
        }
    }

    if (midiDirty && midiSectionVisible)
    {
        if (midiSectionCollapsed)
            repaint(midiSectionBounds);
        else
            midiContent->repaint();
    }
}

void TrackMixerPanel::setMidiSectionCollapsed(bool shouldCollapse, bool notify)
{
    if (midiSectionCollapsed == shouldCollapse)
        return;

    midiSectionCollapsed = shouldCollapse;
    toggleMidiCollapseBtn.setButtonText(midiSectionCollapsed ? utf8("▸ Aufklappen") : utf8("▾ Einklappen"));
    const bool showMidiControls = midiSectionVisible && !midiSectionCollapsed;
    midiViewport.setVisible(showMidiControls);
    addMidiTrackBtn.setVisible(showMidiControls);
    rescanMidiBtn.setVisible(showMidiControls);

    resized();
    repaint();

    if (notify && onMidiCollapseChanged)
        onMidiCollapseChanged(midiSectionCollapsed);
}

void TrackMixerPanel::setMidiSectionVisible(bool shouldShow)
{
    if (midiSectionVisible == shouldShow)
        return;

    midiSectionVisible = shouldShow;
    toggleMidiCollapseBtn.setVisible(midiSectionVisible);
    const bool showMidiControls = midiSectionVisible && !midiSectionCollapsed;
    midiViewport.setVisible(showMidiControls);
    addMidiTrackBtn.setVisible(showMidiControls);
    rescanMidiBtn.setVisible(showMidiControls);

    resized();
    repaint();
}

void TrackMixerPanel::mouseDown(const juce::MouseEvent& event)
{
    if (midiSectionVisible && midiHeaderClickBounds.contains(event.getPosition()))
        setMidiSectionCollapsed(!midiSectionCollapsed, true);
}

void TrackMixerPanel::fillLiveTelemetrySnapshot(std::vector<float>& outLeft,
                                                std::vector<float>& outRight,
                                                std::vector<float>& outMidiLeds,
                                                float& outMaxMidiLed) const
{
    outLeft.resize(audioStrips.size());
    outRight.resize(audioStrips.size());
    for (size_t i = 0; i < audioStrips.size(); ++i)
    {
        outLeft[i] = audioStrips[i].meter->getLevelL();
        outRight[i] = audioStrips[i].meter->getLevelR();
    }

    outMidiLeds.resize(midiStrips.size());
    float maxMidi = 0.0f;
    for (size_t m = 0; m < midiStrips.size(); ++m)
    {
        outMidiLeds[m] = midiStrips[m].ledBrightness;
        maxMidi = std::max(maxMidi, midiStrips[m].ledBrightness);
    }
    outMaxMidiLed = maxMidi;
}

void TrackMixerPanel::layoutInternalLists()
{
    const int audioW = std::max(300, audioViewport.getMaximumVisibleWidth());
    constexpr int audioRowH = 44;
    constexpr int rowGap = 4;
    const int totalAudioH = std::max(audioViewport.getHeight(),
                                     static_cast<int>(audioStrips.size()) * (audioRowH + rowGap));
    audioContent->setSize(audioW, totalAudioH);

    int ay = 0;
    for (size_t i = 0; i < audioStrips.size(); ++i)
    {
        auto row = juce::Rectangle<int>(0, ay, audioW, audioRowH);
        ay += audioRowH + rowGap;
        audioStrips[i].rowBounds = row;

        auto content = row.reduced(10, 5);
        content.removeFromLeft(156); // Spur-Name + Datei-Info

        audioStrips[i].editBtn->setBounds(content.removeFromLeft(40).withSizeKeepingCentre(38, 26));
        content.removeFromLeft(6);
        audioStrips[i].modeBtn->setBounds(content.removeFromLeft(62).withSizeKeepingCentre(58, 26));
        content.removeFromLeft(6);
        audioStrips[i].outputBox->setBounds(content.removeFromLeft(156).withSizeKeepingCentre(152, 28));
        content.removeFromLeft(6);
        audioStrips[i].muteBtn->setBounds(content.removeFromLeft(32).withSizeKeepingCentre(30, 28));
        content.removeFromLeft(4);
        audioStrips[i].soloBtn->setBounds(content.removeFromLeft(32).withSizeKeepingCentre(30, 28));
        content.removeFromLeft(8);

        // Lautstärke-Fader + dB-Anzeige
        audioStrips[i].gainSlider->setBounds(content.removeFromLeft(118).withSizeKeepingCentre(115, 26));
        audioStrips[i].gainValueLabel->setBounds(content.removeFromLeft(56));
        content.removeFromLeft(8);

        if (audioStrips[i].removeBtn != nullptr)
        {
            audioStrips[i].removeBtn->setBounds(content.removeFromRight(28).withSizeKeepingCentre(26, 26));
            content.removeFromRight(6);
        }

        audioStrips[i].meter->setBounds(content.reduced(0, 4));
    }

    const int midiW = std::max(300, midiViewport.getMaximumVisibleWidth());
    constexpr int midiRowH = 44;
    const int totalMidiH = std::max(midiViewport.getHeight(),
                                    static_cast<int>(midiStrips.size()) * (midiRowH + rowGap));
    midiContent->setSize(midiW, totalMidiH);

    int my = 0;
    for (size_t m = 0; m < midiStrips.size(); ++m)
    {
        auto row = juce::Rectangle<int>(0, my, midiW, midiRowH);
        my += midiRowH + rowGap;
        midiStrips[m].rowBounds = row;

        auto content = row.reduced(10, 5);
        content.removeFromLeft(230);

        midiStrips[m].portBox->setBounds(content.removeFromLeft(228).withSizeKeepingCentre(224, 28));
        content.removeFromLeft(8);
        midiStrips[m].channelBox->setBounds(content.removeFromLeft(132).withSizeKeepingCentre(128, 28));

        if (midiStrips[m].removeBtn != nullptr)
            midiStrips[m].removeBtn->setBounds(content.removeFromRight(28).withSizeKeepingCentre(26, 26));
    }

    audioContent->repaint();
    midiContent->repaint();
}

void TrackMixerPanel::resized()
{
    auto total = getLocalBounds();
    const int gap = 8;

    constexpr int kCollapsedMidiHeight = 40;
    if (!midiSectionVisible)
    {
        audioSectionBounds = total;
        midiSectionBounds = {};
        midiHeaderClickBounds = {};
    }
    else if (midiSectionCollapsed)
    {
        const int midiH = std::min(kCollapsedMidiHeight, std::max(32, total.getHeight() / 3));
        midiSectionBounds = total.removeFromBottom(midiH);
        total.removeFromBottom(gap);
        audioSectionBounds = total;
    }
    else
    {
        const int idealMidiH = 48 + static_cast<int>(midiStrips.size()) * 48;
        const int maxMidiH   = std::max(108, static_cast<int>(total.getHeight() * 0.42f));
        const int midiH      = juce::jlimit(96, maxMidiH, idealMidiH);
        const int audioH     = std::max(120, total.getHeight() - midiH - gap);

        audioSectionBounds = total.removeFromTop(audioH);
        total.removeFromTop(gap);
        midiSectionBounds = total;
    }

    auto audioInner = audioSectionBounds.reduced(12, 8);
    auto audioHeader = audioInner.removeFromTop(28);
    mixdownPresetBtn.setBounds(audioHeader.removeFromRight(142));
    audioHeader.removeFromRight(6);
    stagePresetBtn.setBounds(audioHeader.removeFromRight(142));
    audioHeader.removeFromRight(6);
    addAudioTrackBtn.setBounds(audioHeader.removeFromRight(112));

    audioInner.removeFromTop(5);
    audioViewport.setBounds(audioInner);

    if (midiSectionVisible)
    {
        auto midiInner = midiSectionBounds.reduced(12, midiSectionCollapsed ? 6 : 8);
        auto midiHeader = midiInner.removeFromTop(28);
        midiHeaderClickBounds = midiHeader;

        toggleMidiCollapseBtn.setBounds(midiHeader.removeFromRight(106));
        if (!midiSectionCollapsed)
        {
            midiHeader.removeFromRight(6);
            rescanMidiBtn.setBounds(midiHeader.removeFromRight(170));
            midiHeader.removeFromRight(6);
            addMidiTrackBtn.setBounds(midiHeader.removeFromRight(106));

            midiInner.removeFromTop(5);
            midiViewport.setBounds(midiInner);
        }
    }

    layoutInternalLists();
}

void TrackMixerPanel::paint(juce::Graphics& g)
{
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(audioSectionBounds.toFloat(), 10.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(audioSectionBounds.toFloat().reduced(0.5f), 10.0f, 1.2f);

    auto audioTitleArea = audioSectionBounds.reduced(14, 8).removeFromTop(28);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
    g.drawText(utf8("AUDIOSPUREN, LAUTSTÄRKE & ROUTING (") + juce::String(audioDefs.size()) + ")",
               audioTitleArea, juce::Justification::centredLeft, false);

    if (!midiSectionVisible)
        return;

    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(midiSectionBounds.toFloat(), 10.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(midiSectionBounds.toFloat().reduced(0.5f), 10.0f, 1.2f);

    auto midiTitleArea = midiSectionBounds.reduced(14, midiSectionCollapsed ? 6 : 8).removeFromTop(28);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.0f).withStyle("Bold")));
    const juce::String midiTitle = (midiSectionCollapsed ? utf8("▸ ") : utf8("▾ "))
                                 + juce::String("MIDI-SPUREN & PORT-ROUTING (")
                                 + juce::String(midiDefs.size()) + ")";
    g.drawText(midiTitle, midiTitleArea.removeFromLeft(310), juce::Justification::centredLeft, true);

    // Auch im eingeklappten Zustand bleiben Live-MIDI-Aktivitäts-LEDs für jede Spur sichtbar!
    if (midiSectionCollapsed && !midiStrips.empty())
    {
        midiTitleArea.removeFromRight(114); // Platz für Aufklapp-Button rechts
        g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
        for (size_t m = 0; m < midiStrips.size() && m < midiDefs.size(); ++m)
        {
            if (midiTitleArea.getWidth() < 70)
                break;

            auto ledRect = midiTitleArea.removeFromLeft(13).withSizeKeepingCentre(9, 9).toFloat();
            g.setColour(juce::Colour(0xff1e293b).interpolatedWith(StageColours::accentCyan, midiStrips[m].ledBrightness));
            g.fillEllipse(ledRect);
            g.setColour(StageColours::border);
            g.drawEllipse(ledRect, 1.0f);

            midiTitleArea.removeFromLeft(4);
            const int lblW = std::min(88, midiTitleArea.getWidth());
            g.setColour(midiStrips[m].isLoaded ? StageColours::textPrimary : StageColours::textMuted);
            g.drawText(midiDefs[m].displayName, midiTitleArea.removeFromLeft(lblW), juce::Justification::centredLeft, true);
            midiTitleArea.removeFromLeft(8);
        }
    }
}

void TrackMixerPanel::paintAudioRows(juce::Graphics& g)
{
    for (size_t i = 0; i < audioStrips.size() && i < audioDefs.size(); ++i)
    {
        const auto& def = audioDefs[i];
        const auto& strip = audioStrips[i];
        auto rf = strip.rowBounds.toFloat();

        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(rf, 6.0f);
        g.setColour(strip.isLoaded ? StageColours::border : StageColours::border.withAlpha(0.45f));
        g.drawRoundedRectangle(rf, 6.0f, 1.0f);

        auto leftInfo = strip.rowBounds.reduced(10, 4).removeFromLeft(148);
        auto topLine = leftInfo.removeFromTop(leftInfo.getHeight() / 2 + 1);

        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
        g.drawText(def.displayName, topLine, juce::Justification::centredLeft, true);

        g.setColour(strip.isLoaded ? StageColours::textMuted : StageColours::textMuted.withAlpha(0.55f));
        g.setFont(juce::Font(juce::FontOptions(11.5f)));
        g.drawText(strip.fileStatusText, leftInfo, juce::Justification::centredLeft, true);
    }
}

void TrackMixerPanel::paintMidiRows(juce::Graphics& g)
{
    for (size_t m = 0; m < midiStrips.size() && m < midiDefs.size(); ++m)
    {
        const auto& def = midiDefs[m];
        const auto& strip = midiStrips[m];
        auto rf = strip.rowBounds.toFloat();

        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(rf, 6.0f);
        g.setColour(strip.isLoaded ? StageColours::border : StageColours::border.withAlpha(0.45f));
        g.drawRoundedRectangle(rf, 6.0f, 1.0f);

        auto rowContent = strip.rowBounds.reduced(10, 4);
        auto leftInfo = rowContent.removeFromLeft(220);
        auto topLine = leftInfo.removeFromTop(leftInfo.getHeight() / 2 + 1);

        auto badge = topLine.removeFromLeft(42).reduced(0, 1).toFloat();
        g.setColour(StageColours::startGreen.withAlpha(0.18f));
        g.fillRoundedRectangle(badge, 4.0f);
        g.setColour(StageColours::startGreen);
        g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
        g.drawText("MIDI", badge, juce::Justification::centred, false);

        topLine.removeFromLeft(6);
        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
        g.drawText(def.displayName, topLine, juce::Justification::centredLeft, true);

        g.setColour(strip.isLoaded ? StageColours::textMuted : StageColours::textMuted.withAlpha(0.55f));
        g.setFont(juce::Font(juce::FontOptions(11.5f)));
        g.drawText(strip.fileStatusText, leftInfo, juce::Justification::centredLeft, true);

        rowContent.removeFromLeft(10 + 228 + 8 + 132 + 12);
        if (strip.removeBtn != nullptr)
            rowContent.removeFromRight(34);

        auto ledRect = rowContent.removeFromLeft(14).withSizeKeepingCentre(11, 11).toFloat();
        g.setColour(juce::Colour(0xff1e293b).interpolatedWith(StageColours::accentCyan, strip.ledBrightness));
        g.fillEllipse(ledRect);
        g.setColour(StageColours::border);
        g.drawEllipse(ledRect, 1.0f);

        rowContent.removeFromLeft(6);
        g.setColour(strip.ledBrightness > 0.15f ? StageColours::textPrimary : StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        const juce::String telemetryText = strip.lastMsgText
            + (strip.sentCount > 0 ? ("  [" + juce::String(strip.sentCount) + "]") : "");
        g.drawText(telemetryText, rowContent, juce::Justification::centredLeft, true);
    }
}

} // namespace stage
