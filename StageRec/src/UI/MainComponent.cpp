#include "MainComponent.h"
#include <algorithm>
#include <cmath>

namespace stagerec
{

namespace
{

float linearToMeterNorm(float linearPeak) noexcept
{
    if (linearPeak <= 0.0001f)
        return 0.0f;
    const float db = juce::Decibels::gainToDecibels(linearPeak, -60.0f);
    return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

void drawLevelBarWithGrid(juce::Graphics& g, juce::Rectangle<int> bounds, float normLevel, bool clipped)
{
    auto r = bounds.toFloat();
    g.setColour(StageRecColours::bgLcd);
    g.fillRoundedRectangle(r, 3.0f);

    if (normLevel > 0.001f)
    {
        auto fill = r.withWidth(r.getWidth() * juce::jlimit(0.0f, 1.0f, normLevel));
        juce::ColourGradient grad(StageRecColours::meterGreen, r.getX(), r.getY(),
                                  clipped || normLevel > 0.90f ? StageRecColours::meterRed : StageRecColours::meterYellow,
                                  r.getRight(), r.getY(), false);
        grad.addColour(0.72, StageRecColours::meterGreen);
        grad.addColour(0.88, StageRecColours::meterYellow);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(fill, 3.0f);
    }

    // Dezente dB-Hilfslinien bei -36, -18, -12, -6 dB
    g.setColour(StageRecColours::border.withAlpha(0.45f));
    for (const float db : { -36.0f, -18.0f, -12.0f, -6.0f })
    {
        const float norm = (db + 60.0f) / 60.0f;
        const float gx = r.getX() + norm * r.getWidth();
        g.drawVerticalLine(static_cast<int>(gx), r.getY() + 1.0f, r.getBottom() - 1.0f);
    }

    g.setColour(StageRecColours::border);
    g.drawRoundedRectangle(r, 3.0f, 1.0f);
}

juce::String formatClockDuration(double sec)
{
    const int total = std::max(0, static_cast<int>(std::floor(sec)));
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    return juce::String(h).paddedLeft('0', 2) + ":" + juce::String(m).paddedLeft('0', 2) + ":" + juce::String(s).paddedLeft('0', 2);
}

juce::String formatShortDuration(double sec)
{
    const int total = std::max(0, static_cast<int>(std::floor(sec)));
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0)
        return juce::String(h).paddedLeft('0', 2) + ":" + juce::String(m).paddedLeft('0', 2) + ":" + juce::String(s).paddedLeft('0', 2);
    return juce::String(m).paddedLeft('0', 2) + ":" + juce::String(s).paddedLeft('0', 2);
}

class AudioSetupDialogContent : public juce::Component
{
public:
    AudioSetupDialogContent(juce::AudioDeviceManager& dm,
                            const RecProfile& profile,
                            std::function<void()> onApplySavedVsc)
        : infoBanner(buildBannerText(profile)),
          loadSavedBtn(utf8("Gespeichertes VSC-Interface laden"))
    {
        selector = std::make_unique<juce::AudioDeviceSelectorComponent>(
            dm, 0, 48, 0, 48, false, false, false, false);
        addAndMakeVisible(*selector);

        hasSavedXml = profile.directAudioDeviceStateXml.isNotEmpty();
        loadSavedBtn.setVisible(hasSavedXml);
        loadSavedBtn.onClick = [cb = std::move(onApplySavedVsc)]()
        {
            if (cb)
                cb();
        };
        addChildComponent(loadSavedBtn);

        setSize(680, 520);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(StageRecColours::bgPanel);
        auto top = getLocalBounds().reduced(12, 10).removeFromTop(42);
        g.setColour(StageRecColours::bgCard);
        g.fillRoundedRectangle(top.toFloat(), 6.0f);
        g.setColour(StageRecColours::border);
        g.drawRoundedRectangle(top.toFloat(), 6.0f, 1.0f);

        auto txtArea = hasSavedXml ? top.reduced(10, 4).withTrimmedRight(220) : top.reduced(10, 4);
        g.setColour(StageRecColours::accentCyan);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawFittedText(infoBanner, txtArea, juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(10, 10);
        auto top = area.removeFromTop(42);
        if (hasSavedXml)
            loadSavedBtn.setBounds(top.reduced(8, 6).removeFromRight(210));
        area.removeFromTop(8);
        selector->setBounds(area);
    }

private:
    static juce::String buildBannerText(const RecProfile& p)
    {
        if (p.audioSourceMode == AudioSourceMode::StagePlayerBridge)
            return utf8("Bridge-Modus aktiv: Aufnahmen laufen konfliktfrei über StagePlayer Pro. Wähle hier das Direct-ASIO-Interface nur für Virtual Soundcheck (VSC).");
        return utf8("Direct-ASIO-Modus aktiv: StageRec greift hier direkt auf das gewählte Audio-Interface zu.");
    }

    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::String infoBanner;
    juce::TextButton loadSavedBtn;
    bool hasSavedXml { false };
};

} // namespace

// ============================================================================
// Custom Vektor REC / STOPP Transport-Button
// ============================================================================
class MainComponent::RecTransportButton : public juce::Button
{
public:
    RecTransportButton() : juce::Button("RecTransport") {}

    void setRecording(bool active)
    {
        if (recording == active)
            return;
        recording = active;
        repaint();
    }

    void paintButton(juce::Graphics& g, bool isMouseOverButton, bool isButtonDown) override
    {
        auto r = getLocalBounds().toFloat().reduced(1.0f);

        juce::Colour topCol = recording ? StageRecColours::recRed : juce::Colour(0xffb91c1c);
        juce::Colour botCol = recording ? StageRecColours::recRed.darker(0.28f) : juce::Colour(0xff7f1d1d);
        if (isButtonDown)
        {
            topCol = topCol.darker(0.2f);
            botCol = botCol.darker(0.2f);
        }
        else if (isMouseOverButton)
        {
            topCol = topCol.brighter(0.14f);
            botCol = botCol.brighter(0.14f);
        }

        if (recording)
        {
            g.setColour(StageRecColours::recRed.withAlpha(0.28f));
            g.fillRoundedRectangle(r.expanded(2.0f), 9.0f);
        }

        juce::ColourGradient bg(topCol, r.getX(), r.getY(), botCol, r.getX(), r.getBottom(), false);
        g.setGradientFill(bg);
        g.fillRoundedRectangle(r, 7.0f);

        g.setColour(recording ? StageRecColours::recCoral : StageRecColours::recRed.darker(0.45f));
        g.drawRoundedRectangle(r, 7.0f, 1.4f);

        auto inner = r.reduced(14.0f, 8.0f);
        auto iconArea = inner.removeFromLeft(22.0f);
        const float cy = iconArea.getCentreY();
        const float cx = iconArea.getCentreX();

        if (recording)
        {
            g.setColour(juce::Colours::white);
            g.fillRoundedRectangle(cx - 7.5f, cy - 7.5f, 15.0f, 15.0f, 2.5f);
        }
        else
        {
            g.setColour(juce::Colours::white.withAlpha(0.95f));
            g.drawEllipse(cx - 9.0f, cy - 9.0f, 18.0f, 18.0f, 2.0f);
            g.setColour(StageRecColours::recCoral);
            g.fillEllipse(cx - 5.5f, cy - 5.5f, 11.0f, 11.0f);
        }

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(17.0f).withStyle("Bold")));
        g.drawText(recording ? "STOPP" : "REC", inner.withTrimmedLeft(6.0f), juce::Justification::centred, false);
    }

private:
    bool recording { false };
};

// ============================================================================
// Recorder Kanal- & Meter-Matrix
// ============================================================================
class MainComponent::RecMatrixContent : public juce::Component
{
public:
    explicit RecMatrixContent(std::function<void(size_t, bool)> onArmToggledCb)
        : onArmToggled(std::move(onArmToggledCb))
    {
    }

    void setTracksAndTelemetry(const std::vector<RecTrackDef>& newTracks,
                               const std::array<float, kMaxUsbChannels>& peaks,
                               const std::array<bool, kMaxUsbChannels>& clips)
    {
        const bool countChanged = (newTracks.size() != tracks.size());
        tracks = newTracks;
        peakLevels = peaks;
        clipFlags = clips;
        if (countChanged)
            rebuildArmButtons();
        else
            syncArmButtonStates();
        repaint();
    }

    void updateTelemetryOnly(const std::array<float, kMaxUsbChannels>& peaks,
                             const std::array<bool, kMaxUsbChannels>& clips)
    {
        bool changed = false;
        for (size_t i = 0; i < kMaxUsbChannels; ++i)
        {
            if (std::abs(peaks[i] - peakLevels[i]) > 0.002f || clips[i] != clipFlags[i])
            {
                changed = true;
                break;
            }
        }
        if (!changed)
            return;

        peakLevels = peaks;
        clipFlags = clips;
        repaint();
    }

    void resized() override
    {
        const int w = std::max(700, getWidth());
        for (size_t i = 0; i < armButtons.size(); ++i)
        {
            const int y = static_cast<int>(i) * kRowHeight;
            armButtons[i]->setBounds(w - 72, y + 4, 62, kRowHeight - 8);
        }
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(StageRecColours::bgPanel);

        const int w = getWidth();
        for (size_t i = 0; i < tracks.size(); ++i)
        {
            const auto& t = tracks[i];
            const int y = static_cast<int>(i) * kRowHeight;
            auto row = juce::Rectangle<int>(0, y, w, kRowHeight - 2);

            g.setColour((i % 2 == 0) ? StageRecColours::bgCard : StageRecColours::bgRowAlt);
            g.fillRoundedRectangle(row.toFloat(), 4.0f);

            // Linker 3-px ARM-Statusstreifen
            g.setColour(t.armed ? StageRecColours::recRed : StageRecColours::border);
            g.fillRoundedRectangle(static_cast<float>(row.getX()), static_cast<float>(row.getY() + 2),
                                   3.0f, static_cast<float>(row.getHeight() - 4), 1.5f);

            auto inner = row.reduced(8, 3);
            inner.removeFromLeft(3);
            g.setColour(StageRecColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(11.5f)));
            g.drawText(juce::String(i + 1).paddedLeft('0', 2), inner.removeFromLeft(26), juce::Justification::centred, false);

            auto badge = inner.removeFromLeft(32).reduced(2, 3);
            g.setColour(t.isStereo ? StageRecColours::accentCyan.withAlpha(0.20f) : StageRecColours::liveGreen.withAlpha(0.18f));
            g.fillRoundedRectangle(badge.toFloat(), 3.0f);
            g.setColour(t.isStereo ? StageRecColours::accentCyan : StageRecColours::liveGreen);
            g.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
            g.drawText(t.isStereo ? "ST" : "M", badge, juce::Justification::centred, false);

            inner.removeFromLeft(6);
            g.setColour(t.armed ? StageRecColours::textPrimary : StageRecColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle(t.armed ? "Bold" : "Plain")));
            g.drawText(t.name, inner.removeFromLeft(175), juce::Justification::centredLeft, true);

            g.setColour(StageRecColours::accentCyan);
            g.setFont(juce::Font(juce::FontOptions(11.5f)));
            g.drawText(formatUsbChannelLabel(t.recInputChannel, t.isStereo),
                       inner.removeFromLeft(88), juce::Justification::centredLeft, false);

            g.setColour(t.vscOutputChannel >= 0 ? StageRecColours::vscAmber : StageRecColours::textMuted);
            g.drawText(formatUsbChannelLabel(t.vscOutputChannel, t.isStereo),
                       inner.removeFromLeft(88), juce::Justification::centredLeft, false);

            g.setColour(t.wingChannelNumber > 0 ? StageRecColours::textPrimary : StageRecColours::textMuted);
            g.drawText(t.wingChannelNumber > 0 ? ("CH " + juce::String(t.wingChannelNumber)) : "-",
                       inner.removeFromLeft(62), juce::Justification::centredLeft, false);

            inner.removeFromRight(76); // Platz für ARM Button

            const int chL = juce::jlimit(0, kMaxUsbChannels - 1, t.recInputChannel);
            const int chR = juce::jlimit(0, kMaxUsbChannels - 1, t.isStereo ? t.recInputChannel + 1 : chL);
            const float pL = linearToMeterNorm(peakLevels[static_cast<size_t>(chL)]);
            const float pR = linearToMeterNorm(peakLevels[static_cast<size_t>(chR)]);
            const bool cL = clipFlags[static_cast<size_t>(chL)];
            const bool cR = clipFlags[static_cast<size_t>(chR)];
            const bool anyClip = cL || (t.isStereo && cR);

            auto clipArea = inner.removeFromRight(36).reduced(2, 4);
            inner.removeFromRight(6);

            if (t.isStereo)
            {
                auto topHalf = inner.removeFromTop(inner.getHeight() / 2).reduced(0, 1);
                auto botHalf = inner.reduced(0, 1);
                drawLevelBarWithGrid(g, topHalf, pL, cL);
                drawLevelBarWithGrid(g, botHalf, pR, cR);
            }
            else
            {
                drawLevelBarWithGrid(g, inner.reduced(0, 4), pL, cL);
            }

            g.setColour(anyClip ? StageRecColours::recRed : StageRecColours::bgLcd);
            g.fillRoundedRectangle(clipArea.toFloat(), 3.0f);
            g.setColour(anyClip ? StageRecColours::recCoral : StageRecColours::border);
            g.drawRoundedRectangle(clipArea.toFloat(), 3.0f, 1.0f);
            g.setColour(anyClip ? juce::Colours::white : StageRecColours::textMuted.withAlpha(0.45f));
            g.setFont(juce::Font(juce::FontOptions(9.5f).withStyle("Bold")));
            g.drawText("CLIP", clipArea, juce::Justification::centred, false);
        }
    }

    static constexpr int kRowHeight = 32;

private:
    void rebuildArmButtons()
    {
        removeAllChildren();
        armButtons.clear();
        for (size_t i = 0; i < tracks.size(); ++i)
        {
            auto btn = std::make_unique<juce::ToggleButton>("ARM");
            btn->setToggleState(tracks[i].armed, juce::dontSendNotification);
            btn->setColour(juce::ToggleButton::tickColourId, StageRecColours::recRed);
            btn->onClick = [this, i]()
            {
                if (onArmToggled && i < armButtons.size())
                    onArmToggled(i, armButtons[i]->getToggleState());
            };
            addAndMakeVisible(*btn);
            armButtons.push_back(std::move(btn));
        }
        setSize(std::max(720, getWidth()), std::max(100, static_cast<int>(tracks.size()) * kRowHeight + 6));
        resized();
    }

    void syncArmButtonStates()
    {
        for (size_t i = 0; i < tracks.size() && i < armButtons.size(); ++i)
            armButtons[i]->setToggleState(tracks[i].armed, juce::dontSendNotification);
    }

    std::function<void(size_t, bool)> onArmToggled;
    std::vector<RecTrackDef> tracks;
    std::array<float, kMaxUsbChannels> peakLevels {};
    std::array<bool, kMaxUsbChannels> clipFlags {};
    std::vector<std::unique_ptr<juce::ToggleButton>> armButtons;
};

// ============================================================================
// Virtual Soundcheck Timeline (Playhead, Marker, A-B Loop)
// ============================================================================
class MainComponent::VscTimelineComponent : public juce::Component
{
public:
    explicit VscTimelineComponent(std::function<void(double)> onSeekCb)
        : onSeek(std::move(onSeekCb))
    {
    }

    void setState(double posSec,
                  double durSec,
                  bool loopOn,
                  double loopASec,
                  double loopBSec,
                  const std::vector<SessionMarker>& mks)
    {
        if (std::abs(posSec - position) < 0.01 && std::abs(durSec - duration) < 0.01
            && loopOn == loopEnabled && std::abs(loopASec - loopA) < 0.01
            && std::abs(loopBSec - loopB) < 0.01 && mks.size() == markers.size())
        {
            return;
        }
        position = posSec;
        duration = durSec;
        loopEnabled = loopOn;
        loopA = loopASec;
        loopB = loopBSec;
        markers = mks;
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override { seekFromX(e.x); }
    void mouseDrag(const juce::MouseEvent& e) override { seekFromX(e.x); }

    void paint(juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour(StageRecColours::bgLcd);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(StageRecColours::border);
        g.drawRoundedRectangle(r, 6.0f, 1.0f);

        auto bar = getLocalBounds().reduced(10, 6);
        if (duration <= 0.01)
        {
            g.setColour(StageRecColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(12.5f)));
            g.drawText(utf8("Keine VSC-Session geladen — oben eine Aufnahme auswählen."),
                       bar, juce::Justification::centred, false);
            return;
        }

        if (loopEnabled && loopB > loopA)
        {
            const float xA = bar.getX() + static_cast<float>((loopA / duration) * bar.getWidth());
            const float xB = bar.getX() + static_cast<float>((loopB / duration) * bar.getWidth());
            g.setColour(StageRecColours::vscAmber.withAlpha(0.22f));
            g.fillRect(xA, static_cast<float>(bar.getY()), std::max(2.0f, xB - xA), static_cast<float>(bar.getHeight()));
            g.setColour(StageRecColours::vscAmber);
            g.drawVerticalLine(static_cast<int>(xA), static_cast<float>(bar.getY()), static_cast<float>(bar.getBottom()));
            g.drawVerticalLine(static_cast<int>(xB), static_cast<float>(bar.getY()), static_cast<float>(bar.getBottom()));
        }

        for (const auto& m : markers)
        {
            const float mx = bar.getX() + static_cast<float>(juce::jlimit(0.0, 1.0, m.timeSeconds / duration) * bar.getWidth());
            g.setColour(StageRecColours::accentCyan.withAlpha(0.8f));
            g.drawVerticalLine(static_cast<int>(mx), static_cast<float>(bar.getY()), static_cast<float>(bar.getBottom()));
            g.setFont(juce::Font(juce::FontOptions(10.5f)));
            g.drawText(m.label, static_cast<int>(mx) + 3, bar.getY(), 110, 14, juce::Justification::centredLeft, true);
        }

        const float px = bar.getX() + static_cast<float>(juce::jlimit(0.0, 1.0, position / duration) * bar.getWidth());
        g.setColour(StageRecColours::vscAmber);
        g.fillRect(px - 1.5f, static_cast<float>(bar.getY()), 3.0f, static_cast<float>(bar.getHeight()));

        g.setColour(StageRecColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(12.5f).withStyle("Bold")));
        g.drawText(formatShortDuration(position) + " / " + formatShortDuration(duration),
                   bar, juce::Justification::bottomRight, false);
    }

private:
    void seekFromX(int x)
    {
        if (duration <= 0.01 || !onSeek)
            return;
        auto bar = getLocalBounds().reduced(10, 6);
        const double ratio = juce::jlimit(0.0, 1.0, static_cast<double>(x - bar.getX()) / std::max(1, bar.getWidth()));
        onSeek(ratio * duration);
    }

    std::function<void(double)> onSeek;
    double position { 0.0 };
    double duration { 0.0 };
    bool loopEnabled { false };
    double loopA { 0.0 };
    double loopB { 0.0 };
    std::vector<SessionMarker> markers;
};

// ============================================================================
// Virtual Soundcheck Mixer-Streifen
// ============================================================================
class MainComponent::VscMixerContent : public juce::Component
{
public:
    explicit VscMixerContent(VirtualSoundcheckPlayer& playerRef)
        : player(playerRef)
    {
    }

    void rebuildFromSession()
    {
        removeAllChildren();
        rows.clear();
        cachedTracks = player.getTracksSnapshot();
        rows.resize(cachedTracks.size());

        for (size_t i = 0; i < cachedTracks.size(); ++i)
        {
            const auto& t = cachedTracks[i];
            auto& rw = rows[i];

            rw.muteBtn = std::make_unique<juce::TextButton>("M");
            rw.muteBtn->setClickingTogglesState(true);
            rw.muteBtn->setToggleState(t.muted, juce::dontSendNotification);
            rw.muteBtn->onClick = [this, i]()
            {
                player.setTrackMuted(i, rows[i].muteBtn->getToggleState());
                updateButtonColours(i);
            };
            addAndMakeVisible(*rw.muteBtn);

            rw.soloBtn = std::make_unique<juce::TextButton>("S");
            rw.soloBtn->setClickingTogglesState(true);
            rw.soloBtn->setToggleState(t.soloed, juce::dontSendNotification);
            rw.soloBtn->onClick = [this, i]()
            {
                player.setTrackSoloed(i, rows[i].soloBtn->getToggleState());
                updateButtonColours(i);
            };
            addAndMakeVisible(*rw.soloBtn);

            rw.gainSlider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
            rw.gainSlider->setRange(-60.0, 12.0, 0.5);
            rw.gainSlider->setDoubleClickReturnValue(true, 0.0);
            rw.gainSlider->setValue(t.gainDb, juce::dontSendNotification);
            rw.gainSlider->onValueChange = [this, i]()
            {
                const float g = static_cast<float>(rows[i].gainSlider->getValue());
                player.setTrackGainDb(i, g);
                if (i < cachedTracks.size())
                    cachedTracks[i].gainDb = g;
                repaint();
            };
            addAndMakeVisible(*rw.gainSlider);

            rw.outBox = std::make_unique<juce::ComboBox>();
            rw.outBox->addItem("Aus", 1);
            const int maxOut = t.isStereo ? (kMaxUsbChannels - 1) : kMaxUsbChannels;
            for (int ch = 0; ch < maxOut; ++ch)
            {
                rw.outBox->addItem(t.isStereo
                                       ? ("USB " + juce::String(ch + 1) + "-" + juce::String(ch + 2))
                                       : ("USB " + juce::String(ch + 1)),
                                   100 + ch);
            }
            rw.outBox->setSelectedId(t.vscOutputChannel < 0 ? 1 : (100 + juce::jlimit(0, maxOut - 1, t.vscOutputChannel)),
                                     juce::dontSendNotification);
            rw.outBox->onChange = [this, i]()
            {
                const int sel = rows[i].outBox->getSelectedId();
                const int ch = (sel == 1) ? -1 : (sel - 100);
                player.setTrackOutputChannel(i, ch);
                if (i < cachedTracks.size())
                    cachedTracks[i].vscOutputChannel = ch;
            };
            addAndMakeVisible(*rw.outBox);

            updateButtonColours(i);
        }

        setSize(std::max(640, getWidth()), std::max(100, static_cast<int>(cachedTracks.size()) * kRowHeight + 6));
        resized();
        repaint();
    }

    void refreshTelemetry()
    {
        const auto fresh = player.getTracksSnapshot();
        if (fresh.size() != cachedTracks.size())
        {
            rebuildFromSession();
            return;
        }
        bool changed = false;
        for (size_t i = 0; i < fresh.size(); ++i)
        {
            if (std::abs(fresh[i].peakL - cachedTracks[i].peakL) > 0.002f
                || std::abs(fresh[i].peakR - cachedTracks[i].peakR) > 0.002f)
            {
                changed = true;
                break;
            }
        }
        if (!changed)
            return;
        cachedTracks = fresh;
        repaint();
    }

    void resized() override
    {
        const int w = std::max(640, getWidth());
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const int y = static_cast<int>(i) * kRowHeight;
            auto r = juce::Rectangle<int>(210, y + 4, w - 220, kRowHeight - 8);
            rows[i].outBox->setBounds(r.removeFromLeft(110));
            r.removeFromLeft(8);
            rows[i].muteBtn->setBounds(r.removeFromLeft(30));
            r.removeFromLeft(4);
            rows[i].soloBtn->setBounds(r.removeFromLeft(30));
            r.removeFromLeft(8);
            rows[i].gainSlider->setBounds(r.removeFromLeft(140));
        }
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(StageRecColours::bgPanel);
        const int w = getWidth();

        for (size_t i = 0; i < cachedTracks.size(); ++i)
        {
            const auto& t = cachedTracks[i];
            const int y = static_cast<int>(i) * kRowHeight;
            auto row = juce::Rectangle<int>(0, y, w, kRowHeight - 2);
            g.setColour((i % 2 == 0) ? StageRecColours::bgCard : StageRecColours::bgRowAlt);
            g.fillRoundedRectangle(row.toFloat(), 4.0f);

            auto left = row.reduced(8, 2).removeFromLeft(195);
            g.setColour(StageRecColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(11.5f)));
            g.drawText(juce::String(i + 1).paddedLeft('0', 2), left.removeFromLeft(26), juce::Justification::centredLeft, false);

            g.setColour(StageRecColours::textPrimary);
            g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
            g.drawText(t.name, left, juce::Justification::centredLeft, true);

            auto rightArea = row.reduced(8, 3);
            rightArea.removeFromLeft(545);
            g.setColour(StageRecColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(11.0f)));
            const juce::String dbTxt = (t.gainDb <= -59.5f) ? "Aus" : (juce::String(t.gainDb, 1) + " dB");
            g.drawText(dbTxt, rightArea.removeFromLeft(54), juce::Justification::centredRight, false);
            rightArea.removeFromLeft(8);

            if (t.isStereo)
            {
                auto top = rightArea.removeFromTop(rightArea.getHeight() / 2).reduced(0, 1);
                drawLevelBarWithGrid(g, top, linearToMeterNorm(t.peakL), t.peakL >= 0.999f);
                drawLevelBarWithGrid(g, rightArea.reduced(0, 1), linearToMeterNorm(t.peakR), t.peakR >= 0.999f);
            }
            else
            {
                drawLevelBarWithGrid(g, rightArea.reduced(0, 4), linearToMeterNorm(t.peakL), t.peakL >= 0.999f);
            }
        }
    }

    static constexpr int kRowHeight = 34;

private:
    void updateButtonColours(size_t i)
    {
        if (i >= rows.size())
            return;
        const bool m = rows[i].muteBtn->getToggleState();
        const bool s = rows[i].soloBtn->getToggleState();
        rows[i].muteBtn->setColour(juce::TextButton::buttonColourId, m ? StageRecColours::recRed : StageRecColours::bgPanel);
        rows[i].soloBtn->setColour(juce::TextButton::buttonColourId, s ? StageRecColours::vscAmber : StageRecColours::bgPanel);
    }

    struct RowW
    {
        std::unique_ptr<juce::ComboBox> outBox;
        std::unique_ptr<juce::TextButton> muteBtn;
        std::unique_ptr<juce::TextButton> soloBtn;
        std::unique_ptr<juce::Slider> gainSlider;
    };

    VirtualSoundcheckPlayer& player;
    std::vector<VscTrackInfo> cachedTracks;
    std::vector<RowW> rows;
};

// ============================================================================
// MainComponent
// ============================================================================
MainComponent::MainComponent()
{
    StageRecLookAndFeel::installGermanTranslations();
    juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel);
    setLookAndFeel(&lookAndFeel);

    recConfig.load();

    tabRecBtn.onClick = [this]() { switchTab(AppTab::Recorder); };
    tabVscBtn.onClick = [this]() { switchTab(AppTab::VirtualSoundcheck); };
    addAndMakeVisible(tabRecBtn);
    addAndMakeVisible(tabVscBtn);

    profileBtn.onClick = [this]() { showProfileMenu(); };
    addAndMakeVisible(profileBtn);

    wingAltBtn.onClick = [this]() { handleWingAltButtonClick(); };
    addAndMakeVisible(wingAltBtn);

    audioSetupBtn.onClick = [this]() { openAudioSetupDialog(); };
    addAndMakeVisible(audioSetupBtn);

    editProfileBtn.onClick = [this]() { openProfileEditor(); };
    addAndMakeVisible(editProfileBtn);

    manualBtn.onClick = [this]() { openManual(); };
    addAndMakeVisible(manualBtn);

    safetyRevertNowBtn.setColour(juce::TextButton::buttonColourId, juce::Colours::white);
    safetyRevertNowBtn.setColour(juce::TextButton::textColourOffId, StageRecColours::recRed.darker(0.25f));
    safetyRevertNowBtn.onClick = [this]()
    {
        revertWingToMainNow(utf8("Manuell über rotes Sicherheitsbanner auf LIVE (MAIN) zurückgeschaltet."));
    };
    addChildComponent(safetyRevertNowBtn);

    // Recorder-Steuerung (Custom Vektor-REC-Button + Studio-Konsole)
    recStartStopBtn = std::make_unique<RecTransportButton>();
    recStartStopBtn->onClick = [this]() { handleRecButtonClick(); };
    addAndMakeVisible(*recStartStopBtn);

    addAndMakeVisible(triggerLbl);
    triggerBox.addItem("Dauerhaft (Show + Marker)", 1);
    triggerBox.addItem("Song-Synchron (StagePlayer Pro)", 2);
    triggerBox.addItem("Manuell", 3);
    triggerBox.onChange = [this]()
    {
        if (auto* p = recConfig.data.findProfileById(recConfig.data.activeProfileId))
        {
            p->recTriggerMode = static_cast<RecTriggerMode>(juce::jlimit(0, 2, triggerBox.getSelectedId() - 1));
            recorderEngine.applyProfile(*p);
            saveConfig();
        }
    };
    addAndMakeVisible(triggerBox);

    addAndMakeVisible(formatLbl);
    formatBox.addItem("WAV 24-Bit", 1);
    formatBox.addItem("WAV 16-Bit", 2);
    formatBox.addItem("FLAC 24-Bit", 3);
    formatBox.addItem("Poly-WAV 24 RF64", 4);
    formatBox.onChange = [this]()
    {
        if (auto* p = recConfig.data.findProfileById(recConfig.data.activeProfileId))
        {
            p->outputFormat = static_cast<RecOutputFormat>(juce::jlimit(0, 3, formatBox.getSelectedId() - 1));
            recorderEngine.applyProfile(*p);
            saveConfig();
            repaint();
        }
    };
    addAndMakeVisible(formatBox);

    addMarkerBtn.onClick = [this]() { handleAddMarkerClick(); };
    addAndMakeVisible(addMarkerBtn);

    clearClipsBtn.onClick = [this]()
    {
        recorderEngine.resetClipLatches();
        latestRecClips.fill(false);
        recMatrixContent->updateTelemetryOnly(latestRecPeaks, latestRecClips);
    };
    addAndMakeVisible(clearClipsBtn);

    openRecFolderBtn.onClick = [this]()
    {
        const auto dir = juce::File(recConfig.data.getActiveProfileOrDefault().recordingRootDir);
        if (!dir.isDirectory())
            dir.createDirectory();
        dir.revealToUser();
    };
    addAndMakeVisible(openRecFolderBtn);

    recMatrixContent = std::make_unique<RecMatrixContent>([this](size_t trackIdx, bool armed)
    {
        if (auto* p = recConfig.data.findProfileById(recConfig.data.activeProfileId))
        {
            if (trackIdx < p->tracks.size())
            {
                p->tracks[trackIdx].armed = armed;
                recorderEngine.applyProfile(*p);
                saveConfig();
                repaint(lcdPanelBounds);
            }
        }
    });
    recMatrixViewport.setViewedComponent(recMatrixContent.get(), false);
    recMatrixViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(recMatrixViewport);

    // Virtual Soundcheck Steuerung
    addChildComponent(sessionLbl);
    recentSessionsBox.onChange = [this]()
    {
        const int idx = recentSessionsBox.getSelectedItemIndex();
        if (idx >= 0 && static_cast<size_t>(idx) < discoveredSessionFolders.size())
            loadVscSession(discoveredSessionFolders[static_cast<size_t>(idx)]);
    };
    addChildComponent(recentSessionsBox);

    browseSessionBtn.onClick = [this]() { promptBrowseVscSession(); };
    addChildComponent(browseSessionBtn);

    vscPlayBtn.setColour(juce::TextButton::buttonColourId, StageRecColours::liveGreen.darker(0.3f));
    vscPlayBtn.onClick = [this]()
    {
        if (!vscPlayer.isSessionLoaded())
        {
            footerStatusText = utf8("Bitte zuerst eine Aufnahme für den Virtual Soundcheck laden.");
            repaint();
            return;
        }
        ensureDirectAudioOpenForVsc();
        vscPlayer.play();
    };
    addChildComponent(vscPlayBtn);

    vscPauseBtn.onClick = [this]() { vscPlayer.pause(); };
    addChildComponent(vscPauseBtn);

    vscStopBtn.onClick = [this]() { vscPlayer.stop(); };
    addChildComponent(vscStopBtn);

    vscSetABtn.onClick = [this]()
    {
        vscPlayer.setLoopRangeSeconds(vscPlayer.getPositionSeconds(), vscPlayer.getLoopEndSeconds());
    };
    addChildComponent(vscSetABtn);

    vscSetBBtn.onClick = [this]()
    {
        vscPlayer.setLoopRangeSeconds(vscPlayer.getLoopStartSeconds(), vscPlayer.getPositionSeconds());
    };
    addChildComponent(vscSetBBtn);

    vscLoopToggle.onClick = [this]() { vscPlayer.setLoopEnabled(vscLoopToggle.getToggleState()); };
    addChildComponent(vscLoopToggle);

    vscWingToggleBtn.onClick = [this]() { handleWingAltButtonClick(); };
    addChildComponent(vscWingToggleBtn);

    vscTimeline = std::make_unique<VscTimelineComponent>([this](double sec) { vscPlayer.seekToSeconds(sec); });
    addChildComponent(*vscTimeline);

    vscMixerContent = std::make_unique<VscMixerContent>(vscPlayer);
    vscMixerViewport.setViewedComponent(vscMixerContent.get(), false);
    vscMixerViewport.setScrollBarsShown(true, false);
    addChildComponent(vscMixerViewport);

    vscMarkersContainer = std::make_unique<juce::Component>();
    vscMarkersViewport.setViewedComponent(vscMarkersContainer.get(), false);
    vscMarkersViewport.setScrollBarsShown(true, false);
    addChildComponent(vscMarkersViewport);

    applyActiveProfile(true);
    recorderEngine.startInputPump();
    switchTab(AppTab::Recorder);
    scanRecentSessions();

    if (recConfig.data.lastVscSessionFolder.isNotEmpty())
    {
        const juce::File lastDir(recConfig.data.lastVscSessionFolder);
        if (lastDir.isDirectory())
            loadVscSession(lastDir);
    }

    startTimerHz(25);
    setSize(1280, 820);
}

MainComponent::~MainComponent()
{
    stopTimer();
    if (wingSafety.altModeActive)
        revertWingToMainNow(utf8("App beendet — WING automatisch zurück auf LIVE (MAIN)."));
    recorderEngine.stopInputPump();
    recorderEngine.stopRecording();
    vscPlayer.stop();
    deviceManager.removeAudioCallback(&recorderEngine);
    deviceManager.removeAudioCallback(&vscPlayer);
    deviceManager.closeAudioDevice();
    setLookAndFeel(nullptr);
}

void MainComponent::requestApplicationQuit(std::function<void()> onConfirmedQuit)
{
    const bool isRec = recorderEngine.getRecorderStatus().recording;
    if (isRec || wingSafety.altModeActive)
    {
        const juce::String msg = isRec
            ? utf8("Es läuft aktuell noch eine Mehrspur-Aufnahme. Aufnahme sauber beenden und StageRec schließen?")
            : utf8("Das WING Rack steht noch auf ALT (VSC). Beim Beenden wird das WING automatisch zurück auf LIVE (MAIN) geschaltet.\n\nStageRec beenden?");

        auto* aw = new juce::AlertWindow(utf8("StageRec beenden?"), msg, juce::MessageBoxIconType::WarningIcon, this);
        aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->addButton("Sauber beenden", 1);
        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, onConfirmedQuit](int r)
        {
            if (r == 1)
            {
                if (wingSafety.altModeActive)
                    revertWingToMainNow(utf8("Beim Beenden zurück auf LIVE (MAIN)."));
                recorderEngine.stopRecording();
                saveConfig();
                if (onConfirmedQuit)
                    onConfirmedQuit();
            }
        }), true);
        return;
    }

    saveConfig();
    if (onConfirmedQuit)
        onConfirmedQuit();
}

void MainComponent::saveConfig()
{
    recConfig.save();
    updateProfileButtonText();
}

void MainComponent::applyActiveProfile(bool rebuildUi)
{
    const auto& prof = recConfig.data.getActiveProfileOrDefault();
    recorderEngine.applyProfile(prof);
    wingOsc.configure(prof.wingOscEnabled, prof.wingHost, prof.wingPort);
    vscPlayer.applyTrackRoutingFromProfile(prof);

    if (prof.audioSourceMode == AudioSourceMode::StagePlayerBridge && currentTab == AppTab::Recorder)
        releaseDirectAudioIfBridgeActive();

    if (rebuildUi)
    {
        syncRecorderComboBoxesFromProfile();
        recMatrixContent->setTracksAndTelemetry(prof.tracks, latestRecPeaks, latestRecClips);
        updateProfileButtonText();
        updateWingSafetyButtonAppearance();
    }
}

void MainComponent::syncRecorderComboBoxesFromProfile()
{
    const auto& prof = recConfig.data.getActiveProfileOrDefault();
    triggerBox.setSelectedId(static_cast<int>(prof.recTriggerMode) + 1, juce::dontSendNotification);
    formatBox.setSelectedId(static_cast<int>(prof.outputFormat) + 1, juce::dontSendNotification);
}

void MainComponent::switchTab(AppTab newTab)
{
    currentTab = newTab;
    const bool isRec = (currentTab == AppTab::Recorder);

    tabRecBtn.setColour(juce::TextButton::buttonColourId, isRec ? StageRecColours::recRed.darker(0.2f) : StageRecColours::bgCard);
    tabVscBtn.setColour(juce::TextButton::buttonColourId, !isRec ? StageRecColours::vscAmber.darker(0.25f) : StageRecColours::bgCard);

    recStartStopBtn->setVisible(isRec);
    triggerLbl.setVisible(isRec);
    triggerBox.setVisible(isRec);
    formatLbl.setVisible(isRec);
    formatBox.setVisible(isRec);
    addMarkerBtn.setVisible(isRec);
    clearClipsBtn.setVisible(isRec);
    openRecFolderBtn.setVisible(isRec);
    recMatrixViewport.setVisible(isRec);

    sessionLbl.setVisible(!isRec);
    recentSessionsBox.setVisible(!isRec);
    browseSessionBtn.setVisible(!isRec);
    vscPlayBtn.setVisible(!isRec);
    vscPauseBtn.setVisible(!isRec);
    vscStopBtn.setVisible(!isRec);
    vscSetABtn.setVisible(!isRec);
    vscSetBBtn.setVisible(!isRec);
    vscLoopToggle.setVisible(!isRec);
    vscWingToggleBtn.setVisible(!isRec);
    vscTimeline->setVisible(!isRec);
    vscMixerViewport.setVisible(!isRec);
    vscMarkersViewport.setVisible(!isRec);

    if (isRec)
    {
        vscPlayer.pause();
        if (recConfig.data.getActiveProfileOrDefault().audioSourceMode == AudioSourceMode::StagePlayerBridge)
            releaseDirectAudioIfBridgeActive();
    }
    else
    {
        scanRecentSessions();
        vscMixerContent->rebuildFromSession();
    }

    resized();
    repaint();
}

void MainComponent::ensureDirectAudioOpenForVsc()
{
    deviceManager.removeAudioCallback(&recorderEngine);
    if (deviceManager.getCurrentAudioDevice() == nullptr)
    {
        const auto& prof = recConfig.data.getActiveProfileOrDefault();
        std::unique_ptr<juce::XmlElement> xml;
        if (prof.directAudioDeviceStateXml.isNotEmpty())
            xml = juce::XmlDocument::parse(prof.directAudioDeviceStateXml);

        const auto err = deviceManager.initialise(0, 48, xml.get(), true);
        if (err.isNotEmpty())
            footerStatusText = "Audio-Hinweis (VSC): " + err;

        if (xml == nullptr)
        {
            if (auto* dev = deviceManager.getCurrentAudioDevice())
            {
                auto setup = deviceManager.getAudioDeviceSetup();
                setup.useDefaultOutputChannels = false;
                setup.outputChannels.clear();
                setup.outputChannels.setRange(0, std::min(48, dev->getOutputChannelNames().size()), true);
                deviceManager.setAudioDeviceSetup(setup, true);
            }
        }
    }
    deviceManager.addAudioCallback(&vscPlayer);
}

void MainComponent::releaseDirectAudioIfBridgeActive()
{
    deviceManager.removeAudioCallback(&vscPlayer);
    deviceManager.removeAudioCallback(&recorderEngine);
    deviceManager.closeAudioDevice();
}

void MainComponent::showProfileMenu()
{
    juce::PopupMenu menu;
    const auto& profiles = recConfig.data.profiles;
    for (size_t i = 0; i < profiles.size(); ++i)
    {
        const auto& p = profiles[i];
        const bool isAct = (p.id == recConfig.data.activeProfileId);
        menu.addItem(100 + static_cast<int>(i),
                     p.name + (p.locked ? " [FIX]" : ""),
                     true,
                     isAct);
    }
    menu.addSeparator();
    menu.addItem(1, utf8("Aktives Profil bearbeiten (Kanäle & Pfade)..."));
    menu.addItem(2, utf8("Neues Profil aus aktivem anlegen..."));
    const auto& act = recConfig.data.getActiveProfileOrDefault();
    menu.addItem(3, act.locked ? utf8("Schreibschutz aufheben") : utf8("Schreibschutz aktivieren"), true, act.locked);
    menu.addItem(4, utf8("Aktives Profil löschen..."), profiles.size() > 1 && !act.locked);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&profileBtn), [this](int c)
    {
        if (c >= 100)
        {
            const size_t idx = static_cast<size_t>(c - 100);
            if (idx < recConfig.data.profiles.size())
            {
                if (recorderEngine.getRecorderStatus().recording)
                {
                    footerStatusText = utf8("Profilwechsel während laufender Aufnahme gesperrt.");
                    repaint();
                    return;
                }
                recConfig.data.activeProfileId = recConfig.data.profiles[idx].id;
                applyActiveProfile(true);
                saveConfig();
            }
        }
        else if (c == 1)
        {
            openProfileEditor();
        }
        else if (c == 2)
        {
            promptNewProfile();
        }
        else if (c == 3)
        {
            if (auto* p = recConfig.data.findProfileById(recConfig.data.activeProfileId))
            {
                p->locked = !p->locked;
                saveConfig();
            }
        }
        else if (c == 4)
        {
            const auto id = recConfig.data.activeProfileId;
            auto& vec = recConfig.data.profiles;
            if (vec.size() > 1)
            {
                vec.erase(std::remove_if(vec.begin(), vec.end(), [&](const RecProfile& p) { return p.id == id && !p.locked; }),
                          vec.end());
                recConfig.data.activeProfileId = vec.front().id;
                applyActiveProfile(true);
                saveConfig();
            }
        }
    });
}

void MainComponent::promptNewProfile()
{
    auto* aw = new juce::AlertWindow(utf8("Neues StageRec-Profil"),
                                     utf8("Name für das neue Kanal- & Routing-Profil:"),
                                     juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor("name", "Band Setup 2", "Profil-Name:");
    aw->addButton("Anlegen", 1, juce::KeyPress(juce::KeyPress::returnKey));
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int r)
    {
        if (r != 1)
            return;
        const auto nm = aw->getTextEditorContents("name").trim();
        if (nm.isEmpty())
            return;
        RecProfile np = recConfig.data.getActiveProfileOrDefault();
        np.id = juce::Uuid().toString();
        np.name = nm;
        np.locked = false;
        recConfig.data.profiles.push_back(np);
        recConfig.data.activeProfileId = np.id;
        applyActiveProfile(true);
        saveConfig();
    }), true);
}

void MainComponent::openProfileEditor()
{
    const auto cur = recConfig.data.getActiveProfileOrDefault();
    if (cur.locked)
    {
        footerStatusText = utf8("Dieses Profil ist schreibgeschützt — zuerst Schreibschutz im Profil-Menü aufheben oder Kopie anlegen.");
        repaint();
        return;
    }

    ProfileEditorDialog::show(this, cur, [this](const RecProfile& updated)
    {
        if (auto* target = recConfig.data.findProfileById(recConfig.data.activeProfileId))
        {
            *target = updated;
            applyActiveProfile(true);
            saveConfig();
            footerStatusText = utf8("Profil gespeichert: \"") + updated.name + "\"";
            repaint();
        }
    });
}

void MainComponent::openAudioSetupDialog()
{
    // Leichtgewichtig öffnen ohne langwieriges synchrones ASIO-Re-Init beim Klicken
    if (deviceManager.getCurrentAudioDevice() == nullptr)
        deviceManager.initialise(0, 0, nullptr, false);

    const auto profCopy = recConfig.data.getActiveProfileOrDefault();
    auto* content = new AudioSetupDialogContent(deviceManager, profCopy, [this]()
    {
        const auto& prof = recConfig.data.getActiveProfileOrDefault();
        if (prof.directAudioDeviceStateXml.isNotEmpty())
        {
            if (auto xml = juce::XmlDocument::parse(prof.directAudioDeviceStateXml))
                deviceManager.initialise(0, 48, xml.get(), true);
        }
    });

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(content);
    opts.dialogTitle = utf8("StageRec Audio-Setup (VSC & Direct-ASIO)");
    opts.dialogBackgroundColour = StageRecColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = this;

    if (auto* w = opts.launchAsync())
    {
        juce::Component::SafePointer<MainComponent> safeThis(this);
        juce::ModalComponentManager::getInstance()->attachCallback(w, juce::ModalCallbackFunction::create([safeThis](int)
        {
            if (safeThis == nullptr)
                return;
            if (auto* p = safeThis->recConfig.data.findProfileById(safeThis->recConfig.data.activeProfileId))
            {
                if (safeThis->deviceManager.getCurrentAudioDevice() != nullptr)
                {
                    if (auto xml = safeThis->deviceManager.createStateXml())
                        p->directAudioDeviceStateXml = xml->toString();
                    safeThis->saveConfig();
                }
            }
            if (safeThis->currentTab == AppTab::Recorder
                && safeThis->recConfig.data.getActiveProfileOrDefault().audioSourceMode == AudioSourceMode::StagePlayerBridge)
            {
                safeThis->releaseDirectAudioIfBridgeActive();
            }
        }));
    }
}

void MainComponent::openManual()
{
    const auto appDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    std::vector<juce::File> candidates = {
        appDir.getChildFile("docs/StageRec_Handbuch.html"),
        appDir.getParentDirectory().getChildFile("docs/StageRec_Handbuch.html"),
        appDir.getParentDirectory().getParentDirectory().getChildFile("docs/StageRec_Handbuch.html"),
        appDir.getParentDirectory().getParentDirectory().getParentDirectory().getChildFile("docs/StageRec_Handbuch.html")
    };
    for (const auto& f : candidates)
    {
        if (f.existsAsFile())
        {
            f.startAsProcess();
            return;
        }
    }
    footerStatusText = utf8("Handbuch (docs\\StageRec_Handbuch.html) nicht gefunden.");
    repaint();
}

void MainComponent::handleRecButtonClick()
{
    const auto st = recorderEngine.getRecorderStatus();
    if (st.recording)
    {
        const auto folder = recorderEngine.stopRecording();
        footerStatusText = utf8("Aufnahme gespeichert: ") + folder.getFullPathName();
        scanRecentSessions();
        repaint();
        return;
    }

    const auto& prof = recConfig.data.getActiveProfileOrDefault();
    if (prof.audioSourceMode == AudioSourceMode::DirectAsio)
    {
        ensureDirectAudioOpenForVsc();
        deviceManager.removeAudioCallback(&vscPlayer);
        deviceManager.addAudioCallback(&recorderEngine);
    }

    const auto bs = recorderEngine.getBridgeStatus();
    const juce::String name = (prof.recTriggerMode == RecTriggerMode::ContinuousShow)
        ? juce::String("Show_Mitschnitt")
        : (bs.songTitle.isNotEmpty() ? bs.songTitle : juce::String("Session"));

    if (!recorderEngine.startRecording(juce::File(prof.recordingRootDir), name, false))
    {
        footerStatusText = utf8("Aufnahme konnte nicht gestartet werden (Ordner/Spuren prüfen).");
    }
    else
    {
        footerStatusText = utf8("Aufnahme läuft...");
    }
    repaint();
}

void MainComponent::handleAddMarkerClick()
{
    if (!recorderEngine.getRecorderStatus().recording)
        return;

    const auto bs = recorderEngine.getBridgeStatus();
    const juce::String suggested = bs.songTitle.isNotEmpty()
        ? bs.songTitle
        : ("Marker_" + formatShortDuration(recorderEngine.getRecorderStatus().recordedSeconds));
    recorderEngine.addMarker(suggested);
    footerStatusText = utf8("Marker gesetzt: ") + suggested;
    repaint();
}

void MainComponent::scanRecentSessions()
{
    discoveredSessionFolders.clear();
    recentSessionsBox.clear(juce::dontSendNotification);

    const juce::File rootDir(recConfig.data.getActiveProfileOrDefault().recordingRootDir);
    if (!rootDir.isDirectory())
        return;

    auto jsons = rootDir.findChildFiles(juce::File::findFiles, true, "session.json");
    std::sort(jsons.begin(), jsons.end(), [](const juce::File& a, const juce::File& b)
    {
        return a.getLastModificationTime() > b.getLastModificationTime();
    });

    int id = 1;
    for (const auto& j : jsons)
    {
        const auto dir = j.getParentDirectory();
        discoveredSessionFolders.push_back(dir);
        recentSessionsBox.addItem(dir.getParentDirectory().getFileName() + " / " + dir.getFileName(), id++);
        if (id > 30)
            break;
    }
}

void MainComponent::loadVscSession(const juce::File& folder)
{
    juce::String err;
    if (!vscPlayer.loadSession(folder, &err))
    {
        footerStatusText = "VSC-Fehler: " + err;
        repaint();
        return;
    }

    vscPlayer.applyTrackRoutingFromProfile(recConfig.data.getActiveProfileOrDefault());
    recConfig.data.lastVscSessionFolder = folder.getFullPathName();
    saveConfig();

    vscMixerContent->rebuildFromSession();

    vscMarkersContainer->removeAllChildren();
    vscMarkerButtons.clear();
    const auto mks = vscPlayer.getMarkers();
    for (size_t i = 0; i < mks.size(); ++i)
    {
        const auto& m = mks[i];
        auto btn = std::make_unique<juce::TextButton>(formatShortDuration(m.timeSeconds) + "  " + m.label);
        btn->onClick = [this, tSec = m.timeSeconds]() { vscPlayer.seekToSeconds(tSec); };
        vscMarkersContainer->addAndMakeVisible(*btn);
        btn->setBounds(4, static_cast<int>(i) * 30 + 4, std::max(180, vscMarkersViewport.getWidth() - 16), 26);
        vscMarkerButtons.push_back(std::move(btn));
    }
    vscMarkersContainer->setSize(std::max(180, vscMarkersViewport.getWidth() - 12),
                                 std::max(60, static_cast<int>(mks.size()) * 30 + 8));

    footerStatusText = utf8("VSC-Session geladen: ") + vscPlayer.getSessionName()
                     + " (" + juce::String(vscPlayer.getTracksSnapshot().size()) + " Spuren)";
    repaint();
}

void MainComponent::promptBrowseVscSession()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        utf8("Aufnahme-Ordner für Virtual Soundcheck wählen"),
        juce::File(recConfig.data.getActiveProfileOrDefault().recordingRootDir),
        "*");
    activeFileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                   [this](const juce::FileChooser& fc)
    {
        const auto dir = fc.getResult();
        if (dir.isDirectory())
            loadVscSession(dir);
    });
}

void MainComponent::handleWingAltButtonClick()
{
    const auto& prof = recConfig.data.getActiveProfileOrDefault();
    if (!prof.wingOscEnabled)
    {
        footerStatusText = utf8("WING OSC ist im Profil deaktiviert.");
        repaint();
        return;
    }

    std::vector<int> wingChs;
    for (const auto& t : prof.tracks)
        if (t.wingChannelNumber > 0)
            wingChs.push_back(t.wingChannelNumber);

    if (wingSafety.altModeActive)
    {
        revertWingToMainNow(utf8("Manuell zurück auf LIVE (MAIN) geschaltet."));
        return;
    }

    const auto bs = recorderEngine.getBridgeStatus();
    if (bs.producerAlive && (bs.stagePlayerPlaying || bs.stagePlayerLiveLock))
    {
        footerStatusText = utf8("SICHERHEITSSPERRE: WING-ALT blockiert, solange StagePlayer Pro abspielt oder Live-Lock aktiv ist!");
        repaint();
        return;
    }

    auto* aw = new juce::AlertWindow(
        utf8("WING auf ALT (Virtual Soundcheck) schalten?"),
        utf8("ACHTUNG: Alle ") + juce::String(wingChs.size())
            + utf8(" konfigurierten WING-Kanäle werden auf ihren ALT-Eingang umgeschaltet.\nDie Live-Mikrofone & Bühnen-Inputs sind dadurch STUMM, bis wieder auf LIVE (MAIN) zurückgeschaltet wird!\n\nSicherheits-Automatik: StageRec schaltet automatisch zurück auf LIVE, sobald StagePlayer Pro startet, Live-Lock aktiviert wird oder das Timeout abläuft."),
        juce::MessageBoxIconType::WarningIcon,
        this);
    aw->addButton("Abbrechen", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    aw->addButton("Ja, VSC (ALT) aktivieren", 1);

    aw->enterModalState(true, juce::ModalCallbackFunction::create([this, wingChs](int r)
    {
        if (r != 1)
            return;

        wingOsc.setChannelsAltMode(wingChs, true);
        const int64_t nowMs = juce::Time::currentTimeMillis();
        wingSafety.altModeActive = true;
        wingSafety.altActivatedAtMs = nowMs;
        wingSafety.lastVscAudioActiveMs = nowMs;
        updateWingSafetyButtonAppearance();
        resized();
        footerStatusText = utf8("WING auf ALT (VSC) geschaltet — Sicherheits-Watchdog aktiv.");
        repaint();
    }), true);
}

void MainComponent::revertWingToMainNow(const juce::String& logMessage, bool /*showBannerNotice*/)
{
    const auto& prof = recConfig.data.getActiveProfileOrDefault();
    std::vector<int> wingChs;
    for (const auto& t : prof.tracks)
        if (t.wingChannelNumber > 0)
            wingChs.push_back(t.wingChannelNumber);

    wingOsc.setChannelsAltMode(wingChs, false);
    wingSafety.altModeActive = false;
    wingSafety.altActivatedAtMs = 0;
    wingSafety.lastVscAudioActiveMs = 0;

    if (vscPlayer.isPlaying())
        vscPlayer.pause();

    updateWingSafetyButtonAppearance();
    resized();
    footerStatusText = logMessage;
    repaint();
}

void MainComponent::updateWingSafetyButtonAppearance()
{
    if (wingSafety.altModeActive)
    {
        wingAltBtn.setButtonText("WING: VSC (ALT)!");
        wingAltBtn.setColour(juce::TextButton::buttonColourId, StageRecColours::recRed);
        vscWingToggleBtn.setButtonText(utf8("Zurück auf LIVE (MAIN)"));
        vscWingToggleBtn.setColour(juce::TextButton::buttonColourId, StageRecColours::recRed);
        safetyRevertNowBtn.setVisible(true);
    }
    else
    {
        wingAltBtn.setButtonText("WING: LIVE (MAIN)");
        wingAltBtn.setColour(juce::TextButton::buttonColourId, StageRecColours::liveGreen.darker(0.35f));
        vscWingToggleBtn.setButtonText("WING VSC (ALT)");
        vscWingToggleBtn.setColour(juce::TextButton::buttonColourId, StageRecColours::vscAmber.darker(0.35f));
        safetyRevertNowBtn.setVisible(false);
    }
}

void MainComponent::updateProfileButtonText()
{
    const auto& prof = recConfig.data.getActiveProfileOrDefault();
    profileBtn.setButtonText("Profil: " + prof.name + (prof.locked ? " [FIX]" : "") + utf8(" ▾"));
}

void MainComponent::updateTopStatusText()
{
    const auto& prof = recConfig.data.getActiveProfileOrDefault();
    const auto bs = recorderEngine.getBridgeStatus();
    if (prof.audioSourceMode == AudioSourceMode::StagePlayerBridge)
    {
        if (bs.connected && bs.producerAlive)
        {
            bridgeHealthy = true;
            bridgeBadgeText = utf8("Bridge OK · ") + juce::String(bs.sampleRate / 1000.0, 1) + " kHz · "
                            + juce::String(bs.activeInputCount) + " In"
                            + (bs.songTitle.isNotEmpty() ? (utf8(" · ") + bs.songTitle) : "");
        }
        else
        {
            bridgeHealthy = false;
            bridgeBadgeText = bs.connected
                ? utf8("Bridge: StagePlayer Pro Audio inaktiv")
                : utf8("Bridge: Warte auf StagePlayer Pro...");
        }
    }
    else
    {
        bridgeHealthy = (deviceManager.getCurrentAudioDevice() != nullptr);
        bridgeBadgeText = bridgeHealthy
            ? ("Direct ASIO: " + deviceManager.getCurrentAudioDevice()->getName())
            : utf8("Direct ASIO: Kein Interface offen");
    }
}

void MainComponent::timerCallback()
{
    const int64_t nowMs = juce::Time::currentTimeMillis();
    const auto bs = recorderEngine.getBridgeStatus();
    const auto& prof = recConfig.data.getActiveProfileOrDefault();

    if (nowMs - lastAutomationTickMs >= 45)
    {
        lastAutomationTickMs = nowMs;
        recorderEngine.tickAutomation(nowMs);

        const auto reason = wingSafety.evaluateAutoRevert(
            bs.producerAlive && bs.stagePlayerPlaying,
            bs.producerAlive && bs.stagePlayerLiveLock,
            vscPlayer.isPlaying(),
            nowMs,
            prof.vscSafetyTimeoutMinutes);

        if (reason != VscSafetyRevertReason::None)
        {
            if (reason == VscSafetyRevertReason::StagePlayerStarted)
                revertWingToMainNow(utf8("AUTO-SCHUTZ: StagePlayer Pro gestartet -> WING sofort zurück auf LIVE (MAIN)!"), true);
            else if (reason == VscSafetyRevertReason::LiveLockActivated)
                revertWingToMainNow(utf8("AUTO-SCHUTZ: Live-Lock aktiviert -> WING sofort zurück auf LIVE (MAIN)!"), true);
            else
                revertWingToMainNow(utf8("AUTO-SCHUTZ: VSC Idle-Timeout abgelaufen -> WING zurück auf LIVE (MAIN)!"), true);
        }
    }

    updateTopStatusText();

    if (currentTab == AppTab::Recorder)
    {
        const auto st = recorderEngine.getRecorderStatus();
        recStartStopBtn->setRecording(st.recording);
        addMarkerBtn.setEnabled(st.recording);

        latestRecPeaks = recorderEngine.consumePeakLevelsAndClips(latestRecClips);
        recMatrixContent->updateTelemetryOnly(latestRecPeaks, latestRecClips);

        const int64_t secNow = static_cast<int64_t>(std::floor(st.recordedSeconds));
        const bool needHudRepaint = (secNow != lastDisplayedClockSec)
                                 || (st.recording != lastDisplayedRecording)
                                 || (bridgeHealthy != lastBridgeHealthy)
                                 || (bridgeBadgeText != lastDisplayedBridgeText)
                                 || (footerStatusText != lastDisplayedFooterText);
        if (needHudRepaint && (nowMs - lastLcdRefreshMs >= 100 || st.recording != lastDisplayedRecording))
        {
            lastLcdRefreshMs = nowMs;
            lastDisplayedClockSec = secNow;
            lastDisplayedRecording = st.recording;
            lastBridgeHealthy = bridgeHealthy;
            lastDisplayedBridgeText = bridgeBadgeText;
            lastDisplayedFooterText = footerStatusText;

            if (!lcdPanelBounds.isEmpty())
                repaint(lcdPanelBounds);
            repaint(getLocalBounds().removeFromBottom(28));
        }
    }
    else
    {
        vscTimeline->setState(vscPlayer.getPositionSeconds(),
                              vscPlayer.getTotalDurationSeconds(),
                              vscPlayer.isLoopEnabled(),
                              vscPlayer.getLoopStartSeconds(),
                              vscPlayer.getLoopEndSeconds(),
                              vscPlayer.getMarkers());
        vscMixerContent->refreshTelemetry();

        if (bridgeHealthy != lastBridgeHealthy
            || bridgeBadgeText != lastDisplayedBridgeText
            || footerStatusText != lastDisplayedFooterText)
        {
            lastBridgeHealthy = bridgeHealthy;
            lastDisplayedBridgeText = bridgeBadgeText;
            lastDisplayedFooterText = footerStatusText;
            repaint(getLocalBounds().removeFromTop(44));
            repaint(getLocalBounds().removeFromBottom(28));
        }
    }
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(StageRecColours::bgMain);

    // 3-px Studio-Modus-Akzentlinie ganz oben (unterscheidet StageRec visuell sofort)
    g.setColour(currentTab == AppTab::Recorder ? StageRecColours::recRed : StageRecColours::vscAmber);
    g.fillRect(0, 0, getWidth(), 3);

    auto area = getLocalBounds().reduced(12, 10);
    auto topBar = area.removeFromTop(34);

    auto titleR = topBar.removeFromLeft(130);
    g.setColour(StageRecColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(18.5f).withStyle("Bold")));
    g.drawText("STAGE", titleR.removeFromLeft(66), juce::Justification::centredLeft, false);
    auto badge = titleR.removeFromLeft(46).reduced(0, 6).toFloat();
    g.setColour(StageRecColours::recRed.withAlpha(0.22f));
    g.fillRoundedRectangle(badge, 4.0f);
    g.setColour(StageRecColours::recCoral);
    g.setFont(juce::Font(juce::FontOptions(11.0f).withStyle("Bold")));
    g.drawText("REC", badge, juce::Justification::centred, false);

    if (!safetyBannerBounds.isEmpty())
    {
        g.setColour(StageRecColours::recRed);
        g.fillRoundedRectangle(safetyBannerBounds.toFloat(), 6.0f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
        auto txtR = safetyBannerBounds.reduced(12, 4).withTrimmedRight(265);
        g.drawText(utf8("ACHTUNG: WING STEHT AUF ALT (VIRTUAL SOUNDCHECK) — LIVE-MIKROFONE SIND STUMM!"),
                   txtR, juce::Justification::centredLeft, true);
    }

    if (currentTab == AppTab::Recorder)
    {
        // Studio-Transport-Deck Hintergrund
        if (!transportDeckBounds.isEmpty())
        {
            g.setColour(StageRecColours::bgPanel);
            g.fillRoundedRectangle(transportDeckBounds.toFloat(), 8.0f);
            g.setColour(StageRecColours::border);
            g.drawRoundedRectangle(transportDeckBounds.toFloat(), 8.0f, 1.0f);
        }

        // Studio-LCD-Panel (Clock + Bridge LED + Speicher / Restzeit)
        if (!lcdPanelBounds.isEmpty())
        {
            const auto st = recorderEngine.getRecorderStatus();
            const auto& prof = recConfig.data.getActiveProfileOrDefault();

            g.setColour(StageRecColours::bgLcd);
            g.fillRoundedRectangle(lcdPanelBounds.toFloat(), 6.0f);
            g.setColour(st.recording ? StageRecColours::recRed.withAlpha(0.7f) : StageRecColours::border);
            g.drawRoundedRectangle(lcdPanelBounds.toFloat(), 6.0f, 1.2f);

            auto inner = lcdPanelBounds.reduced(12, 6);
            auto topRow = inner.removeFromTop(28);

            g.setColour(st.recording ? StageRecColours::recRed : StageRecColours::textPrimary);
            g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold)));
            g.drawText(formatClockDuration(st.recordedSeconds), topRow.removeFromLeft(128), juce::Justification::centredLeft, false);

            auto statusChip = topRow.reduced(2, 3);
            g.setColour(bridgeHealthy ? StageRecColours::liveGreen : StageRecColours::vscAmber);
            g.fillEllipse(static_cast<float>(statusChip.getX()), static_cast<float>(statusChip.getCentreY()) - 4.0f, 8.0f, 8.0f);
            g.setColour(StageRecColours::textPrimary);
            g.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
            g.drawText(bridgeBadgeText, statusChip.withTrimmedLeft(14), juce::Justification::centredLeft, true);

            const double mb = static_cast<double>(st.writtenBytes) / (1024.0 * 1024.0);
            const double freeGb = static_cast<double>(st.freeDiskBytes) / (1024.0 * 1024.0 * 1024.0);
            int armedMonoEq = 0;
            for (const auto& t : prof.tracks)
                if (t.armed) armedMonoEq += (t.isStereo ? 2 : 1);
            const double bytesPerSec = std::max(1.0, st.sampleRate * std::max(1, armedMonoEq) * 3.0);
            const double estHours = static_cast<double>(st.freeDiskBytes) / (bytesPerSec * 3600.0);

            juce::String subLine = st.recording
                ? (utf8("REC LÄUFT  ·  ") + juce::String(mb, 1) + " MB"
                   + utf8("  ·  Marker: ") + juce::String(st.markerCount)
                   + (st.postRollActive ? (utf8("  ·  Post-Roll: ") + juce::String(st.postRollRemainingSec, 1) + " s") : ""))
                : (formatOutputFormatName(prof.outputFormat)
                   + utf8("  ·  ") + juce::String(freeGb, 1) + " GB frei (~"
                   + juce::String(std::min(999.0, estHours), 1) + " Std)");

            g.setColour(st.recording ? StageRecColours::recCoral : StageRecColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(11.5f)));
            g.drawText(subLine, inner, juce::Justification::centredLeft, true);
        }

        // Fester Spalten- & dB-Skalen-Header direkt über recMatrixViewport
        if (!matrixHeaderBounds.isEmpty())
        {
            g.setColour(StageRecColours::bgCard);
            g.fillRoundedRectangle(matrixHeaderBounds.toFloat(), 4.0f);
            auto hdr = matrixHeaderBounds.reduced(8, 2);
            hdr.removeFromLeft(3);
            g.setColour(StageRecColours::textMuted);
            g.setFont(juce::Font(juce::FontOptions(11.0f).withStyle("Bold")));
            g.drawText("#", hdr.removeFromLeft(26), juce::Justification::centred, false);
            g.drawText("M/ST", hdr.removeFromLeft(32), juce::Justification::centred, false);
            hdr.removeFromLeft(6);
            g.drawText("Spur", hdr.removeFromLeft(175), juce::Justification::centredLeft, false);
            g.drawText("Rec In", hdr.removeFromLeft(88), juce::Justification::centredLeft, false);
            g.drawText("VSC Out", hdr.removeFromLeft(88), juce::Justification::centredLeft, false);
            g.drawText("WING", hdr.removeFromLeft(62), juce::Justification::centredLeft, false);
            hdr.removeFromRight(76);
            g.drawText("CLIP", hdr.removeFromRight(36), juce::Justification::centred, false);
            hdr.removeFromRight(6);

            // dB-Skalenbeschriftung über dem Meter-Bereich
            for (const auto& mark : { std::pair<float, const char*>(-48.0f, "-48"),
                                      std::pair<float, const char*>(-36.0f, "-36"),
                                      std::pair<float, const char*>(-24.0f, "-24"),
                                      std::pair<float, const char*>(-18.0f, "-18"),
                                      std::pair<float, const char*>(-12.0f, "-12"),
                                      std::pair<float, const char*>(-6.0f,  "-6"),
                                      std::pair<float, const char*>(0.0f,   "0 dB") })
            {
                const float norm = (mark.first + 60.0f) / 60.0f;
                const int tx = hdr.getX() + static_cast<int>(norm * static_cast<float>(hdr.getWidth())) - 16;
                g.drawText(mark.second, tx, hdr.getY(), 32, hdr.getHeight(), juce::Justification::centred, false);
            }
        }
    }

    // Footer-Statuszeile
    auto foot = getLocalBounds().reduced(12, 6).removeFromBottom(22);
    g.setColour(StageRecColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f)));
    if (currentTab == AppTab::Recorder)
    {
        const auto st = recorderEngine.getRecorderStatus();
        juce::String footTxt = st.recording
            ? (utf8("Aufnahme-Ordner: ") + st.sessionFolder.getFullPathName())
            : (utf8("Zielordner: ") + recConfig.data.getActiveProfileOrDefault().recordingRootDir + utf8("  ·  ") + footerStatusText);
        if (st.droppedFrames > 0)
            footTxt += utf8("  ·  DROPS: ") + juce::String(st.droppedFrames);
        g.drawText(footTxt, foot, juce::Justification::centredLeft, true);
    }
    else
    {
        g.drawText(bridgeBadgeText + utf8("  ·  ") + footerStatusText, foot, juce::Justification::centredLeft, true);
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced(12, 10);
    area.removeFromTop(2); // Platz unter der 3-px Akzentlinie
    auto topBar = area.removeFromTop(34);

    topBar.removeFromLeft(130);
    tabRecBtn.setBounds(topBar.removeFromLeft(110));
    topBar.removeFromLeft(6);
    tabVscBtn.setBounds(topBar.removeFromLeft(160));

    manualBtn.setBounds(topBar.removeFromRight(84));
    topBar.removeFromRight(6);
    editProfileBtn.setBounds(topBar.removeFromRight(128));
    topBar.removeFromRight(6);
    audioSetupBtn.setBounds(topBar.removeFromRight(106));
    topBar.removeFromRight(6);
    wingAltBtn.setBounds(topBar.removeFromRight(156));
    topBar.removeFromRight(6);
    profileBtn.setBounds(topBar.removeFromRight(210));

    if (wingSafety.altModeActive)
    {
        area.removeFromTop(8);
        safetyBannerBounds = area.removeFromTop(36);
        safetyRevertNowBtn.setBounds(safetyBannerBounds.reduced(8, 4).removeFromRight(250));
    }
    else
    {
        safetyBannerBounds = {};
    }

    area.removeFromTop(8);
    area.removeFromBottom(24);

    if (currentTab == AppTab::Recorder)
    {
        transportDeckBounds = area.removeFromTop(74);
        auto deckInner = transportDeckBounds.reduced(10, 8);

        recStartStopBtn->setBounds(deckInner.removeFromLeft(122));
        deckInner.removeFromLeft(12);

        const int lcdW = juce::jlimit(280, 440, deckInner.getWidth() - 470);
        lcdPanelBounds = deckInner.removeFromLeft(lcdW);
        deckInner.removeFromLeft(12);

        auto rowTop = deckInner.removeFromTop(27);
        triggerLbl.setBounds(rowTop.removeFromLeft(52));
        triggerBox.setBounds(rowTop.removeFromLeft(210));
        rowTop.removeFromLeft(10);
        formatLbl.setBounds(rowTop.removeFromLeft(52));
        formatBox.setBounds(rowTop);

        deckInner.removeFromTop(5);
        auto rowBot = deckInner;
        addMarkerBtn.setBounds(rowBot.removeFromLeft(96));
        rowBot.removeFromLeft(8);
        clearClipsBtn.setBounds(rowBot.removeFromLeft(96));
        rowBot.removeFromLeft(8);
        openRecFolderBtn.setBounds(rowBot.removeFromLeft(96));

        area.removeFromTop(8);
        matrixHeaderBounds = area.removeFromTop(24);
        area.removeFromTop(4);
        recMatrixViewport.setBounds(area);
        recMatrixContent->setSize(std::max(720, area.getWidth() - 18),
                                  std::max(100, static_cast<int>(recConfig.data.getActiveProfileOrDefault().tracks.size()) * RecMatrixContent::kRowHeight + 6));
    }
    else
    {
        transportDeckBounds = {};
        lcdPanelBounds = {};
        matrixHeaderBounds = {};

        auto sBar = area.removeFromTop(30);
        sessionLbl.setBounds(sBar.removeFromLeft(78));
        browseSessionBtn.setBounds(sBar.removeFromRight(130));
        sBar.removeFromRight(8);
        recentSessionsBox.setBounds(sBar);

        area.removeFromTop(6);
        auto tBar = area.removeFromTop(32);
        vscPlayBtn.setBounds(tBar.removeFromLeft(92));
        tBar.removeFromLeft(6);
        vscPauseBtn.setBounds(tBar.removeFromLeft(88));
        tBar.removeFromLeft(6);
        vscStopBtn.setBounds(tBar.removeFromLeft(84));
        tBar.removeFromLeft(14);
        vscSetABtn.setBounds(tBar.removeFromLeft(64));
        tBar.removeFromLeft(4);
        vscSetBBtn.setBounds(tBar.removeFromLeft(64));
        tBar.removeFromLeft(6);
        vscLoopToggle.setBounds(tBar.removeFromLeft(92));
        vscWingToggleBtn.setBounds(tBar.removeFromRight(175));

        area.removeFromTop(6);
        vscTimeline->setBounds(area.removeFromTop(54));
        area.removeFromTop(8);

        auto markerSide = area.removeFromRight(230);
        vscMarkersViewport.setBounds(markerSide);
        for (size_t i = 0; i < vscMarkerButtons.size(); ++i)
            vscMarkerButtons[i]->setBounds(4, static_cast<int>(i) * 30 + 4, std::max(180, markerSide.getWidth() - 16), 26);

        area.removeFromRight(8);
        vscMixerViewport.setBounds(area);
        vscMixerContent->setSize(std::max(640, area.getWidth() - 18),
                                 std::max(100, vscMixerContent->getHeight()));
    }
}

} // namespace stagerec
