#pragma once

#include "Engine/LightCueTrack.h"
#include "Engine/StageEngine.h"
#include "Engine/WingCueTrack.h"
#include "StageLookAndFeel.h"
#include "Web/StageLightBridgeClient.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stage
{

/**
 * Mehrspur-Wellenform- & MIDI-Timeline mit stufenlosem Sample-/Millisekunden-Zoom:
 * - Eigene Wellenform-Spur für jede aktive Audiospur (Click/Cue, Bass, Backing, Havarie + Zusatzspuren)
 * - Synchronisierte MIDI-Event-Spuren darunter
 * - Stufenloser Zoom (Mausrad, Trackpad-Pinch, Slider, +/- Buttons) bis auf Einzel-Sample-/Millisekunden-Ebene
 * - Punktgenaues Setzen & Ziehen von Start-Cue (IN) und End-Cue (OUT)
 */
class TimelineWaveformComponent : public juce::Component
{
public:
    static constexpr int kCollapsedHeightPx = 42;

    explicit TimelineWaveformComponent(StageEngine& engineRef);

    void refreshFromEngine();
    void resetZoomToFullSong();

    void setCollapsed(bool shouldCollapse, bool notify = false);
    bool isCollapsed() const noexcept { return collapsed; }
    void setLiveLockEnabled(bool locked);
    bool isLiveLockEnabled() const noexcept { return liveLockActive; }
    void setMidiLanesVisible(bool visible);
    bool isMidiLanesVisible() const noexcept { return midiLanesVisible; }
    void setDisplayLightCuesOverride(const LightCueTrack* trackOrNull);
    void setDisplayWingCuesOverride(const WingCueTrack* trackOrNull);

    std::function<void(double seconds)> onSetStartCueAt;
    std::function<void(double seconds)> onSetEndCueAt;
    std::function<void()> onClearStartCue;
    std::function<void()> onClearEndCue;
    std::function<void(bool collapsed)> onCollapseChanged;

    // Phase 7: Licht-Timeline, Live-Record & Seek-Rekonstruktion
    std::function<std::vector<StageLightSceneInfo>()> getAvailableLightScenes;
    std::function<void(const LightCue& cue)> onRecordOrAddLightCue;
    std::function<void(size_t cueIndex, double newTimeSec)> onMoveLightCue;
    std::function<void(size_t cueIndex, const juce::String& newSceneId, const juce::String& newLabel)> onChangeLightCueScene;
    std::function<void(size_t cueIndex)> onDeleteLightCue;
    std::function<void()> onImportLightMidiForCurrentSong;
    std::function<void(double seconds)> onPlayheadScrubbed;

    // Behringer WING FX Timeline (wing.json)
    std::function<void(const WingCue& cue)> onAddWingCue;
    std::function<void(size_t cueIndex, double newTimeSec)> onMoveWingCue;
    std::function<void(size_t cueIndex, const juce::String& newAction, const juce::String& newLabel)> onChangeWingCueAction;
    std::function<void(size_t cueIndex)> onDeleteWingCue;
    std::function<void(const juce::String& action)> onTestWingCueAction;
    std::function<void()> onImportWingMidiForCurrentSong;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseMagnify(const juce::MouseEvent& event, float scaleFactor) override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    static constexpr int kLabelGutterWidth = 108;
    static constexpr int kToolbarHeight    = 28;
    static constexpr int kLightBarHeight   = 30;
    static constexpr int kRulerHeight      = 18;
    static constexpr int kScrollbarHeight  = 12;

    int getTopChromeOffsetPx() const noexcept;
    juce::Rectangle<float> getLightLaneRect(const SongData* song) const noexcept;
    const std::vector<LightCue>& getActiveDisplayCues(const SongData* song) const noexcept;
    juce::Rectangle<float> getLightCuePillRect(const std::vector<LightCue>& cues,
                                               size_t index,
                                               juce::Rectangle<float> lightLaneRect) const noexcept;
    int findLightCueAtPosition(juce::Point<float> pos,
                               const SongData* song,
                               bool* outHitDeleteBtn = nullptr) const noexcept;
    void refreshLightSceneChoices();
    void showLightSceneMenu(bool isChangeExisting, size_t existingIndex, double targetSec);

    juce::Rectangle<float> getWingLaneRect(const SongData* song) const noexcept;
    const std::vector<WingCue>& getActiveDisplayWingCues(const SongData* song) const noexcept;
    juce::Rectangle<float> getWingCuePillRect(const std::vector<WingCue>& cues,
                                              size_t index,
                                              juce::Rectangle<float> wingLaneRect) const noexcept;
    int findWingCueAtPosition(juce::Point<float> pos,
                              const SongData* song,
                              bool* outHitDeleteBtn = nullptr) const noexcept;
    void showWingCueMenu(bool isChangeExisting, size_t existingIndex, double targetSec);
    static juce::Colour colourForWingAction(const juce::String& action) noexcept;

    juce::Rectangle<float> getLanesContentRect() const noexcept;
    juce::Rectangle<float> getRulerRect() const noexcept;
    juce::Rectangle<float> getScrollbarRect() const noexcept;
    juce::Rectangle<float> getCollapsedBarRect() const noexcept;
    double collapsedBarXToTimeSeconds(float x) const noexcept;

    double getVisibleSpanSeconds() const noexcept;
    double getViewEndSeconds() const noexcept;
    void clampViewWindow() noexcept;
    void applyZoomAroundTime(double newZoomFactor, double anchorTimeSec, double anchorNormX);

    double xToTimeSeconds(float x) const noexcept;
    float timeSecondsToX(double sec) const noexcept;

    void drawTimeRuler(juce::Graphics& g, juce::Rectangle<float> rulerRect) const;
    void drawSingleAudioTrackLane(juce::Graphics& g,
                                  juce::Rectangle<float> laneRect,
                                  const AudioTrackData& track,
                                  size_t trackIdx,
                                  bool isSilenced) const;
    void drawZoomScrollbar(juce::Graphics& g, juce::Rectangle<float> barRect) const;

    void updateHoverInfo(juce::Point<int> mousePos);
    static juce::String formatTimestampDynamic(double sec, bool forceMillis);
    static juce::Colour colourForAudioTrack(size_t trackIdx) noexcept;
    static juce::Colour colourForMidiTrack(size_t trackIdx) noexcept;

    StageEngine& engine;

    // Zoom- & Einklapp-Steuerelemente in der Kopfleiste
    juce::TextButton collapseToggleBtn { utf8("▾") };
    juce::TextButton zoomOutBtn        { "-" };
    juce::Slider     zoomSlider;
    juce::TextButton zoomInBtn         { "+" };
    juce::TextButton zoomResetBtn      { "Alles" };
    juce::TextButton centerPlayBtn     { "Zentrieren" };
    juce::TextButton autoFollowBtn     { "Folgen" };
    juce::TextButton lightRecBtn       { utf8("● Licht-Rec") };
    juce::TextButton lightSnapBtn      { "Snap" };
    juce::TextButton lightBarBtn       { "Licht-Bar" };

    juce::ComboBox   lightSceneBox;
    juce::TextButton lightInsertCueBtn { "Cue setzen" };
    juce::TextButton lightDeleteCueBtn { utf8("Löschen") };
    juce::TextButton lightImportMidiBtn { utf8("MIDI→Licht") };
    std::vector<StageLightSceneInfo> cachedLightScenes;

    bool collapsed { false };
    bool lightBarVisible { false };

    const SongData* lastSeenSongPtr { nullptr };
    juce::File lastSeenSongFolder;
    double zoomFactor { 1.0 };     // 1.0 = ganzer Song, bis zu 1500x für Millisekunden-/Sample-Präzision
    double viewStartSec { 0.0 };

    double cachedPosSec { 0.0 };
    double cachedDurSec { 0.0 };
    bool cachedStartCueOn { false };
    double cachedStartCueSec { 0.0 };
    bool cachedEndCueOn { false };
    double cachedEndCueSec { 0.0 };

    enum class DragMode { None, SeekPlayhead, DragStartCue, DragEndCue, PanTimeline, DragScrollbar, DragLightCue, DragWingCue };
    DragMode currentDragMode { DragMode::None };
    float dragStartMouseX { 0.0f };
    double dragStartViewSec { 0.0 };
    int draggingLightCueIndex { -1 };
    double draggingLightCueTimeSec { 0.0 };
    float dragLightCueGrabOffsetPx { 0.0f };
    bool dragLightCueMoved { false };
    bool dragLightCueCopyMode { false };
    int selectedLightCueIndex { -1 };
    int hoveredLightCueIndex { -1 };

    bool hasLightOverride { false };
    LightCueTrack lightCuesOverride;

    int draggingWingCueIndex { -1 };
    double draggingWingCueTimeSec { 0.0 };
    float dragWingCueGrabOffsetPx { 0.0f };
    bool dragWingCueMoved { false };
    bool dragWingCueCopyMode { false };
    int selectedWingCueIndex { -1 };
    int hoveredWingCueIndex { -1 };

    bool hasWingOverride { false };
    WingCueTrack wingCuesOverride;
    bool midiLanesVisible { true };

    juce::String hoverEventSummary;
    double hoverEventTimeSec { -1.0 };
    int hoverMidiTrack { -1 };
    bool suppressSliderCallback { false };
    bool liveLockActive { false };
};

} // namespace stage
