#include "SongMixPopover.h"
#include <algorithm>
#include <cmath>

namespace stage
{

class SongMixPopover::TrackListContent : public juce::Component
{
public:
    explicit TrackListContent(SongMixPopover& ownerRef) : owner(ownerRef) {}
    void paint(juce::Graphics& g) override { owner.paintRows(g); }

private:
    SongMixPopover& owner;
};

SongMixPopover::SongMixPopover(juce::String songTitleText,
                               std::vector<AudioTrackDefinition> audioTrackDefs,
                               std::vector<bool> trackLoadedInSong,
                               SongEntrySettings initialSettings,
                               std::function<void(const juce::String& trackId, float trimDb, bool commitSave)> onTrimChangedCallback,
                               std::function<void()> onResetAllCallback)
    : songTitle(std::move(songTitleText)),
      audioDefs(std::move(audioTrackDefs)),
      loadedFlags(std::move(trackLoadedInSong)),
      currentSettings(std::move(initialSettings)),
      onTrimChanged(std::move(onTrimChangedCallback)),
      onResetAll(std::move(onResetAllCallback))
{
    resetAllBtn.setTooltip(utf8("Alle Pro-Song-Lautstärken dieses Songs auf 0.0 dB zurücksetzen"));
    resetAllBtn.setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
    resetAllBtn.setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
    resetAllBtn.onClick = [this]()
    {
        {
            juce::ScopedValueSetter<bool> guard(suppressCallbacks, true);
            currentSettings.clearAllTrackGainTrims();
            for (size_t i = 0; i < rows.size(); ++i)
            {
                rows[i].slider->setValue(0.0, juce::dontSendNotification);
                updateRowAppearance(i);
            }
        }
        updateResetAllButtonState();
        if (onResetAll)
            onResetAll();
    };
    addAndMakeVisible(resetAllBtn);

    listContent = std::make_unique<TrackListContent>(*this);
    viewport.setViewedComponent(listContent.get(), false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);

    rows.resize(audioDefs.size());
    for (size_t i = 0; i < audioDefs.size(); ++i)
    {
        auto& row = rows[i];
        const auto& def = audioDefs[i];
        row.trackId = def.id;
        row.displayName = def.displayName;
        row.isLoaded = (i < loadedFlags.size()) ? loadedFlags[i] : false;

        const float initialTrim = juce::jlimit(StageEngine::kMinSongTrimDb,
                                             StageEngine::kMaxSongTrimDb,
                                             currentSettings.getTrackGainTrimDb(def.id));

        row.minusBtn = std::make_unique<juce::TextButton>("-0,5");
        row.minusBtn->setTooltip(utf8("Um 0,5 dB verringern"));
        row.minusBtn->setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
        row.minusBtn->setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
        row.minusBtn->onClick = [this, i]() { stepTrackTrim(i, -0.5f); };
        listContent->addAndMakeVisible(*row.minusBtn);

        row.slider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
        row.slider->setRange(StageEngine::kMinSongTrimDb, StageEngine::kMaxSongTrimDb, 0.5);
        row.slider->setDoubleClickReturnValue(true, 0.0);
        row.slider->setValue(initialTrim, juce::dontSendNotification);
        row.slider->setColour(juce::Slider::trackColourId, StageColours::accentCyan);
        row.slider->setColour(juce::Slider::thumbColourId, StageColours::textPrimary);
        row.slider->setTooltip(utf8("Pro-Song Trim für ") + def.displayName
                               + utf8(" (-12 dB bis +12 dB, Doppelklick = 0.0 dB)"));

        row.slider->onValueChange = [this, i]()
        {
            if (suppressCallbacks || i >= rows.size())
                return;

            const float db = static_cast<float>(rows[i].slider->getValue());
            const float normalizedDb = (std::abs(db) < 0.05f) ? 0.0f : db;
            currentSettings.setTrackGainTrimDb(rows[i].trackId, normalizedDb);
            updateRowAppearance(i);
            updateResetAllButtonState();

            // Bei Doppelklick/Mausrad/Tastatur direkt speichern; beim Ziehen erst bei onDragEnd schreiben
            const bool commitNow = !rows[i].slider->isMouseButtonDown();
            if (onTrimChanged)
                onTrimChanged(rows[i].trackId, normalizedDb, commitNow);
        };

        row.slider->onDragEnd = [this, i]()
        {
            if (suppressCallbacks || i >= rows.size())
                return;

            const float db = static_cast<float>(rows[i].slider->getValue());
            const float normalizedDb = (std::abs(db) < 0.05f) ? 0.0f : db;
            currentSettings.setTrackGainTrimDb(rows[i].trackId, normalizedDb);
            if (onTrimChanged)
                onTrimChanged(rows[i].trackId, normalizedDb, true);
        };
        listContent->addAndMakeVisible(*row.slider);

        row.plusBtn = std::make_unique<juce::TextButton>("+0,5");
        row.plusBtn->setTooltip(utf8("Um 0,5 dB erhöhen"));
        row.plusBtn->setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
        row.plusBtn->setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
        row.plusBtn->onClick = [this, i]() { stepTrackTrim(i, +0.5f); };
        listContent->addAndMakeVisible(*row.plusBtn);

        row.valueLabel = std::make_unique<juce::Label>();
        row.valueLabel->setJustificationType(juce::Justification::centredRight);
        row.valueLabel->setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
        listContent->addAndMakeVisible(*row.valueLabel);

        row.resetBtn = std::make_unique<juce::TextButton>("0");
        row.resetBtn->setTooltip(utf8("Diese Spur auf 0.0 dB zurücksetzen"));
        row.resetBtn->setColour(juce::TextButton::buttonColourId, StageColours::bgCardHover);
        row.resetBtn->setColour(juce::TextButton::textColourOffId, StageColours::textPrimary);
        row.resetBtn->onClick = [this, i]()
        {
            if (i >= rows.size())
                return;
            rows[i].slider->setValue(0.0, juce::sendNotificationSync);
        };
        listContent->addAndMakeVisible(*row.resetBtn);

        updateRowAppearance(i);
    }

    updateResetAllButtonState();

    constexpr int rowHeight = 40;
    const int contentH = std::max(rowHeight, static_cast<int>(rows.size()) * rowHeight);
    const int visibleListH = juce::jlimit(rowHeight, 360, contentH);
    setSize(540, 86 + visibleListH);
}

SongMixPopover::~SongMixPopover() = default;

juce::String SongMixPopover::formatTrimDb(float db)
{
    if (std::abs(db) < 0.05f)
        return "0.0 dB";
    return (db > 0.0f ? "+" : "") + juce::String(db, 1) + " dB";
}

void SongMixPopover::stepTrackTrim(size_t index, float deltaDb)
{
    if (index >= rows.size())
        return;

    const double nextDb = juce::jlimit(
        static_cast<double>(StageEngine::kMinSongTrimDb),
        static_cast<double>(StageEngine::kMaxSongTrimDb),
        std::round((rows[index].slider->getValue() + static_cast<double>(deltaDb)) * 2.0) / 2.0);
    rows[index].slider->setValue(nextDb, juce::sendNotificationSync);
}

void SongMixPopover::updateRowAppearance(size_t index)
{
    if (index >= rows.size())
        return;

    auto& row = rows[index];
    const float db = static_cast<float>(row.slider->getValue());
    const bool isActive = (std::abs(db) >= 0.05f);

    row.valueLabel->setText(formatTrimDb(db), juce::dontSendNotification);
    row.valueLabel->setColour(juce::Label::textColourId,
                              isActive ? StageColours::accentCyan : StageColours::textMuted);
    row.resetBtn->setEnabled(isActive);
    row.minusBtn->setEnabled(db > StageEngine::kMinSongTrimDb + 0.01f);
    row.plusBtn->setEnabled(db < StageEngine::kMaxSongTrimDb - 0.01f);
}

void SongMixPopover::updateResetAllButtonState()
{
    resetAllBtn.setEnabled(currentSettings.hasAnyTrackGainTrim());
}

void SongMixPopover::resized()
{
    auto area = getLocalBounds().reduced(12, 10);

    auto header = area.removeFromTop(42);
    resetAllBtn.setBounds(header.removeFromRight(88).withSizeKeepingCentre(88, 26));

    area.removeFromTop(22); // Hinweistext + Trennlinie
    viewport.setBounds(area);
    layoutRows();
}

void SongMixPopover::layoutRows()
{
    constexpr int rowHeight = 40;
    const int totalH = std::max(rowHeight, static_cast<int>(rows.size()) * rowHeight);
    const int sbW = (totalH > viewport.getHeight()) ? viewport.getScrollBarThickness() : 0;
    const int contentW = std::max(260, viewport.getWidth() - sbW);

    listContent->setSize(contentW, totalH);

    int y = 0;
    for (auto& row : rows)
    {
        row.rowBounds = juce::Rectangle<int>(0, y, contentW, rowHeight - 4);
        auto inner = row.rowBounds.reduced(8, 5);

        inner.removeFromLeft(118); // Spurname (gezeichnet in paintRows)
        row.minusBtn->setBounds(inner.removeFromLeft(42));
        inner.removeFromLeft(4);
        auto resetArea = inner.removeFromRight(28);
        inner.removeFromRight(6);
        auto valArea = inner.removeFromRight(58);
        inner.removeFromRight(6);
        row.plusBtn->setBounds(inner.removeFromRight(42));
        inner.removeFromRight(4);

        row.slider->setBounds(inner);
        row.valueLabel->setBounds(valArea);
        row.resetBtn->setBounds(resetArea);

        y += rowHeight;
    }

    listContent->repaint();
}

void SongMixPopover::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgPanel);

    auto area = getLocalBounds().reduced(12, 10);
    auto header = area.removeFromTop(42);
    header.removeFromRight(96);

    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
    g.drawText(utf8("Song-Mix (Spur-Lautstärke)"), header.removeFromTop(21), juce::Justification::centredLeft, true);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f)));
    g.drawText(songTitle.isNotEmpty() ? songTitle : utf8("Kein Song geladen"),
               header, juce::Justification::centredLeft, true);

    auto hintArea = area.removeFromTop(18);
    g.setColour(StageColours::textMuted.withAlpha(0.85f));
    g.setFont(juce::Font(juce::FontOptions(10.8f)));
    g.drawText(utf8("Additiv zum globalen Mixer (-12 bis +12 dB)  •  Doppelklick = 0.0 dB"),
               hintArea, juce::Justification::centredLeft, true);

    const float divY = static_cast<float>(hintArea.getBottom() + 2);
    g.setColour(StageColours::border);
    g.drawHorizontalLine(static_cast<int>(divY), 12.0f, static_cast<float>(getWidth() - 12));
}

void SongMixPopover::paintRows(juce::Graphics& g)
{
    for (const auto& row : rows)
    {
        auto b = row.rowBounds.toFloat();
        g.setColour(row.isLoaded ? StageColours::bgCard : StageColours::bgCard.withAlpha(0.55f));
        g.fillRoundedRectangle(b, 6.0f);

        g.setColour(StageColours::border.withAlpha(row.isLoaded ? 0.9f : 0.45f));
        g.drawRoundedRectangle(b.reduced(0.5f), 6.0f, 1.0f);

        auto nameArea = row.rowBounds.reduced(8, 4).removeFromLeft(114);
        const juce::String labelText = row.isLoaded ? row.displayName : (row.displayName + " (leer)");
        g.setColour(row.isLoaded ? StageColours::textPrimary : StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle(row.isLoaded ? "Bold" : "Plain")));
        g.drawText(labelText, nameArea, juce::Justification::centredLeft, true);
    }
}

} // namespace stage
