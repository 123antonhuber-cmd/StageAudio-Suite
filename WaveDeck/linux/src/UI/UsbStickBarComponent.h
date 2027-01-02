#pragma once

#include "Core/ThemePalette.h"
#include "Core/UsbDriveService.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace wavedeck
{

class UsbStickBarComponent : public juce::Component
{
public:
    static constexpr int kNormalHeight = 36;
    static constexpr int kHeightWithWarning = 64;

    std::function<void()> onRefreshRequested;
    std::function<void(const UsbDriveInfo&)> onOpenInLeftBrowser;
    std::function<void(const UsbDriveInfo&)> onOpenInRightBrowser;
    std::function<void(const UsbDriveInfo&)> onAddAllToPlaylist;
    std::function<void(const UsbDriveInfo&)> onSafeCopyToPlaylist;
    std::function<void(const UsbDriveInfo&)> onRenameAlias;
    std::function<void(const UsbDriveInfo&)> onResetAlias;
    std::function<void(const UsbDriveInfo&)> onSafeEject;
    std::function<void()> onWarningVisibilityChanged;

    UsbStickBarComponent();
    ~UsbStickBarComponent() override;

    void setTheme(const ThemeDefinition& theme);
    void updateDrives(const std::vector<UsbDriveInfo>& drives,
                      const std::set<juce::String>& cachedStickIds,
                      const std::map<juce::String, int>& playlistRefCounts,
                      const juce::String& playingStickMount,
                      const juce::String& activeLeftBrowserPath);

    void showUnplugWarning(const juce::String& message);
    void clearUnplugWarning();
    bool hasUnplugWarning() const noexcept { return warningVisible_; }
    int getPreferredHeight() const noexcept { return warningVisible_ ? kHeightWithWarning : kNormalHeight; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    class StickChipComponent;

    void layoutChips();
    void showChipContextMenu(const UsbDriveInfo& drive, juce::Point<int> screenPos);

    ThemeDefinition theme_ = findThemeByKey("Cyan");
    std::vector<UsbDriveInfo> drives_;
    juce::Label headerLabel_;
    juce::TextButton refreshBtn_;
    juce::Label emptyLabel_;
    juce::Viewport viewport_;
    juce::Component chipStrip_;
    std::vector<std::unique_ptr<StickChipComponent>> chips_;

    bool warningVisible_ = false;
    juce::String warningText_;
    juce::TextButton dismissWarningBtn_{ "x" };
};

} // namespace wavedeck
