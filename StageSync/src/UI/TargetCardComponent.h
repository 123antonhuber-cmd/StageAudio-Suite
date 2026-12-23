#pragma once

#include "Core/SyncTypes.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace stagesync
{

class TargetCardComponent : public juce::Component
{
public:
    explicit TargetCardComponent(TargetKind kind);

    void updateFromState(const TargetConfig& target,
                         const std::vector<SourceGroup>& groups,
                         const TargetHealthInfo& health,
                         bool busy);

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(TargetKind, const juce::String& primaryPath, const juce::String& secondaryPath, int maxVersions, int warnAfterDays)> onPathsOrRetentionChanged;
    std::function<void(TargetKind, const juce::String& groupId, bool enabled)> onGroupToggled;
    std::function<void(TargetKind)> onBrowsePrimary;
    std::function<void(TargetKind)> onBrowseSecondary;
    std::function<void(TargetKind)> onPreviewDiff;
    std::function<void(TargetKind)> onSyncNow;
    std::function<void()> onPullFromUsbToLocal;
    std::function<void(TargetKind)> onVerifySha256;

private:
    TargetKind targetKind;
    TargetHealthInfo currentHealth;
    bool isBusy { false };

    juce::Label titleLabel;
    juce::Label subtitleLabel;
    juce::Label statusHeadlineLabel;
    juce::Label statusDetailLabel;
    juce::Label specialBadgeLabel;

    juce::Label primaryPathLabel;
    juce::TextEditor primaryPathEditor;
    juce::TextButton primaryBrowseBtn;

    juce::Label secondaryPathLabel;
    juce::TextEditor secondaryPathEditor;
    juce::TextButton secondaryBrowseBtn;

    juce::Label groupsHeaderLabel;
    juce::Viewport groupsViewport;
    juce::Component groupsContent;

    struct GroupToggleRow
    {
        juce::String groupId;
        std::unique_ptr<juce::ToggleButton> toggle;
    };
    std::vector<GroupToggleRow> groupRows;

    juce::Label retentionLabel;
    juce::ComboBox retentionCombo;
    juce::Label warnLabel;
    juce::ComboBox warnCombo;

    juce::TextButton previewBtn;
    juce::TextButton syncBtn;
    juce::TextButton usbPullBtn;
    juce::TextButton verifyBtn;

    void rebuildGroupToggles(const TargetConfig& target, const std::vector<SourceGroup>& groups);
    juce::Colour getAmpelColour(AmpelState s) const noexcept;
};

} // namespace stagesync
