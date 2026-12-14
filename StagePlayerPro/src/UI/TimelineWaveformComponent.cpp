#include "TimelineWaveformComponent.h"
#include "Engine/MidiOutputDispatcher.h"
#include <algorithm>
#include <cmath>

namespace stage
{

TimelineWaveformComponent::TimelineWaveformComponent(StageEngine& engineRef)
    : engine(engineRef)
{
    setWantsKeyboardFocus(true);

    collapseToggleBtn.setTooltip(utf8("Wellenform einklappen / aufklappen (eingeklappt bleibt ein schmaler Playhead-Balken)"));
    collapseToggleBtn.onClick = [this]()
    {
        setCollapsed(!collapsed, true);
    };
    addAndMakeVisible(collapseToggleBtn);

    zoomOutBtn.setTooltip("Herauszoomen");
    zoomOutBtn.onClick = [this]()
    {
        const double centerSec = (cachedPosSec >= viewStartSec && cachedPosSec <= getViewEndSeconds())
            ? cachedPosSec
            : (viewStartSec + getVisibleSpanSeconds() * 0.5);
        const double norm = (getVisibleSpanSeconds() > 0.0) ? ((centerSec - viewStartSec) / getVisibleSpanSeconds()) : 0.5;
        applyZoomAroundTime(zoomFactor / 1.65, centerSec, norm);
    };
    addAndMakeVisible(zoomOutBtn);

    zoomSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    zoomSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    zoomSlider.setRange(1.0, 1500.0, 0.01);
    zoomSlider.setSkewFactorFromMidPoint(25.0);
    zoomSlider.setValue(1.0, juce::dontSendNotification);
    zoomSlider.setColour(juce::Slider::trackColourId, StageColours::accentCyan);
    zoomSlider.setColour(juce::Slider::thumbColourId, StageColours::textPrimary);
    zoomSlider.setTooltip(utf8("Zoom-Stufe (Mausrad oder Trackpad-Pinch direkt auf den Wellenformen zoomt ebenfalls punktgenau!)"));
    zoomSlider.onValueChange = [this]()
    {
        if (suppressSliderCallback)
            return;
        const double centerSec = (cachedPosSec >= viewStartSec && cachedPosSec <= getViewEndSeconds())
            ? cachedPosSec
            : (viewStartSec + getVisibleSpanSeconds() * 0.5);
        const double norm = (getVisibleSpanSeconds() > 0.0) ? ((centerSec - viewStartSec) / getVisibleSpanSeconds()) : 0.5;
        applyZoomAroundTime(zoomSlider.getValue(), centerSec, juce::jlimit(0.0, 1.0, norm));
    };
    addAndMakeVisible(zoomSlider);

    zoomInBtn.setTooltip("Hineinzoomen (bis auf Einzel-Sample / Millisekunde)");
    zoomInBtn.onClick = [this]()
    {
        const double centerSec = (cachedPosSec >= viewStartSec && cachedPosSec <= getViewEndSeconds())
            ? cachedPosSec
            : (viewStartSec + getVisibleSpanSeconds() * 0.5);
        const double norm = (getVisibleSpanSeconds() > 0.0) ? ((centerSec - viewStartSec) / getVisibleSpanSeconds()) : 0.5;
        applyZoomAroundTime(zoomFactor * 1.65, centerSec, norm);
    };
    addAndMakeVisible(zoomInBtn);

    zoomResetBtn.setTooltip("Kompletten Song anzeigen (Zoom 1x)");
    zoomResetBtn.onClick = [this]() { resetZoomToFullSong(); };
    addAndMakeVisible(zoomResetBtn);

    centerPlayBtn.setTooltip("Ansicht auf aktuelle Playhead-Position zentrieren");
    centerPlayBtn.onClick = [this]()
    {
        viewStartSec = cachedPosSec - getVisibleSpanSeconds() * 0.5;
        clampViewWindow();
        repaint();
    };
    addAndMakeVisible(centerPlayBtn);

    autoFollowBtn.setClickingTogglesState(true);
    autoFollowBtn.setToggleState(true, juce::dontSendNotification);
    autoFollowBtn.setColour(juce::TextButton::buttonOnColourId, StageColours::accentCyan.darker(0.35f));
    autoFollowBtn.setColour(juce::TextButton::textColourOnId, StageColours::textPrimary);
    autoFollowBtn.setTooltip(utf8("Folgt dem Playhead bei hineingezoomter Ansicht während der Wiedergabe automatisch"));
    addAndMakeVisible(autoFollowBtn);

    lightRecBtn.setClickingTogglesState(true);
    lightRecBtn.setToggleState(false, juce::dontSendNotification);
    lightRecBtn.setColour(juce::TextButton::buttonOnColourId, StageColours::stopRed.darker(0.15f));
    lightRecBtn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    lightRecBtn.setTooltip(utf8("Licht-Live-Record: Öffnet Szenen-Leiste zum Live-Aufnehmen während der Wiedergabe"));
    lightRecBtn.onClick = [this]()
    {
        if (lightRecBtn.getToggleState() && !lightBarVisible)
        {
            lightBarVisible = true;
            lightBarBtn.setToggleState(true, juce::dontSendNotification);
        }
        refreshLightSceneChoices();
        resized();
        repaint();
    };
    addAndMakeVisible(lightRecBtn);

    lightSnapBtn.setClickingTogglesState(true);
    lightSnapBtn.setToggleState(true, juce::dontSendNotification);
    lightSnapBtn.setColour(juce::TextButton::buttonOnColourId, StageColours::startGreen.darker(0.35f));
    lightSnapBtn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    lightSnapBtn.setTooltip(utf8("Snap-to-Beat: Rastet neu gesetzte oder verschobene Licht-Cues am nächsten Takt-Beat ein"));
    addAndMakeVisible(lightSnapBtn);

    lightBarBtn.setClickingTogglesState(true);
    lightBarBtn.setToggleState(false, juce::dontSendNotification);
    lightBarBtn.setColour(juce::TextButton::buttonOnColourId, StageColours::warningAmber.darker(0.45f));
    lightBarBtn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    lightBarBtn.setTooltip(utf8("Zeigt die Licht-Szenen-Leiste direkt über der Timeline ein/aus"));
    lightBarBtn.onClick = [this]()
    {
        lightBarVisible = lightBarBtn.getToggleState();
        refreshLightSceneChoices();
        resized();
        repaint();
    };
    addAndMakeVisible(lightBarBtn);

    lightSceneBox.setVisible(false);
    addAndMakeVisible(lightSceneBox);

    lightInsertCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::warningAmber.darker(0.35f));
    lightInsertCueBtn.setTooltip(utf8("Setzt die gewählte StageLight-Szene an die aktuelle Playhead-Position und löst sie sofort aus"));
    lightInsertCueBtn.onClick = [this]()
    {
        if (liveLockActive)
        {
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::InfoIcon,
                utf8("Live-Lock aktiv"),
                utf8("Der Live-Lock (Bühnenschutz) ist aktiv. Bitte zuerst entsperren, um Licht-Cues zu setzen."));
            return;
        }
        refreshLightSceneChoices();
        if (cachedLightScenes.empty())
        {
            juce::AlertWindow::showMessageBoxAsync(
                juce::MessageBoxIconType::InfoIcon,
                utf8("Keine StageLight-Szenen verfügbar"),
                utf8("Es wurden noch keine Szenen von StageLight geladen.\n\nBitte StageLight starten und unter Setup → StageLight (DMX-Bridge) verbinden."));
            return;
        }
        const int idx = lightSceneBox.getSelectedItemIndex();
        if (idx < 0 || static_cast<size_t>(idx) >= cachedLightScenes.size())
            return;
        const auto& sc = cachedLightScenes[static_cast<size_t>(idx)];
        const SongData* song = engine.getCurrentSong();
        double targetSec = engine.getCurrentPositionSeconds();
        if (lightSnapBtn.getToggleState() && song != nullptr && song->beatMap.isValid())
            targetSec = LightCueTrack::snapTimeToBeat(targetSec, song->beatMap);
        LightCue cue;
        cue.timeSec = std::max(0.0, targetSec);
        cue.sceneId = sc.id;
        cue.label = sc.name;
        cue.fadeMs = -1;
        cue.source = lightRecBtn.getToggleState() ? "record" : "manual";
        if (onRecordOrAddLightCue)
            onRecordOrAddLightCue(cue);
    };
    lightInsertCueBtn.setVisible(false);
    addAndMakeVisible(lightInsertCueBtn);

    lightDeleteCueBtn.setColour(juce::TextButton::buttonColourId, StageColours::stopRed.darker(0.35f));
    lightDeleteCueBtn.setTooltip(utf8("Löscht den ausgewählten Licht-Cue (oder Entf/Backspace drücken)"));
    lightDeleteCueBtn.setEnabled(false);
    lightDeleteCueBtn.onClick = [this]()
    {
        if (liveLockActive || selectedLightCueIndex < 0)
            return;
        const SongData* song = engine.getCurrentSong();
        const auto& cues = getActiveDisplayCues(song);
        const size_t idx = static_cast<size_t>(selectedLightCueIndex);
        if (idx < cues.size() && onDeleteLightCue)
        {
            selectedLightCueIndex = -1;
            hoveredLightCueIndex = -1;
            lightDeleteCueBtn.setEnabled(false);
            onDeleteLightCue(idx);
        }
    };
    lightDeleteCueBtn.setVisible(false);
    addAndMakeVisible(lightDeleteCueBtn);

    lightImportMidiBtn.setTooltip(utf8("Übernimmt vorhandene DMXControl-Licht-MIDI-Cues direkt in lights.json"));
    lightImportMidiBtn.onClick = [this]()
    {
        if (!liveLockActive && onImportLightMidiForCurrentSong)
            onImportLightMidiForCurrentSong();
    };
    lightImportMidiBtn.setVisible(false);
    addAndMakeVisible(lightImportMidiBtn);
}

juce::Colour TimelineWaveformComponent::colourForAudioTrack(size_t trackIdx) noexcept
{
    static const std::array<juce::Colour, 7> palette {{
        juce::Colour(0xff38bdf8), // Click/Cue: Hell-Cyan
        juce::Colour(0xff34d399), // Bass: Smaragd/Teal
        juce::Colour(0xff818cf8), // Backing: Indigo-Blau
        juce::Colour(0xfffb7185), // Havarie: Korall-Rot
        juce::Colour(0xfffbbf24), // Zusatz 1: Gold
        juce::Colour(0xffa78bfa), // Zusatz 2: Violett
        juce::Colour(0xff2dd4bf)  // Zusatz 3: Türkis
    }};
    return palette[trackIdx % palette.size()];
}

juce::Colour TimelineWaveformComponent::colourForMidiTrack(size_t trackIdx) noexcept
{
    static const std::array<juce::Colour, 6> palette {{
        juce::Colour(0xff22d3ee), // Tempo: Cyan
        juce::Colour(0xffc084fc), // FX: Violett
        juce::Colour(0xfffbbf24), // Licht: Gelb/Gold
        juce::Colour(0xff4ade80),
        juce::Colour(0xfff472b6),
        juce::Colour(0xff60a5fa)
    }};
    return palette[trackIdx % palette.size()];
}

juce::Colour TimelineWaveformComponent::colourForWingAction(const juce::String& action) noexcept
{
    if (action == "mg1_toggle")
        return juce::Colour(0xffc084fc); // Violett
    if (action == "mg2_toggle")
        return juce::Colour(0xff22d3ee); // Cyan
    if (action == "bus14_15_boost_toggle")
        return juce::Colour(0xff34d399); // Smaragd/Grün
    return juce::Colour(0xffa78bfa);
}

void TimelineWaveformComponent::setMidiLanesVisible(bool visible)
{
    if (midiLanesVisible == visible)
        return;
    midiLanesVisible = visible;
    if (!midiLanesVisible)
        hoverMidiTrack = -1;
    repaint();
}

juce::String TimelineWaveformComponent::formatTimestampDynamic(double sec, bool forceMillis)
{
    const double clamped = std::max(0.0, sec);
    const int mins = static_cast<int>(clamped) / 60;
    const double rem = clamped - static_cast<double>(mins * 60);
    if (forceMillis)
        return juce::String::formatted("%02d:%06.3f", mins, rem);
    return juce::String::formatted("%02d:%04.1f", mins, rem);
}

int TimelineWaveformComponent::getTopChromeOffsetPx() const noexcept
{
    return kToolbarHeight + 3 + (lightBarVisible && !collapsed ? (kLightBarHeight + 3) : 0);
}

juce::Rectangle<float> TimelineWaveformComponent::getRulerRect() const noexcept
{
    auto b = getLocalBounds().toFloat().reduced(8.0f, 5.0f);
    b.removeFromTop(static_cast<float>(getTopChromeOffsetPx()));
    b.removeFromLeft(static_cast<float>(kLabelGutterWidth));
    return b.removeFromTop(static_cast<float>(kRulerHeight));
}

juce::Rectangle<float> TimelineWaveformComponent::getScrollbarRect() const noexcept
{
    auto b = getLocalBounds().toFloat().reduced(8.0f, 5.0f);
    b.removeFromLeft(static_cast<float>(kLabelGutterWidth));
    return b.removeFromBottom(static_cast<float>(kScrollbarHeight));
}

juce::Rectangle<float> TimelineWaveformComponent::getLanesContentRect() const noexcept
{
    auto b = getLocalBounds().toFloat().reduced(8.0f, 5.0f);
    b.removeFromTop(static_cast<float>(getTopChromeOffsetPx() + kRulerHeight + 2));
    b.removeFromBottom(static_cast<float>(kScrollbarHeight + 3));
    b.removeFromLeft(static_cast<float>(kLabelGutterWidth));
    return b;
}

const std::vector<LightCue>& TimelineWaveformComponent::getActiveDisplayCues(const SongData* song) const noexcept
{
    static const std::vector<LightCue> kEmpty;
    if (hasLightOverride)
        return lightCuesOverride.cues;
    if (song != nullptr)
        return song->lightCues.cues;
    return kEmpty;
}

void TimelineWaveformComponent::setDisplayLightCuesOverride(const LightCueTrack* trackOrNull)
{
    if (trackOrNull != nullptr)
    {
        lightCuesOverride = *trackOrNull;
        hasLightOverride = true;
    }
    else
    {
        hasLightOverride = false;
        lightCuesOverride.cues.clear();
    }
    repaint();
}

const std::vector<WingCue>& TimelineWaveformComponent::getActiveDisplayWingCues(const SongData* song) const noexcept
{
    static const std::vector<WingCue> kEmpty;
    if (hasWingOverride)
        return wingCuesOverride.cues;
    if (song != nullptr)
        return song->wingCues.cues;
    return kEmpty;
}

void TimelineWaveformComponent::setDisplayWingCuesOverride(const WingCueTrack* trackOrNull)
{
    if (trackOrNull != nullptr)
    {
        wingCuesOverride = *trackOrNull;
        hasWingOverride = true;
    }
    else
    {
        hasWingOverride = false;
        wingCuesOverride.cues.clear();
    }
    repaint();
}

juce::Rectangle<float> TimelineWaveformComponent::getLightCuePillRect(
    const std::vector<LightCue>& cues,
    size_t index,
    juce::Rectangle<float> lightLaneRect) const noexcept
{
    if (index >= cues.size())
        return {};
    const bool isMovingThis = (currentDragMode == DragMode::DragLightCue
                            && draggingLightCueIndex == static_cast<int>(index)
                            && !dragLightCueCopyMode);
    const double cueT = isMovingThis ? draggingLightCueTimeSec : cues[index].timeSec;
    const float cx = timeSecondsToX(cueT);
    const float nextX = (index + 1 < cues.size())
        ? timeSecondsToX(cues[index + 1].timeSec)
        : lightLaneRect.getRight();
    const float maxPillW = std::max(14.0f, std::min(148.0f, nextX - cx - 3.0f));
    return juce::Rectangle<float>(cx + 2.0f,
                                  lightLaneRect.getY() + 3.0f,
                                  maxPillW,
                                  std::max(12.0f, lightLaneRect.getHeight() - 6.0f));
}

int TimelineWaveformComponent::findLightCueAtPosition(
    juce::Point<float> pos,
    const SongData* song,
    bool* outHitDeleteBtn) const noexcept
{
    if (outHitDeleteBtn)
        *outHitDeleteBtn = false;
    const auto lightLaneRect = getLightLaneRect(song);
    if (!lightLaneRect.contains(pos))
        return -1;

    const auto& cues = getActiveDisplayCues(song);
    // 1. Volle Trefferfläche der gezeichneten Cue-Pill + Marker-Linie prüfen
    for (size_t i = 0; i < cues.size(); ++i)
    {
        const auto pill = getLightCuePillRect(cues, i, lightLaneRect);
        auto hitBox = juce::Rectangle<float>(pill.getX() - 6.0f,
                                             lightLaneRect.getY(),
                                             pill.getWidth() + 8.0f,
                                             lightLaneRect.getHeight());
        if (hitBox.contains(pos))
        {
            if (outHitDeleteBtn && pill.getWidth() >= 38.0f
                && (selectedLightCueIndex == static_cast<int>(i) || hoveredLightCueIndex == static_cast<int>(i)))
            {
                const float btnSize = std::min(15.0f, pill.getHeight() - 2.0f);
                const auto delBox = juce::Rectangle<float>(pill.getRight() - btnSize - 2.0f,
                                                           pill.getCentreY() - btnSize * 0.5f,
                                                           btnSize,
                                                           btnSize).expanded(2.0f);
                if (delBox.contains(pos))
                    *outHitDeleteBtn = true;
            }
            return static_cast<int>(i);
        }
    }

    // 2. Fallback bei starkem Herauszoomen: nächster Cue innerhalb von 12 px
    int bestIdx = -1;
    float bestDist = 12.0f;
    for (size_t i = 0; i < cues.size(); ++i)
    {
        const float cx = timeSecondsToX(cues[i].timeSec);
        const float dist = std::abs(cx - pos.x);
        if (dist <= bestDist)
        {
            bestDist = dist;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

juce::Rectangle<float> TimelineWaveformComponent::getLightLaneRect(const SongData* song) const noexcept
{
    const auto content = getLanesContentRect();
    const size_t numAudio = (song != nullptr && song->numAudioTracks > 0)
        ? song->numAudioTracks
        : engine.getActiveAudioTrackCount();
    const size_t rawNumMidi = (song != nullptr)
        ? song->numMidiTracks
        : engine.getActiveMidiTrackCount();
    const size_t numMidi = midiLanesVisible ? rawNumMidi : 0u;

    const float laneGap = 2.5f;
    const size_t totalLanes = numAudio + numMidi + 2u;
    const float totalWeight = static_cast<float>(numAudio) * 1.45f
                            + static_cast<float>(numMidi) * 0.90f
                            + 1.05f
                            + 0.95f;
    const float totalGaps = laneGap * static_cast<float>(std::max<size_t>(1, totalLanes) - 1u);
    const float usableH = std::max(40.0f, content.getHeight() - totalGaps);
    const float unitH = usableH / std::max(1.0f, totalWeight);
    const float lightLaneH = unitH * 1.05f;
    const float wingLaneH = unitH * 0.95f;
    return juce::Rectangle<float>(content.getX(),
                                  content.getBottom() - wingLaneH - laneGap - lightLaneH,
                                  content.getWidth(),
                                  lightLaneH);
}

juce::Rectangle<float> TimelineWaveformComponent::getWingLaneRect(const SongData* song) const noexcept
{
    const auto content = getLanesContentRect();
    const size_t numAudio = (song != nullptr && song->numAudioTracks > 0)
        ? song->numAudioTracks
        : engine.getActiveAudioTrackCount();
    const size_t rawNumMidi = (song != nullptr)
        ? song->numMidiTracks
        : engine.getActiveMidiTrackCount();
    const size_t numMidi = midiLanesVisible ? rawNumMidi : 0u;

    const float laneGap = 2.5f;
    const size_t totalLanes = numAudio + numMidi + 2u;
    const float totalWeight = static_cast<float>(numAudio) * 1.45f
                            + static_cast<float>(numMidi) * 0.90f
                            + 1.05f
                            + 0.95f;
    const float totalGaps = laneGap * static_cast<float>(std::max<size_t>(1, totalLanes) - 1u);
    const float usableH = std::max(40.0f, content.getHeight() - totalGaps);
    const float unitH = usableH / std::max(1.0f, totalWeight);
    const float wingLaneH = unitH * 0.95f;
    return juce::Rectangle<float>(content.getX(), content.getBottom() - wingLaneH, content.getWidth(), wingLaneH);
}

juce::Rectangle<float> TimelineWaveformComponent::getWingCuePillRect(
    const std::vector<WingCue>& cues,
    size_t index,
    juce::Rectangle<float> wingLaneRect) const noexcept
{
    if (index >= cues.size())
        return {};

    const bool isMovingThis = (currentDragMode == DragMode::DragWingCue
                            && draggingWingCueIndex == static_cast<int>(index)
                            && !dragWingCueCopyMode);
    const double cueT = isMovingThis ? draggingWingCueTimeSec : cues[index].timeSec;
    const float cx = timeSecondsToX(cueT);

    // Gleichzeitige WING-Aktionen (z. B. MG1 + Bus-Boost auf demselben Beat) vertikal stapeln
    constexpr double kClusterTolSec = 0.02;
    int slot = 0;
    int clusterCount = 1;
    if (!isMovingThis)
    {
        for (size_t j = 0; j < cues.size(); ++j)
        {
            if (j == index)
                continue;
            const bool jMoving = (currentDragMode == DragMode::DragWingCue
                               && draggingWingCueIndex == static_cast<int>(j)
                               && !dragWingCueCopyMode);
            const double jt = jMoving ? draggingWingCueTimeSec : cues[j].timeSec;
            if (std::abs(jt - cueT) <= kClusterTolSec)
            {
                ++clusterCount;
                if (j < index)
                    ++slot;
            }
        }
    }

    float nextX = wingLaneRect.getRight();
    for (size_t j = index + 1; j < cues.size(); ++j)
    {
        if (cues[j].timeSec > cueT + kClusterTolSec)
        {
            nextX = timeSecondsToX(cues[j].timeSec);
            break;
        }
    }

    const float maxPillW = std::max(14.0f, std::min(148.0f, nextX - cx - 3.0f));
    if (clusterCount <= 1)
    {
        return juce::Rectangle<float>(cx + 2.0f,
                                      wingLaneRect.getY() + 3.0f,
                                      maxPillW,
                                      std::max(12.0f, wingLaneRect.getHeight() - 6.0f));
    }

    const float availH = std::max(16.0f, wingLaneRect.getHeight() - 4.0f);
    const float rowH = std::max(8.0f, availH / static_cast<float>(clusterCount));
    const float rowY = wingLaneRect.getY() + 2.0f + static_cast<float>(slot) * rowH;
    return juce::Rectangle<float>(cx + 2.0f, rowY, maxPillW, std::max(8.0f, rowH - 1.5f));
}

int TimelineWaveformComponent::findWingCueAtPosition(
    juce::Point<float> pos,
    const SongData* song,
    bool* outHitDeleteBtn) const noexcept
{
    if (outHitDeleteBtn)
        *outHitDeleteBtn = false;
    const auto wingLaneRect = getWingLaneRect(song);
    if (!wingLaneRect.contains(pos))
        return -1;

    const auto& cues = getActiveDisplayWingCues(song);
    for (size_t i = 0; i < cues.size(); ++i)
    {
        const auto pill = getWingCuePillRect(cues, i, wingLaneRect);
        auto hitBox = juce::Rectangle<float>(pill.getX() - 6.0f,
                                             pill.getY() - 1.0f,
                                             pill.getWidth() + 8.0f,
                                             pill.getHeight() + 2.0f);
        if (hitBox.contains(pos))
        {
            if (outHitDeleteBtn && pill.getWidth() >= 38.0f
                && (selectedWingCueIndex == static_cast<int>(i) || hoveredWingCueIndex == static_cast<int>(i)))
            {
                const float btnSize = std::min(15.0f, pill.getHeight() - 1.0f);
                const auto delBox = juce::Rectangle<float>(pill.getRight() - btnSize - 2.0f,
                                                           pill.getCentreY() - btnSize * 0.5f,
                                                           btnSize,
                                                           btnSize).expanded(2.0f);
                if (delBox.contains(pos))
                    *outHitDeleteBtn = true;
            }
            return static_cast<int>(i);
        }
    }

    int bestIdx = -1;
    float bestDist = 12.0f;
    for (size_t i = 0; i < cues.size(); ++i)
    {
        const float cx = timeSecondsToX(cues[i].timeSec);
        const float dist = std::abs(cx - pos.x);
        if (dist <= bestDist)
        {
            bestDist = dist;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

juce::Rectangle<float> TimelineWaveformComponent::getCollapsedBarRect() const noexcept
{
    auto b = getLocalBounds().toFloat().reduced(10.0f, 7.0f);
    b.removeFromLeft(118.0f); // Platz für "▸ Wellenform"
    b.removeFromRight(92.0f); // Platz für Zeitanzeige rechts
    return b.withSizeKeepingCentre(std::max(40.0f, b.getWidth()), std::min(22.0f, std::max(12.0f, b.getHeight())));
}

double TimelineWaveformComponent::collapsedBarXToTimeSeconds(float x) const noexcept
{
    if (cachedDurSec <= 0.0)
        return 0.0;
    const auto bar = getCollapsedBarRect();
    if (bar.getWidth() <= 1.0f)
        return 0.0;
    const double norm = juce::jlimit(0.0, 1.0, static_cast<double>((x - bar.getX()) / bar.getWidth()));
    return norm * cachedDurSec;
}

void TimelineWaveformComponent::setCollapsed(bool shouldCollapse, bool notify)
{
    if (collapsed == shouldCollapse)
        return;

    collapsed = shouldCollapse;
    collapseToggleBtn.setButtonText(collapsed ? utf8("▸ Wellenform") : utf8("▾"));

    const bool showFull = !collapsed;
    zoomOutBtn.setVisible(showFull);
    zoomSlider.setVisible(showFull);
    zoomInBtn.setVisible(showFull);
    zoomResetBtn.setVisible(showFull);
    centerPlayBtn.setVisible(showFull);
    autoFollowBtn.setVisible(showFull);
    lightRecBtn.setVisible(showFull && !liveLockActive);
    lightSnapBtn.setVisible(showFull && !liveLockActive);
    lightBarBtn.setVisible(showFull && !liveLockActive);
    const bool showBar = showFull && lightBarVisible && !liveLockActive;
    lightSceneBox.setVisible(showBar);
    lightInsertCueBtn.setVisible(showBar);
    lightDeleteCueBtn.setVisible(showBar);
    lightImportMidiBtn.setVisible(showBar);

    resized();
    repaint();

    if (notify && onCollapseChanged)
        onCollapseChanged(collapsed);
}

double TimelineWaveformComponent::getVisibleSpanSeconds() const noexcept
{
    if (cachedDurSec <= 0.0)
        return 1.0;
    const double rawSpan = cachedDurSec / std::max(1.0, zoomFactor);
    return juce::jlimit(std::min(0.020, cachedDurSec), cachedDurSec, rawSpan);
}

double TimelineWaveformComponent::getViewEndSeconds() const noexcept
{
    return std::min(cachedDurSec, viewStartSec + getVisibleSpanSeconds());
}

void TimelineWaveformComponent::clampViewWindow() noexcept
{
    if (cachedDurSec <= 0.0)
    {
        viewStartSec = 0.0;
        zoomFactor = 1.0;
        return;
    }

    const double maxZoom = std::max(1.0, cachedDurSec / 0.020); // Bis hinunter zu 20 ms Fensterbreite!
    zoomFactor = juce::jlimit(1.0, maxZoom, zoomFactor);

    const double span = getVisibleSpanSeconds();
    viewStartSec = juce::jlimit(0.0, std::max(0.0, cachedDurSec - span), viewStartSec);
}

void TimelineWaveformComponent::resetZoomToFullSong()
{
    zoomFactor = 1.0;
    viewStartSec = 0.0;
    {
        juce::ScopedValueSetter<bool> guard(suppressSliderCallback, true);
        zoomSlider.setValue(1.0, juce::dontSendNotification);
    }
    repaint();
}

void TimelineWaveformComponent::applyZoomAroundTime(double newZoomFactor, double anchorTimeSec, double anchorNormX)
{
    if (cachedDurSec <= 0.0)
        return;

    const double maxZoom = std::max(1.0, std::min(2500.0, cachedDurSec / 0.020));
    zoomFactor = juce::jlimit(1.0, maxZoom, newZoomFactor);

    const double newSpan = getVisibleSpanSeconds();
    viewStartSec = anchorTimeSec - juce::jlimit(0.0, 1.0, anchorNormX) * newSpan;
    clampViewWindow();

    {
        juce::ScopedValueSetter<bool> guard(suppressSliderCallback, true);
        zoomSlider.setValue(juce::jlimit(1.0, 1500.0, zoomFactor), juce::dontSendNotification);
    }

    repaint();
}

double TimelineWaveformComponent::xToTimeSeconds(float x) const noexcept
{
    const auto rect = getLanesContentRect();
    if (rect.getWidth() <= 2.0f || cachedDurSec <= 0.0)
        return 0.0;

    const double norm = juce::jlimit(0.0, 1.0, static_cast<double>((x - rect.getX()) / rect.getWidth()));
    return juce::jlimit(0.0, cachedDurSec, viewStartSec + norm * getVisibleSpanSeconds());
}

float TimelineWaveformComponent::timeSecondsToX(double sec) const noexcept
{
    const auto rect = getLanesContentRect();
    const double span = getVisibleSpanSeconds();
    if (span <= 0.0)
        return rect.getX();

    const double norm = (sec - viewStartSec) / span;
    return rect.getX() + static_cast<float>(norm) * rect.getWidth();
}

void TimelineWaveformComponent::resized()
{
    if (collapsed)
    {
        auto bar = getLocalBounds().reduced(8, 6);
        collapseToggleBtn.setBounds(bar.removeFromLeft(110));
        return;
    }

    auto topBar = getLocalBounds().reduced(8, 5).removeFromTop(kToolbarHeight);
    collapseToggleBtn.setBounds(topBar.removeFromLeft(26));
    topBar.removeFromLeft(198); // Überschrift links

    zoomOutBtn.setBounds(topBar.removeFromLeft(26));
    topBar.removeFromLeft(3);
    zoomSlider.setBounds(topBar.removeFromLeft(116));
    topBar.removeFromLeft(3);
    zoomInBtn.setBounds(topBar.removeFromLeft(26));
    topBar.removeFromLeft(5);
    zoomResetBtn.setBounds(topBar.removeFromLeft(44));
    topBar.removeFromLeft(4);
    centerPlayBtn.setBounds(topBar.removeFromLeft(68));
    topBar.removeFromLeft(4);
    autoFollowBtn.setBounds(topBar.removeFromLeft(52));
    topBar.removeFromLeft(8);
    lightRecBtn.setBounds(topBar.removeFromLeft(86));
    topBar.removeFromLeft(4);
    lightSnapBtn.setBounds(topBar.removeFromLeft(46));
    topBar.removeFromLeft(4);
    lightBarBtn.setBounds(topBar.removeFromLeft(70));

    const bool showBar = lightBarVisible && !collapsed && !liveLockActive;
    lightSceneBox.setVisible(showBar);
    lightInsertCueBtn.setVisible(showBar);
    lightDeleteCueBtn.setVisible(showBar);
    lightImportMidiBtn.setVisible(showBar);
    if (showBar)
    {
        auto bar = getLocalBounds().reduced(8, 5);
        bar.removeFromTop(kToolbarHeight + 3);
        auto lightBar = bar.removeFromTop(kLightBarHeight - 4);
        lightBar.removeFromLeft(kLabelGutterWidth);
        lightImportMidiBtn.setBounds(lightBar.removeFromRight(92));
        lightBar.removeFromRight(6);
        lightDeleteCueBtn.setBounds(lightBar.removeFromRight(76));
        lightBar.removeFromRight(6);
        lightInsertCueBtn.setBounds(lightBar.removeFromRight(106));
        lightBar.removeFromRight(6);
        lightSceneBox.setBounds(lightBar);
    }
}

void TimelineWaveformComponent::refreshLightSceneChoices()
{
    if (!getAvailableLightScenes)
        return;
    auto list = getAvailableLightScenes();
    if (list.empty())
        return;

    const bool changed = (list.size() != cachedLightScenes.size())
                      || (!cachedLightScenes.empty() && list.front().id != cachedLightScenes.front().id);
    if (!changed)
        return;

    const juce::String prevId = (lightSceneBox.getSelectedItemIndex() >= 0
                                 && static_cast<size_t>(lightSceneBox.getSelectedItemIndex()) < cachedLightScenes.size())
        ? cachedLightScenes[static_cast<size_t>(lightSceneBox.getSelectedItemIndex())].id
        : juce::String();
    cachedLightScenes = std::move(list);
    lightSceneBox.clear(juce::dontSendNotification);

    int selIdx = 0;
    for (size_t i = 0; i < cachedLightScenes.size(); ++i)
    {
        const auto& sc = cachedLightScenes[i];
        lightSceneBox.addItem("[" + sc.category + "] " + sc.name, static_cast<int>(i) + 1);
        if (sc.id == prevId)
            selIdx = static_cast<int>(i);
    }
    if (lightSceneBox.getNumItems() > 0)
        lightSceneBox.setSelectedItemIndex(selIdx, juce::dontSendNotification);
}

void TimelineWaveformComponent::showLightSceneMenu(bool isChangeExisting, size_t existingIndex, double targetSec)
{
    refreshLightSceneChoices();
    if (cachedLightScenes.empty())
    {
        juce::PopupMenu emptyMenu;
        emptyMenu.addItem(900, utf8("Keine StageLight-Szenen geladen (StageLight starten & verbinden)"), false);
        if (isChangeExisting)
        {
            emptyMenu.addSeparator();
            emptyMenu.addItem(2, utf8("Auf nächsten Beat einrasten"),
                              engine.getCurrentSong() != nullptr && engine.getCurrentSong()->beatMap.isValid());
            emptyMenu.addItem(3, utf8("Diesen Licht-Cue löschen"));
        }
        else
        {
            emptyMenu.addSeparator();
            emptyMenu.addItem(4, utf8("Aus Licht-MIDI-Spur importieren (DMXC3 → lights.json)"));
        }
        emptyMenu.showMenuAsync(juce::PopupMenu::Options(), [this, isChangeExisting, existingIndex](int choice)
        {
            const SongData* song = engine.getCurrentSong();
            if (choice == 2 && isChangeExisting && song != nullptr && song->beatMap.isValid())
            {
                const auto& cues = getActiveDisplayCues(song);
                if (existingIndex < cues.size() && onMoveLightCue)
                    onMoveLightCue(existingIndex, LightCueTrack::snapTimeToBeat(cues[existingIndex].timeSec, song->beatMap));
            }
            else if (choice == 3 && isChangeExisting)
            {
                if (onDeleteLightCue)
                    onDeleteLightCue(existingIndex);
            }
            else if (choice == 4 && !isChangeExisting)
            {
                if (onImportLightMidiForCurrentSong)
                    onImportLightMidiForCurrentSong();
            }
        });
        return;
    }

    juce::PopupMenu baseMenu, songMenu, pauseMenu, dmxcMenu, otherMenu;
    for (size_t i = 0; i < cachedLightScenes.size(); ++i)
    {
        const auto& sc = cachedLightScenes[i];
        const int itemId = static_cast<int>(i) + 100;
        if (sc.category == "base")
            baseMenu.addItem(itemId, sc.name);
        else if (sc.category == "song")
            songMenu.addItem(itemId, sc.name);
        else if (sc.category == "pause")
            pauseMenu.addItem(itemId, sc.name);
        else if (sc.category.startsWithIgnoreCase("dmxc3"))
            dmxcMenu.addItem(itemId, sc.name);
        else
            otherMenu.addItem(itemId, sc.name);
    }

    juce::PopupMenu root;
    if (isChangeExisting)
    {
        root.addItem(1, utf8("Szene jetzt in StageLight testen"));
        root.addItem(2, utf8("Auf nächsten Beat einrasten"),
                     engine.getCurrentSong() != nullptr && engine.getCurrentSong()->beatMap.isValid());
        root.addSeparator();
    }
    juce::PopupMenu sceneSub;
    if (songMenu.getNumItems() > 0)  sceneSub.addSubMenu("Song-Looks", songMenu);
    if (baseMenu.getNumItems() > 0)  sceneSub.addSubMenu("Grundlicht / Basis", baseMenu);
    if (pauseMenu.getNumItems() > 0) sceneSub.addSubMenu("Pause / Ansage", pauseMenu);
    if (dmxcMenu.getNumItems() > 0)  sceneSub.addSubMenu("DMXC3 Importiert", dmxcMenu);
    if (otherMenu.getNumItems() > 0) sceneSub.addSubMenu("Weitere", otherMenu);

    root.addSubMenu(isChangeExisting ? utf8("Szene ändern in...") : (utf8("Licht-Cue hier einfügen (") + formatTimestampDynamic(targetSec, true) + ")"),
                    sceneSub);

    if (isChangeExisting)
    {
        root.addSeparator();
        root.addItem(3, utf8("Diesen Licht-Cue löschen"));
    }
    else
    {
        root.addSeparator();
        root.addItem(4, utf8("Aus Licht-MIDI-Spur importieren (DMXC3 → lights.json)"));
    }

    root.showMenuAsync(juce::PopupMenu::Options(), [this, isChangeExisting, existingIndex, targetSec](int choice)
    {
        const SongData* song = engine.getCurrentSong();
        if (choice == 1 && isChangeExisting)
        {
            const auto& cues = getActiveDisplayCues(song);
            if (existingIndex < cues.size() && onPlayheadScrubbed)
                onPlayheadScrubbed(cues[existingIndex].timeSec);
            return;
        }
        if (choice == 2 && isChangeExisting && song != nullptr && song->beatMap.isValid())
        {
            const auto& cues = getActiveDisplayCues(song);
            if (existingIndex < cues.size() && onMoveLightCue)
                onMoveLightCue(existingIndex, LightCueTrack::snapTimeToBeat(cues[existingIndex].timeSec, song->beatMap));
            return;
        }
        if (choice == 3 && isChangeExisting)
        {
            if (onDeleteLightCue)
                onDeleteLightCue(existingIndex);
            return;
        }
        if (choice == 4 && !isChangeExisting)
        {
            if (onImportLightMidiForCurrentSong)
                onImportLightMidiForCurrentSong();
            return;
        }
        if (choice >= 100)
        {
            const size_t scIdx = static_cast<size_t>(choice - 100);
            if (scIdx < cachedLightScenes.size())
            {
                const auto& sc = cachedLightScenes[scIdx];
                if (isChangeExisting)
                {
                    if (onChangeLightCueScene)
                        onChangeLightCueScene(existingIndex, sc.id, sc.name);
                }
                else
                {
                    double t = std::max(0.0, targetSec);
                    if (lightSnapBtn.getToggleState() && song != nullptr && song->beatMap.isValid())
                        t = LightCueTrack::snapTimeToBeat(t, song->beatMap);
                    LightCue cue;
                    cue.timeSec = t;
                    cue.sceneId = sc.id;
                    cue.label = sc.name;
                    cue.fadeMs = -1;
                    cue.source = "manual";
                    if (onRecordOrAddLightCue)
                        onRecordOrAddLightCue(cue);
                }
            }
        }
    });
}

void TimelineWaveformComponent::showWingCueMenu(bool isChangeExisting, size_t existingIndex, double targetSec)
{
    struct WingActionOption
    {
        const char* action;
        const char* menuLabel;
        const char* cueLabel;
    };
    static constexpr std::array<WingActionOption, 3> kActions {{
        { "mg1_toggle",            "MG1 FX (Mutegruppe 1 Toggle)",         "MG1 FX" },
        { "mg2_toggle",            "MG2 Drums (Mutegruppe 2 Toggle)",      "MG2 Drums" },
        { "bus14_15_boost_toggle", "+4 dB Bus 14+15 (Hall/Delay Toggle)",  "+4dB Bus 14+15" }
    }};

    juce::PopupMenu root;
    if (isChangeExisting)
    {
        root.addItem(1, utf8("Aktion jetzt am WING testen"));
        root.addItem(2, utf8("Auf nächsten Beat einrasten"),
                     engine.getCurrentSong() != nullptr && engine.getCurrentSong()->beatMap.isValid());
        root.addSeparator();

        juce::PopupMenu changeSub;
        for (size_t i = 0; i < kActions.size(); ++i)
            changeSub.addItem(100 + static_cast<int>(i), utf8(kActions[i].menuLabel));
        root.addSubMenu(utf8("Aktion ändern in..."), changeSub);
        root.addSeparator();
        root.addItem(3, utf8("Diesen WING-Cue löschen"));
    }
    else
    {
        root.addSectionHeader(utf8("WING-Cue hier einfügen (") + formatTimestampDynamic(targetSec, true) + ")");
        for (size_t i = 0; i < kActions.size(); ++i)
            root.addItem(100 + static_cast<int>(i), utf8(kActions[i].menuLabel));
        root.addSeparator();
        root.addItem(4, utf8("Aus FX-MIDI-Spur importieren (fx.mid → wing.json)"));
    }

    root.showMenuAsync(juce::PopupMenu::Options(), [this, isChangeExisting, existingIndex, targetSec](int choice)
    {
        const SongData* song = engine.getCurrentSong();
        if (choice == 1 && isChangeExisting)
        {
            const auto& cues = getActiveDisplayWingCues(song);
            if (existingIndex < cues.size() && onTestWingCueAction)
                onTestWingCueAction(cues[existingIndex].action);
            return;
        }
        if (choice == 2 && isChangeExisting && song != nullptr && song->beatMap.isValid())
        {
            const auto& cues = getActiveDisplayWingCues(song);
            if (existingIndex < cues.size() && onMoveWingCue)
                onMoveWingCue(existingIndex, LightCueTrack::snapTimeToBeat(cues[existingIndex].timeSec, song->beatMap));
            return;
        }
        if (choice == 3 && isChangeExisting)
        {
            if (onDeleteWingCue)
                onDeleteWingCue(existingIndex);
            return;
        }
        if (choice == 4 && !isChangeExisting)
        {
            if (onImportWingMidiForCurrentSong)
                onImportWingMidiForCurrentSong();
            return;
        }
        if (choice >= 100 && choice < 100 + static_cast<int>(kActions.size()))
        {
            const auto& opt = kActions[static_cast<size_t>(choice - 100)];
            if (isChangeExisting)
            {
                if (onChangeWingCueAction)
                    onChangeWingCueAction(existingIndex, opt.action, opt.cueLabel);
            }
            else
            {
                double t = std::max(0.0, targetSec);
                if (lightSnapBtn.getToggleState() && song != nullptr && song->beatMap.isValid())
                    t = LightCueTrack::snapTimeToBeat(t, song->beatMap);
                WingCue cue;
                cue.timeSec = t;
                cue.action = opt.action;
                cue.label = opt.cueLabel;
                cue.source = "manual";
                if (onAddWingCue)
                    onAddWingCue(cue);
            }
        }
    });
}

void TimelineWaveformComponent::refreshFromEngine()
{
    const SongData* song = engine.getCurrentSong();
    const double pos = engine.getCurrentPositionSeconds();
    const double dur = engine.getTotalDurationSeconds();
    const bool sOn   = engine.isStartCueEnabled();
    const double sSec = engine.getStartCueSeconds();
    const bool eOn   = engine.isEndCueEnabled();
    const double eSec = engine.getEndCueSeconds();

    bool needsRepaint = false;

    if (song != lastSeenSongPtr)
    {
        const juce::File currentFolder = (song != nullptr) ? song->folder : juce::File();
        const bool sameSongReload = (song != nullptr && currentFolder.isDirectory() && currentFolder == lastSeenSongFolder);

        lastSeenSongPtr = song;
        lastSeenSongFolder = currentFolder;
        hasLightOverride = false;
        lightCuesOverride.cues.clear();
        hasWingOverride = false;
        wingCuesOverride.cues.clear();
        cachedDurSec = dur;

        if (!sameSongReload)
        {
            zoomFactor = 1.0;
            viewStartSec = 0.0;
            selectedLightCueIndex = -1;
            hoveredLightCueIndex = -1;
            selectedWingCueIndex = -1;
            hoveredWingCueIndex = -1;
            juce::ScopedValueSetter<bool> guard(suppressSliderCallback, true);
            zoomSlider.setValue(1.0, juce::dontSendNotification);
        }
        else
        {
            clampViewWindow();
        }
        needsRepaint = true;
    }

    {
        const auto& cues = getActiveDisplayCues(song);
        if (selectedLightCueIndex >= static_cast<int>(cues.size()))
            selectedLightCueIndex = cues.empty() ? -1 : static_cast<int>(cues.size()) - 1;
        lightDeleteCueBtn.setEnabled(!liveLockActive && selectedLightCueIndex >= 0);

        const auto& wingCues = getActiveDisplayWingCues(song);
        if (selectedWingCueIndex >= static_cast<int>(wingCues.size()))
            selectedWingCueIndex = wingCues.empty() ? -1 : static_cast<int>(wingCues.size()) - 1;
    }

    if (lightBarVisible)
        refreshLightSceneChoices();

    if (std::abs(pos - cachedPosSec) > 0.002
        || std::abs(dur - cachedDurSec) > 0.005
        || sOn != cachedStartCueOn
        || std::abs(sSec - cachedStartCueSec) > 0.0002
        || eOn != cachedEndCueOn
        || std::abs(eSec - cachedEndCueSec) > 0.0002)
    {
        cachedPosSec = pos;
        cachedDurSec = dur;
        cachedStartCueOn = sOn;
        cachedStartCueSec = sSec;
        cachedEndCueOn = eOn;
        cachedEndCueSec = eSec;
        clampViewWindow();

        // Auto-Follow bei laufender Wiedergabe im hineingezoomten Zustand
        if (engine.isPlaying() && zoomFactor > 1.02 && autoFollowBtn.getToggleState() && currentDragMode == DragMode::None)
        {
            const double span = getVisibleSpanSeconds();
            if (cachedPosSec < viewStartSec || cachedPosSec > viewStartSec + span * 0.88)
            {
                viewStartSec = cachedPosSec - span * 0.12;
                clampViewWindow();
            }
        }

        needsRepaint = true;
    }

    if (needsRepaint)
        repaint();
}

void TimelineWaveformComponent::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (collapsed || cachedDurSec <= 0.0)
        return;

    const auto content = getLanesContentRect();
    const bool horizontalDominant = std::abs(wheel.deltaX) > std::abs(wheel.deltaY) * 1.1f;

    if (event.mods.isShiftDown() || (horizontalDominant && !event.mods.isCommandDown() && !event.mods.isCtrlDown()))
    {
        // Horizontales Verschieben (Pan)
        const double delta = static_cast<double>(horizontalDominant ? -wheel.deltaX : -wheel.deltaY)
                           * getVisibleSpanSeconds() * 0.45;
        viewStartSec += delta;
        clampViewWindow();
        repaint();
        return;
    }

    if (std::abs(wheel.deltaY) > 0.0001f)
    {
        const float clampedX = juce::jlimit(content.getX(), content.getRight(), event.position.x);
        const double normX = (content.getWidth() > 1.0f)
            ? static_cast<double>((clampedX - content.getX()) / content.getWidth())
            : 0.5;
        const double anchorSec = viewStartSec + normX * getVisibleSpanSeconds();
        const double factor = std::pow(3.5, static_cast<double>(wheel.deltaY));
        applyZoomAroundTime(zoomFactor * factor, anchorSec, normX);
    }
}

void TimelineWaveformComponent::mouseMagnify(const juce::MouseEvent& event, float scaleFactor)
{
    if (collapsed || cachedDurSec <= 0.0 || scaleFactor <= 0.01f)
        return;

    const auto content = getLanesContentRect();
    const float clampedX = juce::jlimit(content.getX(), content.getRight(), event.position.x);
    const double normX = (content.getWidth() > 1.0f)
        ? static_cast<double>((clampedX - content.getX()) / content.getWidth())
        : 0.5;
    const double anchorSec = viewStartSec + normX * getVisibleSpanSeconds();
    applyZoomAroundTime(zoomFactor * static_cast<double>(scaleFactor), anchorSec, normX);
}

void TimelineWaveformComponent::updateHoverInfo(juce::Point<int> mousePos)
{
    const SongData* song = engine.getCurrentSong();
    const auto content = getLanesContentRect();

    if (song == nullptr || cachedDurSec <= 0.0 || !content.contains(mousePos.toFloat()))
    {
        if (hoverEventSummary.isNotEmpty())
        {
            hoverEventSummary.clear();
            hoverEventTimeSec = -1.0;
            hoverMidiTrack = -1;
            repaint(0, 0, getWidth(), kToolbarHeight + 8);
        }
        return;
    }

    const size_t numAudio = std::max<size_t>(1, song->numAudioTracks);
    const size_t numMidi  = midiLanesVisible ? song->numMidiTracks : 0u;
    const auto lightLaneRect = getLightLaneRect(song);
    const auto wingLaneRect  = getWingLaneRect(song);
    const double tSec = xToTimeSeconds(static_cast<float>(mousePos.x));

    if (wingLaneRect.contains(mousePos.toFloat()))
    {
        const auto& cues = getActiveDisplayWingCues(song);
        bool overDeleteBtn = false;
        const int bestIdx = findWingCueAtPosition(mousePos.toFloat(), song, &overDeleteBtn);
        hoveredWingCueIndex = bestIdx;
        hoveredLightCueIndex = -1;
        hoverMidiTrack = -1;
        hoverEventTimeSec = (bestIdx >= 0) ? cues[static_cast<size_t>(bestIdx)].timeSec : -1.0;
        if (!liveLockActive && bestIdx >= 0)
            setMouseCursor(overDeleteBtn ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::DraggingHandCursor);
        else
            setMouseCursor(juce::MouseCursor::NormalCursor);

        if (bestIdx >= 0)
        {
            const auto& c = cues[static_cast<size_t>(bestIdx)];
            const juce::String lbl = c.label.isNotEmpty() ? c.label : WingCueTrack::defaultLabelForAction(c.action);
            hoverEventSummary = "WING FX @ " + formatTimestampDynamic(c.timeSec, true) + utf8("  •  ") + lbl
                              + utf8("  (Ziehen=Verschieben • Strg+Ziehen=Kopieren • Entf/×=Löschen)");
        }
        else
        {
            hoverEventSummary = "WING FX @ " + formatTimestampDynamic(tSec, true) + utf8("  •  Rechtsklick = Toggle-Cue setzen");
        }
        repaint();
        return;
    }

    hoveredWingCueIndex = -1;

    if (lightLaneRect.contains(mousePos.toFloat()))
    {
        const auto& cues = getActiveDisplayCues(song);
        bool overDeleteBtn = false;
        const int bestIdx = findLightCueAtPosition(mousePos.toFloat(), song, &overDeleteBtn);
        hoveredLightCueIndex = bestIdx;
        hoverMidiTrack = -1;
        hoverEventTimeSec = (bestIdx >= 0) ? cues[static_cast<size_t>(bestIdx)].timeSec : -1.0;
        if (!liveLockActive && bestIdx >= 0)
            setMouseCursor(overDeleteBtn ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::DraggingHandCursor);
        else
            setMouseCursor(juce::MouseCursor::NormalCursor);

        if (bestIdx >= 0)
        {
            const auto& c = cues[static_cast<size_t>(bestIdx)];
            const juce::String lbl = c.label.isNotEmpty() ? c.label : c.sceneId;
            hoverEventSummary = "Licht @ " + formatTimestampDynamic(c.timeSec, true) + utf8("  •  ") + lbl
                              + utf8("  (Ziehen=Verschieben • Strg+Ziehen=Kopieren • Entf/×=Löschen)");
        }
        else
        {
            hoverEventSummary = "Licht @ " + formatTimestampDynamic(tSec, true) + utf8("  •  Rechtsklick = Cue setzen");
        }
        repaint();
        return;
    }

    hoveredLightCueIndex = -1;

    const float laneGap = 2.5f;
    const size_t totalLanes = numAudio + numMidi + 2u;
    const float totalWeight = static_cast<float>(numAudio) * 1.45f + static_cast<float>(numMidi) * 0.90f + 1.05f + 0.95f;
    const float totalGaps = laneGap * static_cast<float>(std::max<size_t>(1, totalLanes) - 1u);
    const float usableH = std::max(40.0f, content.getHeight() - totalGaps);
    const float unitH = usableH / std::max(1.0f, totalWeight);
    const float audioAreaH = static_cast<float>(numAudio) * (unitH * 1.45f + laneGap);
    const float midiAreaY = content.getY() + audioAreaH;

    if (static_cast<float>(mousePos.y) < midiAreaY || numMidi == 0)
    {
        const float aLaneH = audioAreaH / static_cast<float>(numAudio);
        const int aIdx = juce::jlimit(0, static_cast<int>(numAudio) - 1,
                                      static_cast<int>((static_cast<float>(mousePos.y) - content.getY()) / aLaneH));
        hoverMidiTrack = -1;
        hoverEventTimeSec = -1.0;
        hoverEventSummary = song->audioTracks[static_cast<size_t>(aIdx)].trackName
                          + " @ " + formatTimestampDynamic(tSec, true)
                          + utf8("  •  Mausrad = Zoom  •  Rechtsklick = Cue");
        repaint(0, 0, getWidth(), kToolbarHeight + 8);
        return;
    }

    const float mLaneH = std::max(12.0f, (lightLaneRect.getY() - laneGap - midiAreaY) / static_cast<float>(numMidi));
    const int laneIdx = juce::jlimit(0, static_cast<int>(numMidi) - 1,
                                     static_cast<int>((static_cast<float>(mousePos.y) - midiAreaY) / mLaneH));
    const auto& track = song->midiTracks[static_cast<size_t>(laneIdx)];

    if (!track.loaded || track.events.empty())
    {
        hoverMidiTrack = laneIdx;
        hoverEventTimeSec = -1.0;
        hoverEventSummary = track.trackName + " @ " + formatTimestampDynamic(tSec, true);
        repaint();
        return;
    }

    const float mouseX = static_cast<float>(mousePos.x);
    float bestDistPx = 10.0f;
    const TimedMidiEvent* bestEv = nullptr;
    const double viewEnd = getViewEndSeconds();

    auto it = std::lower_bound(track.events.begin(), track.events.end(), viewStartSec,
                               [](const TimedMidiEvent& ev, double t) { return ev.timeSeconds < t; });
    for (; it != track.events.end() && it->timeSeconds <= viewEnd; ++it)
    {
        if ((it->bytes[0] & 0xF0) == 0x80 || ((it->bytes[0] & 0xF0) == 0x90 && it->bytes[2] == 0))
            continue;

        const float evX = timeSecondsToX(it->timeSeconds);
        const float dist = std::abs(evX - mouseX);
        if (dist < bestDistPx)
        {
            bestDistPx = dist;
            bestEv = &(*it);
        }
    }

    if (bestEv != nullptr)
    {
        const uint32_t packed = (static_cast<uint32_t>(bestEv->size) << 24)
                              | (static_cast<uint32_t>(bestEv->bytes[0]) << 16)
                              | (static_cast<uint32_t>(bestEv->bytes[1]) << 8)
                              | static_cast<uint32_t>(bestEv->bytes[2]);
        hoverMidiTrack = laneIdx;
        hoverEventTimeSec = bestEv->timeSeconds;
        hoverEventSummary = track.trackName + " @ " + formatTimestampDynamic(bestEv->timeSeconds, true)
                          + utf8("  •  ") + MidiOutputDispatcher::formatPackedMessage(packed);
    }
    else
    {
        hoverMidiTrack = laneIdx;
        hoverEventTimeSec = -1.0;
        hoverEventSummary = track.trackName + " @ " + formatTimestampDynamic(tSec, true);
    }

    repaint();
}

void TimelineWaveformComponent::mouseMove(const juce::MouseEvent& event)
{
    if (collapsed)
    {
        setMouseCursor((!liveLockActive && getCollapsedBarRect().expanded(0.0f, 4.0f).contains(event.position))
                           ? juce::MouseCursor::PointingHandCursor
                           : juce::MouseCursor::NormalCursor);
        return;
    }
    setMouseCursor(juce::MouseCursor::NormalCursor);
    updateHoverInfo(event.getPosition());
}

void TimelineWaveformComponent::mouseExit(const juce::MouseEvent& /*event*/)
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
    hoveredLightCueIndex = -1;
    hoveredWingCueIndex = -1;
    if (hoverEventSummary.isNotEmpty())
    {
        hoverEventSummary.clear();
        hoverEventTimeSec = -1.0;
        hoverMidiTrack = -1;
        repaint();
    }
}

bool TimelineWaveformComponent::keyPressed(const juce::KeyPress& key)
{
    if (liveLockActive || collapsed)
        return false;

    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        && selectedLightCueIndex >= 0)
    {
        const SongData* song = engine.getCurrentSong();
        const auto& cues = getActiveDisplayCues(song);
        const size_t idx = static_cast<size_t>(selectedLightCueIndex);
        if (idx < cues.size() && onDeleteLightCue)
        {
            selectedLightCueIndex = -1;
            hoveredLightCueIndex = -1;
            lightDeleteCueBtn.setEnabled(false);
            onDeleteLightCue(idx);
            repaint();
            return true;
        }
    }
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        && selectedWingCueIndex >= 0)
    {
        const SongData* song = engine.getCurrentSong();
        const auto& cues = getActiveDisplayWingCues(song);
        const size_t idx = static_cast<size_t>(selectedWingCueIndex);
        if (idx < cues.size() && onDeleteWingCue)
        {
            selectedWingCueIndex = -1;
            hoveredWingCueIndex = -1;
            onDeleteWingCue(idx);
            repaint();
            return true;
        }
    }
    return false;
}

void TimelineWaveformComponent::mouseDown(const juce::MouseEvent& event)
{
    if (cachedDurSec <= 0.0)
        return;

    if (collapsed)
    {
        const auto bar = getCollapsedBarRect().expanded(0.0f, 4.0f);
        if (!bar.contains(event.position))
            return;

        const double clickedSec = collapsedBarXToTimeSeconds(event.position.x);
        if (event.mods.isPopupMenu())
        {
            if (liveLockActive)
                return;
            juce::PopupMenu menu;
            menu.addItem(1, utf8("Start-Cue (IN) hier setzen (") + formatTimestampDynamic(clickedSec, true) + ")");
            menu.addItem(2, utf8("End-Cue (OUT) hier setzen (") + formatTimestampDynamic(clickedSec, true) + ")");
            menu.addSeparator();
            menu.addItem(3, utf8("Start-Cue löschen"), cachedStartCueOn);
            menu.addItem(4, utf8("End-Cue löschen"),   cachedEndCueOn);
            menu.showMenuAsync(juce::PopupMenu::Options(), [this, clickedSec](int result)
            {
                if (result == 1 && onSetStartCueAt) onSetStartCueAt(clickedSec);
                else if (result == 2 && onSetEndCueAt) onSetEndCueAt(clickedSec);
                else if (result == 3 && onClearStartCue) onClearStartCue();
                else if (result == 4 && onClearEndCue) onClearEndCue();
            });
            return;
        }

        if (liveLockActive)
            return;

        currentDragMode = DragMode::SeekPlayhead;
        engine.seekToSeconds(clickedSec);
        refreshFromEngine();
        return;
    }

    const auto scrollBar = getScrollbarRect();
    if (scrollBar.expanded(0.0f, 3.0f).contains(event.position))
    {
        currentDragMode = DragMode::DragScrollbar;
        const double norm = juce::jlimit(0.0, 1.0,
                                         static_cast<double>((event.position.x - scrollBar.getX()) / scrollBar.getWidth()));
        viewStartSec = norm * cachedDurSec - getVisibleSpanSeconds() * 0.5;
        clampViewWindow();
        repaint();
        return;
    }

    const auto interactiveArea = getRulerRect().getUnion(getLanesContentRect());
    if (!interactiveArea.contains(event.position))
        return;

    const double clickedSec = xToTimeSeconds(event.position.x);

    if (event.mods.isPopupMenu())
    {
        const SongData* song = engine.getCurrentSong();
        const auto lightLaneRect = getLightLaneRect(song);
        if (liveLockActive)
        {
            if (lightLaneRect.contains(event.position))
            {
                juce::PopupMenu lockedMenu;
                lockedMenu.addItem(901, utf8("Live-Lock aktiv – Licht-Cues gesperrt"), false);
                lockedMenu.showMenuAsync(juce::PopupMenu::Options());
            }
            return;
        }

        if (lightLaneRect.contains(event.position))
        {
            const auto& cues = getActiveDisplayCues(song);
            const int hitIdx = findLightCueAtPosition(event.position, song, nullptr);
            if (hitIdx >= 0)
            {
                selectedLightCueIndex = hitIdx;
                selectedWingCueIndex = -1;
                lightDeleteCueBtn.setEnabled(true);
                repaint();
                showLightSceneMenu(true, static_cast<size_t>(hitIdx), cues[static_cast<size_t>(hitIdx)].timeSec);
            }
            else
            {
                showLightSceneMenu(false, 0, clickedSec);
            }
            return;
        }

        const auto wingLaneRect = getWingLaneRect(song);
        if (wingLaneRect.contains(event.position))
        {
            const auto& cues = getActiveDisplayWingCues(song);
            const int hitIdx = findWingCueAtPosition(event.position, song, nullptr);
            if (hitIdx >= 0)
            {
                selectedWingCueIndex = hitIdx;
                selectedLightCueIndex = -1;
                lightDeleteCueBtn.setEnabled(false);
                repaint();
                showWingCueMenu(true, static_cast<size_t>(hitIdx), cues[static_cast<size_t>(hitIdx)].timeSec);
            }
            else
            {
                showWingCueMenu(false, 0, clickedSec);
            }
            return;
        }

        juce::PopupMenu menu;
        menu.addItem(1, utf8("Start-Cue (IN) punktgenau hier setzen (") + formatTimestampDynamic(clickedSec, true) + ")");
        menu.addItem(2, utf8("End-Cue (OUT) punktgenau hier setzen (") + formatTimestampDynamic(clickedSec, true) + ")");
        menu.addSeparator();
        menu.addItem(5, utf8("Hier 5x näher hineinzoomen"));
        menu.addItem(6, utf8("Kompletten Song anzeigen (Zoom 1x)"), zoomFactor > 1.01);
        menu.addSeparator();
        menu.addItem(3, utf8("Start-Cue löschen"), cachedStartCueOn);
        menu.addItem(4, utf8("End-Cue löschen"),   cachedEndCueOn);

        const double normAtClick = (interactiveArea.getWidth() > 1.0f)
            ? static_cast<double>((event.position.x - interactiveArea.getX()) / interactiveArea.getWidth())
            : 0.5;

        menu.showMenuAsync(juce::PopupMenu::Options(), [this, clickedSec, normAtClick](int result)
        {
            if (result == 1 && onSetStartCueAt) onSetStartCueAt(clickedSec);
            else if (result == 2 && onSetEndCueAt) onSetEndCueAt(clickedSec);
            else if (result == 3 && onClearStartCue) onClearStartCue();
            else if (result == 4 && onClearEndCue) onClearEndCue();
            else if (result == 5) applyZoomAroundTime(zoomFactor * 5.0, clickedSec, normAtClick);
            else if (result == 6) resetZoomToFullSong();
        });
        return;
    }

    if (event.mods.isMiddleButtonDown() || event.mods.isAltDown())
    {
        currentDragMode = DragMode::PanTimeline;
        dragStartMouseX = event.position.x;
        dragStartViewSec = viewStartSec;
        return;
    }

    if (!liveLockActive && cachedStartCueOn && std::abs(event.position.x - timeSecondsToX(cachedStartCueSec)) <= 7.0f)
    {
        currentDragMode = DragMode::DragStartCue;
        return;
    }
    if (!liveLockActive && cachedEndCueOn && std::abs(event.position.x - timeSecondsToX(cachedEndCueSec)) <= 7.0f)
    {
        currentDragMode = DragMode::DragEndCue;
        return;
    }

    if (liveLockActive)
        return;

    const SongData* song = engine.getCurrentSong();
    const auto lightLaneRect = getLightLaneRect(song);
    const auto wingLaneRect  = getWingLaneRect(song);
    if (lightLaneRect.contains(event.position))
    {
        grabKeyboardFocus();
        selectedWingCueIndex = -1;
        const auto& cues = getActiveDisplayCues(song);
        bool hitDeleteBtn = false;
        const int hitIdx = findLightCueAtPosition(event.position, song, &hitDeleteBtn);
        if (hitIdx >= 0)
        {
            if (hitDeleteBtn && onDeleteLightCue)
            {
                selectedLightCueIndex = -1;
                hoveredLightCueIndex = -1;
                lightDeleteCueBtn.setEnabled(false);
                onDeleteLightCue(static_cast<size_t>(hitIdx));
                repaint();
                return;
            }
            selectedLightCueIndex = hitIdx;
            lightDeleteCueBtn.setEnabled(true);
            currentDragMode = DragMode::DragLightCue;
            draggingLightCueIndex = hitIdx;
            draggingLightCueTimeSec = cues[static_cast<size_t>(hitIdx)].timeSec;
            dragLightCueGrabOffsetPx = event.position.x - timeSecondsToX(draggingLightCueTimeSec);
            dragLightCueMoved = false;
            dragLightCueCopyMode = event.mods.isCtrlDown() || event.mods.isCommandDown();
            setMouseCursor(dragLightCueCopyMode ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
            repaint();
            return;
        }
        selectedLightCueIndex = -1;
        lightDeleteCueBtn.setEnabled(false);
    }
    else if (wingLaneRect.contains(event.position))
    {
        grabKeyboardFocus();
        selectedLightCueIndex = -1;
        lightDeleteCueBtn.setEnabled(false);
        const auto& cues = getActiveDisplayWingCues(song);
        bool hitDeleteBtn = false;
        const int hitIdx = findWingCueAtPosition(event.position, song, &hitDeleteBtn);
        if (hitIdx >= 0)
        {
            if (hitDeleteBtn && onDeleteWingCue)
            {
                selectedWingCueIndex = -1;
                hoveredWingCueIndex = -1;
                onDeleteWingCue(static_cast<size_t>(hitIdx));
                repaint();
                return;
            }
            selectedWingCueIndex = hitIdx;
            currentDragMode = DragMode::DragWingCue;
            draggingWingCueIndex = hitIdx;
            draggingWingCueTimeSec = cues[static_cast<size_t>(hitIdx)].timeSec;
            dragWingCueGrabOffsetPx = event.position.x - timeSecondsToX(draggingWingCueTimeSec);
            dragWingCueMoved = false;
            dragWingCueCopyMode = event.mods.isCtrlDown() || event.mods.isCommandDown();
            setMouseCursor(dragWingCueCopyMode ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
            repaint();
            return;
        }
        selectedWingCueIndex = -1;
    }
    else if (selectedLightCueIndex >= 0 || selectedWingCueIndex >= 0)
    {
        selectedLightCueIndex = -1;
        selectedWingCueIndex = -1;
        lightDeleteCueBtn.setEnabled(false);
        repaint();
    }

    currentDragMode = DragMode::SeekPlayhead;
    engine.seekToSeconds(clickedSec);
    if (onPlayheadScrubbed)
        onPlayheadScrubbed(clickedSec);
    refreshFromEngine();
}

void TimelineWaveformComponent::setLiveLockEnabled(bool locked)
{
    liveLockActive = locked;
    if (locked && (currentDragMode == DragMode::DragStartCue
                   || currentDragMode == DragMode::DragEndCue
                   || currentDragMode == DragMode::SeekPlayhead
                   || currentDragMode == DragMode::DragLightCue
                   || currentDragMode == DragMode::DragWingCue))
    {
        currentDragMode = DragMode::None;
        draggingLightCueIndex = -1;
        dragLightCueMoved = false;
        dragLightCueCopyMode = false;
        draggingWingCueIndex = -1;
        dragWingCueMoved = false;
        dragWingCueCopyMode = false;
    }
    resized();
    repaint();
}

void TimelineWaveformComponent::mouseDrag(const juce::MouseEvent& event)
{
    if (cachedDurSec <= 0.0)
        return;

    if (currentDragMode == DragMode::DragScrollbar)
    {
        const auto scrollBar = getScrollbarRect();
        if (scrollBar.getWidth() > 2.0f)
        {
            const double norm = juce::jlimit(0.0, 1.0,
                                             static_cast<double>((event.position.x - scrollBar.getX()) / scrollBar.getWidth()));
            viewStartSec = norm * cachedDurSec - getVisibleSpanSeconds() * 0.5;
            clampViewWindow();
            repaint();
        }
        return;
    }

    if (currentDragMode == DragMode::PanTimeline)
    {
        const auto content = getLanesContentRect();
        if (content.getWidth() > 2.0f)
        {
            const double dxNorm = static_cast<double>((event.position.x - dragStartMouseX) / content.getWidth());
            viewStartSec = dragStartViewSec - dxNorm * getVisibleSpanSeconds();
            clampViewWindow();
            repaint();
        }
        return;
    }

    if (liveLockActive)
        return;

    const double sec = collapsed ? collapsedBarXToTimeSeconds(event.position.x)
                                 : xToTimeSeconds(event.position.x);
    if (currentDragMode == DragMode::DragStartCue)
    {
        if (onSetStartCueAt) onSetStartCueAt(sec);
    }
    else if (currentDragMode == DragMode::DragEndCue)
    {
        if (onSetEndCueAt) onSetEndCueAt(sec);
    }
    else if (currentDragMode == DragMode::DragLightCue && draggingLightCueIndex >= 0)
    {
        if (std::abs(event.getDistanceFromDragStartX()) >= 3)
            dragLightCueMoved = true;

        dragLightCueCopyMode = event.mods.isCtrlDown() || event.mods.isCommandDown();
        setMouseCursor(dragLightCueCopyMode ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);

        const double adjustedSec = xToTimeSeconds(event.position.x - dragLightCueGrabOffsetPx);
        double targetSec = std::max(0.0, adjustedSec);
        const SongData* song = engine.getCurrentSong();
        juce::String snapTag;
        if (lightSnapBtn.getToggleState() && song != nullptr && song->beatMap.isValid())
        {
            targetSec = LightCueTrack::snapTimeToBeat(targetSec, song->beatMap);
            const int bIdx = song->beatMap.findBeatIndexAtOrBefore(targetSec + 0.01);
            if (bIdx >= 0 && static_cast<size_t>(bIdx) < song->beatMap.beats.size())
            {
                const auto& bm = song->beatMap.beats[static_cast<size_t>(bIdx)];
                snapTag = " [Snap T" + juce::String(bm.barIndex + 1) + "." + juce::String(bm.beatInBar) + "]";
            }
            else
            {
                snapTag = " [Beat-Snap]";
            }
        }
        else if (lightSnapBtn.getToggleState())
        {
            snapTag = " [Kein Beat-Raster]";
        }
        draggingLightCueTimeSec = targetSec;
        hoverEventSummary = (dragLightCueCopyMode ? "Licht-Cue kopieren (+) -> " : "Licht-Cue verschieben -> ")
                          + formatTimestampDynamic(targetSec, true) + snapTag;
        repaint();
    }
    else if (currentDragMode == DragMode::DragWingCue && draggingWingCueIndex >= 0)
    {
        if (std::abs(event.getDistanceFromDragStartX()) >= 3)
            dragWingCueMoved = true;

        dragWingCueCopyMode = event.mods.isCtrlDown() || event.mods.isCommandDown();
        setMouseCursor(dragWingCueCopyMode ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);

        const double adjustedSec = xToTimeSeconds(event.position.x - dragWingCueGrabOffsetPx);
        double targetSec = std::max(0.0, adjustedSec);
        const SongData* song = engine.getCurrentSong();
        juce::String snapTag;
        if (lightSnapBtn.getToggleState() && song != nullptr && song->beatMap.isValid())
        {
            targetSec = LightCueTrack::snapTimeToBeat(targetSec, song->beatMap);
            const int bIdx = song->beatMap.findBeatIndexAtOrBefore(targetSec + 0.01);
            if (bIdx >= 0 && static_cast<size_t>(bIdx) < song->beatMap.beats.size())
            {
                const auto& bm = song->beatMap.beats[static_cast<size_t>(bIdx)];
                snapTag = " [Snap T" + juce::String(bm.barIndex + 1) + "." + juce::String(bm.beatInBar) + "]";
            }
            else
            {
                snapTag = " [Beat-Snap]";
            }
        }
        else if (lightSnapBtn.getToggleState())
        {
            snapTag = " [Kein Beat-Raster]";
        }
        draggingWingCueTimeSec = targetSec;
        hoverEventSummary = (dragWingCueCopyMode ? "WING-Cue kopieren (+) -> " : "WING-Cue verschieben -> ")
                          + formatTimestampDynamic(targetSec, true) + snapTag;
        repaint();
    }
    else if (currentDragMode == DragMode::SeekPlayhead)
    {
        engine.seekToSeconds(sec);
        if (onPlayheadScrubbed)
            onPlayheadScrubbed(sec);
        refreshFromEngine();
    }
}

void TimelineWaveformComponent::mouseUp(const juce::MouseEvent& event)
{
    if (currentDragMode == DragMode::DragLightCue && draggingLightCueIndex >= 0)
    {
        const size_t idx = static_cast<size_t>(draggingLightCueIndex);
        const double newT = draggingLightCueTimeSec;
        const bool moved = dragLightCueMoved;
        const bool copyMode = dragLightCueCopyMode || event.mods.isCtrlDown() || event.mods.isCommandDown();
        draggingLightCueIndex = -1;
        dragLightCueMoved = false;
        dragLightCueCopyMode = false;
        currentDragMode = DragMode::None;
        setMouseCursor(juce::MouseCursor::NormalCursor);

        if (moved)
        {
            if (copyMode)
            {
                const auto& cues = getActiveDisplayCues(engine.getCurrentSong());
                if (idx < cues.size() && onRecordOrAddLightCue)
                {
                    LightCue copy = cues[idx];
                    copy.timeSec = std::max(0.0, newT);
                    copy.source = "manual";
                    onRecordOrAddLightCue(copy);
                }
            }
            else if (onMoveLightCue)
            {
                onMoveLightCue(idx, newT);
            }
        }
        repaint();
        return;
    }
    if (currentDragMode == DragMode::DragWingCue && draggingWingCueIndex >= 0)
    {
        const size_t idx = static_cast<size_t>(draggingWingCueIndex);
        const double newT = draggingWingCueTimeSec;
        const bool moved = dragWingCueMoved;
        const bool copyMode = dragWingCueCopyMode || event.mods.isCtrlDown() || event.mods.isCommandDown();
        draggingWingCueIndex = -1;
        dragWingCueMoved = false;
        dragWingCueCopyMode = false;
        currentDragMode = DragMode::None;
        setMouseCursor(juce::MouseCursor::NormalCursor);

        if (moved)
        {
            if (copyMode)
            {
                const auto& cues = getActiveDisplayWingCues(engine.getCurrentSong());
                if (idx < cues.size() && onAddWingCue)
                {
                    WingCue copy = cues[idx];
                    copy.timeSec = std::max(0.0, newT);
                    copy.source = "manual";
                    onAddWingCue(copy);
                }
            }
            else if (onMoveWingCue)
            {
                onMoveWingCue(idx, newT);
            }
        }
        repaint();
        return;
    }
    draggingLightCueIndex = -1;
    dragLightCueMoved = false;
    dragLightCueCopyMode = false;
    draggingWingCueIndex = -1;
    dragWingCueMoved = false;
    dragWingCueCopyMode = false;
    currentDragMode = DragMode::None;
}

void TimelineWaveformComponent::drawTimeRuler(juce::Graphics& g, juce::Rectangle<float> rulerRect) const
{
    g.setColour(juce::Colour(0xff0b1018));
    g.fillRoundedRectangle(rulerRect, 3.5f);
    g.setColour(StageColours::border.withAlpha(0.75f));
    g.drawRoundedRectangle(rulerRect, 3.5f, 1.0f);

    if (cachedDurSec <= 0.0 || rulerRect.getWidth() <= 20.0f)
        return;

    const double span = getVisibleSpanSeconds();
    const double approxSecPerMajor = span * (95.0 / static_cast<double>(rulerRect.getWidth()));

    static constexpr std::array<double, 17> niceSteps {{
        0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5,
        1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0, 600.0
    }};

    double majorStep = niceSteps.back();
    for (double s : niceSteps)
    {
        if (s >= approxSecPerMajor)
        {
            majorStep = s;
            break;
        }
    }

    const bool showMillis = (majorStep < 1.0);
    const double firstTick = std::floor(viewStartSec / majorStep) * majorStep;
    const double viewEnd   = getViewEndSeconds();

    juce::Graphics::ScopedSaveState clipGuard(g);
    g.reduceClipRegion(rulerRect.toNearestInt());

    g.setFont(juce::Font(juce::FontOptions(10.2f)));

    for (double t = firstTick; t <= viewEnd + majorStep * 0.5; t += majorStep)
    {
        if (t < -1.0e-6)
            continue;

        const float tx = timeSecondsToX(t);
        if (tx < rulerRect.getX() - 2.0f || tx > rulerRect.getRight() + 2.0f)
            continue;

        g.setColour(StageColours::border.brighter(0.25f));
        g.fillRect(juce::Rectangle<float>(tx, rulerRect.getBottom() - 6.0f, 1.0f, 6.0f));

        g.setColour(StageColours::textMuted);
        g.drawText(formatTimestampDynamic(t, showMillis),
                   juce::Rectangle<float>(tx + 3.0f, rulerRect.getY(), 82.0f, rulerRect.getHeight() - 1.0f),
                   juce::Justification::centredLeft, false);
    }
}

void TimelineWaveformComponent::drawSingleAudioTrackLane(juce::Graphics& g,
                                                         juce::Rectangle<float> laneRect,
                                                         const AudioTrackData& track,
                                                         size_t trackIdx,
                                                         bool isSilenced) const
{
    const juce::Colour baseCol = colourForAudioTrack(trackIdx);

    g.setColour(juce::Colour(0xff090d14));
    g.fillRoundedRectangle(laneRect, 4.0f);
    g.setColour(StageColours::border.withAlpha(0.75f));
    g.drawRoundedRectangle(laneRect, 4.0f, 1.0f);

    const float midY = laneRect.getCentreY();
    g.setColour(StageColours::border.withAlpha(0.35f));
    g.fillRect(juce::Rectangle<float>(laneRect.getX() + 1.0f, midY - 0.5f, laneRect.getWidth() - 2.0f, 1.0f));

    if (!track.loaded || track.buffer.getNumSamples() <= 0 || track.bufferSampleRate <= 0.0 || cachedDurSec <= 0.0)
        return;

    juce::Graphics::ScopedSaveState clipGuard(g);
    g.reduceClipRegion(laneRect.reduced(1.5f, 1.5f).toNearestInt());

    const auto inner = laneRect.reduced(2.0f, 2.0f);
    const float widthPx = inner.getWidth();
    if (widthPx <= 2.0f)
        return;

    const float halfH = inner.getHeight() * 0.47f;
    const double spanSec = getVisibleSpanSeconds();
    const int totalSamples = track.buffer.getNumSamples();
    const double samplesPerPixel = (spanSec * track.bufferSampleRate) / static_cast<double>(widthPx);
    const double samplesPerOverviewBin = static_cast<double>(totalSamples)
                                       / static_cast<double>(std::max<size_t>(1, track.overviewPeaksL.size()));

    const juce::Colour waveCol = isSilenced ? baseCol.withMultipliedAlpha(0.32f) : baseCol.withAlpha(0.90f);
    const juce::Colour waveColR = isSilenced ? baseCol.darker(0.2f).withMultipliedAlpha(0.32f)
                                             : baseCol.brighter(0.18f).withAlpha(0.78f);

    // Modus 1: Schnelle Übersichts-Mipmap bei herausgezoomter Komplettansicht
    if (!track.overviewPeaksL.empty() && samplesPerPixel > samplesPerOverviewBin * 1.25)
    {
        const int numCols = std::max(1, static_cast<int>(widthPx / 2.0f));
        const float colW = widthPx / static_cast<float>(numCols);
        const size_t binCount = track.overviewPeaksL.size();

        for (int c = 0; c < numCols; ++c)
        {
            const double t0 = viewStartSec + (static_cast<double>(c) / static_cast<double>(numCols)) * spanSec;
            const double t1 = viewStartSec + (static_cast<double>(c + 1) / static_cast<double>(numCols)) * spanSec;
            if (t0 >= track.durationSeconds)
                break;

            const int b0 = std::clamp(static_cast<int>((t0 / track.durationSeconds) * static_cast<double>(binCount)),
                                      0, static_cast<int>(binCount) - 1);
            const int b1 = std::clamp(static_cast<int>(std::ceil((t1 / track.durationSeconds) * static_cast<double>(binCount))),
                                      b0 + 1, static_cast<int>(binCount));

            float pkL = 0.0f;
            float pkR = 0.0f;
            for (int b = b0; b < b1; ++b)
            {
                pkL = std::max(pkL, track.overviewPeaksL[static_cast<size_t>(b)]);
                pkR = std::max(pkR, track.overviewPeaksR[static_cast<size_t>(b)]);
            }

            const float x = inner.getX() + static_cast<float>(c) * colW;
            const float hL = std::max(0.6f, pkL * halfH);
            const float hR = std::max(0.6f, pkR * halfH);

            g.setColour(waveCol);
            g.fillRect(juce::Rectangle<float>(x, midY - hL, std::max(1.2f, colW - 0.5f), hL));
            g.setColour(waveColR);
            g.fillRect(juce::Rectangle<float>(x, midY, std::max(1.2f, colW - 0.5f), hR));
        }
        return;
    }

    const float* bufL = track.buffer.getReadPointer(0);
    const float* bufR = (track.buffer.getNumChannels() > 1) ? track.buffer.getReadPointer(1) : bufL;

    // Modus 2: Mittlerer bis hoher Zoom (>= 16 Samples pro Pixel) -> Direkte Puffer-Abtastung pro Pixelspalte
    if (samplesPerPixel >= 16.0)
    {
        const int numCols = static_cast<int>(widthPx);
        for (int px = 0; px < numCols; ++px)
        {
            const double t0 = viewStartSec + (static_cast<double>(px) / static_cast<double>(numCols)) * spanSec;
            const double t1 = viewStartSec + (static_cast<double>(px + 1) / static_cast<double>(numCols)) * spanSec;

            const int s0 = static_cast<int>(std::floor(t0 * track.bufferSampleRate));
            const int s1 = std::min(totalSamples, static_cast<int>(std::ceil(t1 * track.bufferSampleRate)));
            if (s0 >= totalSamples)
                break;
            if (s1 <= 0 || s1 <= s0)
                continue;

            const int clampedS0 = std::max(0, s0);
            const int span = s1 - clampedS0;
            const int step = std::max(1, span / 192);

            float pkL = 0.0f;
            float pkR = 0.0f;
            for (int s = clampedS0; s < s1; s += step)
            {
                pkL = std::max(pkL, std::abs(bufL[s]));
                pkR = std::max(pkR, std::abs(bufR[s]));
            }

            const float x = inner.getX() + static_cast<float>(px);
            const float hL = std::min(halfH, pkL * halfH);
            const float hR = std::min(halfH, pkR * halfH);

            if (hL > 0.4f)
            {
                g.setColour(waveCol);
                g.fillRect(juce::Rectangle<float>(x, midY - hL, 1.0f, hL));
            }
            if (hR > 0.4f)
            {
                g.setColour(waveColR);
                g.fillRect(juce::Rectangle<float>(x, midY, 1.0f, hR));
            }
        }
        return;
    }

    // Modus 3: Extrem-Zoom (< 16 Samples pro Pixel) -> Exakte bipolare Sample-/Nulldurchgangs-Kurve!
    if (samplesPerPixel >= 1.2)
    {
        const int numCols = static_cast<int>(widthPx);
        for (int px = 0; px < numCols; ++px)
        {
            const double t0 = viewStartSec + (static_cast<double>(px) / static_cast<double>(numCols)) * spanSec;
            const double t1 = viewStartSec + (static_cast<double>(px + 1) / static_cast<double>(numCols)) * spanSec;

            const int s0 = std::max(0, static_cast<int>(std::floor(t0 * track.bufferSampleRate)));
            const int s1 = std::min(totalSamples, std::max(s0 + 1, static_cast<int>(std::ceil(t1 * track.bufferSampleRate))));
            if (s0 >= totalSamples)
                break;

            float minL = 1.0f, maxL = -1.0f;
            float minR = 1.0f, maxR = -1.0f;
            for (int s = s0; s < s1; ++s)
            {
                minL = std::min(minL, bufL[s]);
                maxL = std::max(maxL, bufL[s]);
                minR = std::min(minR, bufR[s]);
                maxR = std::max(maxR, bufR[s]);
            }

            const float x = inner.getX() + static_cast<float>(px);
            if (track.isStereo && bufR != bufL)
            {
                const float yR0 = midY - juce::jlimit(-1.0f, 1.0f, maxR) * halfH;
                const float yR1 = midY - juce::jlimit(-1.0f, 1.0f, minR) * halfH;
                g.setColour(waveColR.withAlpha(0.55f));
                g.fillRect(juce::Rectangle<float>(x, yR0, 1.1f, std::max(1.2f, yR1 - yR0)));
            }

            const float yL0 = midY - juce::jlimit(-1.0f, 1.0f, maxL) * halfH;
            const float yL1 = midY - juce::jlimit(-1.0f, 1.0f, minL) * halfH;
            g.setColour(waveCol);
            g.fillRect(juce::Rectangle<float>(x, yL0, 1.2f, std::max(1.3f, yL1 - yL0)));
        }
    }
    else
    {
        // Einzel-Sample-Kurve (< 1.2 Samples pro Pixel)
        const int firstSample = std::max(0, static_cast<int>(std::floor(viewStartSec * track.bufferSampleRate)) - 1);
        const int lastSample  = std::min(totalSamples - 1,
                                         static_cast<int>(std::ceil(getViewEndSeconds() * track.bufferSampleRate)) + 1);
        if (lastSample <= firstSample)
            return;

        auto buildSamplePath = [&](const float* data)
        {
            juce::Path path;
            bool started = false;
            for (int s = firstSample; s <= lastSample; ++s)
            {
                const double sec = static_cast<double>(s) / track.bufferSampleRate;
                const float x = timeSecondsToX(sec);
                const float y = midY - juce::jlimit(-1.0f, 1.0f, data[s]) * halfH;
                if (!started)
                {
                    path.startNewSubPath(x, y);
                    started = true;
                }
                else
                {
                    path.lineTo(x, y);
                }
            }
            return path;
        };

        if (track.isStereo && bufR != bufL)
        {
            g.setColour(waveColR.withAlpha(0.65f));
            g.strokePath(buildSamplePath(bufR), juce::PathStrokeType(1.3f));
        }
        g.setColour(waveCol);
        g.strokePath(buildSamplePath(bufL), juce::PathStrokeType(1.6f));
    }
}

void TimelineWaveformComponent::drawZoomScrollbar(juce::Graphics& g, juce::Rectangle<float> barRect) const
{
    g.setColour(juce::Colour(0xff090d14));
    g.fillRoundedRectangle(barRect, 5.0f);
    g.setColour(StageColours::border.withAlpha(0.75f));
    g.drawRoundedRectangle(barRect, 5.0f, 1.0f);

    if (cachedDurSec <= 0.0)
        return;

    const float startNorm = static_cast<float>(juce::jlimit(0.0, 1.0, viewStartSec / cachedDurSec));
    const float spanNorm  = static_cast<float>(juce::jlimit(0.015, 1.0, getVisibleSpanSeconds() / cachedDurSec));
    const float thumbW = std::max(14.0f, barRect.getWidth() * spanNorm);
    const float thumbX = juce::jlimit(barRect.getX(), barRect.getRight() - thumbW,
                                      barRect.getX() + barRect.getWidth() * startNorm);

    g.setColour(StageColours::accentCyan.withAlpha(0.32f));
    g.fillRoundedRectangle(juce::Rectangle<float>(thumbX, barRect.getY() + 1.5f, thumbW, barRect.getHeight() - 3.0f), 4.0f);
    g.setColour(StageColours::accentCyan);
    g.drawRoundedRectangle(juce::Rectangle<float>(thumbX, barRect.getY() + 1.5f, thumbW, barRect.getHeight() - 3.0f), 4.0f, 1.0f);

    // Cue- & Playhead-Markierungen auf der Minimap
    if (cachedStartCueOn)
    {
        const float cx = barRect.getX() + static_cast<float>(cachedStartCueSec / cachedDurSec) * barRect.getWidth();
        g.setColour(StageColours::startGreen);
        g.fillRect(juce::Rectangle<float>(cx - 1.0f, barRect.getY(), 2.0f, barRect.getHeight()));
    }
    if (cachedEndCueOn && cachedEndCueSec > 0.0)
    {
        const float cx = barRect.getX() + static_cast<float>(cachedEndCueSec / cachedDurSec) * barRect.getWidth();
        g.setColour(StageColours::stopRed);
        g.fillRect(juce::Rectangle<float>(cx - 1.0f, barRect.getY(), 2.0f, barRect.getHeight()));
    }
    const float px = barRect.getX() + static_cast<float>(cachedPosSec / cachedDurSec) * barRect.getWidth();
    g.setColour(StageColours::warningAmber);
    g.fillRect(juce::Rectangle<float>(px - 1.0f, barRect.getY(), 2.0f, barRect.getHeight()));
}

void TimelineWaveformComponent::paint(juce::Graphics& g)
{
    auto outer = getLocalBounds().toFloat();
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(outer, 10.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(outer.reduced(0.5f), 10.0f, 1.2f);

    if (collapsed)
    {
        const auto bar = getCollapsedBarRect();
        g.setColour(juce::Colour(0xff090d14));
        g.fillRoundedRectangle(bar, 6.0f);
        g.setColour(StageColours::border.withAlpha(0.85f));
        g.drawRoundedRectangle(bar, 6.0f, 1.0f);

        if (cachedDurSec > 0.0 && bar.getWidth() > 4.0f)
        {
            const float posFrac = static_cast<float>(juce::jlimit(0.0, 1.0, cachedPosSec / cachedDurSec));
            const float fillW   = bar.getWidth() * posFrac;
            const juce::Colour fillCol = engine.isPlaying() ? StageColours::startGreen : StageColours::accentCyan;

            if (fillW > 1.0f)
            {
                g.setColour(fillCol.withAlpha(0.38f));
                g.fillRoundedRectangle(bar.withWidth(fillW), 6.0f);
            }

            if (cachedStartCueOn)
            {
                const float sx = bar.getX() + static_cast<float>(juce::jlimit(0.0, 1.0, cachedStartCueSec / cachedDurSec)) * bar.getWidth();
                g.setColour(StageColours::startGreen);
                g.fillRect(juce::Rectangle<float>(sx - 1.2f, bar.getY(), 2.4f, bar.getHeight()));
            }
            if (cachedEndCueOn && cachedEndCueSec > 0.0)
            {
                const float ex = bar.getX() + static_cast<float>(juce::jlimit(0.0, 1.0, cachedEndCueSec / cachedDurSec)) * bar.getWidth();
                g.setColour(StageColours::stopRed);
                g.fillRect(juce::Rectangle<float>(ex - 1.2f, bar.getY(), 2.4f, bar.getHeight()));
            }

            const float px = bar.getX() + fillW;
            g.setColour(StageColours::warningAmber);
            g.fillRoundedRectangle(juce::Rectangle<float>(px - 2.0f, bar.getY() - 1.5f, 4.0f, bar.getHeight() + 3.0f), 2.0f);
        }

        auto timeRect = getLocalBounds().reduced(10, 4).removeFromRight(84);
        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
        const auto fmtShort = [](double s)
        {
            const int tot = std::max(0, static_cast<int>(std::floor(s + 0.0001)));
            return juce::String::formatted("%02d:%02d", tot / 60, tot % 60);
        };
        g.drawText(fmtShort(cachedPosSec) + " / " + fmtShort(cachedDurSec),
                   timeRect, juce::Justification::centredRight, false);
        return;
    }

    // 1. Kopfleiste (Titel + Zoom-Faktor + Hover-Inspektor)
    auto topBar = getLocalBounds().reduced(12, 5).removeFromTop(kToolbarHeight);
    topBar.removeFromLeft(28); // Platz für Einklapp-Button "▾"
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    const juce::String zoomTag = (zoomFactor < 9.95)
        ? juce::String(zoomFactor, 1) + "x"
        : juce::String(static_cast<int>(std::round(zoomFactor))) + "x";
    g.drawText("SPUR-WELLENFORMEN (" + zoomTag + ")", topBar.removeFromLeft(196),
               juce::Justification::centredLeft, true);

    topBar.removeFromLeft(595); // Platz für Zoom- + Licht-Controls
    if (hoverEventSummary.isNotEmpty())
    {
        g.setColour(StageColours::accentCyan.brighter(0.2f));
        g.setFont(juce::Font(juce::FontOptions(11.8f)));
        g.drawText(hoverEventSummary, topBar, juce::Justification::centredRight, true);
    }
    else
    {
        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.5f)));
        g.drawText(utf8("Mausrad / Pinch = Zoom  •  Shift+Rad = Scrollen  •  Rechtsklick = Start-/End-Cue"),
                   topBar, juce::Justification::centredRight, true);
    }

    // 2. Zeitlineal
    const auto rulerRect = getRulerRect();
    const float gutterX = outer.getX() + 8.0f;
    const float gutterW = static_cast<float>(kLabelGutterWidth - 6);

    auto rulerLabel = juce::Rectangle<float>(gutterX, rulerRect.getY(), gutterW, rulerRect.getHeight());
    g.setColour(StageColours::bgCard);
    g.fillRoundedRectangle(rulerLabel, 3.5f);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
    g.drawText("ZEIT (MM:SS)", rulerLabel, juce::Justification::centred, false);

    drawTimeRuler(g, rulerRect);

    // 3. Einzelne Audio-Wellenform-Spuren + MIDI-Event-Spuren
    const SongData* song = engine.getCurrentSong();
    const auto content = getLanesContentRect();
    const size_t numAudio = (song != nullptr && song->numAudioTracks > 0)
        ? song->numAudioTracks
        : engine.getActiveAudioTrackCount();
    const size_t rawNumMidi = (song != nullptr)
        ? song->numMidiTracks
        : engine.getActiveMidiTrackCount();
    const size_t numMidi = midiLanesVisible ? rawNumMidi : 0u;

    bool anySolo = false;
    for (size_t a = 0; a < numAudio; ++a)
        anySolo = anySolo || engine.isAudioTrackSoloed(a);

    const float laneGap = 2.5f;
    const size_t totalLanes = numAudio + numMidi + 2u;
    const float totalWeight = static_cast<float>(numAudio) * 1.45f
                            + static_cast<float>(numMidi) * 0.90f
                            + 1.05f
                            + 0.95f;
    const float totalGaps = laneGap * static_cast<float>(std::max<size_t>(1, totalLanes) - 1u);
    const float usableH = std::max(40.0f, content.getHeight() - totalGaps);
    const float unitH = usableH / std::max(1.0f, totalWeight);
    const float audioLaneH = unitH * 1.45f;
    const float midiLaneH  = unitH * 0.90f;
    const float lightLaneH = unitH * 1.05f;
    const float wingLaneH  = unitH * 0.95f;

    float curY = content.getY();

    // 3a. Alle einzelnen Audiospuren zeichnen
    for (size_t a = 0; a < numAudio; ++a)
    {
        const auto laneRect  = juce::Rectangle<float>(content.getX(), curY, content.getWidth(), audioLaneH);
        const auto labelRect = juce::Rectangle<float>(gutterX, curY, gutterW, audioLaneH);
        const juce::Colour col = colourForAudioTrack(a);
        const bool silenced = anySolo ? !engine.isAudioTrackSoloed(a) : engine.isAudioTrackMuted(a);

        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(labelRect, 4.0f);
        g.setColour(silenced ? StageColours::border.withAlpha(0.4f) : col.withAlpha(0.55f));
        g.drawRoundedRectangle(labelRect, 4.0f, 1.0f);

        juce::String tName = (song != nullptr && a < song->numAudioTracks && song->audioTracks[a].trackName.isNotEmpty())
            ? song->audioTracks[a].trackName
            : ("Audio " + juce::String(a + 1));
        if (silenced)
            tName += " [M]";

        g.setColour(silenced ? StageColours::textMuted : StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(11.2f).withStyle("Bold")));
        g.drawText(tName, labelRect.reduced(5.0f, 0.0f), juce::Justification::centredLeft, true);

        if (song != nullptr && a < song->numAudioTracks)
            drawSingleAudioTrackLane(g, laneRect, song->audioTracks[a], a, silenced);
        else
        {
            g.setColour(juce::Colour(0xff090d14));
            g.fillRoundedRectangle(laneRect, 4.0f);
        }

        curY += audioLaneH + laneGap;
    }

    // 3b. Alle einzelnen MIDI-Spuren synchron im gleichen Zoom-Fenster zeichnen
    const double viewEnd = getViewEndSeconds();
    for (size_t m = 0; m < numMidi; ++m)
    {
        const auto laneRect  = juce::Rectangle<float>(content.getX(), curY, content.getWidth(), midiLaneH);
        const auto labelRect = juce::Rectangle<float>(gutterX, curY, gutterW, midiLaneH);
        const juce::Colour trackCol = colourForMidiTrack(m);

        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(labelRect, 4.0f);
        g.setColour(trackCol.withAlpha(0.45f));
        g.drawRoundedRectangle(labelRect, 4.0f, 1.0f);

        juce::String mName = (song != nullptr && m < song->numMidiTracks && song->midiTracks[m].trackName.isNotEmpty())
            ? song->midiTracks[m].trackName
            : ("MIDI " + juce::String(m + 1));
        if (song != nullptr && m < song->numMidiTracks && song->midiTracks[m].loaded)
            mName += " (" + juce::String(song->midiTracks[m].events.size()) + ")";

        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(10.8f).withStyle("Bold")));
        g.drawText(mName, labelRect.reduced(5.0f, 0.0f), juce::Justification::centredLeft, true);

        g.setColour(juce::Colour(0xff0b1019));
        g.fillRoundedRectangle(laneRect, 4.0f);
        g.setColour(hoverMidiTrack == static_cast<int>(m) ? trackCol.withAlpha(0.65f) : StageColours::border.withAlpha(0.70f));
        g.drawRoundedRectangle(laneRect, 4.0f, 1.0f);

        if (song != nullptr && m < song->numMidiTracks && song->midiTracks[m].loaded && cachedDurSec > 0.0)
        {
            juce::Graphics::ScopedSaveState clipGuard(g);
            g.reduceClipRegion(laneRect.reduced(1.0f, 1.0f).toNearestInt());

            const auto& events = song->midiTracks[m].events;
            const float innerTop = laneRect.getY() + 2.0f;
            const float innerH   = std::max(4.0f, laneRect.getHeight() - 4.0f);

            auto it = std::lower_bound(events.begin(), events.end(), viewStartSec,
                                       [](const TimedMidiEvent& ev, double t) { return ev.timeSeconds < t; });
            for (; it != events.end() && it->timeSeconds <= viewEnd; ++it)
            {
                const auto& ev = *it;
                const uint8_t status = ev.bytes[0] & 0xF0;
                if (status == 0x80 || (status == 0x90 && ev.bytes[2] == 0))
                    continue;

                const float ex = timeSecondsToX(ev.timeSeconds);
                const bool isHovered = (hoverMidiTrack == static_cast<int>(m)
                                        && std::abs(ev.timeSeconds - hoverEventTimeSec) < 1.0e-4);

                if (status == 0xC0)
                {
                    g.setColour(isHovered ? juce::Colours::white : StageColours::stopRed.brighter(0.25f));
                    g.fillRect(juce::Rectangle<float>(ex - 1.0f, innerTop, 2.2f, innerH));
                    juce::Path flag;
                    flag.addTriangle(ex, innerTop, ex + 6.5f, innerTop + 3.5f, ex, innerTop + 7.0f);
                    g.fillPath(flag);
                }
                else if (status == 0xB0)
                {
                    g.setColour(isHovered ? juce::Colours::white : trackCol.brighter(0.2f));
                    g.fillRect(juce::Rectangle<float>(ex - 0.9f, innerTop + 1.0f, 1.8f, innerH - 2.0f));
                    g.fillEllipse(ex - 2.4f, laneRect.getCentreY() - 2.4f, 4.8f, 4.8f);
                }
                else
                {
                    const float pitchNorm = juce::jlimit(0.1f, 0.9f, static_cast<float>(ev.bytes[1]) / 127.0f);
                    const float barH = std::max(3.5f, innerH * 0.48f);
                    const float barY = innerTop + (1.0f - pitchNorm) * (innerH - barH);

                    g.setColour(isHovered ? juce::Colours::white : trackCol.withAlpha(0.90f));
                    g.fillRoundedRectangle(juce::Rectangle<float>(ex - 1.3f, barY, 3.0f, barH), 1.2f);
                }
            }
        }

        curY += midiLaneH + laneGap;
    }

    // 3b-licht. Dedizierte Licht-Timeline-Spur (lights.json)
    {
        const auto lightLaneRect  = juce::Rectangle<float>(content.getX(), curY, content.getWidth(), lightLaneH);
        const auto lightLabelRect = juce::Rectangle<float>(gutterX, curY, gutterW, lightLaneH);
        const auto& cues = getActiveDisplayCues(song);

        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(lightLabelRect, 4.0f);
        g.setColour(StageColours::warningAmber.withAlpha(0.55f));
        g.drawRoundedRectangle(lightLabelRect, 4.0f, 1.0f);

        g.setColour(StageColours::warningAmber);
        g.setFont(juce::Font(juce::FontOptions(10.8f).withStyle("Bold")));
        g.drawText("Licht (" + juce::String(static_cast<int>(cues.size())) + ")",
                   lightLabelRect.reduced(5.0f, 0.0f), juce::Justification::centredLeft, true);

        g.setColour(juce::Colour(0xff10131c));
        g.fillRoundedRectangle(lightLaneRect, 4.0f);
        g.setColour(StageColours::warningAmber.withAlpha(0.45f));
        g.drawRoundedRectangle(lightLaneRect, 4.0f, 1.0f);

        if (cachedDurSec > 0.0)
        {
            juce::Graphics::ScopedSaveState clipGuard(g);
            g.reduceClipRegion(lightLaneRect.reduced(1.0f, 1.0f).toNearestInt());

            if (cues.empty())
            {
                g.setColour(StageColours::textMuted.withAlpha(0.55f));
                g.setFont(juce::Font(juce::FontOptions(10.5f)));
                g.drawText(utf8("Keine Licht-Cues (Rechtsklick oder 'Licht-Bar' → Cue setzen / MIDI→Licht)"),
                           lightLaneRect.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);
            }
            else
            {
                for (size_t i = 0; i < cues.size(); ++i)
                {
                    const bool isDraggingThis = (currentDragMode == DragMode::DragLightCue
                                              && draggingLightCueIndex == static_cast<int>(i));
                    const bool isMovingThis = isDraggingThis && !dragLightCueCopyMode;
                    const bool isSelected = (selectedLightCueIndex == static_cast<int>(i));
                    const bool isHovered = (hoveredLightCueIndex == static_cast<int>(i));
                    const double cueT = isMovingThis ? draggingLightCueTimeSec : cues[i].timeSec;
                    if (cueT < viewStartSec - 10.0 || cueT > viewEnd + 2.0)
                        continue;

                    const float cx = timeSecondsToX(cueT);
                    const auto pill = getLightCuePillRect(cues, i, lightLaneRect);
                    const float maxPillW = pill.getWidth();

                    const juce::Colour cueCol = isMovingThis
                        ? juce::Colours::white
                        : (isSelected
                            ? StageColours::accentCyan
                            : (cues[i].source == "record" ? StageColours::stopRed.brighter(0.2f) : StageColours::warningAmber));

                    g.setColour(cueCol);
                    g.fillRect(juce::Rectangle<float>(cx - 1.0f, lightLaneRect.getY() + 1.0f,
                                                      (isSelected || isMovingThis) ? 2.8f : 2.2f,
                                                      lightLaneRect.getHeight() - 2.0f));

                    if (maxPillW >= 22.0f && cx < lightLaneRect.getRight() && cx + maxPillW > lightLaneRect.getX())
                    {
                        g.setColour(cueCol.withAlpha(isSelected ? 0.36f : (isHovered ? 0.30f : 0.22f)));
                        g.fillRoundedRectangle(pill, 3.0f);
                        g.setColour(isSelected ? juce::Colours::white : cueCol.withAlpha(0.90f));
                        g.drawRoundedRectangle(pill, 3.0f, isSelected ? 1.8f : 1.0f);

                        auto textRect = pill.reduced(4.0f, 0.0f);
                        if (!liveLockActive && maxPillW >= 38.0f && (isSelected || isHovered))
                        {
                            const float btnSize = std::min(14.0f, pill.getHeight() - 3.0f);
                            const auto delRect = juce::Rectangle<float>(pill.getRight() - btnSize - 2.5f,
                                                                        pill.getCentreY() - btnSize * 0.5f,
                                                                        btnSize,
                                                                        btnSize);
                            g.setColour(StageColours::stopRed.withAlpha(0.85f));
                            g.fillRoundedRectangle(delRect, 2.5f);
                            g.setColour(juce::Colours::white);
                            g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
                            g.drawText(utf8("×"), delRect, juce::Justification::centred, false);
                            textRect.removeFromRight(btnSize + 4.0f);
                        }

                        g.setColour(StageColours::textPrimary);
                        g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
                        const juce::String pillLabel = cues[i].label.isNotEmpty() ? cues[i].label : cues[i].sceneId;
                        g.drawText(pillLabel, textRect, juce::Justification::centredLeft, true);
                    }
                }

                if (currentDragMode == DragMode::DragLightCue
                    && dragLightCueCopyMode
                    && draggingLightCueIndex >= 0
                    && static_cast<size_t>(draggingLightCueIndex) < cues.size())
                {
                    const auto& srcCue = cues[static_cast<size_t>(draggingLightCueIndex)];
                    const float gx = timeSecondsToX(draggingLightCueTimeSec);
                    const float ghostW = std::min(148.0f, std::max(44.0f, lightLaneRect.getRight() - gx - 3.0f));
                    const auto ghostCol = StageColours::startGreen;
                    g.setColour(ghostCol);
                    g.fillRect(juce::Rectangle<float>(gx - 1.0f, lightLaneRect.getY() + 1.0f,
                                                      2.8f, lightLaneRect.getHeight() - 2.0f));
                    auto ghostPill = juce::Rectangle<float>(gx + 2.0f, lightLaneRect.getY() + 3.0f,
                                                            ghostW, std::max(12.0f, lightLaneRect.getHeight() - 6.0f));
                    g.setColour(ghostCol.withAlpha(0.32f));
                    g.fillRoundedRectangle(ghostPill, 3.0f);
                    g.setColour(juce::Colours::white);
                    g.drawRoundedRectangle(ghostPill, 3.0f, 1.6f);
                    g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
                    const juce::String srcLbl = srcCue.label.isNotEmpty() ? srcCue.label : srcCue.sceneId;
                    g.drawText("+ " + srcLbl, ghostPill.reduced(4.0f, 0.0f), juce::Justification::centredLeft, true);
                }
            }
        }
        curY += lightLaneH + laneGap;
    }

    // 3b-wing. Dedizierte Behringer WING FX Timeline-Spur (wing.json)
    {
        const auto wingLaneRect  = juce::Rectangle<float>(content.getX(), curY, content.getWidth(), wingLaneH);
        const auto wingLabelRect = juce::Rectangle<float>(gutterX, curY, gutterW, wingLaneH);
        const auto& cues = getActiveDisplayWingCues(song);

        g.setColour(StageColours::bgCard);
        g.fillRoundedRectangle(wingLabelRect, 4.0f);
        g.setColour(juce::Colour(0xffc084fc).withAlpha(0.55f));
        g.drawRoundedRectangle(wingLabelRect, 4.0f, 1.0f);

        g.setColour(juce::Colour(0xffc084fc));
        g.setFont(juce::Font(juce::FontOptions(10.8f).withStyle("Bold")));
        g.drawText("WING FX (" + juce::String(static_cast<int>(cues.size())) + ")",
                   wingLabelRect.reduced(5.0f, 0.0f), juce::Justification::centredLeft, true);

        g.setColour(juce::Colour(0xff10131c));
        g.fillRoundedRectangle(wingLaneRect, 4.0f);
        g.setColour(juce::Colour(0xffc084fc).withAlpha(0.45f));
        g.drawRoundedRectangle(wingLaneRect, 4.0f, 1.0f);

        if (cachedDurSec > 0.0)
        {
            juce::Graphics::ScopedSaveState clipGuard(g);
            g.reduceClipRegion(wingLaneRect.reduced(1.0f, 1.0f).toNearestInt());

            if (cues.empty())
            {
                g.setColour(StageColours::textMuted.withAlpha(0.55f));
                g.setFont(juce::Font(juce::FontOptions(10.5f)));
                g.drawText(utf8("Keine WING-Cues (Rechtsklick = MG1 / MG2 / +4 dB setzen)"),
                           wingLaneRect.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);
            }
            else
            {
                for (size_t i = 0; i < cues.size(); ++i)
                {
                    const bool isDraggingThis = (currentDragMode == DragMode::DragWingCue
                                              && draggingWingCueIndex == static_cast<int>(i));
                    const bool isMovingThis = isDraggingThis && !dragWingCueCopyMode;
                    const bool isSelected = (selectedWingCueIndex == static_cast<int>(i));
                    const bool isHovered = (hoveredWingCueIndex == static_cast<int>(i));
                    const double cueT = isMovingThis ? draggingWingCueTimeSec : cues[i].timeSec;
                    if (cueT < viewStartSec - 10.0 || cueT > viewEnd + 2.0)
                        continue;

                    const float cx = timeSecondsToX(cueT);
                    const auto pill = getWingCuePillRect(cues, i, wingLaneRect);
                    const float maxPillW = pill.getWidth();

                    const juce::Colour cueCol = isMovingThis
                        ? juce::Colours::white
                        : (isSelected ? StageColours::accentCyan : colourForWingAction(cues[i].action));

                    g.setColour(cueCol);
                    g.fillRect(juce::Rectangle<float>(cx - 1.0f, wingLaneRect.getY() + 1.0f,
                                                      (isSelected || isMovingThis) ? 2.8f : 2.2f,
                                                      wingLaneRect.getHeight() - 2.0f));

                    if (maxPillW >= 22.0f && cx < wingLaneRect.getRight() && cx + maxPillW > wingLaneRect.getX())
                    {
                        g.setColour(cueCol.withAlpha(isSelected ? 0.36f : (isHovered ? 0.30f : 0.22f)));
                        g.fillRoundedRectangle(pill, 3.0f);
                        g.setColour(isSelected ? juce::Colours::white : cueCol.withAlpha(0.90f));
                        g.drawRoundedRectangle(pill, 3.0f, isSelected ? 1.8f : 1.0f);

                        auto textRect = pill.reduced(4.0f, 0.0f);
                        if (!liveLockActive && maxPillW >= 38.0f && (isSelected || isHovered))
                        {
                            const float btnSize = std::min(14.0f, pill.getHeight() - 2.0f);
                            const auto delRect = juce::Rectangle<float>(pill.getRight() - btnSize - 2.5f,
                                                                        pill.getCentreY() - btnSize * 0.5f,
                                                                        btnSize,
                                                                        btnSize);
                            g.setColour(StageColours::stopRed.withAlpha(0.85f));
                            g.fillRoundedRectangle(delRect, 2.5f);
                            g.setColour(juce::Colours::white);
                            g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
                            g.drawText(utf8("×"), delRect, juce::Justification::centred, false);
                            textRect.removeFromRight(btnSize + 4.0f);
                        }

                        g.setColour(StageColours::textPrimary);
                        g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
                        const juce::String pillLabel = cues[i].label.isNotEmpty()
                            ? cues[i].label
                            : WingCueTrack::defaultLabelForAction(cues[i].action);
                        g.drawText(pillLabel, textRect, juce::Justification::centredLeft, true);
                    }
                }

                if (currentDragMode == DragMode::DragWingCue
                    && dragWingCueCopyMode
                    && draggingWingCueIndex >= 0
                    && static_cast<size_t>(draggingWingCueIndex) < cues.size())
                {
                    const auto& srcCue = cues[static_cast<size_t>(draggingWingCueIndex)];
                    const float gx = timeSecondsToX(draggingWingCueTimeSec);
                    const float ghostW = std::min(148.0f, std::max(44.0f, wingLaneRect.getRight() - gx - 3.0f));
                    const auto ghostCol = StageColours::startGreen;
                    g.setColour(ghostCol);
                    g.fillRect(juce::Rectangle<float>(gx - 1.0f, wingLaneRect.getY() + 1.0f,
                                                      2.8f, wingLaneRect.getHeight() - 2.0f));
                    auto ghostPill = juce::Rectangle<float>(gx + 2.0f, wingLaneRect.getY() + 3.0f,
                                                            ghostW, std::max(12.0f, wingLaneRect.getHeight() - 6.0f));
                    g.setColour(ghostCol.withAlpha(0.32f));
                    g.fillRoundedRectangle(ghostPill, 3.0f);
                    g.setColour(juce::Colours::white);
                    g.drawRoundedRectangle(ghostPill, 3.0f, 1.6f);
                    g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
                    const juce::String srcLbl = srcCue.label.isNotEmpty()
                        ? srcCue.label
                        : WingCueTrack::defaultLabelForAction(srcCue.action);
                    g.drawText("+ " + srcLbl, ghostPill.reduced(4.0f, 0.0f), juce::Justification::centredLeft, true);
                }
            }
        }
    }

    // 3c. Beat-1- & Takt-Raster aus geladener beats.json zeichnen
    if (song != nullptr && song->beatMap.isValid() && cachedDurSec > 0.0)
    {
        juce::Graphics::ScopedSaveState clipGuard(g);
        g.reduceClipRegion(content.toNearestInt());

        const auto& beats = song->beatMap.beats;
        const int startIdx = std::max(0, song->beatMap.findBeatIndexAtOrBefore(viewStartSec));
        const double pxPerSec = (getVisibleSpanSeconds() > 0.0)
            ? (static_cast<double>(content.getWidth()) / getVisibleSpanSeconds())
            : 0.0;
        const double pxPerBeat = pxPerSec * (60.0 / std::max(30.0, song->beatMap.averageBpm));
        const bool drawSubBeats = (pxPerBeat >= 10.0);
        const bool drawBarLabels = (pxPerBeat * std::max(1, song->beatMap.beatsPerBar) >= 28.0);

        for (size_t i = static_cast<size_t>(startIdx); i < beats.size(); ++i)
        {
            const auto& bm = beats[i];
            if (bm.timeSec > viewEnd)
                break;

            const float bx = timeSecondsToX(bm.timeSec);
            if (bx < content.getX() - 1.0f || bx > content.getRight() + 1.0f)
                continue;

            if (bm.beatInBar == 1)
            {
                g.setColour(StageColours::accentCyan.withAlpha(0.32f));
                g.drawVerticalLine(static_cast<int>(std::lround(bx)), content.getY(), content.getBottom());

                if (drawBarLabels)
                {
                    g.setColour(StageColours::accentCyan.withAlpha(0.80f));
                    g.setFont(juce::Font(juce::FontOptions(9.5f).withStyle("Bold")));
                    g.drawText("T" + juce::String(bm.barIndex + 1),
                               juce::Rectangle<float>(bx + 3.0f, content.getY() + 1.0f, 32.0f, 12.0f),
                               juce::Justification::centredLeft,
                               false);
                }
            }
            else if (drawSubBeats)
            {
                g.setColour(StageColours::textMuted.withAlpha(0.14f));
                g.drawVerticalLine(static_cast<int>(std::lround(bx)), content.getY(), content.getBottom());
            }
        }
    }

    // 4. Durchgehende Start-Cue (IN), End-Cue (OUT) & Playhead-Linien (geclippt auf sichtbares Zoom-Fenster)
    if (cachedDurSec > 0.0)
    {
        auto overlayRect = rulerRect.getUnion(content);
        juce::Graphics::ScopedSaveState clipGuard(g);
        g.reduceClipRegion(overlayRect.toNearestInt());

        if (cachedStartCueOn)
        {
            const float sx = timeSecondsToX(cachedStartCueSec);
            if (sx > content.getX())
            {
                g.setColour(StageColours::startGreen.withAlpha(0.13f));
                g.fillRect(juce::Rectangle<float>(content.getX(), content.getY(),
                                                  std::min(content.getWidth(), sx - content.getX()), content.getHeight()));
            }
            if (sx >= content.getX() - 2.0f && sx <= content.getRight() + 2.0f)
            {
                g.setColour(StageColours::startGreen);
                g.fillRect(juce::Rectangle<float>(sx - 1.2f, overlayRect.getY(), 2.4f, overlayRect.getHeight()));

                auto tag = juce::Rectangle<float>(sx + 2.0f, rulerRect.getY() + 1.5f, 24.0f, 15.0f);
                g.fillRoundedRectangle(tag, 3.0f);
                g.setColour(StageColours::bgMain);
                g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
                g.drawText("IN", tag, juce::Justification::centred, false);
            }
        }

        if (cachedEndCueOn && cachedEndCueSec > 0.0)
        {
            const float ex = timeSecondsToX(cachedEndCueSec);
            if (ex < content.getRight())
            {
                const float shadeStart = std::max(content.getX(), ex);
                g.setColour(StageColours::stopRed.withAlpha(0.13f));
                g.fillRect(juce::Rectangle<float>(shadeStart, content.getY(),
                                                  content.getRight() - shadeStart, content.getHeight()));
            }
            if (ex >= content.getX() - 2.0f && ex <= content.getRight() + 2.0f)
            {
                g.setColour(StageColours::stopRed);
                g.fillRect(juce::Rectangle<float>(ex - 1.2f, overlayRect.getY(), 2.4f, overlayRect.getHeight()));

                auto tag = juce::Rectangle<float>(ex - 30.0f, rulerRect.getY() + 1.5f, 28.0f, 15.0f);
                g.fillRoundedRectangle(tag, 3.0f);
                g.setColour(StageColours::textPrimary);
                g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
                g.drawText("OUT", tag, juce::Justification::centred, false);
            }
        }

        if ((currentDragMode == DragMode::DragLightCue && draggingLightCueIndex >= 0)
            || (currentDragMode == DragMode::DragWingCue && draggingWingCueIndex >= 0))
        {
            const bool isWingDrag = (currentDragMode == DragMode::DragWingCue);
            const float gx = timeSecondsToX(isWingDrag ? draggingWingCueTimeSec : draggingLightCueTimeSec);
            const bool isCopy = isWingDrag ? dragWingCueCopyMode : dragLightCueCopyMode;
            if (gx >= content.getX() - 2.0f && gx <= content.getRight() + 2.0f)
            {
                g.setColour(isCopy
                    ? StageColours::startGreen.brighter(0.2f)
                    : StageColours::accentCyan.brighter(0.25f));
                g.fillRect(juce::Rectangle<float>(gx - 1.0f, overlayRect.getY(), 2.0f, overlayRect.getHeight()));
            }
        }

        const float px = timeSecondsToX(cachedPosSec);
        if (px >= content.getX() - 2.0f && px <= content.getRight() + 2.0f)
        {
            g.setColour(StageColours::warningAmber);
            g.fillRect(juce::Rectangle<float>(px - 1.2f, overlayRect.getY(), 2.4f, overlayRect.getHeight()));

            juce::Path headTri;
            headTri.addTriangle(px - 5.0f, rulerRect.getY(), px + 5.0f, rulerRect.getY(), px, rulerRect.getY() + 7.0f);
            g.fillPath(headTri);
        }
    }

    // 5. Untere Zoom-Übersichts-Scrollbar
    drawZoomScrollbar(g, getScrollbarRect());
}

} // namespace stage
