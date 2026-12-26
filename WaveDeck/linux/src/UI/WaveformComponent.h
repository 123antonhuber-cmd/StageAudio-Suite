#pragma once

#include "Audio/WaveDeckAudioEngine.h"
#include "Core/PlaylistModel.h"
#include "Core/ThemePalette.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace wavedeck
{

class WaveformComponent : public juce::Component
{
public:
    std::function<void(double)> onSeekRequested;
    std::function<void(double)> onAddCueRequested;
    std::function<void(double)> onZoomChanged;

    WaveformComponent();

    void setTheme(const ThemeDefinition& theme);
    void setLoading(bool loading);
    void setWaveformData(const WaveformData& data);
    void clear();
    void updatePlayback(double positionSeconds, double durationSeconds, const std::vector<CuePoint>& cues);

    void setZoomLevel(double zoom);
    double getZoomLevel() const noexcept { return zoom_; }
    void zoomByFactor(double factor);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    static constexpr float kRulerHeight = 18.0f;
    static constexpr float kOverviewHeight = 18.0f;

    juce::Rectangle<float> getMainRect() const;
    juce::Rectangle<float> getOverviewRect() const;
    double visibleSpan() const noexcept { return 1.0 / zoom_; }
    double mainXToTime(float x) const;
    float timeToMainX(double secs) const;
    void clampViewStart();

    ThemeDefinition theme_ = findThemeByKey("Cyan");
    WaveformData data_;
    std::vector<CuePoint> cues_;
    bool loading_ = false;
    double durationSeconds_ = 0.0;
    double positionSeconds_ = 0.0;
    double zoom_ = 1.0;
    double viewStart_ = 0.0;
    bool draggingOverview_ = false;
    float hoverX_ = -1.0f;
};

} // namespace wavedeck
