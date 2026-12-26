#include "UI/WaveformComponent.h"

#include <cmath>

namespace wavedeck
{

WaveformComponent::WaveformComponent()
{
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
}

void WaveformComponent::setTheme(const ThemeDefinition& theme)
{
    theme_ = theme;
    repaint();
}

void WaveformComponent::setLoading(bool loading)
{
    loading_ = loading;
    repaint();
}

void WaveformComponent::setWaveformData(const WaveformData& data)
{
    data_ = data;
    durationSeconds_ = data.durationSeconds;
    loading_ = false;
    repaint();
}

void WaveformComponent::clear()
{
    data_ = {};
    cues_.clear();
    durationSeconds_ = 0.0;
    positionSeconds_ = 0.0;
    loading_ = false;
    zoom_ = 1.0;
    viewStart_ = 0.0;
    repaint();
}

void WaveformComponent::updatePlayback(double positionSeconds, double durationSeconds, const std::vector<CuePoint>& cues)
{
    positionSeconds_ = positionSeconds;
    if (durationSeconds > 0.0)
        durationSeconds_ = durationSeconds;
    cues_ = cues;

    if (zoom_ > 1.01 && durationSeconds_ > 0.1)
    {
        const double frac = positionSeconds_ / durationSeconds_;
        const double span = visibleSpan();
        if (frac < viewStart_ || frac > viewStart_ + span * 0.96)
        {
            viewStart_ = frac - span * 0.15;
            clampViewStart();
        }
    }
    repaint();
}

void WaveformComponent::setZoomLevel(double zoom)
{
    const double next = juce::jlimit(1.0, 32.0, zoom);
    if (std::abs(next - zoom_) < 0.01)
        return;

    const double centerFrac = durationSeconds_ > 0.1
        ? juce::jlimit(0.0, 1.0, positionSeconds_ / durationSeconds_)
        : (viewStart_ + visibleSpan() * 0.5);

    zoom_ = next;
    viewStart_ = centerFrac - visibleSpan() * 0.5;
    clampViewStart();
    if (onZoomChanged) onZoomChanged(zoom_);
    repaint();
}

void WaveformComponent::zoomByFactor(double factor)
{
    setZoomLevel(zoom_ * factor);
}

void WaveformComponent::clampViewStart()
{
    const double maxStart = juce::jmax(0.0, 1.0 - visibleSpan());
    viewStart_ = juce::jlimit(0.0, maxStart, viewStart_);
}

juce::Rectangle<float> WaveformComponent::getMainRect() const
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    return { 0.0f, kRulerHeight, w, juce::jmax(10.0f, h - kRulerHeight - kOverviewHeight) };
}

juce::Rectangle<float> WaveformComponent::getOverviewRect() const
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    return { 0.0f, juce::jmax(kRulerHeight, h - kOverviewHeight), w, kOverviewHeight };
}

double WaveformComponent::mainXToTime(float x) const
{
    const float w = juce::jmax(1.0f, static_cast<float>(getWidth()));
    const double frac = viewStart_ + (static_cast<double>(x) / static_cast<double>(w)) * visibleSpan();
    return juce::jlimit(0.0, durationSeconds_, frac * durationSeconds_);
}

float WaveformComponent::timeToMainX(double secs) const
{
    if (durationSeconds_ <= 0.001) return 0.0f;
    const double frac = secs / durationSeconds_;
    const double local = (frac - viewStart_) / visibleSpan();
    return static_cast<float>(local * static_cast<double>(getWidth()));
}

void WaveformComponent::paint(juce::Graphics& g)
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const auto mainRect = getMainRect();
    const auto ovRect = getOverviewRect();

    g.fillAll(theme_.getBgInset());
    g.setColour(theme_.getBgHeader().darker(0.25f));
    g.fillRect(0.0f, 0.0f, w, kRulerHeight);
    g.setColour(theme_.getBorder());
    g.drawLine(0.0f, kRulerHeight, w, kRulerHeight, 1.0f);
    g.drawLine(0.0f, ovRect.getY(), w, ovRect.getY(), 1.0f);

    if (loading_)
    {
        g.setColour(juce::Colour(0xff94a3b8));
        g.setFont(juce::FontOptions(13.0f));
        g.drawText(u8("Wellenform wird analysiert \xe2\x80\xa6"), mainRect, juce::Justification::centred);
        return;
    }

    if (!data_.valid())
    {
        g.setColour(juce::Colour(0xff64748b));
        g.setFont(juce::FontOptions(12.5f));
        g.drawText(u8("Track aus Playlist oder Dateifenstern laden  \xc2\xb7  Linksklick: Springen  \xc2\xb7  Rechtsklick: Cue setzen  \xc2\xb7  Mausrad: Zoom"),
                   mainRect, juce::Justification::centred);
        return;
    }

    // Time ruler ticks
    const double visibleSecs = durationSeconds_ * visibleSpan();
    double stepSecs = 15.0;
    if (visibleSecs <= 10.0) stepSecs = 1.0;
    else if (visibleSecs <= 30.0) stepSecs = 5.0;
    else if (visibleSecs <= 120.0) stepSecs = 10.0;
    else if (visibleSecs > 360.0) stepSecs = 30.0;

    const double startSec = viewStart_ * durationSeconds_;
    const double firstTick = std::floor(startSec / stepSecs) * stepSecs;
    g.setFont(juce::FontOptions(10.0f));
    for (double t = firstTick; t <= startSec + visibleSecs + stepSecs; t += stepSecs)
    {
        if (t < 0.0) continue;
        const float tx = timeToMainX(t);
        if (tx < -20.0f || tx > w + 20.0f) continue;
        g.setColour(theme_.getBorder().withAlpha(0.45f));
        g.drawVerticalLine(static_cast<int>(tx), kRulerHeight, ovRect.getY());
        g.setColour(juce::Colour(0xff94a3b8));
        g.drawText(TrackItem::formatTime(t), static_cast<int>(tx + 3.0f), 1, 56, static_cast<int>(kRulerHeight - 2.0f),
                   juce::Justification::centredLeft);
    }

    // Center zero line
    const float midY = mainRect.getCentreY();
    const float halfH = mainRect.getHeight() * 0.45f;
    g.setColour(theme_.getBorder().withAlpha(0.55f));
    g.drawLine(0.0f, midY, w, midY, 1.0f);

    // Main waveform bars
    const int nBuckets = static_cast<int>(data_.maxPeaks.size());
    const float playX = timeToMainX(positionSeconds_);
    const int pixelCols = juce::jmax(1, static_cast<int>(w));
    const float barStep = 2.0f;

    for (float px = 0.0f; px < static_cast<float>(pixelCols); px += barStep)
    {
        const double f0 = viewStart_ + (static_cast<double>(px) / static_cast<double>(w)) * visibleSpan();
        const double f1 = viewStart_ + (static_cast<double>(px + barStep) / static_cast<double>(w)) * visibleSpan();
        const int i0 = juce::jlimit(0, nBuckets - 1, static_cast<int>(f0 * nBuckets));
        const int i1 = juce::jlimit(i0, nBuckets - 1, static_cast<int>(f1 * nBuckets));

        float mn = 0.0f;
        float mx = 0.0f;
        for (int i = i0; i <= i1; ++i)
        {
            if (data_.minPeaks[static_cast<size_t>(i)] < mn) mn = data_.minPeaks[static_cast<size_t>(i)];
            if (data_.maxPeaks[static_cast<size_t>(i)] > mx) mx = data_.maxPeaks[static_cast<size_t>(i)];
        }

        const float yTop = midY - mx * halfH;
        const float yBot = midY - mn * halfH;
        const bool played = px <= playX;
        g.setColour(played ? theme_.getWavePlayed() : juce::Colour(0xff4c5e78));
        g.drawVerticalLine(static_cast<int>(px), yTop, juce::jmax(yTop + 1.0f, yBot));
        if (played)
        {
            g.setColour(theme_.getWaveCore().withAlpha(0.75f));
            const float cTop = midY - mx * halfH * 0.45f;
            const float cBot = midY - mn * halfH * 0.45f;
            g.drawVerticalLine(static_cast<int>(px), cTop, juce::jmax(cTop + 1.0f, cBot));
        }
    }

    // Overview minimap
    const float ovMidY = ovRect.getCentreY();
    const float ovHalf = ovRect.getHeight() * 0.4f;
    for (float px = 0.0f; px < w; px += 2.0f)
    {
        const int idx = juce::jlimit(0, nBuckets - 1, static_cast<int>((px / w) * nBuckets));
        const float mag = juce::jmax(std::abs(data_.minPeaks[static_cast<size_t>(idx)]),
                                     std::abs(data_.maxPeaks[static_cast<size_t>(idx)]));
        const bool played = (static_cast<double>(px) / w) <= (durationSeconds_ > 0.0 ? positionSeconds_ / durationSeconds_ : 0.0);
        g.setColour(played ? theme_.getWavePlayed().withAlpha(0.75f) : juce::Colour(0xff334155));
        g.drawVerticalLine(static_cast<int>(px), ovMidY - mag * ovHalf, ovMidY + mag * ovHalf + 0.5f);
    }

    // Overview visible viewport box when zoomed
    if (zoom_ > 1.01)
    {
        const float vx = static_cast<float>(viewStart_ * w);
        const float vw = juce::jmax(8.0f, static_cast<float>(visibleSpan() * w));
        g.setColour(theme_.getAccent().withAlpha(0.18f));
        g.fillRect(vx, ovRect.getY(), vw, ovRect.getHeight());
        g.setColour(theme_.getAccent());
        g.drawRect(vx, ovRect.getY() + 0.5f, vw, ovRect.getHeight() - 1.0f, 1.2f);
    }

    // Cue markers
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    for (size_t i = 0; i < cues_.size(); ++i)
    {
        const auto& c = cues_[i];
        const float cx = timeToMainX(c.positionSeconds);
        if (cx < -10.0f || cx > w + 10.0f) continue;

        const juce::Colour cueCol = (i == 0) ? juce::Colour(0xfff59e0b) : theme_.getAccent2();
        g.setColour(cueCol);
        g.drawVerticalLine(static_cast<int>(cx), kRulerHeight, ovRect.getY());

        const juce::String lbl = c.name + " " + TrackItem::formatTimePrecise(c.positionSeconds);
        const float pillW = juce::jmax(34.0f, juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), lbl) + 8.0f);
        const float pillY = kRulerHeight + 2.0f + static_cast<float>(i % 2) * 16.0f;
        const juce::Rectangle<float> pill(juce::jlimit(2.0f, w - pillW - 2.0f, cx + 1.0f), pillY, pillW, 14.0f);
        g.setColour(cueCol);
        g.fillRoundedRectangle(pill, 3.0f);
        g.setColour(juce::Colours::black);
        g.drawText(lbl, pill, juce::Justification::centred, true);
    }

    // Playhead
    if (playX >= 0.0f && playX <= w)
    {
        g.setColour(juce::Colours::white);
        g.fillRect(playX - 1.0f, 0.0f, 2.0f, h - kOverviewHeight);
        juce::Path tri;
        tri.addTriangle(playX - 5.0f, 0.0f, playX + 5.0f, 0.0f, playX, 7.0f);
        g.setColour(theme_.getAccent());
        g.fillPath(tri);
    }

    // Hover timestamp pill
    if (hoverX_ >= 0.0f && hoverX_ <= w)
    {
        const double ht = mainXToTime(hoverX_);
        const juce::String tip = TrackItem::formatTimePrecise(ht);
        g.setColour(theme_.getBgPanel().withAlpha(0.92f));
        const float tw = 52.0f;
        const float tx = (hoverX_ + 8.0f + tw > w) ? (hoverX_ - tw - 8.0f) : (hoverX_ + 8.0f);
        const juce::Rectangle<float> tr(tx, kRulerHeight + 3.0f, tw, 17.0f);
        g.fillRoundedRectangle(tr, 3.0f);
        g.setColour(theme_.getAccent());
        g.drawRoundedRectangle(tr, 3.0f, 1.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.drawText(tip, tr, juce::Justification::centred);
    }
}

void WaveformComponent::mouseDown(const juce::MouseEvent& e)
{
    if (!data_.valid()) return;
    if (e.mods.isRightButtonDown() || e.mods.isShiftDown())
    {
        if (onAddCueRequested)
            onAddCueRequested(mainXToTime(static_cast<float>(e.x)));
        return;
    }

    draggingOverview_ = getOverviewRect().contains(e.position);
    if (draggingOverview_)
    {
        const double frac = static_cast<double>(e.x) / juce::jmax(1, getWidth());
        viewStart_ = frac - visibleSpan() * 0.5;
        clampViewStart();
        repaint();
    }
    else if (onSeekRequested)
    {
        onSeekRequested(mainXToTime(static_cast<float>(e.x)));
    }
}

void WaveformComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (!data_.valid()) return;
    if (draggingOverview_)
    {
        const double frac = static_cast<double>(e.x) / juce::jmax(1, getWidth());
        viewStart_ = frac - visibleSpan() * 0.5;
        clampViewStart();
        repaint();
    }
    else if (onSeekRequested)
    {
        onSeekRequested(mainXToTime(static_cast<float>(e.x)));
    }
}

void WaveformComponent::mouseMove(const juce::MouseEvent& e)
{
    hoverX_ = static_cast<float>(e.x);
    if (data_.valid()) repaint();
}

void WaveformComponent::mouseExit(const juce::MouseEvent&)
{
    hoverX_ = -1.0f;
    if (data_.valid()) repaint();
}

void WaveformComponent::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (!data_.valid()) return;
    if (std::abs(wheel.deltaY) > 0.001f)
        zoomByFactor(wheel.deltaY > 0.0f ? 1.35 : (1.0 / 1.35));
}

} // namespace wavedeck
