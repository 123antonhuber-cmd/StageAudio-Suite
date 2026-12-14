#pragma once

#include "Engine/StageEngine.h"
#include "Engine/TrackTypes.h"
#include "Library/LibraryTypes.h"
#include "StageLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace stage
{

/**
 * Aufklappbares Popover-Panel (per CallOutBox) für die Pro-Song-Spurlautstärke (additiver Trim in dB).
 */
class SongMixPopover : public juce::Component
{
public:
    SongMixPopover(juce::String songTitleText,
                   std::vector<AudioTrackDefinition> audioTrackDefs,
                   std::vector<bool> trackLoadedInSong,
                   SongEntrySettings initialSettings,
                   std::function<void(const juce::String& trackId, float trimDb, bool commitSave)> onTrimChangedCallback,
                   std::function<void()> onResetAllCallback);

    ~SongMixPopover() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class TrackListContent;

    struct RowWidgets
    {
        juce::String trackId;
        juce::String displayName;
        bool isLoaded { false };
        std::unique_ptr<juce::TextButton> minusBtn;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::TextButton> plusBtn;
        std::unique_ptr<juce::Label> valueLabel;
        std::unique_ptr<juce::TextButton> resetBtn;
        juce::Rectangle<int> rowBounds;
    };

    void stepTrackTrim(size_t index, float deltaDb);
    void updateRowAppearance(size_t index);
    void updateResetAllButtonState();
    void layoutRows();
    void paintRows(juce::Graphics& g);

    static juce::String formatTrimDb(float db);

    juce::String songTitle;
    std::vector<AudioTrackDefinition> audioDefs;
    std::vector<bool> loadedFlags;
    SongEntrySettings currentSettings;

    std::function<void(const juce::String& trackId, float trimDb, bool commitSave)> onTrimChanged;
    std::function<void()> onResetAll;

    juce::TextButton resetAllBtn { "Alle 0 dB" };
    juce::Viewport viewport;
    std::unique_ptr<TrackListContent> listContent;
    std::vector<RowWidgets> rows;
    bool suppressCallbacks { false };
};

} // namespace stage
